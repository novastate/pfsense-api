<?php
//   Copyright 2024 Jared Hendrickson
//
//   Licensed under the Apache License, Version 2.0 (the "License");
//   you may not use this file except in compliance with the License.
//   You may obtain a copy of the License at
//
//       http://www.apache.org/licenses/LICENSE-2.0
//
//   Unless required by applicable law or agreed to in writing, software
//   distributed under the License is distributed on an "AS IS" BASIS,
//   WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
//   See the License for the specific language governing permissions and
//   limitations under the License.

namespace RESTAPI\Core;

require_once 'RESTAPI/autoloader.inc';

use RESTAPI\Models\Webhook;
use RESTAPI\Models\RESTAPISettings;

/**
 * Handles dispatching events to registered webhooks.
 * Supports HMAC signature verification, retries, and async delivery.
 */
class WebhookDispatcher extends Dispatcher {
    use BaseTraits;

    /**
     * @var string $webhook_queue_dir Directory for queued webhook deliveries.
     */
    private const QUEUE_DIR = '/tmp/restapi_webhook_queue';

    /**
     * @var int $max_retries Maximum number of retry attempts.
     */
    private const MAX_RETRIES = 3;

    /**
     * @var array $retry_delays Delays between retries in seconds.
     */
    private const RETRY_DELAYS = [10, 60, 300]; # 10s, 1min, 5min

    /**
     * @var int $timeout HTTP request timeout in seconds.
     */
    private const TIMEOUT = 30;

    /**
     * Dispatches an event to all matching webhooks.
     * @param Event $event The event to dispatch.
     * @param bool $async Whether to dispatch asynchronously.
     */
    public static function dispatch(Event $event, bool $async = true): void {
        # Check if webhooks are enabled
        $settings = RESTAPISettings::get_pkg_config();
        if (($settings['webhooks_enabled'] ?? 'disabled') !== 'enabled') {
            return;
        }

        # Get all enabled webhooks that match this event
        $webhooks = self::get_matching_webhooks($event);

        if (empty($webhooks)) {
            return;
        }

        # Dispatch to each webhook
        foreach ($webhooks as $webhook) {
            if ($async) {
                self::queue_delivery($webhook, $event);
            } else {
                self::deliver($webhook, $event);
            }
        }

        # If async, trigger the queue processor
        if ($async) {
            self::process_queue_async();
        }
    }

    /**
     * Gets all webhooks that match the given event.
     * @param Event $event The event to match.
     * @return array Matching Webhook objects.
     */
    private static function get_matching_webhooks(Event $event): array {
        $matching = [];

        try {
            $webhooks = Webhook::read_all();
            foreach ($webhooks->model_objects as $webhook) {
                if (!$webhook->enabled->value) {
                    continue;
                }

                if (self::event_matches_patterns($event->type, $webhook->events->value)) {
                    $matching[] = $webhook;
                }
            }
        } catch (\Exception $e) {
            # Log error but don't fail
            self::log_error("Failed to get webhooks: " . $e->getMessage());
        }

        return $matching;
    }

    /**
     * Checks if an event type matches any of the patterns.
     * @param string $event_type The event type.
     * @param array $patterns The patterns to match.
     * @return bool True if matches.
     */
    private static function event_matches_patterns(string $event_type, array $patterns): bool {
        foreach ($patterns as $pattern) {
            if (self::event_matches_pattern($event_type, $pattern)) {
                return true;
            }
        }
        return false;
    }

    /**
     * Checks if an event type matches a pattern.
     * Supports wildcards: '*' matches all, '*.created' matches all created events.
     * @param string $event_type The event type.
     * @param string $pattern The pattern to match.
     * @return bool True if matches.
     */
    private static function event_matches_pattern(string $event_type, string $pattern): bool {
        # Exact match
        if ($pattern === $event_type) {
            return true;
        }

        # Match all
        if ($pattern === '*') {
            return true;
        }

        # Wildcard at start (e.g., '*.created')
        if (str_starts_with($pattern, '*.')) {
            $suffix = substr($pattern, 2);
            return str_ends_with($event_type, '.' . $suffix);
        }

        # Wildcard at end (e.g., 'firewall.*')
        if (str_ends_with($pattern, '.*')) {
            $prefix = substr($pattern, 0, -2);
            return str_starts_with($event_type, $prefix . '.');
        }

        # Wildcard in middle (e.g., 'firewall.*.created')
        if (str_contains($pattern, '*')) {
            $regex = '/^' . str_replace(['*', '.'], ['[^.]+', '\\.'], $pattern) . '$/';
            return preg_match($regex, $event_type) === 1;
        }

        return false;
    }

