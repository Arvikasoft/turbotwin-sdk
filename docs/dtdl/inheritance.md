# DTDL Inheritance

Use `extends` when several models need the same fields. Here, a device defines the manufacturer and serial number once. A sensor inherits those properties and adds its own accuracy and temperature readings.

## Single Inheritance

A model can extend one parent model:

```json
{
  "@context": "dtmi:dtdl:context;4",
  "@id": "dtmi:com:example:Device;1",
  "@type": "Interface",
  "contents": [
    { "@type": "Property", "name": "manufacturer", "schema": "string" },
    { "@type": "Property", "name": "serialNumber", "schema": "string" }
  ]
}
```

```json
{
  "@context": "dtmi:dtdl:context;4",
  "@id": "dtmi:com:example:Sensor;1",
  "@type": "Interface",
  "extends": "dtmi:com:example:Device;1",
  "contents": [
    { "@type": "Telemetry", "name": "temperature", "schema": "float" },
    { "@type": "Property", "name": "accuracy", "schema": "float" }
  ]
}
```

A twin of type `Sensor;1` will have all four fields: `manufacturer`, `serialNumber` (inherited), `temperature`, and `accuracy` (own).

## Multiple Inheritance

A networked sensor can inherit both sensing and networking fields. Define the second parent first.

```json
{
  "@context": "dtmi:dtdl:context;4",
  "@id": "dtmi:com:example:NetworkDevice;1",
  "@type": "Interface",
  "contents": [
    { "@type": "Property", "name": "hostname", "schema": "string" }
  ]
}
```

List both parent IDs in `extends`.

```json
{
  "@context": "dtmi:dtdl:context;4",
  "@id": "dtmi:com:example:SmartSensor;1",
  "@type": "Interface",
  "extends": [
    "dtmi:com:example:Sensor;1",
    "dtmi:com:example:NetworkDevice;1"
  ],
  "contents": [
    { "@type": "Property", "name": "firmwareVersion", "schema": "string" }
  ]
}
```

`SmartSensor;1` inherits from both `Sensor;1` and `NetworkDevice;1`, plus their ancestors.

## Import Ordering

The easiest way to import a hierarchy is to put all the interfaces in one array. TurboTwin resolves dependencies within the batch.

```typescript
await connections.core.reducers.addModelsFromJson({ json: JSON.stringify(allModels) });
```

If you split the import, wait for the parents to finish before adding their children. Use one batch per level if necessary.

```typescript
await connections.core.reducers.addModelsFromJson({ json: JSON.stringify(baseModels) });
await connections.core.reducers.addModelsFromJson({ json: JSON.stringify(derivedModels) });
```

## Inherited Content

Create a sensor, then write an inherited property and a sensor-specific property. Both writes use the sensor's twin ID.

```typescript
await connections.core.reducers.addTwin({
  twinData: { twinId: 'sensor-001', dtmi: 'dtmi:com:example:Sensor;1' }
});

// Device defines manufacturer.
await connections.core.reducers.updatePropertyString({
  twinId: 'sensor-001',
  propertyName: 'manufacturer',  // from Device;1
  value: 'ACME Corp'
});

// Sensor defines accuracy.
await connections.core.reducers.updatePropertyFloat({
  twinId: 'sensor-001',
  propertyName: 'accuracy',  // from Sensor;1
  value: 0.5
});
```

Relationships defined in parent models are also available to child twins.

## Common Pattern: Base Device Hierarchy

```json
[
  {
    "@id": "dtmi:com:example:BaseDevice;1",
    "@type": "Interface",
    "@context": "dtmi:dtdl:context;4",
    "contents": [
      { "@type": "Property", "name": "manufacturer", "schema": "string" },
      { "@type": "Property", "name": "serialNumber", "schema": "string" },
      { "@type": "Property", "name": "firmwareVersion", "schema": "string" },
      { "@type": "Telemetry", "name": "heartbeat", "schema": "dateTime" }
    ]
  },
  {
    "@id": "dtmi:com:example:TemperatureSensor;1",
    "@type": "Interface",
    "@context": "dtmi:dtdl:context;4",
    "extends": "dtmi:com:example:BaseDevice;1",
    "contents": [
      { "@type": "Telemetry", "name": "temperature", "schema": "float" },
      { "@type": "Property", "name": "temperatureUnit", "schema": "string" }
    ]
  },
  {
    "@id": "dtmi:com:example:HumiditySensor;1",
    "@type": "Interface",
    "@context": "dtmi:dtdl:context;4",
    "extends": "dtmi:com:example:BaseDevice;1",
    "contents": [
      { "@type": "Telemetry", "name": "humidity", "schema": "float" }
    ]
  }
]
```

All sensor types automatically get `manufacturer`, `serialNumber`, `firmwareVersion`, and `heartbeat` from `BaseDevice;1`.

## Querying Inherited Content

Subscribe to `dtdl_inheritance_chain` and `dtdl_property` on Core and wait for the initial rows. The SDK reads from the local cache. Depth zero identifies the model itself, depth one its direct parents, and so on.

```typescript
const chain = Array.from(connections.core.db.dtdl_inheritance_chain.iter());
const properties = Array.from(connections.core.db.dtdl_property.iter());
const ancestors = chain
  .filter(row => row.childDtmi === 'dtmi:com:example:TemperatureSensor;1')
  .sort((a, b) => a.depth - b.depth);

// Exclude properties that belong to relationships.
const modelIds = new Set(ancestors.map(row => row.ancestorDtmi));
const allProperties = properties.filter(
  p => modelIds.has(p.parentDtmi) && p.parentRelationshipId == null
);
```

### Checking Model Compatibility

```typescript
// Check if SmartSensor is compatible with Sensor (i.e., extends it)
const isCompatible = chain
  .find(row =>
    row.childDtmi === 'dtmi:com:example:SmartSensor;1' &&
    row.ancestorDtmi === 'dtmi:com:example:Sensor;1'
  ) !== undefined;
```

### Finding All Descendants

```typescript
// Find all models that extend BaseDevice
const descendants = chain
  .filter(row =>
    row.ancestorDtmi === 'dtmi:com:example:BaseDevice;1' &&
    row.depth > 0
  );
```

## Validation Rules

- Include every parent in the import or add it beforehand.
- Keep the hierarchy acyclic. A model cannot inherit from itself, even indirectly.
- Give fields distinct names across the hierarchy. Check both parents before combining them.

## Next Steps

- [DTDL Modeling Guide](modeling-guide.md) — complete modeling reference
- [TurboTwin Extension](turbotwin-extension.md) — spatial metadata for models and twins
