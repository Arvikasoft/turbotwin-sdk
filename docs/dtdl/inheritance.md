# DTDL Inheritance

DTDL models support inheritance via the `extends` keyword, allowing child models to inherit properties, telemetry, components, and relationships from one or more parent models.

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

Use an array to extend multiple parents:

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

Parent models must exist before child models. You can either:

1. Import parents first, then children:

```typescript
connections.core.reducers.addModelsFromJson({ modelsJson: JSON.stringify(baseModels) });
connections.core.reducers.addModelsFromJson({ modelsJson: JSON.stringify(derivedModels) });
```

2. Import all models in one batch (the system resolves the dependency order):

```typescript
connections.core.reducers.addModelsFromJson({ modelsJson: JSON.stringify(allModels) });
```

## Inherited Content

Child models inherit all content types from parents:

```typescript
// Twin created from derived model
connections.core.reducers.addTwin({
  twinId: 'sensor-001',
  dtmi: 'dtmi:com:example:Sensor;1'
});

// Can set inherited properties
connections.core.reducers.updatePropertyString({
  twinId: 'sensor-001',
  propertyName: 'manufacturer',  // from Device;1
  value: 'ACME Corp'
});

// Can set own properties
connections.core.reducers.updatePropertyFloat({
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

TurboTwin maintains a materialized inheritance chain for efficient lookups. Use the `dtdlInheritanceChain` table to find all ancestors or check compatibility:

```typescript
// Get all ancestors of a model (sorted by depth: 0 = self, 1 = parent, etc.)
const ancestors = connections.core.db.dtdl_inheritance_chain
  .filter(row => row.childDtmi === 'dtmi:com:example:TemperatureSensor;1')
  .sort((a, b) => a.depth - b.depth);

// Collect properties from all ancestors
const allProperties = ancestors.flatMap(ancestor =>
  connections.core.db.dtdl_property
    .filter(p => p.parentDtmi === ancestor.ancestorDtmi)
);
```

### Checking Model Compatibility

```typescript
// Check if SmartSensor is compatible with Sensor (i.e., extends it)
const isCompatible = connections.core.db.dtdl_inheritance_chain
  .find(row =>
    row.childDtmi === 'dtmi:com:example:SmartSensor;1' &&
    row.ancestorDtmi === 'dtmi:com:example:Sensor;1'
  ) !== undefined;
```

### Finding All Descendants

```typescript
// Find all models that extend BaseDevice
const descendants = connections.core.db.dtdl_inheritance_chain
  .filter(row =>
    row.ancestorDtmi === 'dtmi:com:example:BaseDevice;1' &&
    row.depth > 0
  );
```

## Validation Rules

- Parent models must exist before importing child models (or be included in the same batch)
- Circular inheritance is not allowed
- Child models cannot redefine content names from parent models (names must be unique across the hierarchy)
- Inheritance depth is unlimited
- Multiple inheritance is fully supported

## Next Steps

- [DTDL Modeling Guide](modeling-guide.md) — complete modeling reference
- [TurboTwin Extension](turbotwin-extension.md) — spatial metadata for models and twins
