---
name: tt-snapshot
description: Query point-in-time historical state using temporal queries
---

# Temporal Snapshot

Use time-travel queries to see the state of digital twins at a specific point in time.

## Steps

1. **Ask for the timestamp.** The user should provide either:
   - A specific date/time (e.g., "yesterday at 3pm", "2025-06-15T10:00:00Z", "last Monday")
   - A time range for comparison (e.g., "between January and March 2025")

   Convert natural language timestamps to ISO 8601 format (e.g., `2025-06-15T15:00:00Z`).

2. **Ask what to query.** Offer these options:
   - **Twins** - What twins existed at that time
   - **Properties** - Property values at that time
   - **Telemetry** - Telemetry readings around that time
   - **Everything** - Full state snapshot

3. **Execute temporal queries:**

   **For twin state:**
   - Call `query_temporal` with `module: "core"`, `sql: "SELECT * FROM digital_twin AS OF '<timestamp>'"`

   **For property values:**
   - Values live in the `primitive_property_<type>` tables (one per value type, keyed by `property_id`). `twin_property` maps each `property_id` to its `name`.
   - Call `query_temporal` with `module: "core"` for both, at the same timestamp, and join on `property_id`: `"SELECT * FROM primitive_property_double WHERE twin_id = '<id>' AS OF '<timestamp>'"` and `"SELECT * FROM twin_property WHERE twin_id = '<id>' AS OF '<timestamp>'"`

   **For telemetry data (point-in-time):**
   - Call `query_temporal` with `module: "telemetry"`, `sql: "SELECT * FROM primitive_telemetry_double AS OF '<timestamp>'"`

   **For telemetry data (time range with sampling):**
   - Call `query_temporal` with `module: "telemetry"`, `sql: "SELECT * FROM primitive_telemetry_double WHERE stream_name = '<name>' BETWEEN '<start>' AND '<end>' SAMPLE 50"`. Keep the `WHERE`: a range returns up to `SAMPLE` rows per stream, and the server refuses results over its row limit.

   **For event-time based telemetry queries:**
   - Call `query_temporal` with `module: "telemetry"`, `sql: "SELECT * FROM primitive_telemetry_double FOR event_time AS OF '<timestamp>'"`

4. **Present the snapshot.** Show the results clearly:
   - For twins: list of twins that existed at that time
   - For properties: table of twin ID, property name, value
   - For telemetry: table of timestamp, stream/twin, value
   - Highlight any differences from the current state if relevant

5. **Offer comparisons.** Ask if the user wants to:
   - Compare the snapshot with the current state
   - Query a different point in time
   - Export the snapshot data (suggest `/tt-export`)

## Temporal SQL Reference

| Query Type | SQL Pattern |
|-----------|-------------|
| Point in time | `SELECT * FROM table AS OF '<timestamp>'` |
| Time range | `SELECT * FROM table BETWEEN '<start>' AND '<end>'` |
| With sampling | `... BETWEEN '<start>' AND '<end>' SAMPLE <count>` |
| Interval sampling | `... BETWEEN START AND NOW EVERY 1 HOUR` |
| Event time | `SELECT * FROM table FOR event_time AS OF '<timestamp>'` |
