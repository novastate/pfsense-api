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

namespace RESTAPI\Endpoints;

require_once 'RESTAPI/autoloader.inc';

use RESTAPI\Core\Endpoint;
use RESTAPI\Core\Model;
use RESTAPI\Core\ModelSet;


use RESTAPI\Responses\ValidationError;
use RESTAPI\Responses\NotFoundError;
use RESTAPI\Responses\ServerError;

/**
 * Defines an Endpoint for restoring pfSense configuration from backups.
 */
class SystemBackupRestoreEndpoint extends Endpoint {
    public function __construct() {
        $this->url = '/api/v2/system/backup/restore';
        $this->model_name = 'RESTAPISettings';
        $this->tag = 'SYSTEM';
        $this->request_method_options = ['POST'];
        $this->post_help_text = 'Restores configuration from a backup. Can restore from existing backup by ID or upload new config.';
        parent::__construct();
    }

    /**
     * POST handler - restore from backup.
     */
    protected function post(): Model|ModelSet {
        $backup_id = $this->request_data['id'] ?? null;
        $config_base64 = $this->request_data['config_base64'] ?? null;
        $password = $this->request_data['password'] ?? null;
        $reboot = (bool) ($this->request_data['reboot'] ?? true);
        $areas = $this->request_data['areas'] ?? null; # Optional: restore specific areas only

        # Either backup_id or config_base64 must be provided
        if (empty($backup_id) && empty($config_base64)) {
            throw new ValidationError(
                message: 'Either backup ID or config_base64 content must be provided.',
                response_id: 'RESTORE_NO_SOURCE',
            );
        }

        # Get config content
        if (!empty($backup_id)) {
            $config_content = $this->get_backup_by_id($backup_id);
        } else {
            $config_content = base64_decode($config_base64, strict: true);
            if ($config_content === false) {
                throw new ValidationError(
                    message: 'Invalid base64 encoded configuration.',
                    response_id: 'RESTORE_INVALID_BASE64',
                );
            }
        }

        # Check if encrypted and decrypt if needed
        if ($this->is_encrypted($config_content)) {
            if (empty($password)) {
                throw new ValidationError(
                    message: 'Password is required for encrypted backup.',
                    response_id: 'RESTORE_PASSWORD_REQUIRED',
                );
            }
            $config_content = $this->decrypt_backup($config_content, $password);
        }

        # Validate XML structure
        if (!$this->validate_config($config_content)) {
            throw new ValidationError(
                message: 'Invalid configuration file. Must be valid pfSense XML config.',
                response_id: 'RESTORE_INVALID_CONFIG',
            );
        }

        # Create backup of current config before restore
        $backup_before = $this->create_pre_restore_backup();

        # Perform restore
        $result = $this->restore_config($config_content, $areas);

        $response_data = [
            'restored' => true,
            'backup_before_restore' => $backup_before,
            'areas_restored' => $areas ?? 'all',
            'reboot_scheduled' => $reboot,
        ];

        # Schedule reboot if requested
        if ($reboot) {
            $this->schedule_reboot();
            $response_data['message'] = 'Configuration restored. System will reboot in 10 seconds.';
        } else {
            $response_data['message'] = 'Configuration restored. Manual reboot recommended.';
        }

        # Return JSON response directly
        header('Content-Type: application/json');
        http_response_code(200);
        echo json_encode([
            'code' => 200,
            'status' => 'ok',
            'response_id' => 'RESTORE_COMPLETED',
            'message' => $response_data['message'],
            'data' => $response_data,
        ]);
        exit();
    }

    /**
     * Gets backup content by ID.
     * @param string $backup_id The backup ID (MD5 hash of filename).
     * @return string The backup content.
     */
    private function get_backup_by_id(string $backup_id): string {
        $backup_dir = '/cf/conf/backup/';
        $files = glob($backup_dir . 'config-*');

        foreach ($files as $file) {
            if (md5(basename($file)) === $backup_id) {
                $content = file_get_contents($file);
                if ($content === false) {
                    throw new ServerError(
                        message: 'Failed to read backup file.',
                        response_id: 'RESTORE_READ_ERROR',
                    );
                }
                return $content;
            }
        }

        throw new NotFoundError(
            message: "Backup with ID '$backup_id' not found.",
            response_id: 'RESTORE_BACKUP_NOT_FOUND',
        );
    }

    /**
     * Checks if content is encrypted.
     * @param string $content The content to check.
     * @return bool True if encrypted.
     */
    private function is_encrypted(string $content): bool {
        # Check if it looks like base64 encoded binary (our encryption format)
        if (base64_decode($content, strict: true) !== false) {
            $decoded = base64_decode($content);
            # Check if it doesn't start with XML declaration
            if (!str_starts_with(trim($decoded), '<?xml')) {
                return true;
            }
        }

        return false;
    }

