#!/bin/sh
#
# Test script for new REST API endpoints
# Run this after installing the package on pfSense
#
# Usage: ./test_new_endpoints.sh <pfsense_ip> <api_key>
#

PFSENSE_IP="${1:-192.168.1.1}"
API_KEY="${2:-your_api_key_here}"
BASE_URL="https://${PFSENSE_IP}/api/v2"

# Colors for output
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
NC='\033[0m' # No Color

# Counter for results
PASSED=0
FAILED=0

# Helper function to make API calls
api_call() {
    method="$1"
    endpoint="$2"
    data="$3"

    if [ -n "$data" ]; then
        curl -sk -X "$method" \
            -H "X-API-Key: ${API_KEY}" \
            -H "Content-Type: application/json" \
            -d "$data" \
            "${BASE_URL}${endpoint}" 2>/dev/null
    else
        curl -sk -X "$method" \
            -H "X-API-Key: ${API_KEY}" \
            "${BASE_URL}${endpoint}" 2>/dev/null
    fi
}

# Test function
test_endpoint() {
    name="$1"
    method="$2"
    endpoint="$3"
    data="$4"
    expected_code="$5"

    printf "Testing: %-45s " "$name"

    response=$(api_call "$method" "$endpoint" "$data")
    code=$(echo "$response" | grep -o '"code":[0-9]*' | head -1 | cut -d: -f2)

    if [ "$code" = "$expected_code" ]; then
        printf "${GREEN}PASS${NC} (code: %s)\n" "$code"
        PASSED=$((PASSED + 1))
    else
        printf "${RED}FAIL${NC} (expected: %s, got: %s)\n" "$expected_code" "$code"
        FAILED=$((FAILED + 1))
    fi
}

# Check for rate limit headers
test_rate_limit_headers() {
    printf "Testing: %-45s " "Rate limit headers present"

    headers=$(curl -sk -I -X GET \
        -H "X-API-Key: ${API_KEY}" \
        "${BASE_URL}/status" 2>/dev/null)

    if echo "$headers" | grep -q "X-RateLimit"; then
        printf "${GREEN}PASS${NC}\n"
        PASSED=$((PASSED + 1))
    else
        printf "${RED}FAIL${NC} (no X-RateLimit headers)\n"
        FAILED=$((FAILED + 1))
    fi
}

# Check for request ID header
test_request_id_header() {
    printf "Testing: %-45s " "X-Request-ID header present"

    headers=$(curl -sk -I -X GET \
        -H "X-API-Key: ${API_KEY}" \
        "${BASE_URL}/status" 2>/dev/null)

    if echo "$headers" | grep -q "X-Request-ID"; then
        printf "${GREEN}PASS${NC}\n"
        PASSED=$((PASSED + 1))
    else
        printf "${RED}FAIL${NC} (no X-Request-ID header)\n"
        FAILED=$((FAILED + 1))
    fi
}

# Test ETag headers
test_etag_headers() {
    printf "Testing: %-45s " "ETag header present (if caching enabled)"

    headers=$(curl -sk -I -X GET \
        -H "X-API-Key: ${API_KEY}" \
        "${BASE_URL}/status" 2>/dev/null)

    if echo "$headers" | grep -qi "ETag"; then
        printf "${GREEN}PASS${NC}\n"
        PASSED=$((PASSED + 1))
    else
        printf "${YELLOW}SKIP${NC} (caching may be disabled)\n"
    fi
}

echo "=============================================="
echo "  pfSense REST API - New Endpoints Test Suite"
echo "=============================================="
echo ""
echo "Target: ${BASE_URL}"
echo ""

# Verify connectivity first
printf "Checking connectivity... "
if curl -sk --connect-timeout 5 "${BASE_URL}/status" >/dev/null 2>&1; then
    printf "${GREEN}OK${NC}\n\n"
else
    printf "${RED}FAILED${NC}\n"
    echo "Cannot connect to ${BASE_URL}"
    exit 1
fi

echo "--- Core Features ---"
test_rate_limit_headers
test_request_id_header
test_etag_headers
echo ""

echo "--- System Health Endpoint ---"
test_endpoint "GET /system/health" "GET" "/system/health" "" "200"
echo ""

echo "--- System Backup Endpoints ---"
test_endpoint "GET /system/backup (list)" "GET" "/system/backup" "" "200"
test_endpoint "POST /system/backup (create)" "POST" "/system/backup" '{"description":"API test backup"}' "200"
echo ""

echo "--- Cache Status Endpoint ---"
test_endpoint "GET /system/cache" "GET" "/system/cache" "" "200"
echo ""

echo "--- Audit Logs Endpoint ---"
test_endpoint "GET /audit/logs" "GET" "/audit/logs" "" "200"
echo ""

echo "--- Webhook Endpoints ---"
test_endpoint "GET /webhooks (list)" "GET" "/webhooks" "" "200"
echo ""

echo "--- Diagnostics Endpoints ---"
test_endpoint "POST /diagnostics/ping" "POST" "/diagnostics/ping" '{"host":"127.0.0.1","count":2}' "200"
test_endpoint "POST /diagnostics/ping (invalid)" "POST" "/diagnostics/ping" '{}' "400"
test_endpoint "POST /diagnostics/traceroute" "POST" "/diagnostics/traceroute" '{"host":"127.0.0.1","max_hops":5}' "200"
test_endpoint "POST /diagnostics/dns_lookup" "POST" "/diagnostics/dns_lookup" '{"host":"localhost","type":"A"}' "200"
echo ""

echo "--- API Settings (new fields) ---"
test_endpoint "GET /system/restapi/settings" "GET" "/system/restapi/settings" "" "200"
echo ""

# Summary
echo "=============================================="
echo "  Test Results"
echo "=============================================="
printf "  Passed: ${GREEN}%d${NC}\n" "$PASSED"
printf "  Failed: ${RED}%d${NC}\n" "$FAILED"
echo "=============================================="

if [ "$FAILED" -gt 0 ]; then
    exit 1
fi
exit 0
