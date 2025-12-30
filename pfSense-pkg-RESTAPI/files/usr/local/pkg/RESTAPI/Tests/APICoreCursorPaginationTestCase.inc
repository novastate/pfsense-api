<?php

namespace RESTAPI\Tests;

use RESTAPI\Core\CursorPagination;
use RESTAPI\Core\ModelSet;
use RESTAPI\Core\TestCase;

class APICoreCursorPaginationTestCase extends TestCase {
    /**
     * Test cursor encoding and decoding.
     */
    public function test_cursor_encoding(): void {
        $value = 'test-id-123';
        $encoded = CursorPagination::encode_cursor($value, 'after');

        # Cursor should be base64 encoded
        $this->assert_is_true(base64_decode($encoded, strict: true) !== false);

        # Decoded cursor should contain the original value
        $decoded = json_decode(base64_decode($encoded), true);
        $this->assert_equals($decoded['v'], $value);
        $this->assert_equals($decoded['d'], 'after');
        $this->assert_is_true(isset($decoded['t'])); # timestamp
    }

    /**
     * Test cursor with 'before' direction.
     */
    public function test_cursor_before_direction(): void {
        $value = 'item-50';
        $encoded = CursorPagination::encode_cursor($value, 'before');

        $decoded = json_decode(base64_decode($encoded), true);
        $this->assert_equals($decoded['d'], 'before');
    }

    /**
     * Test CursorPagination construction with cursor.
     */
    public function test_pagination_with_cursor(): void {
        $value = 'test-value';
        $cursor = CursorPagination::encode_cursor($value, 'after');

        $pagination = new CursorPagination(
            cursor: $cursor,
            limit: 25,
            sort_field: 'id',
        );

        $this->assert_equals($pagination->get_cursor_value(), $value);
        $this->assert_equals($pagination->get_direction(), 'after');
        $this->assert_equals($pagination->get_limit(), 25);
        $this->assert_equals($pagination->get_sort_field(), 'id');
    }

    /**
     * Test CursorPagination with no cursor.
     */
    public function test_pagination_without_cursor(): void {
        $pagination = new CursorPagination(
            cursor: null,
            limit: 50,
        );

        $this->assert_is_true($pagination->get_cursor_value() === null);
        $this->assert_equals($pagination->get_limit(), 50);
    }

    /**
     * Test max limit enforcement.
     */
    public function test_max_limit_enforcement(): void {
        $pagination = new CursorPagination(
            cursor: null,
            limit: 1000, # Over the MAX_LIMIT of 500
        );

        $this->assert_equals($pagination->get_limit(), CursorPagination::MAX_LIMIT);
    }

    /**
     * Test pagination info generation.
     */
    public function test_pagination_info(): void {
        # Create a mock ModelSet with array-like data
        $items = [];
        for ($i = 1; $i <= 60; $i++) {
            $items[] = ['id' => $i, 'name' => "Item $i"];
        }

        # Use reflection to test the private method
        $pagination = new CursorPagination(cursor: null, limit: 50);

        $class = new \ReflectionClass(CursorPagination::class);
        $method = $class->getMethod('generate_pagination_info');
        $method->setAccessible(true);

        # Test with has_more = true
        $info = $method->invoke($pagination, array_slice($items, 0, 50), true, 60);

        $this->assert_equals($info['has_more'], true);
        $this->assert_equals($info['total_count'], 60);
        $this->assert_equals($info['limit'], 50);
        $this->assert_is_true(isset($info['prev_cursor']));
        $this->assert_is_true(isset($info['next_cursor']));
    }

    /**
     * Test pagination links creation.
     */
    public function test_pagination_links_creation(): void {
        $pagination_info = [
            'has_more' => true,
            'prev_cursor' => CursorPagination::encode_cursor(1, 'before'),
            'next_cursor' => CursorPagination::encode_cursor(50, 'after'),
            'limit' => 50,
        ];

        $links = CursorPagination::create_pagination_links('/api/v2/firewall/rules', $pagination_info);

        $this->assert_is_true(isset($links['prev']));
        $this->assert_is_true(isset($links['next']));
        $this->assert_is_true(str_contains($links['prev'], 'cursor='));
        $this->assert_is_true(str_contains($links['next'], 'cursor='));
        $this->assert_is_true(str_contains($links['prev'], 'limit=50'));
    }

    /**
     * Test from_request static method.
     */
    public function test_from_request(): void {
        # Without cursor, should return null
        $result = CursorPagination::from_request(['limit' => 50]);
        $this->assert_is_true($result === null);

        # With cursor, should return CursorPagination instance
        $cursor = CursorPagination::encode_cursor('item-25', 'after');
        $result = CursorPagination::from_request([
            'cursor' => $cursor,
            'limit' => 25,
        ]);

        $this->assert_is_true($result !== null);
        $this->assert_is_true($result instanceof CursorPagination);
        $this->assert_equals($result->get_cursor_value(), 'item-25');
    }

    /**
     * Test invalid cursor handling.
     */
    public function test_invalid_cursor_handling(): void {
        # Invalid base64 should throw ValidationError
        $threw_error = false;
        try {
            new CursorPagination(cursor: 'not-valid-base64!!!', limit: 50);
        } catch (\RESTAPI\Responses\ValidationError $e) {
            $threw_error = true;
            $this->assert_is_true(str_contains($e->response_id, 'CURSOR'));
        }
        $this->assert_is_true($threw_error);
    }

    /**
     * Test invalid cursor JSON handling.
     */
    public function test_invalid_cursor_json_handling(): void {
        # Valid base64 but invalid JSON
        $threw_error = false;
        try {
            $invalid_cursor = base64_encode('not-json');
            new CursorPagination(cursor: $invalid_cursor, limit: 50);
        } catch (\RESTAPI\Responses\ValidationError $e) {
            $threw_error = true;
        }
        $this->assert_is_true($threw_error);
    }
}
