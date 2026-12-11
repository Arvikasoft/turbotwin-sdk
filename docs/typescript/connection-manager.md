# ConnectionManager

The `ConnectionManager` class handles all SpacetimeDB WebSocket connections with automatic reconnection using exponential backoff. It is config-injectable and does not read environment variables.

## Overview

TurboTwin uses multiple SpacetimeDB modules (databases), each handling a different domain: core digital twins, telemetry, agent memory, multiplayer presence, and more. The ConnectionManager creates and maintains typed connections to all of these modules simultaneously.

```typescript
import { ConnectionManager, SdkConfig } from '@turbotwin/sdk';

const config: SdkConfig = {
  stdbUri: 'wss://your-instance.turbotwin.cloud',
  stdbToken: 'your-auth-token',
  stdbCoreModule: 'myorg-myproject-core',
  stdbTelemetryModule: 'myorg-myproject-telemetry',
  stdbMemoryModule: 'myorg-agents',
  stdbMultiplayerModule: 'myorg-mp',
};

const manager = new ConnectionManager(config);
const connections = await manager.connect();
```

## SdkConfig

The `SdkConfig` interface defines all connection parameters. See the [Getting Started](getting-started.md) guide for the full field reference.

**Required modules** (always connected):

| Module | Config Field | Purpose |
|--------|-------------|---------|
| Core | `stdbCoreModule` | DTDL models, digital twins, relationships, properties |
| Telemetry | `stdbTelemetryModule` | Time-series telemetry data (19 primitive types + complex + location) |
| Memory | `stdbMemoryModule` | Agent memory and handoff bundles |
| Multiplayer | `stdbMultiplayerModule` | Presence, cursors, collaboration, chat |

**Optional modules** (connected only if configured):

| Module | Config Field | Purpose |
|--------|-------------|---------|
| Org | `stdbOrgModule` | Organization admin (projects, users, deployments) |
| Simulator | `stdbSimulatorModule` | Device telemetry simulation |
| Connector | `stdbConnectorModule` | External data ingestion |
| Launcher | `stdbLauncherModule` | Application distribution |
| Asset | `stdbAssetModule` | Asset storage and versioning |
| Bug report | `stdbBugReportModule` | Bug reports and feedback |

### Choosing the subscribed tables

By default each module subscribes every table of its generated bindings (less a few
heavy or late-added ones). Each module has a key that replaces that list:
`stdbCoreTables`, `stdbTelemetryTables`, `stdbMemoryTables`, `stdbMultiplayerTables`,
`stdbOrgTables`, `stdbSimulatorTables`, `stdbConnectorTables`, `stdbLauncherTables`,
`stdbAssetTables` and `stdbBugReportTables`. `[]` subscribes nothing, which is right
for a module you only call reducers on. A module whose key you leave out keeps the full
default list.

An entry is a table name, or `{ table, where }` for only some of its rows:

```typescript
const manager = new ConnectionManager({
  ...config,
  stdbMultiplayerTables: [{ table: 'presence_state', where: 'user_identity = :sender' }],
  stdbAssetTables: [],
});
```

That entry subscribes `SELECT * FROM presence_state WHERE user_identity = :sender`.
Both forms wait in `connect()` (except `edit_journal` and views, which subscribe in a
batch of their own and do not hold it) and are subscribed again after a reconnect.

To subscribe a table only while you read it, use `onDemandTables((module) => connections[module])`:
`await tables.ensure({ core: ['digital_twin'] })` subscribes each table once, shared
by concurrent calls, and ends it 5 minutes after the last call. It answers per table
with `ready`, `timeout` or `error`, so a refused view fails only itself. Read the cache
only after `ready`: after `timeout` or `error` an empty table does not mean "no rows".

## Connection Lifecycle

### Connecting

`connect()` establishes WebSocket connections to all configured modules in parallel. Each module connection:

1. Builds a typed `DbConnection` using the SpacetimeDB builder pattern
2. Authenticates with the provided token
3. Subscribes **per table**, one `SELECT * FROM <table>` derived from the module's
   generated bindings
4. Waits for subscriptions to be applied before resolving

!!! warning "ConnectionManager never issues `SELECT * FROM *`"
    A blanket subscription streams you rows for tables your pinned bindings don't
    know (a warning per row) and BSATN-misaligned rows for known tables that gained
    a column (a **fatal** `RangeError`). Deriving the query list per table from your
    bindings makes that impossible.

    An **absent or empty** table list therefore means *subscribe to nothing* — not
    *subscribe to everything*. That is the correct configuration for a module you
    only call reducers on (reducer calls need no subscription), and it is the one
    setup that no future schema change can break.

```typescript
const connections = await manager.connect();
// All modules are now connected and subscribed
```

The method has a 30-second timeout per module. If a module fails to connect within that window, the promise rejects. If the module refuses the login, or the socket closes before the connection is ready, the promise rejects at once. When the module gave a reason, the error message and `getStatus()[name].connectionError` contain it (for example `myorg-agents refused this login: ...`).

