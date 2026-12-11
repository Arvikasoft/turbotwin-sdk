# Getting Started with the TurboTwin TypeScript SDK

The TurboTwin TypeScript SDK (`@turbotwin/sdk`) provides everything you need to build applications on the TurboTwin platform from Node.js. It handles connection management to SpacetimeDB modules, provides searchable registries for reducers and tables, and includes temporal query helpers for time-travel SQL.

## What the SDK Provides

- **ConnectionManager** -- manages typed WebSocket connections to all SpacetimeDB modules with automatic reconnection and exponential backoff
- **ReducerRegistry** -- searchable index of all SpacetimeDB reducers with dynamic invocation
- **TableRegistry** -- queryable registry for all SpacetimeDB tables with filtering, sorting, and full-text search
- **Temporal query helpers** -- functions for executing time-travel SQL queries (AS OF, BETWEEN, SAMPLE)
- **Generated bindings** -- typed TypeScript interfaces for all module tables and reducers

## Prerequisites

- **Node.js 22+**
- A running **TurboTwin instance** (e.g., `your-instance.turbotwin.cloud`)
- An **authentication token** (obtained via WorkOS login or service token)

## Installation

Install the SDK as the package `@turbotwin/sdk`. [Install the SDK Packages](packages.md) gives the steps and the version to use.

### From source

