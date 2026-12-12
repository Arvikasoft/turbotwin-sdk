# Core and Telemetry

The lobby thermostat is set to **21** and reads **22.5**. To show both numbers, read the setting from **Core** and the sensor value from **Telemetry**. A stream name connects the two.

![Core links the temperature channel on thermostat-101 to thermostat-101_temperature. Telemetry supplies the latest reading for that name.](assets/stream-link.svg)

## Why two modules?

A setpoint changes when someone adjusts it. A sensor can send new readings every second. Separate databases let you work with the twin graph without downloading every reading. If your project has only Core, you can still build the graph and edit settings.

## What lives where

### Core module

| What you need | Table or table family |
| --- | --- |
| Models and their fields | `dtdl_interface`, `dtdl_property`, `dtdl_telemetry`, `dtdl_relationship`, `dtdl_component` |
| Twin IDs and models | `digital_twin` |
| Property definitions and values | `twin_property`, `primitive_property_*`, `complex_property` |
| Connections between twins | `twin_relationship_instance` |
| Location mode, position, orientation and transform stream name | `turbotwin_metadata` |
| Default 3D asset and per-twin override | `model_asset_binding`, `twin_asset_binding` |
| Which stream supplies a reading | `twin_telemetry_link` |

### Telemetry module

| What you need | Table or table family |
| --- | --- |
| The latest value of a typed stream | `primitive_telemetry_*` |
| Structured readings | `complex_telemetry` |
| Latest position and orientation | `twin_transform` |

For historical readings, use [temporal queries](typescript/temporal-queries.md). A live subscription shows current rows and subsequent changes.

## Cross-module linking

In Core, look up the twin ID and telemetry name. The matching row gives you the stream name to look up in Telemetry. Creating a twin adds a link for each declared reading. It doesn’t create the stream in Telemetry. A stream can exist without a link, and removing a twin leaves its stream intact.

### Stream naming convention

A new link usually starts with `{twinId}_{telemetryName}`, such as `thermostat-101_temperature`. A component adds its name in the middle. Links can change, so read the actual `streamName` before sending data.

## Connecting to both modules

Start with the [TypeScript connection setup](typescript/connection-manager.md). Supply the Core and Telemetry database names for the same project in `config`. In this example you only need two tables.

```typescript
import { ConnectionManager } from '@turbotwin/sdk';

const manager = new ConnectionManager({
  ...config,
  stdbCoreTables: ['twin_telemetry_link'],
  stdbTelemetryTables: ['primitive_telemetry_double'],
});
const connections = await manager.connect();
if (!manager.isModuleConnected('core') || !manager.isModuleConnected('telemetry')) {
  throw new Error('Check project modules, connection settings and access.');
}
```

## Two-step telemetry query

Use the [thermostat example](first-twin.md) after the initial subscriptions have applied. The model declares a `double`, so read the double table.

```typescript
const link = Array.from(connections.core.db.twinTelemetryLink.iter()).find(
  row => row.twinId === 'thermostat-101' && row.telemetryName === 'temperature'
);
if (!link) throw new Error('Check the temperature link in Core.');

const sample = Array.from(connections.telemetry.db.primitiveTelemetryDouble.iter())
  .find(row => row.streamName === link.streamName);
console.log(sample?.value ?? 'No matching stream in this subscription');
```

If you find the link but no matching row, check that the stream exists, its type is **Double** and the subscription includes it. A new Double stream starts at zero with an event time of 1 January 1970 UTC. Check the timestamp, since zero can also be a real reading.

## Sending telemetry

If the stream is missing, [create it in Telemetry](first-twin.md#5-send-telemetry) using the exact name from the Core link. With Writer access, send one test reading. Passing `undefined` for `eventTime` uses server time. An empty description preserves the existing one.

```typescript
await connections.telemetry.reducers.sendTelemetryDoubleByStreamName({
  streamName: link.streamName,
  value: 22.5,
  description: '',
  eventTime: undefined,
});
```

### Linking a new stream to a twin

For an existing sensor, check the model’s telemetry name and data type first. Look for an existing link before you create one. To associate a stream manually, use [the linking instructions](guides/telemetry.md#linking-streams-to-twins) in Core. The stream and the link are separate writes. Verify both before retrying.

## Location modes

A building’s **static** position lives in Core metadata. A moving vehicle’s **dynamic** position comes from a transform stream in Telemetry. Core stores the reference to that stream.

## Subscription strategy

Subscribe only to the rows your screen reads. For a service that only calls reducers, pass an empty table list for that module. A subscription is unnecessary for writes.

Avoid `SELECT * FROM *`. A client with older bindings can fail to decode a new table layout. Subscriptions also deliver whole rows, so tables with large files can slow the initial load. Use [table filters](typescript/connection-manager.md) when a screen only shows one stream.

## Next steps

[Inspect a past reading](typescript/temporal-queries.md), [play back a shift](typescript/replay.md) or [run a connector](guides/service-containers.md).
