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
use RESTAPI\Responses\NotModifiedError;

/**
 * Handles in-memory caching for API responses with APCu support and ETag handling.
 * Provides conditional request support via If-None-Match headers.
 */
class ResponseCache {
    use BaseTraits;

    /**
     * @var string $cache_dir Directory for file-based cache fallback.
     */
    private const CACHE_DIR = '/var/cache/restapi';

    /**
     * @var int $default_ttl Default cache TTL in seconds (5 minutes).
     */
    private const DEFAULT_TTL = 300;

    /**
     * @var string $cache_prefix Prefix for cache keys to avoid collisions.
     */
    private const CACHE_PREFIX = 'restapi_';

    /**
     * @var bool $apcu_available Whether APCu extension is available.
     */
    private bool $apcu_available;

    /**
     * Constructs a new ResponseCache instance.
     */
    public function __construct() {
        $this->apcu_available = extension_loaded('apcu') && apcu_enabled();
        $this->ensure_cache_dir();
    }

    /**
     * Checks if response caching is enabled in settings.
     * @return bool True if caching is enabled.
     */
    public function is_enabled(): bool {
        try {
            $settings = RESTAPISettings::get_pkg_config();
            return ($settings['response_caching'] ?? 'disabled') === 'enabled';
        } catch (\Exception $e) {
            return false;
        }
    }

    /**
     * Gets the configured cache TTL.
     * @return int TTL in seconds.
     */
    public function get_ttl(): int {
        try {
            $settings = RESTAPISettings::get_pkg_config();
            return (int) ($settings['cache_ttl'] ?? self::DEFAULT_TTL);
        } catch (\Exception $e) {
            return self::DEFAULT_TTL;
        }
    }

    /**
     * Generates a cache key from the request parameters.
     * @param string $endpoint The API endpoint URL.
     * @param string $method The HTTP method.
     * @param array $params The request parameters.
     * @param string|null $username The authenticated username.
     * @return string The cache key.
     */
    public function generate_cache_key(
        string $endpoint,
        string $method,
        array $params = [],
        ?string $username = null,
    ): string {
        $key_data = [
            'endpoint' => $endpoint,
            'method' => $method,
            'params' => $params,
            'user' => $username,
        ];
        return self::CACHE_PREFIX . md5(json_encode($key_data));
    }

    /**
     * Generates an ETag from response data.
     * @param mixed $data The response data.
     * @return string The ETag value (quoted).
     */
    public function generate_etag(mixed $data): string {
        $hash = md5(json_encode($data));
        return '"' . $hash . '"';
    }

    /**
     * Gets a value from the cache.
     * @param string $key The cache key.
     * @return array|null The cached data with metadata, or null if not found.
     */
    public function get(string $key): ?array {
        if (!$this->is_enabled()) {
            return null;
        }

        if ($this->apcu_available) {
            $data = apcu_fetch($key, $success);
            return $success ? $data : null;
        }

        return $this->get_from_file($key);
    }

    /**
     * Sets a value in the cache.
     * @param string $key The cache key.
     * @param mixed $data The data to cache.
     * @param int|null $ttl Optional TTL override.
     * @return bool True if successful.
     */
    public function set(string $key, mixed $data, ?int $ttl = null): bool {
        if (!$this->is_enabled()) {
            return false;
        }

        $ttl = $ttl ?? $this->get_ttl();
        $etag = $this->generate_etag($data);

        $cache_data = [
            'data' => $data,
            'etag' => $etag,
            'created_at' => time(),
            'expires_at' => time() + $ttl,
        ];

        if ($this->apcu_available) {
            return apcu_store($key, $cache_data, $ttl);
        }

        return $this->set_to_file($key, $cache_data, $ttl);
    }

    /**
     * Deletes a value from the cache.
     * @param string $key The cache key.
     * @return bool True if successful.
     */
    public function delete(string $key): bool {
        if ($this->apcu_available) {
            return apcu_delete($key);
        }

        return $this->delete_from_file($key);
    }

    /**
     * Invalidates all cache entries matching a pattern.
     * @param string $pattern The pattern to match (supports * wildcard).
     * @return int Number of entries invalidated.
     */
    public function invalidate_pattern(string $pattern): int {
        $count = 0;

        if ($this->apcu_available) {
            $iterator = new \APCUIterator('#^' . preg_quote(self::CACHE_PREFIX, '#') . '.*#');
            foreach ($iterator as $entry) {
                $count += apcu_delete($entry['key']) ? 1 : 0;
            }
        } else {
            $count = $this->invalidate_file_cache();
        }

        return $count;
    }

