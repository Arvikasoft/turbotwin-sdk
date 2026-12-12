---
name: dtdl-models
description: DTDL v3 model authoring, validation, and import for TurboTwin digital twins
---

# DTDL Model Authoring

Digital Twins Definition Language (DTDL) v3 models define the schema for digital twins in TurboTwin. Models are imported into the Spacetime database and twins are instantiated from them.

## Core Concepts

### DTMI (Digital Twin Model Identifier)

Every model has a unique DTMI following this format:

```
dtmi:com:<company>:<ModelName>;<version>
```

Examples:
- `dtmi:com:example:Building;1`
- `dtmi:com:example:TemperatureSensor;1`
- `dtmi:com:factory:ConveyorBelt;2`

Rules:
- Segments use lowercase letters, numbers, and underscores
- Version is a positive integer after the semicolon
- Maximum 128 characters total

### Interface Structure

A DTDL model is a JSON object with this structure:

```json
{
  "@context": "dtmi:dtdl:context;3",
  "@type": "Interface",
  "@id": "dtmi:com:example:TemperatureSensor;1",
  "displayName": "Temperature Sensor",
  "description": "A sensor that measures temperature",
  "contents": [
    // Properties, Telemetry, Relationships, Components go here
  ]
}
```

### Properties

Writable data stored on the twin. Properties persist and can be queried.

```json
{
  "@type": "Property",
  "name": "serialNumber",
  "schema": "string",
  "writable": true,
  "description": "Device serial number"
}
```

Supported schemas: `boolean`, `double`, `float`, `integer`, `long`, `string`, `dateTime`, `date`, `duration`, `time`

Semantic types (add unit information):

```json
{
  "@type": ["Property", "Temperature"],
  "name": "maxTemp",
  "schema": "double",
  "unit": "degreeCelsius"
}
```

### Telemetry

Time-series data points emitted by twins. Not stored on the twin itself -- stored in telemetry streams.

```json
{
  "@type": "Telemetry",
  "name": "temperature",
  "schema": "double",
  "description": "Current temperature reading"
}
```

```json
{
  "@type": ["Telemetry", "Temperature"],
  "name": "temperature",
  "schema": "double",
  "unit": "degreeCelsius"
}
```

### Relationships

Typed links between twins. Define what other models this twin can connect to.

```json
{
  "@type": "Relationship",
  "name": "hasChild",
  "target": "dtmi:com:example:Room;1",
  "description": "Contains rooms"
}
```

If `target` is omitted, the relationship can point to any twin.

### Components

Embed one interface inside another (composition, not inheritance):

```json
{
  "@type": "Component",
  "name": "thermostat",
  "schema": "dtmi:com:example:Thermostat;1"
}
```

### Inheritance (extends)

A model can inherit from one or two parent models:

```json
{
  "@context": "dtmi:dtdl:context;3",
  "@type": "Interface",
  "@id": "dtmi:com:example:AdvancedSensor;1",
  "extends": "dtmi:com:example:TemperatureSensor;1",
  "contents": [
    {
      "@type": "Property",
      "name": "firmware",
      "schema": "string"
    }
  ]
}
```

## Importing Models

### Single model from JSON string

Use `search_reducers` to find: **AddModelsFromJson**

```
call_reducer({
  reducerName: "AddModelsFromJson",
  params: {
    json: "<JSON string with one or more DTDL model definitions>"
  }
})
```

The JSON can be a single model object or an array of models. Dependencies are resolved automatically -- models that `extends` or reference other models will be ordered correctly.

### Complete example: Building hierarchy

```json
[
  {
    "@context": "dtmi:dtdl:context;3",
    "@type": "Interface",
    "@id": "dtmi:com:example:Building;1",
    "displayName": "Building",
    "contents": [
      { "@type": "Property", "name": "name", "schema": "string" },
      { "@type": "Property", "name": "address", "schema": "string" },
      { "@type": "Relationship", "name": "hasFloor", "target": "dtmi:com:example:Floor;1" }
    ]
  },
  {
    "@context": "dtmi:dtdl:context;3",
    "@type": "Interface",
    "@id": "dtmi:com:example:Floor;1",
    "displayName": "Floor",
    "contents": [
      { "@type": "Property", "name": "floorNumber", "schema": "integer" },
      { "@type": "Relationship", "name": "hasRoom", "target": "dtmi:com:example:Room;1" }
    ]
  },
  {
    "@context": "dtmi:dtdl:context;3",
    "@type": "Interface",
    "@id": "dtmi:com:example:Room;1",
    "displayName": "Room",
    "contents": [
      { "@type": "Property", "name": "name", "schema": "string" },
      { "@type": "Property", "name": "area", "schema": "double" },
      { "@type": ["Telemetry", "Temperature"], "name": "temperature", "schema": "double", "unit": "degreeCelsius" },
      { "@type": "Telemetry", "name": "humidity", "schema": "double" },
      { "@type": "Relationship", "name": "hasDevice", "target": "dtmi:com:example:TemperatureSensor;1" }
    ]
  }
]
```

## Querying Models

### List all imported models

```
query_table({ tableName: "dtdl_interface" })
```

### Get properties defined by a model

```
query_table({ tableName: "dtdl_property", filterField: "parentDtmi", filterValue: "dtmi:com:example:Room;1" })
```

### Get relationships defined by a model

```
query_table({ tableName: "dtdl_relationship", filterField: "parentDtmi", filterValue: "dtmi:com:example:Building;1" })
```

### Get telemetry defined by a model

```
query_table({ tableName: "dtdl_telemetry", filterField: "parentDtmi", filterValue: "dtmi:com:example:Room;1" })
```

## Key Tables

| Table | Description |
|-------|-------------|
| `dtdl_interface` | Model definitions (DTMI, displayName, description) |
| `dtdl_property` | Property definitions per model |
| `dtdl_relationship` | Relationship definitions per model |
| `dtdl_telemetry` | Telemetry definitions per model |

## Key Reducers

| Reducer | Purpose |
|---------|---------|
| `AddModelsFromJson` | Import models from JSON string (recommended) |
| `AddModel` | Add a single model (structured DTDLModel object) |
| `AddModels` | Add multiple models with dependency resolution |
| `UpdateModel` | Update model metadata (displayName, description, comment) |
| `ExportModel` | Export a model as DTDL JSON by DTMI. Takes `request_id: u128`; result arrives on `export_result_event` |
| `CreateModelVersion` | Version a model (Draft, Active, Deprecated) |

## Best Practices

1. **Start with models before creating twins** -- twins require a valid DTMI
2. **Use meaningful DTMIs** -- include company/domain namespace
3. **Define telemetry on models** even if you plan to add streams later -- it documents the schema
4. **Use relationships to define valid connections** -- target constrains which twin types can be linked
5. **Import all related models together** -- AddModelsFromJson resolves dependencies automatically
6. **Keep property schemas simple** -- use `double` for numeric values, `string` for text, `boolean` for flags