    /**
     * Queues a webhook delivery for async processing.
     * @param Webhook $webhook The webhook to deliver to.
     * @param Event $event The event to deliver.
     */
    private static function queue_delivery(Webhook $webhook, Event $event): void {
        self::ensure_queue_dir();

        $delivery = [
            'webhook_id' => $webhook->id,
            'webhook_url' => $webhook->url->value,
            'webhook_secret' => $webhook->secret->value,
            'event' => $event->to_array(),
            'attempts' => 0,
            'created_at' => time(),
            'next_attempt' => time(),
        ];

        $filename = self::QUEUE_DIR . '/' . $event->event_id . '_' . $webhook->id . '.json';
        file_put_contents($filename, json_encode($delivery), LOCK_EX);
    }

    /**
     * Ensures the queue directory exists.
     */
    private static function ensure_queue_dir(): void {
        if (!is_dir(self::QUEUE_DIR)) {
            mkdir(self::QUEUE_DIR, 0700, true);
        }
    }

    /**
     * Processes the webhook queue asynchronously.
     */
    private static function process_queue_async(): void {
        $cmd = 'nohup php -f /usr/local/pkg/RESTAPI/.resources/scripts/manage.php webhookprocessor > /dev/null 2>&1 &';
        exec($cmd);
    }

    /**
     * Processes all queued webhook deliveries.
     * Called by manage.php webhookprocessor command.
     */
    public static function process_queue(): void {
        self::ensure_queue_dir();

        $now = time();
        $files = glob(self::QUEUE_DIR . '/*.json');

        foreach ($files as $file) {
            $content = file_get_contents($file);
            $delivery = json_decode($content, true);

            if (!$delivery) {
                unlink($file);
                continue;
            }

            # Skip if not time for next attempt
            if ($delivery['next_attempt'] > $now) {
                continue;
            }

            # Try to deliver
            $result = self::deliver_queued($delivery);

            if ($result['success']) {
                # Success - remove from queue
                unlink($file);
                self::log_delivery($delivery, $result);
            } elseif ($delivery['attempts'] >= self::MAX_RETRIES) {
                # Max retries exceeded - remove and log failure
                unlink($file);
                self::log_delivery($delivery, $result, failed: true);
            } else {
                # Schedule retry
                $delivery['attempts']++;
                $delay = self::RETRY_DELAYS[$delivery['attempts'] - 1] ?? 300;
                $delivery['next_attempt'] = $now + $delay;
                $delivery['last_error'] = $result['error'];
                file_put_contents($file, json_encode($delivery), LOCK_EX);
            }
        }
    }

    /**
     * Delivers a queued webhook.
     * @param array $delivery The delivery data.
     * @return array Result with 'success' and 'error' keys.
     */
    private static function deliver_queued(array $delivery): array {
        $payload = json_encode($delivery['event']);
        $signature = self::generate_signature($payload, $delivery['webhook_secret']);

        $headers = [
            'Content-Type: application/json',
            'X-Webhook-Event: ' . $delivery['event']['type'],
            'X-Webhook-Signature: ' . $signature,
            'X-Webhook-Timestamp: ' . time(),
            'X-Webhook-ID: ' . $delivery['event']['event_id'],
            'User-Agent: pfSense-RESTAPI-Webhook/1.0',
        ];

        $ch = curl_init($delivery['webhook_url']);
        if ($ch === false) {
            return ['success' => false, 'error' => 'Failed to initialize cURL'];
        }

        curl_setopt_array($ch, [
            CURLOPT_POST => true,
            CURLOPT_POSTFIELDS => $payload,
            CURLOPT_HTTPHEADER => $headers,
            CURLOPT_RETURNTRANSFER => true,
            CURLOPT_TIMEOUT => self::TIMEOUT,
            CURLOPT_CONNECTTIMEOUT => 10,
            CURLOPT_FOLLOWLOCATION => false,
            CURLOPT_SSL_VERIFYPEER => true,
            CURLOPT_SSL_VERIFYHOST => 2,
        ]);

        $response = curl_exec($ch);
        $http_code = curl_getinfo($ch, CURLINFO_HTTP_CODE);
        $error = curl_error($ch);
        curl_close($ch);

        if ($error) {
            return ['success' => false, 'error' => $error];
        }

        # Consider 2xx responses as success
        if ($http_code >= 200 && $http_code < 300) {
            return ['success' => true, 'error' => null, 'http_code' => $http_code];
        }

        return [
            'success' => false,
            'error' => "HTTP {$http_code}",
            'http_code' => $http_code,
            'response' => substr($response, 0, 500),
        ];
    }

