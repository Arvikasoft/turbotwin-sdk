---
name: data-import-export
description: Bulk import and export workflows for DTDL models, twins, relationships, and telemetry
---

# Data Import & Export

TurboTwin supports bulk import/export of models, twins, relationships, and telemetry. This is useful for migrating data, backups, seeding environments, and sharing configurations.

## Import Workflows

### Import DTDL models from JSON

The simplest way to populate an environment. Pass a JSON string containing one or more DTDL model definitions:

```
call_reducer({
  reducerName: "AddModelsFromJson",
  params: {
    json: "[{\"@context\":\"dtmi:dtdl:context;3\",\"@type\":\"Interface\",\"@id\":\"dtmi:com:example:Building;1\",\"contents\":[]}]"
  }
})
```

Accepts a single model object or an array. Models are automatically sorted by dependency (inheritance, components).

### Import twins from JSON

Supports Azure Digital Twins JSON format:

```
call_reducer({
  reducerName: "AddTwinsFromJson",
  params: {
    json: "[{\"$dtId\":\"building-1\",\"$metadata\":{\"$model\":\"dtmi:com:example:Building;1\"},\"name\":\"Main Building\"}]"
  }
})
```

The JSON format uses `$dtId` for twin ID and `$metadata.$model` for the DTMI. Other top-level keys are treated as property values.

### Import relationships from JSON

```
call_reducer({
  reducerName: "AddRelationshipsFromJson",
  params: {
    json: "[{\"$sourceId\":\"building-1\",\"$targetId\":\"floor-1\",\"$relationshipName\":\"hasFloor\"}]"
  }
})
```

### Import complete graph (models + twins + relationships)

For importing an entire environment at once:

```
call_reducer({
  reducerName: "ImportDtdlGraphFromJsonWithStringModes",
  params: {
    graph_json: "<JSON from ExportGraph>",
    conflict_mode_str: "SkipExisting",
    config_mode_str: "SkipExisting"
  }
})
```

**Conflict modes:**

| Mode | Behavior |
|------|----------|
| `SkipExisting` | Skip items that already exist (safe for re-imports) |
| `MergeExisting` | An existing twin gets the imported values and keeps its other properties, position and outgoing relationships |
| `UpdateExisting` | Replace: an existing twin keeps only the imported data. Properties, position, location stream and outgoing relationships the import lacks are deleted, and so are its geometry, rig and mesh-section bindings |
| `FailOnConflict` | Error if any item already exists |

In every mode that writes models, an existing model ends up with exactly the
imported definition: properties it lacks are deleted with their values on every
twin. Ask the user before `UpdateExisting` on twins that hold data from
elsewhere.

**Config modes** (for system config entries):

| Mode | Behavior |
|------|----------|
| `SkipExisting` | Keep existing config values |
| `UpdateExisting` | Add and update the imported keys, keep the others |
| `ReplaceAll` | Delete all existing config and import fresh |

### Import telemetry from JSON

```
call_reducer({
  reducerName: "ImportTelemetryFromJsonWithStringMode",
  params: {
    json_data: "<JSON with telemetry stream definitions and data>",
    conflict_mode_str: "SkipExisting"
  }
})
```

Telemetry JSON format:

```json
{
  "telemetryStreams": {
    "location": [...],
    "complex": [...],
    "primitive": {
      "bool": [...],
      "double": [...],
      "float": [...],
      "integer": [...],
      "long": [...],
      "string": [...]
    }
  }
}
```

### Auto-create telemetry streams from graph

If models define telemetry and twins exist, auto-create matching streams with the telemetry module's `ImportDtdlGraphFromJson`. The core module has a reducer with the same name, so qualify it with the module, or `call_reducer` refuses the call as ambiguous:

```
call_reducer({
  reducerName: "telemetry:ImportDtdlGraphFromJson",
  params: {
    graph_json: "<JSON from ExportGraph>"
  }
})
```

