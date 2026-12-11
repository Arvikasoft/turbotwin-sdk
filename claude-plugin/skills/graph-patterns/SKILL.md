---
name: graph-patterns
description: Common twin graph hierarchies and relationship patterns for TurboTwin
---

# Twin Graph Patterns

Digital twins form a graph through relationships. This skill covers common hierarchy patterns, how to build them, and how to query them.

## Relationship Basics

A relationship connects a **source twin** to a **target twin** with a **named edge**:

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

Relationships are directional. `building-hq --hasFloor--> floor-1` does not imply `floor-1 --hasFloor--> building-hq`.

## Common Hierarchy Patterns

### Building / Facility

```
Building
  └── hasFloor → Floor
        └── hasRoom → Room
              └── hasDevice → Device (sensor, actuator, etc.)
```

Models:

```json
[
  {
    "@id": "dtmi:com:example:Building;1",
    "contents": [
      { "@type": "Property", "name": "name", "schema": "string" },
      { "@type": "Property", "name": "address", "schema": "string" },
      { "@type": "Relationship", "name": "hasFloor", "target": "dtmi:com:example:Floor;1" }
    ]
  },
  {
    "@id": "dtmi:com:example:Floor;1",
    "contents": [
      { "@type": "Property", "name": "floorNumber", "schema": "integer" },
      { "@type": "Relationship", "name": "hasRoom", "target": "dtmi:com:example:Room;1" }
    ]
  },
  {
    "@id": "dtmi:com:example:Room;1",
    "contents": [
      { "@type": "Property", "name": "name", "schema": "string" },
      { "@type": "Telemetry", "name": "temperature", "schema": "double" },
      { "@type": "Relationship", "name": "hasDevice" }
    ]
  }
]
```

### Factory / Manufacturing

```
Factory
  └── hasLine → ProductionLine
        └── hasMachine → Machine
              └── hasSensor → Sensor
```

### Fleet / Vehicle Tracking

```
Fleet
  └── hasVehicle → Vehicle
        └── hasComponent → Component (engine, battery, etc.)
```

### Energy / Utility

```
Grid
  └── hasSubstation → Substation
        └── hasTransformer → Transformer
              └── hasFeeder → Feeder
```

### Generic Parent-Child

When the hierarchy is simple or domain-agnostic:

```
Parent --hasChild--> Child
Child --isPartOf--> Parent (optional inverse)
Container --contains--> Item
```

## Building a Hierarchy

### Top-down approach (recommended)

1. Create the root twin first
2. Create children
3. Wire relationships from parent to children

```
# 1. Create all twins
call_reducer({
  reducerName: "AddTwins",
  params: {
    twins: [
      { twin_id: "factory-main", dtmi: "dtmi:com:example:Factory;1" },
      { twin_id: "line-a", dtmi: "dtmi:com:example:ProductionLine;1" },
      { twin_id: "line-b", dtmi: "dtmi:com:example:ProductionLine;1" },
      { twin_id: "machine-a1", dtmi: "dtmi:com:example:Machine;1" },
      { twin_id: "machine-a2", dtmi: "dtmi:com:example:Machine;1" },
      { twin_id: "machine-b1", dtmi: "dtmi:com:example:Machine;1" }
    ]
  }
})

# 2. Wire all relationships
call_reducer({
  reducerName: "AddRelationships",
  params: {
    relationships: [
      { source_twin_id: "factory-main", target_twin_id: "line-a", relationship_name: "hasLine", properties: [] },
      { source_twin_id: "factory-main", target_twin_id: "line-b", relationship_name: "hasLine", properties: [] },
      { source_twin_id: "line-a", target_twin_id: "machine-a1", relationship_name: "hasMachine", properties: [] },
      { source_twin_id: "line-a", target_twin_id: "machine-a2", relationship_name: "hasMachine", properties: [] },
      { source_twin_id: "line-b", target_twin_id: "machine-b1", relationship_name: "hasMachine", properties: [] }
    ]
  }
})
```

### Bottom-up approach

When leaf nodes are known first:

1. Create leaf twins (sensors, devices)
2. Create intermediate twins (rooms, machines)
3. Create root twins (buildings, factories)
4. Wire relationships at each level

## Querying the Graph

### Get all relationships

```
query_table({ tableName: "twin_relationship_instance" })
```

### Get children of a twin

```
query_table({
  tableName: "twin_relationship_instance",
  filterField: "sourceTwinId",
  filterValue: "building-hq"
})
```

### Get parent of a twin

```
query_table({
  tableName: "twin_relationship_instance",
  filterField: "targetTwinId",
  filterValue: "floor-1"
})
```

### Get relationships by type

```
query_table({
  tableName: "twin_relationship_instance",
  filterField: "name",
  filterValue: "hasFloor"
})
```

### Find all twins of a type (flat query)

```
query_table({
  tableName: "digital_twin",
  filterField: "dtmi",
  filterValue: "dtmi:com:example:Room;1"
})
```

### Search for a twin by name

```
search_tables({ query: "Conference Room" })
```

## Traversal Patterns

SpacetimeDB does not support recursive graph queries in a single call. To traverse a hierarchy:

### Walk one level at a time

1. Query children of root: `filterField: "sourceTwinId", filterValue: "root-id"`
2. For each child, query its children
3. Repeat until leaf nodes

### Collect full subtree

1. Start with root twin ID
2. Query `twin_relationship_instance` with `sourceTwinId = current`
3. Collect all `targetTwinId` values
4. Recurse for each target
5. Build tree structure from results

### Find root nodes

Root nodes have no incoming relationships of parent-child types:

1. Get all `targetTwinId` values from `twin_relationship_instance`
2. Get all twins from `digital_twin`
3. Twins not appearing as targets are likely roots

## Relationship Naming Conventions

| Pattern | Forward | Inverse (optional) |
|---------|---------|---------------------|
| Containment | `hasFloor`, `hasRoom`, `hasDevice` | `isPartOf`, `belongsTo` |
| Generic parent-child | `hasChild`, `contains` | `isPartOf`, `isChildOf` |
| Connectivity | `connectedTo`, `feedsInto` | `receivesFrom` |
| Monitoring | `monitors`, `observes` | `monitoredBy` |
| Control | `controls`, `manages` | `controlledBy` |

## Best Practices

1. **Use consistent relationship names** across the graph -- `hasChild` everywhere, not `hasChild` for some and `contains` for others
2. **Define relationship targets in DTDL models** to enforce type constraints
3. **Create all twins before wiring relationships** -- relationships fail if either twin does not exist
4. **Use batch operations** (`AddRelationships`) for large graphs
5. **Keep hierarchies shallow** -- 3-5 levels is typical
6. **One parent per child** for tree structures -- avoid multiple parents pointing to the same child unless the graph is intentionally a DAG
