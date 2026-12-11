# Graph Import/Export Reducers

Graph reducers handle bulk import and export of complete DTDL graphs — models, twins, relationships, properties, and system configuration.

## Import

### ImportDtdlGraphFromJsonWithStringModes (Core Module)

Import a complete graph into the Core Module. The modes are passed as plain
strings, which sidesteps SpacetimeDB enum encoding — this is the variant the
webclient uses.

```typescript
connections.core.reducers.importDtdlGraphFromJsonWithStringModes({
  graphJson: JSON.stringify(graph),
  conflictModeStr: 'MergeExisting',
  configModeStr: 'UpdateExisting'
});
```

| Parameter | Type | Description |
|-----------|------|-------------|
| `graphJson` | string | JSON containing the graph |
| `conflictModeStr` | string | How to handle existing twins |
| `configModeStr` | string | How to handle system config |

#### Conflict Modes

| Mode | Behavior |
|------|----------|
| `'SkipExisting'` | Skip existing twins, only import new ones |
| `'MergeExisting'` | Write the imported values; an existing twin keeps its other properties, position and outgoing relationships |
| `'UpdateExisting'` | Replace: an existing twin keeps only the imported data; properties, position, location stream and outgoing relationships the import lacks are deleted, and so are its geometry, rig and mesh-section bindings |
| `'FailOnConflict'` | Fail if any twin already exists |

`'MergeExisting'` is a twin mode only: it is not a valid `configModeStr`, and
the typed reducer below does not have it.

Under `'UpdateExisting'` and `'MergeExisting'` alike, an existing model ends up
with exactly the imported definition: properties it lacks are deleted with their
values on every twin.

#### System Config Modes

| Mode | Behavior |
|------|----------|
| `'UpdateExisting'` | Add/update keys, preserve unmentioned keys |
| `'ReplaceAll'` | Delete all existing config, replace entirely |
| `'SkipExisting'` | Ignore config in the import |

> There is also a typed `importDtdlGraphFromJson` reducer taking
> `ImportModeConflict` / `ImportModeSystemConfig` enums. If you call it, encode
> variants the SpacetimeDB 2.x way — `{ tag: 'UpdateExisting' }`, **not**
> `{ UpdateExisting: {} }`.

#### Import JSON Format

```json
{
  "$systemConfig": {
    "projectName": "My Project",
    "version": "1.0.0"
  },
  "$projectConfig": {
    "projectLocationMode": "Static",
    "latitude": 47.6205,
    "longitude": -122.349,
    "altitude": 100.0,
    "useFirstTwinFallback": true
  },
  "digitalTwinsModels": [
    {
      "@id": "dtmi:com:example:Building;1",
      "@type": "Interface",
      "@context": "dtmi:dtdl:context;3",
      "contents": [
        { "@type": "Property", "name": "name", "schema": "string" },
        { "@type": "Relationship", "name": "hasFloor", "target": "dtmi:com:example:Floor;1" }
      ]
    }
  ],
  "digitalTwinsGraph": {
    "digitalTwins": [
      {
        "$dtId": "building-a",
        "$metadata": { "$model": "dtmi:com:example:Building;1" },
        "name": "Building A",
        "$turboTwin": {
          "locationMode": "Static",
          "location": { "latitude": 47.6205, "longitude": -122.349, "elevation": 100.0 },
          "orientation": { "yaw": 0.0, "pitch": 0.0, "roll": 0.0 }
        }
      }
    ],
    "relationships": [
      {
        "$sourceId": "building-a",
        "$targetId": "floor-1",
        "$relationshipName": "hasFloor"
      }
    ]
  }
}
```

#### What the Core Import Creates

- DTDL model definitions
- Twin instances with properties
- Relationship instances
- `twin_telemetry_link` entries (auto-generated for all model telemetries, using `{twinId}_{telemetryName}` stream names)
- Spatial metadata from `$turboTwin` block
- System configuration

### ImportDtdlGraphFromJson (Telemetry Module)

After importing to the Core Module, import to the Telemetry Module to create the actual telemetry streams:

```typescript
connections.telemetry.reducers.importDtdlGraphFromJson({
  graphJson: JSON.stringify(graph)
});
```

