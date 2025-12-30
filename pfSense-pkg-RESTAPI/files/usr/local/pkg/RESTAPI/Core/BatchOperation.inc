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

namespace RESTAPI\Core;

require_once 'RESTAPI/autoloader.inc';

use RESTAPI\Responses\MultiStatusResponse;
use RESTAPI\Responses\Success;
use RESTAPI\Responses\ValidationError;

/**
 * Handles batch operations with support for partial success.
 * Processes multiple items and returns appropriate responses based on results.
 */
class BatchOperation {
    use BaseTraits;

    /**
     * @var array $results Array of operation results.
     */
    private array $results = [];

    /**
     * @var string $model_class The Model class to use for operations.
     */
    private string $model_class;

    /**
     * @var bool $allow_partial_success Whether to allow partial success.
     */
    private bool $allow_partial_success;

    /**
     * @var Auth|null $client The authenticated client.
     */
    private ?Auth $client;

    /**
     * @var bool $async Whether to run operations asynchronously.
     */
    private bool $async;

    /**
     * Constructs a new BatchOperation instance.
     * @param string $model_class The fully qualified Model class name.
     * @param bool $allow_partial_success Whether to allow partial success (default: true).
     * @param Auth|null $client The authenticated client context.
     * @param bool $async Whether to run asynchronously.
     */
    public function __construct(
        string $model_class,
        bool $allow_partial_success = true,
        ?Auth $client = null,
        bool $async = true,
    ) {
        $this->model_class = $model_class;
        $this->allow_partial_success = $allow_partial_success;
        $this->client = $client;
        $this->async = $async;
    }

    /**
     * Executes a batch create operation.
     * @param array $items Array of item data to create.
     * @param bool $apply Whether to apply changes after all creates.
     * @return Response A Success or MultiStatusResponse.
     */
    public function batch_create(array $items, bool $apply = true): Response {
        $this->results = [];
        $created_models = [];

        foreach ($items as $index => $item_data) {
            try {
                $model = new $this->model_class();
                $model->client = $this->client;
                $model->async = false; # Don't apply during individual creates

                # Remove 'id' if auto_create_id is enabled
                if ($model->auto_create_id) {
                    unset($item_data['id']);
                }

                $model->from_representation(data: $item_data);
                $created_model = $model->create(apply: false);

                $created_models[] = $created_model;

                $this->results[] = [
                    'success' => true,
                    'index' => $index,
                    'id' => $created_model->id,
                    'status' => 201,
                    'data' => $created_model,
                ];
            } catch (Response $error) {
                if (!$this->allow_partial_success) {
                    throw $error;
                }

                $this->results[] = [
                    'success' => false,
                    'index' => $index,
                    'status' => $error->code,
                    'error' => $error->message,
                    'response_id' => $error->response_id,
                ];
            } catch (\Exception $e) {
                if (!$this->allow_partial_success) {
                    throw $e;
                }

                $this->results[] = [
                    'success' => false,
                    'index' => $index,
                    'status' => 500,
                    'error' => $e->getMessage(),
                    'response_id' => 'BATCH_OPERATION_ERROR',
                ];
            }
        }

        # Apply changes if requested and there were successes
        if ($apply && !empty($created_models)) {
            try {
                $created_models[0]->apply();
            } catch (\Exception $e) {
                # Apply failed - could log this but don't change results
            }
        }

        return $this->build_response();
    }

