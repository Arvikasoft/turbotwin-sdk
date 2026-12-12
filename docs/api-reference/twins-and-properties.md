# Twins & Properties Reducers

Use Core to create a twin, copy one or change a property. A property stores the current value. For a stream of readings, use [Telemetry](telemetry.md).

## Twin Lifecycle

### addTwin

Choose an existing model and a unique twin ID. Pass both inside `twinData`.

```typescript
await connections.core.reducers.addTwin({
  twinData: { twinId: 'sensor-001', dtmi: 'dtmi:com:example:Sensor;1' }
});
```

| Parameter | Type | Description |
|-----------|------|-------------|
| `twinData.twinId` | string | Unique twin identifier |
| `twinData.dtmi` | string | DTDL model identifier the twin is based on |

Set initial values with the [property reducers](#property-reducers) after creation.

### deleteTwin

Deleting a twin also removes its incoming and outgoing relationships, property values and spatial metadata.

```typescript
await connections.core.reducers.deleteTwin({ twinId: 'sensor-001' });
```

### duplicateTwin

Create a separate twin with a new ID. Core gives the copy its own components, properties and telemetry links. The options control which values, bindings and relationships carry over.

!!! warning "Check incoming links before copying"
    Setting `duplicateInboundRelationships` to `true` adds a link from every twin that references the original to the copy as well.

```typescript
await connections.core.reducers.duplicateTwin({
  sourceTwinId: 'sensor-001',
  newTwinId: 'sensor-001_copy',
  opts: {
    duplicateOutboundRelationships: true,
    duplicateInboundRelationships: false,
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

**Relationship properties.** To copy values on outgoing relationships, enable both `duplicateOutboundRelationships` and `duplicatePropertyValues`. Incoming relationships start without property values.

**Shared streams.** The copy points to the original stream names. Both twins see the same readings and share the stream history. For independent readings, create new streams and change the copy's links. Duplicating the twin doesn't copy telemetry rows.

### addTwinWithMetadata

Create a twin with spatial metadata in one operation.

```typescript
await connections.core.reducers.addTwinWithMetadata({
  twinData: {
    twinData: { twinId: 'building-a', dtmi: 'dtmi:com:example:Building;1' },
    metadata: {
      locationMode: { tag: 'Static' },
      streamName: undefined,
      geoLocationLatitude: 47.6205,
      geoLocationLongitude: -122.349,
      geoLocationElevation: 100,
      orientationYaw: 0,
      orientationPitch: 0,
      orientationRoll: 0,
    },
  },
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
| `updatePropertyDateTime` | Timestamp | `installDate: "2024-01-15T10:00:00Z"` |
| `updatePropertyDate` | Timestamp | `installDate: "2024-01-15"` |
| `updatePropertyTime` | Timestamp | `scheduleTime: "14:30:00"` |
| `updatePropertyDuration` | TimeDuration | `interval: "P1DT2H30M"` |
| `updatePropertyDecimal` | string | `price: "99.99"` |
| `updatePropertyUuid` | string | `serialNumber: "550e8400-..."` |
| `updatePropertyByte` | number | Small signed integer |
| `updatePropertyShort` | number | Medium signed integer |
| `updatePropertyUnsignedByte` | number | Small unsigned integer |
| `updatePropertyUnsignedShort` | number | Medium unsigned integer |
| `updatePropertyUnsignedInteger` | number | Standard unsigned integer |
| `updatePropertyUnsignedLong` | bigint | Large unsigned integer |
| `updatePropertyBytes` | Uint8Array | Binary data |

For example, send a Float value.

```typescript
await connections.core.reducers.updatePropertyFloat({
  twinId: 'sensor-001',
  propertyName: 'temperature',
  value: 22.5
});
```

### Complex Property Updates

```typescript
await connections.core.reducers.updatePropertyComplex({
  twinId: 'sensor-001',
  propertyName: 'address',
  value: {
    tag: 'Object',
    value: {
      fields: [
        { name: 'street', value: { tag: 'String', value: '123 Main St' } },
        { name: 'city', value: { tag: 'String', value: 'Seattle' } }
      ]
    }
  }
});
```

Supported complex types: Array, Enum, Map, Object, Geospatial, ScaledDecimal. See [DTDL Modeling Guide](../dtdl/modeling-guide.md#complex-types) for type definitions.

### Component and Relationship Properties

Use the same `updateProperty<Type>` reducer for all three cases. The separator in `propertyName` tells Core where to look.

| Path shape | Where the property lives |
|---|---|
| `temperature` | Direct on the twin |
| `thermostat.targetTemperature` | Under the `thermostat` **component** |
| `feedsInto#dropHeight` | Under the `feedsInto` **relationship** |

```typescript
// Component property (dot-separated)
await connections.core.reducers.updatePropertyDouble({
  twinId: 'room-101',
  propertyName: 'thermostat.targetTemperature',
  value: 22.0
});

// Relationship property (hash-separated)
await connections.core.reducers.updatePropertyDouble({
  twinId: 'chute-1',
  propertyName: 'feedsInto#dropHeight',
  value: 3.5
});
```

Avoid mixing separators. The server checks `#` first, so `feedsInto#a.b` would name an invalid property `a.b`. Only properties support the relationship path. Telemetry reducers reject it.

## Validation

The twin must exist. For an active twin, Core checks that the model declares the property, permits writes and matches the supplied value type. An orphaned twin can still accept writes, but Core can no longer check them against the deleted model.

## Reading Twin Data

Subscribe to `digital_twin`, `twin_property` and `primitive_property_float` before reading these cached rows.

```typescript
// Get all twins
const twins = [...connections.core.db.digitalTwin.iter()];

// Get properties for a specific twin
const properties = [...connections.core.db.twinProperty.iter()]
  .filter(p => p.twinId === 'sensor-001');

// Get typed property values
const floatProps = [...connections.core.db.primitivePropertyFloat.iter()]
  .filter(p => p.twinId === 'sensor-001');
```
