<?php

namespace RESTAPI\Tests;

use RESTAPI\Core\RateLimiter;
use RESTAPI\Core\TestCase;
use RESTAPI\Responses\TooManyRequestsError;

class APICoreRateLimiterTestCase extends TestCase {
    /**
     * Clean up rate limit cache before each test.
     */
    public function setup(): void {
        RateLimiter::reset_all();
    }

    /**
     * Clean up rate limit cache after each test.
     */
    public function teardown(): void {
        RateLimiter::reset_all();
    }

    /**
     * Check that rate limiter allows requests under the limit.
     */
    public function test_allows_requests_under_limit(): void {
        # Use a unique identifier for this test
        $identifier = 'test_under_limit_' . time();

        # Should not throw for first request
        $rate_limiter = new RateLimiter($identifier);
        $rate_limiter->check();

        # Verify headers are set correctly
        $headers = $rate_limiter->get_headers();
        $this->assert_is_true(isset($headers['X-RateLimit-Limit']));
        $this->assert_is_true(isset($headers['X-RateLimit-Remaining']));
    }

    /**
     * Check that rate limiter blocks requests over the per-minute limit.
     */
    public function test_blocks_requests_over_minute_limit(): void {
        # Use a unique identifier for this test
        $identifier = 'test_over_limit_' . time();

        # Simulate many requests to exceed the limit (default 60 + 10 burst = 70)
        $this->assert_throws_response(
            response_id: 'RATE_LIMIT_EXCEEDED_MINUTE',
            code: 429,
            callable: function () use ($identifier) {
                for ($i = 0; $i < 80; $i++) {
                    $rate_limiter = new RateLimiter($identifier);
                    $rate_limiter->check();
                }
            },
        );
    }

    /**
     * Check that localhost is whitelisted by default.
     */
    public function test_localhost_is_whitelisted(): void {
        # Mock localhost IP
        $_SERVER['REMOTE_ADDR'] = '127.0.0.1';
        unset($_SERVER['HTTP_X_API_KEY']);

        # Create rate limiter which should use the localhost IP
        $rate_limiter = new RateLimiter();

        # Should not throw even after many requests since localhost is whitelisted
        for ($i = 0; $i < 100; $i++) {
            $rate_limiter = new RateLimiter();
            $rate_limiter->check();
        }

        # If we got here without exception, test passed
        $this->assert_is_true(true);
    }

    /**
     * Check that rate limiter properly resets.
     */
    public function test_reset_clears_rate_limit_data(): void {
        $identifier = 'test_reset_' . time();

        # Make some requests
        for ($i = 0; $i < 5; $i++) {
            $rate_limiter = new RateLimiter($identifier);
            $rate_limiter->check();
        }

        # Reset the identifier
        RateLimiter::reset($identifier);

        # Should be able to make requests again
        $rate_limiter = new RateLimiter($identifier);
        $rate_limiter->check();
        $headers = $rate_limiter->get_headers();

        # Remaining should be close to limit since we reset
        $this->assert_is_true($headers['X-RateLimit-Remaining'] >= 50);
    }

    /**
     * Check that rate limiter uses API key when available.
     */
    public function test_uses_api_key_for_identification(): void {
        $identifier1 = 'ip_' . hash('sha256', '192.168.1.100');
        $identifier2 = 'key_' . hash('sha256', 'test-api-key');

        # Mock request with API key
        $_SERVER['REMOTE_ADDR'] = '192.168.1.100';
        $_SERVER['HTTP_X_API_KEY'] = 'test-api-key';

        $rate_limiter = new RateLimiter();

        # The rate limiter should use the API key hash, not the IP
        # We can verify this by checking it doesn't affect a different identifier
        for ($i = 0; $i < 5; $i++) {
            $rate_limiter = new RateLimiter();
            $rate_limiter->check();
        }

        # Clean up
        unset($_SERVER['HTTP_X_API_KEY']);

        # Request without API key should have full limit
        $rate_limiter2 = new RateLimiter($identifier1);
        $rate_limiter2->check();
        $headers = $rate_limiter2->get_headers();
        $this->assert_is_true($headers['X-RateLimit-Remaining'] >= 55);
    }

    /**
     * Check that TooManyRequestsError includes retry_after.
     */
    public function test_too_many_requests_includes_retry_after(): void {
        $identifier = 'test_retry_after_' . time();

        try {
            # Exceed rate limit
            for ($i = 0; $i < 80; $i++) {
                $rate_limiter = new RateLimiter($identifier);
                $rate_limiter->check();
            }
            $this->assert_is_true(false, 'Expected TooManyRequestsError');
        } catch (TooManyRequestsError $e) {
            $this->assert_equals($e->code, 429);
            $this->assert_is_true($e->retry_after > 0);
            $this->assert_is_true($e->retry_after <= 60);
        }
    }

    /**
     * Check that cache cleanup works correctly.
     */
    public function test_cache_cleanup(): void {
        $identifier = 'test_cleanup_' . time();

        # Make a request to create cache file
        $rate_limiter = new RateLimiter($identifier);
        $rate_limiter->check();

        # Run cleanup (shouldn't remove recent files)
        RateLimiter::cleanup_cache();

        # Should still be able to track requests
        $rate_limiter2 = new RateLimiter($identifier);
        $rate_limiter2->check();
        $headers = $rate_limiter2->get_headers();

        # Should show 2 requests made
        $this->assert_equals($headers['X-RateLimit-Remaining'], 58);
    }
}