This creates streams named `{twin_id}_{telemetry_name}` for each twin's telemetry definitions. Streams are created but **not linked** -- use `CreateTwinTelemetryLink` in the core module to establish the link.

## Export Workflows

### Export reducers return via an event table

All export reducers (`ExportGraph`, `ExportModel`, `ExportTwin`,
`ExportRelationship`, `ExportAllTelemetry`, etc.) take a caller-supplied
`request_id: u128` and deliver their JSON payload as a row on the
`export_result_event` event table. Subscribe with
`SELECT * FROM export_result_event WHERE request_id = :id AND requested_by = :identity`
and wait for the matching `on_insert`. Subscribe BEFORE calling the reducer —
the row can land before a late subscription applies.

### Export complete graph

```
call_reducer({
  reducerName: "ExportGraph",
  params: { request_id: "<u128>" }
})
// Read `export_result_event` row matching request_id — `payload` is JSON
// with `digitalTwinsModels`, `digitalTwinsGraph.digitalTwins`, and
// `digitalTwinsGraph.relationships`.
```

### Export single model

```
call_reducer({
  reducerName: "ExportModel",
  params: { request_id: "<u128>", dtmi: "dtmi:com:example:Building;1" }
})
```

### Export single twin

```
call_reducer({
  reducerName: "ExportTwin",
  params: { request_id: "<u128>", twin_id: "building-1" }
})
```

### Export single relationship

```
call_reducer({
  reducerName: "ExportRelationship",
  params: { request_id: "<u128>", relationship_id: 1 }
})
```

### Export via table queries

For custom exports, query tables directly and format the results:

```
# All twins
query_table({ tableName: "digital_twin", limit: 1000 })

# All properties
query_table({ tableName: "twin_property", limit: 5000 })

# All relationships
query_table({ tableName: "twin_relationship_instance", limit: 1000 })

# All telemetry streams (name, type, latest value, linked twins)
list_telemetry_streams({ limit: 500 })

# Twin-to-stream links (core)
query_table({ tableName: "twin_telemetry_link", limit: 1000 })
```

### Export historical data

Use temporal queries for point-in-time exports:

```
query_temporal({
  module: "core",
  sql: "SELECT * FROM digital_twin AS OF '2025-06-01T00:00:00Z'"
})
```

## Complete Import Workflow

The recommended order for importing a full environment:

1. **Import models first** -- twins require valid DTMIs

```
call_reducer({ reducerName: "AddModelsFromJson", params: { json: "<models JSON>" } })
```

2. **Import twins** -- need models to exist

```
call_reducer({ reducerName: "AddTwinsFromJson", params: { json: "<twins JSON>" } })
```

3. **Import relationships** -- need both source and target twins to exist

```
call_reducer({ reducerName: "AddRelationshipsFromJson", params: { json: "<relationships JSON>" } })
```

4. **Create telemetry streams** -- independent of twins but conventionally named after them

```
call_reducer({ reducerName: "CreateNewStream", params: { stream_type: { tag: "Double" }, stream_name: "twin-1_temperature", description: "..." } })
```

5. **Link telemetry to twins** -- needs both twin and stream to exist

```
call_reducer({ reducerName: "CreateTwinTelemetryLink", params: { twin_id: "twin-1", stream_name: "twin-1_temperature", telemetry_name: "temperature", dtdl_telemetry_id: 1 } })
```

Or use the all-in-one import:

```
call_reducer({
  reducerName: "ImportDtdlGraphFromJsonWithStringModes",
  params: {
    graph_json: "<full graph JSON>",
    conflict_mode_str: "SkipExisting",
    config_mode_str: "SkipExisting"
  }
})
```

## Tips

- **Always import models before twins** -- validation will reject twins with unknown DTMIs
- **Use `SkipExisting`** for safe re-imports that won't duplicate data
- **Increase `limit`** on `query_table` calls for large exports (default is 50)
- **Export before destructive operations** -- use `ExportGraph` as a backup
- **Relationship IDs are auto-generated** -- don't try to preserve them across imports
