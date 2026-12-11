# Dual-Module Architecture

TurboTwin splits digital twin data across two separate SpacetimeDB modules: **Core** and **Telemetry**. Understanding this separation is essential for connecting to the right module and querying data correctly.

## Why Two Modules?

| Module | Purpose | Update Frequency | Data Type |
|--------|---------|------------------|-----------|
| **Core** | DTDL models, twin instances, properties, relationships | Low (user-driven) | Structural data |
| **Telemetry** | Sensor streams, time-series data, dynamic location | High (sensor-driven) | Real-time streams |

Separating high-frequency telemetry from structural twin data allows each module to scale independently. The Core Module handles infrequent model and property updates while the Telemetry Module handles thousands of sensor readings per second.

## What Lives Where

### Core Module

- DTDL model definitions (`dtdl_interface`, `dtdl_property`, `dtdl_telemetry`, `dtdl_relationship`, `dtdl_component`)
- Twin instances (`digital_twin`)
- Twin properties (`twin_property`, `primitive_property_*`, `complex_property`)
- Relationship instances (`twin_relationship_instance`)
- Spatial metadata (`turbotwin_metadata`)
- **Telemetry links** (`twin_telemetry_link`) — cross-module references to telemetry streams

### Telemetry Module

- Primitive telemetry streams (`primitive_telemetry_*` — one table per type)
- Complex telemetry (`complex_telemetry`)
- Dynamic location transforms (`twin_transform`)

The Telemetry Module has **no knowledge of twins**. It only knows about streams identified by `streamName`.

## Cross-Module Linking

The Core Module's `twin_telemetry_link` table connects twins to telemetry streams using a one-way string reference:

```
Core Module                            Telemetry Module
┌──────────────────────┐               ┌───────────────────────┐
│ twin_telemetry_link  │               │ primitive_telemetry_* │
│ ──────────────────── │               │ ───────────────────── │
│ twinId               │─────────────► │ streamName            │
│ streamName ──────────│               │ value                 │
│ telemetryName        │               │ eventTime             │
│ dtdlTelemetryId      │               │ description           │
└──────────────────────┘               └───────────────────────┘
```

The Telemetry Module has no foreign keys or references back to the Core Module.

### Stream Naming Convention

When importing a graph, stream names are auto-generated as `{twinId}_{telemetryName}`:

- Twin `vehicle-001` with telemetry `temperature` → stream name `vehicle_001_temperature`

## Connecting to Both Modules

Your application must connect to both modules to access the full data set. The SDK's `ConnectionManager` handles this automatically:

```typescript
import { ConnectionManager } from './connectionManager';

const manager = new ConnectionManager(sdkConfig);
await manager.connect();

// Access Core Module tables
const twins = manager.connections.core.db.digital_twin.getRows();
const properties = manager.connections.core.db.twin_property.getRows();

// Access Telemetry Module tables
const telemetry = manager.connections.telemetry.db.primitive_telemetry_float.getRows();
```

## Two-Step Telemetry Query

Since the Telemetry Module has no `twinId` field, querying a twin's telemetry requires two steps:

```typescript
// Step 1: Get telemetry links for a twin (Core Module)
const links = connections.core.db.twin_telemetry_link
  .filter(l => l.twinId === 'vehicle-001');

// Step 2: Query each stream in the Telemetry Module
for (const link of links) {
  const streamData = connections.telemetry.db.primitive_telemetry_float
    .filter(t => t.streamName === link.streamName);

  console.log(`${link.telemetryName}: ${streamData[0]?.value}`);
}
```

## Sending Telemetry

Telemetry is sent to the Telemetry Module using stream-based reducers:

```typescript
// Send a temperature reading to a stream
connections.telemetry.reducers.sendTelemetryFloatByStreamName({
  streamName: 'vehicle_001_temperature',
  value: 22.5,
  description: '',
  eventTime: undefined  // uses server time
});
```

### Linking a New Stream to a Twin

If you create a new stream manually (not via graph import), link it to a twin in the Core Module:

```typescript
// 1. Send initial telemetry to create the stream (Telemetry Module)
connections.telemetry.reducers.sendTelemetryFloatByStreamName({
  streamName: 'sensor_new_temp',
  value: 20.5,
  description: 'Initial reading',
  eventTime: undefined
});

// 2. Create the link in the Core Module
connections.core.reducers.createTwinTelemetryLink({
  twinId: 'sensor-new',
  streamName: 'sensor_new_temp',
  telemetryName: 'temperature',
  dtdlTelemetryId: dtdlTelemetryId
});
```

## Location Modes

Twin locations can be static (Core Module) or dynamic (Telemetry Module):

| Mode | Data Location | Use Case |
|------|---------------|----------|
| **Static** | `turbotwin_metadata` table (Core) | Buildings, rooms, fixed equipment |
| **Dynamic** | `twin_transform` table (Telemetry) | Vehicles, drones, moving assets |

Static locations are stored directly on the metadata record. Dynamic locations come from a transform stream in the Telemetry Module, referenced by `streamName` in the metadata.

## Subscription Strategy

**Subscribe to the tables you actually read — never `SELECT * FROM *`.**

A blanket subscription asks the server to stream every row of every table,
including tables and columns your generated bindings have never heard of. Your
client can't decode those rows: unknown tables produce a warning per row, and a
*known* table that gained a column produces a **fatal** `RangeError` as the BSATN
layout misaligns. Modules evolve, so a blanket subscribe is a crash waiting for
its next deploy. If you only call reducers on a module, subscribe to **nothing** —
reducer calls need no subscription at all.

```typescript
// Core: list the tables you read
await connections.core.subscribe([
  'SELECT * FROM digital_twin',
  'SELECT * FROM twin_relationship',
]);

// Telemetry: narrower still — high data volume, so filter to the streams you need
await connections.telemetry.subscribe([
  `SELECT * FROM primitive_telemetry_float WHERE stream_name = 'vehicle_001_temperature'`
]);
```

The SDK's `ConnectionManager` does this for you: it derives one `SELECT * FROM
<table>` per table from your generated bindings and never emits `SELECT * FROM *`.
Subscriptions also deliver **whole rows**, so avoid subscribing to tables carrying
large inline blobs — the initial snapshot gets big enough to stall or time out the
subscription.

Building a container the platform deploys? See
[Service Containers](guides/service-containers.md).

## Next Steps

- [Core Concepts](concepts.md) — terminology overview
- [Telemetry Deep Dive](guides/telemetry.md) — stream architecture and query patterns
- [Reducer API Reference](api-reference/index.md) — operations across both modules
