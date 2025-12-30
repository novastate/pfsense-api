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

/**
 * Handles logging of API audit events.
 * Logs all API requests and responses for compliance and debugging.
 */
class AuditLogger {
    use BaseTraits;

    /**
     * @var string $log_dir Directory for audit log files.
     */
    private const LOG_DIR = '/var/log/restapi';

    /**
     * @var string $log_file Current audit log file.
     */
    private const LOG_FILE = '/var/log/restapi/audit.log';

    /**
     * @var int $max_log_size Maximum log file size in bytes (10MB).
     */
    private const MAX_LOG_SIZE = 10485760;

    /**
     * @var int $max_log_files Maximum number of rotated log files to keep.
     */
    private const MAX_LOG_FILES = 10;

    /**
     * @var array $sensitive_fields Fields that should be masked in logs.
     */
    private const SENSITIVE_FIELDS = [
        'password',
        'secret',
        'key',
        'token',
        'private_key',
        'psk',
        'passphrase',
        'auth_pass',
        'prv',
    ];

    /**
     * @var string $request_id Unique identifier for this request.
     */
    private string $request_id;

    /**
     * @var float $start_time Request start time for duration calculation.
     */
    private float $start_time;

    /**
     * Constructs a new AuditLogger instance.
     * @param string|null $request_id Optional request ID. If not provided, a new UUID will be generated.
     */
    public function __construct(?string $request_id = null) {
        $this->request_id = $request_id ?? $this->generate_request_id();
        $this->start_time = microtime(true);
        $this->ensure_log_dir();
    }

    /**
     * Sets the request ID for this logger instance.
     * @param string $request_id The request ID to use.
     */
    public function set_request_id(string $request_id): void {
        $this->request_id = $request_id;
    }

    /**
     * Logs an API audit event.
     * @param string $action The action performed (CREATE, READ, UPDATE, DELETE).
     * @param string $endpoint The API endpoint URL.
     * @param string $method The HTTP method (GET, POST, PATCH, PUT, DELETE).
     * @param string|null $resource The resource type (e.g., FirewallRule).
     * @param mixed $resource_id The resource ID if applicable.
     * @param string $user The username who performed the action.
     * @param string $ip_address The client IP address.
     * @param int $status_code The HTTP response status code.
     * @param array $request_data The request data (will be sanitized).
     * @param array $response_data The response data (will be sanitized).
     * @param array $changes Before/after changes for UPDATE operations.
     */
    public function log(
        string $action,
        string $endpoint,
        string $method,
        ?string $resource = null,
        mixed $resource_id = null,
        string $user = 'anonymous',
        string $ip_address = '0.0.0.0',
        int $status_code = 200,
        array $request_data = [],
        array $response_data = [],
        array $changes = [],
    ): void {
        # Check if audit logging is enabled
        if (!$this->is_enabled()) {
            return;
        }

        # Calculate request duration
        $duration_ms = round((microtime(true) - $this->start_time) * 1000, 2);

        # Sanitize sensitive data
        $sanitized_request = $this->sanitize_data($request_data);
        $sanitized_response = $this->sanitize_data($response_data);
        $sanitized_changes = $this->sanitize_data($changes);

        # Build the log entry
        $log_entry = [
            'timestamp' => date('c'),
            'request_id' => $this->request_id,
            'action' => $action,
            'method' => $method,
            'endpoint' => $endpoint,
            'resource' => $resource,
            'resource_id' => $resource_id,
            'user' => $user,
            'ip_address' => $ip_address,
            'status_code' => $status_code,
            'duration_ms' => $duration_ms,
            'request' => $sanitized_request ?: null,
            'response_summary' => $this->summarize_response($sanitized_response),
            'changes' => $sanitized_changes ?: null,
        ];

        # Remove null values to keep logs cleaner
        $log_entry = array_filter($log_entry, fn($v) => $v !== null);

        # Write to log file
        $this->write_log($log_entry);

        # Also log to syslog for integration with external systems
        $this->log_to_syslog($log_entry);
    }

    /**
     * Logs a quick summary for GET requests (less verbose).
     * @param string $endpoint The API endpoint.
     * @param string $method The HTTP method.
     * @param string $user The username.
     * @param string $ip_address The client IP.
     * @param int $status_code The response status code.
     */
    public function log_read(
        string $endpoint,
        string $method,
        string $user,
        string $ip_address,
        int $status_code,
    ): void {
        if (!$this->is_enabled() || !$this->should_log_reads()) {
            return;
        }

        $this->log(
            action: 'READ',
            endpoint: $endpoint,
            method: $method,
            user: $user,
            ip_address: $ip_address,
            status_code: $status_code,
        );
    }

