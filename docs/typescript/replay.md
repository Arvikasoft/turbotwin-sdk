# Replay (Real-Time Playback)

Replay streams historical data through your existing WebSocket subscriptions as if it were happening in real time. Unlike [temporal SQL queries](temporal-queries.md) which return static snapshots, replay delivers a continuous flow of insert/update/delete events at configurable speed -- ideal for visualizations, dashboards, and testing.

## When to Use Replay vs Temporal SQL

| Use Case | Approach |
|----------|----------|
| Show a chart scrolling through historical data | **Replay** |
| Get a single value at a point in time | Temporal SQL (`AS OF`) |
| Animate a map with historical GPS tracks | **Replay** |
| Compare sensor readings across two timestamps | Temporal SQL (`SAMPLE`) |
| Test your UI against real production data | **Replay** |
| Export a dataset for analysis | Temporal SQL (`BETWEEN`) |

**Rule of thumb:** If your UI already works with live data via subscriptions, replay lets you feed it historical data with zero code changes to your rendering logic.

## Authorization: Two Ways to Start

There are two ways to start a replay session, and which one you can use depends on your permissions:

- **Authorized replay** (`conn.startReplayAuthorized(...)`) is the **member surface**. The session is authorized by a module **replay grant procedure** at session start: the server invokes the named procedure as you, and the `ReplayGrant` it returns (a table plus a time window) bounds the entire session. Seeks and restarts re-invoke the procedure. The TurboTwin telemetry module ships two grant procedures: `replayTelemetry` (`primitive_telemetry_double`) and `replayTransforms` (`twin_transform`), each taking `{ fromMicros }` and requiring at least the Reader role.
- **Raw replay** (`conn.replay.start(...)` with no grant procedure) is an **admin/owner surface**: the server requires a temporal-read scope on the token (plus private-table read rights if any subscribed table is private) and fails closed otherwise. Use it for ops tooling and service tokens, not member-facing apps.

## Quick Start

```typescript
import { DbConnection } from './module_bindings';

// 1. Build a replay connection
const conn = await DbConnection.builder()
  .withUri('wss://your-instance.turbotwin.cloud')
  .withDatabaseName('myorg-myproject-telemetry')
  .withTokenProvider(() => getAuthToken())
  .withReplay()      // Enables replay mode
  .withCompression('gzip')
  .onConnect((conn) => {
    // 2. Subscribe to tables (same as live mode)
    conn.subscriptionBuilder()
      .onApplied(() => {
        // 3. Start replay after subscription is ready, authorized by the
        //    telemetry module's replayTelemetry grant procedure
        const fromMicros = Date.parse('2025-06-15T10:00:00Z') * 1000;
        conn.startReplayAuthorized(
          'replayTelemetry',
          { fromMicros: BigInt(fromMicros) },   // grant procedure args
          {
            fromMicros,
            speed: 10,        // 10x real-time
            resolution: 100,  // Full resolution
          },
        );
      })
      .subscribe('SELECT * FROM primitive_telemetry_double');

    // 4. Your existing handlers receive historical data
    conn.db.primitive_telemetry_double.onInsert((ctx, row) => {
      // ctx.replayTimestamp contains the original commit time
      console.log(row.value, ctx.replayTimestamp?.toDate());
    });
  })
  .build();
```

Data arrives through the same `onInsert`/`onUpdate`/`onDelete` callbacks you use for live data. The only difference is that each callback's `EventContext` carries a `replayTimestamp` field with the original commit time.

## Connection Setup

A replay connection is a separate WebSocket from your live connection. While a replay session runs, it receives history, not live updates. The server does not make it read-only: a reducer called on it runs like one called on a live connection, so keep writes on your live connection.

```typescript
const builder = DbConnection.builder()
  .withUri(host)
  .withDatabaseName(moduleName)
  .withTokenProvider(() => getAuthToken())
  .withReplay();   // Appends ?replay=true and uses the TurboTwin replay subprotocol
```

**Important:** `withReplay()` must be called before `build()`. You cannot switch an existing live connection to replay mode -- create a separate connection. Replay messages travel only on the `v3.bsatn.turbotwin` / `v2.bsatn.turbotwin` websocket subprotocols, which `withReplay()` negotiates; replay calls on a connection built without it reject, and a server rejects `?replay=true` on any other subprotocol. An SDK from before this change cannot replay against a current server, and vice versa.

### Wire Protocol

You do not need this to use the SDK; it is here for anyone writing a client by hand.

