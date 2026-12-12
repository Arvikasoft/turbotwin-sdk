# Reducer API Reference

A reducer is a server operation that validates a change and commits it in one transaction. A successful write updates clients subscribed to the affected rows.

Use the [TypeScript quick start](../typescript/getting-started.md) to create `connections`. Pick the module that owns the data, then pass the reducer one argument object. For example, to create a sensor in a project that already has the Sensor model, run this once with write access.

```typescript
await connections.core.reducers.addTwin({
  twinData: { twinId: 'sensor-001', dtmi: 'dtmi:com:example:Sensor;1' },
});
```

Await each call and handle rejections. A sequence of calls commits one at a time. If the second fails, the first can still have changed your project.

## Reducer Categories

| Category | Module | Page |
|----------|--------|------|
| [Twins & Properties](twins-and-properties.md) | Core | Create/delete twins, set properties |
| [Relationships](relationships.md) | Core | Create/delete connections between twins |
| [Telemetry](telemetry.md) | Telemetry | Send time-series data to streams |
| [REST API Polling](rest-api-polling.md) | Telemetry | Server-side REST API polling to telemetry streams |
| [Graph Import/Export](graph.md) | Core + Telemetry | Bulk import/export of models, twins, relationships |
| [Metadata](metadata.md) | Core + Telemetry | Spatial location, orientation, visual assets |
| [Multiplayer Commands](multiplayer-commands.md) | Multiplayer | Camera, highlight, and selection commands for guided / agent-driven sessions |
| [System](system.md) | Core + Telemetry | Configuration, data management, model versioning |

## Module Locations

Core owns twins and links. Telemetry owns streams and values. Multiplayer delivers commands to a session. For instance, creating a sensor and recording its first reading involves all three steps below.

1. Create the twin in Core.
2. Create the stream in Telemetry and link it to the twin in Core.
3. Send a reading to the stream in Telemetry.

Follow the [telemetry example](../typescript/getting-started.md#5-telemetry-workflow) for the complete sequence. See [Database naming](../getting-access.md#database-naming-convention) for how databases are shared across projects.
