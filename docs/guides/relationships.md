# Relationship Patterns

Relationships define directed connections between digital twins, forming the **twin graph**. This guide covers how to define relationships in DTDL models, create them at runtime, and query the graph.

## Defining Relationships in DTDL

Relationships are defined in a model's `contents` array:

```json
{
  "@context": "dtmi:dtdl:context;4",
  "@id": "dtmi:com:example:Building;1",
  "@type": "Interface",
  "contents": [
    { "@type": "Property", "name": "name", "schema": "string" },
    {
      "@type": "Relationship",
      "name": "hasFloor",
      "target": "dtmi:com:example:Floor;1",
      "maxMultiplicity": 100,
      "displayName": "Has Floor"
    }
  ]
}
```

### Relationship Fields

| Field | Required | Description |
|-------|----------|-------------|
| `name` | Yes | Identifier used when creating instances |
| `target` | No | Restricts valid target model types. Omit for untyped relationships |
| `maxMultiplicity` | No | Max instances of this relationship type per twin |
| `displayName` | No | Human-readable label |

### Typed vs Untyped

**Typed** — only twins of the specified model (or compatible models via inheritance) can be targets:

```json
{ "@type": "Relationship", "name": "hasFloor", "target": "dtmi:com:example:Floor;1" }
```

**Untyped** — any twin can be a target:

```json
{ "@type": "Relationship", "name": "relatesTo" }
```

## Creating Relationships

Relationships are created at runtime via reducers (unlike components, which are created automatically).

```typescript
connections.core.reducers.addRelationship({
  sourceTwinId: 'building-a',
  targetTwinId: 'floor-1',
  relationshipName: 'hasFloor',
  properties: []  // optional; see "Relationships with Properties" below
});
```

### Batch Creation

```typescript
connections.core.reducers.addRelationships({
  relationships: [
    { sourceTwinId: 'building-a', targetTwinId: 'floor-1', relationshipName: 'hasFloor', properties: [] },
    { sourceTwinId: 'building-a', targetTwinId: 'floor-2', relationshipName: 'hasFloor', properties: [] },
    { sourceTwinId: 'building-a', targetTwinId: 'floor-3', relationshipName: 'hasFloor', properties: [] }
  ]
});
```

### Via Graph Import

Relationships can also be created as part of a graph import:

```json
{
  "$relationships": [
    { "$sourceId": "building-a", "$targetId": "floor-1", "$relationshipName": "hasFloor" },
    { "$sourceId": "floor-1", "$targetId": "room-101", "$relationshipName": "hasRoom" }
  ]
}
```

## In the web client

### Relationship properties on a model

In **Create DTDL Model**, each relationship row has a collapsed **Relationship properties (n)** toggle that opens the same property editor as the model's own properties. Property names are required and must be unique within the relationship.

**Model Details > Add Relationship** has the same toggle. The relationship is added first, then each property. If a property fails, the error names it and the relationship stays in place.

### Create relationship

Open a twin's menu in the graph, the map, the 3D view or the twin list and choose **Create relationship**. The target can be picked in any of these views, not only the one you started in.

- The type and target dropdowns show together and narrow each other. With no type chosen, every twin that some type accepts is highlighted and clickable.
- If only one type fits, it is selected for you. If no type fits, a red line says so and **Create** stays disabled.
- After creating, the source twin's relationships are shown in every view.

The **Relationship** button in the twin list toolbar (no source twin) opens the older dialog instead.

### Show relationships

**Show relationships** in a twin's menu toggles its relationship lines in both directions: orange for outgoing, teal for incoming. One shared set of shown relationships is drawn in the 3D view, map, graph and list. The menu entry ends with an `out|in` count. On the map, twins without a position get no line.

### Working with a line

- **Left-click** a line on the map to open the source twin's details for that relationship.
- **Right-click** a line on the map or in the 3D view for a menu with the type, source and target, and, for editors, **Retarget Relationship** and **Delete Relationship**. A line that carries several relationships lists them first.
- **Retarget Relationship** reuses the Create relationship form with the type fixed, so you pick the new target in any view.

## Deleting Relationships

```typescript
// By relationship ID
connections.core.reducers.deleteRelationship({ relationshipId: 123n });

// By source, target, and name
connections.core.reducers.deleteRelationshipByTwins({
  sourceTwinId: 'building-a',
  targetTwinId: 'floor-1',
  relationshipName: 'hasFloor'
});

// All relationships for a twin (both directions)
connections.core.reducers.deleteAllRelationshipsForTwin({ twinId: 'floor-1' });
```

Note: `deleteTwin` automatically removes all relationships for the deleted twin.

## Querying Relationships

```typescript
// All outgoing relationships from a twin
const outgoing = connections.core.db.twin_relationship_instance
  .filter(r => r.sourceTwinId === 'building-a');

// All incoming relationships to a twin
const incoming = connections.core.db.twin_relationship_instance
  .filter(r => r.targetTwinId === 'floor-1');

// Relationships of a specific type
const floors = connections.core.db.twin_relationship_instance
  .filter(r => r.sourceTwinId === 'building-a' && r.name === 'hasFloor');

// All relationships involving a twin (both directions)
const all = connections.core.db.twin_relationship_instance
  .filter(r => r.sourceTwinId === 'room-101' || r.targetTwinId === 'room-101');
```

## Relationships with Properties