This creates telemetry streams **only for twins that have telemetry values** in the JSON. Streams are initialized with the actual values and use the same `{twinId}_{telemetryName}` naming pattern so they automatically link with the Core Module entries.

#### Dual-Module Import Workflow

```typescript
const graphJson = JSON.stringify(myGraph);

// Step 1: Import to Core Module (creates twins, models, links)
connections.core.reducers.importDtdlGraphFromJson({
  graphJson,
  conflictMode: { tag: 'UpdateExisting' },
  configMode: { tag: 'UpdateExisting' }
});

// Step 2: Import to Telemetry Module (creates streams with values)
connections.telemetry.reducers.importDtdlGraphFromJson({ graphJson });
```

## Export

Export reducers deliver their result via the `export_result_event` event
table. Each call takes a client-generated `requestId: u128` so clients can
correlate a call with its row. Subscribe with a per-call filter, listen for
`on_insert`, and tear the subscription down when the row arrives.

A helper does all of this in one call (webclient: `src/utils/awaitExport.ts`):

```typescript
import { awaitExport } from '@/utils/awaitExport';

const graph = await awaitExport<GraphPayload>(
  connections.core,
  (requestId) => connections.core.reducers.exportGraph({ requestId }),
);
// Use the exported graph...
```

The reducer rejects its promise only on authorization failure. Business
failures (e.g. "model not found") arrive as a row with `success: false` and
are surfaced as a rejected promise by `awaitExport`.

### ExportGraph

Export the complete graph (all models, twins, relationships):

```typescript
const graph = await awaitExport<GraphPayload>(
  connections.core,
  (requestId) => connections.core.reducers.exportGraph({ requestId }),
);
```

Returns the same JSON format accepted by `ImportDtdlGraphFromJson`.

### ExportModel

Export a single DTDL model by DTMI:

```typescript
const model = await awaitExport(
  connections.core,
  (requestId) => connections.core.reducers.exportModel({
    requestId,
    dtmi: 'dtmi:com:example:Building;1',
  }),
);
```

### ExportTwin

Export a single twin with all its properties and metadata:

```typescript
const twin = await awaitExport(
  connections.core,
  (requestId) => connections.core.reducers.exportTwin({
    requestId,
    twinId: 'building-a',
  }),
);
```

### ExportRelationship

Export a single relationship by ID:

```typescript
const rel = await awaitExport(
  connections.core,
  (requestId) => connections.core.reducers.exportRelationship({
    requestId,
    relationshipId: 123n,
  }),
);
```

## Telemetry Export

The Telemetry Module has its own export reducers:

### exportAllTelemetry

Export all telemetry streams:

```typescript
try {
  await connections.telemetry.reducers.exportAllTelemetry({});
} catch (error) {
  const result = JSON.parse(error.message);
  if (result.success) {
    console.log(`Exported ${result.data.telemetryStreams.$statistics.totalStreams} streams`);
  }
}
```

### exportTelemetryByStreamName

Export a single stream by name:

```typescript
connections.telemetry.reducers.exportTelemetryByStreamName({
  streamName: 'sensor_001_temperature'
});
```

### exportTelemetryStreams

Export a catalog of all streams (metadata only, no values):

```typescript
connections.telemetry.reducers.exportTelemetryStreams({});
```

## Telemetry Import

### importTelemetryFromJson

Import telemetry streams from JSON:

```typescript
const telemetryJson = JSON.stringify({
  telemetryStreams: {
    primitive: {
      double: [
        {
          "$streamName": "sensor_001_temp",
          "value": 23.5,
          "$eventTime": 1704067200000000,
          "description": ""
        }
      ]
    }
  }
});

connections.telemetry.reducers.importTelemetryFromJson({
  json: telemetryJson,
  conflictMode: { tag: 'UpdateExisting' }
});
```

Conflict modes: `SkipExisting`, `UpdateExisting`, `FailOnConflict`.

## See Also

- [Import/Export Workflow Guide](../guides/import-export.md) — practical workflow guidance
- [Dual-Module Architecture](../architecture.md) — understanding the two-module split