    /**
     * Gets the current request ID.
     * @return string The request ID.
     */
    public function get_request_id(): string {
        return $this->request_id;
    }

    /**
     * Checks if audit logging is enabled.
     * @return bool True if audit logging is enabled.
     */
    private function is_enabled(): bool {
        try {
            $settings = RESTAPISettings::get_pkg_config();
            return ($settings['audit_logging'] ?? 'disabled') === 'enabled';
        } catch (\Exception $e) {
            return false;
        }
    }

    /**
     * Checks if READ operations should be logged.
     * @return bool True if read logging is enabled.
     */
    private function should_log_reads(): bool {
        try {
            $settings = RESTAPISettings::get_pkg_config();
            return ($settings['audit_log_reads'] ?? 'disabled') === 'enabled';
        } catch (\Exception $e) {
            return false;
        }
    }

    /**
     * Generates a unique request ID (UUID v4).
     * @return string The generated UUID.
     */
    private function generate_request_id(): string {
        $data = random_bytes(16);
        $data[6] = chr(ord($data[6]) & 0x0f | 0x40);
        $data[8] = chr(ord($data[8]) & 0x3f | 0x80);
        return vsprintf('%s%s-%s-%s-%s-%s%s%s', str_split(bin2hex($data), 4));
    }

    /**
     * Sanitizes data by masking sensitive fields.
     * @param array $data The data to sanitize.
     * @return array The sanitized data.
     */
    private function sanitize_data(array $data): array {
        $sanitized = [];

        foreach ($data as $key => $value) {
            $lower_key = strtolower((string) $key);

            # Check if this is a sensitive field
            $is_sensitive = false;
            foreach (self::SENSITIVE_FIELDS as $sensitive) {
                if (str_contains($lower_key, $sensitive)) {
                    $is_sensitive = true;
                    break;
                }
            }

            if ($is_sensitive) {
                $sanitized[$key] = '[REDACTED]';
            } elseif (is_array($value)) {
                $sanitized[$key] = $this->sanitize_data($value);
            } else {
                $sanitized[$key] = $value;
            }
        }

        return $sanitized;
    }

    /**
     * Creates a summary of the response for logging.
     * @param array $response The full response data.
     * @return array|null A summary of the response.
     */
    private function summarize_response(array $response): ?array {
        if (empty($response)) {
            return null;
        }

        $summary = [];

        # Include status-related fields
        if (isset($response['code'])) {
            $summary['code'] = $response['code'];
        }
        if (isset($response['status'])) {
            $summary['status'] = $response['status'];
        }
        if (isset($response['response_id'])) {
            $summary['response_id'] = $response['response_id'];
        }
        if (isset($response['message'])) {
            $summary['message'] = substr($response['message'], 0, 200);
        }

        # Include count if data is an array
        if (isset($response['data']) && is_array($response['data'])) {
            $summary['data_count'] = count($response['data']);
        }

        return $summary ?: null;
    }

    /**
     * Ensures the log directory exists.
     */
    private function ensure_log_dir(): void {
        if (!is_dir(self::LOG_DIR)) {
            mkdir(self::LOG_DIR, 0750, true);
        }
    }

    /**
     * Writes a log entry to the audit log file.
     * @param array $entry The log entry to write.
     */
    private function write_log(array $entry): void {
        # Rotate log if needed
        $this->rotate_log_if_needed();

        # Write the log entry
        $line = json_encode($entry, JSON_UNESCAPED_SLASHES) . "\n";
        file_put_contents(self::LOG_FILE, $line, FILE_APPEND | LOCK_EX);
    }

    /**
     * Rotates the log file if it exceeds the maximum size.
     */
    private function rotate_log_if_needed(): void {
        if (!file_exists(self::LOG_FILE)) {
            return;
        }

        if (filesize(self::LOG_FILE) < self::MAX_LOG_SIZE) {
            return;
        }

        # Rotate existing log files
        for ($i = self::MAX_LOG_FILES - 1; $i >= 1; $i--) {
            $old_file = self::LOG_FILE . '.' . $i;
            $new_file = self::LOG_FILE . '.' . ($i + 1);
            if (file_exists($old_file)) {
                if ($i === self::MAX_LOG_FILES - 1) {
                    unlink($old_file);
                } else {
                    rename($old_file, $new_file);
                }
            }
        }

        # Rotate current log file
        rename(self::LOG_FILE, self::LOG_FILE . '.1');
    }

