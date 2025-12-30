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
 * Defines an Endpoint for running ping diagnostics.
 */
class DiagnosticsPingEndpoint extends Endpoint {
    public function __construct() {
        $this->url = '/api/v2/diagnostics/ping';
        $this->model_name = 'RESTAPISettings';
        $this->tag = 'DIAGNOSTICS';
        $this->request_method_options = ['POST'];
        $this->post_help_text = 'Runs a ping test to a specified host.';
        parent::__construct();
    }

    /**
     * POST handler - run ping test.
     */
    protected function post(): Model|ModelSet {
        # Validate required parameters
        $host = $this->request_data['host'] ?? null;
        $count = min((int) ($this->request_data['count'] ?? 4), 20); # Max 20 pings
        $source_ip = $this->request_data['source_ip'] ?? null;
        $interface = $this->request_data['interface'] ?? null;

        if (empty($host)) {
            throw new ValidationError(
                message: 'Host parameter is required.',
                response_id: 'PING_HOST_REQUIRED',
            );
        }

        # Validate host (IP or hostname)
        if (!$this->is_valid_host($host)) {
            throw new ValidationError(
                message: 'Invalid host. Must be a valid IP address or hostname.',
                response_id: 'PING_INVALID_HOST',
            );
        }

        # Run ping
        $result = $this->run_ping($host, $count, $source_ip, $interface);

        # Return JSON response directly
        header('Content-Type: application/json');
        http_response_code(200);
        echo json_encode([
            'code' => 200,
            'status' => 'ok',
            'response_id' => 'PING_COMPLETED',
            'message' => 'Ping test completed',
            'data' => $result,
        ]);
        exit();
    }

    /**
     * Validates host parameter.
     * @param string $host The host to validate.
     * @return bool True if valid.
     */
    private function is_valid_host(string $host): bool {
        # Check if it's a valid IP
        if (filter_var($host, FILTER_VALIDATE_IP)) {
            return true;
        }

        # Check if it's a valid hostname
        if (preg_match('/^[a-zA-Z0-9]([a-zA-Z0-9\-]{0,61}[a-zA-Z0-9])?(\.[a-zA-Z0-9]([a-zA-Z0-9\-]{0,61}[a-zA-Z0-9])?)*$/', $host)) {
            return true;
        }

        return false;
    }

    /**
     * Runs ping command and parses results.
     * @param string $host Target host.
     * @param int $count Number of pings.
     * @param string|null $source_ip Source IP.
     * @param string|null $interface Source interface.
     * @return array Ping results.
     */
    private function run_ping(string $host, int $count, ?string $source_ip, ?string $interface): array {
        # Build command
        $cmd = '/sbin/ping';

        # Detect IPv6
        if (filter_var($host, FILTER_VALIDATE_IP, FILTER_FLAG_IPV6)) {
            $cmd = '/sbin/ping6';
        }

        $cmd .= ' -c ' . escapeshellarg((string) $count);

        if ($source_ip && filter_var($source_ip, FILTER_VALIDATE_IP)) {
            $cmd .= ' -S ' . escapeshellarg($source_ip);
        }

        $cmd .= ' ' . escapeshellarg($host);
        $cmd .= ' 2>&1';

        # Execute ping
        $output = [];
        $return_code = 0;
        exec($cmd, $output, $return_code);

        # Parse output
        return $this->parse_ping_output($output, $host, $return_code);
    }

    /**
     * Parses ping command output.
     * @param array $output Command output lines.
     * @param string $host Target host.
     * @param int $return_code Command return code.
     * @return array Parsed results.
     */
    private function parse_ping_output(array $output, string $host, int $return_code): array {
        $result = [
            'host' => $host,
            'success' => $return_code === 0,
            'packets_transmitted' => 0,
            'packets_received' => 0,
            'packet_loss_percent' => 100.0,
            'min_ms' => null,
            'avg_ms' => null,
            'max_ms' => null,
            'stddev_ms' => null,
            'raw_output' => implode("\n", $output),
        ];

        foreach ($output as $line) {
            # Parse statistics line
            if (preg_match('/(\d+) packets transmitted, (\d+) (?:packets )?received/', $line, $matches)) {
                $result['packets_transmitted'] = (int) $matches[1];
                $result['packets_received'] = (int) $matches[2];
            }

            # Parse packet loss
            if (preg_match('/(\d+(?:\.\d+)?)% packet loss/', $line, $matches)) {
                $result['packet_loss_percent'] = (float) $matches[1];
            }

            # Parse round-trip times
            if (preg_match('/min\/avg\/max\/(?:stddev|mdev) = ([\d.]+)\/([\d.]+)\/([\d.]+)\/([\d.]+)/', $line, $matches)) {
                $result['min_ms'] = (float) $matches[1];
                $result['avg_ms'] = (float) $matches[2];
                $result['max_ms'] = (float) $matches[3];
                $result['stddev_ms'] = (float) $matches[4];
            }
        }

        return $result;
    }
}