A relationship can carry property values that describe the connection itself, like a transfer-point identifier on a `feedsInto` link or the ratio on a `pulleyDrive` link. Define them in the model first ([DTDL Modeling Guide: Relationship Properties](../dtdl/modeling-guide.md#relationship-properties-dtdl-v3)), then write values at runtime via one of three paths.

### Inline at creation

Pass an initial property list directly to `addRelationship`:

```typescript
connections.core.reducers.addRelationship({
  sourceTwinId: 'CONV-A1',
  targetTwinId: 'CONV-A2',
  relationshipName: 'feedsInto',
  properties: [
    { name: 'transferPointId', value: { tag: 'Primitive', value: { tag: 'String', value: 'TP-01' } } },
    { name: 'dropHeight_meters', value: { tag: 'Primitive', value: { tag: 'Double', value: 1.5 } } },
    { name: 'hasDustSuppression', value: { tag: 'Primitive', value: { tag: 'Boolean', value: true } } }
  ]
});
```

If any property value fails to insert (unknown name, schema mismatch), the entire relationship creation rolls back.

### Path-based update

Use the same `updateProperty<Type>` reducers that already handle direct
and component properties, and put the relationship name in front of the
property with `#`. The server (`helpers/component_path.rs`) parses
`relationship#property` and routes the update to the matching
relationship instance.

```typescript
// Update a single property value on twin-a's outgoing 'feedsInto' relationship
connections.core.reducers.updatePropertyDouble({
  twinId: 'CONV-A1',
  propertyName: 'feedsInto#dropHeight_meters',
  value: 2.0
});
```

Path-based updates require **exactly one** instance of the relationship on the source twin. With zero or two-or-more instances the call returns an error directing you to the id-based `updateRelationshipProperty<Type>` variant (below).

### Id-based update

When a twin has multiple outgoing relationships of the same name, address
the specific instance by its numeric `relationshipId` (from
`twin_relationship_instance.id`):

```typescript
connections.core.reducers.updateRelationshipPropertyDouble({
  twinId: 'CONV-A1',
  relationshipId: 12345n,
  propertyName: 'dropHeight_meters',
  value: 2.0
});
```

### Querying values

Property values land in the same `twin_property` and value tables (`primitive_property_double`, etc.) used for direct and component properties. The `twinId` on these rows is the relationship's *source* twin, and `relationshipInstanceId` is set to the relationship's id. Existing per-twin subscriptions transparently include relationship-property rows.

```typescript
const props = connections.core.db.twin_property
  .filter(p => p.twinId === 'CONV-A1' && p.relationshipInstanceId !== null);
// To group by relationship instance:
const byRel = new Map();
for (const p of props) {
  const key = p.relationshipInstanceId!;
  if (!byRel.has(key)) byRel.set(key, []);
  byRel.get(key).push(p);
}
```

### Cleanup

Deleting a relationship (via `deleteRelationship`, `deleteRelationshipByTwins`, `deleteAllRelationshipsForTwin`, or implicitly via `deleteTwin`) removes all of its property rows in the same transaction. No manual cleanup needed.

## Common Patterns

### Physical Hierarchy

Model a building with floors and rooms:

```json
[
  {
    "@id": "dtmi:com:example:Building;1",
    "contents": [
      { "@type": "Relationship", "name": "hasFloor", "target": "dtmi:com:example:Floor;1" }
    ]
  },
  {
    "@id": "dtmi:com:example:Floor;1",
    "contents": [
      { "@type": "Relationship", "name": "hasRoom", "target": "dtmi:com:example:Room;1" }
    ]
  },
  {
    "@id": "dtmi:com:example:Room;1",
    "contents": [
      { "@type": "Relationship", "name": "hasDevice" }
    ]
  }
]
```

```typescript
connections.core.reducers.addRelationship({ sourceTwinId: 'building-a', targetTwinId: 'floor-1', relationshipName: 'hasFloor' });
connections.core.reducers.addRelationship({ sourceTwinId: 'floor-1', targetTwinId: 'room-101', relationshipName: 'hasRoom' });
connections.core.reducers.addRelationship({ sourceTwinId: 'room-101', targetTwinId: 'sensor-1', relationshipName: 'hasDevice' });
```

### Network Topology

```typescript
// Star topology
connections.core.reducers.addRelationship({ sourceTwinId: 'device-1', targetTwinId: 'switch-1', relationshipName: 'connectedTo' });
connections.core.reducers.addRelationship({ sourceTwinId: 'device-2', targetTwinId: 'switch-1', relationshipName: 'connectedTo' });
connections.core.reducers.addRelationship({ sourceTwinId: 'switch-1', targetTwinId: 'router-1', relationshipName: 'connectedTo' });
```

### Traversing the Graph

Walk a hierarchy from building down to devices:

```typescript
function getChildren(twinId: string, relationshipName: string): string[] {
  return connections.core.db.twin_relationship_instance
    .filter(r => r.sourceTwinId === twinId && r.name === relationshipName)
    .map(r => r.targetTwinId);
}

const floors = getChildren('building-a', 'hasFloor');
for (const floorId of floors) {
  const rooms = getChildren(floorId, 'hasRoom');
  for (const roomId of rooms) {
    const devices = getChildren(roomId, 'hasDevice');
    console.log(`${roomId}: ${devices.length} devices`);
  }
}
```

## Validation

For active twins, the system validates:

- Source and target twins exist
- Relationship name is defined in the source twin's DTDL model
- Target twin's model is compatible with the relationship's `target` (if specified)
- `maxMultiplicity` is not exceeded

Orphaned twins (whose model has been deleted) skip validation — relationships can still be created but without schema checks.

## See Also

- [Relationship Reducers Reference](../api-reference/relationships.md) — full reducer signatures
- [DTDL Modeling Guide](../dtdl/modeling-guide.md#relationships) — defining relationships in models
- [DTDL Inheritance](../dtdl/inheritance.md) — inherited relationships
