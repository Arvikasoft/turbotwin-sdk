# Temporal Queries

TurboTwin supports **temporal queries** -- time-travel SQL that lets you query the state of your data at any point in the past. This is powered by SpacetimeDB's commit log, which preserves the full history of every table.

## What Are Temporal Queries?

Temporal queries let you ask questions like:

- "What was the temperature reading 2 hours ago?"
- "What properties did this twin have yesterday?"
- "Show me all telemetry between 9 AM and 5 PM last Tuesday"

Instead of only seeing the current state of your data, you can look back to any point in time.

> **Looking for real-time playback?** If you want to stream historical data through your existing subscriptions (for dashboards, animations, or testing), see [Replay](replay.md) instead.

## Who Can Query History?

There are three temporal surfaces, and which one you should use depends on your permissions -- check this **before** building an integration:

- **Curated module procedures** (`conn.procedures.telemetryWindow`, `coreTablesAsOf`, ...) are the **member surface** and the recommended way to read history from an application. Each procedure runs inside the module, checks your project role (Reader for reads, Writer for undo), and serves exactly one query shape -- no raw SQL or free-form table names cross the wire. This is what the TurboTwin webclient and MCP server use. See [Curated Procedures](#curated-procedures-the-member-surface).
- **`conn.sqlTemporal()` and raw replay** (one-off raw temporal SQL, or `conn.replay.start(...)` without a procedure, over a WebSocket connection) are **not** available on a plain member's own connection -- it is refused. They need the database **owner**, a platform-level role on the database, or a **separate** connection opened with a `temporal:read` scoped token (see below). That connection has its own identity, not yours, and reads **public tables only**. Raw replay on it needs a connection built with `withReplay()`, a subscription before the replay starts, and one replay per connection -- seek instead of starting again. **Never swap a scoped token into your main connection**: it replaces that connection's authorization, so your own identity and roles are gone from it. Prefer the curated procedures where one covers your query shape.
- **HTTP helpers** (`executeTemporalSql`, `queryTelemetryAsOf`, `queryPropertyAsOf`, `checkTemporalAvailability`) call the `/v1/database/<name>/sql` HTTP endpoint. That endpoint accepts the database **owner**, or a **scoped access token**: a short-lived bearer minted for one database and one operation. Your own SSO token is not accepted there -- passing it gets `HTTP 403` for every query on that endpoint, temporal or not. A scoped token reads **public tables**: scope `read` for live queries, `temporal:read` for history. Private tables are owner-only. In TypeScript, set `getScopedToken` on your `SdkConfig` and the helpers mint for you:

  ```typescript
  import { mintViaOrg, mintViaHttp } from '@turbotwin/sdk';

  // You have a connection to the <org>-org database:
  const config = { ...baseConfig, getScopedToken: mintViaOrg(() => orgConnection) };

  // You hold your own token but have no org connection:
  const config2 = {
    ...baseConfig,
    getScopedToken: mintViaHttp(serverUri, '<org>-org', async () => getMyToken()),
  };
  ```

  The SDK reuses a minted token until a minute before it expires, and re-mints once when a request gets `HTTP 401` or `HTTP 403`. Do not ship an integration that calls these helpers with a plain member token.

  **Treat a scoped token like a password.** Keep it in memory, mint one per connection attempt, and never persist or log it.
- **External reader** (Organization → Services → Register Service → *External reader*) is the same scoped token with a 90-day life, for a system that runs outside the platform: a Databricks job, a notebook, a BI tool. One entry per database, read-only, `temporal:read`; **Show Token** reveals it again. Deregistering it cuts it off within about a minute. Nothing renews it for you: before it expires, renew it (**Renew (same identity)**, which keeps the old copy working until its own expiry) and update the job ([Token lifetimes and renewal](../authentication.md#token-lifetimes-and-renewal)). Use it as the bearer on `/v1/database/<name>/sql` (for example through the Python SDK's `TT_TOKEN` lane).

## History Is Kept -- Deletion Is Not Redaction

Temporal history retains **every value ever written** to a table, on every database -- history is always on and cannot be turned off. It is kept as long as the database's **data-retention setting** allows; with no setting, that is the life of the database. On public tables -- twin properties and telemetry, including string and blob values -- that history is readable by **any member of the project** through the curated procedures, and by **anyone holding a `temporal:read` token** for that database. Deleting or overwriting a row only changes the *current* state; every past version, including deleted rows, stays queryable for as long as the retention setting allows.

**Never put a secret, credential, API key, or token into a twin property value or a telemetry string/blob value.** There is no way to redact it afterwards: deleting the property does not delete its history, and every project member can read that history. Retention is no redaction tool either: a value stays queryable for the whole retention window.

### When history starts later than the database

An org admin can set how many days of history a project, or the whole org, keeps, and can clear a database's history. Older history can no longer be queried, and that cannot be undone. Then:

- `START` is the oldest queryable time, not the database's creation.
- A range (`BETWEEN`, `ALL BETWEEN`, `SAMPLE`, `EVERY`) that begins before the oldest queryable time starts there: you get fewer rows, with no error. If you sum or count over a window, compare the first row's time with the start you asked for.
- `AS OF` a time before the oldest queryable time, and a window that ends before it, fail with an error that contains `history begins at <micros>` (decimal microseconds since the Unix epoch).

## Curated Procedures (The Member Surface)

Module procedures are generated onto each module connection as typed, promise-returning accessors: `conn.procedures.<name>(args)`. All timestamps below are **microseconds since the Unix epoch**, passed as `bigint`.

### Telemetry module

#### telemetryWindow

Windowed history over one primitive telemetry table: the state of the selected streams at `samples` evenly spaced instants in `[startMicros, endMicros]`.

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

Same window shape over `twin_transform` (location/orientation history). Args are `telemetryWindow` minus `streamType`; points carry `latitude`, `longitude`, `elevation`, `yaw`, `pitch`, `roll` alongside `effectiveMicros`, `streamId`, `streamName`, `eventTime`.

#### replayTelemetry / replayTransforms

Replay authorization procedures -- not called directly; they are named when starting an authorized replay session. See [Replay](replay.md).

### Core module

#### coreTablesAsOf

Point-in-time snapshot of the versioned core tables.

```typescript
const snapshot = await connections.core.procedures.coreTablesAsOf({
  atMicros: BigInt(Date.parse('2025-06-15T10:00:00Z')) * 1000n,
  set: { tag: 'Graph' },   // 'Graph' (5 graph tables) | 'Diff' (11) | 'Versioned' (all 29)
});
```

Returns one row array per table (tables outside the requested set are left empty) plus `asOfMicros`, the timestamp actually served. A future timestamp is answered with the latest available state.

#### graphCommitTimestamps

Distinct commit timestamps (µs, ascending) at which the graph-relevant tables changed within `{ startMicros, endMicros }`. Powers the graph history timeline -- only timestamps cross the wire, the rows stay server-side. A version walk cannot see delete-only commits, so append "now" client-side if the latest state must stay reachable.

#### undoBeforeState

Reads the pre-edit state for undoing a journal edit (Writer-gated). Used via the SDK's undo orchestration rather than directly -- see [Edit History & Undo](../guides/edit-history.md). For an edit whose undo brings a deleted twin back it answers the `TwinRestore` marker, and the SDK then calls `undoTwinDeletion`. `undoEdit` passes the server's reason through when it refuses.

#### undoTwinDeletion

Brings a deleted twin back whole under its own id (Writer-gated): the undo of a twin deletion, or the redo of a creation undo. The server reads the twin's rows just before the edit and recreates them in one transaction, journals one Undo entry and returns its id. Used through the SDK's undo orchestration; its refusals are listed in [Edit History & Undo](../guides/edit-history.md#undoing-an-edit).

#### editDiff

Field-level before and after values for one journal edit (Reader-gated). Powers the History panel's expandable what-changed row.

```typescript
const changes = await connections.core.procedures.editDiff({ editId: 42n });
// EditFieldChange[]: { table, label, field, before, after }, all display strings
```

It compares the edit's target rows `AS OF` one microsecond before the edit with `AS OF` the edit itself. `before` is `"(none)"` for a created row and `after` is `"(deleted)"` for a deleted one; key columns such as `twin_id` are left out. What is compared follows the edit's target kind:

| Target | Tables compared |
|--------|-----------------|
| twin | twin row, metadata, position, primitive and complex properties, relationships, telemetry links, DoF, asset, geometry and Unreal class bindings |
| model | the DTDL model tables, model DoF links, model asset and Unreal class bindings |
| surface | the project surface and its client state |
| project | project and Unreal project config, system config, cascade rules |

Like every snapshot, it can only reach back to the retention floor, and it refuses when the server clock stepped back between two edits. An older core module answers `No such procedure`; fall back to diffing two `coreTablesAsOf` snapshots there.

### Multiplayer module

#### chatHistory

Chat messages created in `{ startMicros, endMicros }`, read from temporal history and scoped to sessions the caller participates in. Optional `sender` identity filter; `limit` is capped server-side at 500 (newest messages kept).

## Raw SQL Functions

These transports accept free-form temporal SQL. They need the database owner, a platform-level role on the database, or a scoped access token -- a plain member's own token is refused (see [Who Can Query History?](#who-can-query-history)). Members without one of those use the [curated procedures](#curated-procedures-the-member-surface).

### conn.sqlTemporal (WebSocket)

Execute a temporal SQL query over a `DbConnection`. The connection must belong to the database owner or a platform-level role on the database, or be a **separate** connection opened with a `temporal:read` scoped token (see [Who Can Query History?](#who-can-query-history)).

```typescript
const result = await conn.sqlTemporal(
  "SELECT * FROM digital_twin AS OF '2025-06-15T10:00:00Z'"
);
```

Each returned row carries a `__system_time__` timestamp. Always use `sqlTemporal()` -- not `conn.sql()` -- for queries containing `AS OF`, `BETWEEN`, `SAMPLE`, `EVERY`, or `ALL`: temporal results use a different wire encoding that `conn.sql()` cannot decode.

Access rules:

- **Public tables** -- full history returned, including deleted rows, to the owner, a platform-level role, or a scoped-token connection.
- **Private tables** -- owner only.
- **Views and event tables** -- rejected.

### executeTemporalSql

Execute a raw temporal SQL query against any module via the HTTP API. Requires the database **owner** token or a **scoped access token** with the `temporal:read` scope (see [Who Can Query History?](#who-can-query-history)).

```typescript
import { executeTemporalSql, SdkConfig } from '@turbotwin/sdk';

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

Structured helper for querying a telemetry value at a specific point in time.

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

Structured helper for querying a twin property value at a specific point in time.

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

Check whether temporal queries are supported on the connected instance.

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

> **Caveat:** availability is inferred from whether the probe query errored, so an **HTTP 403** (your token is not the owner and carries no scoped grant for that database) is reported as `temporalAvailable: false` even though temporal is always available. Check `telemetryError` / `coreError` for `HTTP 403` before concluding that temporal is unavailable -- a 403 means "you lack permission", not "no temporal support".

## SQL Syntax

Temporal queries extend standard SQL with time-travel clauses. This syntax applies to the raw lanes (`conn.sqlTemporal()` and the HTTP helpers); the curated procedures express the same shapes through typed arguments.

### Point-in-Time (AS OF)

Query the state of a table at a specific moment:

```sql
SELECT * FROM digital_twin AS OF '2025-06-15T10:00:00Z'
SELECT * FROM twin_property AS OF '2025-06-15T10:00:00Z'
  WHERE twin_id = 'sensor-001'
```

### Time Range (ALL BETWEEN)

Every recorded version within a time range. A plain `BETWEEN` is a parse error: it needs `ALL` in front, or `SAMPLE` / `EVERY` after it.

```sql
SELECT * FROM primitive_telemetry_double
  ALL BETWEEN '2025-06-15T00:00:00Z' AND '2025-06-16T00:00:00Z'
  LIMIT 1000
```

### Sampling (SAMPLE / EVERY)

Reduce the number of rows returned from a time range:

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

The telemetry module supports two timestamp concepts:

| Timestamp | Source | Use Case |
|-----------|--------|----------|
| **System time** | Commit log (when the reducer was called) | Real-time, reliable data streams |
| **Event time** | `event_time` column (set by the caller) | Historical import, backfill, unreliable streams |

By default, `AS OF` and `BETWEEN` query against **system time** (when data was committed to the database). To query against **event time** (when the event actually occurred), use the `FOR event_time` clause:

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

In the curated window procedures the same choice is the `timebase` argument (`System` | `Event`); the event-time column itself is fixed by the procedure. Event-time windows share the raw `FOR event_time` caveats: they assume the `event_time` column is ordered, and disordered event times can produce misleading results.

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

Sanitizes a string value for safe interpolation into SQL string literals. Prevents SQL injection by escaping single quotes and stripping dangerous characters.

```typescript
import { sanitizeSqlString } from '@turbotwin/sdk';

const safe = sanitizeSqlString(userInput);
const query = `SELECT * FROM twin_property WHERE property_name = '${safe}'`;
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
