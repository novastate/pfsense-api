<?php

namespace RESTAPI\Tests;

use RESTAPI\Core\AuditLogger;
use RESTAPI\Core\TestCase;

class APICoreAuditLoggerTestCase extends TestCase {
    /**
     * Check that AuditLogger generates unique request IDs.
     */
    public function test_generates_unique_request_ids(): void {
        $logger1 = new AuditLogger();
        $logger2 = new AuditLogger();

        $id1 = $logger1->get_request_id();
        $id2 = $logger2->get_request_id();

        $this->assert_is_true($id1 !== $id2);

        # Verify UUID v4 format
        $uuid_pattern = '/^[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}$/';
        $this->assert_is_true(preg_match($uuid_pattern, $id1) === 1);
        $this->assert_is_true(preg_match($uuid_pattern, $id2) === 1);
    }

    /**
     * Check that sensitive data is properly sanitized.
     */
    public function test_sanitizes_sensitive_data(): void {
        # Use reflection to access private method
        $method = new \ReflectionMethod(AuditLogger::class, 'sanitize_data');
        $method->setAccessible(true);

        $logger = new AuditLogger();

        $data = [
            'username' => 'admin',
            'password' => 'secret123',
            'api_key' => 'key-12345',
            'description' => 'test description',
            'nested' => [
                'token' => 'bearer-token',
                'normal_field' => 'value',
            ],
            'private_key' => '-----BEGIN RSA PRIVATE KEY-----',
        ];

        $sanitized = $method->invoke($logger, $data);

        # Sensitive fields should be redacted
        $this->assert_equals($sanitized['password'], '[REDACTED]');
        $this->assert_equals($sanitized['api_key'], '[REDACTED]');
        $this->assert_equals($sanitized['private_key'], '[REDACTED]');
        $this->assert_equals($sanitized['nested']['token'], '[REDACTED]');

        # Non-sensitive fields should be preserved
        $this->assert_equals($sanitized['username'], 'admin');
        $this->assert_equals($sanitized['description'], 'test description');
        $this->assert_equals($sanitized['nested']['normal_field'], 'value');
    }

    /**
     * Check that filter matching works correctly.
     */
    public function test_filter_matching(): void {
        # Use reflection to access private method
        $method = new \ReflectionMethod(AuditLogger::class, 'matches_filters');
        $method->setAccessible(true);

        $entry = [
            'action' => 'CREATE',
            'user' => 'admin',
            'status_code' => 200,
            'endpoint' => '/api/v2/firewall/rule',
        ];

        # Matching filters
        $this->assert_is_true($method->invoke(null, $entry, ['action' => 'CREATE']));
        $this->assert_is_true($method->invoke(null, $entry, ['user' => 'admin']));
        $this->assert_is_true($method->invoke(null, $entry, ['action' => 'CREATE', 'user' => 'admin']));

        # Non-matching filters
        $this->assert_is_false($method->invoke(null, $entry, ['action' => 'DELETE']));
        $this->assert_is_false($method->invoke(null, $entry, ['user' => 'other']));
        $this->assert_is_false($method->invoke(null, $entry, ['nonexistent' => 'value']));
    }

    /**
     * Check that response summarization works correctly.
     */
    public function test_response_summarization(): void {
        # Use reflection to access private method
        $method = new \ReflectionMethod(AuditLogger::class, 'summarize_response');
        $method->setAccessible(true);

        $logger = new AuditLogger();

        $response = [
            'code' => 200,
            'status' => 'ok',
            'response_id' => 'SUCCESS',
            'message' => 'Operation completed successfully',
            'data' => [
                ['id' => 1],
                ['id' => 2],
                ['id' => 3],
            ],
        ];

        $summary = $method->invoke($logger, $response);

        $this->assert_equals($summary['code'], 200);
        $this->assert_equals($summary['status'], 'ok');
        $this->assert_equals($summary['response_id'], 'SUCCESS');
        $this->assert_equals($summary['data_count'], 3);
    }

    /**
     * Check that empty response returns null summary.
     */
    public function test_empty_response_returns_null(): void {
        $method = new \ReflectionMethod(AuditLogger::class, 'summarize_response');
        $method->setAccessible(true);

        $logger = new AuditLogger();

        $this->assert_is_true($method->invoke($logger, []) === null);
    }
}
