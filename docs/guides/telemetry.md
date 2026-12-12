# Send and read telemetry

A temperature reading belongs to a stream. To display it on a twin, link
that stream to a telemetry declared on the twin's model. The examples use
connected [Core and Telemetry clients](../typescript/connection-manager.md)
in `connections`.

## Stream-Based Architecture

The Telemetry module stores streams by unique `streamName`. Core keeps the
twin-to-stream mapping in `twin_telemetry_link`. A stream can exist on its
own and survives deletion of a linked twin. See [architecture](../architecture.md).

```mermaid
flowchart LR
    A["Twin sensor-001"] --> B["Core link: temperature"]
    B --> C["Telemetry stream: sensor-001_temperature"]
    C --> D["22.5 °C"]
```

## Primitive Telemetry (19 Types)

Each DTDL primitive type has a dedicated telemetry table and reducer:

| Type | Table | Example Use |
|------|-------|-------------|
| `boolean` | `primitive_telemetry_bool` | Door open/closed, motion detected |
| `float` | `primitive_telemetry_float` | Temperature, humidity |
| `double` | `primitive_telemetry_double` | High-precision measurements |
| `integer` | `primitive_telemetry_integer` | Counts, levels |
| `long` | `primitive_telemetry_long` | Timestamps, large counters |
| `string` | `primitive_telemetry_string` | Status messages, error codes |
| `dateTime` | `primitive_telemetry_date_time` | Event timestamps |
| `date` | `primitive_telemetry_date` | Calendar dates |
| `time` | `primitive_telemetry_time` | Time of day |
| `duration` | `primitive_telemetry_duration` | Time intervals |
| `decimal` | `primitive_telemetry_decimal` | Exact-precision values |
| `uuid` | `primitive_telemetry_uuid` | Correlation IDs |
| `byte` | `primitive_telemetry_byte` | Small signed values |
| `short` | `primitive_telemetry_short` | Medium signed values |
| `bytes` | `primitive_telemetry_bytes` | Binary data |
| `unsignedByte` | `primitive_telemetry_unsigned_byte` | Small unsigned values |
| `unsignedShort` | `primitive_telemetry_unsigned_short` | Medium unsigned values |
| `unsignedInteger` | `primitive_telemetry_unsigned_integer` | Standard unsigned values |
| `unsignedLong` | `primitive_telemetry_unsigned_long` | Large unsigned values |

### Sending Primitive Telemetry

```typescript
// Temperature reading
await connections.telemetry.reducers.sendTelemetryFloatByStreamName({
  streamName: 'sensor-001_temperature',
  value: 22.5,
  description: '',
  eventTime: undefined
});

// Door status
await connections.telemetry.reducers.sendTelemetryBoolByStreamName({
  streamName: 'door_001_isOpen',
  value: true,
  description: '',
  eventTime: undefined
});

// Status message
await connections.telemetry.reducers.sendTelemetryStringByStreamName({
  streamName: 'device_001_status',
  value: 'running',
  description: '',
  eventTime: undefined
});
```

## Complex Telemetry

For structured data that doesn't fit a single primitive, use complex telemetry. Supported types: Array, Enum, Map, Object, Geospatial, ScaledDecimal.

```typescript
// Multi-sensor reading as an Object
await connections.telemetry.reducers.sendComplexTelemetryByStreamName({
  streamName: 'sensor_001_reading',
  value: {
    tag: 'Object',
    value: {
      fields: [
        { name: 'temp', value: { tag: 'Float', value: 22.5 } },
        { name: 'humidity', value: { tag: 'Float', value: 65.0 } },
        { name: 'pressure', value: { tag: 'Double', value: 1013.25 } }
      ]
    }
  },
  description: '',
  eventTime: undefined
});
```

Complex telemetry is stored in the `complex_telemetry` table.

## Event Time vs System Time

**System time** records when TurboTwin processed the reading. **Event time**
records when the sensor took it. Omit the event time by passing `undefined`
to use server time. For a delayed reading or backfill, pass a `Timestamp`.

```typescript
import { Timestamp } from '@turbotwin/sdk';

await connections.telemetry.reducers.sendTelemetryFloatByStreamName({
  streamName: 'sensor-001_temperature',
  value: 22.5,
  description: 'Backfill from CSV',
  eventTime: new Timestamp(BigInt(Date.parse('2024-06-15T10:30:00Z')) * 1000n)
});
```

In an app, choose `{ tag: 'System' }` or `{ tag: 'Event' }` for `timebase`
in the `telemetryWindow` procedure. Admins and owners can also use temporal SQL.

```sql
-- System time (default): when was the data ingested?
SELECT * FROM primitive_telemetry_float AS OF '2024-06-15T10:00:00Z'

-- Event time: when did the event actually occur?
SELECT * FROM primitive_telemetry_float FOR event_time AS OF '2024-06-15T10:00:00Z'
```

