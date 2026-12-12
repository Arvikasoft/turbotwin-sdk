# Replay (Real-Time Playback)

Play back a recorded sensor feed on a chart or retrace a vehicle’s route on a map. Open a separate connection for replay and feed historical rows into the same callbacks you use for live data.

## When to Use Replay vs Temporal SQL

| Use Case | Approach |
|----------|----------|
| Show a chart scrolling through historical data | **Replay** |
| Get a single value at a point in time | Temporal SQL (`AS OF`) |
| Animate a map with historical GPS tracks | **Replay** |
| Compare sensor readings across two timestamps | Temporal SQL (`SAMPLE`) |
| Test your UI against real production data | **Replay** |
| Export a dataset for analysis | Temporal SQL (`ALL BETWEEN`) |

Choose [temporal queries](temporal-queries.md) for a snapshot or a report. Use replay when you want to watch changes unfold.

## Authorization: Two Ways to Start

For a project member, call `conn.startReplayAuthorized()`. The server runs a grant procedure as that person. It limits the session to a table and a time window and checks the grant again on seeks and restarts.

| To replay | Grant procedure | Subscribe to |
|---|---|---|
| Readings of one primitive stream type | `replayTelemetryValues` | That type's table: `{ tag: 'Bool' }` grants `primitive_telemetry_bool`, and so on for all 19 primitive types |
| Double-precision readings (shorthand) | `replayTelemetry` | `primitive_telemetry_double` |
| Positions and orientations | `replayTransforms` | `twin_transform` |

`replayTelemetryValues` takes `{ streamType, fromMicros }` and refuses `Complex` and `Location`. The other two take `{ fromMicros }`. All three require at least the Reader role. A grant covers one table, so a session replays one stream type: subscribe to that type's table before you start.

Raw replay (`conn.replay.start()`) is for administrative tools with temporal read access. Private tables also require permission to read them.

## Quick Start

Choose a time when the project recorded double-precision telemetry. Replace the server URL and database name, and provide `getAuthToken()` to return the current access token. Register your handlers first, then start playback after the subscription applies.

```typescript
import { TelemetryDbConnection as DbConnection } from '@turbotwin/sdk';

const conn = DbConnection.builder()
  .withUri('wss://your-instance.turbotwin.cloud')
  .withDatabaseName('myorg-myproject-telemetry')
  .withToken(getAuthToken())
  .withTokenProvider(() => getAuthToken())
  .withReplay()
  .withCompression('gzip')
  .onConnect(conn => {
    const readings = conn.db.primitiveTelemetryDouble;
    readings.onInsert((ctx, row) => {
      if (ctx.replayTimestamp) console.log(ctx.replayTimestamp.toDate(), row.value);
    });
    readings.onUpdate((ctx, previous, row) => {
      if (ctx.replayTimestamp) console.log(ctx.replayTimestamp.toDate(), row.value);
    });
    conn.subscriptionBuilder()
      .onApplied(() => {
        const fromMicros = Date.parse('2025-06-15T10:00:00Z') * 1000;
        conn.startReplayAuthorized(
          'replayTelemetry',
          { fromMicros: BigInt(fromMicros) },
          { fromMicros, speed: 10, resolution: 100 },
        ).catch(console.error);
      })
      .subscribe('SELECT * FROM primitive_telemetry_double');
  })
  .build();
```

You should see recorded times and values at ten times normal speed. The timestamp check skips initial subscription rows without a historical timestamp. Call `conn.disconnect()` when you're done.

## Connection Setup

Call `withReplay()` before `build()`. You can't switch an open live connection into replay mode.

**Replay connections can still write.** A reducer called here changes the live database. Keep edits on your live connection and disable write controls while users inspect history.

```typescript
const builder = DbConnection.builder()
  .withUri(host)
  .withDatabaseName(moduleName)
  .withToken(getAuthToken())
  .withTokenProvider(() => getAuthToken())
  .withReplay();   // Appends ?replay=true and uses the TurboTwin replay subprotocol
```

Replay commands fail on ordinary connections. The server also rejects `?replay=true` unless the SDK negotiates a TurboTwin replay subprotocol. Use compatible server and SDK releases.

### Wire Protocol

The SDK handles the following details. You'll need them if you're implementing a client.

- **Subprotocol.** `withReplay()` offers `v3.bsatn.turbotwin` first, then `v2.bsatn.turbotwin`. The v2 variant carries one message per websocket frame; the v3 variant carries one or more consecutive messages per frame.
- **Envelope.** Every message on such a connection, in both directions, is a two-variant BSATN sum: tag `0` = `Std` (an unchanged upstream v2 `ClientMessage` / `ServerMessage`), tag `1` = `Replay` (a `ReplayClientMessage` / `ReplayServerMessage`). The tags never move. The upstream v2 message types carry no TurboTwin variant.
- **Replay rows.** Rows for the default precise mode (`StartReplay` = `StartReplayPrecise` at resolution 100, or any session with a density) arrive as `ReplayServerMessage::ReplayTimestampedUpdate`: a list of `{ table_name, inserts, deletes }`, where each row is `[i64 little-endian __system_time__ micros][BSATN row]`. The SDK strips the 8-byte prefix, applies the rows like a `TransactionUpdate`, and exposes the prefix as `ctx.replayTimestamp`. A replay frame without per-row timestamps is an ordinary upstream `TransactionUpdate` under `Std`.

## ReplayController API

Control playback with `conn.replay` after starting a session. Each replay connection needs at least one active subscription.

### Starting Replay

Use the same start time for the grant and playback options. The procedure takes a `bigint`, while the options take a `number`. Both use microseconds since the Unix epoch.

