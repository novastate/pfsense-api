# Changelog v2.9.0

> **Release Date:** 2024-12-30
> **Compatibility:** pfSense 2.7.x, 2.8.x, Plus 24.x

---

## New Features

### Rate Limiting
Protect your API from abuse with configurable rate limits.

- **Per-minute and per-hour limits** - Default: 60/min, 1000/hour
- **Burst allowance** - Extra requests for short traffic spikes
- **Per-IP and per-API-key tracking** - Fair usage across clients
- **Whitelist support** - Exempt trusted IPs (localhost always exempt)
- **Response headers** - `X-RateLimit-Limit`, `X-RateLimit-Remaining`, `X-RateLimit-Reset`

```bash
# Example response headers
X-RateLimit-Limit: 60
X-RateLimit-Remaining: 45
X-RateLimit-Reset: 1704067260
```

### Webhook Events
Real-time notifications when resources change.

- **Event types** - `*.created`, `*.updated`, `*.deleted`
- **Pattern matching** - Subscribe to `firewall.*`, `*.created`, or specific events
- **HMAC-SHA256 signatures** - Verify webhook authenticity via `X-Webhook-Signature`
- **Retry logic** - Automatic retries at 10s, 60s, 300s on failure
- **Async delivery** - Non-blocking event dispatch

```bash
# Create a webhook
curl -X POST https://pfsense/api/v2/webhooks \
  -H "X-API-Key: your_key" \
  -d '{
    "name": "My Webhook",
    "url": "https://example.com/webhook",
    "secret": "your_secret_key_min_16_chars",
    "events": ["firewall.*", "*.created"]
  }'
```

### Audit Logging
Complete API request/response logging for compliance.

- **Full request logging** - Method, endpoint, user, IP, duration
- **PII masking** - Passwords, secrets, and tokens automatically redacted
- **Log rotation** - 10MB files, 10 files max
- **Syslog integration** - Forward to external SIEM systems
- **Configurable retention** - 7-365 days

```bash
# View audit logs
curl https://pfsense/api/v2/audit/logs \
  -H "X-API-Key: your_key"
```

### Request Correlation IDs
Track requests across systems with unique IDs.

- **Auto-generated UUIDs** - Every request gets a unique ID
- **Pass-through support** - Send your own `X-Request-ID` header
- **Included in responses** - `X-Request-ID` header in all responses
- **Audit log integration** - Correlate logs with request IDs

### Response Caching
Improve performance with intelligent caching.

- **APCu integration** - In-memory caching when available
- **File fallback** - Works without APCu extension
- **ETag support** - Conditional requests via `If-None-Match`
- **304 Not Modified** - Bandwidth savings for unchanged data
- **Configurable TTL** - 30-3600 seconds

```bash
# Conditional request
curl https://pfsense/api/v2/firewall/rules \
  -H "X-API-Key: your_key" \
  -H 'If-None-Match: "abc123..."'

# Returns 304 if unchanged
```

### Cursor Pagination
Efficient pagination for large datasets.

- **Cursor-based navigation** - Stable pagination even with data changes
- **Forward/backward** - Navigate in both directions
- **HATEOAS links** - `prev`/`next` links in responses
- **Backward compatible** - Still supports `limit`/`offset`

```bash
# Using cursor pagination
curl "https://pfsense/api/v2/firewall/rules?cursor=eyJ2Ijo...&limit=50"
```

### Partial Success in Batch Operations
Better handling of bulk operations.

- **207 Multi-Status** - Individual status per item
- **Detailed results** - Success/failure tracking with errors
- **Summary stats** - Total, succeeded, failed counts

```json
{
  "code": 207,
  "status": "multi-status",
  "data": {
    "successful": [{"index": 0, "id": 1, "status": 201}],
    "failed": [{"index": 1, "status": 400, "error": "Validation failed"}],
    "summary": {"total": 2, "succeeded": 1, "failed": 1}
  }
}
```

### API Key Improvements
Enhanced API key management.

- **Expiration dates** - Set keys to expire automatically
- **Usage tracking** - `last_used_at`, `use_count` fields
- **Created timestamp** - Know when keys were created

