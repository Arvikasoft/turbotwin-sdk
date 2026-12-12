# Connect twins with relationships

Connect a building to its floors, follow a sensor's outputs, or store the
drop height between two conveyors. Each link has a source, a name and a target.

## Defining Relationships in DTDL

Declare the relationship in the source model's `contents`. In this example
a building can link to up to 100 floors.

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

Once both twins exist, call a Core reducer to connect them. Pass an empty array when the link has no properties. The examples assume a connected Core client in `connections.core`.

```typescript
await connections.core.reducers.addRelationship({
  sourceTwinId: 'building-a',
  targetTwinId: 'floor-1',
  relationshipName: 'hasFloor',
  properties: []
});
```

### Batch Creation

```typescript
await connections.core.reducers.addRelationships({
  relationships: [
    { sourceTwinId: 'building-a', targetTwinId: 'floor-1', relationshipName: 'hasFloor', properties: [] },
    { sourceTwinId: 'building-a', targetTwinId: 'floor-2', relationshipName: 'hasFloor', properties: [] },
    { sourceTwinId: 'building-a', targetTwinId: 'floor-3', relationshipName: 'hasFloor', properties: [] }
  ]
});
```

### Via Graph Import

In a [graph import](import-export.md), put this array inside `digitalTwinsGraph`.

```json
{
  "relationships": [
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

1. Open a twin's menu in the graph, map, 3D view or twin list. Choose
   **Create relationship**. This twin becomes the source.
2. Choose a type or a target first. Each choice filters the other. You can
   pick any highlighted target in any view. TurboTwin selects the type if
   only one fits. If none fit, check the target model.
3. Select **Create**. The source twin's relationships appear in every view.

The **Relationship** button in the twin list toolbar opens a separate dialog
where you also choose the source.

### Show relationships

Choose **Show relationships** to see outgoing links in orange and incoming links in teal. The menu shows counts as `out|in`. The graph, 3D view, map and list share this selection. The map can only draw a line if both twins have positions.

### Working with a line

- **Left-click** a line on the map to open the source twin's details for that relationship.
- **Right-click** a line on the map or in the 3D view for a menu with the type, source and target, and, for editors, **Retarget Relationship** and **Delete Relationship**. A line that carries several relationships lists them first.
- **Retarget Relationship** reuses the Create relationship form with the type fixed, so you pick the new target in any view.

## Deleting Relationships

Choose **one** of these alternatives. The last call deletes every incoming and outgoing link on the twin and cannot be undone from [History](edit-history.md).

```typescript
// By relationship ID
await connections.core.reducers.deleteRelationship({ relationshipId: 123n });

// By source, target, and name
await connections.core.reducers.deleteRelationshipByTwins({
  sourceTwinId: 'building-a',
  targetTwinId: 'floor-1',
  relationshipName: 'hasFloor'
});

// All relationships for a twin (both directions)
await connections.core.reducers.deleteAllRelationshipsForTwin({ twinId: 'floor-1' });
```

Deleting a twin with `deleteTwin` removes all of its relationships.

## Querying Relationships

Subscribe to `twin_relationship_instance` first. Once the subscription applies, filter the current rows in the local cache.

```typescript
// All outgoing relationships from a twin
const outgoing = Array.from(connections.core.db.twinRelationshipInstance.iter())
  .filter(r => r.sourceTwinId === 'building-a');

// All incoming relationships to a twin
const incoming = Array.from(connections.core.db.twinRelationshipInstance.iter())
  .filter(r => r.targetTwinId === 'floor-1');

// Relationships of a specific type
const floorLinks = Array.from(connections.core.db.twinRelationshipInstance.iter())
  .filter(r => r.sourceTwinId === 'building-a' && r.name === 'hasFloor');

// All relationships involving a twin (both directions)
const all = Array.from(connections.core.db.twinRelationshipInstance.iter())
  .filter(r => r.sourceTwinId === 'room-101' || r.targetTwinId === 'room-101');
```

## Relationships with Properties

A relationship can carry property values that describe the connection itself, like a transfer-point identifier on a `feedsInto` link or the ratio on a `pulleyDrive` link. Define them in the model first ([DTDL Modeling Guide: Relationship Properties](../dtdl/modeling-guide.md#relationship-properties-dtdl-v3)), then write values at runtime via one of three paths.

### Inline at creation

Pass an initial property list directly to `addRelationship`:

```typescript
await connections.core.reducers.addRelationship({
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

When there is exactly one outgoing link with that name, use the standard
`updateProperty<Type>` reducer. Join the relationship and property names with `#`.

```typescript
// Update a single property value on CONV-A1's outgoing 'feedsInto' relationship
await connections.core.reducers.updatePropertyDouble({
  twinId: 'CONV-A1',
  propertyName: 'feedsInto#dropHeight_meters',
  value: 2.0
});
```

Path-based updates require **exactly one** instance of the relationship on the source twin. With zero or two-or-more instances the call returns an error directing you to the id-based `updateRelationshipProperty<Type>` variant (below).

### Id-based update

When a twin has multiple outgoing relationships of the same name, address
the specific instance by its numeric `relationshipId` (from
`twinRelationshipInstance.relationshipId`):

```typescript
await connections.core.reducers.updateRelationshipPropertyDouble({
  twinId: 'CONV-A1',
  relationshipId: 12345n,
  propertyName: 'dropHeight_meters',
  value: 2.0
});
```

### Querying values

Property values land in the same `twin_property` and value tables (`primitive_property_double`, etc.) used for direct and component properties. The `twinId` on these rows is the relationship's *source* twin, and `relationshipInstanceId` is set to the relationship's id. Existing per-twin subscriptions transparently include relationship-property rows.

```typescript
const props = Array.from(connections.core.db.twinProperty.iter())
  .filter(p => p.twinId === 'CONV-A1' && p.relationshipInstanceId !== undefined);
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

This excerpt shows the relationship declarations for three model interfaces. Add `@type` and `@context` as in the building example above before importing them.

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
await connections.core.reducers.addRelationship({ sourceTwinId: 'building-a', targetTwinId: 'floor-1', relationshipName: 'hasFloor', properties: [] });
await connections.core.reducers.addRelationship({ sourceTwinId: 'floor-1', targetTwinId: 'room-101', relationshipName: 'hasRoom', properties: [] });
await connections.core.reducers.addRelationship({ sourceTwinId: 'room-101', targetTwinId: 'sensor-1', relationshipName: 'hasDevice', properties: [] });
```

### Network Topology

```typescript
// Star topology
await connections.core.reducers.addRelationship({ sourceTwinId: 'device-1', targetTwinId: 'switch-1', relationshipName: 'connectedTo', properties: [] });
await connections.core.reducers.addRelationship({ sourceTwinId: 'device-2', targetTwinId: 'switch-1', relationshipName: 'connectedTo', properties: [] });
await connections.core.reducers.addRelationship({ sourceTwinId: 'switch-1', targetTwinId: 'router-1', relationshipName: 'connectedTo', properties: [] });
```

### Traversing the Graph

Take a snapshot of the subscribed rows, then walk from the building down to its devices.

```typescript
const rows = Array.from(connections.core.db.twinRelationshipInstance.iter());
function getChildren(twinId: string, relationshipName: string): string[] {
  return rows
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
