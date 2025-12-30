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

/**
 * Defines an Endpoint for system health checks.
 * Provides quick status of critical system components.
 */
class SystemHealthEndpoint extends Endpoint {
    public function __construct() {
        $this->url = '/api/v2/system/health';
        $this->model_name = 'RESTAPISettings';
        $this->tag = 'SYSTEM';
        $this->request_method_options = ['GET'];
        $this->get_help_text = 'Returns health status of system components.';
        # Allow unauthenticated access for load balancer health checks
        $this->auth_methods = ['BasicAuth', 'KeyAuth', 'JWTAuth'];
        parent::__construct();
    }

    /**
     * GET handler - return system health status.
     */
    protected function get(): Model|ModelSet {
        $checks = [];
        $overall_healthy = true;

        # Check pfSense config
        $checks['config'] = $this->check_config();
        if ($checks['config']['status'] !== 'healthy') {
            $overall_healthy = false;
        }

        # Check disk space
        $checks['disk'] = $this->check_disk_space();
        if ($checks['disk']['status'] === 'critical') {
            $overall_healthy = false;
        }

        # Check memory
        $checks['memory'] = $this->check_memory();
        if ($checks['memory']['status'] === 'critical') {
            $overall_healthy = false;
        }

        # Check CPU load
        $checks['cpu'] = $this->check_cpu_load();
        if ($checks['cpu']['status'] === 'critical') {
            $overall_healthy = false;
        }

        # Check critical services
        $checks['services'] = $this->check_services();
        if ($checks['services']['status'] !== 'healthy') {
            $overall_healthy = false;
        }

        # Check gateway status
        $checks['gateways'] = $this->check_gateways();
        if ($checks['gateways']['status'] === 'critical') {
            $overall_healthy = false;
        }

        $result = [
            'status' => $overall_healthy ? 'healthy' : 'unhealthy',
            'timestamp' => date('c'),
            'checks' => $checks,
            'uptime' => $this->get_uptime(),
            'version' => $this->get_version(),
        ];

        # Return JSON response directly
        header('Content-Type: application/json');

        if (!$overall_healthy) {
            http_response_code(503);
            echo json_encode([
                'code' => 503,
                'status' => 'service unavailable',
                'response_id' => 'HEALTH_CHECK_FAILED',
                'message' => 'System health check failed',
                'data' => $result,
            ]);
        } else {
            http_response_code(200);
            echo json_encode([
                'code' => 200,
                'status' => 'ok',
                'response_id' => 'HEALTH_CHECK_OK',
                'message' => 'System is healthy',
                'data' => $result,
            ]);
        }
        exit();
    }

    /**
     * Checks if pfSense config is readable.
     * @return array Check result.
     */
    private function check_config(): array {
        $config_file = '/cf/conf/config.xml';

        if (!file_exists($config_file)) {
            return [
                'status' => 'critical',
                'message' => 'Config file not found',
            ];
        }

        if (!is_readable($config_file)) {
            return [
                'status' => 'critical',
                'message' => 'Config file not readable',
            ];
        }

        $config_size = filesize($config_file);
        if ($config_size < 100) {
            return [
                'status' => 'critical',
                'message' => 'Config file appears corrupt (too small)',
            ];
        }

        return [
            'status' => 'healthy',
            'message' => 'Config file accessible',
            'size_bytes' => $config_size,
        ];
    }

    /**
     * Checks disk space.
     * @return array Check result.
     */
    private function check_disk_space(): array {
        $root_total = @disk_total_space('/');
        $root_free = @disk_free_space('/');

        if ($root_total === false || $root_free === false) {
            return [
                'status' => 'warning',
                'message' => 'Unable to determine disk space',
            ];
        }

        $used_percent = (($root_total - $root_free) / $root_total) * 100;

        $status = 'healthy';
        if ($used_percent > 90) {
            $status = 'critical';
        } elseif ($used_percent > 80) {
            $status = 'warning';
        }

        return [
            'status' => $status,
            'message' => sprintf('%.1f%% disk used', $used_percent),
            'total_bytes' => $root_total,
            'free_bytes' => $root_free,
            'used_percent' => round($used_percent, 1),
        ];
    }

    /**
     * Checks memory usage.
     * @return array Check result.
     */
    private function check_memory(): array {
        $output = [];
        exec('/sbin/sysctl -n hw.physmem hw.usermem 2>/dev/null', $output);

        if (count($output) < 2) {
            return [
                'status' => 'warning',
                'message' => 'Unable to determine memory usage',
            ];
        }

        $total = (int) $output[0];
        $user = (int) $output[1];
        $used = $total - $user;
        $used_percent = ($used / $total) * 100;

        $status = 'healthy';
        if ($used_percent > 95) {
            $status = 'critical';
        } elseif ($used_percent > 85) {
            $status = 'warning';
        }

        return [
            'status' => $status,
            'message' => sprintf('%.1f%% memory used', $used_percent),
            'total_bytes' => $total,
            'used_bytes' => $used,
            'used_percent' => round($used_percent, 1),
        ];
    }

