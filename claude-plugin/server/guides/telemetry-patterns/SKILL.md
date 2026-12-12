---
name: telemetry-patterns
description: Telemetry stream creation, data ingestion, and querying patterns for TurboTwin
---

# Telemetry Patterns

Telemetry in TurboTwin is time-series data flowing through named streams. Streams are typed and linked to twins.

A project may have no telemetry database: a new project has only Core. If telemetry tools fail with no telemetry connection, an org admin deploys Telemetry first (web console: Projects → ⋮ → Deploy Modules).

## Stream Types

The `TelemetryStreamType` enum (passed to `create_new_stream`) has these
variants. Each maps to one typed table and one pair of send reducers.

| Type tag | Table | Reducer pair | Use case |
|---|---|---|---|
| `Double` | `primitive_telemetry_double` | `SendTelemetryDouble{ByStreamName,ByStreamId}` | Temperature, pressure, voltage (f64) |
| `Float` | `primitive_telemetry_float` | `SendTelemetryFloat*` | Lower-precision measurements (f32) |
| `Integer` | `primitive_telemetry_integer` | `SendTelemetryInteger*` | Counts, states (i32) |
| `Long` | `primitive_telemetry_long` | `SendTelemetryLong*` | Large counters, timestamps (i64) |
| `Short` | `primitive_telemetry_short` | `SendTelemetryShort*` | Small signed integers (i16) |
| `Byte` | `primitive_telemetry_byte` | `SendTelemetryByte*` | Signed 8-bit (i8) |
| `UnsignedByte` | `primitive_telemetry_unsigned_byte` | `SendTelemetryUnsignedByte*` | u8 |
| `UnsignedShort` | `primitive_telemetry_unsigned_short` | `SendTelemetryUnsignedShort*` | u16 |
| `UnsignedInteger` | `primitive_telemetry_unsigned_integer` | `SendTelemetryUnsignedInteger*` | u32 |
| `UnsignedLong` | `primitive_telemetry_unsigned_long` | `SendTelemetryUnsignedLong*` | u64 |
| `Decimal` | `primitive_telemetry_decimal` | `SendTelemetryDecimal*` | Fixed-point |
| `String` | `primitive_telemetry_string` | `SendTelemetryString*` | Status messages, log entries |
| `Bool` | `primitive_telemetry_bool` | `SendTelemetryBool*` | On/off, open/closed |
| `Bytes` | `primitive_telemetry_bytes` | `SendTelemetryBytes*` | Binary payloads (Vec<u8>) |
| `Date` | `primitive_telemetry_date` | `SendTelemetryDate*` | Date-only |
| `DateTime` | `primitive_telemetry_date_time` | `SendTelemetryDateTime*` | Full timestamps |
| `Time` | `primitive_telemetry_time` | `SendTelemetryTime*` | Time-of-day |
| `Duration` | `primitive_telemetry_duration` | `SendTelemetryDuration*` | TimeDuration values |
| `Uuid` | `primitive_telemetry_uuid` | `SendTelemetryUuid*` | UUIDs |
| `Location` | `twin_transform` | `SendLocation*` / `SendTransform*` | GPS + orientation (lat/lon/elev, yaw/pitch/roll) |
| `Complex` | `complex_telemetry` | `SendComplexTelemetry*` | Structured JSON (objects, arrays, maps) |

## Creating Streams

Use the **CreateNewStream** reducer. `stream_type` is a
`TelemetryStreamType` variant: pass the variant name, either `"Double"` or the
tagged-union form `{ tag: "Double" }`.

```
call_reducer({
  reducerName: "CreateNewStream",
  params: {
    stream_type: { tag: "Double" },
    stream_name: "room-101_temperature",
    description: "Temperature readings for Room 101"
  }
})
```

Stream names must be globally unique **across ALL types** — see the
last note in Querying Telemetry. Convention: `{twin_id}_{telemetry_name}`.

### Batch stream creation from DTDL graph

If you have already imported models and twins, use the telemetry module's **ImportDtdlGraphFromJson** to auto-create streams. The core module has a reducer with the same name, so qualify it with the module, or `call_reducer` refuses the call as ambiguous:

```
call_reducer({
  reducerName: "telemetry:ImportDtdlGraphFromJson",
  params: {
    graph_json: "<JSON from ExportGraph>"
  }
})
```

This creates streams named `{twin_id}_{telemetry_name}` for every twin's telemetry definitions.

## Sending Telemetry Data

### By stream name (recommended)

```
call_reducer({
  reducerName: "SendTelemetryDoubleByStreamName",
  params: {
    stream_name: "room-101_temperature",
    value: 23.5,
    description: "",
    event_time: null
  }
})
```

### By stream ID

