---
name: temporal-queries
description: Time-travel SQL queries for historical data in TurboTwin (AS OF, BETWEEN, SAMPLE)
---

# Temporal Queries

TurboTwin's SpacetimeDB backend supports temporal (time-travel) SQL queries. These let you query the state of any table at a point in the past, over a time range, or with downsampling.

## MCP Tool

All temporal queries use the `query_temporal` tool:

```
query_temporal({
  module: "core",
  sql: "SELECT * FROM digital_twin AS OF '2025-06-01T00:00:00Z'"
})
```

The `module` parameter is `core` or `telemetry`; no other module is accepted.

**Always narrow with `WHERE`.** A range clause returns up to `n` rows *per matching row* (100 streams × `SAMPLE 100` = 10,000 rows), and a scoped token cannot exceed the server's row limit, so an unfiltered history query can be refused. Filter on the key (`stream_name`, `twin_id`) first. Find exact stream names with `list_telemetry_streams` (optional `query` name fragment); it returns each stream's name, type, latest value and linked twins.

## Grammar at a glance

| Clause | Meaning |
|--------|---------|
| `AS OF t` | One point in time. Nothing may follow it except `WHERE`. |
| `BETWEEN a AND b SAMPLE n` | `n` evenly spaced snapshots over the range |
| `BETWEEN a AND b EVERY n <unit>` | One snapshot every `n` units |
| `ALL BETWEEN a AND b [LIMIT n [OFFSET m]]` | Every change in the range |
| `FOR event_time <any of the above>` | Use the row's `event_time` column instead of commit time |

A plain `BETWEEN a AND b` is a **parse error**: `BETWEEN` must be followed by `SAMPLE n` or `EVERY n <unit>`, or be written as `ALL BETWEEN`.

A time (`t`, `a`, `b`) is one of:

- an ISO 8601 string: `'2025-12-01T10:00:00Z'`
- an integer: microseconds since the Unix epoch
- `START` (earliest history) or `NOW` (`END` is an alias)
- a relative time: `<digits> <unit> AGO`, e.g. `1 HOUR AGO`, `30 MINUTES AGO`. The number must be digits (`1 HOUR AGO`, not `an hour ago`).

Units: `MICROSECOND(S)`, `MILLISECOND(S)`, `SECOND(S)`, `MINUTE(S)`, `HOUR(S)`, `DAY(S)`, `WEEK(S)`.

`AS OF NOW` is rejected: for current data, drop the temporal clause (or use `query_table`).

## Limits

- **Bound the window.** Over HTTP a database answers one history read at a time (others wait in line) until it finishes or the server's deadline stops it (HTTP 504). A range from `START` walks from the oldest archived history: `LIMIT` ends an `ALL` read once it has that many matching rows, but a `WHERE` that matches little reads on to the server's scan budget, and `SAMPLE`/`EVERY` do all the work before `LIMIT`. Prefer an explicit start time; use `START` only when you must find the first version, with a `WHERE` on the key.
- **The column list is ignored.** Every temporal result is whole rows, led by `__system_time__` (or `__<column>__` with `FOR <column>`). Read fields by column name, never by position.
- **No aggregates.** `COUNT(*)`, `GROUP BY` and other aggregates are not computed on history: `COUNT(*)` returns the rows. Count and group on the client.
- **A result has a row cap.** When a query hits it, halve the window and query the halves.

## Point-in-Time: AS OF

Get the state of a table at a specific moment:

```sql
SELECT * FROM digital_twin WHERE twin_id = 'pump-3' AS OF '2025-12-01T10:00:00Z'
```

```sql
SELECT * FROM primitive_telemetry_double WHERE stream_name = 'room-101_temperature' AS OF 1 HOUR AGO
```

This returns exactly what the rows looked like at that timestamp. `AS OF` is a single point; it takes no `SAMPLE` or `EVERY`.

### Examples

What twins existed yesterday:

```
query_temporal({
  module: "core",
  sql: "SELECT * FROM digital_twin AS OF 1 DAY AGO"
})
```

What a sensor was reading at a specific time:

```
query_temporal({
  module: "telemetry",
  sql: "SELECT * FROM primitive_telemetry_double WHERE stream_name = 'room-101_temperature' AS OF '2025-12-14T14:30:00Z'"
})
```

## Downsampling: BETWEEN ... SAMPLE

`n` evenly spaced snapshots across a time range:

```sql
SELECT * FROM primitive_telemetry_double WHERE stream_name = 'room-101_temperature' BETWEEN '2025-12-01T00:00:00Z' AND '2025-12-31T00:00:00Z' SAMPLE 100
```

```sql
SELECT * FROM primitive_telemetry_double WHERE stream_name = 'room-101_temperature' BETWEEN 24 HOURS AGO AND NOW SAMPLE 100
```

