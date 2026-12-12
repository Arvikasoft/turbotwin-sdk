# DTDL Modeling Guide

Define a model once, then use it to create as many twins as you need. For example, a `Room` model describes what every room can store. A twin like `room-204` holds one room's values and links to its floor.

Write models in JSON using the Digital Twins Definition Language (DTDL). Start with an interface, give it a unique ID, then choose which fields describe state, incoming readings or links to other twins.

## Supported DTDL Versions

TurboTwin supports **DTDL v2, v3, and v4**. When creating models through the webclient or SDK, v4 is used by default.

```json
{
  "@context": "dtmi:dtdl:context;4",
  "@id": "dtmi:com:example:Thermostat;1",
  "@type": "Interface",
  "displayName": "Thermostat",
  "contents": [
    { "@type": "Property", "name": "targetTemperature", "schema": "float" },
    { "@type": "Telemetry", "name": "currentTemperature", "schema": "float" }
  ]
}
```

## DTMI (Digital Twin Model Identifier)

Every model must have a unique DTMI as its `@id`:

```
dtmi:<path>;<version>
```

**Examples:**

- `dtmi:com:example:Thermostat;1`
- `dtmi:azure:DeviceManagement:DeviceInformation;2`
- `dtmi:org:w3id:rec:Building;1`

**Validation rules:**

- Must start with `dtmi:`
- Path segments: start with a letter, contain alphanumerics/underscores, end with an alphanumeric character
- Version: 1–9 digits, no leading zeros (except single-digit versions like `1`)

## Interface Structure

Each `Interface` describes one type of twin. This room has a temperature property, a humidity stream, a link to a floor and a built-in thermostat.

```json
{
  "@context": "dtmi:dtdl:context;4",
  "@id": "dtmi:com:example:Room;1",
  "@type": "Interface",
  "displayName": "Room",
  "description": "A room within a building",
  "contents": [
    {
      "@type": "Property",
      "name": "temperature",
      "schema": "double"
    },
    {
      "@type": "Telemetry",
      "name": "humidity",
      "schema": "float"
    },
    {
      "@type": "Relationship",
      "name": "locatedIn",
      "target": "dtmi:com:example:Floor;1"
    },
    {
      "@type": "Component",
      "name": "thermostat",
      "schema": "dtmi:com:example:Thermostat;1"
    }
  ]
}
```

## Supported Elements