```
call_reducer({
  reducerName: "SendTelemetryDoubleByStreamId",
  params: {
    stream_id: 1,
    value: 23.5,
    description: "",
    event_time: null
  }
})
```

### All send reducers

Each of the 19 primitive types + `Complex` + `Location` has a
`ByStreamName` and a `ByStreamId` reducer — see the Stream Types table
above for the full type ↔ reducer pair mapping. Both variants take the
same shape: `stream_name` OR `stream_id`, `value`, `description`,
`event_time?`.

### Location telemetry

```
call_reducer({
  reducerName: "SendLocationByStreamName",
  params: {
    stream_name: "vehicle-1_location",
    latitude: 51.5074,
    longitude: -0.1278,
    elevation: 15.0,
    description: "",
    event_time: null
  }
})
```

### Complex telemetry

```
call_reducer({
  reducerName: "SendComplexTelemetryByStreamName",
  params: {
    stream_name: "machine-1_diagnostics",
    value: { tag: "Object", value: { fields: [
      { name: "errorCode", value: { tag: "Integer", value: 42 } },
      { name: "message", value: { tag: "String", value: "Overheating" } }
    ] } },
    description: "Diagnostic event",
    event_time: null
  }
})
```

## Event Time vs System Time

Every send reducer accepts an optional `event_time` parameter:

- **`null` (default)**: Uses the server's commit timestamp (system time). Best for real-time data.
- **Custom timestamp**: Use when the data was generated at a different time than when it arrives. Best for historical imports, buffered data, or unreliable networks.

### Setting event time

```
call_reducer({
  reducerName: "SendTelemetryDoubleByStreamName",
  params: {
    stream_name: "sensor-1_temperature",
    value: 22.1,
    description: "",
    event_time: { "__timestamp_micros_since_unix_epoch__": "1704067200000000" }
  }
})
```

The timestamp is in microseconds since Unix epoch as a string (BigInt serialization).

### When to use which

| Scenario | event_time | Query with |
|----------|------------|------------|
| Real-time sensor data | `null` | `AS OF` (system time) |
| Historical data import | Custom timestamp | `FOR event_time AS OF` |
| Delayed/buffered data | Timestamp from source | `FOR event_time AS OF` |
| Backfilling gaps | Custom timestamp | `FOR event_time AS OF` |

## Querying Telemetry

> **The data model, in one paragraph.** There is no stream registry
> table. Each `primitive_telemetry_<type>` (and
> `complex_telemetry`, `twin_transform`) holds **one row per stream** —
> `create_new_stream` inserts that row and each `send_*` UPDATES it in
> place with the new value + `event_time`. Historical values are not
> stored inline; they are reconstructed from the Spacetime commit log
> via temporal SQL. Twin ↔ stream linkage lives in **core**'s
> `twin_telemetry_link` (the telemetry module has no `twin_id`).

### List all streams

Start with `list_telemetry_streams`. It walks every typed table for you and
returns each stream's exact name, type, latest value and linked twins. Pass
an optional `query` name fragment to narrow it:

```
list_telemetry_streams({ query: "temperature" })
```

Use the exact name and type it returns in every later query (`query_table`,
`query_temporal`). To read one typed table directly, every row is one stream:

```
query_table({ tableName: "primitive_telemetry_double" })
```

### Find streams for a twin

Streams are joined to twins via **core**'s `twin_telemetry_link`:

```
query_table({
  tableName: "twin_telemetry_link",
  filterField: "twinId",
  filterValue: "room-101"
})
```

Each returned link has a `streamName` field. Look each one up in the
appropriate typed telemetry table to get its current value:

```
query_table({
  tableName: "primitive_telemetry_double",
  filterField: "streamName",
  filterValue: "room-101_temperature"
})
```

### Read telemetry data (current value)

The row in the typed telemetry table IS the current value — same query
shape as above. `streamName` is the unique index; `streamId` also works:

```
query_table({ tableName: "primitive_telemetry_double", filterField: "streamName", filterValue: "room-101_temperature" })
query_table({ tableName: "primitive_telemetry_double", filterField: "streamId",   filterValue: "42" })
```

### Read historical telemetry (temporal queries)

Since only the latest value is in the row, all history lives in the
temporal commit log. Use `AS OF` / `BETWEEN` / `SAMPLE` — see the
temporal-queries skill.

### Stream names are globally unique across ALL types

`create_new_stream` refuses to create `sensor-1_temp` as `Double` if it
already exists as `Float` (or any other type). Pick one type per name.

## Linking Streams to Twins

**Most links need no call.** A new twin gets one link for each Telemetry that its model declares, to the stream `{twinId}_{telemetryName}` (`{twinId}_{componentName}_{telemetryName}` for a component). So:

1. Declare the Telemetry in the DTDL model, before you create the twins.
2. Create the twins.
3. Create each stream with the name `{twinId}_{telemetryName}`. The link is already there, and a second link to that stream on that twin is refused ("already exists").

A model with no Telemetry gives twins with no link: its streams then belong to no twin, and a twin shows no live value.

Call `CreateTwinTelemetryLink` only for a stream with another name, or for a twin whose model does not declare the Telemetry. `twin_id`, `stream_name`, `telemetry_name` and `dtdl_telemetry_id` are required — `dtdl_telemetry_id` is a BigInt (`u64`), not optional. `component_name` is optional.

```
call_reducer({
  reducerName: "CreateTwinTelemetryLink",
  params: {
    twin_id: "room-101",
    stream_name: "room-101_temperature",
    telemetry_name: "temperature",
    dtdl_telemetry_id: 1
  }
})
```

### Finding the dtdl_telemetry_id

Query the model's telemetry definitions to get the correct ID:

```
query_table({ tableName: "dtdl_telemetry", filterField: "parentDtmi", filterValue: "dtmi:com:example:Room;1" })
```

Each DTDL telemetry definition has an `id` field — use that as `dtdl_telemetry_id`. If the stream doesn't correspond to a specific DTDL telemetry definition, use `0` as a generic fallback.

### Link naming convention

The `stream_name` in a link should match the actual telemetry stream name (e.g., `iss-station_velocity`). The convention is `{twinId}_{telemetryName}`. The `telemetry_name` is the semantic name from the DTDL model (e.g., `velocity`, `temperature`).

### Linking many streams at once

Multiple streams can link to the same twin. For bulk linking, call `CreateTwinTelemetryLink` for each stream. Use `dtdl_telemetry_id: 0` when batch-linking streams that don't have specific DTDL definitions.

### Gotchas

- **`dtdl_telemetry_id` is required and must be a BigInt** — omitting it causes "Cannot convert undefined to a BigInt"
- The reducer silently succeeds even if the stream name doesn't match an existing telemetry stream — the link is created but won't resolve to data
- Multiple twins can link to the same stream (N:1 relationship via `twin_telemetry_link`)

## Telemetry Tables

Each row is **one stream** (current value). Historical samples are
reconstructed via temporal SQL against the commit log — do not expect a
row-per-send.

| Table | Module | Description |
|-------|--------|-------------|
| `primitive_telemetry_double` | telemetry | f64 (temperature, pressure, voltage, generic numerics) |
| `primitive_telemetry_float` | telemetry | f32 (lower-precision numerics) |
| `primitive_telemetry_integer` | telemetry | i32 |
| `primitive_telemetry_long` | telemetry | i64 |
| `primitive_telemetry_short` | telemetry | i16 |
| `primitive_telemetry_byte` | telemetry | i8 |
| `primitive_telemetry_unsigned_byte` | telemetry | u8 |
| `primitive_telemetry_unsigned_short` | telemetry | u16 |
| `primitive_telemetry_unsigned_integer` | telemetry | u32 |
| `primitive_telemetry_unsigned_long` | telemetry | u64 |
| `primitive_telemetry_decimal` | telemetry | Decimal (fixed-point) |
| `primitive_telemetry_string` | telemetry | Strings, log lines, status codes |
| `primitive_telemetry_bool` | telemetry | booleans |
| `primitive_telemetry_bytes` | telemetry | Vec<u8> binary blobs |
| `primitive_telemetry_date` | telemetry | Date-only |
| `primitive_telemetry_date_time` | telemetry | Full timestamps |
| `primitive_telemetry_time` | telemetry | Time-of-day |
| `primitive_telemetry_duration` | telemetry | TimeDuration |
| `primitive_telemetry_uuid` | telemetry | UUIDs |
| `complex_telemetry` | telemetry | Structured JSON (objects, arrays, maps) |
| `twin_transform` | telemetry | Location + rotation (lat/lon/elev + yaw/pitch/roll) |
| `twin_telemetry_link` | core | Twin ↔ stream linkage (`twinId`, `streamName`, `telemetryName`, `dtdlTelemetryId`) |

The `channel_bucket` table (telemetry) holds computed-channel roll-ups
(bucketed aggregations of numeric streams); it is written by the
`record_sample` hook inside each `send_*` reducer, not by users
directly.

## Complete Workflow

1. Create streams: `CreateNewStream` for each telemetry point
2. Link to twins: `CreateTwinTelemetryLink` in the core module
3. Send data: `SendTelemetry<Type>ByStreamName` with values
4. Query current: `query_table` on the appropriate telemetry table
5. Query historical: `query_temporal` with `AS OF` or `BETWEEN`