    /**
     * Checks CPU load.
     * @return array Check result.
     */
    private function check_cpu_load(): array {
        $load = sys_getloadavg();

        if ($load === false) {
            return [
                'status' => 'warning',
                'message' => 'Unable to determine CPU load',
            ];
        }

        # Get number of CPUs
        $output = [];
        exec('/sbin/sysctl -n hw.ncpu 2>/dev/null', $output);
        $ncpu = isset($output[0]) ? (int) $output[0] : 1;

        # Normalize load by number of CPUs
        $normalized_load = $load[0] / $ncpu;

        $status = 'healthy';
        if ($normalized_load > 4.0) {
            $status = 'critical';
        } elseif ($normalized_load > 2.0) {
            $status = 'warning';
        }

        return [
            'status' => $status,
            'message' => sprintf('Load average: %.2f', $load[0]),
            'load_1m' => $load[0],
            'load_5m' => $load[1],
            'load_15m' => $load[2],
            'cpu_count' => $ncpu,
        ];
    }

    /**
     * Checks critical services.
     * @return array Check result.
     */
    private function check_services(): array {
        $critical_services = ['unbound', 'dpinger', 'syslogd'];
        $failed_services = [];

        foreach ($critical_services as $service) {
            $output = [];
            exec("/bin/pgrep -x $service 2>/dev/null", $output);
            if (empty($output)) {
                $failed_services[] = $service;
            }
        }

        if (!empty($failed_services)) {
            return [
                'status' => 'critical',
                'message' => 'Services not running: ' . implode(', ', $failed_services),
                'failed_services' => $failed_services,
            ];
        }

        return [
            'status' => 'healthy',
            'message' => 'All critical services running',
            'checked_services' => $critical_services,
        ];
    }

    /**
     * Checks gateway status.
     * @return array Check result.
     */
    private function check_gateways(): array {
        # Read gateway status from pfSense
        $dpinger_status = '/var/run/dpinger_*.sock';
        $status_files = glob('/var/run/dpinger_*.sock');

        if (empty($status_files)) {
            return [
                'status' => 'warning',
                'message' => 'No gateway monitors found',
            ];
        }

        $down_gateways = [];
        $gateway_count = 0;

        foreach ($status_files as $sock_file) {
            $gateway_count++;
            # Extract gateway name from socket filename
            if (preg_match('/dpinger_(.+)\.sock$/', $sock_file, $matches)) {
                $gw_name = $matches[1];

                # Try to read gateway status
                $output = [];
                exec("/usr/bin/nc -U " . escapeshellarg($sock_file) . " 2>/dev/null", $output);

                if (!empty($output) && isset($output[0])) {
                    $parts = explode(' ', $output[0]);
                    # Format: name latency_avg latency_stddev loss
                    if (count($parts) >= 4) {
                        $loss = (int) ($parts[3] ?? 0);
                        if ($loss >= 100) {
                            $down_gateways[] = $gw_name;
                        }
                    }
                }
            }
        }

        if (!empty($down_gateways)) {
            return [
                'status' => 'critical',
                'message' => 'Gateways down: ' . implode(', ', $down_gateways),
                'down_gateways' => $down_gateways,
                'total_gateways' => $gateway_count,
            ];
        }

        return [
            'status' => 'healthy',
            'message' => "All $gateway_count gateways up",
            'total_gateways' => $gateway_count,
        ];
    }

    /**
     * Gets system uptime.
     * @return array Uptime information.
     */
    private function get_uptime(): array {
        $output = [];
        exec('/sbin/sysctl -n kern.boottime 2>/dev/null', $output);

        if (empty($output)) {
            return ['seconds' => 0, 'formatted' => 'unknown'];
        }

        # Parse boottime: { sec = 1234567890, usec = 123456 }
        if (preg_match('/sec = (\d+)/', $output[0], $matches)) {
            $boot_time = (int) $matches[1];
            $uptime_seconds = time() - $boot_time;

            $days = floor($uptime_seconds / 86400);
            $hours = floor(($uptime_seconds % 86400) / 3600);
            $minutes = floor(($uptime_seconds % 3600) / 60);

            return [
                'seconds' => $uptime_seconds,
                'formatted' => sprintf('%d days, %d hours, %d minutes', $days, $hours, $minutes),
                'boot_time' => date('c', $boot_time),
            ];
        }

        return ['seconds' => 0, 'formatted' => 'unknown'];
    }

    /**
     * Gets pfSense version.
     * @return array Version information.
     */
    private function get_version(): array {
        global $g;

        $version = [
            'product' => 'pfSense',
            'version' => 'unknown',
            'base' => 'unknown',
        ];

        if (file_exists('/etc/version')) {
            $version['version'] = trim(file_get_contents('/etc/version'));
        }

        if (file_exists('/etc/version.base')) {
            $version['base'] = trim(file_get_contents('/etc/version.base'));
        }

        if (isset($g['product_name'])) {
            $version['product'] = $g['product_name'];
        }

        return $version;
    }
}
