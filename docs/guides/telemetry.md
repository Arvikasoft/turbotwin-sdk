# Telemetry Deep Dive

This guide covers the telemetry system in depth: stream architecture, all supported types, the two-step query pattern, and import/export workflows.

## Stream-Based Architecture

Telemetry in TurboTwin is **stream-based**. Each telemetry stream is identified by a unique `streamName` string and lives in the Telemetry Module. Streams are completely independent of twins — the Telemetry Module has no concept of twin IDs.

The Core Module's `twin_telemetry_link` table connects twins to their telemetry streams. This one-way reference means:

- Streams can exist without being linked to any twin (orphaned streams)
- Multiple twins could theoretically reference the same stream
- The telemetry data remains intact even if the twin is deleted

See [Dual-Module Architecture](../architecture.md) for the full picture.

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
connections.telemetry.reducers.sendTelemetryFloatByStreamName({
  streamName: 'sensor_001_temperature',
  value: 22.5,
  description: '',
  eventTime: undefined
});

// Door status
connections.telemetry.reducers.sendTelemetryBoolByStreamName({
  streamName: 'door_001_isOpen',
  value: true,
  description: '',
  eventTime: undefined
});

// Status message
connections.telemetry.reducers.sendTelemetryStringByStreamName({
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
connections.telemetry.reducers.sendComplexTelemetryByStreamName({
  streamName: 'sensor_001_reading',
  value: {
    Object: {
      fields: [
        { name: 'temp', value: { Float: 22.5 } },
        { name: 'humidity', value: { Float: 65.0 } },
        { name: 'pressure', value: { Double: 1013.25 } }
      ]
    }
  },
  description: '',
  eventTime: undefined
});
```

Complex telemetry is stored in the `complex_telemetry` table.

## Event Time vs System Time

By default, telemetry is timestamped when the reducer executes (**system time**). For historical data import, delayed sensor data, or backfill scenarios, pass an explicit **event time**:

```typescript
connections.telemetry.reducers.sendTelemetryFloatByStreamName({
  streamName: 'sensor_001_temperature',
  value: 22.5,
  description: 'Backfill from CSV',
  eventTime: new Date('2024-06-15T10:30:00Z').getTime() * 1000  // microseconds
});
```

When querying history, you can choose which time dimension to query. From an application, use the telemetry module's `telemetryWindow` procedure (the member-facing history surface) and pick the dimension with its `timebase` argument: `{ tag: 'System' }` or `{ tag: 'Event' }`. The equivalent raw temporal SQL (an admin/owner surface):

```sql
-- System time (default): when was the data ingested?
SELECT * FROM primitive_telemetry_float AS OF '2024-06-15T10:00:00Z'

-- Event time: when did the event actually occur?
SELECT * FROM primitive_telemetry_float FOR event_time AS OF '2024-06-15T10:00:00Z'
```

See [Temporal Queries](../typescript/temporal-queries.md) for the procedure API and full SQL syntax.

## Two-Step Query Pattern

Since the Telemetry Module has no `twinId`, querying a twin's telemetry requires two steps:

```typescript
// Step 1: Get telemetry links from Core Module
const links = connections.core.db.twin_telemetry_link
  .filter(l => l.twinId === 'sensor-001');

// Step 2: Query each stream from Telemetry Module
const telemetryData = {};
for (const link of links) {
  // Determine the correct table based on the DTDL schema type
  const data = connections.telemetry.db.primitive_telemetry_float
    .filter(t => t.streamName === link.streamName);

  telemetryData[link.telemetryName] = data;
}
```

### Stream Naming Convention

When using graph import, stream names follow the pattern `{twinId}_{telemetryName}`:

| Twin ID | Telemetry Name | Stream Name |
|---------|---------------|-------------|
| `vehicle-001` | `temperature` | `vehicle-001_temperature` |
| `sensor-003` | `humidity` | `sensor-003_humidity` |

This convention enables automatic linking between Core and Telemetry modules.

## Linking Streams to Twins

### Automatic (Graph Import)

When you import a graph, the Core Module automatically creates `twin_telemetry_link` entries for every telemetry defined in the model. The Telemetry Module creates streams for twins that have actual values.

The same happens when a model gains telemetry later (`addModelTelemetry`, or a model re-import that adds telemetry): twins that already exist get the new links too. That reaches twins of the model and its submodels, and twins whose components use the model as their schema. Auto-linking never adds a second default link for a telemetry a twin already has, even when its stream was renamed.

In the web client, the twin panel's **Telemetry** tab lists model telemetry that has no stream yet as **No stream linked**; its link button opens the Telemetry page filtered to that telemetry, where clicking a stream links it.

### Manual

If creating streams outside of graph import:

```typescript
// 1. Send initial data to create the stream
connections.telemetry.reducers.sendTelemetryFloatByStreamName({
  streamName: 'new_sensor_temp',
  value: 20.0,
  description: 'Initial reading',
  eventTime: undefined
});

// 2. Link it to a twin in the Core Module
connections.core.reducers.createTwinTelemetryLink({
  twinId: 'new-sensor',
  streamName: 'new_sensor_temp',
  telemetryName: 'temperature',
  dtdlTelemetryId: dtdlTelemetryId  // from dtdlTelemetry table
});
```

## Dynamic Location

Twins with `Dynamic` location mode receive real-time GPS position via a transform stream:

```typescript
// Send GPS update (Telemetry Module) — addressed by stream name
connections.telemetry.reducers.sendTransformByStreamName({
  streamName: 'vehicle_001_transform',
  latitude: 47.6205,
  longitude: -122.349,
  elevation: 50.0,
  yaw: 135.0,
  pitch: 0.0,
  roll: 0.0,
  description: '',
  eventTime: null   // null → server timestamp; pass a Timestamp for backfill
});
```

The `sendTransformByStreamId` variant takes a numeric `streamId: bigint`
in place of `streamName` — same payload otherwise.

Transform data is stored in the `twin_transform` table. Subscribe to it for real-time location tracking.

## Telemetry Export/Import

### Exporting All Streams

```typescript
try {
  await connections.telemetry.reducers.exportAllTelemetry({});
} catch (error) {
  const result = JSON.parse(error.message);
  if (result.success) {
    const { telemetryStreams } = result.data;
    console.log(`Total streams: ${telemetryStreams.$statistics.totalStreams}`);
  }
}
```

### Export Format

```json
{
  "telemetryStreams": {
    "location": [
      { "$streamName": "truck_1_location", "$streamType": "location", "latitude": 47.61, ... }
    ],
    "primitive": {
      "double": [
        { "$streamName": "sensor_1_temp", "$streamType": "double", "value": 23.5, ... }
      ]
    },
    "complex": [
      { "$streamName": "sensor_1_readings", "$streamType": "complex", "value": { ... } }
    ],
    "$statistics": {
      "totalStreams": 150,
      "streamsByType": { "location": 10, "double": 50, ... }
    }
  }
}
```

### Importing Streams

```typescript
connections.telemetry.reducers.importTelemetryFromJson({
  json: telemetryJson,
  conflictMode: { tag: 'UpdateExisting' }  // or SkipExisting, FailOnConflict
});
```

## Automated Data Sources

Beyond sending telemetry from your application code, TurboTwin supports **server-side REST API polling** — the Telemetry Module can automatically fetch external REST APIs on a schedule and write extracted response fields to telemetry streams. This is useful for integrating weather APIs, IoT platforms, GPS trackers, and other HTTP-based data sources.

See [REST API Polling Guide](rest-api-polling.md) for setup instructions and end-to-end examples.

## See Also

- [Telemetry Reducers Reference](../api-reference/telemetry.md) — full reducer signatures
- [Temporal Queries](../typescript/temporal-queries.md) — historical data queries
- [Dual-Module Architecture](../architecture.md) — Core vs Telemetry modules
- [DTDL Modeling Guide](../dtdl/modeling-guide.md#properties-vs-telemetry) — when to use properties vs telemetry
