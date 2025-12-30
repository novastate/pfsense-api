<?php

namespace RESTAPI\Tests;

use RESTAPI\Core\TestCase;

class APICoreRequestCorrelationTestCase extends TestCase {
    /**
     * Check that request IDs are generated in UUID v4 format.
     */
    public function test_generates_uuid_v4_format(): void {
        # Use reflection to access private method
        $class = new \ReflectionClass('RESTAPI\\Core\\Endpoint');
        $method = $class->getMethod('generate_request_id');
        $method->setAccessible(true);

        # Create a mock endpoint
        $endpoint = $class->newInstanceWithoutConstructor();

        # Generate a request ID
        $request_id = $method->invoke($endpoint);

        # Verify UUID v4 format
        $uuid_pattern = '/^[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}$/';
        $this->assert_is_true(preg_match($uuid_pattern, $request_id) === 1);
    }

    /**
     * Check that each generated request ID is unique.
     */
    public function test_generates_unique_ids(): void {
        $class = new \ReflectionClass('RESTAPI\\Core\\Endpoint');
        $method = $class->getMethod('generate_request_id');
        $method->setAccessible(true);

        $endpoint = $class->newInstanceWithoutConstructor();

        $ids = [];
        for ($i = 0; $i < 100; $i++) {
            $ids[] = $method->invoke($endpoint);
        }

        # All IDs should be unique
        $unique_ids = array_unique($ids);
        $this->assert_equals(count($unique_ids), 100);
    }

    /**
     * Check that valid incoming X-Request-ID is accepted.
     */
    public function test_accepts_valid_incoming_request_id(): void {
        $class = new \ReflectionClass('RESTAPI\\Core\\Endpoint');
        $method = $class->getMethod('init_request_id');
        $method->setAccessible(true);

        $property = $class->getProperty('request_id');
        $property->setAccessible(true);

        $endpoint = $class->newInstanceWithoutConstructor();

        # Set a valid incoming request ID
        $_SERVER['HTTP_X_REQUEST_ID'] = 'test-request-id-12345';

        $method->invoke($endpoint);

        $this->assert_equals($property->getValue($endpoint), 'test-request-id-12345');

        # Clean up
        unset($_SERVER['HTTP_X_REQUEST_ID']);
    }

    /**
     * Check that invalid incoming X-Request-ID is rejected and a new one is generated.
     */
    public function test_rejects_invalid_incoming_request_id(): void {
        $class = new \ReflectionClass('RESTAPI\\Core\\Endpoint');
        $method = $class->getMethod('init_request_id');
        $method->setAccessible(true);

        $property = $class->getProperty('request_id');
        $property->setAccessible(true);

        $endpoint = $class->newInstanceWithoutConstructor();

        # Set an invalid incoming request ID (contains special characters)
        $_SERVER['HTTP_X_REQUEST_ID'] = '<script>alert("xss")</script>';

        $method->invoke($endpoint);

        # The invalid ID should be rejected and a new UUID generated
        $request_id = $property->getValue($endpoint);
        $uuid_pattern = '/^[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}$/';
        $this->assert_is_true(preg_match($uuid_pattern, $request_id) === 1);
        $this->assert_is_true($request_id !== '<script>alert("xss")</script>');

        # Clean up
        unset($_SERVER['HTTP_X_REQUEST_ID']);
    }

    /**
     * Check that request ID too long is rejected.
     */
    public function test_rejects_too_long_request_id(): void {
        $class = new \ReflectionClass('RESTAPI\\Core\\Endpoint');
        $method = $class->getMethod('init_request_id');
        $method->setAccessible(true);

        $property = $class->getProperty('request_id');
        $property->setAccessible(true);

        $endpoint = $class->newInstanceWithoutConstructor();

        # Set a too long request ID (over 64 characters)
        $_SERVER['HTTP_X_REQUEST_ID'] = str_repeat('a', 100);

        $method->invoke($endpoint);

        # The long ID should be rejected and a new UUID generated
        $request_id = $property->getValue($endpoint);
        $uuid_pattern = '/^[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}$/';
        $this->assert_is_true(preg_match($uuid_pattern, $request_id) === 1);

        # Clean up
        unset($_SERVER['HTTP_X_REQUEST_ID']);
    }
}
