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

namespace RESTAPI\Responses;

require_once 'RESTAPI/autoloader.inc';

use RESTAPI\Core\Response;

/**
 * Represents a 304 Not Modified response.
 * Thrown when the requested resource has not been modified since the time specified
 * by the If-None-Match header.
 */
class NotModifiedError extends Response {
    public $code = 304;

    public function __construct(
        string $message = 'Resource has not been modified',
        string $response_id = 'NOT_MODIFIED',
    ) {
        parent::__construct(message: $message, response_id: $response_id);
    }

    /**
     * 304 responses should have no body.
     * @return array Empty array.
     */
    public function to_representation(): array {
        return [];
    }
}
