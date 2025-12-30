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

use RESTAPI\Models\RESTAPISettings;
use RESTAPI\Responses\TooManyRequestsError;

/**
 * Implements rate limiting for the REST API using a sliding window algorithm.
 * Supports per-IP and per-API-key rate limiting with configurable limits.
 */
class RateLimiter {
    use BaseTraits;

    /**
     * @var string $cache_dir Directory where rate limit data is stored.
     */
    private const CACHE_DIR = '/tmp/restapi_ratelimit';

    /**
     * @var int $window_size Time window in seconds for rate limiting.
     */
    private int $window_size = 60;

    /**
     * @var int $requests_per_minute Maximum requests allowed per minute.
     */
    private int $requests_per_minute = 60;

    /**
     * @var int $requests_per_hour Maximum requests allowed per hour.
     */
    private int $requests_per_hour = 1000;

    /**
     * @var int $burst_allowance Extra requests allowed for burst traffic.
     */
    private int $burst_allowance = 10;

    /**
     * @var bool $enabled Whether rate limiting is enabled.
     */
    private bool $enabled = true;

    /**
     * @var array $whitelist IPs exempt from rate limiting.
     */
    private array $whitelist = ['127.0.0.1', '::1'];

    /**
     * @var string $identifier The identifier for the current request (IP or API key hash).
     */
    private string $identifier;

    /**
     * @var int $remaining Remaining requests in current window.
     */
    private int $remaining;

    /**
     * @var int $reset_time Unix timestamp when the rate limit resets.
     */
    private int $reset_time;

    /**
     * @var int $limit The rate limit that applies to this request.
     */
    private int $limit;

    /**
     * Constructs a new RateLimiter instance with settings from RESTAPISettings.
     * @param string|null $identifier Optional identifier override (for testing).
     */
    public function __construct(?string $identifier = null) {
        # Load settings from RESTAPISettings
        $this->load_settings();

        # Determine the identifier for this request
        $this->identifier = $identifier ?? $this->get_request_identifier();

        # Ensure cache directory exists
        $this->ensure_cache_dir();
    }

    /**
     * Loads rate limit settings from RESTAPISettings.
     */
    private function load_settings(): void {
        $settings = RESTAPISettings::get_pkg_config();

        # Load settings with defaults
        $this->enabled = ($settings['rate_limit_enabled'] ?? 'enabled') === 'enabled';
        $this->requests_per_minute = (int) ($settings['rate_limit_per_minute'] ?? 60);
        $this->requests_per_hour = (int) ($settings['rate_limit_per_hour'] ?? 1000);
        $this->burst_allowance = (int) ($settings['rate_limit_burst'] ?? 10);

        # Parse whitelist
        $whitelist_str = $settings['rate_limit_whitelist'] ?? '';
        if (!empty($whitelist_str)) {
            $this->whitelist = array_merge(
                $this->whitelist,
                array_map('trim', explode(',', $whitelist_str))
            );
        }
    }

    /**
     * Ensures the cache directory exists.
     */
    private function ensure_cache_dir(): void {
        if (!is_dir(self::CACHE_DIR)) {
            mkdir(self::CACHE_DIR, 0700, true);
        }
    }

    /**
     * Gets the request identifier based on IP address or API key.
     * @return string A unique identifier for rate limiting.
     */
    private function get_request_identifier(): string {
        # Try to get API key from header first
        $api_key = $_SERVER['HTTP_X_API_KEY'] ?? '';
        if (!empty($api_key)) {
            return 'key_' . hash('sha256', $api_key);
        }

        # Fall back to IP address
        $ip = $_SERVER['REMOTE_ADDR'] ?? '127.0.0.1';

        # Check for proxy headers
        $forwarded_ip = $_SERVER['HTTP_X_FORWARDED_FOR'] ?? '';
        if (!empty($forwarded_ip)) {
            # Take the first IP in the chain (original client)
            $ips = array_map('trim', explode(',', $forwarded_ip));
            $ip = $ips[0] ?? $ip;
        }

        return 'ip_' . hash('sha256', $ip);
    }

    /**
     * Gets the raw IP address for whitelist checking.
     * @return string The client IP address.
     */
    private function get_client_ip(): string {
        $ip = $_SERVER['REMOTE_ADDR'] ?? '127.0.0.1';

        $forwarded_ip = $_SERVER['HTTP_X_FORWARDED_FOR'] ?? '';
        if (!empty($forwarded_ip)) {
            $ips = array_map('trim', explode(',', $forwarded_ip));
            $ip = $ips[0] ?? $ip;
        }

        return $ip;
    }

    /**
     * Checks if the current client is whitelisted.
     * @return bool True if whitelisted.
     */
    private function is_whitelisted(): bool {
        $client_ip = $this->get_client_ip();
        return in_array($client_ip, $this->whitelist, true);
    }

    /**
     * Gets the path to the rate limit data file for an identifier.
     * @param string $identifier The identifier.
     * @return string The file path.
     */
    private function get_cache_file(string $identifier): string {
        return self::CACHE_DIR . '/' . $identifier . '.json';
    }

    /**
     * Reads rate limit data from cache.
     * @return array The rate limit data.
     */
    private function read_rate_data(): array {
        $file = $this->get_cache_file($this->identifier);

        if (!file_exists($file)) {
            return [
                'requests' => [],
                'created_at' => time(),
            ];
        }

        $content = file_get_contents($file);
        $data = json_decode($content, true);

        return is_array($data) ? $data : ['requests' => [], 'created_at' => time()];
    }

