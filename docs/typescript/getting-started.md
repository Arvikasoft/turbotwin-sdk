# Getting Started with the TurboTwin TypeScript SDK

Read the twins in a project from Node.js. The first example opens a connection to Core, prints up to ten twins and exits. It leaves your project unchanged.

For a web app, start with [Browser Client](browser-client.md). For a service that stays connected, see [ConnectionManager](connection-manager.md).

## What the SDK Provides

| Task | Use |
|---|---|
| Keep a local copy of selected tables up to date | `ConnectionManager` and the generated `db` accessors |
| Make a change with type checking | The module's `reducers` accessor |
| Search tables or discover available operations at runtime | `TableRegistry` and `ReducerRegistry` |
| Inspect past values or play back a sequence | [Temporal Queries](temporal-queries.md) and [Replay](replay.md) |

## Prerequisites

- A current Node.js 22 or newer release with built-in WebSocket support.
- [Access to a project](../getting-access.md). On development instances, you'll need an invitation.
- The server's WebSocket URL, the project's Core database name and a valid token for that organization. Use the values from your connection details. The address you sign in at can differ from the server URL.

## Installation

Follow [Install the SDK Packages](packages.md) to add `@turbotwin/sdk` to your project. Then install the tools to run this TypeScript example.

```bash
npm install --save-dev tsx @types/node
```

## Quick Start

### 1. Configure and Connect

Set `STDB_URI` and `STDB_CORE_MODULE` in your shell. Supply `STDB_TOKEN` through your local secret manager. Keep the token out of source control and browser bundles.

```bash
export STDB_URI=wss://your-instance.turbotwin.cloud
export STDB_CORE_MODULE=myorg-myproject-core
```

Save the following as `list-twins.mts`. Your script reads the environment and passes values to the SDK. An empty module name skips that connection.

```typescript
import { ConnectionManager, type SdkConfig } from '@turbotwin/sdk';

function required(name: string): string {
  const value = process.env[name];
  if (!value) throw new Error(`Set ${name} before you run this script`);
  return value;
}

const config: SdkConfig = {
  stdbUri: required('STDB_URI'),
  stdbToken: required('STDB_TOKEN'),
  stdbCoreModule: required('STDB_CORE_MODULE'),
  stdbCoreTables: ['digital_twin'],
  stdbTelemetryModule: '',
  stdbMemoryModule: '',
  stdbMultiplayerModule: '',
};

const manager = new ConnectionManager(config);
try {
  const connections = await manager.connect();
  if (!connections.core) throw new Error('Core is unavailable');
  const status = manager.getStatus().core;
  if (status.subscriptionError) throw new Error(status.subscriptionError);

  const twins = connections.core.db.digitalTwin;
  console.log('Twins in this project:', twins.count());
  let shown = 0;
  for (const twin of twins.iter()) {
    console.log(twin.twinId, twin.dtmi);
    if (++shown === 10) break;
  }
} finally {
  manager.disconnect();
}
```

```bash
npx tsx list-twins.mts
```

An empty project prints a count of zero. If you expected twins, check the database name and your access to that project.

### 2. Query Twins

The remaining examples are alternatives to the read inside the `try` block. Put any additional imports at the top of the file.

Use `db.digitalTwin` when you know the table. For a table browser where users choose the table at runtime, query the same local rows by name.

```typescript
import { TableRegistry } from '@turbotwin/sdk';

const tables = new TableRegistry(connections);
const result = tables.queryTable('digitalTwin', { limit: 10 });
if ('error' in result) throw new Error(result.error);
console.log(result.totalCount, result.rows);
```

### 3. Call a Reducer

A reducer changes data on the server. Try this in a test project where you have write access. Choose a model already in Core and a new twin ID. The example expects a model with the DTMI `dtmi:com:example:TemperatureSensor;1`.

```typescript
const twinData = {
  twinId: 'sensor-001',
  dtmi: 'dtmi:com:example:TemperatureSensor;1',
};
if (!connections.core) throw new Error('Core is unavailable');
await connections.core.reducers.addTwin({ twinData });
```

Run the original read again to check the twin. To discover a reducer dynamically, use the same argument shape with `ReducerRegistry`. Choose **one** way to create a given twin.

```typescript
import { ReducerRegistry } from '@turbotwin/sdk';

const registry = new ReducerRegistry();
console.log(registry.search('add twin'));
const write = await registry.call(connections, 'AddTwin', { twinData });
if (!write.success) throw new Error(write.error);
```

### 4. Run a Temporal Query