- **Subprotocol.** `withReplay()` offers `v3.bsatn.turbotwin` first, then `v2.bsatn.turbotwin`. The v2 variant carries one message per websocket frame; the v3 variant carries one or more consecutive messages per frame.
- **Envelope.** Every message on such a connection, in both directions, is a two-variant BSATN sum: tag `0` = `Std` (an unchanged upstream v2 `ClientMessage` / `ServerMessage`), tag `1` = `Replay` (a `ReplayClientMessage` / `ReplayServerMessage`). The tags never move. The upstream v2 message types carry no TurboTwin variant.
- **Replay rows.** Rows for the default precise mode (`StartReplay` = `StartReplayPrecise` at resolution 100, or any session with a density) arrive as `ReplayServerMessage::ReplayTimestampedUpdate`: a list of `{ table_name, inserts, deletes }`, where each row is `[i64 little-endian __system_time__ micros][BSATN row]`. The SDK strips the 8-byte prefix, applies the rows like a `TransactionUpdate`, and exposes the prefix as `ctx.replayTimestamp`. A replay frame without per-row timestamps is an ordinary upstream `TransactionUpdate` under `Std`.

## ReplayController API

Every `DbConnection` exposes a `replay` property of type `ReplayController`. On connections built without `withReplay()`, calling `start()` will error.

### Starting Replay

The member path is `startReplayAuthorized` on the connection itself -- it names a replay grant procedure, serializes its typed arguments, and starts the session under the returned grant:

```typescript
conn.startReplayAuthorized(
  'replayTelemetry',                  // grant procedure accessor name
  { fromMicros: BigInt(fromMicros) }, // the procedure's typed arguments
  {                                    // start options (same as replay.start)
    fromMicros: number,          // Start timestamp (microseconds since Unix epoch)
    speed?: number,              // Playback rate (default: 1). 0 = unpaced (as fast as possible)
    direction?: 'forward' | 'backward',  // Default: 'forward'
    resolution?: number,         // 1-100, density of commits per frame (default: 100)
  },
);
```

