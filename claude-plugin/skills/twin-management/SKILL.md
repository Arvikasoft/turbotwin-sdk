---
name: twin-management
description: Creating, updating, and querying digital twins and their properties in TurboTwin
---

# Twin Management

Digital twins are instances of DTDL models. Each twin has a unique ID, a reference to its model (DTMI), and can have properties and relationships.

## Creating Twins

### Single twin

Use the **AddTwin** reducer. The `twin_data` parameter is an object with `twin_id` and `dtmi`:

```
call_reducer({
  reducerName: "AddTwin",
  params: {
    twin_data: {
      twin_id: "building-hq",
      dtmi: "dtmi:com:example:Building;1"
    }
  }
})
```

### Multiple twins

Use **AddTwins** for batch creation:

```
call_reducer({
  reducerName: "AddTwins",
  params: {
    twins: [
      { twin_id: "floor-1", dtmi: "dtmi:com:example:Floor;1" },
      { twin_id: "floor-2", dtmi: "dtmi:com:example:Floor;1" },
      { twin_id: "room-101", dtmi: "dtmi:com:example:Room;1" },
      { twin_id: "room-102", dtmi: "dtmi:com:example:Room;1" }
    ]
  }
})
```

### From JSON (Azure Digital Twins format)

Use **AddTwinsFromJson** for importing twins from JSON. Supports Azure Digital Twins JSON format with TurboTwin extensions:

```
call_reducer({
  reducerName: "AddTwinsFromJson",
  params: {
    json: "[{\"$dtId\": \"sensor-1\", \"$metadata\": {\"$model\": \"dtmi:com:example:Sensor;1\"}}]"
  }
})
```

### Complete twin with properties and relationships

**AddTwinComplete** creates a twin with all its data in one call. Its `twin_data` is a full `TwinGraphData`: `twin`, `components`, `properties`, `relationships` and `telemetryLinks` (plus optional `metadata`, `visualAsset`, `ueClass`). Read its schema with `get_reducer_info` before you build one. For a twin plus a few properties, `AddTwin` followed by `UpdateProperty<Type>` calls is simpler.

## Updating Properties

Properties are updated using type-specific reducers. The pattern is `UpdateProperty<Type>`:

### String properties

```
call_reducer({
  reducerName: "UpdatePropertyString",
  params: { twin_id: "building-hq", property_name: "name", value: "Headquarters" }
})
```

### Double (number) properties

```
call_reducer({
  reducerName: "UpdatePropertyDouble",
  params: { twin_id: "room-101", property_name: "area", value: 25.5 }
})
```

### Boolean properties

```
call_reducer({
  reducerName: "UpdatePropertyBoolean",
  params: { twin_id: "sensor-1", property_name: "isActive", value: true }
})
```

### Integer properties

```
call_reducer({
  reducerName: "UpdatePropertyInteger",
  params: { twin_id: "floor-1", property_name: "floorNumber", value: 1 }
})
```

### Common property update reducers

Every DTDL primitive schema has its own reducer (also `Short`, `Byte`, `Decimal`, `Time`, `Uuid`, `Bytes` and the unsigned types); `search_reducers` lists them.

| Reducer | Schema Type |
|---------|-------------|
| `UpdatePropertyString` | string |
| `UpdatePropertyDouble` | double (f64) |
| `UpdatePropertyFloat` | float (f32) |
| `UpdatePropertyInteger` | integer (i32) |
| `UpdatePropertyLong` | long (i64) |
| `UpdatePropertyBoolean` | boolean |
| `UpdatePropertyDateTime` | dateTime |
| `UpdatePropertyDate` | date |
| `UpdatePropertyDuration` | duration |
| `UpdatePropertyComplex` | Array, Map, Object, Enum |

All take `twin_id`, `property_name`, and `value` as parameters.

## Creating Relationships

### Single relationship

```
call_reducer({
  reducerName: "AddRelationship",
  params: {
    source_twin_id: "building-hq",
    target_twin_id: "floor-1",
    relationship_name: "hasFloor",
    properties: []
  }
})
```

### Multiple relationships

```
call_reducer({
  reducerName: "AddRelationships",
  params: {
    relationships: [
      { source_twin_id: "building-hq", target_twin_id: "floor-1", relationship_name: "hasFloor", properties: [] },
      { source_twin_id: "building-hq", target_twin_id: "floor-2", relationship_name: "hasFloor", properties: [] },
      { source_twin_id: "floor-1", target_twin_id: "room-101", relationship_name: "hasRoom", properties: [] },
      { source_twin_id: "floor-1", target_twin_id: "room-102", relationship_name: "hasRoom", properties: [] }
    ]
  }
})
```

## Querying Twins

### List all twins

```
query_table({ tableName: "digital_twin" })
```

### Find a specific twin

```
query_table({ tableName: "digital_twin", filterField: "twinId", filterValue: "building-hq" })
```

### Find twins by model type

```
query_table({ tableName: "digital_twin", filterField: "dtmi", filterValue: "dtmi:com:example:Room;1" })
```

### Get properties for a twin

`get_twin_info` returns a twin's properties with their current values. `twin_property` holds the property names only; the values live in `primitive_property_<type>` (and `complex_property`), keyed by `propertyId`:

```
get_twin_info({ twinId: "room-101" })
query_table({ tableName: "twin_property", filterField: "twinId", filterValue: "room-101" })
query_table({ tableName: "primitive_property_double", filterField: "twinId", filterValue: "room-101" })
```

### Get relationships from a twin

```
query_table({ tableName: "twin_relationship_instance", filterField: "sourceTwinId", filterValue: "building-hq" })
```

### Get relationships to a twin

```
query_table({ tableName: "twin_relationship_instance", filterField: "targetTwinId", filterValue: "floor-1" })
```

### Search across all tables

```
search_tables({ query: "sensor" })
```

## Linking Telemetry

After creating telemetry streams (see telemetry-patterns skill), link them to twins:

```
call_reducer({
  reducerName: "CreateTwinTelemetryLink",
  params: {
    twin_id: "room-101",
    stream_name: "room-101_temperature",
    telemetry_name: "temperature",
    dtdl_telemetry_id: 1
  }
})
```

Query links:

```
query_table({ tableName: "twin_telemetry_link", filterField: "twinId", filterValue: "room-101" })
```

## Key Tables

| Table | Primary Key | Description |
|-------|-------------|-------------|
| `digital_twin` | `twinId` | All twin instances |
| `twin_property` | `propertyId` | Property names per twin (values in `primitive_property_<type>`) |
| `twin_relationship_instance` | `relationshipId` | Relationship instances |
| `twin_telemetry_link` | `linkId` | Twin-to-stream links |

## Twin ID Best Practices

1. **Use descriptive, hierarchical IDs**: `building-hq`, `floor-1`, `room-101`, `sensor-temp-101`
2. **Use lowercase with hyphens**: consistent, URL-safe
3. **Include type hint in ID**: `pump-main`, `valve-inlet-3`
4. **Avoid spaces and special characters**
5. **IDs are permanent** -- choose carefully, they cannot be renamed

## Common Workflow

1. Import DTDL models (see dtdl-models skill)
2. Create twins from models with `AddTwin` or `AddTwins`
3. Set properties with `UpdateProperty<Type>` reducers
4. Wire relationships with `AddRelationship` or `AddRelationships`
5. Create telemetry streams and link them (see telemetry-patterns skill)
6. Verify with `query_table` calls