An explicit start bounds the work; `START` (the beginning of database history) is for finding the first version, with a `WHERE` on the key. `NOW` = current time:

```sql
SELECT * FROM primitive_telemetry_double WHERE stream_name = 'room-101_temperature' BETWEEN 30 DAYS AGO AND NOW SAMPLE 100
```

Essential for charting or summarizing long periods.

## Interval Sampling: BETWEEN ... EVERY

One snapshot per fixed interval. `EVERY` is a suffix of `BETWEEN`, never a clause on its own:

```sql
SELECT * FROM primitive_telemetry_double WHERE stream_name = 'room-101_temperature' BETWEEN 24 HOURS AGO AND NOW EVERY 1 HOUR
```

```sql
SELECT * FROM primitive_telemetry_double WHERE stream_name = 'room-101_temperature' BETWEEN '2025-12-01T00:00:00Z' AND '2025-12-31T00:00:00Z' EVERY 1 DAY
```

## Every Change: ALL BETWEEN

Every recorded version in a range, paged with `LIMIT` / `OFFSET`:

```sql
SELECT * FROM primitive_telemetry_double WHERE stream_name = 'room-101_temperature' ALL BETWEEN 1 HOUR AGO AND NOW LIMIT 100
```

```sql
SELECT * FROM primitive_telemetry_double WHERE stream_name = 'room-101_temperature' ALL BETWEEN 1 HOUR AGO AND NOW LIMIT 100 OFFSET 100
```

## Event Time vs System Time

By default, temporal queries use **system time** (when the data was committed to the database). To query by **event time** (when the event actually occurred), put `FOR event_time` in front of the clause:

### System time (default)

```sql
SELECT * FROM primitive_telemetry_double WHERE stream_name = 'room-101_temperature' AS OF '2025-12-01T10:00:00Z'
```

### Event time

```sql
SELECT * FROM primitive_telemetry_double WHERE stream_name = 'room-101_temperature' FOR event_time AS OF '2025-12-01T10:00:00Z'
```

```sql
SELECT * FROM primitive_telemetry_double WHERE stream_name = 'room-101_temperature' FOR event_time BETWEEN '2025-01-01T00:00:00Z' AND '2025-12-31T00:00:00Z' SAMPLE 100
```

### When to use which

| Question | Query Type |
|----------|------------|
| "What was the state at 3pm?" | System time `AS OF` |
| "When was this data ingested?" | System time `ALL BETWEEN` |
| "What events occurred between dates?" | Event time `FOR event_time ALL BETWEEN` |
| "Show imported historical data" | Event time `FOR event_time AS OF` |

## Module Selection

Each module has its own database. `query_temporal` accepts these two:

| Module | Tables you can query |
|--------|---------------------|
| `core` | `digital_twin`, `twin_property`, `primitive_property_<type>` (property values), `twin_relationship_instance`, `dtdl_interface`, `dtdl_property`, `dtdl_relationship`, `dtdl_telemetry`, `twin_telemetry_link` |
| `telemetry` | `primitive_telemetry_<type>` (one row per stream, keyed by the unique `stream_name`, holding `value` and `event_time`), `twin_transform`, `complex_telemetry` |

Twins link to streams through core's `twin_telemetry_link` {`twin_id`, `stream_name`, `telemetry_name`}; the telemetry tables have no twin id.

**Important**: Table and column names use **snake_case** in temporal SQL (e.g., `digital_twin`, `stream_name`).

## Common Patterns

### Compare a property value over time

`twin_property` holds names only; values live in `primitive_property_<type>`, keyed by `property_id`:

```
query_temporal({
  module: "core",
  sql: "SELECT * FROM primitive_property_double WHERE twin_id = 'pump-3' AS OF '2025-12-01T00:00:00Z'"
})
```

Then compare with current:

```
query_table({ tableName: "primitive_property_double", filterField: "twinId", filterValue: "pump-3" })
```

### What was a stream an hour ago

```
list_telemetry_streams({ query: "momentum" })   // exact name + type
query_temporal({
  module: "telemetry",
  sql: "SELECT * FROM primitive_telemetry_double WHERE stream_name = '<exact name>' AS OF 1 HOUR AGO"
})
```

### Chart telemetry over a day

```
query_temporal({
  module: "telemetry",
  sql: "SELECT * FROM primitive_telemetry_double WHERE stream_name = 'room-101_temperature' BETWEEN '2025-12-14T00:00:00Z' AND '2025-12-14T23:59:59Z' SAMPLE 50"
})
```

### Find when a twin was created

```
query_temporal({
  module: "core",
  sql: "SELECT * FROM digital_twin WHERE twin_id = 'pump-3' ALL BETWEEN START AND NOW LIMIT 10"
})
```

The earliest version in the results is when the twin first appeared, unless a data-retention setting limits how far back queries reach: then it is the oldest queryable time. `AS OF` before that time fails with `history begins at <micros>`.
