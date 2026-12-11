# Relationship Reducers

Relationship reducers manage directed connections between twins. All relationship reducers run in the **Core Module**.

## Overview

| Reducer | Purpose |
|---------|---------|
| `addRelationship` | Create a single relationship |
| `addRelationships` | Create multiple relationships (batch) |
| `deleteRelationship` | Delete by relationship ID |
| `deleteRelationshipByTwins` | Delete by source/target/name |
| `deleteAllRelationshipsForTwin` | Delete all relationships for a twin |

## addRelationship

Create a directed relationship between two twins, optionally with initial values for any properties defined on the relationship.

```typescript
connections.core.reducers.addRelationship({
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

**Validation** (for active twins):

- Source twin exists
- Target twin exists
- Relationship name defined in source model
- Target type compatible with schema (if `target` is specified in the model)
- Each property name in `properties` is defined on the relationship's schema

If any property fails validation, the whole creation rolls back. See [Relationships with Properties](../guides/relationships.md#relationships-with-properties) for the value shapes and the path-based update API.

## addRelationships

Batch-create multiple relationships:

```typescript
connections.core.reducers.addRelationships({
  relationships: [
    { sourceTwinId: 'room-101', targetTwinId: 'building-a', relationshipName: 'locatedIn', properties: [] },
    { sourceTwinId: 'room-102', targetTwinId: 'building-a', relationshipName: 'locatedIn', properties: [] }
  ]
});
```

## deleteRelationship

Delete a relationship by its ID:

```typescript
connections.core.reducers.deleteRelationship({ relationshipId: 12345n });
```

## deleteRelationshipByTwins

Delete a specific relationship by source, target, and name:

```typescript
connections.core.reducers.deleteRelationshipByTwins({
  sourceTwinId: 'room-101',
  targetTwinId: 'building-a',
  relationshipName: 'locatedIn'
});
```

## deleteAllRelationshipsForTwin

Delete all relationships (incoming and outgoing) for a twin:

```typescript
connections.core.reducers.deleteAllRelationshipsForTwin({ twinId: 'room-101' });
```

Note: `deleteTwin` calls this automatically.

## Querying Relationships

Relationships are queried via client subscriptions:

```typescript
// Outgoing relationships from a twin
const outgoing = connections.core.db.twin_relationship_instance
  .filter(r => r.sourceTwinId === 'building-a');

// Incoming relationships to a twin
const incoming = connections.core.db.twin_relationship_instance
  .filter(r => r.targetTwinId === 'building-a');

// Specific relationship type
const contains = connections.core.db.twin_relationship_instance
  .filter(r => r.sourceTwinId === 'building-a' && r.name === 'hasFloor');
```

## Common Patterns

### Building a Hierarchy

```typescript
// Create twins
connections.core.reducers.addTwin({ twinId: 'building-a', dtmi: 'dtmi:com:example:Building;1' });
connections.core.reducers.addTwin({ twinId: 'floor-1', dtmi: 'dtmi:com:example:Floor;1' });
connections.core.reducers.addTwin({ twinId: 'room-101', dtmi: 'dtmi:com:example:Room;1' });

// Create hierarchy
connections.core.reducers.addRelationship({
  sourceTwinId: 'building-a', targetTwinId: 'floor-1', relationshipName: 'hasFloor'
});
connections.core.reducers.addRelationship({
  sourceTwinId: 'floor-1', targetTwinId: 'room-101', relationshipName: 'hasRoom'
});
```

### Network Topology

```typescript
connections.core.reducers.addRelationship({
  sourceTwinId: 'device-1', targetTwinId: 'switch-1', relationshipName: 'connectedTo'
});
connections.core.reducers.addRelationship({
  sourceTwinId: 'switch-1', targetTwinId: 'router-1', relationshipName: 'connectedTo'
});
```

### DTDL Relationship Definition

Relationships must be defined in the source twin's DTDL model:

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
