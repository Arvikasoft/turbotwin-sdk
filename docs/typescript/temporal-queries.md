# Temporal Queries

Read a sensor value from two hours ago, reconstruct yesterday's twin graph or compare readings across a shift. For a live animation of past changes, use [Replay](replay.md).

## What Are Temporal Queries?

A temporal query reads earlier versions of a table from the database's commit log. Choose the shape that answers your question.

| Question | Project member | Raw SQL |
|---|---|---|
| What did the graph look like at noon? | [`coreTablesAsOf`](#coretablesasof) | `AS OF` |
| How did a reading change over a shift? | [`telemetryWindow`](#telemetrywindow) with `samples: 0` | `ALL BETWEEN` |
| What values should I plot on a 100-point chart? | `telemetryWindow` with `samples: 100` | `BETWEEN … SAMPLE 100` |

## Who Can Query History?

Start with the [typed procedures](#curated-procedures-the-member-surface) for an app signed in as a project member. Each procedure checks the caller's role and accepts a fixed set of arguments. Reads generally require Reader access and undo requires Writer access.

For a custom query, choose a connection that has permission to run it.

| Method | Required access |
|---|---|
| `conn.sqlTemporal()` over WebSocket | Database owner, a platform-level role on the database or a separate connection with `temporal:read` |
| HTTP SQL helpers | Database owner or a scoped token for that database. Use `read` for current data and `temporal:read` for history. A regular SSO token returns HTTP 403. |
| Raw replay | Temporal read access on a [replay connection](replay.md#connection-setup) with an active subscription. Run one replay per connection and seek to change position. |

**Keep your main connection on the user's token.** A scoped token has its own identity and reads only public tables. Putting it on the main connection replaces the user's identity and permissions. Keep short-lived tokens in memory, request a fresh token for each new connection and never log them.

### Configure HTTP queries

Set `getScopedToken` on your `SdkConfig` to let the SDK request tokens. Choose the first option if you already have an Org connection, or the second if you only have the user's token.

```typescript
import { mintViaOrg, mintViaHttp } from '@turbotwin/sdk';

const config = { ...baseConfig, getScopedToken: mintViaOrg(() => orgConnection) };
const config2 = {
  ...baseConfig,
  getScopedToken: mintViaHttp(serverUri, 'acme-org', async () => getMyToken()),
};
```

The HTTP helpers reuse a token until one minute before expiry. On HTTP 401 or 403 they request a new token once.

### Connect an external reader

For a notebook, BI tool or external job, select **Organization → Services → Register Service → External reader**. Register one per database. Use **Show Token** to retrieve its read-only `temporal:read` token for `/v1/database/<name>/sql` or the [Python SDK](../python/getting-started.md) environment variable `TT_TOKEN`.

The token lasts 90 days. Before expiry, select **Renew (same identity)** and update the job. The previous token works until it expires. Deregistering the reader cuts off access within about a minute. See [Token lifetimes and renewal](../authentication.md#token-lifetimes-and-renewal).

## History Is Kept -- Deletion Is Not Redaction

**Never store secrets, credentials, API keys or tokens in twin properties or telemetry**, including strings and blobs. Overwriting or deleting a value leaves earlier versions readable for the entire retention period. Project members can read public data through the procedures, and anyone holding a `temporal:read` token can read public table history for that database.

History recording is always on. With no retention limit, history lasts for the life of the database.

### When history starts later than the database

An Org Admin can set a project or organization retention period, or clear a database's history. Losing older history is irreversible. Check the available window before calculating totals or comparing intervals.

- `START` is the oldest queryable time, not the database's creation.
- A range (`BETWEEN`, `ALL BETWEEN`, `SAMPLE`, `EVERY`) that begins before the oldest queryable time starts there: you get fewer rows, with no error. If you sum or count over a window, compare the first row's time with the start you asked for.
- `AS OF` a time before the oldest queryable time, and a window that ends before it, fail with an error that contains `history begins at <micros>` (decimal microseconds since the Unix epoch).

## Curated Procedures (The Member Surface)

Call `conn.procedures.<name>(args)` on the relevant module and await the result. Pass timestamps as `bigint` values in **microseconds since the Unix epoch**. Replace the sample dates with times inside your retention window.

### Telemetry module

#### telemetryWindow

Read a day of temperature measurements at 100 evenly spaced points. Set `samples` to zero to see every change in the interval.

```typescript
const points = await connections.telemetry.procedures.telemetryWindow({
  streamType: { tag: 'Double' },   // one of the 19 primitive telemetry types
  streamIds: [],                   // filter by stream id...
  streamNames: ['temperature'],    // ...or by name; both empty = all streams
  startMicros: BigInt(Date.parse('2025-06-15T00:00:00Z')) * 1000n,
  endMicros: BigInt(Date.parse('2025-06-16T00:00:00Z')) * 1000n,
  samples: 100,                    // 0 = every change in the window (ALL)
  timebase: { tag: 'System' },     // or { tag: 'Event' }
});
```

| Field | Description |
|-------|-------------|
| `streamType` | Tagged enum naming the primitive telemetry table to read (`Complex`/`Location` are rejected -- location history is served by `transformWindow`) |
| `streamIds` / `streamNames` | Stream filters; both empty selects all streams |
| `startMicros` / `endMicros` | Window bounds (µs since epoch) |
| `samples` | `0` = every discrete version change in the window (the `ALL` shape); otherwise the state at that many evenly spaced instants, capped server-side at 500 |
| `timebase` | `System` windows over commit time; `Event` windows over the module's `event_time` column (the column is fixed by the procedure, never caller-supplied) |

Each returned `TelemetryWindowPoint` carries `effectiveMicros` (the timestamp the row resolved at, on the requested timebase), `streamId`, `streamName`, `eventTime`, and a tagged `value`.

#### transformWindow

To plot a route or inspect orientation, call `transformWindow` with the same arguments except `streamType`. It reads `twin_transform` and returns latitude, longitude, elevation, yaw, pitch and roll alongside `effectiveMicros`, `streamId`, `streamName` and `eventTime`.

#### replayTelemetryValues / replayTelemetry / replayTransforms

Pass the procedure name to `startReplayAuthorized` when you [start replay](replay.md). The server calls it for you. `replayTelemetryValues` grants the table of any one primitive stream type, `replayTelemetry` is its shorthand for doubles, and `replayTransforms` grants `twin_transform`.

### Core module

#### coreTablesAsOf

Rebuild the graph at one instant. Use `set` to select the group of Core tables.

```typescript
const snapshot = await connections.core.procedures.coreTablesAsOf({
  atMicros: BigInt(Date.parse('2025-06-15T10:00:00Z')) * 1000n,
  set: { tag: 'Graph' },   // 'Graph' (5 graph tables) | 'Diff' (11) | 'Versioned' (all 29)
});
```

The result contains one array per table. Unrequested arrays stay empty. Check `asOfMicros` for the time served, especially when you request a future time and receive the latest available state.

#### graphCommitTimestamps

Build a timeline with distinct commit times for graph changes between `startMicros` and `endMicros`. The result contains only timestamps in ascending order. Commits that only delete rows can be missing. Add the current time to the timeline so users can always reach the latest state.

#### undoBeforeState

The SDK reads the rows from before a journal edit when a Writer requests [undo](../guides/edit-history.md). A `TwinRestore` response tells it to call `undoTwinDeletion`. If the server refuses an undo, `undoEdit` returns the reason.

#### undoTwinDeletion

When a Writer undoes a deletion or redoes a creation, the server restores the original twin ID and its rows in one transaction. It records one Undo entry and returns the entry's ID. See [Undoing an edit](../guides/edit-history.md#undoing-an-edit) for cases where restoration can fail.

#### editDiff

With Reader access, inspect the fields that changed in a journal entry. This is the comparison you see when you expand an edit in History.

```typescript
const changes = await connections.core.procedures.editDiff({ editId: 42n });
// EditFieldChange[]: { table, label, field, before, after }, all display strings
```

The procedure compares rows one microsecond before the edit with their state at the edit. Created rows show `"(none)"` in `before` and deleted rows show `"(deleted)"` in `after`. The result omits keys such as `twin_id`.

| Target | Tables compared |
|--------|-----------------|
| twin | twin row, metadata, position, primitive and complex properties, relationships, telemetry links, DoF, asset, geometry and Unreal class bindings |
| model | the DTDL model tables, model DoF links, model asset and Unreal class bindings |
| surface | the project surface and its client state |
| project | project and Unreal project config, system config, cascade rules |

Both snapshots must still be available. The comparison also fails if the server clock moved backward between edits. If an older Core module returns `No such procedure`, compare two `coreTablesAsOf` snapshots in your app.

### Multiplayer module

#### chatHistory

Read messages created between `startMicros` and `endMicros` in sessions you participate in. Use `sender` to filter by identity. The server keeps the newest messages up to `limit`, capped at 500.

## Raw SQL Functions

Check [access requirements](#who-can-query-history) before sending custom SQL. Project members can use the typed procedures above with their existing connection.

### conn.sqlTemporal (WebSocket)

For a WebSocket query, use a connection with temporal read access. Open a separate connection if you need a scoped token.

```typescript
const result = await conn.sqlTemporal(
  "SELECT * FROM digital_twin AS OF '2025-06-15T10:00:00Z'"
);
```

Each row includes a `__system_time__` timestamp by default. Use `sqlTemporal()` for `AS OF`, `BETWEEN`, `SAMPLE`, `EVERY` and `ALL`. The regular `conn.sql()` method can't decode historical results.

- **Public tables** -- full history returned, including deleted rows, to the owner, a platform-level role, or a scoped-token connection.
- **Private tables** -- owner only.
- **Views and event tables** -- rejected.

### executeTemporalSql

Send SQL to a module over HTTP with a database owner token or [`temporal:read` access](#configure-http-queries).

```typescript
import { executeTemporalSql } from '@turbotwin/sdk';

const result = await executeTemporalSql(
  config,
  'myorg-myproject-telemetry',
  "SELECT * FROM primitive_telemetry_double AS OF '2025-06-15T10:00:00Z'"
);

if (result.error) {
  console.error('Query failed:', result.error);
} else {
  console.log(`Got ${result.rows.length} rows`);
}
```

**Parameters:**

| Parameter | Type | Description |
|-----------|------|-------------|
| `config` | `SdkConfig` | SDK configuration (provides URI and auth token) |
| `moduleName` | `string` | Database name to query |
| `query` | `string` | Temporal SQL query string |

**Returns:** `{ rows: unknown[]; error?: string }`

The function converts `ws://` and `wss://` URIs to `http://`/`https://` automatically for the HTTP SQL endpoint.

### queryTelemetryAsOf

Look up a telemetry reading by stream name or ID.

```typescript
import { queryTelemetryAsOf } from '@turbotwin/sdk';

const result = await queryTelemetryAsOf(config, {
  streamName: 'temperature',
  streamType: 'Double',
  timeAgo: '30 minutes ago',
});

if (result.found) {
  console.log('Value at that time:', result.data);
  console.log('SQL used:', result.query);
}
```

**Options:**

| Field | Type | Description |
|-------|------|-------------|
| `streamName` | `string?` | Stream name to filter by |
| `streamId` | `string?` | Stream ID to filter by (alternative to streamName) |
| `streamType` | `string` | Telemetry type (e.g., `Double`, `Float`, `Integer`, `String`, `Bool`) |
| `timeAgo` | `string` | Time specification -- either relative (`"1 hour ago"`) or ISO 8601 timestamp |

**Returns:**

```typescript
{
  query: string;       // The SQL query that was executed
  timestamp: string;   // Resolved ISO timestamp
  found: boolean;      // Whether data was found
  rowCount?: number;   // Number of matching rows
  data?: unknown;      // The result data (single row or array)
  error?: string;      // Error message if query failed
}
```

### queryPropertyAsOf

Look up a property by twin ID, property name and time.

```typescript
import { queryPropertyAsOf } from '@turbotwin/sdk';

const result = await queryPropertyAsOf(config, {
  twinId: 'sensor-001',
  propertyName: 'location',
  timeAgo: '2025-06-15T10:00:00Z',
});

if (result.found) {
  console.log('Property value at that time:', result.data);
}
```

**Options:**

| Field | Type | Description |
|-------|------|-------------|
| `twinId` | `string` | The twin ID to query |
| `propertyName` | `string` | The property name to look up |
| `timeAgo` | `string` | Time specification (relative or ISO 8601) |

**Returns:** Same shape as `queryTelemetryAsOf` (without `rowCount`).

### checkTemporalAvailability

Test whether your current credentials can read Core and Telemetry history.

```typescript
import { checkTemporalAvailability } from '@turbotwin/sdk';

const availability = await checkTemporalAvailability(config);

console.log('Telemetry temporal:', availability.temporalAvailable.telemetry);
console.log('Core temporal:', availability.temporalAvailable.core);
```

**Returns:**

```typescript
{
  temporalAvailable: {
    telemetry: boolean;  // true if telemetry module supports AS OF
    core: boolean;       // true if core module supports AS OF
  };
  telemetryError?: string;
  coreError?: string;
}
```

> A failed probe sets the affected module's flag to `false`. Check `telemetryError` or `coreError` for HTTP 403 first. If you see it, check your token's scope and database.

## SQL Syntax

Use these clauses with `conn.sqlTemporal()` or the HTTP helpers. Typed procedures take the equivalent values as arguments.

### Point-in-Time (AS OF)

Read the table as it stood at a particular time.

```sql
SELECT * FROM digital_twin AS OF '2025-06-15T10:00:00Z'
SELECT * FROM twin_property AS OF '2025-06-15T10:00:00Z'
  WHERE twin_id = 'sensor-001'
```

### Time Range (ALL BETWEEN)

Read every recorded version in a range with `ALL BETWEEN`. A bare `BETWEEN` fails unless you add `SAMPLE` or `EVERY`.

```sql
SELECT * FROM primitive_telemetry_double
  ALL BETWEEN '2025-06-15T00:00:00Z' AND '2025-06-16T00:00:00Z'
  LIMIT 1000
```

### Sampling (SAMPLE / EVERY)

Choose a number of samples or a fixed interval.

```sql
-- Return approximately 50 evenly-spaced samples
SELECT * FROM primitive_telemetry_double
  BETWEEN '2025-06-15T00:00:00Z' AND '2025-06-16T00:00:00Z'
  SAMPLE 50

-- Sample at fixed intervals
SELECT * FROM primitive_telemetry_double
  BETWEEN 7 DAYS AGO AND NOW
  EVERY 1 HOUR
```

### Limits

- **Bound the window.** A database answers one history read over HTTP at a time, until it finishes or the server's deadline stops it (HTTP 504). A range from `START` walks from the oldest history; `LIMIT` ends an `ALL BETWEEN` read once filled, but not a sparse `WHERE` or `SAMPLE`/`EVERY`: prefer an explicit start time.
- **The column list is ignored.** Results are whole rows led by `__system_time__` (or `__<column>__` with `FOR <column>`); read fields by column name, never by position.
- **No aggregates on history.** `COUNT(*)` returns the rows instead of a count, and there is no `GROUP BY`: count and group on the client.
- **A result has a row cap.** When a query hits it, split the window in half and query each half.

### Event Time vs System Time

A sensor may measure a value minutes before the database receives it. Decide which timestamp matters to your question.

| Timestamp | Source | Use Case |
|-----------|--------|----------|
| **System time** | Commit log (when the reducer was called) | Real-time, reliable data streams |
| **Event time** | `event_time` column (set by the caller) | Historical import, backfill, unreliable streams |

Queries use commit time by default. Add `FOR event_time` to use the caller-supplied measurement time.

```sql
-- System time (when data was ingested)
SELECT * FROM primitive_telemetry_double AS OF '2025-06-15T10:00:00Z'

-- Event time (when the event actually happened)
SELECT * FROM primitive_telemetry_double
  FOR event_time AS OF '2025-06-15T10:00:00Z'

-- Event time range query
SELECT * FROM primitive_telemetry_double
  FOR event_time BETWEEN '2025-01-01T00:00:00Z' AND '2025-12-31T23:59:59Z'
  SAMPLE 100
```

**When to use which:**

| Scenario | Approach |
|----------|----------|
| Real-time sensors, reliable network | System time (default `AS OF`) |
| Historical data import | Event time (`FOR event_time AS OF`) |
| Buffered or delayed data | Event time with source timestamp |
| "When was this ingested?" | System time |
| "When did this actually happen?" | Event time |

For typed window procedures, set `timebase` to `{ tag: 'System' }` or `{ tag: 'Event' }`. Both event-time methods assume that `event_time` values arrive in order. Out-of-order values can give misleading results.

## Utility Functions

### parseRelativeTime

Converts relative time strings to ISO 8601 timestamps.

```typescript
import { parseRelativeTime } from '@turbotwin/sdk';

parseRelativeTime('24 hours ago');   // '2025-06-14T10:00:00.000Z'
parseRelativeTime('10 minutes ago'); // '2025-06-15T09:50:00.000Z'
parseRelativeTime('2 weeks ago');    // '2025-06-01T10:00:00.000Z'
```

Supported units: `second`, `minute`, `hour`, `day`, `week` (with optional plural `s`).

If the input is already an ISO timestamp, it is returned as-is.

### sanitizeSqlString

For a SQL string literal, this helper doubles single quotes and removes backslashes and NUL bytes. Keep table names, column names and the query structure under your control.

```typescript
import { sanitizeSqlString } from '@turbotwin/sdk';

const safe = sanitizeSqlString(userInput);
const query = `SELECT * FROM twin_property WHERE name = '${safe}'`;
```

### validateTimestamp

Validates that a string is a safe ISO 8601 timestamp for SQL interpolation.

```typescript
import { validateTimestamp } from '@turbotwin/sdk';

validateTimestamp('2025-06-15T10:00:00Z');      // returns the string
validateTimestamp('not-a-timestamp');            // throws Error
```

### validateNumericId

Validates that a string contains only digits (safe for numeric ID interpolation).

```typescript
import { validateNumericId } from '@turbotwin/sdk';

validateNumericId('42');      // returns '42'
validateNumericId('abc');     // throws Error
```

## Telemetry Table Map

The `TELEMETRY_TABLE_MAP` constant maps telemetry type names to their snake_case table names:

```typescript
import { TELEMETRY_TABLE_MAP } from '@turbotwin/sdk';

TELEMETRY_TABLE_MAP['Double'];   // 'primitive_telemetry_double'
TELEMETRY_TABLE_MAP['Float'];    // 'primitive_telemetry_float'
TELEMETRY_TABLE_MAP['Integer'];  // 'primitive_telemetry_integer'
TELEMETRY_TABLE_MAP['Long'];     // 'primitive_telemetry_long'
TELEMETRY_TABLE_MAP['Short'];    // 'primitive_telemetry_short'
TELEMETRY_TABLE_MAP['Byte'];     // 'primitive_telemetry_byte'
TELEMETRY_TABLE_MAP['String'];   // 'primitive_telemetry_string'
TELEMETRY_TABLE_MAP['Bool'];     // 'primitive_telemetry_bool'
```

> **Note:** The telemetry module supports 19 primitive types in total. The `TELEMETRY_TABLE_MAP` includes the most commonly queried types. Additional types (such as `UShort`, `UInteger`, `ULong`, `SByte`, `Decimal`, `Duration`, `DateTime`, `Date`, `Time`, `Uuid`, `Bytes`) are available in the database using the `primitive_telemetry_{type}` naming pattern.