To read a stream's past value, set `stdbTelemetryModule` to your Telemetry database and choose a stream with data at that time. The HTTP helper needs database-owner access or a short-lived scoped token through `getScopedToken`. For a member's session, use the [module procedures](temporal-queries.md#who-can-query-history).

```typescript
import { queryTelemetryAsOf } from '@turbotwin/sdk';

const snapshot = await queryTelemetryAsOf(config, {
  streamName: 'sensor-001_temperature',
  streamType: 'Double',
  timeAgo: '1 hour ago',
});
if (snapshot.found) console.log(snapshot.data);
else console.warn(snapshot.error);
```

### 5. Telemetry Workflow

To record a first reading, use the twin from step 3. Its model must declare a top-level Double telemetry field named `temperature`. You need write access to Core and Telemetry. Choose an unused stream name.

Before connecting, set `stdbTelemetryModule` to the project's Telemetry database and include both `'digital_twin'` and `'dtdl_telemetry'` in `stdbCoreTables`.

```typescript
const { core, telemetry } = connections;
if (!core || !telemetry) throw new Error('Connect to Core and Telemetry first');
const twinId = 'sensor-001';
const streamName = 'sensor-001_temperature';
const twin = core.db.digitalTwin.twinId.find(twinId);
if (!twin) throw new Error(`Missing twin: ${twinId}`);

const field = [...core.db.dtdlTelemetry.iter()].find(
  row => row.parentDtmi === twin.dtmi && row.name === 'temperature'
);
if (!field) throw new Error('Check the model and the dtdl_telemetry subscription');

await telemetry.reducers.createNewStream({
  streamType: { tag: 'Double' },
  streamName,
  description: 'Temperature readings for sensor-001',
});

await core.reducers.createTwinTelemetryLink({
  twinId,
  streamName,
  telemetryName: field.name,
  dtdlTelemetryId: field.id,
  componentName: undefined,
});

await telemetry.reducers.sendTelemetryDoubleByStreamName({
  streamName,
  value: 23.5,
  description: '',
  eventTime: undefined, // Use the server timestamp.
});
```

Check the linked stream in [Telemetry](../guides/telemetry.md) for a reading of **23.5**. Each call commits separately. If a later call fails, check which steps succeeded before retrying. A new stream won't have data from an hour ago.

## Blocked Reducers

`ReducerRegistry.call()` checks `DEFAULT_BLOCKED_REDUCERS` before dispatch. The default list includes operations that clear data or delete twins, models, relationships and streams. A blocked call returns `{ success: false, error: ... }`.

To add a restriction, copy the defaults first. Supplying `blockedReducers` **replaces** the set, so an empty set removes every registry restriction.

```typescript
import { DEFAULT_BLOCKED_REDUCERS, ReducerRegistry } from '@turbotwin/sdk';

const registry = new ReducerRegistry({
  blockedReducers: new Set([...DEFAULT_BLOCKED_REDUCERS, 'AddTwin']),
});
```

Direct calls through `connections.core.reducers` bypass the registry. The server still enforces permissions.

## SdkConfig Reference

### Required Fields

| Field | Type | Value |
|---|---|---|
| `stdbUri` | `string` | Server URL such as `wss://your-instance.turbotwin.cloud` |
| `stdbToken` | `string` | Your session or service token |
| `stdbCoreModule` | `string` | Core database name (`{org}-{project}-core`) |

### Module Fields That Can Be Empty

The type always has these fields. Set one to `''` to skip that database.

| Field | Type | Value |
|---|---|---|
| `stdbTelemetryModule` | `string` | `{org}-{project}-telemetry`, only when the project has Telemetry |
| `stdbMultiplayerModule` | `string` | `{org}-mp`, for presence, chat and sessions |
| `stdbMemoryModule` | `string` | `{org}-agents`, for agent memory only |

A new project has only Core. A name for a database that does not exist makes `connect()` fail and retry. Only read connections for modules you've enabled.

### Optional Fields

| Field | Purpose |
|---|---|
| `stdbOrgModule`, `stdbAssetModule` | Organization and asset databases |
| `stdbSimulatorModule`, `stdbConnectorModule` | Simulation and data ingestion |
| `stdbLauncherModule`, `stdbBugReportModule` | Distribution and feedback |
| `stdbCoreTables`, `stdbTelemetryTables` and [other table lists](connection-manager.md#choosing-the-subscribed-tables) | Select tables for a module. Use `[]` for a connection that only calls reducers. |
| `getScopedToken` | Obtain scoped credentials for HTTP SQL and schema reads in a single-user process |

## Database Naming Convention

Use your actual database names. These patterns help you recognize which connections a project shares.

| Scope | Pattern | Examples |
|---|---|---|
| Organization | `{org}-{type}` | `myorg-org`, `myorg-mp`, `myorg-agents`, `myorg-assets` |
| Project | `{org}-{project}-{type}` | `myorg-myproject-core`, `myorg-myproject-telemetry`, `myorg-myproject-simulator`, `myorg-myproject-connector` |

## Spacetime SDK Patterns

- Pass one object to a reducer. The generated argument names use camel case, for example `addTwin({ twinData })`.
- Use server names in subscription lists and SQL (`digital_twin`). Use the generated accessor in TypeScript (`db.digitalTwin`).
- Keep a reference to each table listener. Pass that same function to `removeOnInsert`, `removeOnUpdate` or `removeOnDelete` when you finish. See [Subscribing to Changes](connection-manager.md#subscribing-to-changes).

## Error Handling

`await` each typed reducer call and catch rejections. Common causes include a duplicate twin ID, an unknown model and insufficient permissions. A dynamic registry call reports failure in its return value. For connection or subscription failures, inspect [module status](connection-manager.md#checking-status).

## Next Steps

- [Core Concepts](../concepts.md) explains how models, twins and streams fit together.
- [Agent SDK](agent-sdk.md) shows how to give an agent access to project data.

### From source

If you want to change the SDK, clone the [SDK repository](https://github.com/Arvikasoft/TurboTwin-SDK). Check out a release tag that matches your other packages. Build each package in its own directory, starting with the Spacetime client.

```bash
git clone https://github.com/Arvikasoft/TurboTwin-SDK.git turbotwin-sdk
cd turbotwin-sdk/typescript/spacetimedb-sdk
pnpm install --ignore-workspace && pnpm run build
cd ../sdk
npm install && npm run build
```

For the Agent SDK, run the same npm commands in `../agent-sdk`. To test the local build in another project, set its `@turbotwin/sdk` dependency to `file:../turbotwin-sdk/typescript/sdk`, adjusting the relative path as needed.
