# Graph Import/Export Reducers

Import the graph into Core to create models, twins and relationships. If the project uses Telemetry, import the streams separately. Each database accepts its own JSON format.

| Goal | Module and reducer | Input |
|---|---|---|
| Load the graph | Core `importDtdlGraphFromJsonWithStringModes` | [Models and twins](#import-json-format) |
| Create streams from field definitions | Telemetry `importDtdlGraphFromJson` | [Twin IDs and telemetry definitions](#importdtdlgraphfromjson-telemetry-module) |
| Restore stream values | Telemetry `importTelemetryFromJson` | [Exported streams](#telemetry-import) |

## Import

### ImportDtdlGraphFromJsonWithStringModes (Core Module)

The web client uses this reducer. In a new project, start with `FailOnConflict`. If you want to update an existing project, review the modes below and save an export first. In these examples, `graph` is the [parsed graph object](#import-json-format).

```typescript
await connections.core.reducers.importDtdlGraphFromJsonWithStringModes({
  graphJson: JSON.stringify(graph),
  conflictModeStr: 'FailOnConflict',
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

!!! warning "Both update modes can delete property values"
    `MergeExisting` preserves other twin data. Both `MergeExisting` and `UpdateExisting` replace an existing model definition. If the imported model omits a property, Core removes that property and its values from every affected twin.

Use `MergeExisting` only for `conflictModeStr`. The typed reducer and the system config field do not support it.

#### System Config Modes

| Mode | Behavior |
|------|----------|
| `'UpdateExisting'` | Add/update keys, preserve unmentioned keys |
| `'ReplaceAll'` | Delete all existing config, replace entirely |
| `'SkipExisting'` | Ignore config in the import |

The typed Core reducer `importDtdlGraphFromJson` takes `ImportModeConflict` and `ImportModeSystemConfig` enums. Encode each as a tagged value, for example `{ tag: 'UpdateExisting' }`.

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
      "@id": "dtmi:com:example:Floor;1",
      "@type": "Interface",
      "@context": "dtmi:dtdl:context;3",
      "contents": []
    },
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
        "$dtId": "floor-1",
        "$metadata": { "$model": "dtmi:com:example:Floor;1" }
      },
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

To create empty streams, pass an array of twin definitions under `twins`. Each field needs a name and a schema. This example creates `sensor-001_temperature`. The reducer skips unsupported schemas and existing streams of the same type. A name already used by another type causes an error.

```typescript
const definitions = {
  twins: [{
    twin_id: 'sensor-001',
    dtmi: 'dtmi:com:example:Sensor;1',
    telemetry: [{ name: 'temperature', schema: 'double' }],
  }],
};
await connections.telemetry.reducers.importDtdlGraphFromJson({
  graphJson: JSON.stringify(definitions),
});
```

#### Dual-Module Import Workflow

1. Import the model and twin graph into Core. Verify the expected `twin_telemetry_link` rows.
2. In Telemetry, create the streams from definitions or [import their values](#telemetry-import).
3. Compare stream names with the Core links. The Telemetry reducer creates no links. If a stream is missing, retry the Telemetry step without reimporting Core.

## Export

The export payload arrives in `export_result_event`. Use the [`awaitExport` helper](../guides/import-export.md#full-graph-export) from the guide in the examples below.

1. Choose a unique `requestId` (a `u128` represented by a TypeScript `bigint`).
2. Subscribe to the event table on the same connection. Filter by `request_id` and `requested_by`, and attach an `onInsert` listener before calling the reducer.
3. Check both the reducer promise and the matching row. Authorization errors reject the call. A missing model, for example, produces a row with `success: false` and an `error` message.
4. On success, parse `payload` as JSON. Release the listener and subscription on success, failure or timeout.

### ExportGraph

Export the complete graph (all models, twins, relationships):

```typescript
const graph = await awaitExport(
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

Use the same event workflow on the Telemetry connection.

### exportAllTelemetry

Export all streams and their current values. The response includes `telemetryStreams` and a separate `$statistics` object.

```typescript
const snapshot = await awaitExport(
  connections.telemetry,
  requestId => connections.telemetry.reducers.exportAllTelemetry({ requestId }),
);
```

### exportTelemetryByStreamName

Export a single stream by its unique name.

```typescript
const stream = await awaitExport(
  connections.telemetry,
  requestId => connections.telemetry.reducers.exportTelemetryByStreamName({
    requestId, streamName: 'sensor_001_temperature',
  }),
);
```

### exportTelemetryStreams

Export a subset of streams by numeric ID. Replace the sample IDs with your own.

```typescript
const subset = await awaitExport(
  connections.telemetry,
  requestId => connections.telemetry.reducers.exportTelemetryStreams({
    requestId, streamIds: [17n, 42n],
  }),
);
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

await connections.telemetry.reducers.importTelemetryFromJson({
  jsonData: telemetryJson,
  conflictMode: { tag: 'UpdateExisting' }
});
```

Conflict modes: `SkipExisting`, `UpdateExisting`, `FailOnConflict`.

## See Also

- [Import/Export Workflow Guide](../guides/import-export.md) — practical workflow guidance
- [Dual-Module Architecture](../architecture.md) — understanding the two-module split
