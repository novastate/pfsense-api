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
 * Defines an Endpoint for running traceroute diagnostics.
 */
class DiagnosticsTracerouteEndpoint extends Endpoint {
    public function __construct() {
        $this->url = '/api/v2/diagnostics/traceroute';
        $this->model_name = 'RESTAPISettings';
        $this->tag = 'DIAGNOSTICS';
        $this->request_method_options = ['POST'];
        $this->post_help_text = 'Runs a traceroute to a specified host.';
        parent::__construct();
    }

    /**
     * POST handler - run traceroute.
     */
    protected function post(): Model|ModelSet {
        # Validate required parameters
        $host = $this->request_data['host'] ?? null;
        $max_hops = min((int) ($this->request_data['max_hops'] ?? 30), 64); # Max 64 hops
        $source_ip = $this->request_data['source_ip'] ?? null;
        $resolve_hostnames = $this->request_data['resolve_hostnames'] ?? true;
        $use_icmp = $this->request_data['use_icmp'] ?? false;

        if (empty($host)) {
            throw new ValidationError(
                message: 'Host parameter is required.',
                response_id: 'TRACEROUTE_HOST_REQUIRED',
            );
        }

        # Validate host (IP or hostname)
        if (!$this->is_valid_host($host)) {
            throw new ValidationError(
                message: 'Invalid host. Must be a valid IP address or hostname.',
                response_id: 'TRACEROUTE_INVALID_HOST',
            );
        }

        # Run traceroute
        $result = $this->run_traceroute($host, $max_hops, $source_ip, $resolve_hostnames, $use_icmp);

        # Return JSON response directly
        header('Content-Type: application/json');
        http_response_code(200);
        echo json_encode([
            'code' => 200,
            'status' => 'ok',
            'response_id' => 'TRACEROUTE_COMPLETED',
            'message' => 'Traceroute completed',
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
     * Runs traceroute command and parses results.
     * @param string $host Target host.
     * @param int $max_hops Maximum number of hops.
     * @param string|null $source_ip Source IP.
     * @param bool $resolve_hostnames Whether to resolve hostnames.
     * @param bool $use_icmp Use ICMP instead of UDP.
     * @return array Traceroute results.
     */
    private function run_traceroute(
        string $host,
        int $max_hops,
        ?string $source_ip,
        bool $resolve_hostnames,
        bool $use_icmp,
    ): array {
        # Build command
        $cmd = '/usr/sbin/traceroute';

        # Detect IPv6
        if (filter_var($host, FILTER_VALIDATE_IP, FILTER_FLAG_IPV6)) {
            $cmd = '/usr/sbin/traceroute6';
        }

        # Max hops
        $cmd .= ' -m ' . escapeshellarg((string) $max_hops);

        # Don't resolve hostnames if requested
        if (!$resolve_hostnames) {
            $cmd .= ' -n';
        }

        # Use ICMP if requested
        if ($use_icmp) {
            $cmd .= ' -I';
        }

        # Source IP
        if ($source_ip && filter_var($source_ip, FILTER_VALIDATE_IP)) {
            $cmd .= ' -s ' . escapeshellarg($source_ip);
        }

        $cmd .= ' ' . escapeshellarg($host);
        $cmd .= ' 2>&1';

        # Execute traceroute with timeout
        $output = [];
        $return_code = 0;
        exec($cmd, $output, $return_code);

        # Parse output
        return $this->parse_traceroute_output($output, $host, $max_hops);
    }

    /**
     * Parses traceroute command output.
     * @param array $output Command output lines.
     * @param string $host Target host.
     * @param int $max_hops Max hops configured.
     * @return array Parsed results.
     */
    private function parse_traceroute_output(array $output, string $host, int $max_hops): array {
        $result = [
            'host' => $host,
            'max_hops' => $max_hops,
            'hops' => [],
            'reached_destination' => false,
            'raw_output' => implode("\n", $output),
        ];

        foreach ($output as $line) {
            # Skip header line
            if (preg_match('/^traceroute/', $line)) {
                continue;
            }

            # Parse hop line: "1  192.168.1.1 (192.168.1.1)  1.234 ms  1.456 ms  1.789 ms"
            if (preg_match('/^\s*(\d+)\s+(.+)/', $line, $matches)) {
                $hop_number = (int) $matches[1];
                $hop_data = trim($matches[2]);

                $hop = [
                    'hop' => $hop_number,
                    'probes' => [],
                ];

                # Check for timeout (*)
                if ($hop_data === '* * *') {
                    $hop['probes'] = [
                        ['status' => 'timeout'],
                        ['status' => 'timeout'],
                        ['status' => 'timeout'],
                    ];
                } else {
                    # Parse individual probes
                    # Match patterns like "hostname (ip) time ms" or "ip time ms" or "*"
                    preg_match_all('/(?:([a-zA-Z0-9\-\.]+)\s+)?\(?([\d\.]+|[\da-f:]+)\)?\s+([\d\.]+)\s*ms|\*/', $hop_data, $probe_matches, PREG_SET_ORDER);

                    foreach ($probe_matches as $probe) {
                        if ($probe[0] === '*') {
                            $hop['probes'][] = ['status' => 'timeout'];
                        } else {
                            $probe_result = [
                                'status' => 'success',
                                'ip' => $probe[2] ?? null,
                                'rtt_ms' => isset($probe[3]) ? (float) $probe[3] : null,
                            ];
                            if (!empty($probe[1]) && $probe[1] !== $probe[2]) {
                                $probe_result['hostname'] = $probe[1];
                            }
                            $hop['probes'][] = $probe_result;

                            # Check if we reached the destination
                            if ($probe_result['ip'] === $host || (isset($probe_result['hostname']) && $probe_result['hostname'] === $host)) {
                                $result['reached_destination'] = true;
                            }
                        }
                    }
                }

                $result['hops'][] = $hop;
            }
        }

        # Also check if the resolved IP matches destination
        if (!$result['reached_destination'] && !empty($result['hops'])) {
            $last_hop = end($result['hops']);
            foreach ($last_hop['probes'] as $probe) {
                if (isset($probe['ip']) && gethostbyname($host) === $probe['ip']) {
                    $result['reached_destination'] = true;
                    break;
                }
            }
        }

        return $result;
    }
}
