<?php

namespace RESTAPI\Models;

require_once 'RESTAPI/autoloader.inc';

use RESTAPI\Core\Model;
use RESTAPI\Core\WebhookDispatcher;
use RESTAPI\Fields\BooleanField;
use RESTAPI\Fields\IntegerField;
use RESTAPI\Fields\StringField;
use RESTAPI\Validators\URLValidator;

/**
 * Defines a Model for configuring webhooks that receive event notifications.
 */
class Webhook extends Model {
    public StringField $name;
    public StringField $url;
    public StringField $secret;
    public StringField $events;
    public BooleanField $enabled;
    public BooleanField $verify_ssl;
    public IntegerField $timeout;
    public StringField $description;

    public function __construct(mixed $id = null, mixed $parent_id = null, mixed $data = [], mixed ...$options) {
        # Set model attributes
        $this->config_path = 'installedpackages/restapi_webhooks/config';
        $this->many = true;
        $this->verbose_name = 'Webhook';

        # Set model fields
        $this->name = new StringField(
            required: true,
            unique: true,
            maximum_length: 64,
            help_text: 'A unique name to identify this webhook.',
        );
        $this->url = new StringField(
            required: true,
            maximum_length: 2048,
            validators: [new URLValidator()],
            help_text: 'The URL to send webhook events to. Must be HTTPS for security.',
        );
        $this->secret = new StringField(
            required: true,
            sensitive: true,
            minimum_length: 16,
            maximum_length: 256,
            help_text: 'A secret key used to sign webhook payloads with HMAC-SHA256. ' .
                'The signature is sent in the X-Webhook-Signature header.',
        );
        $this->events = new StringField(
            default: ['*'],
            many: true,
            delimiter: ',',
            help_text: 'A list of event patterns to subscribe to. Use "*" for all events, ' .
                '"*.created" for all created events, "firewall.*" for all firewall events, ' .
                'or specific events like "firewall.rule.created".',
        );
        $this->enabled = new BooleanField(
            default: true,
            indicates_true: 'enabled',
            indicates_false: 'disabled',
            help_text: 'Whether this webhook is enabled and should receive events.',
        );
        $this->verify_ssl = new BooleanField(
            default: true,
            indicates_true: 'enabled',
            indicates_false: 'disabled',
            verbose_name: 'verify SSL',
            help_text: 'Whether to verify the SSL certificate of the webhook URL. ' .
                'It is strongly recommended to keep this enabled.',
        );
        $this->timeout = new IntegerField(
            default: 30,
            minimum: 5,
            maximum: 120,
            help_text: 'The timeout in seconds for webhook delivery attempts.',
        );
        $this->description = new StringField(
            default: '',
            allow_empty: true,
            maximum_length: 256,
            help_text: 'An optional description for this webhook.',
        );

        parent::__construct($id, $parent_id, $data, ...$options);
    }

    /**
     * Tests this webhook by sending a test event.
     * @return array The result of the test delivery with 'success', 'error', and 'http_code' keys.
     */
    public function test(): array {
        return WebhookDispatcher::test($this);
    }

    /**
     * Gets the available event types for documentation.
     * @return array List of available event type patterns.
     */
    public static function get_available_events(): array {
        return \RESTAPI\Core\Event::get_event_types();
    }
}