See [Temporal Queries](../typescript/temporal-queries.md) for the procedure API and full SQL syntax.

## Two-Step Query Pattern

Subscribe to `twin_telemetry_link` in Core and the matching typed stream
table in Telemetry. Once both subscriptions apply, read the local caches.
This example expects a float temperature stream.

```typescript
const link = Array.from(connections.core.db.twinTelemetryLink.iter())
  .find(row => row.twinId === 'sensor-001' && row.telemetryName === 'temperature');
if (link) {
  const sample = Array.from(connections.telemetry.db.primitiveTelemetryFloat.iter())
    .find(row => row.streamName === link.streamName);
  console.log(sample?.value ?? 'No reading yet');
}
```

### Stream Naming Convention

When using graph import, stream names follow the pattern `{twinId}_{telemetryName}`:

| Twin ID | Telemetry Name | Stream Name |
|---------|---------------|-------------|
| `vehicle-001` | `temperature` | `vehicle-001_temperature` |
| `sensor-003` | `humidity` | `sensor-003_humidity` |

## Linking Streams to Twins

### Automatic (Graph Import)

Core creates default links during graph import. A link can exist before a
reading arrives. Import exported stream values separately in Telemetry
using the [two-module workflow](import-export.md#the-dual-module-import).

The same happens when a model gains telemetry later (`addModelTelemetry`, or a model re-import that adds telemetry): twins that already exist get the new links too. That reaches twins of the model and its submodels, and twins whose components use the model as their schema. Auto-linking never adds a second default link for a telemetry a twin already has, even when its stream was renamed.

In the web client, the twin panel's **Telemetry** tab lists model telemetry that has no stream yet as **No stream linked**; its link button opens the Telemetry page filtered to that telemetry, where clicking a stream links it.

### Manual

For an unlinked telemetry, look up its ID in `dtdlTelemetry`. Send the first reading, then create the Core link.

```typescript
// 1. Send initial data to create the stream
await connections.telemetry.reducers.sendTelemetryFloatByStreamName({
  streamName: 'new_sensor_temp',
  value: 20.0,
  description: 'Initial reading',
  eventTime: undefined
});

// 2. Link it to a twin in the Core Module
await connections.core.reducers.createTwinTelemetryLink({
  twinId: 'new-sensor',
  streamName: 'new_sensor_temp',
  telemetryName: 'temperature',
  dtdlTelemetryId,
  componentName: undefined // top-level telemetry
});
```

## Dynamic Location

Twins with `Dynamic` location mode receive real-time GPS position via a transform stream:

```typescript
// Send GPS update (Telemetry Module) — addressed by stream name
await connections.telemetry.reducers.sendTransformByStreamName({
  streamName: 'vehicle_001_transform',
  latitude: 47.6205,
  longitude: -122.349,
  elevation: 50.0,
  yaw: 135.0,
  pitch: 0.0,
  roll: 0.0,
  description: '',
  eventTime: undefined // use server time
});
```

The `sendTransformByStreamId` variant takes a numeric `streamId: bigint`
in place of `streamName` — same payload otherwise.

Transform data is stored in the `twin_transform` table. Subscribe to it for real-time location tracking.

## Telemetry Export/Import

### Exporting All Streams

Use the [`awaitExport` helper](import-export.md#full-graph-export) to subscribe
to the result before requesting it. The response includes the current
stream values. Request history separately.

```typescript
const result = await awaitExport<{
  telemetryStreams: unknown;
  $statistics: { totalStreams: number };
}>(connections.telemetry, requestId =>
  connections.telemetry.reducers.exportAllTelemetry({ requestId })
);
console.log(result.$statistics.totalStreams);
```

### Export Format

`telemetryStreams` groups rows by `location`, `complex` and `primitive`.
Primitive rows are grouped again by type, for example `primitive.double`.
Empty groups are omitted. The top-level `$statistics` object reports the
total and the count per type.

### Importing Streams

To add these streams to a different project, use its Telemetry connection
and choose a [conflict mode](import-export.md#telemetry-conflict-modes).
Here `SkipExisting` preserves streams already present. Check the resulting
values and the Core links separately.

```typescript
await connections.telemetry.reducers.importTelemetryFromJson({
  jsonData: JSON.stringify({ telemetryStreams: result.telemetryStreams }),
  conflictMode: { tag: 'SkipExisting' }
});
```

## Automated Data Sources

If the readings already come from a weather service, IoT platform or GPS
tracker with an HTTP endpoint, [schedule REST API polling](rest-api-polling.md)
to map response fields to streams.

## See Also

- [Telemetry Reducers Reference](../api-reference/telemetry.md) — full reducer signatures
- [Temporal Queries](../typescript/temporal-queries.md) — historical data queries
- [Dual-Module Architecture](../architecture.md) — Core vs Telemetry modules
- [DTDL Modeling Guide](../dtdl/modeling-guide.md#properties-vs-telemetry) — when to use properties vs telemetry