A module that fails its first connect still retries with backoff. After a rejected `connect()`, `getConnections()` returns the connections object: a failed module is absent until a retry connects it, and then `onReconnect` fires for it. You can call `connect()` again: it starts a new attempt for each module that is not connected, and replaces the retry that is pending. It does not start a second retry chain.

Each connection uses `config.stdbToken` for its first connect (`withToken`) and reads it again for each reconnect (`withTokenProvider`). The first connect is therefore authenticated also with the upstream `spacetimedb` npm package, which asks a token provider only after one connect succeeded.

### Checking Status

```typescript
// Check if all modules are connected
if (manager.isFullyConnected()) {
  console.log('All modules online');
}

// Check individual modules
if (manager.isModuleConnected('core')) {
  console.log('Core module is connected');
}

// Get detailed status for all modules
const status = manager.getStatus();
// {
//   core: { isConnected: true, reconnectAttempts: 0, currentBackoffMs: 1000 },
//   telemetry: { isConnected: true, reconnectAttempts: 0, currentBackoffMs: 1000 },
//   ...
// }
```

### Disconnecting

```typescript
manager.disconnect();
// All connections closed, all reconnect timers cancelled
```

## Auto-Reconnect

When a module disconnects unexpectedly, the ConnectionManager automatically schedules reconnection attempts with exponential backoff:

| Parameter | Value |
|-----------|-------|
| Initial backoff | 1 second |
| Maximum backoff | 30 minutes |
| Backoff multiplier | 2x |

An automatic reconnect resets the backoff to 1 second only after the connection stayed up for 30 seconds. A connection that closes sooner counts as a failed attempt. `connect()`, `manualReconnect()`, `manualReconnectAll()` and `switchModules()` reset the backoff to 1 second at once, and so does `updateToken()` for a module that is down.

### Reconnect Notifications

Register a callback to be notified when a module gets a new connection: after an automatic reconnect, `manualReconnect()`, `manualReconnectAll()`, `switchModules()`, or `updateToken()` for a module that was down. The old connection is closed, so attach your table listeners to the new one (`manager.getConnections()[moduleName]`):

```typescript
manager.onReconnect((moduleName) => {
  console.log(`Module ${moduleName} reconnected`);
  // Re-initialize any state that depends on this module
});
```

### Manual Reconnect

You can trigger reconnection manually, which resets the backoff counter:

```typescript
// Reconnect a specific module
const success = await manager.manualReconnect('telemetry');

// Reconnect all modules
const result = await manager.manualReconnectAll();
console.log('Reconnected:', result.success);
console.log('Failed:', result.failed);
```

### Token Updates

When the token of the same user is refreshed, give the manager the new token:

```typescript
await manager.updateToken(newToken);
// Open connections stay open, with their subscriptions.
// A module that is down reconnects now with the new token; onReconnect fires for it.
```

The server checks a token only when a connection opens, so an open connection keeps working after its token expires. Every later connection uses the new token. To change to another user or org, use `switchModules()` or a new `ConnectionManager`.

## SpacetimeConnections Interface

The `connect()` method returns a `SpacetimeConnections` object with typed accessors for each module:

```typescript
interface SpacetimeConnections {
  // Required modules (always present)
  core: CoreDbConnection;
  telemetry: TelemetryDbConnection;
  memory: MemoryDbConnection;
  multiplayer: MultiplayerDbConnection;
  // Optional modules (present only if configured)
  org?: any;
  simulator?: any;
  connector?: any;
  launcher?: any;
  asset?: any;
  // Externally-registered customer modules (see "External / Customer Modules")
  [externalModule: string]: any;
}
```

### Accessing Module Databases

Each connection exposes a typed `db` accessor for reading table data, and a `reducers` accessor for calling write operations:

```typescript
// Read from the core module
const twins = Array.from(connections.core.db.digital_twin.iter());
const properties = Array.from(connections.core.db.twin_property.iter());

// Read from the telemetry module
const readings = Array.from(connections.telemetry.db.primitive_telemetry_double.iter());

// Call a reducer
connections.core.reducers.addTwin({
  twinId: 'sensor-001',
  dtmi: 'dtmi:com:example:Sensor;1',
});
```

### Subscribing to Changes

```typescript
// React to new data
connections.core.db.digital_twin.onInsert((twin) => {
  console.log('Twin created:', twin.twinId);
});

connections.core.db.digital_twin.onUpdate((oldTwin, newTwin) => {
  console.log('Twin updated:', newTwin.twinId);
});

connections.core.db.digital_twin.onDelete((twin) => {
  console.log('Twin deleted:', twin.twinId);
});
```

## External / Customer Modules