The raw form (admin/owner surface -- see [Authorization](#authorization-two-ways-to-start)) takes just the start options:

```typescript
conn.replay.start({
  fromMicros: number,
  speed?: number,
  direction?: 'forward' | 'backward',
  resolution?: number,
});
```

Both return a `Promise<void>` that resolves when the server acknowledges with `ReplayStarted`. At least one active subscription is required before starting.

**Converting timestamps:**

```typescript
// From ISO string
const fromMicros = Date.parse('2025-06-15T10:00:00Z') * 1000;

// From Date object
const fromMicros = someDate.getTime() * 1000;

// Relative (30 minutes ago)
const fromMicros = (Date.now() - 30 * 60 * 1000) * 1000;
```

### Speed Control

```typescript
// Change speed without reconnecting
await conn.replay.setSpeed(50);    // 50x real-time
await conn.replay.setSpeed(0);     // Unpaced (maximum throughput)
await conn.replay.setSpeed(0.5);   // Half speed
```

### Pause and Resume

```typescript
await conn.replay.pause();
// ... user inspects data ...
await conn.replay.resume();
```

### Seeking

```typescript
// Jump to absolute timestamp
await conn.replay.seek(Date.parse('2025-06-15T12:00:00Z') * 1000);

// Jump relative to current position
await conn.replay.seekBy(60_000);   // +60 seconds
await conn.replay.seekBy(-30_000);  // -30 seconds
```

After a seek, the server clears the subscription cache and replays from the new position. Your `onInsert`/`onUpdate` callbacks will fire with the new data.

### Direction

```typescript
await conn.replay.setDirection('backward');  // Reverse playback
await conn.replay.setDirection('forward');   // Normal playback
await conn.replay.reverse();                 // Toggle direction
```

### Resolution (Density)

Controls how many commits are included per replay frame. Lower values skip commits for faster traversal over large time ranges.

```typescript
await conn.replay.setDensity(10);   // ~10% of commits (fast overview)
await conn.replay.setDensity(100);  // Every commit (full detail)
```

### Properties

| Property | Type | Description |
|----------|------|-------------|
| `status` | `'idle' \| 'connecting' \| 'replaying' \| 'paused' \| 'ended' \| 'error'` | Current replay state |
| `speed` | `number` | Current playback speed |
| `direction` | `'forward' \| 'backward'` | Current direction |
| `replayTimeMicros` | `number \| null` | Current replay cursor position (microseconds) |
| `isAtLiveTail` | `boolean` | `true` when replay has caught up to live data |
| `resolution` | `number` | Current resolution (1-100) |

## Events

Subscribe to replay lifecycle events:

```typescript
conn.replay.on('started', ({ fromMicros, speed, direction }) => {
  console.log('Replay started at', new Date(fromMicros / 1000));
});

conn.replay.on('speedChanged', (speed) => {
  console.log('Speed is now', speed, 'x');
});

conn.replay.on('paused', () => { /* Update UI */ });
conn.replay.on('resumed', () => { /* Update UI */ });

conn.replay.on('seeked', (toMicros) => {
  console.log('Jumped to', new Date(toMicros / 1000));
});

conn.replay.on('caughtUp', (replayTimeMicros) => {
  console.log('Caught up to live data');
});

conn.replay.on('endOfHistory', (replayTimeMicros) => {
  console.log('Reached the beginning of recorded history');
});

conn.replay.on('error', (error) => {
  console.error('Replay error:', error.message);
});

conn.replay.on('ended', ({ reason, error? }) => {
  // reason: 'endOfHistory' | 'error'
});
```

All `on()` calls return a disposer function:

```typescript
const dispose = conn.replay.on('speedChanged', handler);
// Later:
dispose();  // Removes the listener
```

## Per-Row Timestamps

In replay mode, every row delivered to your callbacks carries the original commit timestamp. Access it via `ctx.replayTimestamp`:

```typescript
conn.db.myTable.onInsert((ctx, row) => {
  if (ctx.replayTimestamp) {
    const originalTime = ctx.replayTimestamp.toDate();
    console.log('This row was committed at:', originalTime);
  }
});
```

This is the actual server-side commit time, not a wall-clock estimate. Use it for accurate timeline positioning in charts and visualizations.

## React Integration

For React applications, the SDK provides a `useReplayConnection` hook that manages the replay connection lifecycle, data buffering, and React state:

```typescript
import { useReplayConnection } from './hooks/useReplayConnection';

function ReplayChart({ host, dbName }) {
  const {
    status,
    direction,
    dataRef,           // MutableRef to sliding-window data buffer
    getCurrentReplayMs,
    startReplay,
    pauseReplay,
    resumeReplay,
    setReplaySpeed,
    setReplayDirection,
    setDensity,
    seek,
    seekBy,
    stopReplay,
    error,
    replayTimeMicros,
    isAtLiveTail,
    currentSpeed,
    currentDensity,
  } = useReplayConnection({ host, dbName, timeWindowMs: 30_000 });

  const handleStart = () => {
    const fromMicros = Date.parse('2025-06-15T10:00:00Z') * 1000;
    startReplay(fromMicros, 10);  // 10x speed
  };

  // dataRef.current is an array of historical readings
  // Updated imperatively (no React re-renders for data updates)
  // Read from your own rAF loop for chart rendering
}
```

**Key design decisions in the hook:**

- **No React state for data updates** -- `dataRef` is a mutable ref updated imperatively. This avoids re-rendering on every incoming row (~hundreds per second at high speeds).
- **Sliding window** -- Old entries are pruned automatically based on `timeWindowMs`.
- **Drift correction** -- The display clock re-anchors from server timestamps every 200ms to prevent wall-clock drift at high replay speeds.
- **Gate on ReplayStarted** -- Rows from the initial `SubscribeApplied` are dropped until `ReplayStarted` fires, preventing live-state bleed into the replay chart.

## Performance Tips

| Scenario | Recommendation |
|----------|---------------|
| Browsing large time ranges quickly | Use `resolution: 10-30` to skip commits |
| Detailed inspection of a short period | Use `resolution: 100` (default) |
| Maximum throughput (data export) | Use `speed: 0` (unpaced) |
| Smooth chart scrolling | Use `speed: 1-100`, read `replayTimeMicros` for X-axis |
| Reducing bandwidth | `withCompression('gzip')` is on by default |

**Throughput benchmarks** (62 Hz data source):

| Speed | Effective Rate |
|-------|---------------|
| 1x | 62 rows/sec (real-time) |
| 100x | ~6,200 rows/sec |
| 1000x | ~62,000 rows/sec |
| Unpaced (0) | ~7,500x (~465,000 rows/sec) |

## Complete Example: Replay Dashboard

```typescript
import { DbConnection } from './module_bindings';

let replayConn: DbConnection | null = null;

async function startReplayDashboard(
  host: string,
  dbName: string,
  token: string,
  fromTime: Date,
  speed: number
) {
  // Clean up previous replay
  if (replayConn) {
    replayConn.disconnect();
  }

  replayConn = await DbConnection.builder()
    .withUri(host)
    .withDatabaseName(dbName)
    .withTokenProvider(() => getAuthToken())
    .withReplay()
    .withCompression('gzip')
    .onConnect((conn) => {
      // Wire up data handlers
      conn.db.primitive_telemetry_double.onInsert((ctx, row) => {
        updateChart(row, ctx.replayTimestamp?.toDate());
      });

      // Wire up replay events
      conn.replay.on('started', () => showStatus('Playing'));
      conn.replay.on('paused', () => showStatus('Paused'));
      conn.replay.on('caughtUp', () => showStatus('Live'));
      conn.replay.on('endOfHistory', () => showStatus('End of history'));
      conn.replay.on('error', (err) => showStatus(`Error: ${err.message}`));

      // Subscribe then start (authorized by the replayTelemetry grant)
      conn.subscriptionBuilder()
        .onApplied(() => {
          const fromMicros = fromTime.getTime() * 1000;
          conn.startReplayAuthorized(
            'replayTelemetry',
            { fromMicros: BigInt(fromMicros) },
            { fromMicros, speed },
          );
        })
        .subscribe('SELECT * FROM primitive_telemetry_double');
    })
    .build();
}

// UI controls -- no reconnection needed
document.getElementById('pauseBtn').onclick = () => replayConn?.replay.pause();
document.getElementById('resumeBtn').onclick = () => replayConn?.replay.resume();
document.getElementById('speedSlider').oninput = (e) => {
  replayConn?.replay.setSpeed(parseFloat(e.target.value));
};
```
