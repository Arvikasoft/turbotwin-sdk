# Poll a REST API for telemetry

Use scheduled polling to update a twin from a JSON API. For example, read
a weather station once a minute and display the latest temperature in your
[dashboard](dashboards.md).

## Overview

Start in **Operations → Rest API** with project Writer access. You can
[configure the endpoint in the web client](#webclient-ui) or follow the
TypeScript examples using a connected Telemetry client. The server keeps
polling after you close the browser.

For MQTT or OPC UA, use a connector. For a single file, use
[graph import](import-export.md). To publish values calculated by your app,
[send telemetry](telemetry.md) directly.

## How It Works

```mermaid
flowchart TD
    A[Configure endpoint and credentials] --> B[Preview a response]
    B --> C{Expected JSON fields?}
    C -->|No| A
    C -->|Yes| D[Map fields to streams]
    D --> E[Start scheduled polling]
    E --> F[Verify readings in Live Values]
```

Replace the example URLs and IDs with your own. The examples below show
independent options. Choose the ones that match your response.

## Setting Up Endpoints

### Manual Creation

```typescript
await connections.telemetry.reducers.createRestEndpoint({
  name: 'Weather station',
  description: 'Outdoor temperature',
  url: 'https://example.org/station/latest',
  method: { tag: 'Get' },
  headersJson: '{}',
  queryParamsJson: '{}',
  pathParamsJson: '{}',
  bodyTemplate: '',
  authType: { tag: 'None' },
  enabled: true,
  specId: 0n
});
```

### From OpenAPI Spec

Upload an OpenAPI v3.0 or v3.1 specification to auto-discover all endpoints and response fields:

```typescript
// Must be JSON (convert YAML to JSON first)
const specJson = JSON.stringify(myOpenApiSpec);

await connections.telemetry.reducers.uploadOpenapiSpec({
  name: 'Weather API',
  specJson: specJson
});
```

This creates endpoints with unmapped response fields: GET endpoints arrive enabled, POST, PUT, PATCH and DELETE endpoints arrive disabled. You then map fields to streams and start polling the endpoints you want.

## Mapping Response Fields

Each mapping extracts a value from the JSON response at a specific path and writes it to a telemetry stream.

### JSON Path Syntax

| Path | Extracts from `{"data": {"temp": 22.5, "readings": [1, 2, 3]}}` |
|------|------------------------------------------------------------------|
| `data.temp` | `22.5` |
| `$.data.temp` | `22.5` ($ prefix is optional) |
| `data.readings[0]` | `1` |
| `data.readings[2]` | `3` |

#### Series with `[*]`

For an array of readings, use `plays[*].value` and set `eventTimeJsonPath`
to `plays[*].timestamp`. Both paths must point to the same array. The poller
writes each reading at its own time. It skips older samples but can rewrite
the latest one. Without an event-time path, each poll writes only the last
value that converts successfully.

OpenAPI import creates `[*]` paths for object arrays. It pairs one time field
per array using a `date-time` or `date` format or a field named `timestamp`,
`time`, `date`, `datetime`, `event_time` or `eventtime`. Location mappings
support neither `[*]` nor event time.

### Basic Mapping

Read the endpoint ID from the subscribed `restEndpoint` table and set `endpointId` to that bigint. Match the stream name to the twin’s Core link.

```typescript
await connections.telemetry.reducers.createResponseMapping({
  endpointId,
  jsonPath: 'data.temp',
  targetStreamName: 'weather_station_temp',
  targetTwinId: 'weather-001',
  valueType: { tag: 'Double' },
  eventTimeJsonPath: '',
  eventTimeFormat: '',
  description: 'Outdoor temperature in Celsius',
  enabled: true,
  targetComponent: '',
  detectedType: 'number'
});
```

### Value Types

| Value Type | JSON Value | Telemetry Table |
|-----------|------------|-----------------|
| `{ tag: 'Double' }` | `22.5` | `primitive_telemetry_double` |
| `{ tag: 'Float' }` | `22.5` | `primitive_telemetry_float` |
| `{ tag: 'Integer' }` | `42` | `primitive_telemetry_integer` |
| `{ tag: 'Long' }` | `1234567890` | `primitive_telemetry_long` |
| `{ tag: 'Bool' }` | `true` | `primitive_telemetry_bool` |
| `{ tag: 'String' }` | `"active"` | `primitive_telemetry_string` |
| `{ tag: 'Location' }` | `47.62` | `twin_transform` (grouped) |
| `{ tag: 'Array' }` | `[1, 2, 3]` | `complex_telemetry` |

### Location Components

To map GPS/position data from an API, create multiple mappings that target the **same stream name** with `Location` value type and different components:

```typescript
// API response: {"lat": 47.62, "lon": -122.35, "alt": 50.0}

for (const [jsonPath, targetComponent] of [
  ['lat', 'latitude'], ['lon', 'longitude'], ['alt', 'elevation']
]) {
  await connections.telemetry.reducers.createResponseMapping({
    endpointId,
    jsonPath,
    targetStreamName: 'vehicle_location',
    targetTwinId: 'vehicle-001',
    valueType: { tag: 'Location' },
    eventTimeJsonPath: '', eventTimeFormat: '',
    description: 'Vehicle position',
    enabled: true,
    targetComponent,
    detectedType: 'number'
  });
}
```

Each poll combines these fields into one `twin_transform` update. You can
also map `yaw`, `pitch` and `roll`.

### Arrays

Array values are written to `complex_telemetry`:

```typescript
// API response: {"sensor_readings": [23.1, 23.4, 23.2, 23.5]}
await connections.telemetry.reducers.createResponseMapping({
  endpointId,
  jsonPath: 'sensor_readings',
  targetStreamName: 'sensor_batch_readings',
  targetTwinId: 'sensor-001',
  valueType: { tag: 'Array' },
  eventTimeJsonPath: '', eventTimeFormat: '',
  description: 'Batch sensor readings',
  enabled: true,
  targetComponent: '',
  detectedType: 'array_number'
});
```

### Event Time Extraction

If the API response includes a timestamp, you can extract it as the event time instead of using server time:

```typescript
await connections.telemetry.reducers.createResponseMapping({
  endpointId,
  jsonPath: 'data.value',
  targetStreamName: 'sensor_reading',
  targetTwinId: 'sensor-001',
  valueType: { tag: 'Double' },
  eventTimeJsonPath: 'data.timestamp',  // extract timestamp from response
  eventTimeFormat: 'unix_seconds',       // or "iso8601"
  description: 'Sensor reading with API timestamp',
  enabled: true,
  targetComponent: '',
  detectedType: 'number'
});
```

`eventTimeFormat` takes `""`, `"iso8601"` or `"rfc3339"` for an RFC 3339 string (the empty string defaults to this), or `"unix_seconds"`, `"unix_millis"` or `"unix_micros"` for a number (a numeric string works too). Any other value is an error.

## Authentication

Choose an authentication type on the endpoint. Store secrets separately
with `setRestCredentials`. The private credentials table keeps them out of
client subscriptions. **Never put secrets in public headers or URL fields.**

In the web client, leave a secret blank to retain it. Changing the URL's
origin requires credentials again. Choosing **None** deletes saved credentials.
Save is blocked for sensitive headers such as `Authorization`, `Cookie`,
`*api-key`, `*token` and `*secret`.

### Bearer Token

Set `authType` to `{ tag: 'BearerToken' }`. Supply the actual token at
runtime in a trusted environment. Use the ID of the endpoint you created.

```typescript
await connections.telemetry.reducers.setRestCredentials({
  endpointId,
  credentialJson: JSON.stringify({ token })
});
```

### Basic Auth

Use `{ tag: 'BasicAuth' }` and `JSON.stringify({ username, password })`
for `credentialJson`.

### API Key in Header

Use `{ tag: 'ApiKeyHeader' }` and
`JSON.stringify({ key_name: 'X-API-Key', key_value: apiKey })`.
Match the header name to your provider.

### API Key in Query String

Use `{ tag: 'ApiKeyQuery' }` and
`JSON.stringify({ key_name: 'api_key', key_value: apiKey })`.
The poller adds the key to the outgoing query.

## Starting and Managing Polls

### Start Polling

```typescript
await connections.telemetry.reducers.startRestPolling({
  endpointId,
  intervalMs: 10000n,  // every 10 seconds
  maxPolls: 0n          // run indefinitely
});
```

The minimum interval is **1000ms** (1 second). Use longer intervals for rate-limited APIs.

### Monitor Polling

Subscribe to `rest_polling` for live status updates:

```typescript
connections.telemetry.db.restPolling.onUpdate((_ctx, _old, current) => {
  console.log(`Poll #${current.totalPolls}: HTTP ${current.lastStatusCode}`);
  if (current.lastError) {
    console.error(`Error: ${current.lastError}`);
  }
});
```

Subscribe to `rest_poll_log` for detailed logs:

```typescript
connections.telemetry.db.restPollLog.onInsert((_ctx, log) => {
  console.log(`[${log.level}] ${log.message} (HTTP ${log.statusCode})`);
});
```

### Pause / Resume / Stop

Choose one action. Use the polling session ID from `restPolling`. The final example stops every session.

```typescript
// Pause (stops ticking, can be resumed)
await connections.telemetry.reducers.pauseRestPolling({ pollingId });