    /**
     * Logs to syslog for external monitoring integration.
     * @param array $entry The log entry.
     */
    private function log_to_syslog(array $entry): void {
        $message = sprintf(
            '[%s] %s %s %s user=%s ip=%s status=%d duration=%dms',
            $entry['request_id'],
            $entry['action'],
            $entry['method'],
            $entry['endpoint'],
            $entry['user'],
            $entry['ip_address'],
            $entry['status_code'],
            $entry['duration_ms']
        );

        openlog('restapi-audit', LOG_PID, LOG_LOCAL0);
        syslog(LOG_INFO, $message);
        closelog();
    }

    /**
     * Reads audit log entries with optional filtering.
     * @param int $limit Maximum number of entries to return.
     * @param int $offset Number of entries to skip.
     * @param array $filters Optional filters (user, ip_address, action, status_code, etc.).
     * @return array Array of log entries.
     */
    public static function read_logs(int $limit = 100, int $offset = 0, array $filters = []): array {
        $entries = [];

        if (!file_exists(self::LOG_FILE)) {
            return $entries;
        }

        # Read log file in reverse order (newest first)
        $lines = file(self::LOG_FILE, FILE_IGNORE_NEW_LINES | FILE_SKIP_EMPTY_LINES);
        if ($lines === false) {
            return $entries;
        }

        $lines = array_reverse($lines);
        $count = 0;
        $skipped = 0;

        foreach ($lines as $line) {
            $entry = json_decode($line, true);
            if (!$entry) {
                continue;
            }

            # Apply filters
            if (!self::matches_filters($entry, $filters)) {
                continue;
            }

            # Handle offset
            if ($skipped < $offset) {
                $skipped++;
                continue;
            }

            $entries[] = $entry;
            $count++;

            if ($count >= $limit) {
                break;
            }
        }

        return $entries;
    }

    /**
     * Checks if a log entry matches the given filters.
     * @param array $entry The log entry.
     * @param array $filters The filters to apply.
     * @return bool True if entry matches all filters.
     */
    private static function matches_filters(array $entry, array $filters): bool {
        foreach ($filters as $key => $value) {
            if (!isset($entry[$key])) {
                return false;
            }

            if ($entry[$key] !== $value) {
                return false;
            }
        }

        return true;
    }

    /**
     * Gets the total count of audit log entries.
     * @param array $filters Optional filters.
     * @return int The count of entries.
     */
    public static function count_logs(array $filters = []): int {
        if (!file_exists(self::LOG_FILE)) {
            return 0;
        }

        if (empty($filters)) {
            # Quick count without parsing
            $lines = file(self::LOG_FILE, FILE_IGNORE_NEW_LINES | FILE_SKIP_EMPTY_LINES);
            return $lines === false ? 0 : count($lines);
        }

        # Count with filters
        $count = 0;
        $handle = fopen(self::LOG_FILE, 'r');
        if ($handle === false) {
            return 0;
        }

        while (($line = fgets($handle)) !== false) {
            $entry = json_decode(trim($line), true);
            if ($entry && self::matches_filters($entry, $filters)) {
                $count++;
            }
        }

        fclose($handle);
        return $count;
    }

    /**
     * Clears old audit log entries.
     * @param int $days_to_keep Number of days of logs to keep.
     */
    public static function cleanup_logs(int $days_to_keep = 90): void {
        if (!file_exists(self::LOG_FILE)) {
            return;
        }

        $cutoff = strtotime("-{$days_to_keep} days");
        $temp_file = self::LOG_FILE . '.tmp';

        $source = fopen(self::LOG_FILE, 'r');
        $dest = fopen($temp_file, 'w');

        if ($source === false || $dest === false) {
            return;
        }

        while (($line = fgets($source)) !== false) {
            $entry = json_decode(trim($line), true);
            if ($entry && isset($entry['timestamp'])) {
                $entry_time = strtotime($entry['timestamp']);
                if ($entry_time >= $cutoff) {
                    fwrite($dest, $line);
                }
            }
        }

        fclose($source);
        fclose($dest);

        rename($temp_file, self::LOG_FILE);
    }
}