    /**
     * Executes a batch update operation.
     * @param array $items Array of item data to update (must include id).
     * @param bool $apply Whether to apply changes after all updates.
     * @return Response A Success or MultiStatusResponse.
     */
    public function batch_update(array $items, bool $apply = true): Response {
        $this->results = [];
        $updated_models = [];

        foreach ($items as $index => $item_data) {
            try {
                if (!isset($item_data['id'])) {
                    throw new ValidationError(
                        message: "Item at index $index is missing required 'id' field.",
                        response_id: 'BATCH_UPDATE_MISSING_ID',
                    );
                }

                $model = new $this->model_class(id: $item_data['id']);
                $model->client = $this->client;
                $model->async = false;

                $model->from_representation(data: $item_data);
                $updated_model = $model->update(apply: false);

                $updated_models[] = $updated_model;

                $this->results[] = [
                    'success' => true,
                    'index' => $index,
                    'id' => $updated_model->id,
                    'status' => 200,
                    'data' => $updated_model,
                ];
            } catch (Response $error) {
                if (!$this->allow_partial_success) {
                    throw $error;
                }

                $this->results[] = [
                    'success' => false,
                    'index' => $index,
                    'status' => $error->code,
                    'error' => $error->message,
                    'response_id' => $error->response_id,
                ];
            } catch (\Exception $e) {
                if (!$this->allow_partial_success) {
                    throw $e;
                }

                $this->results[] = [
                    'success' => false,
                    'index' => $index,
                    'status' => 500,
                    'error' => $e->getMessage(),
                    'response_id' => 'BATCH_OPERATION_ERROR',
                ];
            }
        }

        # Apply changes if requested and there were successes
        if ($apply && !empty($updated_models)) {
            try {
                $updated_models[0]->apply();
            } catch (\Exception $e) {
                # Apply failed
            }
        }

        return $this->build_response();
    }

    /**
     * Executes a batch delete operation.
     * @param array $ids Array of IDs to delete.
     * @param bool $apply Whether to apply changes after all deletes.
     * @return Response A Success or MultiStatusResponse.
     */
    public function batch_delete(array $ids, bool $apply = true): Response {
        $this->results = [];
        $deleted_models = [];

        foreach ($ids as $index => $id) {
            try {
                $model = new $this->model_class(id: $id);
                $model->client = $this->client;
                $model->async = false;

                $deleted_model = $model->delete(apply: false);
                $deleted_models[] = $deleted_model;

                $this->results[] = [
                    'success' => true,
                    'index' => $index,
                    'id' => $id,
                    'status' => 200,
                    'data' => $deleted_model,
                ];
            } catch (Response $error) {
                if (!$this->allow_partial_success) {
                    throw $error;
                }

                $this->results[] = [
                    'success' => false,
                    'index' => $index,
                    'id' => $id,
                    'status' => $error->code,
                    'error' => $error->message,
                    'response_id' => $error->response_id,
                ];
            } catch (\Exception $e) {
                if (!$this->allow_partial_success) {
                    throw $e;
                }

                $this->results[] = [
                    'success' => false,
                    'index' => $index,
                    'id' => $id,
                    'status' => 500,
                    'error' => $e->getMessage(),
                    'response_id' => 'BATCH_OPERATION_ERROR',
                ];
            }
        }

        # Apply changes if requested and there were successes
        if ($apply && !empty($deleted_models)) {
            try {
                $deleted_models[0]->apply();
            } catch (\Exception $e) {
                # Apply failed
            }
        }

        return $this->build_response();
    }

    /**
     * Builds the appropriate response based on operation results.
     * @return Response A Success or MultiStatusResponse.
     */
    private function build_response(): Response {
        $success_count = count(array_filter($this->results, fn($r) => $r['success']));
        $failure_count = count($this->results) - $success_count;

        # All succeeded
        if ($failure_count === 0) {
            $models = array_map(fn($r) => $r['data'], array_filter($this->results, fn($r) => $r['success']));
            return new Success(
                message: "Successfully processed $success_count items",
                response_id: 'BATCH_SUCCESS',
                data: new ModelSet(model_objects: $models),
            );
        }

        # All failed
        if ($success_count === 0) {
            $first_failure = $this->results[0];
            throw new ValidationError(
                message: "All $failure_count items failed. First error: " . $first_failure['error'],
                response_id: $first_failure['response_id'] ?? 'BATCH_ALL_FAILED',
            );
        }

        # Partial success
        return MultiStatusResponse::from_batch_results($this->results);
    }

    /**
     * Gets the raw results array.
     * @return array The results.
     */
    public function get_results(): array {
        return $this->results;
    }

    /**
     * Gets the count of successful operations.
     * @return int Success count.
     */
    public function get_success_count(): int {
        return count(array_filter($this->results, fn($r) => $r['success']));
    }

    /**
     * Gets the count of failed operations.
     * @return int Failure count.
     */
    public function get_failure_count(): int {
        return count(array_filter($this->results, fn($r) => !$r['success']));
    }
}
