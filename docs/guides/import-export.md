# Import/Export Workflow

This guide covers the practical workflow for importing and exporting digital twin graphs in TurboTwin.

!!! tip "Importing spreadsheets or CSV exports?"
    This page documents the SDK-level graph JSON import. To import **CSV,
    Excel or arbitrary JSON** with column mapping, AI-proposed mappings,
    templates and undo, use the webclient's [Import Studio](import-studio.md)
    (**Import** in the project's left menu) — it drives the same reducers described here.

## The Dual-Module Import

Because TurboTwin uses a [dual-module architecture](../architecture.md), a full import requires two steps:

1. **Core Module** — creates models, twins, properties, relationships, telemetry links, and metadata
2. **Telemetry Module** — creates telemetry streams with actual values

```typescript
const graphJson = JSON.stringify(myGraph);

// Step 1: Import to Core Module
connections.core.reducers.importDtdlGraphFromJson({
  graphJson,
  conflictMode: { tag: 'UpdateExisting' },
  configMode: { tag: 'UpdateExisting' }
});

// Step 2: Import to Telemetry Module (creates streams)
connections.telemetry.reducers.importDtdlGraphFromJson({ graphJson });
```

### What Each Import Creates

| Data | Core Module Import | Telemetry Module Import |
|------|-------------------|------------------------|
| DTDL models | Yes | No |
| Twin instances | Yes | No |
| Twin properties | Yes | No |
| Relationships | Yes | No |
| Telemetry links | Yes (for ALL model telemetries) | No |
| Telemetry streams | No | Yes (only for twins with values) |
| Spatial metadata | Yes | No |
| System config | Yes | No |

The Core Module creates `twin_telemetry_link` entries for every telemetry defined in the model, even if the twin has no value for it yet. The Telemetry Module only creates streams where actual values exist. Both use the `{twinId}_{telemetryName}` naming pattern, so they link automatically.

## Conflict Resolution

### Twin Conflict Modes (`conflictMode`)

When importing twins/models that may already exist:

| Mode | Behavior | Use Case |
|------|----------|----------|
| `SkipExisting` | Existing twins unchanged, only new twins created | Incremental additions |
| `UpdateExisting` | Existing twins end up with only the imported data: properties, position, location stream and outgoing relationships the import lacks are deleted, and so are their geometry, rig and mesh-section bindings | Full snapshot synchronization |
| `FailOnConflict` | Import fails if any twin exists | Clean environment setup |

The string-mode reducer `importDtdlGraphFromJsonWithStringModes` also takes
`'MergeExisting'`: existing twins get the imported values and keep their other
properties, position and outgoing relationships. Use it to add data from a
second file onto twins that already exist. Under `UpdateExisting` and
`MergeExisting` alike, an existing model ends up with exactly the imported
definition: properties it lacks are deleted with their values on every twin.

```typescript
// Safe incremental import — won't overwrite existing data
connections.core.reducers.importDtdlGraphFromJson({
  graphJson,
  conflictMode: { tag: 'SkipExisting' },
  configMode: { tag: 'SkipExisting' }
});
```

```typescript
// Sync from external source — update everything
connections.core.reducers.importDtdlGraphFromJson({
  graphJson,
  conflictMode: { tag: 'UpdateExisting' },
  configMode: { tag: 'UpdateExisting' }
});
```

```typescript
// Strict deployment — fail if anything conflicts
connections.core.reducers.importDtdlGraphFromJson({
  graphJson,
  conflictMode: { tag: 'FailOnConflict' },
  configMode: { tag: 'ReplaceAll' }
});
```

### System Config Modes (`configMode`)

| Mode | Behavior |
|------|----------|
| `UpdateExisting` | Add new keys, update existing keys, preserve unmentioned keys (merge) |
| `ReplaceAll` | Delete all existing config, replace with import config |
| `SkipExisting` | Ignore config in the import entirely |

**`UpdateExisting` (merge) example:**
```
Existing: { "region": "us-west-2", "version": "1.0" }
Import:   { "region": "us-east-1", "environment": "prod" }
Result:   { "region": "us-east-1", "version": "1.0", "environment": "prod" }
```

**`ReplaceAll` example:**
```
Existing: { "region": "us-west-2", "version": "1.0" }
Import:   { "region": "us-east-1", "environment": "prod" }
Result:   { "region": "us-east-1", "environment": "prod" }
```

### Model Conflicts

Models are handled differently — they are **immutable**. If a model with the same DTMI already exists, it is always skipped. To replace a model, delete it first with `deleteModel` or `deleteModelCascade`.

### Telemetry Conflict Modes

The Telemetry Module import uses the same variant names:

| Mode | Behavior |
|------|----------|
| `SkipExisting` | Skip streams that already exist |
| `UpdateExisting` | Delete and recreate existing streams |
| `FailOnConflict` | Error if any stream exists |

## Import JSON Format

The import format is the **same envelope that `exportGraph` produces**, so any
full export re-imports directly. Models live under `digitalTwinsModels`; twins
and relationships under `digitalTwinsGraph`; project origin and free-form
metadata under `$projectConfig` and `$systemConfig`:

```json
{
  "$systemConfig": {
    "projectName": "My Project"
  },
  "$projectConfig": {
    "projectLocationMode": "Static",
    "latitude": 47.6205,
    "longitude": -122.349,
    "altitude": 50.0,
    "useFirstTwinFallback": true
  },
  "digitalTwinsModels": [
    {
      "@context": "dtmi:dtdl:context;3",
      "@type": "Interface",
      "@id": "dtmi:com:example:Sensor;1",
      "contents": [
        { "@type": "Property", "name": "manufacturer", "schema": "string" },
        { "@type": "Telemetry", "name": "temperature", "schema": "double" }
      ]
    }
  ],
  "digitalTwinsGraph": {
    "digitalTwins": [
      {
        "$dtId": "sensor-001",
        "$metadata": { "$model": "dtmi:com:example:Sensor;1" },
        "manufacturer": "ACME Corp",
        "$turboTwin": {
          "locationMode": "Static",
          "location": { "latitude": 47.6205, "longitude": -122.349, "elevation": 50.0 },
          "orientation": { "yaw": 0.0, "pitch": 0.0, "roll": 0.0 }
        }
      }
    ],
    "relationships": [
      {
        "$sourceId": "sensor-001",
        "$targetId": "building-a",
        "$relationshipName": "locatedIn"
      }
    ]
  }
}
```

Notes:

- **Properties** are inline, non-`$`-prefixed fields on a twin (`"manufacturer":
  "ACME Corp"`); their values are coerced to the model's declared schema.
- **Spatial metadata** goes in each twin's `$turboTwin` block — see the
  [TurboTwin Extension](../dtdl/turbotwin-extension.md) for the full schema
  (`locationMode`, `location`, `orientation`, `visualAsset`, `ueClass`).
- **Telemetry values** are not part of this core envelope. A full export also
  carries a top-level `telemetryStreams` block that the **Telemetry Module**
  import (step 2) consumes; see the [Telemetry guide](telemetry.md).
- `digitalTwinsModels` also accepts a bare array of DTDL interfaces (no wrapper),
  and twins may be passed as a top-level `digitalTwins` array without the
  `digitalTwinsGraph` wrapper.

## Export Workflow

### Full Graph Export

Export reducers return their payload through the `export_result_event` event
table. Use the `awaitExport` helper to correlate the call with its row.

Authorization failures reject the reducer call. A missing export target or
another export error is reported by an event with `success: false` and its
message in `error`; the reducer call itself succeeds. `awaitExport` turns that
event into a rejected promise carrying the message.

To check stored graph references, call `validateDataIntegrity({})`. It rejects
with the number of broken references when it finds any, logs the details, and
leaves the graph unchanged. A clean graph succeeds.

```typescript
import { awaitExport } from '@/utils/awaitExport';

const graph = await awaitExport<GraphPayload>(
  connections.core,
  (requestId) => connections.core.reducers.exportGraph({ requestId }),
);

// Optionally also export telemetry
const telemetry = await awaitExport<{ telemetryStreams: unknown }>(
  connections.telemetry,
  (requestId) => connections.telemetry.reducers.exportAllTelemetry({ requestId }),
);
graph.telemetryStreams = telemetry.telemetryStreams;

// Save combined export
const exportJson = JSON.stringify(graph, null, 2);
```

### Single-Entity Exports

```typescript
// Export one model
const model = await awaitExport(
  connections.core,
  (requestId) => connections.core.reducers.exportModel({
    requestId, dtmi: 'dtmi:com:example:Sensor;1',
  }),
);

// Export one twin
const twin = await awaitExport(
  connections.core,
  (requestId) => connections.core.reducers.exportTwin({
    requestId, twinId: 'sensor-001',
  }),
);

// Export one stream
const stream = await awaitExport(
  connections.telemetry,
  (requestId) => connections.telemetry.reducers.exportTelemetryByStreamName({
    requestId, streamName: 'sensor_001_temperature',
  }),
);
```

## Best Practices

| Environment | Recommended Settings |
|-------------|---------------------|
| **Development** | `conflictMode: UpdateExisting`, `configMode: UpdateExisting` |
| **Staging** | `conflictMode: UpdateExisting`, `configMode: ReplaceAll` |
| **Production** | `conflictMode: FailOnConflict`, `configMode: ReplaceAll` |
| **CI/CD** | `conflictMode: UpdateExisting`, `configMode: SkipExisting` |

### Data Migration Workflow

```typescript
// 1. Validate current data (rejects, and so stops here, if it finds errors)
await connections.core.reducers.validateDataIntegrity({});

// 2. Export backup (optional)
// const backup = await awaitExport(connections.core,
//   (requestId) => connections.core.reducers.exportGraph({ requestId }));

// 3. Clear twin data (preserves models)
connections.core.reducers.clearAllTwinData({
  confirmationToken: 'CONFIRM_DELETE_ALL_TWINS'
});

// 4. Import fresh data
connections.core.reducers.importDtdlGraphFromJson({
  graphJson,
  conflictMode: { tag: 'FailOnConflict' },
  configMode: { tag: 'ReplaceAll' }
});
connections.telemetry.reducers.importDtdlGraphFromJson({ graphJson });

// 5. Validate result
await connections.core.reducers.validateDataIntegrity({});
```

## See Also

- [Graph Reducers Reference](../api-reference/graph.md) — full reducer signatures
- [System Reducers](../api-reference/system.md) — data management operations
- [TurboTwin Extension](../dtdl/turbotwin-extension.md) — the `$turboTwin` block format
