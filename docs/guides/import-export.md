# Import and export a twin graph

Start with graph JSON if you already have DTDL models and twin IDs. For CSV,
Excel or JSON that needs column mapping, open **Import** and follow
[Import Studio](import-studio.md).

## The Dual-Module Import

Use a **Writer** account in an empty test project first. The examples assume
connected Core and Telemetry clients in `connections`. See
[Connect with TypeScript](../typescript/connection-manager.md).

1. Send the [graph JSON](#import-json-format) to Core. For the first run,
   reject conflicting twin IDs and leave system settings alone.
2. If the file includes exported `telemetryStreams`, import that data into
   Telemetry. Skip this step for a graph without readings.
3. Check both results. Each module commits separately. If the second call
   fails, the first import can still be present.

```typescript
const graphJson = JSON.stringify(myGraph);

await connections.core.reducers.importDtdlGraphFromJson({
  graphJson,
  conflictMode: { tag: 'FailOnConflict' },
  configMode: { tag: 'SkipExisting' }
});

if (myGraph.telemetryStreams) {
  await connections.telemetry.reducers.importTelemetryFromJson({
    jsonData: JSON.stringify({ telemetryStreams: myGraph.telemetryStreams }),
    conflictMode: { tag: 'SkipExisting' }
  });
}
```

### What Each Import Creates

| Data | Core Module Import | Telemetry Module Import |
|------|-------------------|------------------------|
| DTDL models | Yes | No |
| Twin instances | Yes | No |
| Twin properties | Yes | No |
| Relationships | Yes | No |
| Telemetry links | Yes (for ALL model telemetries) | No |
| Telemetry streams | No | Yes (streams in the supplied export) |
| Spatial metadata | Yes | No |
| System config | Yes | No |

Core creates a `twin_telemetry_link` for each declared telemetry, even
before it receives data. The default name is `{twinId}_{telemetryName}`.
Check that stream names in the Telemetry import match the links.
The similarly named Telemetry reducer `importDtdlGraphFromJson` expects a
different `twins` array for creating streams from definitions. Use
`importTelemetryFromJson` to restore exported stream values.

## Conflict Resolution

### Twin Conflict Modes (`conflictMode`)

!!! warning "Check for data loss before updating"
    `UpdateExisting` treats each imported twin as a replacement. Missing
    properties, placement and outgoing links can disappear. Both update
    and merge can remove properties from **every twin of an imported model**
    when the new definition omits them. Export the graph before proceeding.

| Mode | Behavior | Use Case |
|------|----------|----------|
| `SkipExisting` | Existing twins unchanged, only new twins created | Incremental additions |
| `UpdateExisting` | Existing twins end up with only the imported data: properties, position, location stream and outgoing relationships the import lacks are deleted, and so are their geometry, rig and mesh-section bindings | Full snapshot synchronization |
| `FailOnConflict` | Import fails if any twin exists | Clean environment setup |

To add data from another file while preserving the other twin properties,
position and outgoing relationships, use the string-mode reducer. This
still replaces matching model definitions.

```typescript
await connections.core.reducers.importDtdlGraphFromJsonWithStringModes({
  graphJson,
  conflictModeStr: 'MergeExisting',
  configModeStr: 'SkipExisting'
});
```

### System Config Modes (`configMode`)

| Mode | Behavior |
|------|----------|
| `UpdateExisting` | Add new keys, update existing keys, preserve unmentioned keys (merge) |
| `ReplaceAll` | Delete all existing config, replace with import config |
| `SkipExisting` | Ignore config in the import entirely |

For example, start with `region` and `version`, then import `region` and
`environment`. **UpdateExisting** retains `version` while **ReplaceAll**
leaves only `region` and `environment`.

### Model Conflicts

Before updating an existing DTMI, compare the model's full `contents` array
with the incoming definition. `UpdateExisting` and `MergeExisting` apply the
imported definition, including removal of omitted properties and their
values. Use `SkipExisting` to keep existing definitions.

### Telemetry Conflict Modes

Choose how `importTelemetryFromJson` handles existing streams.

| Mode | Behavior |
|------|----------|
| `SkipExisting` | Skip streams that already exist |
| `UpdateExisting` | Update streams in place and preserve their IDs |
| `FailOnConflict` | Error if any stream exists |

## Import JSON Format

Use the envelope from `exportGraph`. The sample defines two models and two
twins so both ends of the `locatedIn` relationship exist.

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
      "@id": "dtmi:com:example:Building;1",
      "contents": []
    },
    {
      "@context": "dtmi:dtdl:context;3",
      "@type": "Interface",
      "@id": "dtmi:com:example:Sensor;1",
      "contents": [
        { "@type": "Property", "name": "manufacturer", "schema": "string" },
        { "@type": "Telemetry", "name": "temperature", "schema": "double" },
        { "@type": "Relationship", "name": "locatedIn", "target": "dtmi:com:example:Building;1" }
      ]
    }
  ],
  "digitalTwinsGraph": {
    "digitalTwins": [
      {
        "$dtId": "building-a",
        "$metadata": { "$model": "dtmi:com:example:Building;1" }
      },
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

Export reducers return data through the `export_result_event` table.
Subscribe before requesting the export. Match the event to both your
identity and a fresh request ID. Authorization errors reject the call.
A business error, such as a missing twin, appears in a row with
`success: false`.

The following helper works with either connection. Copy it into your
application. It requires a connected client and Web Crypto.

```typescript
import type { CoreDbConnection, TelemetryDbConnection } from '@turbotwin/sdk';

async function awaitExport<T = unknown>(
  conn: CoreDbConnection | TelemetryDbConnection,
  run: (requestId: bigint) => Promise<void>
): Promise<T> {
  const identity = conn.identity?.toHexString();
  if (!identity) throw new Error('Connect before exporting');
  const [hi, lo] = crypto.getRandomValues(new BigUint64Array(2));
  const requestId = (hi << 64n) | lo;
  const table = conn.db.exportResultEvent;
  const sql = `SELECT * FROM export_result_event
    WHERE request_id = ${requestId} AND requested_by = x'${identity}'`;
  let subscription: { unsubscribe(): void } | undefined;
  let timer: ReturnType<typeof setTimeout> | undefined;
  let detach: (() => void) | undefined;

  try {
    return await new Promise<T>((resolve, reject) => {
      const receive = (_ctx: unknown, row: {
        requestId: bigint; success: boolean; payload: string; error?: string;
      }) => {
        if (row.requestId !== requestId) return;
        if (!row.success) return reject(new Error(row.error ?? 'Export failed'));
        try { resolve(JSON.parse(row.payload)); } catch (e) { reject(e); }
      };
      table.onInsert(receive);
      detach = () => table.removeOnInsert(receive);
      timer = setTimeout(() => reject(new Error('Export timed out')), 30_000);
      subscription = conn.subscriptionBuilder()
        .onError(() => reject(new Error('Subscription failed')))
        .onApplied(() => { run(requestId).catch(reject); })
        .subscribe([sql]);
    });
  } finally {
    clearTimeout(timer);
    detach?.();
    subscription?.unsubscribe();
  }
}
```

Combine the two results for a graph with current readings. Use
[temporal queries](../typescript/temporal-queries.md) for historical values.

```typescript
const graph = await awaitExport<Record<string, unknown>>(
  connections.core,
  (requestId) => connections.core.reducers.exportGraph({ requestId }),
);
const telemetry = await awaitExport<{ telemetryStreams: unknown }>(
  connections.telemetry,
  (requestId) => connections.telemetry.reducers.exportAllTelemetry({ requestId }),
);
const exportJson = JSON.stringify({ ...graph, telemetryStreams: telemetry.telemetryStreams }, null, 2);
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
    requestId, streamName: 'sensor-001_temperature',
  }),
);
```

## Best Practices

Choose conflict modes based on the data you intend to change. Replacing
an incomplete snapshot can delete data in any environment.

### Data Migration Workflow

1. Call `await connections.core.reducers.validateDataIntegrity({})` before
   migrating. It reports the count of broken references on failure and
   logs details without changing the graph.
2. Save the original export. Verify that you can load it into an empty
   test project before changing an existing one.
3. Review the [conflict modes](#conflict-resolution) for twins, models,
   system configuration and streams separately.
4. Import into the intended project. Validate integrity again and compare
   twin IDs, relationships, stream names and readings with your source.

You don't need to clear the target before an import. Treat any
[bulk deletion](../api-reference/system.md) as a separate operation.

## See Also

- [Graph Reducers Reference](../api-reference/graph.md) — full reducer signatures
- [System Reducers](../api-reference/system.md) — data management operations
- [TurboTwin Extension](../dtdl/turbotwin-extension.md) — the `$turboTwin` block format