    /**
     * Decrypts backup content.
     * @param string $content The encrypted content.
     * @param string $password The decryption password.
     * @return string The decrypted content.
     */
    private function decrypt_backup(string $content, string $password): string {
        $decoded = base64_decode($content);

        if (strlen($decoded) < 16) {
            throw new ValidationError(
                message: 'Invalid encrypted backup format.',
                response_id: 'RESTORE_INVALID_ENCRYPTED_FORMAT',
            );
        }

        # Extract IV and encrypted data
        $iv = substr($decoded, 0, 16);
        $encrypted = substr($decoded, 16);

        $decrypted = openssl_decrypt($encrypted, 'aes-256-cbc', $password, OPENSSL_RAW_DATA, $iv);

        if ($decrypted === false) {
            throw new ValidationError(
                message: 'Failed to decrypt backup. Check password.',
                response_id: 'RESTORE_DECRYPT_FAILED',
            );
        }

        return $decrypted;
    }

    /**
     * Validates config XML structure.
     * @param string $content The config content.
     * @return bool True if valid.
     */
    private function validate_config(string $content): bool {
        # Suppress XML errors
        $prev = libxml_use_internal_errors(true);

        $xml = simplexml_load_string($content);

        libxml_clear_errors();
        libxml_use_internal_errors($prev);

        if ($xml === false) {
            return false;
        }

        # Check for required pfSense config sections
        if (!isset($xml->version) || !isset($xml->system)) {
            return false;
        }

        return true;
    }

    /**
     * Creates a backup before restore.
     * @return array Backup info.
     */
    private function create_pre_restore_backup(): array {
        $timestamp = date('YmdHis');
        $filename = "config-pre-restore-{$timestamp}.xml";
        $backup_path = "/cf/conf/backup/{$filename}";

        # Create backup directory if it doesn't exist
        if (!is_dir('/cf/conf/backup/')) {
            mkdir('/cf/conf/backup/', 0755, true);
        }

        $config_content = file_get_contents('/cf/conf/config.xml');

        if ($config_content === false || file_put_contents($backup_path, $config_content) === false) {
            # Non-fatal, continue with restore
            return ['created' => false, 'error' => 'Failed to create pre-restore backup'];
        }

        return [
            'created' => true,
            'filename' => $filename,
            'id' => md5($filename),
        ];
    }

    /**
     * Restores configuration.
     * @param string $content The config content to restore.
     * @param array|null $areas Specific areas to restore.
     * @return bool True on success.
     */
    private function restore_config(string $content, ?array $areas): bool {
        $config_path = '/cf/conf/config.xml';

        if ($areas !== null && !empty($areas)) {
            # Partial restore - merge specific sections
            $content = $this->merge_config_areas($content, $areas);
        }

        # Write the new config
        if (file_put_contents($config_path, $content) === false) {
            throw new ServerError(
                message: 'Failed to write configuration file.',
                response_id: 'RESTORE_WRITE_ERROR',
            );
        }

        # Clear config cache
        if (function_exists('pfSense_clear_globals')) {
            pfSense_clear_globals();
        }

        return true;
    }

    /**
     * Merges specific config areas from restore content.
     * @param string $restore_content The restore config content.
     * @param array $areas Areas to merge.
     * @return string The merged config.
     */
    private function merge_config_areas(string $restore_content, array $areas): string {
        $restore_xml = simplexml_load_string($restore_content);
        $current_content = file_get_contents('/cf/conf/config.xml');
        $current_xml = simplexml_load_string($current_content);

        if ($restore_xml === false || $current_xml === false) {
            throw new ServerError(
                message: 'Failed to parse configuration XML.',
                response_id: 'RESTORE_PARSE_ERROR',
            );
        }

        $valid_areas = ['interfaces', 'dhcpd', 'filter', 'nat', 'aliases', 'openvpn', 'ipsec', 'system', 'vlans', 'unbound'];

        foreach ($areas as $area) {
            if (!in_array($area, $valid_areas, true)) {
                continue;
            }

            if (isset($restore_xml->$area)) {
                # Remove current area and add from restore
                unset($current_xml->$area);

                # Clone the area from restore to current
                $dom = dom_import_simplexml($current_xml);
                $dom_area = dom_import_simplexml($restore_xml->$area);
                $dom->appendChild($dom->ownerDocument->importNode($dom_area, true));
            }
        }

        return $current_xml->asXML();
    }

    /**
     * Schedules a system reboot.
     */
    private function schedule_reboot(): void {
        # Schedule reboot in 10 seconds
        exec('/bin/sh -c "sleep 10 && /sbin/shutdown -r now" > /dev/null 2>&1 &');
    }
}
