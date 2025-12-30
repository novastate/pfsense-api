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
use RESTAPI\Responses\ServerError;

/**
 * Defines an Endpoint for creating and downloading pfSense configuration backups.
 */
class SystemBackupEndpoint extends Endpoint {
    public function __construct() {
        $this->url = '/api/v2/system/backup';
        $this->model_name = 'RESTAPISettings';
        $this->tag = 'SYSTEM';
        $this->request_method_options = ['GET', 'POST'];
        $this->get_help_text = 'Lists available backups or downloads a specific backup.';
        $this->post_help_text = 'Creates a new configuration backup.';
        parent::__construct();
    }

    /**
     * GET handler - list available backups or download specific backup.
     */
    protected function get(): Model|ModelSet {
        # Check if a specific backup is requested
        $backup_id = $this->request_data['id'] ?? null;

        if ($backup_id) {
            # Download specific backup
            return $this->download_backup($backup_id);
        }

        # List available backups
        $backups = $this->list_backups();

        # Return JSON response directly
        header('Content-Type: application/json');
        http_response_code(200);
        echo json_encode([
            'code' => 200,
            'status' => 'ok',
            'response_id' => 'BACKUPS_RETRIEVED',
            'message' => 'Available backups retrieved successfully',
            'data' => ['backups' => $backups],
        ]);
        exit();
    }

    /**
     * POST handler - create new backup.
     */
    protected function post(): Model|ModelSet {
        $description = $this->request_data['description'] ?? 'API backup';
        $encrypt = $this->request_data['encrypt'] ?? false;
        $password = $this->request_data['password'] ?? null;

        # Validate encryption parameters
        if ($encrypt && empty($password)) {
            throw new \RESTAPI\Responses\ValidationError(
                message: 'Password is required when encryption is enabled.',
                response_id: 'BACKUP_PASSWORD_REQUIRED',
            );
        }

        # Create the backup
        $backup_data = $this->create_backup($description, $encrypt, $password);

        # Return JSON response directly
        header('Content-Type: application/json');
        http_response_code(200);
        echo json_encode([
            'code' => 200,
            'status' => 'ok',
            'response_id' => 'BACKUP_CREATED',
            'message' => 'Backup created successfully',
            'data' => $backup_data,
        ]);
        exit();
    }

    /**
     * Lists available configuration backups.
     * @return array List of backup metadata.
     */
    private function list_backups(): array {
        $backup_dir = '/cf/conf/backup/';
        $backups = [];

        if (!is_dir($backup_dir)) {
            return $backups;
        }

        $files = glob($backup_dir . 'config-*.xml');

        foreach ($files as $file) {
            $filename = basename($file);
            $stat = stat($file);

            $backups[] = [
                'id' => md5($filename),
                'filename' => $filename,
                'size' => $stat['size'],
                'created_at' => date('c', $stat['mtime']),
                'description' => $this->extract_backup_description($file),
            ];
        }

        # Sort by creation time (newest first)
        usort($backups, fn($a, $b) => strtotime($b['created_at']) - strtotime($a['created_at']));

        return $backups;
    }

    /**
     * Creates a new configuration backup.
     * @param string $description Backup description.
     * @param bool $encrypt Whether to encrypt the backup.
     * @param string|null $password Encryption password.
     * @return array Backup metadata.
     */
    private function create_backup(string $description, bool $encrypt, ?string $password): array {
        global $config;

        # Generate backup filename
        $timestamp = date('YmdHis');
        $filename = "config-{$timestamp}.xml";
        $backup_path = "/cf/conf/backup/{$filename}";

        # Create backup directory if it doesn't exist
        if (!is_dir('/cf/conf/backup/')) {
            mkdir('/cf/conf/backup/', 0755, true);
        }

        # Generate backup content
        $config_content = file_get_contents('/cf/conf/config.xml');

        if ($config_content === false) {
            throw new ServerError(
                message: 'Failed to read configuration file.',
                response_id: 'BACKUP_READ_ERROR',
            );
        }

        # Add backup metadata
        $config_content = $this->add_backup_metadata($config_content, $description);

        # Encrypt if requested
        if ($encrypt && $password) {
            $config_content = $this->encrypt_backup($config_content, $password);
            $filename = str_replace('.xml', '.enc', $filename);
            $backup_path = str_replace('.xml', '.enc', $backup_path);
        }

        # Write backup file
        if (file_put_contents($backup_path, $config_content) === false) {
            throw new ServerError(
                message: 'Failed to write backup file.',
                response_id: 'BACKUP_WRITE_ERROR',
            );
        }

        return [
            'id' => md5(basename($backup_path)),
            'filename' => basename($backup_path),
            'path' => $backup_path,
            'size' => filesize($backup_path),
            'created_at' => date('c'),
            'description' => $description,
            'encrypted' => $encrypt,
        ];
    }

    /**
     * Downloads a specific backup.
     * @param string $backup_id The backup ID (MD5 hash of filename).
     * @return Model|ModelSet
     */
    private function download_backup(string $backup_id): Model|ModelSet {
        $backup_dir = '/cf/conf/backup/';
        $files = glob($backup_dir . 'config-*');

        foreach ($files as $file) {
            if (md5(basename($file)) === $backup_id) {
                $content = file_get_contents($file);
                $encoded = base64_encode($content);

                # Return JSON response directly
                header('Content-Type: application/json');
                http_response_code(200);
                echo json_encode([
                    'code' => 200,
                    'status' => 'ok',
                    'response_id' => 'BACKUP_DOWNLOADED',
                    'message' => 'Backup retrieved successfully',
                    'data' => [
                        'filename' => basename($file),
                        'content_base64' => $encoded,
                        'size' => strlen($content),
                    ],
                ]);
                exit();
            }
        }

        throw new \RESTAPI\Responses\NotFoundError(
            message: "Backup with ID '$backup_id' not found.",
            response_id: 'BACKUP_NOT_FOUND',
        );
    }

    /**
     * Extracts description from backup file.
     * @param string $file The backup file path.
     * @return string The description or empty string.
     */
    private function extract_backup_description(string $file): string {
        $content = file_get_contents($file, length: 2048);
        if (preg_match('/<description>(.*?)<\/description>/s', $content, $matches)) {
            return htmlspecialchars_decode($matches[1]);
        }
        return '';
    }

    /**
     * Adds backup metadata to config content.
     * @param string $content The config content.
     * @param string $description The backup description.
     * @return string Modified content.
     */
    private function add_backup_metadata(string $content, string $description): string {
        $metadata = "\n<!-- API Backup: " . htmlspecialchars($description) . " -->\n";
        $metadata .= "<!-- Created: " . date('c') . " -->\n";

        # Insert after XML declaration
        $content = preg_replace('/(<\?xml[^>]+\?>)/', "$1\n$metadata", $content);
        return $content;
    }

    /**
     * Encrypts backup content using OpenSSL.
     * @param string $content The content to encrypt.
     * @param string $password The encryption password.
     * @return string Encrypted content.
     */
    private function encrypt_backup(string $content, string $password): string {
        $iv = openssl_random_pseudo_bytes(16);
        $encrypted = openssl_encrypt($content, 'aes-256-cbc', $password, OPENSSL_RAW_DATA, $iv);

        if ($encrypted === false) {
            throw new ServerError(
                message: 'Failed to encrypt backup.',
                response_id: 'BACKUP_ENCRYPTION_ERROR',
            );
        }

        # Prepend IV to encrypted content and base64 encode
        return base64_encode($iv . $encrypted);
    }
}