The builtin and optional modules above ship with the SDK. To connect to a **customer
module** — one whose generated bindings live in your own project, not bundled in the
SDK — register it with `registerExternalModule()`. The ConnectionManager then manages
it exactly like a builtin: it connects, subscribes per-table, auto-reconnects with
backoff, fires `onReconnect`, and surfaces it on the returned `SpacetimeConnections`
object. The SDK stays customer-agnostic — you pass the bindings in by reference rather
than the SDK bundling them.

```typescript
import { ConnectionManager, onDemandTables, type ExternalModuleBinding } from '@turbotwin/sdk';
// Your module's generated bindings (e.g. produced by `spacetime generate`)
import { DbConnection as MyModuleConnection, tables as myModuleTables } from './generated/mymodule/index.js';

const manager = new ConnectionManager(config);

manager.registerExternalModule({
  name: 'mymodule',                       // arbitrary key; surfaced as connections.mymodule
  DbConnectionClass: MyModuleConnection,  // the generated DbConnection class (has a static builder())
  tables: myModuleTables,                 // each table's server name becomes one subscription query
  moduleName: 'myorg-myproject-mymodule', // the database name to connect to
});

const connections = await manager.connect();

// Surfaced under its name (typed `any` — cast to your generated type)
const my = connections.mymodule as MyModuleConnection;
const rows = Array.from(my.db.someTable.iter());
// A view does not hold connect(): read it after ensure() answers 'ready' (on-demand tables, above).
const [view] = await onDemandTables((m) => manager.getConnections()?.[m]).ensure({ mymodule: ['some_view'] });
const viewRows = view.result === 'ready' ? Array.from(my.db.someView.iter()) : null;
```

The `ExternalModuleBinding` fields:

| Field | Required | Description |
|-------|----------|-------------|
| `name` | Yes | Key the connection is surfaced under (`connections.<name>`). Rejected (with a warning, returns `false`) if it collides with a builtin/optional/already-registered name. |
| `DbConnectionClass` | Yes | The module's generated `DbConnection` class (must expose a static `builder()`). |
| `moduleName` | Yes | Database name to connect to. Empty/missing → registered but not connected (matches builtin empty-name handling). |
| `tables` | No | The generated `tables` object. The server-side name of each table (its `sourceName`, for example `agent_users`) becomes a subscription table name. The object keys are not used: they are camelCase accessors (`agentUsers`), which the server does not accept as table names. **Omit for a reducer-only module** — see below. |
| `tableNames` | No | Explicit server-side table names, used instead of `tables`. Use it to subscribe to only some of the tables. |

!!! tip "Reducer-only modules: omit `tables` and subscribe to nothing"
    Reducer calls do **not** require a subscription. A service that connects to a
    module purely to *call* it — e.g. `{org}-org` for `report_service_logs` and
    `service_heartbeat` — should pass neither `tables` nor `tableNames`. It connects,
    calls reducers, and subscribes to zero tables, so no future schema change on that
    module can ever break it.

    ```typescript
    manager.registerExternalModule({
      name: 'orgControl',
      DbConnectionClass: OrgDbConnection,
      moduleName: 'my-org-org',
      // no tables → no subscription. Reducer calls still work.
    });
    ```

!!! note "Typing"
    External slots on `SpacetimeConnections` are typed `any` (via an index signature), so
    cast `connections.<name>` to your generated `DbConnection` type. The builtin slots
    (`core`, `telemetry`, …) keep their strong types.

!!! tip "Lifecycle"
    Call `registerExternalModule()` **before** `connect()` for the normal path. If you call
    it after `connect()`, the module is brought up immediately and patched into the live
    `connections` object. External modules participate fully in `getStatus()`, auto-reconnect,
    `onReconnect`, and `manualReconnect('<name>')`.

> Agents do not call this directly — `AgentRunner` exposes it through the
> [`externalModules`](agent-sdk.md#connecting-to-a-customer-module) option.

## Logger Integration

Provide a custom logger to control SDK log output:

```typescript
import { ConnectionManager, SdkLogger } from '@turbotwin/sdk';

const logger: SdkLogger = {
  info: (msg, data) => myLogger.info(msg, data),
  warn: (msg, data) => myLogger.warn(msg, data),
  error: (msg, data) => myLogger.error(msg, data),
};

const manager = new ConnectionManager(config, logger);
```

The `SdkLogger` interface requires three methods: `info`, `warn`, and `error`. Each takes a message string and optional data payload. If no logger is provided, the SDK uses `console.log`/`console.warn`/`console.error` with a `[SDK]` prefix.

## Module Names

The SDK defines constants for module name validation:

```typescript
import { MODULE_NAMES, ALL_MODULE_NAMES } from '@turbotwin/sdk';

// Required modules: ['core', 'telemetry', 'memory', 'multiplayer']
console.log(MODULE_NAMES);

// All modules: ['core', 'telemetry', 'memory', 'multiplayer', 'org', 'simulator', 'connector', 'launcher', 'asset']
console.log(ALL_MODULE_NAMES);
```

The `ModuleName` type is the union of the 4 required modules. The `AllModuleName` type is the union of all 9 modules.
