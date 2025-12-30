<?php

namespace RESTAPI\Endpoints;

require_once 'RESTAPI/autoloader.inc';

use RESTAPI\Core\Endpoint;
use RESTAPI\Models\Webhook;
use RESTAPI\Responses\NotFoundError;
use RESTAPI\Responses\Success;

/**
 * Defines an Endpoint for testing a Webhook at /api/v2/system/webhook/test.
 */
class WebhookTestEndpoint extends Endpoint {
    public function __construct() {
        # Set Endpoint attributes
        $this->url = '/api/v2/system/webhook/test';
        $this->model_name = 'Webhook';
        $this->request_method_options = ['POST'];

        # Construct the parent Endpoint object
        parent::__construct();
    }

    /**
     * Override the POST handler to test a webhook.
     */
    protected function post_handler(): void {
        # Get the webhook ID from request data
        $webhook_id = $this->request_data['id'] ?? null;

        if ($webhook_id === null) {
            throw new NotFoundError(
                message: 'The `id` field is required to identify the webhook to test.',
                response_id: 'WEBHOOK_TEST_ID_REQUIRED',
            );
        }

        # Get the webhook
        $webhook = Webhook::query(['id' => $webhook_id])->first();
        if (!$webhook) {
            throw new NotFoundError(
                message: "No webhook found with id `$webhook_id`.",
                response_id: 'WEBHOOK_NOT_FOUND',
            );
        }

        # Test the webhook
        $result = $webhook->test();

        # Return the result
        $this->response = new Success(
            message: $result['success']
                ? 'Webhook test successful.'
                : 'Webhook test failed: ' . ($result['error'] ?? 'Unknown error'),
            response_id: $result['success'] ? 'WEBHOOK_TEST_SUCCESS' : 'WEBHOOK_TEST_FAILED',
            data: [
                'success' => $result['success'],
                'http_code' => $result['http_code'] ?? null,
                'error' => $result['error'] ?? null,
            ],
        );
    }
}
