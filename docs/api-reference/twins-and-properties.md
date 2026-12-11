# Twins & Properties Reducers

All twin and property reducers run in the **Core Module**.

## Twin Lifecycle

### addTwin

Create a new digital twin instance.

```typescript
connections.core.reducers.addTwin({
  twinId: 'sensor-001',
  dtmi: 'dtmi:com:example:Sensor;1'
});
```

| Parameter | Type | Description |
|-----------|------|-------------|
| `twinId` | string | Unique twin identifier |
| `dtmi` | string | DTDL model identifier the twin is based on |

The model must already exist. The twin is created with no properties — set them individually after creation.

### deleteTwin

Delete a twin and all its associated data (properties, relationships, metadata).

```typescript
connections.core.reducers.deleteTwin({ twinId: 'sensor-001' });
```

This automatically removes all relationships (incoming and outgoing), properties, and spatial metadata for the twin.

### duplicateTwin

Create a complete clone of an existing twin under a new `twinId`. The duplicate is independent — its components, properties, telemetry links, and optionally relationships are all recreated with fresh auto-increment IDs.

```typescript
connections.core.reducers.duplicateTwin({
  sourceTwinId: 'sensor-001',
  newTwinId: 'sensor-001_copy',
  opts: {
    duplicateOutboundRelationships: true,
    duplicateInboundRelationships: true,
    duplicatePropertyValues: true,
    duplicateMetadata: true,
  },
});
```

| Parameter | Type | Description |
|-----------|------|-------------|
| `sourceTwinId` | string | Twin to clone. Must exist in the active graph. |
| `newTwinId` | string | ID for the clone. Must not collide with any live or orphaned twin. |
| `opts.duplicatePropertyValues` | bool | Copy values from the primitive and complex property tables. If `false`, properties exist but have no stored values. |
| `opts.duplicateMetadata` | bool | Copy the `turbotwin_metadata` row, `twin_ue_class` binding, and the `twin_asset_binding` row. |
| `opts.duplicateOutboundRelationships` | bool | Clone relationships where the source is the original twin (`Arm6 hasSensor SensorX` → `Arm6_copy hasSensor SensorX`). |
| `opts.duplicateInboundRelationships` | bool | Clone relationships where the source is the target of the original (`RobotBody hasArm Arm6` → `RobotBody hasArm Arm6_copy`). |

**Relationship properties.** A cloned outbound relationship carries its relationship property values (with `duplicatePropertyValues` on), a cloned inbound relationship starts with none, and with `duplicateOutboundRelationships` off no relationship-scoped properties are copied.

**Telemetry streams are shared.** `stream_name` on each cloned `twin_telemetry_link` is copied **verbatim** from the source, so the duplicate subscribes to the same live telemetry as the original by design. Rename the stream afterwards if you want the clone to receive independent data.

**Historical telemetry is not copied.** Telemetry rows live in a separate module and are keyed by `stream_name`. Because the clone shares stream names, it will see new incoming data going forward; pre-duplication history remains associated with the shared stream.

!!! warning "Inbound relationships mutate referrers"
    Enabling `duplicateInboundRelationships` causes every twin that referenced the source to now also reference the duplicate. Leave this `false` unless you want the clone to automatically plug into the same places as the original.

Fails if `newTwinId` already exists as either a live twin or an orphaned twin.

### addTwinWithMetadata

Create a twin with spatial metadata in one operation.

```typescript
connections.core.reducers.addTwinWithMetadata({
  twinId: 'building-a',
  dtmi: 'dtmi:com:example:Building;1',
  metadata: {
    twinId: 'building-a',
    locationMode: { tag: 'Static' },
    streamName: '',
    geoLocationLatitude: 47.6205,
    geoLocationLongitude: -122.349,
    geoLocationElevation: 100.0,
    orientationYaw: 0.0,
    orientationPitch: 0.0,
    orientationRoll: 0.0
  }
});
```

## Property Reducers

### Primitive Property Updates (19 reducers)

One reducer per DTDL primitive type. Each overwrites the previous value for that property.

