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

/**
 * Represents an event that can be dispatched to webhooks.
 * Events are triggered by Model operations (create, update, delete).
 */
class Event {
    use BaseTraits;

    /**
     * @var string $type The event type (e.g., 'firewall.rule.created').
     */
    public string $type;

    /**
     * @var string $resource The resource type (e.g., 'FirewallRule').
     */
    public string $resource;

    /**
     * @var string $action The action that triggered the event (created, updated, deleted).
     */
    public string $action;

    /**
     * @var mixed $resource_id The ID of the affected resource.
     */
    public mixed $resource_id;

    /**
     * @var array $data The event payload data.
     */
    public array $data;

    /**
     * @var array $changes For update events, the changes made (before/after).
     */
    public array $changes;

    /**
     * @var string $timestamp ISO 8601 timestamp when the event occurred.
     */
    public string $timestamp;

    /**
     * @var string $triggered_by Username of the user who triggered the event.
     */
    public string $triggered_by;

    /**
     * @var string $source_ip IP address that triggered the event.
     */
    public string $source_ip;

    /**
     * @var string $event_id Unique identifier for this event.
     */
    public string $event_id;

    /**
     * Constructs a new Event.
     * @param string $resource The resource type (Model class short name).
     * @param string $action The action (created, updated, deleted).
     * @param mixed $resource_id The resource ID.
     * @param array $data The event payload.
     * @param array $changes Changes made (for updates).
     * @param string $triggered_by Username who triggered the event.
     * @param string $source_ip Source IP address.
     */
    public function __construct(
        string $resource,
        string $action,
        mixed $resource_id = null,
        array $data = [],
        array $changes = [],
        string $triggered_by = 'system',
        string $source_ip = '127.0.0.1',
    ) {
        $this->resource = $resource;
        $this->action = $action;
        $this->resource_id = $resource_id;
        $this->data = $data;
        $this->changes = $changes;
        $this->triggered_by = $triggered_by;
        $this->source_ip = $source_ip;
        $this->timestamp = date('c');
        $this->event_id = $this->generate_event_id();
        $this->type = $this->generate_event_type();
    }

    /**
     * Generates a unique event ID.
     * @return string UUID v4 format event ID.
     */
    private function generate_event_id(): string {
        $data = random_bytes(16);
        $data[6] = chr(ord($data[6]) & 0x0f | 0x40);
        $data[8] = chr(ord($data[8]) & 0x3f | 0x80);
        return vsprintf('%s%s-%s-%s-%s-%s%s%s', str_split(bin2hex($data), 4));
    }

    /**
     * Generates the event type string from resource and action.
     * @return string The event type (e.g., 'firewall.rule.created').
     */
    private function generate_event_type(): string {
        # Convert CamelCase to dot.notation
        $resource_parts = preg_split('/(?=[A-Z])/', $this->resource, -1, PREG_SPLIT_NO_EMPTY);
        $resource_slug = strtolower(implode('.', $resource_parts));
        return "{$resource_slug}.{$this->action}";
    }

    /**
     * Converts the event to an array representation for JSON serialization.
     * @return array The event as an array.
     */
    public function to_array(): array {
        return [
            'event_id' => $this->event_id,
            'type' => $this->type,
            'resource' => $this->resource,
            'action' => $this->action,
            'resource_id' => $this->resource_id,
            'timestamp' => $this->timestamp,
            'triggered_by' => $this->triggered_by,
            'source_ip' => $this->source_ip,
            'data' => $this->data,
            'changes' => $this->changes,
        ];
    }

    /**
     * Converts the event to JSON.
     * @return string JSON representation of the event.
     */
    public function to_json(): string {
        return json_encode($this->to_array(), JSON_PRETTY_PRINT);
    }

    /**
     * Creates an Event from a Model for create operations.
     * @param Model $model The model that was created.
     * @param Auth|null $client The authenticated client.
     * @return Event The created event.
     */
    public static function from_model_create(Model $model, ?Auth $client = null): Event {
        return new self(
            resource: $model->get_class_shortname(),
            action: 'created',
            resource_id: $model->id,
            data: $model->to_representation(),
            changes: [],
            triggered_by: $client?->username ?? 'system',
            source_ip: $client?->ip_address ?? '127.0.0.1',
        );
    }

    /**
     * Creates an Event from a Model for update operations.
     * @param Model $model The model that was updated.
     * @param Model $initial_model The model before update.
     * @param Auth|null $client The authenticated client.
     * @return Event The created event.
     */
    public static function from_model_update(Model $model, Model $initial_model, ?Auth $client = null): Event {
        $before = $initial_model->to_representation();
        $after = $model->to_representation();

        # Calculate changes
        $changes = [
            'before' => [],
            'after' => [],
        ];

        foreach ($after as $key => $value) {
            $old_value = $before[$key] ?? null;
            if ($value !== $old_value) {
                $changes['before'][$key] = $old_value;
                $changes['after'][$key] = $value;
            }
        }

        return new self(
            resource: $model->get_class_shortname(),
            action: 'updated',
            resource_id: $model->id,
            data: $after,
            changes: $changes,
            triggered_by: $client?->username ?? 'system',
            source_ip: $client?->ip_address ?? '127.0.0.1',
        );
    }

    /**
     * Creates an Event from a Model for delete operations.
     * @param Model $model The model that was deleted.
     * @param Auth|null $client The authenticated client.
     * @return Event The created event.
     */
    public static function from_model_delete(Model $model, ?Auth $client = null): Event {
        return new self(
            resource: $model->get_class_shortname(),
            action: 'deleted',
            resource_id: $model->id,
            data: $model->to_representation(),
            changes: [],
            triggered_by: $client?->username ?? 'system',
            source_ip: $client?->ip_address ?? '127.0.0.1',
        );
    }

    /**
     * Gets all available event types for documentation.
     * @return array List of event type patterns.
     */
    public static function get_event_types(): array {
        return [
            # Firewall events
            'firewall.rule.created',
            'firewall.rule.updated',
            'firewall.rule.deleted',
            'firewall.alias.created',
            'firewall.alias.updated',
            'firewall.alias.deleted',
            'firewall.nat.port.forward.created',
            'firewall.nat.port.forward.updated',
            'firewall.nat.port.forward.deleted',

            # System events
            'system.config.changed',
            'restapi.settings.updated',

            # Network events
            'network.interface.created',
            'network.interface.updated',
            'network.interface.deleted',
            'routing.gateway.created',
            'routing.gateway.updated',
            'routing.gateway.deleted',
            'static.route.created',
            'static.route.updated',
            'static.route.deleted',

            # VPN events
            'open.vpn.server.created',
            'open.vpn.server.updated',
            'open.vpn.server.deleted',
            'wire.guard.tunnel.created',
            'wire.guard.tunnel.updated',
            'wire.guard.tunnel.deleted',

            # Service events
            'dhcp.server.updated',
            'dns.resolver.updated',

            # User events
            'user.created',
            'user.updated',
            'user.deleted',

            # Certificate events
            'certificate.created',
            'certificate.deleted',

            # Wildcard patterns
            '*.created',
            '*.updated',
            '*.deleted',
            '*', # Match all events
        ];
    }
}
