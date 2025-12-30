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

/**
 * Defines an Endpoint for DNS lookup diagnostics.
 */
class DiagnosticsDNSLookupEndpoint extends Endpoint {
    public function __construct() {
        $this->url = '/api/v2/diagnostics/dns_lookup';
        $this->model_name = 'RESTAPISettings';
        $this->tag = 'DIAGNOSTICS';
        $this->request_method_options = ['POST'];
        $this->post_help_text = 'Performs a DNS lookup for a specified hostname.';
        parent::__construct();
    }

    /**
     * POST handler - perform DNS lookup.
     */
    protected function post(): Model|ModelSet {
        $host = $this->request_data['host'] ?? null;
        $type = strtoupper($this->request_data['type'] ?? 'A');
        $server = $this->request_data['server'] ?? null;

        if (empty($host)) {
            throw new ValidationError(
                message: 'Host parameter is required.',
                response_id: 'DNS_LOOKUP_HOST_REQUIRED',
            );
        }

        # Validate hostname format
        if (!$this->is_valid_hostname($host)) {
            throw new ValidationError(
                message: 'Invalid hostname format.',
                response_id: 'DNS_LOOKUP_INVALID_HOST',
            );
        }

        # Validate record type
        $valid_types = ['A', 'AAAA', 'MX', 'NS', 'TXT', 'CNAME', 'SOA', 'PTR', 'SRV', 'ANY'];
        if (!in_array($type, $valid_types, true)) {
            throw new ValidationError(
                message: "Invalid record type. Valid types: " . implode(', ', $valid_types),
                response_id: 'DNS_LOOKUP_INVALID_TYPE',
            );
        }

        # Validate server if specified
        if ($server !== null && !filter_var($server, FILTER_VALIDATE_IP)) {
            throw new ValidationError(
                message: 'Invalid DNS server. Must be a valid IP address.',
                response_id: 'DNS_LOOKUP_INVALID_SERVER',
            );
        }

        # Perform lookup
        $result = $this->perform_lookup($host, $type, $server);

        # Return JSON response directly
        header('Content-Type: application/json');
        http_response_code(200);
        echo json_encode([
            'code' => 200,
            'status' => 'ok',
            'response_id' => 'DNS_LOOKUP_COMPLETED',
            'message' => 'DNS lookup completed',
            'data' => $result,
        ]);
        exit();
    }

    /**
     * Validates hostname format.
     * @param string $host The hostname to validate.
     * @return bool True if valid.
     */
    private function is_valid_hostname(string $host): bool {
        # Allow IP addresses for PTR lookups
        if (filter_var($host, FILTER_VALIDATE_IP)) {
            return true;
        }

        # Validate hostname
        return preg_match('/^[a-zA-Z0-9]([a-zA-Z0-9\-]{0,61}[a-zA-Z0-9])?(\.[a-zA-Z0-9]([a-zA-Z0-9\-]{0,61}[a-zA-Z0-9])?)*$/', $host) === 1;
    }

    /**
     * Performs the DNS lookup.
     * @param string $host Hostname to lookup.
     * @param string $type Record type.
     * @param string|null $server DNS server to use.
     * @return array Lookup results.
     */
    private function perform_lookup(string $host, string $type, ?string $server): array {
        $start_time = microtime(true);

        $result = [
            'host' => $host,
            'type' => $type,
            'server' => $server,
            'records' => [],
            'query_time_ms' => 0,
            'success' => true,
        ];

        # Use drill (available on FreeBSD/pfSense) instead of dig
        $cmd = '/usr/bin/drill';
        $cmd .= ' ' . escapeshellarg($host);
        $cmd .= ' ' . escapeshellarg($type);

        if ($server !== null) {
            $cmd .= ' @' . escapeshellarg($server);
        }

        $cmd .= ' 2>&1';

        $output = [];
        $return_code = 0;
        exec($cmd, $output, $return_code);

        $result['query_time_ms'] = round((microtime(true) - $start_time) * 1000, 2);
        $result['raw_output'] = implode("\n", $output);

        # Parse drill output - look for ANSWER SECTION
        $in_answer_section = false;
        foreach ($output as $line) {
            $line = trim($line);

            # Detect ANSWER SECTION
            if (str_contains($line, 'ANSWER SECTION')) {
                $in_answer_section = true;
                continue;
            }

            # End of answer section (empty line or new section)
            if ($in_answer_section && (empty($line) || str_contains($line, 'SECTION'))) {
                $in_answer_section = false;
                continue;
            }

            # Parse query time
            if (preg_match('/Query time: (\d+) msec/', $line, $matches)) {
                $result['query_time_ms'] = (int) $matches[1];
            }

            # Parse server used
            if (preg_match('/SERVER: ([^\s]+)/', $line, $matches)) {
                $result['server_used'] = trim($matches[1]);
            }

            # Parse record line in answer section
            if ($in_answer_section && !str_starts_with($line, ';')) {
                $record = $this->parse_record_line($line);
                if ($record !== null) {
                    $result['records'][] = $record;
                }
            }
        }

        if (empty($result['records'])) {
            $result['success'] = false;
            $result['message'] = 'No records found';
        }

        return $result;
    }

    /**
     * Parses a DNS record line from dig output.
     * @param string $line The line to parse.
     * @return array|null Parsed record or null.
     */
    private function parse_record_line(string $line): ?array {
        # Format: name ttl class type data
        $parts = preg_split('/\s+/', $line, 5);

        if (count($parts) < 5) {
            return null;
        }

        $record = [
            'name' => rtrim($parts[0], '.'),
            'ttl' => (int) $parts[1],
            'class' => $parts[2],
            'type' => $parts[3],
            'data' => $parts[4],
        ];

        # Parse specific record types for structured data
        switch ($record['type']) {
            case 'A':
            case 'AAAA':
                $record['address'] = $record['data'];
                break;

            case 'MX':
                if (preg_match('/^(\d+)\s+(.+)$/', $record['data'], $matches)) {
                    $record['priority'] = (int) $matches[1];
                    $record['exchange'] = rtrim($matches[2], '.');
                }
                break;

            case 'NS':
            case 'CNAME':
            case 'PTR':
                $record['target'] = rtrim($record['data'], '.');
                break;

            case 'TXT':
                # Remove surrounding quotes
                $record['text'] = trim($record['data'], '"');
                break;

            case 'SOA':
                $soa_parts = preg_split('/\s+/', $record['data']);
                if (count($soa_parts) >= 7) {
                    $record['mname'] = rtrim($soa_parts[0], '.');
                    $record['rname'] = rtrim($soa_parts[1], '.');
                    $record['serial'] = (int) $soa_parts[2];
                    $record['refresh'] = (int) $soa_parts[3];
                    $record['retry'] = (int) $soa_parts[4];
                    $record['expire'] = (int) $soa_parts[5];
                    $record['minimum'] = (int) $soa_parts[6];
                }
                break;

            case 'SRV':
                if (preg_match('/^(\d+)\s+(\d+)\s+(\d+)\s+(.+)$/', $record['data'], $matches)) {
                    $record['priority'] = (int) $matches[1];
                    $record['weight'] = (int) $matches[2];
                    $record['port'] = (int) $matches[3];
                    $record['target'] = rtrim($matches[4], '.');
                }
                break;
        }

        return $record;
    }
}