---

## New Endpoints

### System Health
```
GET /api/v2/system/health
```
Returns health status of critical system components.

| Check | Description |
|-------|-------------|
| config | Configuration file accessible |
| disk | Disk space usage (warning >80%, critical >90%) |
| memory | Memory usage monitoring |
| cpu | CPU load average |
| services | Critical services running (unbound, dpinger, syslogd) |
| gateways | Gateway status monitoring |

### System Backup
```
GET  /api/v2/system/backup          # List backups
GET  /api/v2/system/backup?id=xxx   # Download specific backup
POST /api/v2/system/backup          # Create new backup
POST /api/v2/system/backup/restore  # Restore from backup
```

Features:
- List and download existing backups
- Create new backups with optional encryption (AES-256-CBC)
- Restore from backup ID or uploaded config
- Partial restore (specific config sections)
- Auto-backup before restore

### Cache Status
```
GET    /api/v2/system/cache   # View cache statistics
DELETE /api/v2/system/cache   # Clear cache
```

### Audit Logs
```
GET /api/v2/audit/logs?limit=100&user=admin&action=CREATE
```

### Webhooks
```
GET    /api/v2/webhooks           # List webhooks
POST   /api/v2/webhooks           # Create webhook
GET    /api/v2/webhook/{id}       # Get webhook
PATCH  /api/v2/webhook/{id}       # Update webhook
DELETE /api/v2/webhook/{id}       # Delete webhook
POST   /api/v2/webhook/{id}/test  # Test webhook
```

### Diagnostics
```
POST /api/v2/diagnostics/ping
POST /api/v2/diagnostics/traceroute
POST /api/v2/diagnostics/dns_lookup
```

#### Ping
```json
{
  "host": "8.8.8.8",
  "count": 4,
  "source_ip": "192.168.1.1"
}
```

#### Traceroute
```json
{
  "host": "google.com",
  "max_hops": 30,
  "resolve_hostnames": true,
  "use_icmp": false
}
```

#### DNS Lookup
```json
{
  "host": "example.com",
  "type": "A",
  "server": "8.8.8.8"
}
```

---

## New Settings

Access via `GET/PATCH /api/v2/system/restapi/settings`

| Setting | Type | Default | Description |
|---------|------|---------|-------------|
| `rate_limit_enabled` | bool | true | Enable rate limiting |
| `rate_limit_per_minute` | int | 60 | Requests per minute |
| `rate_limit_per_hour` | int | 1000 | Requests per hour |
| `rate_limit_burst` | int | 10 | Burst allowance |
| `rate_limit_whitelist` | string | "" | Comma-separated exempt IPs |
| `webhooks_enabled` | bool | false | Enable webhooks |
| `audit_logging` | bool | false | Enable audit logging |
| `audit_log_reads` | bool | false | Log GET requests |
| `audit_log_retention` | int | 90 | Days to keep logs |
| `response_caching` | bool | false | Enable response caching |
| `cache_ttl` | int | 300 | Cache TTL in seconds |

---

## Bug Fixes

- Fixed memory exhaustion when reading large log files (#806)
- Fixed unsafe `$_SERVER` access (16 instances)
- Fixed unsafe array access after `explode()` (8 instances)
- Fixed `CURLOPT_SSL_VERIFYHOST` value (was 1, now 2)
- Fixed PHP 8.1+ `DateTime::getLastErrors()` compatibility
- Standardized `is_integer()` to `is_int()` (6 files)

---

## Breaking Changes

None. All changes are backward compatible.

---

## Upgrade Notes

1. New features are **disabled by default** - enable them in API settings
2. Rate limiting is **enabled by default** - whitelist IPs if needed
3. Audit logs stored in `/var/log/restapi/audit.log`
4. Cache stored in `/var/cache/restapi/` (file) or APCu (memory)

---

## Testing

After installation, run the test script:

```bash
./tools/test_new_endpoints.sh <pfsense_ip> <api_key>
```

---

*Full documentation: https://github.com/jaredhendrickson13/pfsense-api*
