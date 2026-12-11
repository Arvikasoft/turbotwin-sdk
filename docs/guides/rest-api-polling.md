# REST API Polling Guide

This guide covers setting up server-side REST API polling to automatically feed external data into TurboTwin telemetry streams.

## Overview

REST API polling lets you connect external REST APIs to your digital twins without writing client-side code. The Telemetry Module polls APIs on a schedule, extracts values from JSON responses, and writes them directly to telemetry streams.

**When to use it:**

- Pulling data from external services (weather APIs, IoT platforms, monitoring systems)
- Ingesting data from APIs that don't support webhooks or push
- Feeding real-time position data (GPS trackers, ISS, fleet management) into twin locations

**When NOT to use it:**

- Push-based protocols (MQTT, OPC UA) — use the Connector Module instead
- One-time data imports — use the graph import/export system
- Client-side calculations — send telemetry directly from your application

## How It Works

```mermaid
flowchart LR
    subgraph Webclient
        A[REST API UI] -->|configure| B[Telemetry Module]
    end

    subgraph "Telemetry Module"
        B -->|scheduled timer| C[Poll Engine]
        C -->|HTTP request| D[External API]
        D -->|JSON response| C
        C -->|extract fields| E[Telemetry Tables]
    end

    E -->|subscriptions| F[Clients / Unreal]
```

1. You define an **endpoint** (URL, method, headers, auth)
2. You create **response mappings** that extract JSON fields into telemetry streams
3. You **start polling** at an interval (minimum 1 second)
4. The engine makes HTTP requests, extracts values, and writes to telemetry tables
5. Connected clients receive updates via real-time subscriptions

## Setting Up Endpoints

### Manual Creation

```typescript
connections.telemetry.reducers.createRestEndpoint({
  name: 'ISS Position',
  description: 'International Space Station tracker',
  url: 'https://api.open-notify.org/iss-now.json',
  method: { Get: {} },
  headersJson: '{}',
  queryParamsJson: '{}',
  pathParamsJson: '{}',
  bodyTemplate: '',
  authType: { None: {} },
  enabled: true,
  specId: 0n
});
```

### From OpenAPI Spec

Upload an OpenAPI v3.0 or v3.1 specification to auto-discover all endpoints and response fields:

```typescript
// Must be JSON (convert YAML to JSON first)
const specJson = JSON.stringify(myOpenApiSpec);

connections.telemetry.reducers.uploadOpenapiSpec({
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

A path with `[*]`, such as `plays[*].value`, maps every element of an array as a timestamped series. Pair it with an `eventTimeJsonPath` on the same array (for example `plays[*].timestamp`): each element is written at its own event time. Points at or older than what the mapping already wrote are skipped, except the newest, which stays rewritable. Without an event-time path, only the last element that converts is written, one value per poll. OpenAPI import creates `[*]` paths for arrays of objects and pairs one time-like field per array automatically (a `date-time` or `date` field, or one named `timestamp`, `time`, `date`, `datetime`, `event_time` or `eventtime`). Location mappings do not support `[*]` or event time.

### Basic Mapping

```typescript
connections.telemetry.reducers.createResponseMapping({
  endpointId: 1n,
  jsonPath: 'data.temperature',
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
| `{ Long: {} }` | `1234567890` | `primitive_telemetry_long` |
| `{ Bool: {} }` | `true` | `primitive_telemetry_bool` |
| `{ tag: 'String' }` | `"active"` | `primitive_telemetry_string` |
| `{ Location: {} }` | `47.62` | `twin_transform` (grouped) |
| `{ Array: {} }` | `[1, 2, 3]` | `complex_telemetry` |

### Location Components

To map GPS/position data from an API, create multiple mappings that target the **same stream name** with `Location` value type and different components:

```typescript
// API response: {"lat": 47.62, "lon": -122.35, "alt": 50.0}

// Mapping 1: latitude
connections.telemetry.reducers.createResponseMapping({
  endpointId: 1n,
  jsonPath: 'lat',
  targetStreamName: 'vehicle_location',
  targetTwinId: 'vehicle-001',
  valueType: { Location: {} },
  eventTimeJsonPath: '', eventTimeFormat: '',
  description: 'Vehicle latitude',
  enabled: true,
  targetComponent: 'latitude',
  detectedType: 'number'
});

// Mapping 2: longitude
connections.telemetry.reducers.createResponseMapping({
  endpointId: 1n,
  jsonPath: 'lon',
  targetStreamName: 'vehicle_location',
  targetTwinId: 'vehicle-001',
  valueType: { Location: {} },
  eventTimeJsonPath: '', eventTimeFormat: '',
  description: 'Vehicle longitude',
  enabled: true,
  targetComponent: 'longitude',
  detectedType: 'number'
});

// Mapping 3: elevation
connections.telemetry.reducers.createResponseMapping({
  endpointId: 1n,
  jsonPath: 'alt',
  targetStreamName: 'vehicle_location',
  targetTwinId: 'vehicle-001',
  valueType: { Location: {} },
  eventTimeJsonPath: '', eventTimeFormat: '',
  description: 'Vehicle elevation',
  enabled: true,
  targetComponent: 'elevation',
  detectedType: 'number'
});
```

All three values are collected during each poll and written as a **single** `twin_transform` update. Available components: `latitude`, `longitude`, `elevation`, `yaw`, `pitch`, `roll`.

### Arrays

Array values are written to `complex_telemetry`:

```typescript
// API response: {"sensor_readings": [23.1, 23.4, 23.2, 23.5]}
connections.telemetry.reducers.createResponseMapping({
  endpointId: 1n,
  jsonPath: 'sensor_readings',
  targetStreamName: 'sensor_batch_readings',
  targetTwinId: 'sensor-001',
  valueType: { Array: {} },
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
connections.telemetry.reducers.createResponseMapping({
  endpointId: 1n,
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

Set the `authType` on the endpoint, then store credentials separately (they're kept in a private table, never sent to clients).

> In the web client, the endpoint dialog on the **Rest API** page has the credential fields for each auth type (Bearer: token; Basic: username and password; API key in a header: header name and key; API key in the query: key). Saving calls `setRestCredentials`, choosing None calls `deleteRestCredentials`, and a blank secret field keeps the stored secret. The dialog asks for credentials again when the URL's origin changes. Because `headersJson` is public, Save is blocked while it holds an `Authorization`, `Cookie`, or `*api-key` / `*token` / `*secret` header: put those in the credentials instead.

### Bearer Token

```typescript
// Endpoint with bearer auth
connections.telemetry.reducers.createRestEndpoint({
  // ... other fields
  authType: { BearerToken: {} },
  // ...
});

// Set the token
connections.telemetry.reducers.setRestCredentials({
  endpointId: 1n,
  credentialJson: '{"token": "eyJhbGciOiJIUzI1NiIs..."}'
});
```

### Basic Auth

```typescript
authType: { BasicAuth: {} }
// ...
credentialJson: '{"username": "api-user", "password": "secret"}'
```

### API Key in Header

```typescript
authType: { ApiKeyHeader: {} }
// ...
credentialJson: '{"key_name": "X-API-Key", "key_value": "your-key"}'
// Sends header: X-API-Key: your-key
```

### API Key in Query String

```typescript
authType: { ApiKeyQuery: {} }
// ...
credentialJson: '{"key_name": "api_key", "key_value": "your-key"}'
// Appends ?api_key=your-key to the URL
```

## Starting and Managing Polls

### Start Polling

```typescript
connections.telemetry.reducers.startRestPolling({
  endpointId: 1n,
  intervalMs: 10000n,  // every 10 seconds
  maxPolls: 0n          // run indefinitely
});
```

The minimum interval is **1000ms** (1 second). Use longer intervals for rate-limited APIs.

### Monitor Polling

Subscribe to `rest_polling` for live status updates:

```typescript
connections.telemetry.db.rest_polling.onUpdate((old, current) => {
  console.log(`Poll #${current.totalPolls}: HTTP ${current.lastStatusCode}`);
  if (current.lastError) {
    console.error(`Error: ${current.lastError}`);
  }
});
```

Subscribe to `rest_poll_log` for detailed logs:

```typescript
connections.telemetry.db.rest_poll_log.onInsert((log) => {
  console.log(`[${log.level}] ${log.message} (HTTP ${log.statusCode})`);
});
```

### Pause / Resume / Stop

```typescript
// Pause (stops ticking, can be resumed)
connections.telemetry.reducers.pauseRestPolling({ pollingId: 1n });

// Resume (restarts tick cycle)
connections.telemetry.reducers.resumeRestPolling({ pollingId: 1n });

// Stop permanently
connections.telemetry.reducers.stopRestPolling({ pollingId: 1n });

// Emergency stop all
connections.telemetry.reducers.stopAllRestPolling({});
```

## End-to-End Example: Weather API to Twin

This example polls a weather API every 60 seconds and feeds temperature and humidity to a weather station twin.

```typescript
// 1. Create the twin and telemetry links in Core Module
connections.core.reducers.addTwin({
  twinId: 'weather-station-001',
  dtmi: 'dtmi:example:WeatherStation;1'
});

// 2. Create the REST endpoint in Telemetry Module
connections.telemetry.reducers.createRestEndpoint({
  name: 'OpenWeather Current',
  description: 'Current weather for Seattle',
  url: 'https://api.openweathermap.org/data/2.5/weather',
  method: { Get: {} },
  headersJson: '{}',
  queryParamsJson: '{"q": "Seattle", "units": "metric"}', // plain values: the poller percent-encodes them
  pathParamsJson: '{}',
  bodyTemplate: '',
  authType: { ApiKeyQuery: {} },
  enabled: true,
  specId: 0n
});

// 3. Set API key
connections.telemetry.reducers.setRestCredentials({
  endpointId: 1n,
  credentialJson: '{"key_name": "appid", "key_value": "your-openweather-key"}'
});

// 4. Map temperature: response path "main.temp" → telemetry stream
connections.telemetry.reducers.createResponseMapping({
  endpointId: 1n,
  jsonPath: 'main.temp',
  targetStreamName: 'weather-station-001_temperature',
  targetTwinId: 'weather-station-001',
  valueType: { tag: 'Double' },
  eventTimeJsonPath: '',
  eventTimeFormat: '',
  description: 'Temperature in Celsius',
  enabled: true,
  targetComponent: '',
  detectedType: 'number'
});

// 5. Map humidity
connections.telemetry.reducers.createResponseMapping({
  endpointId: 1n,
  jsonPath: 'main.humidity',
  targetStreamName: 'weather-station-001_humidity',
  targetTwinId: 'weather-station-001',
  valueType: { tag: 'Double' },
  eventTimeJsonPath: '',
  eventTimeFormat: '',
  description: 'Humidity percentage',
  enabled: true,
  targetComponent: '',
  detectedType: 'number'
});

// 6. Link streams to the twin in Core Module
connections.core.reducers.createTwinTelemetryLink({
  twinId: 'weather-station-001',
  streamName: 'weather-station-001_temperature',
  telemetryName: 'temperature',
  dtdlTelemetryId: tempTelemetryId
});

connections.core.reducers.createTwinTelemetryLink({
  twinId: 'weather-station-001',
  streamName: 'weather-station-001_humidity',
  telemetryName: 'humidity',
  dtdlTelemetryId: humidityTelemetryId
});

// 7. Start polling every 60 seconds
connections.telemetry.reducers.startRestPolling({
  endpointId: 1n,
  intervalMs: 60000n,
  maxPolls: 0n
});
```

## Webclient UI

The webclient has a **Rest API** page (sidebar, under **Operations**):

- **Specs.** Upload an OpenAPI 3.0 or 3.1 spec as JSON (convert a YAML spec to JSON first; Swagger 2.0 is refused). Each spec card has **Replace**, which swaps the spec in one step (`replaceOpenapiSpec`).
- **Import wizard.** The Import OpenAPI Spec dialog sets up the connection in the same step. Auth comes from the spec's `securitySchemes` (an API key in the query or a header, a bearer token, basic auth), so you only type the secret. Each GET operation's query parameters are shown as fields, prefilled from the spec's examples and defaults. **Extra query parameters (JSON)** adds parameters the spec does not declare, such as `{"q": "Helsinki,FI", "units": "metric"}`, and wins over a field of the same name. A parameter the spec marks as required is a hint: when it is empty, a warning says so, but Create still runs, because an API often accepts an alternative (a city name instead of coordinates). **Create** uploads the spec, then for each GET endpoint stores the connection, makes a test call, and, when the call succeeds, creates mappings for the response paths the spec missed, creates and maps a stream for every mapping, and starts polling if you ticked **Start polling**. When the test call fails, that endpoint stops there and nothing more is created: fix the auth or query parameters in the dialog and click **Retry**, which runs only the failed endpoints again.
- **Endpoints.** Create and edit endpoints (URL, headers, auth and credentials, body template), and map response fields to telemetry streams.
- **Polling controls** per endpoint: start, pause, **Resume** (disabled while the endpoint is disabled), **Stop All** (shown while a session is Running or Paused) and **Clear Stopped** (shown when a session is Stopped or in Error). **Recent Logs** shows the session's poll log.
- **Preview response** calls `testRestEndpoint` once (no polling session) and opens a result drawer: the response body first, pretty-printed, then an **Extracted Values (N of M found)** table with found values first. When no mapped path is in the response, a warning says the spec may describe a different response than the API returns.
- **Auto-create N Mappings**, at the top of the test drawer, finds the JSON paths in the response preview and creates an unmapped response mapping (inferred type, event-time path when one is found) for each path the endpoint does not map yet. It reads "All paths already mapped" when there is nothing left. It needs the body to parse, so it only works when the response fits in the 2000-character preview.

## Error Handling

The polling engine includes several built-in protections for reliability:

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
const result = JSON.parse(await connections.telemetry.procedures.testRestEndpoint({ endpointId: 1n }));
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
| Minimum polling interval | 1000ms | Prevents DDoS of external APIs |
| Max response size | 10MB | Bounds per-poll parsing work |
| Max consecutive errors | 10 | Auto-stops to prevent hammering broken endpoints |
| OpenAPI version | v3.0.x and v3.1.x | v2/Swagger not supported by parser |
| Max spec size | 5MB | WASM memory constraints |
| `$ref` resolution | Single level | Multi-level `$ref` chains are skipped |
| HTTP timeout | 30 seconds | Prevents blocking the polling engine |
| JSON path | Dot notation, array index and `[*]` | No recursive descent or filter expressions; Location mappings take no `[*]` |

## See Also

- [REST API Polling Reducers](../api-reference/rest-api-polling.md) — full reducer reference with all parameters
- [Telemetry Deep Dive](telemetry.md) — stream architecture, types, and query patterns
- [Temporal Queries](../typescript/temporal-queries.md) — query historical polling data