    /**
     * Delivers an event to a webhook synchronously.
     * @param Webhook $webhook The webhook.
     * @param Event $event The event.
     * @return array Result with 'success' and 'error' keys.
     */
    public static function deliver(Webhook $webhook, Event $event): array {
        $delivery = [
            'webhook_id' => $webhook->id,
            'webhook_url' => $webhook->url->value,
            'webhook_secret' => $webhook->secret->value,
            'event' => $event->to_array(),
            'attempts' => 1,
            'created_at' => time(),
        ];

        return self::deliver_queued($delivery);
    }

    /**
     * Generates HMAC signature for webhook payload.
     * @param string $payload The JSON payload.
     * @param string $secret The webhook secret.
     * @return string The HMAC-SHA256 signature.
     */
    public static function generate_signature(string $payload, string $secret): string {
        return 'sha256=' . hash_hmac('sha256', $payload, $secret);
    }

    /**
     * Verifies a webhook signature.
     * @param string $payload The JSON payload.
     * @param string $signature The provided signature.
     * @param string $secret The webhook secret.
     * @return bool True if signature is valid.
     */
    public static function verify_signature(string $payload, string $signature, string $secret): bool {
        $expected = self::generate_signature($payload, $secret);
        return hash_equals($expected, $signature);
    }

    /**
     * Logs a webhook delivery attempt.
     * @param array $delivery The delivery data.
     * @param array $result The delivery result.
     * @param bool $failed Whether this is a final failure.
     */
    private static function log_delivery(array $delivery, array $result, bool $failed = false): void {
        $status = $failed ? 'FAILED' : ($result['success'] ? 'SUCCESS' : 'RETRY');
        $message = sprintf(
            'Webhook %s: event=%s url=%s attempts=%d error=%s',
            $status,
            $delivery['event']['type'],
            $delivery['webhook_url'],
            $delivery['attempts'],
            $result['error'] ?? 'none'
        );

        if ($failed) {
            self::log_error($message);
        } else {
            # Use standard logging
            openlog('restapi-webhook', LOG_PID, LOG_LOCAL0);
            syslog($result['success'] ? LOG_INFO : LOG_WARNING, $message);
            closelog();
        }
    }

    /**
     * Logs an error message.
     * @param string $message The error message.
     */
    public static function log_error(string $message): void {
        openlog('restapi-webhook', LOG_PID, LOG_LOCAL0);
        syslog(LOG_ERR, $message);
        closelog();
    }

    /**
     * Cleans up old queue files.
     * @param int $max_age Maximum age in seconds (default 24 hours).
     */
    public static function cleanup_queue(int $max_age = 86400): void {
        if (!is_dir(self::QUEUE_DIR)) {
            return;
        }

        $cutoff = time() - $max_age;
        foreach (glob(self::QUEUE_DIR . '/*.json') as $file) {
            if (filemtime($file) < $cutoff) {
                unlink($file);
            }
        }
    }

    /**
     * Tests a webhook by sending a test event.
     * @param Webhook $webhook The webhook to test.
     * @return array Result with 'success', 'error', and 'http_code' keys.
     */
    public static function test(Webhook $webhook): array {
        $event = new Event(
            resource: 'Webhook',
            action: 'test',
            resource_id: $webhook->id,
            data: [
                'message' => 'This is a test webhook delivery',
                'webhook_id' => $webhook->id,
                'webhook_url' => $webhook->url->value,
            ],
            triggered_by: 'system',
            source_ip: '127.0.0.1',
        );

        return self::deliver($webhook, $event);
    }
}
