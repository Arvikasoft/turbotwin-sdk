# ConnectionManager

Use `ConnectionManager` when you need live updates or want to keep several databases connected. It opens a WebSocket for each configured module and restores subscriptions after a disconnect.

## Overview

Start with the modules you need. A dashboard might read twins from Core and values from Telemetry. An agent can also connect to memory and multiplayer. See the [read-only example](getting-started.md#quick-start) to connect to Core alone.

```typescript
import { ConnectionManager, type SdkConfig } from '@turbotwin/sdk';

const config: SdkConfig = {
  stdbUri: 'wss://your-instance.turbotwin.cloud',
  stdbToken: sessionToken,
  stdbCoreModule: 'myorg-myproject-core',
  stdbTelemetryModule: '', // 'myorg-myproject-telemetry' once the project has Telemetry
  stdbMemoryModule: '', // 'myorg-agents' for agent memory
  stdbMultiplayerModule: 'myorg-mp',
};

const manager = new ConnectionManager(config);
const connections = await manager.connect();
if (!connections.core) throw new Error('Core is unavailable');
```

## SdkConfig

Pass your server URL, token and database names in [SdkConfig](getting-started.md#sdkconfig-reference). Your app supplies these values. The SDK reads no environment variables.

**Built-in modules**

The four module name fields are required in `SdkConfig`. An empty string skips that connection. For a Core-only project, supply the Core database name and set `stdbTelemetryModule`, `stdbMemoryModule` and `stdbMultiplayerModule` to `''`.

Built-in and optional describe the `SdkConfig` fields, not what your project has. A new project has only Core. Org, Asset, Multiplayer and Memory exist in every organization.

| Module | Config Field | Purpose |
|--------|-------------|---------|
| Core | `stdbCoreModule` | DTDL models, digital twins, relationships, properties |
| Telemetry | `stdbTelemetryModule` | Time-series telemetry data (19 primitive types + complex + location) |
| Memory | `stdbMemoryModule` | Agent memory and handoff bundles |
| Multiplayer | `stdbMultiplayerModule` | Presence, cursors, collaboration, chat |

**Optional modules**

| Module | Config Field | Purpose |
|--------|-------------|---------|
| Org | `stdbOrgModule` | Organization admin (projects, users, deployments) |
| Simulator | `stdbSimulatorModule` | Device telemetry simulation |
| Connector | `stdbConnectorModule` | External data ingestion |
| Launcher | `stdbLauncherModule` | Application distribution |
| Asset | `stdbAssetModule` | Asset storage and versioning |
| Bug report | `stdbBugReportModule` | Bug reports and feedback |

### Choosing the subscribed tables

Leave a module's table list out to accept its defaults. The default covers the generated tables except a few large or newer tables. To limit what you download, pass only the server table names you need. Use `{ table, where }` to filter rows or `[]` for a connection that only calls reducers.

For example, subscribe to your own presence and skip asset rows. Supply `stdbAssetModule` in `config` if you want to call asset reducers.

```typescript
const manager = new ConnectionManager({
  ...config,
  stdbMultiplayerTables: [{ table: 'presence_state', where: 'user_identity = :sender' }],
  stdbAssetTables: [],
});
```

The multiplayer subscription runs `SELECT * FROM presence_state WHERE user_identity = :sender`. Each table list replaces the defaults for that module.

| Scope | Table list settings |
|---|---|
| Built-in | `stdbCoreTables`, `stdbTelemetryTables`, `stdbMemoryTables`, `stdbMultiplayerTables` |
| Optional | `stdbOrgTables`, `stdbSimulatorTables`, `stdbConnectorTables`, `stdbLauncherTables`, `stdbAssetTables`, `stdbBugReportTables` |

For occasional reads, create one helper with `onDemandTables((module) => connections[module])`. Concurrent requests share a subscription. It expires five minutes after the last request.

```typescript
import { onDemandTables } from '@turbotwin/sdk';

const tables = onDemandTables((module) => connections[module]);
const [twins] = await tables.ensure({ core: ['digital_twin'] });
if (twins.result === 'ready' && connections.core) {
  console.log(connections.core.db.digitalTwin.count());
} else {
  console.warn(twins.result);
}
```

Check the result for each table. After `timeout` or `error`, an empty cache tells you nothing about how many rows are on the server.

## Connection Lifecycle

### Connecting

Call `connect()` once after configuring your modules. The manager authenticates each connection in parallel and requests the selected tables. It waits for the main subscription batch. Views and `edit_journal` subscribe separately and can still be loading when the call returns.

!!! note "Check the subscription before using the cache"
    The manager requests specific tables to avoid downloading unknown data. Bindings can still be out of date. One missing table can cause the server to reject a whole batch. Check `subscriptionError` even when the socket is open.

Each module has a 30-second connection timeout. A login refusal or early socket close can fail an attempt sooner. After the attempts settle, `connect()` rejects if any failed. Inspect `manager.getStatus()[name].connectionError` for a reason.

After a rejection, `getConnections()` exposes any successful connections. Failed modules continue retrying unless they report a fatal error. A successful retry updates the connection object and triggers `onReconnect`. Call `connect()` again to retry disconnected modules now, replacing any pending retries.

### Checking Status

```typescript
// Check every database you selected
if (manager.isFullyConnected()) {
  console.log('All selected databases are online');
}
// Selecting only Core works. With no databases selected, this returns false.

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

| Status field | What to check |
|---|---|
| `connectionError` | Check the database name, token and organization when a connection fails. |
| `subscriptionError` | Verify the requested table names and permissions before relying on cached rows. |
| `viewErrors` | Check which views the server refused because the database ran out of Credits. |
| `schemaDrift` | Compare the generated bindings with the deployed schema. |
| `fatalError` | The manager has stopped retrying this module. Resolve the cause before reconnecting. |

### Disconnecting

```typescript
manager.disconnect();
// All connections closed, all reconnect timers cancelled
```

## Auto-Reconnect

After an unexpected disconnect, the manager schedules retries with exponential backoff.

| Parameter | Value |
|-----------|-------|
| Initial backoff | 1 second |
| Maximum backoff | 30 minutes |
| Backoff multiplier | 2x |

A connection must stay open for 30 seconds to reset the backoff. A shorter connection counts as another failed attempt. When the database itself reports HTTP 503 during startup, the manager can retry at shorter intervals of 2.5–5 seconds for up to 12 attempts before returning to exponential backoff.

`connect()`, `manualReconnect()`, `manualReconnectAll()` and `switchModules()` reset the delay immediately for the affected connections. So does `updateToken()` for a disconnected module.

### Reconnect Notifications

When a connection is replaced, attach your table listeners to the new connection. This applies to automatic retries, manual reconnects, module switches and token updates that bring a module back online.

```typescript
manager.onReconnect((moduleName) => {
  console.log(`Module ${moduleName} reconnected`);
  // Read the new connection from manager.getConnections()?.[moduleName].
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

The four built-in keys (`core`, `telemetry`, `memory` and `multiplayer`) are always present. A skipped database starts as `null`. A failed connection or a switch can leave a key `undefined`. Check the value before reading its tables. For a live connection check, call `manager.isModuleConnected(name)`.

Optional modules such as `org` and `asset` have their own generated connection types. The manager adds each key when it connects. You can import the type for any built-in or optional module from its [SDK entry point](packages.md).

### Accessing Module Databases

Use `db` to read subscribed rows and `reducers` to write. The following example assumes both modules are connected and that the sensor model exists.

```typescript
if (!connections.core || !connections.telemetry) {
  throw new Error('This example needs both Core and Telemetry');
}

// Read from the core module
const twins = Array.from(connections.core.db.digitalTwin.iter());
const properties = Array.from(connections.core.db.twinProperty.iter());

// Read from the telemetry module
const readings = Array.from(connections.telemetry.db.primitiveTelemetryDouble.iter());

// Call a reducer
await connections.core.reducers.addTwin({
  twinData: { twinId: 'sensor-001', dtmi: 'dtmi:com:example:Sensor;1' },
});
```

### Subscribing to Changes

```typescript
if (!connections.core) throw new Error('Core is unavailable');
const twins = connections.core.db.digitalTwin;
const handleInsert: Parameters<typeof twins.onInsert>[0] = (_ctx, twin) => {
  console.log('Twin created:', twin.twinId);
};
twins.onInsert(handleInsert);
twins.onUpdate((_ctx, oldTwin, newTwin) => {
  console.log('Model changed:', oldTwin.dtmi, newTwin.dtmi);
});
twins.onDelete((_ctx, twin) => {
  console.log('Twin deleted:', twin.twinId);
});

// When the view closes, remove each listener using its original function.
twins.removeOnInsert(handleInsert);
```

The first argument is the event context. For updates, the next two arguments are the old and new rows. Keep references to update and delete handlers as well if your view can close before the connection does.

## External / Customer Modules

To connect a [server module](../guides/server-modules.md) you built, pass its generated bindings to `registerExternalModule()` before `connect()`. The manager handles subscriptions, retries and status just as it does for built-in modules.

```typescript
import { ConnectionManager, onDemandTables } from '@turbotwin/sdk';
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

Configure each external module with `ExternalModuleBinding`.

| Field | Required | Description |
|-------|----------|-------------|
| `name` | Yes | Key the connection is surfaced under (`connections.<name>`). Rejected (with a warning, returns `false`) if it collides with a builtin/optional/already-registered name. |
| `DbConnectionClass` | Yes | The module's generated `DbConnection` class (must expose a static `builder()`). |
| `moduleName` | Yes | Database name to connect to. Empty/missing → registered but not connected (matches builtin empty-name handling). |
| `tables` | No | The generated `tables` object. The server-side name of each table (its `sourceName`, for example `agent_users`) becomes a subscription table name. The object keys are not used: they are camelCase accessors (`agentUsers`), which the server does not accept as table names. **Omit for a reducer-only module** — see below. |
| `tableNames` | No | Select a subset of server table names. Keep `tables` as well so the manager can distinguish views from ordinary tables. |

!!! tip "Reducer-only modules: omit `tables` and subscribe to nothing"
    The example uses `OrgDbConnection` from SDK 0.15.0 or later. A service that calls `report_service_logs` or `service_heartbeat` can omit both `tables` and `tableNames`. It won't download rows it never uses.

    ```typescript
    import { OrgDbConnection } from '@turbotwin/sdk';

    manager.registerExternalModule({
      name: 'orgControl',
      DbConnectionClass: OrgDbConnection,
      moduleName: 'my-org-org',
      // no tables → no subscription. Reducer calls still work.
    });
    ```

An external connection has the type `any`. Cast it to your module's generated `DbConnection` before use. If you register a module after connecting, the manager starts it immediately and adds it to the existing connections object. Use its registered name with `getStatus()`, `onReconnect` and `manualReconnect()`.

For an agent, use the [`externalModules` option](agent-sdk.md#connecting-to-a-customer-module) on `AgentRunner`.

## Logger Integration

Provide a custom logger to control SDK log output:

```typescript
import { ConnectionManager, type SdkLogger } from '@turbotwin/sdk';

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

// Built-in modules: ['core', 'telemetry', 'memory', 'multiplayer']
console.log(MODULE_NAMES);

// All modules: ['core', 'telemetry', 'memory', 'multiplayer', 'org', 'simulator', 'connector', 'launcher', 'asset', 'bugReport']
console.log(ALL_MODULE_NAMES);
```

`ModuleName` covers the four built-in keys. `AllModuleName` includes the six optional ones. `ModuleKey` also accepts the names of modules you register yourself.
