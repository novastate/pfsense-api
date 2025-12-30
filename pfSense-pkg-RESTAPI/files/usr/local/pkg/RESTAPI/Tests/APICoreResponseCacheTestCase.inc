<?php

namespace RESTAPI\Tests;

use RESTAPI\Core\ResponseCache;
use RESTAPI\Core\TestCase;

class APICoreResponseCacheTestCase extends TestCase {
    /**
     * Test cache key generation produces unique keys for different requests.
     */
    public function test_cache_key_generation(): void {
        $cache = new ResponseCache();

        $key1 = $cache->generate_cache_key('/api/v2/firewall/rule', 'GET', ['id' => 1], 'admin');
        $key2 = $cache->generate_cache_key('/api/v2/firewall/rule', 'GET', ['id' => 2], 'admin');
        $key3 = $cache->generate_cache_key('/api/v2/firewall/rule', 'GET', ['id' => 1], 'admin');

        # Different params should produce different keys
        $this->assert_is_true($key1 !== $key2);

        # Same params should produce same keys
        $this->assert_equals($key1, $key3);
    }

    /**
     * Test cache key includes username for user-specific caching.
     */
    public function test_cache_key_includes_user(): void {
        $cache = new ResponseCache();

        $key1 = $cache->generate_cache_key('/api/v2/firewall/rule', 'GET', [], 'admin');
        $key2 = $cache->generate_cache_key('/api/v2/firewall/rule', 'GET', [], 'user');

        # Different users should produce different keys
        $this->assert_is_true($key1 !== $key2);
    }

    /**
     * Test ETag generation produces consistent hashes.
     */
    public function test_etag_generation(): void {
        $cache = new ResponseCache();

        $data = ['id' => 1, 'name' => 'test'];

        $etag1 = $cache->generate_etag($data);
        $etag2 = $cache->generate_etag($data);

        # Same data should produce same ETag
        $this->assert_equals($etag1, $etag2);

        # ETag should be quoted
        $this->assert_is_true(str_starts_with($etag1, '"'));
        $this->assert_is_true(str_ends_with($etag1, '"'));
    }

    /**
     * Test ETag changes when data changes.
     */
    public function test_etag_changes_with_data(): void {
        $cache = new ResponseCache();

        $etag1 = $cache->generate_etag(['id' => 1]);
        $etag2 = $cache->generate_etag(['id' => 2]);

        # Different data should produce different ETags
        $this->assert_is_true($etag1 !== $etag2);
    }

    /**
     * Test cache set and get operations.
     */
    public function test_cache_set_and_get(): void {
        $cache = new ResponseCache();

        # Skip test if caching is disabled
        if (!$cache->is_enabled()) {
            $this->assert_is_true(true); # Pass if caching is disabled
            return;
        }

        $key = $cache->generate_cache_key('/api/v2/test', 'GET', [], 'admin');
        $data = ['test' => 'value', 'id' => 123];

        # Set data in cache
        $result = $cache->set($key, $data);
        $this->assert_is_true($result);

        # Get data from cache
        $cached = $cache->get($key);
        $this->assert_is_true($cached !== null);
        $this->assert_equals($cached['data'], $data);
        $this->assert_is_true(isset($cached['etag']));
        $this->assert_is_true(isset($cached['expires_at']));

        # Clean up
        $cache->delete($key);
    }

    /**
     * Test cache deletion.
     */
    public function test_cache_delete(): void {
        $cache = new ResponseCache();

        if (!$cache->is_enabled()) {
            $this->assert_is_true(true);
            return;
        }

        $key = $cache->generate_cache_key('/api/v2/test-delete', 'GET', [], 'admin');

        # Set and verify data exists
        $cache->set($key, ['test' => true]);
        $this->assert_is_true($cache->get($key) !== null);

        # Delete and verify data is gone
        $cache->delete($key);
        $this->assert_is_true($cache->get($key) === null);
    }

    /**
     * Test cache statistics.
     */
    public function test_cache_statistics(): void {
        $cache = new ResponseCache();

        $stats = $cache->get_statistics();

        # Stats should contain expected keys
        $this->assert_is_true(isset($stats['backend']));
        $this->assert_is_true(isset($stats['enabled']));
        $this->assert_is_true(isset($stats['ttl']));
        $this->assert_is_true(in_array($stats['backend'], ['apcu', 'file']));
    }

    /**
     * Test TTL configuration.
     */
    public function test_cache_ttl(): void {
        $cache = new ResponseCache();

        $ttl = $cache->get_ttl();

        # TTL should be a positive integer
        $this->assert_is_true($ttl > 0);
        $this->assert_is_true($ttl <= 3600); # Max is 1 hour
    }
}