| Reducer | Value Type | Example Use |
|---------|-----------|-------------|
| `updatePropertyBoolean` | boolean | `isOnline: true` |
| `updatePropertyFloat` | number | `temperature: 22.5` |
| `updatePropertyDouble` | number | `calibrationValue: 1.234567890` |
| `updatePropertyInteger` | number | `capacity: 50` |
| `updatePropertyLong` | bigint | `lastUpdate: 1704067200n` |
| `updatePropertyString` | string | `manufacturer: "ACME"` |
| `updatePropertyDateTime` | string | `installDate: "2024-01-15T10:00:00Z"` |
| `updatePropertyDate` | string | `installDate: "2024-01-15"` |
| `updatePropertyTime` | string | `scheduleTime: "14:30:00"` |
| `updatePropertyDuration` | string | `interval: "P1DT2H30M"` |
| `updatePropertyDecimal` | string | `price: "99.99"` |
| `updatePropertyUuid` | string | `serialNumber: "550e8400-..."` |
| `updatePropertyByte` | number | Small signed integer |
| `updatePropertyShort` | number | Medium signed integer |
| `updatePropertyUnsignedByte` | number | Small unsigned integer |
| `updatePropertyUnsignedShort` | number | Medium unsigned integer |
| `updatePropertyUnsignedInteger` | number | Standard unsigned integer |
| `updatePropertyUnsignedLong` | bigint | Large unsigned integer |
| `updatePropertyBytes` | Uint8Array | Binary data |

**Common signature:**

```typescript
connections.core.reducers.updatePropertyFloat({
  twinId: 'sensor-001',
  propertyName: 'temperature',
  value: 22.5
});
```

### Complex Property Updates

```typescript
connections.core.reducers.updatePropertyComplex({
  twinId: 'sensor-001',
  propertyName: 'address',
  value: {
    Object: {
      fields: [
        { name: 'street', value: { String: '123 Main St' } },
        { name: 'city', value: { String: 'Seattle' } }
      ]
    }
  }
});
```

Supported complex types: Array, Enum, Map, Object, Geospatial, ScaledDecimal. See [DTDL Modeling Guide](../dtdl/modeling-guide.md#complex-types) for type definitions.

### Component and Relationship Properties

There is no separate `setPropertyByPath` reducer. The same
`updateProperty<Type>` reducers accept a **dotted or hash-separated**
`propertyName` string that the server parses to locate a property nested
under a component or a relationship:

| Path shape | Where the property lives |
|---|---|
| `temperature` | Direct on the twin |
| `thermostat.targetTemperature` | Under the `thermostat` **component** |
| `feedsInto#dropHeight` | Under the `feedsInto` **relationship** |

```typescript
// Component property (dot-separated)
connections.core.reducers.updatePropertyDouble({
  twinId: 'room-101',
  propertyName: 'thermostat.targetTemperature',
  value: 22.0
});

// Relationship property (hash-separated)
connections.core.reducers.updatePropertyDouble({
  twinId: 'chute-1',
  propertyName: 'feedsInto#dropHeight',
  value: 3.5
});
```

Parsing rules (`helpers/component_path.rs`): `#` is checked before `.`, so
a malformed mixed path like `feedsInto#a.b` parses as a relationship
property named `a.b`. DTDL identifier syntax forbids `.` and `#` inside a
name, so this only matters for garbage input. Telemetry-on-relationship
is not a DTDL feature; `send_telemetry_*` reducers reject the relationship
form.

## Validation

All property reducers validate:

1. Twin exists (active or orphaned)
2. Property defined in the twin's model (active twins only)
3. Value type matches the schema definition (active twins only)
4. Property is writable (active twins only)

Orphaned twins (whose model has been deleted) skip schema validation but still accept updates.

## Reading Twin Data

Twin and property data is accessed via client-side subscriptions:

```typescript
// Get all twins
const twins = connections.core.db.digital_twin.getRows();

// Get properties for a specific twin
const properties = connections.core.db.twin_property
  .filter(p => p.twinId === 'sensor-001');

// Get typed property values
const floatProps = connections.core.db.primitive_property_float
  .filter(p => p.twinId === 'sensor-001');
```
