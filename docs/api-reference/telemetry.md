# Telemetry Reducers

Use Telemetry to record measurements or movement. Use Core to associate each stream with a twin.

## Stream-Based Architecture

Each stream has a unique name. For example, `sensor_001_temperature` can receive data before you link it to a twin. The Core table `twin_telemetry_link` records which fields use the stream.

[Create and link a stream](../typescript/getting-started.md#5-telemetry-workflow) before trying the examples below. Choose a stream type that matches the reducer.

## Primitive Telemetry Reducers (19 reducers)

Each reducer updates the current reading for its stream. Use a history query for earlier readings.

| Reducer | Type | Example Use |
|---------|------|-------------|
| `sendTelemetryBoolByStreamName` | boolean | Door open/closed |
| `sendTelemetryFloatByStreamName` | number | Temperature |
| `sendTelemetryDoubleByStreamName` | number | High-precision measurement |
| `sendTelemetryIntegerByStreamName` | number | Count values |
| `sendTelemetryLongByStreamName` | bigint | Timestamps |
| `sendTelemetryStringByStreamName` | string | Status messages |
| `sendTelemetryDateTimeByStreamName` | Timestamp | Event timestamps |
| `sendTelemetryDateByStreamName` | Timestamp | Calendar dates |
| `sendTelemetryTimeByStreamName` | Timestamp | Time of day |
| `sendTelemetryDurationByStreamName` | TimeDuration | Time intervals |
| `sendTelemetryDecimalByStreamName` | string | Precise values |
| `sendTelemetryUuidByStreamName` | string | Correlation IDs |
| `sendTelemetryByteByStreamName` | number | Small signed |
| `sendTelemetryShortByStreamName` | number | Medium signed |
| `sendTelemetryUnsignedByteByStreamName` | number | Small unsigned |
| `sendTelemetryUnsignedShortByStreamName` | number | Medium unsigned |
| `sendTelemetryUnsignedIntegerByStreamName` | number | Standard unsigned |
| `sendTelemetryUnsignedLongByStreamName` | bigint | Large unsigned |
| `sendTelemetryBytesByStreamName` | Uint8Array | Binary data |

For example, send a Float value.

```typescript
await connections.telemetry.reducers.sendTelemetryFloatByStreamName({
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

Leave `eventTime` undefined to use the server clock. When a reading arrives late, pass the time the sensor recorded it.

```typescript
import { Timestamp } from '@turbotwin/sdk';

await connections.telemetry.reducers.sendTelemetryFloatByStreamName({
  streamName: 'sensor_001_temperature',
  value: 22.5,
  description: 'Historical import',
  eventTime: Timestamp.fromDate(new Date('2024-06-15T10:30:00Z'))
});
```

## Complex Telemetry

Send structured data (objects, arrays, enums, etc.):

```typescript
await connections.telemetry.reducers.sendComplexTelemetryByStreamName({
  streamName: 'sensor_001_reading',
  value: {
    tag: 'Object',
    value: {
      fields: [
        { name: 'temp', value: { tag: 'Float', value: 22.5 } },
        { name: 'humidity', value: { tag: 'Float', value: 65.0 } },
        { name: 'location', value: { tag: 'String', value: 'Building-A' } }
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
await connections.telemetry.reducers.sendTransformByStreamName({
  streamName: 'vehicle_001_transform',
  latitude: 47.6205,
  longitude: -122.349,
  elevation: 50.0,
  yaw: 135.0,
  pitch: 2.0,
  roll: -1.0,
  description: '',
  eventTime: undefined
});

// Or by numeric stream id (bigint)
await connections.telemetry.reducers.sendTransformByStreamId({
  streamId: 12345n,
  latitude: 47.6205,
  longitude: -122.349,
  elevation: 50.0,
  yaw: 135.0,
  pitch: 2.0,
  roll: -1.0,
  description: '',
  eventTime: undefined
});
```

## Linking Streams to Twins

To associate a telemetry stream with a twin, create a link in the **Core Module**:

```typescript
await connections.core.reducers.createTwinTelemetryLink({
  twinId: 'sensor-001',
  streamName: 'sensor_001_temperature',
  telemetryName: 'temperature',
  dtdlTelemetryId: 42n, // Replace with the ID from dtdl_telemetry.
  componentName: undefined
});
```

A [graph import](graph.md#import) can create links in Core even when the JSON has no telemetry values. Check that the corresponding stream also exists in Telemetry.

## Reading Telemetry

### By Stream Name

These examples assume you have subscribed to the Float values and, for the second example, the Core links. Use the table that matches your stream type.

```typescript
const readings = [...connections.telemetry.db.primitiveTelemetryFloat.iter()]
  .filter(t => t.streamName === 'sensor_001_temperature');
```

### Two-Step: Twin to Telemetry

```typescript
// Step 1: Get links from Core Module
const links = [...connections.core.db.twinTelemetryLink.iter()]
  .filter(l => l.twinId === 'sensor-001');

// Step 2: Query streams from Telemetry Module
for (const link of links) {
  const data = [...connections.telemetry.db.primitiveTelemetryFloat.iter()]
    .filter(t => t.streamName === link.streamName);
}
```

### Temporal Queries

For project members, call `connections.telemetry.procedures.telemetryWindow(...)`. The SQL examples below require owner access or a suitable scoped token.

```sql
SELECT * FROM primitive_telemetry_float AS OF '2024-06-15T10:00:00Z'
SELECT * FROM primitive_telemetry_float BETWEEN '2024-06-01' AND '2024-06-30' SAMPLE 100
```

See [Temporal Queries](../typescript/temporal-queries.md) for the procedure API and full SQL syntax.

## REST API Polling

To fetch a remote API on a schedule, [configure polling](rest-api-polling.md) and map response fields to streams. Polling continues on the server when your app closes.
