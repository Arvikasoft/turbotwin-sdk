# REST API Polling Reducers

REST API polling reducers enable server-side polling of external REST APIs, with automatic extraction of response fields into telemetry streams. All reducers run in the **Telemetry Module**.

## Quick Start

```typescript
// 1. Create an endpoint
connections.telemetry.reducers.createRestEndpoint({
  name: 'Weather Station',
  description: 'Local weather data',
  url: 'https://api.weather.example.com/v1/current',
  method: { Get: {} },
  headersJson: '{}',
  queryParamsJson: '{"station_id": "WS-001"}',
  pathParamsJson: '{}',
  bodyTemplate: '',
  authType: { ApiKeyQuery: {} },
  enabled: true,
  specId: 0n
});

// 2. Set credentials
connections.telemetry.reducers.setRestCredentials({
  endpointId: 1n,
  credentialJson: '{"key_name": "api_key", "key_value": "your-key-here"}'
});

// 3. Add a response mapping
connections.telemetry.reducers.createResponseMapping({
  endpointId: 1n,
  jsonPath: 'data.temperature',
  targetStreamName: 'weather_station_temp',
  targetTwinId: 'weather-station-001',
  valueType: { tag: 'Double' },
  eventTimeJsonPath: '',
  eventTimeFormat: '',
  description: 'Outdoor temperature',
  enabled: true,
  targetComponent: '',
  detectedType: 'number'
});

// 4. Start polling (every 60 seconds, unlimited)
connections.telemetry.reducers.startRestPolling({
  endpointId: 1n,
  intervalMs: 60000n,
  maxPolls: 0n
});
```

## Endpoint Management

### createRestEndpoint

Create a new REST API endpoint definition.

```typescript
connections.telemetry.reducers.createRestEndpoint({
  name: 'ISS Position',
  description: 'International Space Station current position',
  url: 'https://api.open-notify.org/iss-now.json',
  method: { Get: {} },
  headersJson: '{}',
  queryParamsJson: '{}',
  pathParamsJson: '{}',
  bodyTemplate: '',
  authType: { None: {} },
  enabled: true,
  specId: 0n  // 0 = manually created
});
```

