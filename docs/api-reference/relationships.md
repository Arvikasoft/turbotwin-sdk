# Relationship Reducers

Use Core to link two twins. Direction matters. In `room-101 locatedIn building-a`, the room is the source and its model must define `locatedIn`. The building is the target.

## Overview

| Reducer | Purpose |
|---------|---------|
| `addRelationship` | Create a single relationship |
| `addRelationships` | Create multiple relationships (batch) |
| `deleteRelationship` | Delete by relationship ID |
| `deleteRelationshipByTwins` | Delete by source/target/name |
| `deleteAllRelationshipsForTwin` | Delete all relationships for a twin |

## addRelationship

Supply the two IDs, the relationship name and any initial property values. Pass an empty array if you have no values to set.

```typescript
await connections.core.reducers.addRelationship({
  sourceTwinId: 'room-101',
  targetTwinId: 'building-a',
  relationshipName: 'locatedIn',
  properties: []
});
```

| Parameter | Type | Description |
|-----------|------|-------------|
| `sourceTwinId` | string | Source twin |
| `targetTwinId` | string | Target twin |
| `relationshipName` | string | Relationship type (must be defined in the source twin's model) |
| `properties` | array | Initial property values (DTDL v3+ relationship properties). Empty if the relationship carries no properties or you don't want to set values yet. |

For active twins, Core checks the following conditions.

- Source twin exists
- Target twin exists
- Relationship name defined in source model
- Target type compatible with schema (if `target` is specified in the model)
- Each property name in `properties` is defined on the relationship's schema

If any property fails validation, the whole creation rolls back. See [Relationships with Properties](../guides/relationships.md#relationships-with-properties) for the value shapes and the path-based update API.

## addRelationships

To link several rooms in one transaction, use this batch in place of the single call above.

```typescript
await connections.core.reducers.addRelationships({
  relationships: [
    { sourceTwinId: 'room-101', targetTwinId: 'building-a', relationshipName: 'locatedIn', properties: [] },
    { sourceTwinId: 'room-102', targetTwinId: 'building-a', relationshipName: 'locatedIn', properties: [] }
  ]
});
```

## deleteRelationship

Use the ID from the relationship row to remove one link.

```typescript
await connections.core.reducers.deleteRelationship({ relationshipId: 12345n });
```

## deleteRelationshipByTwins

If you know both endpoints and the relationship name, you can skip the ID lookup.

```typescript
await connections.core.reducers.deleteRelationshipByTwins({
  sourceTwinId: 'room-101',
  targetTwinId: 'building-a',
  relationshipName: 'locatedIn'
});
```

## deleteAllRelationshipsForTwin

Remove all links to and from a twin while keeping the twin itself.

```typescript
await connections.core.reducers.deleteAllRelationshipsForTwin({ twinId: 'room-101' });
```

When deleting the twin, `deleteTwin` already removes its links.

## Querying Relationships

Subscribe to `twin_relationship_instance` and filter the cached links by direction.

```typescript
const links = [...connections.core.db.twinRelationshipInstance.iter()];

// Outgoing relationships from a twin
const outgoing = links.filter(r => r.sourceTwinId === 'building-a');

// Incoming relationships to a twin
const incoming = links.filter(r => r.targetTwinId === 'building-a');

// Specific relationship type
const contains = links.filter(r => r.sourceTwinId === 'building-a' && r.name === 'hasFloor');
```

## Common Patterns

### Building a Hierarchy

Start with an empty project containing the three models below. Define `hasFloor` on Building and `hasRoom` on Floor.

```typescript
// Create twins
await connections.core.reducers.addTwin({ twinData: { twinId: 'building-a', dtmi: 'dtmi:com:example:Building;1' } });
await connections.core.reducers.addTwin({ twinData: { twinId: 'floor-1', dtmi: 'dtmi:com:example:Floor;1' } });
await connections.core.reducers.addTwin({ twinData: { twinId: 'room-101', dtmi: 'dtmi:com:example:Room;1' } });

// Create hierarchy
await connections.core.reducers.addRelationship({
  sourceTwinId: 'building-a', targetTwinId: 'floor-1', relationshipName: 'hasFloor', properties: []
});
await connections.core.reducers.addRelationship({
  sourceTwinId: 'floor-1', targetTwinId: 'room-101', relationshipName: 'hasRoom', properties: []
});
```

### Network Topology

```typescript
await connections.core.reducers.addRelationship({
  sourceTwinId: 'device-1', targetTwinId: 'switch-1', relationshipName: 'connectedTo', properties: []
});
await connections.core.reducers.addRelationship({
  sourceTwinId: 'switch-1', targetTwinId: 'router-1', relationshipName: 'connectedTo', properties: []
});
```

### DTDL Relationship Definition

Add the definition to the source model’s `contents` array.

```json
{
  "@type": "Relationship",
  "name": "hasFloor",
  "target": "dtmi:com:example:Floor;1",
  "maxMultiplicity": 100
}
```

- **`target`** (optional): Restricts valid target types. Omit for untyped relationships.
- **`maxMultiplicity`** (optional): Maximum number of relationships of this type from a single twin.