```typescript
const fromMicros = (Date.now() - 30 * 60 * 1000) * 1000;
await conn.startReplayAuthorized(
  'replayTelemetry',
  { fromMicros: BigInt(fromMicros) },
  { fromMicros, speed: 10 },
);
```

For [raw replay](#authorization-two-ways-to-start), pass only the options.

```typescript
await conn.replay.start({ fromMicros, speed: 10 });
```

Both promises resolve when the server acknowledges `ReplayStarted`. To move within the same session, [seek](#seeking) to a new time.

| Option | Meaning | Default |
|---|---|---|
| `fromMicros` | Start time. Use `date.getTime() * 1000` or `Date.parse(isoString) * 1000`. | Required |
| `speed` | Playback rate. Zero runs as fast as possible. | `1` |
| `direction` | `'forward'` or `'backward'` | `'forward'` |
| `resolution` | Percentage of commits to include (1–100) | `100` |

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

Use microseconds for an absolute position and milliseconds for a relative jump.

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

Listen for playback changes to update your controls and show errors.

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

conn.replay.on('ended', ({ reason, error }) => {
  // reason: 'endOfHistory' | 'error'
});
```

Each `on()` call returns a function you can use to remove that listener.

```typescript
const dispose = conn.replay.on('speedChanged', handler);
// Later:
dispose();  // Removes the listener
```

## Per-Row Timestamps

Use `ctx.replayTimestamp` for chart positions when the server sends per-row commit times. Check for the timestamp before plotting.

```typescript
conn.db.primitiveTelemetryDouble.onInsert((ctx, row) => {
  if (ctx.replayTimestamp) {
    const originalTime = ctx.replayTimestamp.toDate();
    console.log('This row was committed at:', originalTime);
  }
});
```

The timestamp records the database commit. Use event-time queries if you need the [time of measurement](temporal-queries.md#event-time-vs-system-time).

## React Integration

Store the replay connection outside the render loop. Subscribe to status changes in an effect and remove each listener when the component unmounts or the connection changes.

```tsx
import { useEffect, useState } from 'react';
import type { TelemetryDbConnection } from '@turbotwin/sdk';

function PlaybackStatus({ conn }: { conn: TelemetryDbConnection }) {
  const [speed, setSpeed] = useState(conn.replay.speed);
  useEffect(() => {
    setSpeed(conn.replay.speed);
    return conn.replay.on('speedChanged', setSpeed);
  }, [conn]);
  return <span>{speed === 0 ? 'Unpaced' : `${speed}×`}</span>;
}
```

For fast streams, keep the latest readings in a bounded `useRef` buffer and draw once per animation frame. Start filling the buffer when playback starts. Clear it on seek and use server timestamps to keep the display clock aligned.

## Performance Tips

| Scenario | Recommendation |
|----------|---------------|
| Browsing large time ranges quickly | Use `resolution: 10-30` to skip commits |
| Detailed inspection of a short period | Use `resolution: 100` (default) |
| Maximum throughput (data export) | Use `speed: 0` (unpaced) |
| Smooth chart scrolling | Use `speed: 1-100`, read `replayTimeMicros` for X-axis |
| Reducing bandwidth | `withCompression('gzip')` is on by default |

**Example throughput with a 62 Hz source**

Use these measurements as a guide. Your throughput depends on row size, the connection and the client.

| Speed | Effective Rate |
|-------|---------------|
| 1x | 62 rows/sec (real-time) |
| 100x | ~6,200 rows/sec |
| 1000x | ~62,000 rows/sec |
| Unpaced (0) | ~7,500x (~465,000 rows/sec) |

## Complete Example: Replay Dashboard

Pass the current token provider to `startReplayDashboard`. Replace `updateChart` and `showStatus` with your UI callbacks, and clear the previous chart when you start a new session.

```typescript
import { TelemetryDbConnection as DbConnection } from '@turbotwin/sdk';

let replayConn: DbConnection | null = null;

function startReplayDashboard(
  host: string,
  dbName: string,
  getAuthToken: () => string,
  fromTime: Date,
  speed: number
) {
  // Clean up previous replay
  if (replayConn) {
    replayConn.disconnect();
  }

  replayConn = DbConnection.builder()
    .withUri(host)
    .withDatabaseName(dbName)
    .withToken(getAuthToken())
    .withTokenProvider(() => getAuthToken())
    .withReplay()
    .withCompression('gzip')
    .onConnect((conn) => {
      const readings = conn.db.primitiveTelemetryDouble;
      readings.onInsert((ctx, row) => {
        if (ctx.replayTimestamp) updateChart(row, ctx.replayTimestamp.toDate());
      });
      readings.onUpdate((ctx, previous, row) => {
        if (ctx.replayTimestamp) updateChart(row, ctx.replayTimestamp.toDate());
      });

      // Wire up replay events
      conn.replay.on('started', () => showStatus('Playing'));
      conn.replay.on('paused', () => showStatus('Paused'));
      conn.replay.on('caughtUp', () => showStatus('Caught up'));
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
          ).catch(err => showStatus(String(err)));
        })
        .subscribe('SELECT * FROM primitive_telemetry_double');
    })
    .build();
}

document.getElementById('pauseBtn')?.addEventListener('click', () => replayConn?.replay.pause());
document.getElementById('resumeBtn')?.addEventListener('click', () => replayConn?.replay.resume());
const slider = document.querySelector<HTMLInputElement>('#speedSlider');
slider?.addEventListener('input', () => replayConn?.replay.setSpeed(slider.valueAsNumber));
```