| Element | Supported | Notes |
|---------|-----------|-------|
| **Interface** | Yes | Full support with DTMI validation |
| **Property** | Yes | All 19 primitive types + 6 complex types |
| **Telemetry** | Yes | Same type support as properties |
| **Component** | Yes | Properties and telemetry only (see [Components](#components)) |
| **Relationship** | Yes | Optional target typing (v4 compatible) |
| **Command** | **No** | Use Spacetime reducers instead |

### Why No Commands?

TurboTwin uses Spacetime reducers instead of DTDL commands. Reducers provide real-time execution with ACID guarantees, subscription-based updates, and type-safe generated bindings. See the [Reducer API Reference](../api-reference/index.md) for available operations.

## Properties vs Telemetry

Use a property for a setting like a thermostat target. Use telemetry to record each temperature reading, even when two consecutive readings match.

| Aspect | Property | Telemetry |
|--------|----------|-----------|
| **Purpose** | State/configuration data | Time-series streaming data |
| **Update pattern** | Overwrite previous value | Append new values |
| **Typical frequency** | Low (user-driven) | High (sensor-driven) |
| **History** | Latest state, with historical queries where retained | Timestamped readings within retention |
| **Module** | Core Module | Telemetry Module |
| **Example** | Device name, room capacity | Temperature readings, GPS coordinates |

**Property example** — firmware version that changes rarely:

```json
{ "@type": "Property", "name": "firmwareVersion", "schema": "string" }
```

**Telemetry example** — temperature that streams continuously:

```json
{ "@type": "Telemetry", "name": "temperature", "schema": "float" }
```

## Type System

### Primitive Types (19 total)

| Type | Description | Example Use Case |
|------|-------------|------------------|
| `boolean` | True/false | On/off states |
| `byte` | Signed 8-bit integer | Small signed values |
| `bytes` | Binary data (base64) | Firmware blobs, images |
| `date` | Calendar date (ISO 8601) | Installation date |
| `dateTime` | Date and time (ISO 8601) | Event timestamps |
| `decimal` | Arbitrary precision (string) | Financial values |
| `double` | 64-bit float | High-precision measurements |
| `duration` | Time span (ISO 8601) | Uptime, intervals |
| `float` | 32-bit float | Temperature, humidity |
| `integer` | Signed 32-bit | Counts, levels |
| `long` | Signed 64-bit | Large counters, timestamps |
| `short` | Signed 16-bit | Medium-range integers |
| `string` | UTF-8 text | Names, descriptions |
| `time` | Time of day (ISO 8601) | Schedule times |
| `unsignedByte` | Unsigned 8-bit | Small positive values |
| `unsignedInteger` | Unsigned 32-bit | Positive counts |
| `unsignedLong` | Unsigned 64-bit | Large positive counters |
| `unsignedShort` | Unsigned 16-bit | Port numbers |
| `uuid` | UUID string | Unique identifiers |

Use the type name as the `schema` in a model's `contents` array.

```json
[
  { "@type": "Property", "name": "temperature", "schema": "double" },
  { "@type": "Telemetry", "name": "status", "schema": "string" }
]
```

### Complex Types

Complex types use inline schema objects instead of simple type names.

#### Array

Ordered list of values with a single element type:

```json
{
  "@type": "Property",
  "name": "supportedProtocols",
  "schema": {
    "@type": "Array",
    "elementSchema": "string"
  }
}
```

#### Enum

Named set of string or integer values:

```json
{
  "@type": "Property",
  "name": "status",
  "schema": {
    "@type": "Enum",
    "valueSchema": "string",
    "enumValues": [
      { "name": "Active", "enumValue": "active" },
      { "name": "Inactive", "enumValue": "inactive" },
      { "name": "Maintenance", "enumValue": "maintenance" }
    ]
  }
}
```

Integer enums:

```json
{
  "@type": "Property",
  "name": "priority",
  "schema": {
    "@type": "Enum",
    "valueSchema": "integer",
    "enumValues": [
      { "name": "Low", "enumValue": 3 },
      { "name": "Medium", "enumValue": 2 },
      { "name": "High", "enumValue": 1 }
    ]
  }
}
```

#### Object

Structured data with named fields:

```json
{
  "@type": "Property",
  "name": "address",
  "schema": {
    "@type": "Object",
    "fields": [
      { "name": "street", "schema": "string" },
      { "name": "city", "schema": "string" },
      { "name": "zipCode", "schema": "string" }
    ]
  }
}
```

#### Map

String-keyed dictionary:

```json
{
  "@type": "Property",
  "name": "settings",
  "schema": {
    "@type": "Map",
    "mapKey": { "name": "settingName", "schema": "string" },
    "mapValue": { "name": "settingValue", "schema": "string" }
  }
}
```

#### Geospatial

GeoJSON geometry types (Point, MultiPoint, LineString, MultiLineString, Polygon, MultiPolygon):

```json
{
  "@type": "Property",
  "name": "location",
  "schema": "point"
}
```

Coordinates use WGS84 (longitude, latitude, optional elevation).

A `LineString` is **closed** when it has at least four positions and its
last position equals its first in latitude and longitude (elevation is not
compared), the GeoJSON linear ring convention. Every client renders it as a
loop. Pick a closed `LineString` for something that runs around and has no
inside (a haul circuit, a fence line, a conveyor loop): it draws as a line
and is never filled. Pick a `Polygon` for an area (a pit boundary, a
stockpile footprint): it draws filled and can have holes.

To draw, edit and pick these values on the Twin Map and in the 3D viewer, see [Geospatial Properties](../guides/geospatial-properties.md).

#### ScaledDecimal

High-precision decimal values for financial or scientific data:

```json
{
  "@type": "Property",
  "name": "price",
  "schema": {
    "@type": "ScaledDecimal",
    "scale": 2,
    "precision": 10
  }
}
```

## Relationships

Define a link on the model where it starts. For example, a floor can contain rooms.

```json
{
  "@type": "Relationship",
  "name": "contains",
  "target": "dtmi:com:example:Room;1",
  "displayName": "Contains"
}
```

- **`target`** (optional): Restricts which model types can be targets. Omit for untyped relationships.
- **`maxMultiplicity`** (optional): Limits how many relationships of this type a twin can have.

Relationships are instantiated at runtime via reducers, not automatically from the model. See [Relationship Patterns](../guides/relationships.md) for usage details.

### Relationship Properties (DTDL v3+)

A relationship can carry its own `properties` array. Each property is written per relationship instance, like metadata describing the connection itself:

```json
{
  "@type": "Relationship",
  "name": "feedsInto",
  "target": "dtmi:com:example:Conveyor;1",
  "properties": [
    {
      "@type": "Property",
      "name": "dropHeight_meters",
      "schema": "double",
      "displayName": "Drop Height (m)"
    },
    {
      "@type": "Property",
      "name": "hasDustSuppression",
      "schema": "boolean"
    }
  ]
}
```

For a conveyor that feeds two other belts, each transfer point can have a different drop height. Store the height on each `feedsInto` link. Relationship properties accept the same primitive and complex schemas and optional fields (`writable`, `displayName`, `description`, `comment`) as top-level properties.

In the web client, open **Create DTDL Model** or **Add Relationship** and edit [**Relationship properties**](../guides/relationships.md#in-the-web-client).

Children inherit the relationship and its properties together. Edit the declaring model to add a property across the hierarchy. You can't extend a single inherited relationship in place.

See [Relationship Patterns: Relationships with Properties](../guides/relationships.md#relationships-with-properties) for the runtime API.

## Components

Components embed a reusable interface within a model. When a twin is created from a model with components, all components are automatically instantiated — they cannot be added or removed at runtime.

```json
{
  "@type": "Component",
  "name": "thermostat",
  "schema": "dtmi:com:example:Thermostat;1"
}
```

### What Components Support

| Content Type | Supported in Components |
|--------------|------------------------|
| Property | Yes |
| Telemetry | Yes |
| Relationship | No (components are not graph nodes) |
| Command | No (not supported in TurboTwin) |
| Nested Component | No (DTDL limits to single-level nesting) |

### Accessing Component Data

Component properties and telemetry use dot-notation paths:

```
thermostat.targetTemperature
thermostat.currentTemperature
```

### Components vs Relationships

| Aspect | Components | Relationships |
|--------|-----------|---------------|
| Defined in | Model schema | Model schema |
| Instantiation | **Automatic** at twin creation | Manual via reducer |
| Runtime add/remove | Not allowed | Allowed |
| Identity | Part of parent twin | Connects independent twins |
| Use case | Embedded subsystems | Connections between twins |

Use **components** for things that are intrinsically part of a twin (a thermostat inside a room). Use **relationships** for connections between independent entities (a room located in a building).

## Inheritance

Models can extend other models using `extends`:

```json
{
  "@id": "dtmi:com:example:TemperatureSensor;1",
  "@type": "Interface",
  "@context": "dtmi:dtdl:context;4",
  "extends": "dtmi:com:example:BaseDevice;1",
  "contents": [
    { "@type": "Telemetry", "name": "temperature", "schema": "float" }
  ]
}
```

Child models inherit all properties, telemetry, components, and relationships from parent models. Multiple inheritance is supported via an array. See [DTDL Inheritance](inheritance.md) for details.

## Best Practices

### All Models Should Extend a BaseTwin

If every twin shares a few fields or relationships, define them once on a `BaseTwin` interface. A common base is optional. Leave it out if the models have little in common.

```json
{
  "@context": "dtmi:dtdl:context;4",
  "@id": "dtmi:com:example:BaseTwin;1",
  "@type": "Interface",
  "displayName": "Base Twin",
  "contents": [
    { "@type": "Property", "name": "displayName", "schema": "string", "writable": true },
    { "@type": "Property", "name": "description", "schema": "string", "writable": true },
    {
      "@type": "Property",
      "name": "tags",
      "schema": { "@type": "Array", "elementSchema": "string" },
      "description": "Freeform tags for categorization and filtering"
    },
    {
      "@type": "Property",
      "name": "databricks_refs",
      "schema": { "@type": "Array", "elementSchema": "string" },
      "description": "Array of external document/endpoint references for AI agent lookup"
    },
    {
      "@type": "Property",
      "name": "T1_Hero_properties",
      "schema": { "@type": "Array", "elementSchema": "string" },
      "description": "Property names always visible and prominent — rendered as status badges or large-type values"
    },
    {
      "@type": "Property",
      "name": "T2_Advanced_properties",
      "schema": { "@type": "Array", "elementSchema": "string" },
      "description": "Property names for technical/diagnostic data — hidden by default behind a disclosure toggle"
    },
    {
      "@type": "Property",
      "name": "T3_Hidden_properties",
      "schema": { "@type": "Array", "elementSchema": "string" },
      "description": "Property names for internal platform data — never displayed in the UI"
    },
    {
      "@type": "Relationship",
      "name": "locatedIn",
      "target": "dtmi:com:example:BaseTwin;1",
      "description": "The parent location this twin is physically within"
    },
    {
      "@type": "Relationship",
      "name": "contains",
      "target": "dtmi:com:example:BaseTwin;1",
      "description": "Child twins contained within this twin"
    },
    {
      "@type": "Relationship",
      "name": "managedBy",
      "description": "The organizational group responsible for this twin"
    }
  ]
}
```

Then all other models extend it and add domain-specific content:

```json
{
  "@context": "dtmi:dtdl:context;4",
  "@id": "dtmi:com:example:Building;1",
  "@type": "Interface",
  "extends": "dtmi:com:example:BaseTwin;1",
  "contents": [
    { "@type": "Property", "name": "yearBuilt", "schema": "integer" },
    { "@type": "Property", "name": "floorCount", "schema": "integer" },
    { "@type": "Relationship", "name": "hasFloor", "target": "dtmi:com:example:Floor;1" }
  ]
}
```

### Property Tier Lists (T1/T2/T3)

In a custom client, you can use the three arrays above to decide which properties appear on a card. Your client must implement this convention. Hiding a property does not restrict access to its value.

| Tier | Label | Behavior |
|------|-------|----------|
| **T1** | Hero | Always visible and prominent — rendered above the detail table as status badges or large-type values |
| **T2** | Advanced | Technical or diagnostic properties — hidden by default behind a "Show advanced" toggle |
| **T3** | Hidden | Internal platform properties — never shown in the UI |
| *(unlisted)* | Detail | Properties not in any tier list are shown in the standard detail table |

For example, the following fields on a sensor tell your client to highlight its status and temperature.

```json
{
  "$dtId": "sensor-001",
  "T1_Hero_properties": ["isOnline", "status", "temperature"],
  "T2_Advanced_properties": ["totalBytesSent", "position"],
  "T3_Hidden_properties": ["syncMetadata", "localizedLabels"]
}
```

### Do Not Model Location as DTDL Properties

Put a twin's position and orientation in the [`$turboTwin` extension](turbotwin-extension.md). TurboTwin uses `turbotwin_metadata` for spatial queries. Ordinary properties named `latitude`, `longitude` and `elevation` won't place the twin on the map.

```json
{
  "$turboTwin": {
    "locationMode": "Static",
    "location": { "latitude": 47.62, "longitude": -122.35, "elevation": 100.0 },
    "orientation": { "yaw": 45.0, "pitch": 0.0, "roll": 0.0 }
  }
}
```

A road's centerline or a site's boundary describes a shape. Define these as GeoJSON properties in the model's `contents` array.

```json
[
  { "@type": "Property", "name": "boundary", "schema": "polygon", "writable": true },
  { "@type": "Property", "name": "centerline", "schema": "lineString", "writable": true }
]
```

### Twin Properties Must Be Defined in the Model

Properties set on a twin instance are **silently dropped** on import if they are not defined on the twin's model (or any of its parent models via `extends`). This is a common source of data loss — always verify that every property on your twin instances exists in the model hierarchy.

### Do Not Put Custom Fields in `$turboTwin`

Only use fields from the extension schema. On **models**, only `visualAsset` and `ueClass` are valid. On **twins**, only `locationMode`, `location`, `orientation`, `streamName`, `visualAsset`, and `ueClass` are valid. Custom fields like `domain`, `isPlaced`, `defaultScale`, or `defaultOrientation` will be ignored or cause errors. Use DTDL properties for any custom data.

See [TurboTwin Extension](turbotwin-extension.md) for the complete schema reference.

## Complete Example

Use this standalone array for a building example. Import it separately from the earlier snippets, which reuse some model IDs.

```json
[
  {
    "@context": "dtmi:dtdl:context;4",
    "@id": "dtmi:com:example:Building;1",
    "@type": "Interface",
    "displayName": "Building",
    "contents": [
      { "@type": "Property", "name": "name", "schema": "string" },
      { "@type": "Property", "name": "address", "schema": "string" },
      { "@type": "Property", "name": "yearBuilt", "schema": "integer" },
      {
        "@type": "Relationship",
        "name": "hasFloor",
        "target": "dtmi:com:example:Floor;1"
      }
    ]
  },
  {
    "@context": "dtmi:dtdl:context;4",
    "@id": "dtmi:com:example:Floor;1",
    "@type": "Interface",
    "displayName": "Floor",
    "contents": [
      { "@type": "Property", "name": "floorNumber", "schema": "integer" },
      {
        "@type": "Relationship",
        "name": "hasRoom",
        "target": "dtmi:com:example:Room;1"
      }
    ]
  },
  {
    "@context": "dtmi:dtdl:context;4",
    "@id": "dtmi:com:example:Room;1",
    "@type": "Interface",
    "displayName": "Room",
    "contents": [
      { "@type": "Property", "name": "name", "schema": "string" },
      { "@type": "Property", "name": "capacity", "schema": "integer" },
      { "@type": "Telemetry", "name": "temperature", "schema": "float" },
      { "@type": "Telemetry", "name": "humidity", "schema": "float" },
      {
        "@type": "Component",
        "name": "thermostat",
        "schema": "dtmi:com:example:Thermostat;1"
      }
    ]
  },
  {
    "@context": "dtmi:dtdl:context;4",
    "@id": "dtmi:com:example:Thermostat;1",
    "@type": "Interface",
    "displayName": "Thermostat",
    "contents": [
      { "@type": "Property", "name": "targetTemperature", "schema": "float" },
      { "@type": "Telemetry", "name": "currentTemperature", "schema": "float" }
    ]
  }
]
```

## Importing Models

For a models-only import, pass the interface array as JSON. Include parent interfaces in the same batch or import them first.

```typescript
await connections.core.reducers.addModelsFromJson({ json: JSON.stringify(models) });
```

For a graph with models, twins and relationships, choose how to handle existing data. The TypeScript SDK expects a tagged object for each mode.

> **Before replacing a model**, check which properties the import omits. `UpdateExisting` removes omitted properties and their values on every affected twin. [Review the other effects of replacement](turbotwin-extension.md#import_dtdl_graph_from_json).

- `conflictMode` (`ImportModeConflict`): `{ tag: 'SkipExisting' }` |
  `{ tag: 'UpdateExisting' }` | `{ tag: 'FailOnConflict' }`
- `configMode` (`ImportModeSystemConfig`): `{ tag: 'SkipExisting' }` |
  `{ tag: 'UpdateExisting' }` | `{ tag: 'ReplaceAll' }`

```typescript
await connections.core.reducers.importDtdlGraphFromJson({
  graphJson: JSON.stringify(graph),
  conflictMode: { tag: 'FailOnConflict' },  // Stop if an item already exists.
  configMode: { tag: 'SkipExisting' }       // Keep existing settings.
});
```

See [Import/Export Workflow](../guides/import-export.md) for the full workflow.

## Next Steps

- [DTDL Inheritance](inheritance.md) — model hierarchies with `extends`
- [TurboTwin Extension](turbotwin-extension.md) — spatial metadata, visual assets, UE class overrides
- [Reducer API Reference](../api-reference/index.md) — available operations for twins, properties, telemetry
- [Dual-Module Architecture](../architecture.md) — understanding Core vs Telemetry modules