    /**
     * Checks the If-None-Match header and returns 304 if content hasn't changed.
     * @param string $etag The current ETag.
     * @throws NotModifiedError If the content hasn't changed.
     */
    public function check_conditional_request(string $etag): void {
        $if_none_match = $_SERVER['HTTP_IF_NONE_MATCH'] ?? null;

        if ($if_none_match !== null) {
            # Parse multiple ETags (comma-separated)
            $client_etags = array_map('trim', explode(',', $if_none_match));

            # Check if any ETag matches
            foreach ($client_etags as $client_etag) {
                if ($client_etag === $etag || $client_etag === '*') {
                    throw new NotModifiedError();
                }
            }
        }
    }

    /**
     * Sets ETag and Cache-Control headers for a response.
     * @param string $etag The ETag value.
     * @param int|null $max_age Optional max-age override.
     */
    public function set_cache_headers(string $etag, ?int $max_age = null): void {
        $max_age = $max_age ?? $this->get_ttl();

        header('ETag: ' . $etag);
        header('Cache-Control: private, max-age=' . $max_age);
        header('Last-Modified: ' . gmdate('D, d M Y H:i:s', time()) . ' GMT');
    }

    /**
     * Gets cache statistics.
     * @return array Cache statistics.
     */
    public function get_statistics(): array {
        $stats = [
            'backend' => $this->apcu_available ? 'apcu' : 'file',
            'enabled' => $this->is_enabled(),
            'ttl' => $this->get_ttl(),
        ];

        if ($this->apcu_available) {
            $cache_info = apcu_cache_info();
            $stats['hits'] = $cache_info['num_hits'] ?? 0;
            $stats['misses'] = $cache_info['num_misses'] ?? 0;
            $stats['entries'] = $cache_info['num_entries'] ?? 0;
            $stats['memory_size'] = $cache_info['mem_size'] ?? 0;
        } else {
            $stats['entries'] = $this->count_file_cache_entries();
        }

        return $stats;
    }

    /**
     * Ensures the file cache directory exists.
     */
    private function ensure_cache_dir(): void {
        if (!is_dir(self::CACHE_DIR)) {
            mkdir(self::CACHE_DIR, 0750, true);
        }
    }

    /**
     * Gets a value from file cache.
     * @param string $key The cache key.
     * @return array|null The cached data or null.
     */
    private function get_from_file(string $key): ?array {
        $file = $this->get_cache_file_path($key);

        if (!file_exists($file)) {
            return null;
        }

        $content = file_get_contents($file);
        $data = json_decode($content, true);

        if (!$data || !isset($data['expires_at'])) {
            return null;
        }

        # Check if expired
        if (time() > $data['expires_at']) {
            unlink($file);
            return null;
        }

        return $data;
    }

    /**
     * Sets a value to file cache.
     * @param string $key The cache key.
     * @param array $data The data to cache.
     * @param int $ttl TTL in seconds.
     * @return bool True if successful.
     */
    private function set_to_file(string $key, array $data, int $ttl): bool {
        $file = $this->get_cache_file_path($key);
        return file_put_contents($file, json_encode($data), LOCK_EX) !== false;
    }

    /**
     * Deletes a value from file cache.
     * @param string $key The cache key.
     * @return bool True if successful.
     */
    private function delete_from_file(string $key): bool {
        $file = $this->get_cache_file_path($key);

        if (file_exists($file)) {
            return unlink($file);
        }

        return true;
    }

    /**
     * Gets the file path for a cache key.
     * @param string $key The cache key.
     * @return string The file path.
     */
    private function get_cache_file_path(string $key): string {
        return self::CACHE_DIR . '/' . $key . '.json';
    }

    /**
     * Invalidates all file cache entries.
     * @return int Number of entries invalidated.
     */
    private function invalidate_file_cache(): int {
        $count = 0;

        if (!is_dir(self::CACHE_DIR)) {
            return 0;
        }

        $files = glob(self::CACHE_DIR . '/*.json');
        foreach ($files as $file) {
            if (unlink($file)) {
                $count++;
            }
        }

        return $count;
    }

    /**
     * Counts file cache entries.
     * @return int Number of entries.
     */
    private function count_file_cache_entries(): int {
        if (!is_dir(self::CACHE_DIR)) {
            return 0;
        }

        $files = glob(self::CACHE_DIR . '/*.json');
        return count($files);
    }

    /**
     * Cleans up expired file cache entries.
     * @return int Number of entries cleaned.
     */
    public static function cleanup_expired(): int {
        $cache_dir = self::CACHE_DIR;
        $count = 0;

        if (!is_dir($cache_dir)) {
            return 0;
        }

        $files = glob($cache_dir . '/*.json');
        foreach ($files as $file) {
            $content = file_get_contents($file);
            $data = json_decode($content, true);

            if (!$data || !isset($data['expires_at']) || time() > $data['expires_at']) {
                if (unlink($file)) {
                    $count++;
                }
            }
        }

        return $count;
    }
}
