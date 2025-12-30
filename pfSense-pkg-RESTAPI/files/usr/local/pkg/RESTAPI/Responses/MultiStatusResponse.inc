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
use RESTAPI\Core\Response;
use RESTAPI\Core\ResourceLinkSet;

/**
 * Represents a 207 Multi-Status response for batch operations with partial success.
 * Used when some items in a batch operation succeed while others fail.
 */
class MultiStatusResponse extends Response {
    public $code = 207;

    /**
     * @var array $successful Successfully processed items.
     */
    public array $successful = [];

    /**
     * @var array $failed Failed items with error details.
     */
    public array $failed = [];

    /**
     * Constructs a MultiStatusResponse.
     * @param array $successful Array of successfully processed items with status.
     * @param array $failed Array of failed items with error details.
     * @param string $message Optional message.
     * @param string $response_id Response identifier.
     */
    public function __construct(
        array $successful = [],
        array $failed = [],
        string $message = 'Batch operation completed with partial success',
        string $response_id = 'MULTI_STATUS',
    ) {
        $this->successful = $successful;
        $this->failed = $failed;

        parent::__construct(
            message: $message,
            response_id: $response_id,
        );
    }

    /**
     * Adds a successful item to the response.
     * @param int $index The item index in the original request.
     * @param mixed $id The ID of the created/updated item.
     * @param int $status The HTTP status code for this item.
     * @param Model|null $data The resulting Model data.
     */
    public function add_success(int $index, mixed $id, int $status = 200, ?Model $data = null): void {
        $this->successful[] = [
            'index' => $index,
            'id' => $id,
            'status' => $status,
            'data' => $data?->to_representation(),
        ];
    }

    /**
     * Adds a failed item to the response.
     * @param int $index The item index in the original request.
     * @param int $status The HTTP status code for this failure.
     * @param string $error The error message.
     * @param string|null $response_id The error response ID.
     */
    public function add_failure(int $index, int $status, string $error, ?string $response_id = null): void {
        $this->failed[] = [
            'index' => $index,
            'status' => $status,
            'error' => $error,
            'response_id' => $response_id,
        ];
    }

    /**
     * Checks if there are any failures.
     * @return bool True if there are failures.
     */
    public function has_failures(): bool {
        return !empty($this->failed);
    }

    /**
     * Checks if there are any successes.
     * @return bool True if there are successes.
     */
    public function has_successes(): bool {
        return !empty($this->successful);
    }

    /**
     * Checks if this is a partial success (some succeeded, some failed).
     * @return bool True if partial success.
     */
    public function is_partial_success(): bool {
        return $this->has_successes() && $this->has_failures();
    }

    /**
     * Gets the count of successful items.
     * @return int Number of successful items.
     */
    public function get_success_count(): int {
        return count($this->successful);
    }

    /**
     * Gets the count of failed items.
     * @return int Number of failed items.
     */
    public function get_failure_count(): int {
        return count($this->failed);
    }

    /**
     * Converts this Response to an array representation.
     * @return array The response data.
     */
    public function to_representation(): array {
        return [
            'code' => $this->code,
            'status' => $this->status,
            'response_id' => $this->response_id,
            'message' => $this->message,
            'data' => [
                'successful' => $this->successful,
                'failed' => $this->failed,
                'summary' => [
                    'total' => $this->get_success_count() + $this->get_failure_count(),
                    'succeeded' => $this->get_success_count(),
                    'failed' => $this->get_failure_count(),
                ],
            ],
        ];
    }

    /**
     * Creates a MultiStatusResponse from batch operation results.
     * @param array $results Array of results with 'success', 'index', 'data'/'error' keys.
     * @return self The MultiStatusResponse.
     */
    public static function from_batch_results(array $results): self {
        $response = new self();

        foreach ($results as $result) {
            if ($result['success'] ?? false) {
                $response->add_success(
                    index: $result['index'],
                    id: $result['id'] ?? null,
                    status: $result['status'] ?? 200,
                    data: $result['data'] ?? null,
                );
            } else {
                $response->add_failure(
                    index: $result['index'],
                    status: $result['status'] ?? 400,
                    error: $result['error'] ?? 'Unknown error',
                    response_id: $result['response_id'] ?? null,
                );
            }
        }

        return $response;
    }
}
