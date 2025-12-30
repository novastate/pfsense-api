<?php

namespace RESTAPI\Models;

require_once 'RESTAPI/autoloader.inc';

use RESTAPI\Core\AuditLogger;
use RESTAPI\Core\Model;
use RESTAPI\Fields\IntegerField;
use RESTAPI\Fields\StringField;

/**
 * Defines a read-only Model for accessing API audit logs.
 * Audit logs track all API requests for compliance and debugging.
 */
class AuditLog extends Model {
    public StringField $timestamp;
    public StringField $request_id;
    public StringField $action;
    public StringField $method;
    public StringField $endpoint;
    public StringField $resource;
    public StringField $resource_id;
    public StringField $user;
    public StringField $ip_address;
    public IntegerField $status_code;
    public IntegerField $duration_ms;

    public function __construct(mixed $id = null, mixed $parent_id = null, mixed $data = [], mixed ...$options) {
        # Set model attributes
        $this->many = true;
        $this->verbose_name = 'Audit Log';

        # This is a read-only model
        $this->internal_callable = 'get_audit_logs';

        # Set model fields
        $this->timestamp = new StringField(
            read_only: true,
            help_text: 'ISO 8601 timestamp when the event occurred.',
        );
        $this->request_id = new StringField(
            read_only: true,
            help_text: 'Unique identifier for the API request.',
        );
        $this->action = new StringField(
            read_only: true,
            help_text: 'The action performed (CREATE, READ, UPDATE, DELETE).',
        );
        $this->method = new StringField(
            read_only: true,
            help_text: 'The HTTP method used (GET, POST, PATCH, PUT, DELETE).',
        );
        $this->endpoint = new StringField(
            read_only: true,
            help_text: 'The API endpoint that was called.',
        );
        $this->resource = new StringField(
            default: null,
            allow_null: true,
            read_only: true,
            help_text: 'The resource type affected (e.g., FirewallRule).',
        );
        $this->resource_id = new StringField(
            default: null,
            allow_null: true,
            read_only: true,
            help_text: 'The ID of the affected resource.',
        );
        $this->user = new StringField(
            read_only: true,
            help_text: 'The username who made the request.',
        );
        $this->ip_address = new StringField(
            read_only: true,
            help_text: 'The client IP address.',
        );
        $this->status_code = new IntegerField(
            read_only: true,
            help_text: 'The HTTP response status code.',
        );
        $this->duration_ms = new IntegerField(
            read_only: true,
            help_text: 'The request duration in milliseconds.',
        );

        parent::__construct($id, $parent_id, $data, ...$options);
    }

    /**
     * Retrieves audit log entries.
     * @return array The internal audit log data.
     */
    public function get_audit_logs(): array {
        return AuditLogger::read_logs(limit: 10000);
    }

    /**
     * Gets the total count of audit log entries.
     * @return int The count of entries.
     */
    public static function get_total_count(): int {
        return AuditLogger::count_logs();
    }
}
