# pfSense REST API - Förbättringsplan

> **Mål:** Skapa den bästa REST API för pfSense
> **Basversion:** 2.8.1
> **Datum:** 2024-12-29

---

## Innehållsförteckning

1. [Sammanfattning](#sammanfattning)
2. [Kritiska Tillägg](#kritiska-tillägg)
3. [Viktiga Förbättringar](#viktiga-förbättringar)
4. [Nya Endpoints](#nya-endpoints)
5. [Kodkvalitetsförbättringar](#kodkvalitetsförbättringar-genomförda)
6. [Implementeringsordning](#implementeringsordning)

---

## Sammanfattning

### Nuvarande Status

| Komponent | Status | Kvalitet |
|-----------|--------|----------|
| Autentisering | Komplett | Hög (3 metoder: Basic, Key, JWT) |
| Auktorisering | Komplett | Hög (pfSense privilege integration) |
| Caching | ✅ **IMPLEMENTERAD** | Hög (APCu + fil-fallback, ETag) |
| Rate Limiting | ✅ **IMPLEMENTERAD** | Hög (sliding window, per-IP/key) |
| Felhantering | Bra | Hög (14 typade fel, OpenAPI) |
| Webhooks | ✅ **IMPLEMENTERAD** | Hög (HMAC, retry, async) |
| Events | ✅ **IMPLEMENTERAD** | Hög (create/update/delete events) |
| Bulk Operations | ✅ **FÖRBÄTTRAD** | Hög (partial success, 207 Multi-Status) |
| Pagination | ✅ **FÖRBÄTTRAD** | Hög (cursor-baserad + limit/offset) |
| Logging | ✅ **IMPLEMENTERAD** | Hög (full audit trail, PII masking) |
| Correlation IDs | ✅ **IMPLEMENTERAD** | Hög (X-Request-ID header) |
| HATEOAS | Implementerad | Medium (konfigurerbar) |
| GraphQL | Grundläggande | Medium |
| Backup/Restore | ✅ **IMPLEMENTERAD** | Hög (encrypt, partial restore) |
| Health Check | ✅ **IMPLEMENTERAD** | Hög (disk, memory, services, gateways) |
| Diagnostics | ✅ **IMPLEMENTERAD** | Hög (ping, traceroute, DNS) |

### Endpoints Statistik

- **235+ totalt** endpoint-filer
- **163 unika** Models
- **210+** REST endpoints
- **38** endpoints med bulk operations (PUT)
- **84** endpoints med full CRUD
- **7** nya utility endpoints

---

## Kritiska Tillägg

### 1. Rate Limiting ✅ IMPLEMENTERAD

**Prioritet:** 🔴 KRITISK
**Status:** ✅ Komplett
**Implementerad:** 2024-12-29

#### Implementerade funktioner
- [x] Sliding window rate limiting
- [x] Token bucket för burst traffic
- [x] Per-IP rate limiting
- [x] Per-API-key rate limiting
- [x] Konfigurerbara limits i RESTAPISettings
- [x] Response headers: X-RateLimit-Limit, X-RateLimit-Remaining, X-RateLimit-Reset
- [x] 429 Too Many Requests response med Retry-After header
- [x] Whitelist för trusted IPs (localhost alltid exempt)

#### Skapade filer
```
Core/RateLimiter.inc              ✅
Core/Endpoint.inc                 ✅ (modifierad)
Models/RESTAPISettings.inc        ✅ (modifierad)
Responses/TooManyRequestsError.inc ✅
Tests/APICoreRateLimiterTestCase.inc ✅
```

---

### 2. Webhooks/Events System ✅ IMPLEMENTERAD

**Prioritet:** 🔴 KRITISK
**Status:** ✅ Komplett
**Implementerad:** 2024-12-29

#### Implementerade funktioner
- [x] Webhook Model (CRUD) med name, url, secret, events, enabled
- [x] WebhookEndpoint / WebhooksEndpoint / WebhookTestEndpoint
- [x] Event dispatcher i Model base class (create/update/delete)
- [x] HMAC-SHA256 signature för payload verification (X-Webhook-Signature)
- [x] Retry logic med exponential backoff (10s, 60s, 300s)
- [x] Event filtering med wildcard support (*, *.created, firewall.*)
- [x] Async webhook delivery via queue
- [x] Konfigurerbar på/av i RESTAPISettings

#### Event Format
```json
{
  "event_id": "uuid-v4",
  "type": "firewall.rule.created",
  "resource": "FirewallRule",
  "action": "created",
  "resource_id": 1,
  "timestamp": "2024-12-29T12:00:00+00:00",
  "triggered_by": "admin",
  "source_ip": "192.168.1.100",
  "data": { ... },
  "changes": { "before": {...}, "after": {...} }
}
```

#### Skapade filer
```
Core/Event.inc                    ✅
Core/WebhookDispatcher.inc        ✅
Models/Webhook.inc                ✅
Models/RESTAPISettings.inc        ✅ (modifierad - webhooks_enabled)
Endpoints/WebhookEndpoint.inc     ✅
Endpoints/WebhooksEndpoint.inc    ✅
Endpoints/WebhookTestEndpoint.inc ✅
Core/Model.inc                    ✅ (modifierad - dispatch_webhook_event)
Tests/APICoreWebhookTestCase.inc  ✅
```

---

### 3. API Audit Trail ✅ IMPLEMENTERAD

**Prioritet:** 🔴 KRITISK
**Status:** ✅ Komplett
**Implementerad:** 2024-12-29

#### Implementerade funktioner
- [x] AuditLogger class med full request logging
- [x] Request ID generation (UUID v4)
- [x] Before/after change tracking i request data
- [x] Audit log Model (read-only via API)
- [x] Log rotation (10MB per fil, 10 filer max)
- [x] Filtrerbar audit log endpoint
- [x] Export till syslog för extern integration
- [x] PII masking för känslig data (password, secret, key, token, etc.)
- [x] Konfigurerbar loggning (enabled, log reads, retention)
- [x] Response summarization för effektiv loggning

#### Audit Log Format
```json
{
  "timestamp": "2024-12-29T12:00:00+00:00",
  "request_id": "uuid-v4",
  "action": "CREATE",
  "method": "POST",
  "endpoint": "/api/v2/firewall/rule",
  "resource": "FirewallRule",
  "resource_id": 1,
  "user": "admin",
  "ip_address": "192.168.1.100",
  "status_code": 200,
  "duration_ms": 45.2,
  "request": { ... },
  "response_summary": { "code": 200, "data_count": 1 }
}
```

#### Skapade filer
```
Core/AuditLogger.inc              ✅
Models/AuditLog.inc               ✅
Models/RESTAPISettings.inc        ✅ (modifierad - audit_logging, audit_log_reads, audit_log_retention)
Endpoints/AuditLogsEndpoint.inc   ✅
Core/Endpoint.inc                 ✅ (modifierad - log_audit_event)
Tests/APICoreAuditLoggerTestCase.inc ✅
```

---

### 4. Token Expiration & Rotation ✅ IMPLEMENTERAD

**Prioritet:** 🟠 HÖG
**Status:** ✅ Komplett
**Implementerad:** 2024-12-29

#### Implementerade funktioner
- [x] Expiration date för API keys (ISO 8601 format)
- [x] Last used tracking med timestamp
- [x] Use count tracking
- [x] Created at timestamp
- [x] is_expired() check i authenticate()
- [x] get_expires_in() helper method
- [x] Automatic usage tracking update

#### Nya fält i RESTAPIKey
```php
public StringField $expires_at;      # ISO 8601 expiration timestamp
public StringField $last_used_at;    # ISO 8601 last usage timestamp
public IntegerField $use_count;      # Number of times used
public StringField $created_at;      # ISO 8601 creation timestamp
```

#### Ändrade filer
```
Models/RESTAPIKey.inc         ✅ (modifierad - nya fält, is_expired, get_expires_in, update_usage_tracking)
```

---

## Viktiga Förbättringar

### 5. In-Memory Caching ✅ IMPLEMENTERAD

**Prioritet:** 🟡 MEDIUM
**Status:** ✅ Komplett
**Implementerad:** 2024-12-29

#### Implementerade funktioner
- [x] APCu integration (om tillgänglig)
- [x] Fallback till fil-cache (/var/cache/restapi)
- [x] Cache invalidation (delete, invalidate_pattern)
- [x] ETag header generation
- [x] If-None-Match handling (304 Not Modified)
- [x] Cache-Control headers
- [x] Cache statistics endpoint (/api/v2/system/cache)
- [x] Konfigurerbar TTL (30-3600 sekunder)

#### Skapade filer
```
Core/ResponseCache.inc            ✅
Responses/NotModifiedError.inc    ✅
Endpoints/CacheStatusEndpoint.inc ✅
Models/RESTAPISettings.inc        ✅ (response_caching, cache_ttl)
Tests/APICoreResponseCacheTestCase.inc ✅
```

---

### 6. Request Correlation IDs ✅ IMPLEMENTERAD

**Prioritet:** 🟡 MEDIUM
**Status:** ✅ Komplett
**Implementerad:** 2024-12-29

#### Implementerade funktioner
- [x] UUID v4 generation
- [x] Accept incoming X-Request-ID header
- [x] Validate incoming ID (alphanumeric with dashes, max 64 chars)
- [x] Include X-Request-ID in all responses
- [x] Include in all audit logs
- [x] Include in error responses

#### Ändrade filer
```
Core/Endpoint.inc                 ✅ (request_id property, init_request_id, set_request_id_header)
Core/AuditLogger.inc              ✅ (accepts external request_id in constructor)
Tests/APICoreRequestCorrelationTestCase.inc ✅
```

---

### 7. Cursor-baserad Pagination ✅ IMPLEMENTERAD

**Prioritet:** 🟡 MEDIUM
**Status:** ✅ Komplett
**Implementerad:** 2024-12-29

#### Implementerade funktioner
- [x] Base64-encoded cursor med värde, direction, timestamp
- [x] Forward och backward navigation ('after'/'before')
- [x] Max limit enforcement (500 items)
- [x] HATEOAS pagination links (prev/next)
- [x] Total count i pagination info
- [x] Bakåtkompatibelt med limit/offset

#### Skapade filer
```
Core/CursorPagination.inc                     ✅
Core/Endpoint.inc                             ✅ (cursor property, validate_cursor)
Tests/APICoreCursorPaginationTestCase.inc     ✅
```

#### Användning
```php
// Request
GET /api/v2/firewall/rules?cursor=eyJ2IjoxMDAsImQiOiJhZnRlciIsInQiOjE3MDQwMDAwMDB9&limit=50

// Response
{
    "data": [...],
    "_links": {
        "prev": "/api/v2/firewall/rules?cursor=...&limit=50",
        "next": "/api/v2/firewall/rules?cursor=...&limit=50"
    }
}
```

---

### 8. Partial Success i Batch Operations ✅ IMPLEMENTERAD

**Prioritet:** 🟡 MEDIUM
**Status:** ✅ Komplett
**Implementerad:** 2024-12-29

#### Implementerade funktioner
- [x] MultiStatusResponse (207 Multi-Status)
- [x] BatchOperation helper class
- [x] Batch create, update, delete operations
- [x] Success/failure tracking per item
- [x] Summary med total, succeeded, failed counts
- [x] Konfigurerbar allow_partial_success flag

#### Skapade filer
```
Responses/MultiStatusResponse.inc             ✅
Core/BatchOperation.inc                       ✅
Tests/APICoreBatchOperationTestCase.inc       ✅
```

#### Response format
```json
{
    "code": 207,
    "status": "multi-status",
    "data": {
        "successful": [
            {"index": 0, "id": 1, "status": 201, "data": {...}},
            {"index": 1, "id": 2, "status": 201, "data": {...}}
        ],
        "failed": [
            {"index": 2, "status": 400, "error": "Validation failed", "response_id": "VALIDATION_ERROR"}
        ],
        "summary": {
            "total": 3,
            "succeeded": 2,
            "failed": 1
        }
    }
}
```

---

## Nya Endpoints

### 9. System Backup & Restore ✅ IMPLEMENTERAD

**Prioritet:** 🔴 HÖG
**Status:** ✅ Komplett
**Implementerad:** 2024-12-29

#### Implementerade funktioner
- [x] Lista tillgängliga backups
- [x] Ladda ner backup (base64 encoded)
- [x] Skapa ny backup med beskrivning
- [x] Kryptera backup med AES-256-CBC
- [x] Återställ från befintlig backup (by ID)
- [x] Återställ från uploadad config (base64)
- [x] Dekryptera krypterade backups
- [x] Partiell restore (specifika områden)
- [x] Automatisk pre-restore backup
- [x] Schemalagd reboot efter restore

#### Skapade filer
```
Endpoints/SystemBackupEndpoint.inc         ✅ (GET/POST /api/v2/system/backup)
Endpoints/SystemBackupRestoreEndpoint.inc  ✅ (POST /api/v2/system/backup/restore)
```

#### API Endpoints

| Endpoint | Metod | Beskrivning |
|----------|-------|-------------|
| `/api/v2/system/backup` | GET | Lista backups eller ladda ner specifik |
| `/api/v2/system/backup` | POST | Skapa ny backup |
| `/api/v2/system/backup/restore` | POST | Återställ från backup |

---

### 10. System Health Check ✅ IMPLEMENTERAD

**Prioritet:** 🟡 MEDIUM
**Status:** ✅ Komplett
**Implementerad:** 2024-12-29

#### Implementerade funktioner
- [x] Config file accessibility check
- [x] Disk space monitoring (warning >80%, critical >90%)
- [x] Memory usage monitoring
- [x] CPU load monitoring
- [x] Critical services check (unbound, dpinger, syslogd)
- [x] Gateway status monitoring
- [x] System uptime
- [x] pfSense version info

#### Skapade filer
```
Endpoints/SystemHealthEndpoint.inc    ✅ (GET /api/v2/system/health)
```

#### Response Format
```json
{
    "status": "healthy",
    "timestamp": "2024-12-29T12:00:00+00:00",
    "checks": {
        "config": {"status": "healthy"},
        "disk": {"status": "healthy", "used_percent": 45.2},
        "memory": {"status": "healthy", "used_percent": 62.1},
        "cpu": {"status": "healthy", "load_1m": 0.45},
        "services": {"status": "healthy"},
        "gateways": {"status": "healthy", "total_gateways": 2}
    },
    "uptime": {"seconds": 86400, "formatted": "1 days, 0 hours, 0 minutes"},
    "version": {"product": "pfSense", "version": "2.8.0"}
}
```

---

### 11. Diagnostics Endpoints ✅ IMPLEMENTERAD

**Prioritet:** 🟡 MEDIUM
**Status:** ✅ Komplett
**Implementerad:** 2024-12-29

#### Implementerade endpoints

| Endpoint | Metod | Beskrivning |
|----------|-------|-------------|
| `/api/v2/diagnostics/ping` | POST | Kör ping test |
| `/api/v2/diagnostics/traceroute` | POST | Kör traceroute |
| `/api/v2/diagnostics/dns_lookup` | POST | DNS lookup |

#### Skapade filer
```
Endpoints/DiagnosticsPingEndpoint.inc        ✅
Endpoints/DiagnosticsTracerouteEndpoint.inc  ✅
Endpoints/DiagnosticsDNSLookupEndpoint.inc   ✅
```

#### Ping Endpoint
```json
POST /api/v2/diagnostics/ping
{
    "host": "8.8.8.8",
    "count": 4,
    "source_ip": "192.168.1.1"
}

Response:
{
    "host": "8.8.8.8",
    "success": true,
    "packets_transmitted": 4,
    "packets_received": 4,
    "packet_loss_percent": 0.0,
    "min_ms": 10.2,
    "avg_ms": 12.5,
    "max_ms": 15.1,
    "stddev_ms": 1.8
}
```

#### Traceroute Endpoint
```json
POST /api/v2/diagnostics/traceroute
{
    "host": "google.com",
    "max_hops": 30,
    "resolve_hostnames": true,
    "use_icmp": false
}

Response:
{
    "host": "google.com",
    "max_hops": 30,
    "reached_destination": true,
    "hops": [
        {"hop": 1, "probes": [{"status": "success", "ip": "192.168.1.1", "rtt_ms": 1.2}]},
        ...
    ]
}
```

#### DNS Lookup Endpoint
```json
POST /api/v2/diagnostics/dns_lookup
{
    "host": "example.com",
    "type": "A",
    "server": "8.8.8.8"
}

Response:
{
    "host": "example.com",
    "type": "A",
    "success": true,
    "records": [
        {"name": "example.com", "ttl": 300, "type": "A", "address": "93.184.216.34"}
    ],
    "query_time_ms": 25.3
}
```

---

### Saknade pfSense-funktioner (Ej implementerade)

| Endpoint | Prioritet | Beskrivning |
|----------|-----------|-------------|
| `/api/v2/services/suricata/*` | Hög | IDS/IPS konfiguration |
| `/api/v2/firewall/geoip/*` | Hög | GeoIP blocking |
| `/api/v2/routing/policy/*` | Medium | Policy-based routing |
| `/api/v2/notifications/*` | Medium | Alert/notification config |
| `/api/v2/services/pfblockerng/*` | Medium | pfBlockerNG integration |
| `/api/v2/diagnostics/packet_capture` | Low | Packet capture |

### Övriga Utility Endpoints (Redan implementerade)

| Endpoint | Metod | Beskrivning | Status |
|----------|-------|-------------|--------|
| `/api/v2/system/health` | GET | Health check endpoint | ✅ |
| `/api/v2/system/cache` | GET/DELETE | Cache status och rensning | ✅ |
| `/api/v2/audit/logs` | GET | Audit trail logs | ✅ |
| `/api/v2/webhooks` | CRUD | Webhook management | ✅ |

---

## Kodkvalitetsförbättringar (Genomförda)

### Redan fixade problem (2024-12-29)

#### 1. GitHub Issue #806 - Memory Exhaustion
- ✅ Lade till `MAX_LOG_FILE_SIZE` (100MB)
- ✅ Lade till `MAX_LOG_LINES` (100000)
- ✅ Skrev om all log-läsning till streaming

#### 2. Säkerhetsfix - Unsafe $_SERVER Access
- ✅ Fixade 16 instanser med null coalescing (`??`)
- ✅ BasicAuth.inc, Auth.inc, ContentHandler.inc, Endpoint.inc, URLContentHandler.inc

#### 3. Unsafe Array Access efter explode()
- ✅ Fixade 8 instanser
- ✅ Endpoint.inc, Auth.inc, manage.php, FirewallScheduleTimeRange.inc, StaticRoute.inc, RESTAPIVersion.inc

#### 4. cURL Configuration
- ✅ Fixade `CURLOPT_SSL_VERIFYHOST` (var 1, ska vara 2)
- ✅ Lade till error handling

#### 5. PHP 8.1+ Kompatibilitet
- ✅ Fixade `DateTime::getLastErrors()` i DateTimeField.inc

#### 6. Kodstandardisering
- ✅ Ersatte `is_integer()` med `is_int()` i 6 filer

---

## Implementeringsordning

### Fas 1: Säkerhet (Vecka 1-2)
1. Rate Limiting
2. Token Expiration
3. Request Correlation IDs

### Fas 2: Observerbarhet (Vecka 3-4)
4. Audit Trail
5. In-Memory Caching
6. Health/Metrics endpoints

### Fas 3: Integrationer (Vecka 5-6)
7. Webhooks/Events
8. Partial Success responses
9. Cursor pagination

### Fas 4: Nya Endpoints (Vecka 7+)
10. Backup/Restore
11. IDS/IPS
12. GeoIP
13. Diagnostics

---

## Tekniska Beslut

### Bakåtkompatibilitet
- Alla ändringar ska vara bakåtkompatibla
- Nya funktioner aktiveras via config
- API version förblir v2

### Beroenden
- Inga nya PHP extensions krävs
- APCu är optional (fallback till fil-cache)
- Kompatibel med pfSense 2.7.x och 2.8.x

### Testing
- Alla nya funktioner ska ha unit tests
- Integration tests för kritiska flöden
- Performance benchmarks före/efter

---

## Bidra

För att bidra till dessa förbättringar:

1. Välj en task från listan ovan
2. Skapa en feature branch
3. Implementera med tester
4. Skicka PR med referens till denna fil

---

*Senast uppdaterad: 2024-12-29 (alla planerade förbättringar implementerade)*
