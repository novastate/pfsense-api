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
use RESTAPI\Core\ModelSet;
use RESTAPI\Core\ResponseCache;


/**
 * Defines an Endpoint for viewing and managing response cache status.
 */
class CacheStatusEndpoint extends Endpoint {
    public function __construct() {
        $this->url = '/api/v2/system/cache';
        $this->model_name = 'RESTAPISettings';
        $this->tag = 'SYSTEM';
        $this->request_method_options = ['GET', 'DELETE'];
        $this->get_help_text = 'Retrieves cache statistics and status.';
        $this->delete_help_text = 'Clears all cached responses.';
        parent::__construct();
    }

    /**
     * Override GET to return cache statistics.
     */
    protected function get(): \RESTAPI\Core\Model|\RESTAPI\Core\ModelSet {
        $cache = new ResponseCache();
        $stats = $cache->get_statistics();

        # Return JSON response directly
        header('Content-Type: application/json');
        http_response_code(200);
        echo json_encode([
            'code' => 200,
            'status' => 'ok',
            'response_id' => 'CACHE_STATISTICS_RETRIEVED',
            'message' => 'Cache statistics retrieved successfully',
            'data' => $stats,
        ]);
        exit();
    }

    /**
     * Override DELETE to clear cache.
     */
    protected function delete(): \RESTAPI\Core\Model|\RESTAPI\Core\ModelSet {
        $cache = new ResponseCache();
        $cleared = $cache->invalidate_pattern('*');

        # Return JSON response directly
        header('Content-Type: application/json');
        http_response_code(200);
        echo json_encode([
            'code' => 200,
            'status' => 'ok',
            'response_id' => 'CACHE_CLEARED',
            'message' => "Cleared $cleared cached entries",
            'data' => ['entries_cleared' => $cleared],
        ]);
        exit();
    }
}