To read or change the SDK source, clone the [SDK repository](https://github.com/Arvikasoft/TurboTwin-SDK). The repository has no build at its root: each package builds in its own folder. Build the SpacetimeDB client first (it needs [pnpm](https://pnpm.io/)), then the SDK:

```bash
git clone https://github.com/Arvikasoft/TurboTwin-SDK.git turbotwin-sdk
cd turbotwin-sdk/typescript/spacetimedb-sdk
pnpm install --ignore-workspace && pnpm run build
cd ../sdk
npm install && npm run build
```

For the Agent SDK, run the same two npm commands in `../agent-sdk` after that.

Inside the repository the packages use `file:` dependencies on each other. To use your clone from another project, add a `file:` dependency on it:

```json
{
  "dependencies": {
    "@turbotwin/sdk": "file:../turbotwin-sdk/typescript/sdk"
  }
}
```

## Quick Start

### 1. Configure and Connect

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

### 2. Query Twins

```typescript
import { TableRegistry } from '@turbotwin/sdk';

const tables = new TableRegistry(connections);

// List all digital twins
const result = tables.queryTable('digitalTwin');
if ('rows' in result) {
  console.log(`Found ${result.totalCount} twins`);
  for (const twin of result.rows) {
    console.log(twin);
  }
}
```

### 3. Call a Reducer

Reducers are SpacetimeDB's write operations. The SDK uses the SpacetimeDB 2.x pattern where reducer parameters are passed as a single object:

```typescript
// Call a reducer directly via the typed connection
connections.core.reducers.addTwin({
  twinId: 'sensor-001',
  dtmi: 'dtmi:com:example:TemperatureSensor;1',
});
```

Or use the ReducerRegistry for dynamic invocation:

```typescript
import { ReducerRegistry } from '@turbotwin/sdk';

const registry = new ReducerRegistry();

// Search for reducers
const results = registry.search('create twin');
console.log(results);

// Call dynamically
await registry.call(connections, 'AddTwin', {
  twinId: 'sensor-002',
  dtmi: 'dtmi:com:example:TemperatureSensor;1',
});
```

### 4. Run a Temporal Query

The HTTP temporal helpers below need the database owner or a short-lived **scoped token** (set `getScopedToken` on your config, see [Temporal Queries](temporal-queries.md#who-can-query-history)); your own SSO token is refused. Member-facing applications usually read history through the curated module procedures instead.

```typescript
import { queryTelemetryAsOf } from '@turbotwin/sdk';

const result = await queryTelemetryAsOf(config, {
  streamName: 'temperature',
  streamType: 'Double',
  timeAgo: '1 hour ago',
});

if (result.found) {
  console.log('Telemetry at that time:', result.data);
}
```

### 5. Telemetry Workflow

The typical telemetry workflow is: create a twin, create a telemetry stream, send data, then query it.

```typescript
// Step 1: Create a twin (shown above)
connections.core.reducers.addTwin({
  twinId: 'sensor-001',
  dtmi: 'dtmi:com:example:TemperatureSensor;1',
});

// Step 2: Create a telemetry stream
connections.telemetry.reducers.createNewStream({
  streamType: 'Double',
  streamName: 'sensor-001_temperature',
  description: 'Temperature readings for sensor-001',
});

// Step 3: Link the stream to the twin (in the core module).
// You need the DTDL telemetry id — look it up in the core `dtdl_telemetry`
// table by matching the twin's DTMI + telemetry name (or componentName
// for component-scoped telemetry).
const twin = connections.core.db.digital_twin
  .find(t => t.twinId === 'sensor-001')!;
const dtdlTelemetry = [...connections.core.db.dtdl_telemetry.iter()]
  .find(t => t.dtmi === twin.dtmi && t.name === 'temperature')!;

connections.core.reducers.createTwinTelemetryLink({
  twinId: 'sensor-001',
  streamName: 'sensor-001_temperature',
  telemetryName: 'temperature',
  dtdlTelemetryId: dtdlTelemetry.id,       // bigint
  componentName: undefined,                 // set for component-scoped telemetry
});

// Step 4: Send telemetry data
connections.telemetry.reducers.sendTelemetryDoubleByStreamName({
  streamName: 'sensor-001_temperature',
  value: 23.5,
  description: '',
  eventTime: undefined, // uses server timestamp
});

// Step 5: Query historical data with temporal queries
import { queryTelemetryAsOf } from '@turbotwin/sdk';

const result = await queryTelemetryAsOf(config, {
  streamName: 'sensor-001_temperature',
  streamType: 'Double',
  timeAgo: '30 minutes ago',
});
```

See [Temporal Queries](temporal-queries.md) for the full time-travel query API.

## Blocked Reducers

The `ReducerRegistry` blocks certain destructive reducers by default for safety. When you call a blocked reducer via `registry.call()`, it returns `{ success: false, error: "Reducer \"X\" is blocked for safety. Destructive operations are not allowed." }` without executing it.

**Default blocked reducers** are listed in `DEFAULT_BLOCKED_REDUCERS`
(`packages/turbotwin-sdk/src/reducer-registry.ts`) — that constant is the
source of truth; the sample below is illustrative and not exhaustive:

- **Core module:** `ClearAllData`, `ClearAllTwinData`, `DeleteModel`, `DeleteModelCascade`, `DeleteModelVersion`, `DeleteTwin`, `DeleteTwinProperty`, `DeleteRelationship`, `DeleteRelationshipByTwins`, `DeleteAllRelationshipsForTwin`, `DeleteSystemConfig`, `DeleteTurbotwinMetadata`, `DeleteTwinTelemetryLink`
- **Telemetry module:** `DeleteStreamByStreamName`
- **Multiplayer module:** `DeleteAnnotation`

To override the blocked list, pass a custom set when constructing the registry:

```typescript
// Allow all reducers (no safety blocks)
const registry = new ReducerRegistry({ blockedReducers: new Set() });

// Block only specific reducers
const registry = new ReducerRegistry({
  blockedReducers: new Set(['ClearAllData', 'ClearAllTwinData']),
});
```

Note: This safety mechanism only applies to dynamic invocation via `ReducerRegistry.call()`. Direct reducer calls through the typed connection (e.g., `connections.core.reducers.deleteTwin(...)`) are not blocked.

## SdkConfig Reference

The `SdkConfig` interface is the single configuration object for the SDK. All values are explicit -- the SDK does not read environment variables.

### Required Fields

| Field | Type | Description |
|-------|------|-------------|
| `stdbUri` | `string` | SpacetimeDB server URI (e.g., `wss://your-instance.turbotwin.cloud`) |
| `stdbCoreModule` | `string` | Database name for the core module (e.g., `myorg-myproject-core`) |
| `stdbTelemetryModule` | `string` | Database name for the telemetry module |
| `stdbMemoryModule` | `string` | Database name for the agent memory module |
| `stdbMultiplayerModule` | `string` | Database name for the multiplayer module |
| `stdbToken` | `string` | Authentication token (JWT) |

### Optional Fields

| Field | Type | Description |
|-------|------|-------------|
| `stdbOrgModule` | `string?` | Database name for the org module |
| `stdbSimulatorModule` | `string?` | Database name for the simulator module |
| `stdbConnectorModule` | `string?` | Database name for the connector module |
| `stdbLauncherModule` | `string?` | Database name for the launcher module |
| `stdbAssetModule` | `string?` | Database name for the asset module |

Optional modules are connected only if a module name is provided. The SDK dynamically loads their generated bindings at runtime.

## Database Naming Convention

TurboTwin databases follow a hierarchical naming pattern:

| Level | Pattern | Types | Example |
|-------|---------|-------|---------|
| Org-level (one per org, shared by all its projects) | `{org}-{type}` | `org`, `mp`, `agents`, `assets` | `myorg-org`, `myorg-mp`, `myorg-agents` |
| Project-level | `{org}-{project}-{type}` | `core`, `telemetry`, `simulator`, `connector` | `myorg-myproject-core`, `myorg-myproject-telemetry` |

For example, a deployment might use `acme-inc-plant-demo-core` for the project "plant-demo" in the org "acme-inc".

## SpacetimeDB SDK Patterns

The TurboTwin SDK is built on SpacetimeDB 2.x. Key patterns to be aware of:

**Reducer calls use object parameters:**

```typescript
// Correct (2.x)
connections.core.reducers.addTwin({ twinId, dtmi });

// Wrong (positional args are not accepted)
connections.core.reducers.addTwin(twinId, dtmi);
```

**Table names are snake_case in the TypeScript SDK:**

```typescript
// Access tables via the db accessor
const twins = Array.from(connections.core.db.digital_twin.iter());
const readings = Array.from(connections.telemetry.db.primitive_telemetry_double.iter());
```

**Subscribing to changes:**

In SpacetimeDB 2.x, `onInsert` / `onUpdate` / `onDelete` return `void`.
Keep a reference to your handler so you can pass it back to
`removeOn*` for cleanup:

```typescript
// Listen for new twins
const handleInsert = (ctx, twin) => {
  console.log('New twin:', twin.twinId);
};
connections.core.db.digital_twin.onInsert(handleInsert);

// Cleanup — must pass the same reference back
connections.core.db.digital_twin.removeOnInsert(handleInsert);
```

## Error Handling

Reducer calls can fail if the server rejects the operation (e.g., duplicate
twin ID, invalid DTMI, insufficient permissions). In SpacetimeDB 2.x each
reducer exposes its own event stream — subscribe to it and inspect
`ctx.event.status` to distinguish success from a rejection:

```typescript
connections.core.reducers.onAddTwin((ctx, twinId, dtmi) => {
  if (ctx.event.status.tag === 'Failed') {
    console.error('addTwin failed:', ctx.event.status.value);
  }
});
```

There is no single `onReducerError` sink. Each reducer you care about
gets its own `onXxx` subscription with the same `(ctx, ...args) => ...`
shape.

For table queries via the `TableRegistry`, check the result shape:

```typescript
const result = tables.queryTable('digitalTwin');
if ('error' in result) {
  console.error('Query failed:', result.error);
} else {
  console.log(`Found ${result.totalCount} rows`);
}
```

## Next Steps

- [Core Concepts](../concepts.md) -- key terms and definitions
- [ConnectionManager](connection-manager.md) -- deep dive into connection management and reconnection
- [Temporal Queries](temporal-queries.md) -- time-travel SQL for historical data
- [Agent SDK](agent-sdk.md) -- building AI agents with LangGraph tools