// Resume (restarts tick cycle)
await connections.telemetry.reducers.resumeRestPolling({ pollingId });

// Stop permanently
await connections.telemetry.reducers.stopRestPolling({ pollingId });

// Emergency stop all
await connections.telemetry.reducers.stopAllRestPolling({});
```

## End-to-End Example: Weather API to Twin

1. Create a twin named `weather-station-001` whose model declares `temperature`
   and `humidity` as doubles. Check the [Core links](telemetry.md#linking-streams-to-twins).
2. Create an endpoint for your weather API and set credentials if needed.
   Use [Preview response](#testing-before-polling) to confirm you receive
   a successful HTTP status and JSON containing `main.temp` in Celsius
   and `main.humidity` as a percentage.
3. Assign the actual endpoint ID to `endpointId`. Match the destination
   stream names to the Core links. For default link names, run this code.

```typescript
const station = 'weather-station-001';
for (const [jsonPath, name] of [
  ['main.temp', 'temperature'], ['main.humidity', 'humidity']
]) {
  await connections.telemetry.reducers.createResponseMapping({
    endpointId,
    jsonPath,
    targetStreamName: station + '_' + name,
    targetTwinId: station,
    valueType: { tag: 'Double' },
    eventTimeJsonPath: '', eventTimeFormat: '',
    description: name,
    enabled: true,
    targetComponent: '',
    detectedType: 'number'
  });
}
await connections.telemetry.reducers.startRestPolling({
  endpointId,
  intervalMs: 60_000n,
  maxPolls: 2n
});
```

Check **Recent Logs** and select the station in **Live Values**. This trial
stops after two polls. Set `maxPolls` to `0n` for continuous polling.

## Webclient UI

In **Operations → Rest API**, create an endpoint manually or import a spec.

1. Choose **Import OpenAPI Spec** for OpenAPI 3.0 or 3.1 JSON. Convert YAML
   first. Use **Replace** on a spec card to update an existing definition.
2. Check the authentication scheme and enter the requested credentials.
   For each GET operation, review the query fields populated from examples
   and defaults. **Extra query parameters (JSON)** takes precedence over
   fields of the same name. An empty required field raises a warning because
   an API may allow alternatives, such as a city or coordinates.
3. Select **Create**. The wizard stores the GET connection, tests it, adds
   missing response mappings, creates and binds streams and optionally
   starts polling. Failed endpoints stop at the test. Correct the settings
   and select **Retry** to run only those endpoints again.
4. In **Endpoints**, choose **Preview response** to inspect the JSON and
   **Extracted Values**. Missing values may indicate the spec describes a
   different response. **Auto-create N Mappings** adds unassigned mappings
   for new paths and infers types and timestamps. It needs a complete JSON
   document within the 2,000-character preview.
5. Use **Recent Logs** to check results. You can start, pause or resume
   enabled endpoints. **Stop All** applies to running or paused sessions.
   **Clear Stopped** removes sessions in Stopped or Error state.

## Error Handling

Check the HTTP status, then check whether each mapped field produced a value.

### Exponential Backoff

When polls fail, the engine automatically increases the delay between retries. Each consecutive error doubles the interval (up to 64x the base). A 5-second poll interval backs off to ~5 minutes max. On the first successful poll, the interval resets to normal.

### HTTP 429 Rate Limiting

If the external API returns HTTP 429 (Too Many Requests), the engine reads the `retry_after` field from the response body (if present) and uses that as the next poll delay. If no retry delay is provided, it defaults to a 60-second wait.

### Auto-Stop on Persistent Failures

After **10 consecutive errors**, the polling session automatically transitions to `Error` status and stops. This prevents indefinite retrying against a permanently broken endpoint. To retry, call `stopRestPolling` followed by `startRestPolling`.

### Response Size Limit

Responses larger than **10MB** are rejected before JSON parsing. The limit bounds the parsing and extraction work per poll; the response has already been received by then, so it is not a memory guard.

### Testing Before Polling

Use the `testRestEndpoint` procedure to make a single test request before committing to a polling schedule. It needs the Writer role, and it returns the result to you directly; nothing is written to a table:

```typescript
const result = JSON.parse(await connections.telemetry.procedures.testRestEndpoint({ endpointId }));
if (result.success) {
  const { status_code, body_preview, extracted_values } = result.data;
} else {
  console.error(result.error);
}
```

`body_preview` is the first 2000 characters of the response. `extracted_values` lists what each mapping would extract (`mapping_id`, `json_path`, `target_stream_name`, `value_type`, `extracted_value`), and is empty when the body is not JSON. A non-2xx response is still `success: true` with that `status_code`; `success: false` means the request could not be made, the endpoint does not exist or is disabled, or you lack the Writer role. In `extracted_values`, `value_type` is the type name (for example `"Double"`) and `extracted_value` is `null` when the path is not in the response.

### Error Messages Are Redacted

`rest_polling.lastError` and `rest_poll_log.message` are public tables. Before an error is stored there, every URL query string is replaced with `<redacted>` and the endpoint's credential secrets are scrubbed. This is best effort: never put a secret in `headersJson` or `queryParamsJson`, use [credentials](#authentication) instead.

### Partial Write Failures

When some mappings of a poll fail to write (for example an Integer value outside the 32-bit range, or a failed conversion), the poll logs a `warn` row `OK: N values written, M failed: <first error>`. A clean poll logs `info` `OK: N values written`.

## Limitations

| Limitation | Value | Reason |
|-----------|-------|--------|
| Minimum polling interval | 1000ms | Limits request frequency |
| Max response size | 10MB | Bounds per-poll parsing work |
| Max consecutive errors | 10 | Stops repeated failed requests |
| OpenAPI version | v3.0.x and v3.1.x | v2/Swagger not supported by parser |
| Max spec size | 5MB | WASM memory constraints |
| `$ref` resolution | Single level | Multi-level `$ref` chains are skipped |
| HTTP timeout | 30 seconds | Limits time spent waiting on the provider |
| JSON path | Dot notation, array index and `[*]` | No recursive descent or filter expressions; Location mappings take no `[*]` |

## See Also

- [REST API Polling Reducers](../api-reference/rest-api-polling.md) — full reducer reference with all parameters
- [Telemetry Deep Dive](telemetry.md) — stream architecture, types, and query patterns
- [Temporal Queries](../typescript/temporal-queries.md) — query historical polling data
