---
name: tt-telemetry
description: Manage telemetry streams and send or view readings
---

# Telemetry Management

Create telemetry streams, send readings, and view telemetry data.

A project may have no telemetry database: a new project has only Core. If telemetry tools fail with no telemetry connection, an org admin deploys Telemetry first (web console: Projects → ⋮ → Deploy Modules).

## Steps

1. **Ask what the user wants to do:**
   - **Create a stream** - Set up a new telemetry stream
   - **Send readings** - Push telemetry values to an existing stream
   - **View data** - Query recent telemetry readings
   - **List streams** - See all configured streams

2. **Based on the user's choice:**

### Create a Stream

1. Ask for the stream name, the data type and an optional description.
2. Look up the reducer parameters:
   - Call `get_reducer_info` with `name: "CreateNewStream"` to confirm the exact parameters
3. Call `call_reducer` with:
   - `reducerName`: `"CreateNewStream"`
   - `params`: the stream configuration object
4. Verify by calling `list_telemetry_streams` with `query: "<stream name>"` to show the new stream.

### Send Readings

1. List existing streams: call `list_telemetry_streams` (optional `query` name fragment). Show the user available streams.
2. Ask which stream to send to and what value(s) to send.
3. For each reading, call `call_reducer` with:
   - `reducerName`: `"SendTelemetryDoubleByStreamName"` (or the type variant that matches the stream: String, Bool, Integer, Long, Float)
   - `params`: `{ "stream_name": "<exact stream name>", "value": <value>, "description": "", "event_time": null }`
4. For sending multiple readings, loop through the values. If the user wants to send bulk data, suggest using `ImportTelemetryFromJson` instead.

### View Data

1. Ask which stream or twin the user wants to see data for.
2. Call `query_table` with the appropriate telemetry table:
   - `tableName`: `"primitive_telemetry_double"` (or `primitive_telemetry_string`, `primitive_telemetry_bool`, etc.)
   - Filter by `filterField: "streamName"` (or `"streamId"`). Telemetry tables have no twin id: to go from a twin to its streams, query core's `twin_telemetry_link` with `filterField: "twinId"`.
3. For historical queries, use `query_temporal`:
   - `module: "telemetry"`
   - `sql`: e.g., `"SELECT * FROM primitive_telemetry_double WHERE stream_name = '<name>' BETWEEN 24 HOURS AGO AND NOW SAMPLE 50"`
4. Present data as a table with timestamps and values.

### List Streams

1. Call `list_telemetry_streams` (optional `query` name fragment, optional `limit`).
2. Show all streams with their exact names, data types, latest values, and linked twins. Each stream is one row in `primitive_telemetry_<type>`, keyed by a unique `stream_name`; twins link to streams through core's `twin_telemetry_link` {twin_id, stream_name, telemetry_name}.