| Parameter | Type | Description |
|-----------|------|-------------|
| `name` | string | Unique endpoint name |
| `description` | string | Human-readable description |
| `url` | string | Full URL to poll |
| `method` | HttpMethod | `{ Get: {} }`, `{ Post: {} }`, `{ Put: {} }`, `{ Patch: {} }`, `{ Delete: {} }` |
| `headersJson` | string | JSON object of custom headers |
| `queryParamsJson` | string | JSON object of query parameters. Store plain values: the poller percent-encodes keys and values (an existing `%XX` escape is kept as is) |
| `pathParamsJson` | string | JSON object of `{name}` placeholder values, percent-encoded as one path segment each |
| `bodyTemplate` | string | Request body (for POST/PUT/PATCH) |
| `authType` | RestAuthType | Authentication type (see [Credentials](#credentials)) |
| `enabled` | boolean | Whether the endpoint is active |
| `specId` | bigint | Reference to uploaded OpenAPI spec (0 = manual) |

### updateRestEndpoint

Update an existing endpoint. Same parameters as create, plus `endpointId`. Turning `enabled` off pauses its running sessions. Changing `authType` or the URL origin (scheme, host, port) deletes the stored credentials, so set them again with `setRestCredentials`.

```typescript
connections.telemetry.reducers.updateRestEndpoint({
  endpointId: 1n,
  name: 'ISS Position v2',
  // ... all other fields
});
```

### deleteRestEndpoint

Delete an endpoint. **Fails if any polling session is Running or Paused** — stop polling first.

```typescript
connections.telemetry.reducers.deleteRestEndpoint({ endpointId: 1n });
```

### enableRestEndpoint / disableRestEndpoint

Toggle an endpoint's enabled state. Disabling pauses the endpoint's Running polling sessions and drops their pending ticks. Enabling does not resume them: call `resumeRestPolling`.

```typescript
connections.telemetry.reducers.enableRestEndpoint({ endpointId: 1n });
connections.telemetry.reducers.disableRestEndpoint({ endpointId: 1n });
```

## Response Mapping

Response mappings define how to extract values from the API response JSON and write them to telemetry streams.

### createResponseMapping

```typescript
connections.telemetry.reducers.createResponseMapping({
  endpointId: 1n,
  jsonPath: 'iss_position.latitude',
  targetStreamName: 'iss_location',
  targetTwinId: 'iss-001',
  valueType: { Location: {} },
  eventTimeJsonPath: '',
  eventTimeFormat: '',
  description: 'ISS latitude',
  enabled: true,
  targetComponent: 'latitude',
  detectedType: 'number'
});
```

| Parameter | Type | Description |
|-----------|------|-------------|
| `endpointId` | bigint | Endpoint this mapping belongs to |
| `jsonPath` | string | Path to extract from response (see syntax below) |
| `targetStreamName` | string | Telemetry stream to write to (empty = unmapped) |
| `targetTwinId` | string | Reference twin ID (informational) |
| `valueType` | TelemetryValueType | How to interpret the value |
| `eventTimeJsonPath` | string | Optional: path to extract event timestamp |
| `eventTimeFormat` | string | Optional: `""` / `"iso8601"` / `"rfc3339"` (RFC 3339 string), or `"unix_seconds"` / `"unix_millis"` / `"unix_micros"` (number); anything else is an error |
| `description` | string | Human-readable description |
| `enabled` | boolean | Whether this mapping is active during polling |
| `targetComponent` | string | For Location: `latitude`/`longitude`/`elevation`/`yaw`/`pitch`/`roll` |
| `detectedType` | string | Auto-detected type from OpenAPI schema |

### JSON Path Syntax

| Syntax | Example | Description |
|--------|---------|-------------|
| Dot notation | `data.temperature` | Nested object access |
| Dollar prefix | `$.data.temperature` | Optional root prefix |
| Array index | `results[0].value` | Access array element |
| Series | `plays[*].value` | Every element, written at the time from `eventTimeJsonPath` (e.g. `plays[*].timestamp`); without one, only the last element. Not for Location |
| Root | `$` or empty | Entire response |

### Value Types

| TelemetryValueType | Writes to | Use case |
|-------------------|-----------|----------|
| `{ tag: 'Double' }` | `primitive_telemetry_double` | Floating-point values |
| `{ tag: 'Float' }` | `primitive_telemetry_float` | Lower-precision floats |
| `{ tag: 'Integer' }` | `primitive_telemetry_integer` | 32-bit integers (a value outside that range is refused with an error that says to map it as Long) |
| `{ Long: {} }` | `primitive_telemetry_long` | 64-bit integers |
| `{ Bool: {} }` | `primitive_telemetry_bool` | Boolean values |
| `{ tag: 'String' }` | `primitive_telemetry_string` | String values |
| `{ Location: {} }` | `twin_transform` | GPS coordinates (grouped by stream, see below) |
| `{ Array: {} }` | `complex_telemetry` | Array values |

### Type Compatibility

When mapping discovered fields, the `detectedType` determines which `valueType` options are valid:

| `detectedType` | Compatible value types |
|----------------|----------------------|
| `"number"` | Double, Float, Location |
| `"integer"` | Integer, Long, Location (an OpenAPI integer with `format: int32`; defaults to Integer) |
| `"int64"` | Long by default (an OpenAPI integer that is not `format: int32`, the usual case for epoch millis, byte counts and ids) |
| `"date-time"` | String (or used as a series' event time) |
| `"string"` | String |
| `"boolean"` | Bool |
| `"array_number"` | Array |
| `"array_string"` | Array |

### Location Components

To map GPS/position data, create multiple mappings with the same `targetStreamName` and `valueType: { Location: {} }`, each with a different `targetComponent`:

```typescript
// Latitude
connections.telemetry.reducers.createResponseMapping({
  endpointId: 1n,
  jsonPath: 'iss_position.latitude',
  targetStreamName: 'iss_location',
  targetTwinId: 'iss-001',
  valueType: { Location: {} },
  eventTimeJsonPath: '', eventTimeFormat: '',
  description: 'ISS latitude',
  enabled: true,
  targetComponent: 'latitude',
  detectedType: 'number'
});

// Longitude
connections.telemetry.reducers.createResponseMapping({
  endpointId: 1n,
  jsonPath: 'iss_position.longitude',
  targetStreamName: 'iss_location',
  targetTwinId: 'iss-001',
  valueType: { Location: {} },
  eventTimeJsonPath: '', eventTimeFormat: '',
  description: 'ISS longitude',
  enabled: true,
  targetComponent: 'longitude',
  detectedType: 'number'
});
```

All components for the same `targetStreamName` are grouped and written as a single `twin_transform` row update per poll tick.

### mapResponseField / unmapResponseField

Convenience reducers for mapping/unmapping discovered fields:

```typescript
// Map a field to a stream
connections.telemetry.reducers.mapResponseField({
  mappingId: 5n,
  targetStreamName: 'sensor_001_temp',
  targetComponent: '',
  valueType: { tag: 'Double' }
});

// Unmap a field (clear stream assignment)
connections.telemetry.reducers.unmapResponseField({ mappingId: 5n });
```

## Polling Control

### startRestPolling

Start polling an endpoint at a regular interval.

```typescript
connections.telemetry.reducers.startRestPolling({
  endpointId: 1n,
  intervalMs: 5000n,   // every 5 seconds
  maxPolls: 100n        // stop after 100 polls (0 = unlimited)
});
```

| Parameter | Type | Constraints |
|-----------|------|-------------|
| `endpointId` | bigint | Must reference an enabled endpoint with at least one enabled mapping that has a `targetStreamName`, and no Running session |
| `intervalMs` | bigint | Minimum **1000ms** |
| `maxPolls` | bigint | 0 = unlimited |

The first poll fires about 100 ms after the call.

### stopRestPolling / pauseRestPolling / resumeRestPolling

```typescript
connections.telemetry.reducers.stopRestPolling({ pollingId: 1n });
connections.telemetry.reducers.pauseRestPolling({ pollingId: 1n });
connections.telemetry.reducers.resumeRestPolling({ pollingId: 1n });
```

### stopAllRestPolling

Stop all active polling sessions:

```typescript
connections.telemetry.reducers.stopAllRestPolling({});
```

### Polling Lifecycle

| Transition | Reducer |
|------------|---------|
| (none) → Running | `startRestPolling` |
| Running → Paused | `pauseRestPolling`; also `disableRestEndpoint`, `updateRestEndpoint` with `enabled: false`, or a tick that finds its endpoint disabled |
| Running → Stopped | `stopRestPolling` |
| Running → Error | Auto-stop after 10 consecutive errors |
| Paused → Running | `resumeRestPolling` (refused while the endpoint is disabled) |
| Paused → Stopped | `stopRestPolling` |
| Error → Stopped | `stopRestPolling` |

> **Backoff:** On consecutive errors, the polling interval increases exponentially (up to 64x the base interval). On success, the interval resets to normal. After 10 consecutive errors, polling auto-stops with `Error` status — call `stopRestPolling` then `startRestPolling` to retry.

## Credentials

Credentials are stored in a **private table** — they are never sent to client subscriptions.

### setRestCredentials

```typescript
connections.telemetry.reducers.setRestCredentials({
  endpointId: 1n,
  credentialJson: '{"token": "your-bearer-token"}'
});
```

### deleteRestCredentials

```typescript
connections.telemetry.reducers.deleteRestCredentials({ endpointId: 1n });
```

### Auth Type Examples

**Bearer Token:**

```typescript
// Set auth type on endpoint
authType: { BearerToken: {} }
// Set credentials
credentialJson: '{"token": "eyJhbGciOiJIUzI1NiIs..."}'
```

**Basic Auth:**

```typescript
authType: { BasicAuth: {} }
credentialJson: '{"username": "user", "password": "pass"}'
```

**API Key in Header:**

```typescript
authType: { ApiKeyHeader: {} }
credentialJson: '{"key_name": "X-API-Key", "key_value": "abc123"}'
```

**API Key in Query String:**

```typescript
authType: { ApiKeyQuery: {} }
credentialJson: '{"key_name": "api_key", "key_value": "abc123"}'
```

## OpenAPI Import

Upload an OpenAPI v3.0 or v3.1 specification to auto-generate endpoints and discover response fields.

### uploadOpenapiSpec

```typescript
connections.telemetry.reducers.uploadOpenapiSpec({
  name: 'Weather API v2',
  specJson: JSON.stringify(openapiSpec)  // must be JSON, not YAML
});
```

This creates a `RestEndpoint` row for each operation in the spec (enabled for GET, disabled for POST, PUT, PATCH and DELETE), with unmapped `RestResponseMapping` rows for each discovered response field. Use the webclient UI or `mapResponseField` to map fields to telemetry streams before starting polling.

**Limitations:**

- JSON only (convert YAML to JSON before upload)
- OpenAPI v3.0.x or v3.1.x (not v2/Swagger)
- Maximum spec size: 5MB
- Single-level `$ref` resolution only

### deleteOpenapiSpec

```typescript
connections.telemetry.reducers.deleteOpenapiSpec({
  specId: 1n,
  deleteEndpoints: true  // cascade-delete endpoints + mappings
});
```

### reparseOpenapiSpec

Re-parse a stored spec (deletes and recreates endpoints/mappings):

```typescript
connections.telemetry.reducers.reparseOpenapiSpec({ specId: 1n });
```

### replaceOpenapiSpec

Replace a spec with new JSON in one transaction. Its endpoints and mappings are regenerated and their stored credentials are deleted; a spec that fails to parse leaves the old one untouched:

```typescript
connections.telemetry.reducers.replaceOpenapiSpec({ specId: 1n, name: 'Weather API', specJson });
```

## Monitoring

Subscribe to polling tables for real-time status:

```typescript
// Watch polling status
connections.telemetry.db.rest_polling.onInsert((polling) => {
  console.log(`Polling started: endpoint ${polling.endpointId}, interval ${polling.intervalMs}ms`);
});

connections.telemetry.db.rest_polling.onUpdate((oldPolling, newPolling) => {
  console.log(`Poll #${newPolling.totalPolls}: status=${newPolling.status}, ` +
    `last HTTP ${newPolling.lastStatusCode}`);
});

// Watch poll logs for errors
connections.telemetry.db.rest_poll_log.onInsert((log) => {
  if (log.level === 'error') {
    console.error(`Poll error: ${log.message}`);
  }
});
```

### Cleanup

```typescript
// Remove stopped polling records
connections.telemetry.reducers.clearStoppedPolls({});

// Remove old log entries
connections.telemetry.reducers.clearOldPollLogs({ maxAgeHours: 24n });
```

## See Also

- [Telemetry Reducers](telemetry.md) — standard telemetry send reducers
- [REST API Polling Guide](../guides/rest-api-polling.md) — task-oriented guide with end-to-end examples
- [Dual-Module Architecture](../architecture.md) — Core vs Telemetry modules
