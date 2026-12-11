# Telemetry Reducers

Telemetry reducers send real-time streaming data. All telemetry reducers run in the **Telemetry Module**, separate from the Core Module.

## Stream-Based Architecture

Telemetry uses **stream names** as unique identifiers. Streams are independent of twins — the Telemetry Module has no concept of twin IDs. Twin-to-stream associations are managed by the Core Module's `twin_telemetry_link` table.

See [Dual-Module Architecture](../architecture.md) for the full picture.

## Primitive Telemetry Reducers (19 reducers)

One reducer for each DTDL primitive type. Each appends a new value to the stream (unlike properties, which overwrite).

| Reducer | Type | Example Use |
|---------|------|-------------|
| `sendTelemetryBoolByStreamName` | boolean | Door open/closed |
| `sendTelemetryFloatByStreamName` | number | Temperature |
| `sendTelemetryDoubleByStreamName` | number | High-precision measurement |
| `sendTelemetryIntegerByStreamName` | number | Count values |
| `sendTelemetryLongByStreamName` | bigint | Timestamps |
| `sendTelemetryStringByStreamName` | string | Status messages |
| `sendTelemetryDateTimeByStreamName` | string | Event timestamps |
| `sendTelemetryDateByStreamName` | string | Calendar dates |
| `sendTelemetryTimeByStreamName` | string | Time of day |
| `sendTelemetryDurationByStreamName` | string | Time intervals |
| `sendTelemetryDecimalByStreamName` | string | Precise values |
| `sendTelemetryUuidByStreamName` | string | Correlation IDs |
| `sendTelemetryByteByStreamName` | number | Small signed |
| `sendTelemetryShortByStreamName` | number | Medium signed |
| `sendTelemetryUnsignedByteByStreamName` | number | Small unsigned |
| `sendTelemetryUnsignedShortByStreamName` | number | Medium unsigned |
| `sendTelemetryUnsignedIntegerByStreamName` | number | Standard unsigned |
| `sendTelemetryUnsignedLongByStreamName` | bigint | Large unsigned |
| `sendTelemetryBytesByStreamName` | Uint8Array | Binary data |

**Common signature:**

```typescript
connections.telemetry.reducers.sendTelemetryFloatByStreamName({
  streamName: 'sensor_001_temperature',
  value: 22.5,
  description: '',
  eventTime: undefined  // uses server time
});
```

| Parameter | Type | Description |
|-----------|------|-------------|
| `streamName` | string | Unique stream identifier |
| `value` | varies | The telemetry value |
| `description` | string | Optional description |
| `eventTime` | Timestamp? | When the event occurred (omit for server time) |

### Event Time vs System Time

By default, telemetry is timestamped when the reducer executes (system time). For historical data import or delayed sensor data, pass an explicit `eventTime`:

```typescript
connections.telemetry.reducers.sendTelemetryFloatByStreamName({
  streamName: 'sensor_001_temperature',
  value: 22.5,
  description: 'Historical import',
  eventTime: new Date('2024-06-15T10:30:00Z').getTime() * 1000  // microseconds
});
```

## Complex Telemetry

Send structured data (objects, arrays, enums, etc.):

```typescript
connections.telemetry.reducers.sendComplexTelemetryByStreamName({
  streamName: 'sensor_001_reading',
  value: {
    Object: {
      fields: [
        { name: 'temp', value: { Float: 22.5 } },
        { name: 'humidity', value: { Float: 65.0 } },
        { name: 'location', value: { String: 'Building-A' } }
      ]
    }
  },
  description: '',
  eventTime: undefined
});
```

Supported complex types: Array, Enum, Map, Object, Geospatial, ScaledDecimal.

## Dynamic Location (sendTransformByStreamName / sendTransformById)

For twins with dynamic locations, send real-time position via one of the
transform reducers. Pick the variant that matches what you hold — the
stream's unique name, or its numeric `stream_id`.

```typescript
// Address the target transform stream by name
connections.telemetry.reducers.sendTransformByStreamName({
  streamName: 'vehicle_001_transform',
  latitude: 47.6205,
  longitude: -122.349,
  elevation: 50.0,
  yaw: 135.0,
  pitch: 2.0,
  roll: -1.0,
  description: '',
  eventTime: null   // null → server timestamp; pass a Timestamp for backfill
});

// Or by numeric stream id (bigint)
connections.telemetry.reducers.sendTransformByStreamId({
  streamId: 12345n,
  latitude: 47.6205,
  longitude: -122.349,
  elevation: 50.0,
  yaw: 135.0,
  pitch: 2.0,
  roll: -1.0,
  description: '',
  eventTime: null
});
```

## Linking Streams to Twins

To associate a telemetry stream with a twin, create a link in the **Core Module**:

```typescript
connections.core.reducers.createTwinTelemetryLink({
  twinId: 'sensor-001',
  streamName: 'sensor_001_temperature',
  telemetryName: 'temperature',
  dtdlTelemetryId: 42n
});
```

When using graph import, links and streams are created automatically. Manual linking is only needed when creating streams outside of the import workflow.

## Reading Telemetry

### By Stream Name

```typescript
const readings = connections.telemetry.db.primitive_telemetry_float
  .filter(t => t.streamName === 'sensor_001_temperature');
```

### Two-Step: Twin to Telemetry

```typescript
// Step 1: Get links from Core Module
const links = connections.core.db.twin_telemetry_link
  .filter(l => l.twinId === 'sensor-001');

// Step 2: Query streams from Telemetry Module
for (const link of links) {
  const data = connections.telemetry.db.primitive_telemetry_float
    .filter(t => t.streamName === link.streamName);
}
```

### Temporal Queries

For historical data, applications call the module's `telemetryWindow` procedure (`connections.telemetry.procedures.telemetryWindow(...)`) — the member-facing history surface. Raw temporal SQL remains available as an admin/owner surface:

```sql
SELECT * FROM primitive_telemetry_float AS OF '2024-06-15T10:00:00Z'
SELECT * FROM primitive_telemetry_float BETWEEN '2024-06-01' AND '2024-06-30' SAMPLE 100
```

See [Temporal Queries](../typescript/temporal-queries.md) for the procedure API and full SQL syntax.

## REST API Polling

The Telemetry Module also supports server-side REST API polling — automatically fetching external APIs on a schedule and writing extracted values to telemetry streams. This enables feeding data from any REST API into your digital twins without client-side code.

See [REST API Polling Reducers](rest-api-polling.md) for the full API reference.
