# REST API Polling Reducers

Configure Telemetry to fetch a REST endpoint on a schedule. Each mapping selects a field in the JSON response and writes it to a stream. See the [polling guide](../guides/rest-api-polling.md) for the web client workflow.

## Quick Start

Use a test endpoint that returns a number at `data.temperature`. Replace the sample URL, configure a Double stream and supply `apiKey` from your secret store. Subscribe to `rest_endpoint` first so you can look up the assigned ID. This example stops after three polls.

```typescript
// 1. Create an endpoint
await connections.telemetry.reducers.createRestEndpoint({
  name: 'Weather Station',
  description: 'Local weather data',
  url: 'https://api.weather.example.com/v1/current',
  method: { tag: 'Get' },
  headersJson: '{}',
  queryParamsJson: '{"station_id": "WS-001"}',
  pathParamsJson: '{}',
  bodyTemplate: '',
  authType: { tag: 'ApiKeyQuery' },
  enabled: true,
  specId: 0n
});

// 2. Read back the ID before attaching credentials.
const station = [...connections.telemetry.db.restEndpoint.iter()]
  .find(row => row.name === 'Weather Station');
if (!station) throw new Error('Check the rest_endpoint subscription');
const endpointId = station.endpointId;

await connections.telemetry.reducers.setRestCredentials({
  endpointId,
  credentialJson: JSON.stringify({ key_name: 'api_key', key_value: apiKey })
});

// 3. Add a response mapping
await connections.telemetry.reducers.createResponseMapping({
  endpointId,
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

// 4. Start polling (every 60 seconds, three requests)
await connections.telemetry.reducers.startRestPolling({
  endpointId,
  intervalMs: 60000n,
  maxPolls: 3n
});
```

## Endpoint Management

### createRestEndpoint

Replace the sample URL with a reachable HTTPS endpoint. The remaining examples use sample endpoint, mapping and polling IDs. Look up the actual IDs in your project before making changes.

```typescript
await connections.telemetry.reducers.createRestEndpoint({
  name: 'ISS Position',
  description: 'International Space Station current position',
  url: 'https://api.example.com/iss-now.json',
  method: { tag: 'Get' },
  headersJson: '{}',
  queryParamsJson: '{}',
  pathParamsJson: '{}',
  bodyTemplate: '',
  authType: { tag: 'None' },
  enabled: true,
  specId: 0n  // 0 = manually created
});
```

