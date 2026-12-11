# Reducer API Reference

Reducers are SpacetimeDB's server-side write operations. They validate input, modify table data atomically, and trigger real-time subscription updates to all connected clients.

All reducer calls use **object parameters** (SpacetimeDB SDK v1.11+):

```typescript
// Correct — object parameter
connections.core.reducers.addTwin({ twinId: 'sensor-001', dtmi: 'dtmi:com:example:Sensor;1' });

// Wrong — positional parameters (silently fails)
connections.core.reducers.addTwin('sensor-001', 'dtmi:com:example:Sensor;1');
```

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
| [System](system.md) | Core | Configuration, data management, model versioning |

## Module Locations

Reducers are split across two modules. Make sure you call each reducer on the correct connection:

```typescript
// Core Module reducers
connections.core.reducers.addTwin({ ... });
connections.core.reducers.updatePropertyFloat({ ... });
connections.core.reducers.addRelationship({ ... });

// Telemetry Module reducers
connections.telemetry.reducers.sendTelemetryFloatByStreamName({ ... });
connections.telemetry.reducers.sendTransformByStreamName({ ... });
```

See [Dual-Module Architecture](../architecture.md) for details on the module split.