    /**
     * Writes rate limit data to cache.
     * @param array $data The rate limit data.
     */
    private function write_rate_data(array $data): void {
        $file = $this->get_cache_file($this->identifier);
        file_put_contents($file, json_encode($data), LOCK_EX);
    }

    /**
     * Cleans up expired rate limit entries.
     * @param array $data The rate limit data.
     * @param int $window The time window in seconds.
     * @return array Cleaned rate limit data.
     */
    private function cleanup_expired(array $data, int $window): array {
        $cutoff = time() - $window;
        $data['requests'] = array_filter(
            $data['requests'],
            fn($timestamp) => $timestamp > $cutoff
        );
        return $data;
    }

    /**
     * Checks if the current request should be rate limited.
     * Throws TooManyRequestsError if rate limit is exceeded.
     * @throws TooManyRequestsError When rate limit is exceeded.
     */
    public function check(): void {
        # Skip if rate limiting is disabled
        if (!$this->enabled) {
            $this->set_unlimited_headers();
            return;
        }

        # Skip if client is whitelisted
        if ($this->is_whitelisted()) {
            $this->set_unlimited_headers();
            return;
        }

        # Read current rate data
        $data = $this->read_rate_data();

        # Clean up old entries and count requests in current windows
        $now = time();
        $data = $this->cleanup_expired($data, 3600); # Keep 1 hour of data

        # Count requests in the last minute
        $minute_cutoff = $now - 60;
        $requests_last_minute = count(array_filter(
            $data['requests'],
            fn($ts) => $ts > $minute_cutoff
        ));

        # Count requests in the last hour
        $hour_cutoff = $now - 3600;
        $requests_last_hour = count(array_filter(
            $data['requests'],
            fn($ts) => $ts > $hour_cutoff
        ));

        # Determine the effective limit (consider burst allowance for minute limit)
        $effective_minute_limit = $this->requests_per_minute + $this->burst_allowance;

        # Check minute limit
        if ($requests_last_minute >= $effective_minute_limit) {
            $this->limit = $this->requests_per_minute;
            $this->remaining = 0;
            $this->reset_time = $minute_cutoff + 60;
            $this->set_rate_limit_headers();

            throw new TooManyRequestsError(
                message: "Rate limit exceeded. Maximum {$this->requests_per_minute} requests per minute allowed.",
                response_id: 'RATE_LIMIT_EXCEEDED_MINUTE',
                retry_after: $this->reset_time - $now,
            );
        }

        # Check hour limit
        if ($requests_last_hour >= $this->requests_per_hour) {
            $this->limit = $this->requests_per_hour;
            $this->remaining = 0;
            $this->reset_time = $hour_cutoff + 3600;
            $this->set_rate_limit_headers();

            throw new TooManyRequestsError(
                message: "Rate limit exceeded. Maximum {$this->requests_per_hour} requests per hour allowed.",
                response_id: 'RATE_LIMIT_EXCEEDED_HOUR',
                retry_after: $this->reset_time - $now,
            );
        }

        # Record this request
        $data['requests'][] = $now;
        $this->write_rate_data($data);

        # Set headers for successful request
        $this->limit = $this->requests_per_minute;
        $this->remaining = max(0, $this->requests_per_minute - $requests_last_minute - 1);
        $this->reset_time = $minute_cutoff + 60;
        $this->set_rate_limit_headers();
    }

    /**
     * Sets rate limit headers on the response.
     */
    private function set_rate_limit_headers(): void {
        header("X-RateLimit-Limit: {$this->limit}");
        header("X-RateLimit-Remaining: {$this->remaining}");
        header("X-RateLimit-Reset: {$this->reset_time}");
    }

    /**
     * Sets headers indicating no rate limit applies.
     */
    private function set_unlimited_headers(): void {
        header('X-RateLimit-Limit: unlimited');
    }

    /**
     * Gets the rate limit headers as an array (useful for testing).
     * @return array The rate limit headers.
     */
    public function get_headers(): array {
        return [
            'X-RateLimit-Limit' => $this->limit ?? 'unlimited',
            'X-RateLimit-Remaining' => $this->remaining ?? 'unlimited',
            'X-RateLimit-Reset' => $this->reset_time ?? null,
        ];
    }

    /**
     * Cleans up old rate limit cache files.
     * Should be called periodically (e.g., via cron).
     */
    public static function cleanup_cache(): void {
        if (!is_dir(self::CACHE_DIR)) {
            return;
        }

        $cutoff = time() - 7200; # Remove files older than 2 hours

        foreach (glob(self::CACHE_DIR . '/*.json') as $file) {
            if (filemtime($file) < $cutoff) {
                unlink($file);
            }
        }
    }

    /**
     * Resets rate limit data for a specific identifier.
     * @param string $identifier The identifier to reset.
     */
    public static function reset(string $identifier): void {
        $file = self::CACHE_DIR . '/' . $identifier . '.json';
        if (file_exists($file)) {
            unlink($file);
        }
    }

    /**
     * Resets all rate limit data.
     */
    public static function reset_all(): void {
        if (!is_dir(self::CACHE_DIR)) {
            return;
        }

        foreach (glob(self::CACHE_DIR . '/*.json') as $file) {
            unlink($file);
        }
    }
}
