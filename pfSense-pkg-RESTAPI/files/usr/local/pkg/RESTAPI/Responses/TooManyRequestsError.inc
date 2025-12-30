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

use RESTAPI\Core\Model;
use RESTAPI\Core\ModelSet;
use RESTAPI\Core\ResourceLinkSet;
use RESTAPI\Core\Response;

/**
 * Exception class that indicates the client has sent too many requests in a given amount of time.
 * This exception corresponds with HTTP 429 Too Many Requests.
 */
class TooManyRequestsError extends Response {
    public $code = 429;
    public string $help_text = 'The client has sent too many requests in a given amount of time. ' .
        'Please wait before sending additional requests.';

    /**
     * @var int $retry_after Seconds until the client can retry.
     */
    public int $retry_after;

    /**
     * Constructs a new TooManyRequestsError.
     * @param string $message The error message.
     * @param string $response_id The unique response identifier.
     * @param int $retry_after Seconds until the client can retry.
     * @param Model|ModelSet $data Associated data.
     * @param ResourceLinkSet $_links Associated links.
     */
    public function __construct(
        $message,
        string $response_id,
        int $retry_after = 60,
        Model|ModelSet $data = new ModelSet(),
        ResourceLinkSet $_links = new ResourceLinkSet(),
    ) {
        $this->retry_after = $retry_after;

        # Set the Retry-After header
        header("Retry-After: {$this->retry_after}");

        parent::__construct(message: $message, response_id: $response_id, data: $data, _links: $_links);
    }

    /**
     * Converts this Response object to an array representation of its contents.
     * @return array An array containing the response details.
     */
    public function to_representation(): array {
        $representation = parent::to_representation();
        $representation['retry_after'] = $this->retry_after;
        return $representation;
    }
}
