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

use RESTAPI\Responses\ValidationError;

/**
 * Handles cursor-based pagination for API responses.
 * Provides efficient pagination for large datasets without the issues of limit/offset.
 */
class CursorPagination {
    use BaseTraits;

    /**
     * @var string|null $cursor The current cursor position.
     */
    private ?string $cursor = null;

    /**
     * @var int $limit The number of items to return per page.
     */
    private int $limit;

    /**
     * @var string $sort_field The field used for cursor positioning.
     */
    private string $sort_field = 'id';

    /**
     * @var string $direction Direction: 'after' or 'before'.
     */
    private string $direction = 'after';

    /**
     * Default page size.
     */
    public const DEFAULT_LIMIT = 50;

    /**
     * Maximum page size.
     */
    public const MAX_LIMIT = 500;

    /**
     * Constructs a new CursorPagination instance.
     * @param string|null $cursor The cursor string (base64 encoded).
     * @param int $limit The number of items per page.
     * @param string $sort_field The field to use for cursor positioning.
     */
    public function __construct(
        ?string $cursor = null,
        int $limit = self::DEFAULT_LIMIT,
        string $sort_field = 'id',
    ) {
        $this->cursor = $cursor;
        $this->limit = min($limit, self::MAX_LIMIT);
        $this->sort_field = $sort_field;

        # Decode cursor if provided
        if ($this->cursor) {
            $this->decode_cursor();
        }
    }

    /**
     * Encodes cursor data to a base64 string.
     * @param mixed $value The cursor value (typically an ID or timestamp).
     * @param string $direction The direction ('after' or 'before').
     * @return string The encoded cursor.
     */
    public static function encode_cursor(mixed $value, string $direction = 'after'): string {
        $data = [
            'v' => $value,
            'd' => $direction,
            't' => time(),
        ];
        return base64_encode(json_encode($data));
    }

    /**
     * Decodes the cursor and extracts position information.
     * @throws ValidationError If the cursor is invalid.
     */
    private function decode_cursor(): void {
        $decoded = base64_decode($this->cursor, strict: true);

        if ($decoded === false) {
            throw new ValidationError(
                message: 'Invalid cursor format.',
                response_id: 'CURSOR_INVALID_FORMAT',
            );
        }

        $data = json_decode($decoded, associative: true);

        if (!$data || !isset($data['v'])) {
            throw new ValidationError(
                message: 'Invalid cursor data.',
                response_id: 'CURSOR_INVALID_DATA',
            );
        }

        $this->cursor = $data['v'];
        $this->direction = $data['d'] ?? 'after';
    }

    /**
     * Gets the cursor value (decoded).
     * @return mixed The cursor value.
     */
    public function get_cursor_value(): mixed {
        return $this->cursor;
    }

    /**
     * Gets the cursor direction.
     * @return string 'after' or 'before'.
     */
    public function get_direction(): string {
        return $this->direction;
    }

    /**
     * Gets the page limit.
     * @return int The limit.
     */
    public function get_limit(): int {
        return $this->limit;
    }

    /**
     * Gets the sort field.
     * @return string The sort field name.
     */
    public function get_sort_field(): string {
        return $this->sort_field;
    }

    /**
     * Applies cursor pagination to a ModelSet and returns paginated results.
     * @param ModelSet $model_set The full ModelSet to paginate.
     * @return array Associative array with 'data', 'pagination' keys.
     */
    public function paginate(ModelSet $model_set): array {
        $items = $model_set->model_objects;
        $total_count = count($items);

        # If cursor is provided, filter items based on cursor position
        if ($this->cursor !== null) {
            $items = $this->filter_by_cursor($items);
        }

        # Get one more than limit to check if there are more items
        $has_more = count($items) > $this->limit;
        $items = array_slice($items, 0, $this->limit);

        # Generate cursors for navigation
        $pagination = $this->generate_pagination_info($items, $has_more, $total_count);

        return [
            'data' => $items,
            'pagination' => $pagination,
        ];
    }

    /**
     * Filters items based on cursor position.
     * @param array $items The items to filter.
     * @return array Filtered items.
     */
    private function filter_by_cursor(array $items): array {
        $cursor_value = $this->cursor;
        $sort_field = $this->sort_field;
        $found = false;
        $filtered = [];

        foreach ($items as $item) {
            $item_value = $this->get_item_value($item, $sort_field);

            if ($this->direction === 'after') {
                # Include items after the cursor
                if ($found) {
                    $filtered[] = $item;
                }
                if ($item_value === $cursor_value || $item_value == $cursor_value) {
                    $found = true;
                }
            } else {
                # Include items before the cursor
                if ($item_value === $cursor_value || $item_value == $cursor_value) {
                    break;
                }
                $filtered[] = $item;
            }
        }

        return $filtered;
    }

    /**
     * Gets a value from an item (Model or array).
     * @param mixed $item The item.
     * @param string $field The field name.
     * @return mixed The field value.
     */
    private function get_item_value(mixed $item, string $field): mixed {
        if ($item instanceof Model) {
            return $item->$field->value ?? $item->id ?? null;
        }
        if (is_array($item)) {
            return $item[$field] ?? null;
        }
        return null;
    }

    /**
     * Generates pagination info including cursors.
     * @param array $items The paginated items.
     * @param bool $has_more Whether there are more items.
     * @param int $total_count Total count before pagination.
     * @return array Pagination info.
     */
    private function generate_pagination_info(array $items, bool $has_more, int $total_count): array {
        $pagination = [
            'has_more' => $has_more,
            'total_count' => $total_count,
            'limit' => $this->limit,
        ];

        if (!empty($items)) {
            # Get first and last items for cursors
            $first_item = reset($items);
            $last_item = end($items);

            $first_value = $this->get_item_value($first_item, $this->sort_field);
            $last_value = $this->get_item_value($last_item, $this->sort_field);

            # Only include cursors if we have valid values
            if ($first_value !== null) {
                $pagination['prev_cursor'] = self::encode_cursor($first_value, 'before');
            }

            if ($has_more && $last_value !== null) {
                $pagination['next_cursor'] = self::encode_cursor($last_value, 'after');
            }
        }

        return $pagination;
    }

    /**
     * Creates pagination response data for API responses.
     * @param string $base_url The base URL for pagination links.
     * @param array $pagination_info The pagination info from paginate().
     * @return array HATEOAS-compatible pagination links.
     */
    public static function create_pagination_links(string $base_url, array $pagination_info): array {
        $links = [];

        if (isset($pagination_info['prev_cursor'])) {
            $links['prev'] = $base_url . '?cursor=' . urlencode($pagination_info['prev_cursor']) .
                '&limit=' . $pagination_info['limit'];
        }

        if (isset($pagination_info['next_cursor'])) {
            $links['next'] = $base_url . '?cursor=' . urlencode($pagination_info['next_cursor']) .
                '&limit=' . $pagination_info['limit'];
        }

        return $links;
    }

    /**
     * Parses cursor pagination parameters from request data.
     * @param array $request_data The request data.
     * @return CursorPagination|null A CursorPagination instance if cursor params present, null otherwise.
     */
    public static function from_request(array $request_data): ?self {
        # Check if cursor pagination is being used
        if (!isset($request_data['cursor'])) {
            return null;
        }

        return new self(
            cursor: $request_data['cursor'] ?? null,
            limit: $request_data['limit'] ?? self::DEFAULT_LIMIT,
            sort_field: $request_data['sort_by'] ?? 'id',
        );
    }
}
