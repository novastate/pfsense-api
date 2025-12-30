<?php

namespace RESTAPI\Tests;

use RESTAPI\Core\Event;
use RESTAPI\Core\TestCase;
use RESTAPI\Core\WebhookDispatcher;
use RESTAPI\Models\Webhook;

class APICoreWebhookTestCase extends TestCase {
    /**
     * Check that Event generates correct event type from resource name.
     */
    public function test_event_type_generation(): void {
        $event = new Event(
            resource: 'FirewallRule',
            action: 'created',
            resource_id: 1,
            data: ['test' => 'data'],
        );

        $this->assert_equals($event->type, 'firewall.rule.created');
        $this->assert_equals($event->resource, 'FirewallRule');
        $this->assert_equals($event->action, 'created');
    }

    /**
     * Check that Event generates valid UUID for event_id.
     */
    public function test_event_id_is_valid_uuid(): void {
        $event = new Event(
            resource: 'TestModel',
            action: 'created',
        );

        # UUID v4 format: xxxxxxxx-xxxx-4xxx-[89ab]xxx-xxxxxxxxxxxx
        $uuid_pattern = '/^[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}$/';
        $this->assert_is_true(preg_match($uuid_pattern, $event->event_id) === 1);
    }

    /**
     * Check that Event to_array returns all expected fields.
     */
    public function test_event_to_array(): void {
        $event = new Event(
            resource: 'TestModel',
            action: 'updated',
            resource_id: 42,
            data: ['field' => 'value'],
            changes: ['before' => ['field' => 'old'], 'after' => ['field' => 'value']],
            triggered_by: 'admin',
            source_ip: '192.168.1.100',
        );

        $array = $event->to_array();

        $this->assert_is_true(isset($array['event_id']));
        $this->assert_equals($array['type'], 'test.model.updated');
        $this->assert_equals($array['resource'], 'TestModel');
        $this->assert_equals($array['action'], 'updated');
        $this->assert_equals($array['resource_id'], 42);
        $this->assert_equals($array['triggered_by'], 'admin');
        $this->assert_equals($array['source_ip'], '192.168.1.100');
        $this->assert_equals($array['data'], ['field' => 'value']);
        $this->assert_equals($array['changes']['before']['field'], 'old');
    }

    /**
     * Check that HMAC signature generation works correctly.
     */
    public function test_webhook_signature_generation(): void {
        $payload = '{"test":"data"}';
        $secret = 'test-secret-key-12345';

        $signature = WebhookDispatcher::generate_signature($payload, $secret);

        # Verify format
        $this->assert_is_true(str_starts_with($signature, 'sha256='));

        # Verify it's a valid hex string after prefix
        $hash = substr($signature, 7);
        $this->assert_equals(strlen($hash), 64); # SHA256 produces 64 hex chars
        $this->assert_is_true(ctype_xdigit($hash));
    }

    /**
     * Check that signature verification works correctly.
     */
    public function test_webhook_signature_verification(): void {
        $payload = '{"event":"test"}';
        $secret = 'my-webhook-secret';

        $signature = WebhookDispatcher::generate_signature($payload, $secret);

        # Valid signature should verify
        $this->assert_is_true(WebhookDispatcher::verify_signature($payload, $signature, $secret));

        # Invalid signature should not verify
        $this->assert_is_false(WebhookDispatcher::verify_signature($payload, 'sha256=invalid', $secret));

        # Wrong secret should not verify
        $this->assert_is_false(WebhookDispatcher::verify_signature($payload, $signature, 'wrong-secret'));

        # Modified payload should not verify
        $this->assert_is_false(WebhookDispatcher::verify_signature($payload . 'x', $signature, $secret));
    }

    /**
     * Check that event pattern matching works for exact matches.
     */
    public function test_event_pattern_exact_match(): void {
        # Use reflection to access private method
        $method = new \ReflectionMethod(WebhookDispatcher::class, 'event_matches_pattern');
        $method->setAccessible(true);

        $this->assert_is_true($method->invoke(null, 'firewall.rule.created', 'firewall.rule.created'));
        $this->assert_is_false($method->invoke(null, 'firewall.rule.created', 'firewall.rule.updated'));
    }

    /**
     * Check that event pattern matching works for wildcard all (*).
     */
    public function test_event_pattern_wildcard_all(): void {
        $method = new \ReflectionMethod(WebhookDispatcher::class, 'event_matches_pattern');
        $method->setAccessible(true);

        $this->assert_is_true($method->invoke(null, 'firewall.rule.created', '*'));
        $this->assert_is_true($method->invoke(null, 'user.deleted', '*'));
        $this->assert_is_true($method->invoke(null, 'any.event.type', '*'));
    }

    /**
     * Check that event pattern matching works for suffix wildcards (*.action).
     */
    public function test_event_pattern_suffix_wildcard(): void {
        $method = new \ReflectionMethod(WebhookDispatcher::class, 'event_matches_pattern');
        $method->setAccessible(true);

        $this->assert_is_true($method->invoke(null, 'firewall.rule.created', '*.created'));
        $this->assert_is_true($method->invoke(null, 'user.created', '*.created'));
        $this->assert_is_false($method->invoke(null, 'firewall.rule.deleted', '*.created'));
    }

    /**
     * Check that event pattern matching works for prefix wildcards (resource.*).
     */
    public function test_event_pattern_prefix_wildcard(): void {
        $method = new \ReflectionMethod(WebhookDispatcher::class, 'event_matches_pattern');
        $method->setAccessible(true);

        $this->assert_is_true($method->invoke(null, 'firewall.rule.created', 'firewall.*'));
        $this->assert_is_true($method->invoke(null, 'firewall.alias.deleted', 'firewall.*'));
        $this->assert_is_false($method->invoke(null, 'user.created', 'firewall.*'));
    }

    /**
     * Check that Event::get_event_types returns a non-empty array.
     */
    public function test_get_event_types(): void {
        $types = Event::get_event_types();

        $this->assert_is_true(is_array($types));
        $this->assert_is_true(count($types) > 0);
        $this->assert_is_true(in_array('*', $types));
        $this->assert_is_true(in_array('*.created', $types));
    }

    /**
     * Check that Webhook model can be instantiated with valid data.
     */
    public function test_webhook_model_instantiation(): void {
        $webhook = new Webhook(data: [
            'name' => 'Test Webhook',
            'url' => 'https://example.com/webhook',
            'secret' => 'test-secret-key-12345',
            'events' => ['*'],
            'enabled' => true,
        ]);

        $this->assert_equals($webhook->name->value, 'Test Webhook');
        $this->assert_equals($webhook->url->value, 'https://example.com/webhook');
        $this->assert_equals($webhook->secret->value, 'test-secret-key-12345');
        $this->assert_equals($webhook->events->value, ['*']);
        $this->assert_is_true($webhook->enabled->value);
    }
}
