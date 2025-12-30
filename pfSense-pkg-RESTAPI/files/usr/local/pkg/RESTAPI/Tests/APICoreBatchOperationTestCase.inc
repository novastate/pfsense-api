<?php

namespace RESTAPI\Tests;

use RESTAPI\Core\BatchOperation;
use RESTAPI\Core\TestCase;
use RESTAPI\Responses\MultiStatusResponse;
use RESTAPI\Responses\Success;

class APICoreBatchOperationTestCase extends TestCase {
    /**
     * Test MultiStatusResponse creation.
     */
    public function test_multi_status_response_creation(): void {
        $response = new MultiStatusResponse();

        $response->add_success(0, 1, 201, null);
        $response->add_success(1, 2, 201, null);
        $response->add_failure(2, 400, 'Validation error', 'VALIDATION_ERROR');

        $this->assert_equals($response->code, 207);
        $this->assert_equals($response->get_success_count(), 2);
        $this->assert_equals($response->get_failure_count(), 1);
        $this->assert_is_true($response->is_partial_success());
    }

    /**
     * Test MultiStatusResponse with only successes.
     */
    public function test_multi_status_all_success(): void {
        $response = new MultiStatusResponse();

        $response->add_success(0, 1, 201, null);
        $response->add_success(1, 2, 201, null);

        $this->assert_is_true($response->has_successes());
        $this->assert_is_false($response->has_failures());
        $this->assert_is_false($response->is_partial_success());
    }

    /**
     * Test MultiStatusResponse with only failures.
     */
    public function test_multi_status_all_failures(): void {
        $response = new MultiStatusResponse();

        $response->add_failure(0, 400, 'Error 1', 'ERROR_1');
        $response->add_failure(1, 400, 'Error 2', 'ERROR_2');

        $this->assert_is_false($response->has_successes());
        $this->assert_is_true($response->has_failures());
        $this->assert_is_false($response->is_partial_success());
    }

    /**
     * Test MultiStatusResponse to_representation.
     */
    public function test_multi_status_representation(): void {
        $response = new MultiStatusResponse();

        $response->add_success(0, 1, 201, null);
        $response->add_failure(1, 400, 'Validation error', 'VALIDATION_ERROR');

        $repr = $response->to_representation();

        $this->assert_equals($repr['code'], 207);
        $this->assert_equals($repr['status'], 'multi-status');
        $this->assert_is_true(isset($repr['data']['successful']));
        $this->assert_is_true(isset($repr['data']['failed']));
        $this->assert_is_true(isset($repr['data']['summary']));
        $this->assert_equals($repr['data']['summary']['total'], 2);
        $this->assert_equals($repr['data']['summary']['succeeded'], 1);
        $this->assert_equals($repr['data']['summary']['failed'], 1);
    }

    /**
     * Test from_batch_results static method.
     */
    public function test_from_batch_results(): void {
        $results = [
            ['success' => true, 'index' => 0, 'id' => 1, 'status' => 201],
            ['success' => false, 'index' => 1, 'status' => 400, 'error' => 'Error'],
            ['success' => true, 'index' => 2, 'id' => 3, 'status' => 201],
        ];

        $response = MultiStatusResponse::from_batch_results($results);

        $this->assert_equals($response->get_success_count(), 2);
        $this->assert_equals($response->get_failure_count(), 1);
    }

    /**
     * Test BatchOperation construction.
     */
    public function test_batch_operation_construction(): void {
        $batch = new BatchOperation(
            model_class: '\RESTAPI\Models\FirewallAlias',
            allow_partial_success: true,
        );

        $this->assert_equals($batch->get_success_count(), 0);
        $this->assert_equals($batch->get_failure_count(), 0);
    }

    /**
     * Test successful item structure in MultiStatusResponse.
     */
    public function test_successful_item_structure(): void {
        $response = new MultiStatusResponse();
        $response->add_success(0, 'item-123', 201, null);

        $repr = $response->to_representation();
        $success_item = $repr['data']['successful'][0];

        $this->assert_equals($success_item['index'], 0);
        $this->assert_equals($success_item['id'], 'item-123');
        $this->assert_equals($success_item['status'], 201);
    }

    /**
     * Test failed item structure in MultiStatusResponse.
     */
    public function test_failed_item_structure(): void {
        $response = new MultiStatusResponse();
        $response->add_failure(1, 422, 'Invalid data', 'VALIDATION_ERROR');

        $repr = $response->to_representation();
        $failed_item = $repr['data']['failed'][0];

        $this->assert_equals($failed_item['index'], 1);
        $this->assert_equals($failed_item['status'], 422);
        $this->assert_equals($failed_item['error'], 'Invalid data');
        $this->assert_equals($failed_item['response_id'], 'VALIDATION_ERROR');
    }
}