| Parameter | Type | Description |
|-----------|------|-------------|
| `name` | string | Unique endpoint name |
| `description` | string | Human-readable description |
| `url` | string | Full URL to poll |
| `method` | HttpMethod | `{ tag: 'Get' }`, `{ tag: 'Post' }`, `{ tag: 'Put' }`, `{ tag: 'Patch' }`, `{ tag: 'Delete' }` |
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
await connections.telemetry.reducers.updateRestEndpoint({
  endpointId: 1n,
  name: 'ISS Position v2',
  description: 'Current position',
  url: 'https://api.example.com/iss-now.json',
  method: { tag: 'Get' },
  headersJson: '{}',
  queryParamsJson: '{}',
  pathParamsJson: '{}',
  bodyTemplate: '',
  authType: { tag: 'None' },
  enabled: true,
  specId: 0n,
});
```

### deleteRestEndpoint

Stop all Running or Paused sessions for the endpoint before deleting it. Otherwise the server rejects the call.

```typescript
await connections.telemetry.reducers.deleteRestEndpoint({ endpointId: 1n });
```

### enableRestEndpoint / disableRestEndpoint

Toggle an endpoint's enabled state. Disabling pauses the endpoint's Running polling sessions and drops their pending ticks. Enabling does not resume them: call `resumeRestPolling`.

```typescript
await connections.telemetry.reducers.enableRestEndpoint({ endpointId: 1n });
await connections.telemetry.reducers.disableRestEndpoint({ endpointId: 1n });
```

## Response Mapping

For a scalar, map one JSON field to one stream. For a position, map latitude and longitude to different components of the same stream.

### createResponseMapping

```typescript
await connections.telemetry.reducers.createResponseMapping({
  endpointId: 1n,
  jsonPath: 'iss_position.latitude',
  targetStreamName: 'iss_location',
  targetTwinId: 'iss-001',
  valueType: { tag: 'Location' },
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
| `{ tag: 'Long' }` | `primitive_telemetry_long` | 64-bit integers |
| `{ tag: 'Bool' }` | `primitive_telemetry_bool` | Boolean values |
| `{ tag: 'String' }` | `primitive_telemetry_string` | String values |
| `{ tag: 'Location' }` | `twin_transform` | GPS coordinates (grouped by stream, see below) |
| `{ tag: 'Array' }` | `complex_telemetry` | Array values |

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

To map GPS/position data, create multiple mappings with the same `targetStreamName` and `valueType: { tag: 'Location' }`, each with a different `targetComponent`:

```typescript
// Latitude
await connections.telemetry.reducers.createResponseMapping({
  endpointId: 1n,
  jsonPath: 'iss_position.latitude',
  targetStreamName: 'iss_location',
  targetTwinId: 'iss-001',
  valueType: { tag: 'Location' },
  eventTimeJsonPath: '', eventTimeFormat: '',
  description: 'ISS latitude',
  enabled: true,
  targetComponent: 'latitude',
  detectedType: 'number'
});

// Longitude
await connections.telemetry.reducers.createResponseMapping({
  endpointId: 1n,
  jsonPath: 'iss_position.longitude',
  targetStreamName: 'iss_location',
  targetTwinId: 'iss-001',
  valueType: { tag: 'Location' },
  eventTimeJsonPath: '', eventTimeFormat: '',
  description: 'ISS longitude',
  enabled: true,
  targetComponent: 'longitude',
  detectedType: 'number'
});
```

All components for the same `targetStreamName` are grouped and written as a single `twin_transform` row update per poll tick.

### mapResponseField / unmapResponseField

Assign a discovered field to a stream or clear the assignment without deleting the field.

```typescript
// Map a field to a stream
await connections.telemetry.reducers.mapResponseField({
  mappingId: 5n,
  targetStreamName: 'sensor_001_temp',
  targetComponent: '',
  valueType: { tag: 'Double' }
});

// Unmap a field (clear stream assignment)
await connections.telemetry.reducers.unmapResponseField({ mappingId: 5n });
```

## Polling Control

### startRestPolling

Pick a polling interval and a request limit. An unlimited session continues even after the client disconnects.

```typescript
await connections.telemetry.reducers.startRestPolling({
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
await connections.telemetry.reducers.pauseRestPolling({ pollingId: 1n });
await connections.telemetry.reducers.resumeRestPolling({ pollingId: 1n });
await connections.telemetry.reducers.stopRestPolling({ pollingId: 1n });
```

### stopAllRestPolling

Stop all active polling sessions:

```typescript
await connections.telemetry.reducers.stopAllRestPolling({});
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

After consecutive errors the interval doubles up to 64 times the original delay. A successful poll restores the normal interval. After 10 consecutive errors, polling enters `Error`. Correct the cause, call `stopRestPolling`, then call `startRestPolling` to try again.

## Credentials

The server stores credentials in a private table excluded from client subscriptions. Supply secrets at runtime. Keep them out of source files, URLs and logs.

### setRestCredentials

```typescript
await connections.telemetry.reducers.setRestCredentials({
  endpointId: 1n,
  credentialJson: '{"token": "your-bearer-token"}'
});
```

### deleteRestCredentials

```typescript
await connections.telemetry.reducers.deleteRestCredentials({ endpointId: 1n });
```

### Auth Type Examples

Use the tag in the endpoint's `authType` field. Pass the corresponding JSON string to `setRestCredentials` as `credentialJson`. Replace placeholders with values from your secret store.

| `authType` | JSON contents |
|---|---|
| `{ tag: 'BearerToken' }` | `{"token":"<token>"}` |
| `{ tag: 'BasicAuth' }` | `{"username":"<user>","password":"<password>"}` |
| `{ tag: 'ApiKeyHeader' }` | `{"key_name":"X-API-Key","key_value":"<key>"}` |
| `{ tag: 'ApiKeyQuery' }` | `{"key_name":"api_key","key_value":"<key>"}` |

## OpenAPI Import

Upload an OpenAPI v3.0 or v3.1 specification to auto-generate endpoints and discover response fields.

### uploadOpenapiSpec

```typescript
await connections.telemetry.reducers.uploadOpenapiSpec({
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
await connections.telemetry.reducers.deleteOpenapiSpec({
  specId: 1n,
  deleteEndpoints: true  // cascade-delete endpoints + mappings
});
```

### reparseOpenapiSpec

Reparse a stored specification only when you intend to delete and recreate its endpoints and mappings.

```typescript
await connections.telemetry.reducers.reparseOpenapiSpec({ specId: 1n });
```

### replaceOpenapiSpec

Replace a spec with new JSON in one transaction. Its endpoints and mappings are regenerated and their stored credentials are deleted; a spec that fails to parse leaves the old one untouched:

```typescript
await connections.telemetry.reducers.replaceOpenapiSpec({ specId: 1n, name: 'Weather API', specJson });
```

## Monitoring

Subscribe to `rest_polling` and `rest_poll_log` before starting a session. Check the first response code and verify that the target stream receives a value.

```typescript
// Watch polling status
connections.telemetry.db.restPolling.onInsert((_ctx, polling) => {
  console.log(`Polling started: endpoint ${polling.endpointId}, interval ${polling.intervalMs}ms`);
});

connections.telemetry.db.restPolling.onUpdate((_ctx, oldPolling, newPolling) => {
  console.log(`Poll #${newPolling.totalPolls}: status=${newPolling.status.tag}, ` +
    `last HTTP ${newPolling.lastStatusCode}`);
});

// Watch poll logs for errors
connections.telemetry.db.restPollLog.onInsert((_ctx, log) => {
  if (log.level === 'error') {
    console.error(`Poll error: ${log.message}`);
  }
});
```

### Cleanup

```typescript
// Remove stopped polling records
await connections.telemetry.reducers.clearStoppedPolls({});

// Remove old log entries
await connections.telemetry.reducers.clearOldPollLogs({ maxAgeHours: 24n });
```

## See Also

- [Telemetry Reducers](telemetry.md) — standard telemetry send reducers
- [REST API Polling Guide](../guides/rest-api-polling.md) — task-oriented guide with end-to-end examples
- [Dual-Module Architecture](../architecture.md) — Core vs Telemetry modules
