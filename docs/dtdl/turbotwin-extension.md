# TurboTwin Extension

Use `$turboTwin` to place a twin on the map and choose what appears in the 3D viewer. For a pump, set the default mesh on the **model** and the coordinates on each **twin**. For a moving vehicle, link the twin to a position stream.

Start with the [twin examples](#the-turbotwin-block) if your project already has an origin. Otherwise, set one in [project configuration](#project-configuration).

## System Configuration

Projects can include system-wide configuration using a `$systemConfig` block at the top level of the graph JSON. These key-value pairs describe the project context:

```json
{
  "$systemConfig": {
    "projectName": "Snowden Towers",
    "country": "United States",
    "state": "Pennsylvania",
    "city": "Pittsburgh",
    "neighborhood": "Brownsville",
    "spatialReference": "WGS84",
    "elevationUnit": "meters",
    "coordinateSystem": "EPSG:4326",
    "projectType": "Smart Building Complex",
    "buildingCount": "10",
    "totalFloors": "16",
    "totalRooms": "40",
    "deploymentDate": "2024-07-15",
    "version": "2.1.0",
    "defaultSearchRadius": "500.0"
  }
}
```

All values are stored as strings. You can use any keys — there is no fixed schema.

> **Note:** The `Latitude`, `Longitude`, and `Altitude` keys previously used in `$systemConfig` for the project's geographic origin have been replaced by `$projectConfig`. See [Project Configuration](#project-configuration) below.

## Project Configuration

The `$projectConfig` block configures how the project's geographic origin is determined. This replaces the legacy approach of storing `Latitude`/`Longitude`/`Altitude` in `$systemConfig`.

### Static Location

A fixed geographic origin for the project:

```json
{
  "$projectConfig": {
    "projectLocationMode": "Static",
    "latitude": 47.6205,
    "longitude": -122.349,
    "altitude": 100.0,
    "useFirstTwinFallback": true
  }
}
```

### Twin Reference

Use a specific twin's geo-location as the project origin:

```json
{
  "$projectConfig": {
    "projectLocationMode": "TwinReference",
    "twinId": "building-a",
    "useFirstTwinFallback": true
  }
}
```

### None (Default)

Leave the origin unset to use [first twin fallback](#first-twin-fallback) or the origin in your level.

```json
{
  "$projectConfig": {
    "projectLocationMode": "None",
    "useFirstTwinFallback": true
  }
}
```

### Project Location Modes

| Mode | Fields | Description |
|------|--------|-------------|
| `None` | *(none)* | No project-level origin; relies on first-twin fallback or level actor |
| `Static` | `latitude`, `longitude`, `altitude` | Fixed geographic origin (WGS84) |
| `TwinReference` | `twinId` | Use the referenced twin's geo-location as project origin |

### First Twin Fallback

With `useFirstTwinFallback: true` (the default) and no configured origin, Unreal waits for a placed static twin. At that point it uses the mean position of the placed static twins already in the cache. With one twin, that twin's position becomes the origin.

In `TwinReference` mode, Unreal waits for the selected twin to sync. If no origin resolves, Unreal leaves the level's `GeoReferencingSystem` actor unchanged.

### Reducers

| Reducer | Parameters | Description |
|---------|-----------|-------------|
| `set_project_location_static` | `latitude: f64`, `longitude: f64`, `altitude: f64` | Set a fixed geographic origin |
| `set_project_location_twin_reference` | `twin_id: String` | Use a twin's location as origin |
| `clear_project_location` | *(none)* | Clear the origin (set to None) |
| `set_first_twin_fallback` | `enabled: bool` | Enable/disable first-twin fallback |

### Legacy Migration

Older exports that store `Latitude`, `Longitude`, and `Altitude` as keys in `$systemConfig` are automatically migrated to `$projectConfig` with `Static` mode on import. New exports use `$projectConfig` exclusively and no longer include these keys in `$systemConfig`.

## The $turboTwin Block

### On Twins (Static Location)

For fixed assets like buildings, rooms, and equipment, the `$turboTwin` block contains location and orientation directly:

```json
{
  "$dtId": "building-a",
  "$metadata": { "$model": "dtmi:example:Building;1" },
  "name": "Building A",
  "$turboTwin": {
    "locationMode": "Static",
    "location": {
      "latitude": 47.6205,
      "longitude": -122.349,
      "elevation": 100.0
    },
    "orientation": {
      "yaw": 45.0,
      "pitch": 0.0,
      "roll": 0.0
    }
  }
}
```

### On Twins (Dynamic Location)

For moving assets like vehicles and robots, the `$turboTwin` block references a telemetry stream instead:

```json
{
  "$dtId": "truck-1",
  "$metadata": { "$model": "dtmi:example:Vehicle;1" },
  "name": "Delivery Truck 1",
  "$turboTwin": {
    "locationMode": "Dynamic",
    "streamName": "truck_1_location",
    "location": {
      "latitude": 0.0,
      "longitude": 0.0,
      "elevation": 0.0
    },
    "orientation": {
      "yaw": 0.0,
      "pitch": 0.0,
      "roll": 0.0
    }
  }
}
```

> **Note:** For dynamic twins, the `location` and `orientation` fields contain default values. The actual position is read in real time from the telemetry stream referenced by `streamName`.

### On Models (Visual Asset & UE Class)

Models can define a default visual asset and/or UE actor class for all twins of that type:

```json
{
  "@id": "dtmi:example:Pump;1",
  "@type": "Interface",
  "@context": "dtmi:dtdl:context;4",
  "$turboTwin": {
    "visualAsset": {
      "assetPath": "pump",
      "assetId": 42,
      "assetScope": "turbotwin",
      "assetSource": "AssetModule"
    },
    "ueClass": {
      "classPath": "/Game/Blueprints/BP_Pump.BP_Pump_C"
    }
  },
  "contents": []
}
```

> **Important:** On models, `$turboTwin` only supports `visualAsset` and `ueClass`. Do not add custom fields like `domain`, `defaultScale`, `defaultOrientation`, or `isPlaced` — these are not part of the extension schema and will be ignored. Use DTDL properties for any custom per-model or per-twin data.

## Valid `$turboTwin` Fields

### On Models

| Field | Type | Description |
|-------|------|-------------|
| `visualAsset` | object | Default 3D visual asset for all twins of this type |
| `ueClass` | object | Default Unreal actor class for all twins of this type |

**No other fields are valid on models.**

### On Twins

| Field | Type | Description |
|-------|------|-------------|
| `locationMode` | `"Static"` / `"Dynamic"` / `"None"` | How this twin's location is determined |
| `location` | object | `{ latitude, longitude, elevation }` — only for Static mode |
| `orientation` | object | `{ yaw, pitch, roll }` — only for Static mode |
| `streamName` | string | Telemetry stream name — only for Dynamic mode |
| `visualAsset` | object | Per-twin visual asset override |
| `ueClass` | object | Per-twin UE actor class override |

**No other fields are valid on twins.** Fields like `domain`, `isPlaced`, `defaultScale`, `defaultOrientation`, or `verticalOffset` are not part of the schema. Use DTDL properties instead.

### Location Mode Rules

| Mode | `location` | `orientation` | `streamName` |
|------|-----------|---------------|-------------|
| `Static` | Required | Required | Not used |
| `Dynamic` | Not used | Not used | Required |
| `None` | Not used | Not used | Not used |

Twins with `locationMode: "None"` should not include `location` or `orientation` blocks.

## Location Modes

TurboTwin supports three location modes:

### Static Mode

For assets with fixed, known positions — buildings, rooms, mounted sensors, stationary equipment.

- Location and orientation are stored directly on the twin's metadata
- Updated via the `update_twin_static_location` and `update_twin_static_orientation` reducers
- Efficient for assets that rarely or never move

### Dynamic Mode

For assets that move — vehicles, robots, drones, mobile equipment.

- Location comes from a telemetry stream in the telemetry module
- The twin's metadata stores a `streamName` that links to the telemetry stream
- Location updates arrive as real-time telemetry data
- Supports time-series queries on position history

### None Mode

Indicates the twin has no spatial data. Use this for logical twins (organizations, processes) that don't have a physical location.

## Visual Assets

Visual assets define what 3D model to render for a twin in visualization clients. In the web client you can also pick the asset while creating a model or twin, in the **Visual Asset** section of the create drawer.

### Schema

| Field | Type | Required | Default | Description |
|-------|------|----------|---------|-------------|
| `assetPath` | string | Yes | — | Asset name/path **without extension** (e.g., `"pump"`). For `"Disk"` assets this is the file stem; for `"AssetModule"` assets it is a display name |
| `assetId` | number | For `AssetModule` | — | Asset library ID used to look up renditions. Exports preserve this ID. |
| `assetScope` | string | With `assetId` on import | — | Owning project name or `turbotwin` for Organization. Exports omit this field. |
| `assetSource` | enum | No | `"Disk"` | `"Disk"` (file resolved by path) or `"AssetModule"` (asset-library asset resolved by `assetId`) |
| `assetTypes` | array | No | — | **Legacy, accepted on import for backward compatibility and no longer exported.** Per-format entries (`format`, `scaleFactor`); `scaleFactor` is ignored — rendering scale lives on the asset's rendition correction transform |

### Twin-Level Visual Asset

Visual assets can be set on individual twins, nested inside the `$turboTwin` block alongside location and orientation:

```json
{
  "$dtId": "pump-001",
  "$metadata": { "$model": "dtmi:example:Pump;1" },
  "$turboTwin": {
    "locationMode": "Static",
    "location": { "latitude": 51.5, "longitude": -0.12, "elevation": 10 },
    "orientation": { "yaw": 45, "pitch": 0, "roll": 0 },
    "visualAsset": {
      "assetPath": "pump",
      "assetId": 42,
      "assetScope": "turbotwin",
      "assetSource": "AssetModule"
    },
    "ueClass": {
      "classPath": "/Game/Blueprints/BP_SpecialPump.BP_SpecialPump_C"
    }
  }
}
```

### Disk Resolution

When `assetSource` is `"Disk"`, the Unreal plugin resolves paths by appending the chosen format's extension to the extensionless `assetPath`:

```
{ProjectDir}/TurboTwin/{ModelsRootPath}/{assetPath}.{format}
```

With the default `ModelsRootPath` of `Models`, a twin with `assetPath: "pump"` and a USD format entry loads from `{ProjectDir}/TurboTwin/Models/pump.usd`. The `ModelsRootPath` subfolder is configurable in **Project Settings > Plugins > TurboTwin > Visual Models**. The `TurboTwin/` directory is auto-created if it doesn't exist.

### Lookup Priority

When rendering a twin, the visual asset is resolved in this order:

1. **`twin_asset_binding` table** — per-twin override (highest priority)
2. **`model_asset_binding` table** — model-level default for all twins of that type
3. **No visual asset** — default representation (e.g., sphere in Unreal)

Each binding is one format-free row carrying `assetPath`, `assetSource`, and (for asset-library assets) the asset id; clients pick the concrete file format from the asset's renditions and the project's rendition preferences.

### Which assets a project can bind

A project can use its own assets, assets shared with the whole organization, and assets owned by projects on its read list.

| If you want to… | In the web client | In a script |
|---|---|---|
| Give one project read access | As an org admin, open the receiving project's **Project Config > Assets > Reads assets from** and add the owner project. | Call `set_project_asset_read_scopes(project_name, scopes)` on the org module. |
| Share an asset with every project | Open the organization asset library at `/org/assets` and choose **Move > Organization**. | Call `update_asset` on the asset module with `scope` set to `turbotwin`. |

Read access lets members see and link assets. Only the owning project can edit them. You can list active projects in the same organization. Access applies only to the projects you name. To see which projects read yours, check **Read by**. Each project edits its own list.

**Move** is available to asset admins and uploaders with write access to both scopes. Moving an asset to another project removes it from the original project.

**When importing an export**, supply `assetScope` alongside each `assetId` in `visualAsset` and `projectSurfaces`. Exports omit the scope. The web client and Import Studio look it up in the asset library before import. Scripts must do the same.

If the scope isn't allowed, a graph import keeps the existing binding or skips the surface, records an `import_warning` and continues. The `update_twin_from_json` reducer rejects the entire update.

## UE Class Override

Set `ueClass` to spawn a specific Blueprint or C++ actor for a twin. Set it on the model if every twin of that type should use the class.

### Schema

| Field | Type | Required | Description |
|-------|------|----------|-------------|
| `classPath` | string | Yes | Full Unreal class path (e.g., `"/Game/Blueprints/BP_Pump.BP_Pump_C"`) |

### Lookup Priority

When spawning a twin actor, the UE class is resolved in this order:

1. **`twin_ue_class` table** — per-twin override (highest priority)
2. **`model_ue_class` table** — model-level default for all twins of that type
3. **Unreal project settings** — configured default twin actor class

### Examples

**Model-level UE class** (all pumps use the same Blueprint):
```json
{
  "@id": "dtmi:example:Pump;1",
  "@type": "Interface",
  "$turboTwin": {
    "ueClass": {
      "classPath": "/Game/Blueprints/BP_Pump.BP_Pump_C"
    }
  }
}
```

**Twin-level UE class override** (specific twin uses a custom Blueprint):
```json
{
  "$dtId": "pump-special",
  "$metadata": { "$model": "dtmi:example:Pump;1" },
  "$turboTwin": {
    "ueClass": {
      "classPath": "/Game/Blueprints/BP_SpecialPump.BP_SpecialPump_C"
    }
  }
}
```

## Geolocation Reference

### Coordinates

**Coordinate system**: WGS84 (World Geodetic System 1984)

| Field | Range | Description |
|-------|-------|-------------|
| `latitude` | -90.0 to +90.0 | South Pole to North Pole |
| `longitude` | -180.0 to +180.0 | West to East |
| `elevation` | any value | Meters above (+) or below (-) sea level |

### Orientation

**Units**: Degrees

| Field | Axis | Convention |
|-------|------|------------|
| `yaw` | Vertical (Z) | 0 = North, 90 = East, 180 = South, 270 = West |
| `pitch` | Lateral (Y) | Positive = tilted up, Negative = tilted down |
| `roll` | Longitudinal (X) | Positive = right side down, Negative = left side down |

## Available Reducers

The tables use server names. The JSON snippets illustrate argument values. In TypeScript, use the generated camelCase names and tagged objects for enums, as in [Importing Models](modeling-guide.md#importing-models).

### Metadata Reducers

| Reducer | Parameters | Description |
|---------|-----------|-------------|
| `create_turbotwin_metadata` | `twin_id`, `latitude`, `longitude`, `elevation`, `yaw`, `pitch`, `roll` | Add static location metadata to an existing twin |
| `add_twin_with_metadata` | `twin_data` (nested, see below) | Create a twin and its metadata in one call |
| `update_twin_static_location` | `twin_id`, `latitude`, `longitude`, `elevation` | Update a static twin's geographic position |
| `update_twin_static_orientation` | `twin_id`, `yaw`, `pitch`, `roll` | Update a static twin's orientation |
| `update_twin_location_mode` | `twin_id`, `new_mode` | Switch between `Static`, `Dynamic`, and `None` |
| `update_twin_dynamic_location_stream_name` | `twin_id`, `stream_name` | Set or change the telemetry stream for a dynamic twin |
| `delete_turbotwin_metadata` | `twin_id` | Remove spatial metadata from a twin (keeps the twin) |

#### create_turbotwin_metadata

```json
{
  "twin_id": "building-a",
  "latitude": 47.6205,
  "longitude": -122.349,
  "elevation": 100.0,
  "yaw": 45.0,
  "pitch": 0.0,
  "roll": 0.0
}
```

#### add_twin_with_metadata

Creates both the twin and its metadata in a single call:

```json
{
  "twin_data": {
    "twin_data": {
      "twin_id": "sensor-1",
      "dtmi": "dtmi:example:Sensor;1"
    },
    "metadata": {
      "location_mode": "Static",
      "geo_location_latitude": 47.6205,
      "geo_location_longitude": -122.349,
      "geo_location_elevation": 50.0,
      "orientation_yaw": 0.0,
      "orientation_pitch": 0.0,
      "orientation_roll": 0.0,
      "stream_name": null
    }
  }
}
```

#### update_twin_static_location

```json
{
  "twin_id": "building-a",
  "latitude": 47.6100,
  "longitude": -122.3400,
  "elevation": 75.0
}
```

#### update_twin_static_orientation

```json
{
  "twin_id": "camera-1",
  "yaw": 90.0,
  "pitch": -30.0,
  "roll": 0.0
}
```

#### update_twin_location_mode

```json
{
  "twin_id": "asset-1",
  "new_mode": "Dynamic"
}
```

Valid modes: `"Static"`, `"Dynamic"`, `"None"`.

#### update_twin_dynamic_location_stream_name

```json
{
  "twin_id": "truck-1",
  "stream_name": "truck_1_location"
}
```

If the twin already has metadata, switch it to `Dynamic` before assigning the stream. If it has no metadata, this call creates it in `Dynamic` mode.

#### delete_turbotwin_metadata

```json
{
  "twin_id": "building-a"
}
```

### Asset Reducers

A binding links a model or twin to an asset. For an asset from the library, use a scoped reducer and provide the [owning scope](#which-assets-a-project-can-bind). Set scale on the rendition with `AssetRendition.correction_scale_*`.

| Reducer | Parameters | Description |
|---------|-----------|-------------|
| `set_model_asset_binding` | `dtmi`, `asset_path`, `asset_source`, `asset_module_asset_id?` | Bind a visual asset to a model (upserts by dtmi) |
| `set_model_asset_binding_scoped` | `dtmi`, `asset_path`, `asset_module_asset_id`, `asset_scope` | Bind a library asset to a model using its scope |
| `set_twin_asset_binding_scoped` | `twin_id`, `asset_path`, `asset_module_asset_id`, `asset_scope` | Override a twin's asset using its scope |
| `remove_model_asset_binding` | `dtmi` | Remove a model's visual asset binding |
| `set_twin_asset_binding` | `twin_id`, `asset_path`, `asset_source`, `asset_module_asset_id?` | Bind a visual asset to a twin (overrides the model binding) |
| `remove_twin_asset_binding` | `twin_id` | Remove a twin's visual asset binding |

#### set_model_asset_binding

```json
{
  "dtmi": "dtmi:example:Pump;1",
  "asset_path": "pump",
  "asset_source": "Disk",
  "asset_module_asset_id": null
}
```

#### set_twin_asset_binding

```json
{
  "twin_id": "pump-001",
  "asset_path": "pump",
  "asset_source": "AssetModule",
  "asset_module_asset_id": 42
}
```

### UE Class Reducers

| Reducer | Parameters | Description |
|---------|-----------|-------------|
| `set_model_ue_class` | `dtmi`, `class_path` | Set the UE actor class for a model (upserts) |
| `remove_model_ue_class` | `dtmi` | Remove the UE actor class association from a model |
| `set_twin_ue_class` | `twin_id`, `class_path` | Set a UE actor class override for a twin (upserts) |
| `remove_twin_ue_class` | `twin_id` | Remove the UE actor class override from a twin |

#### set_model_ue_class

```json
{
  "dtmi": "dtmi:example:Pump;1",
  "class_path": "/Game/Blueprints/BP_Pump.BP_Pump_C"
}
```

#### set_twin_ue_class

```json
{
  "twin_id": "pump-001",
  "class_path": "/Game/Blueprints/BP_SpecialPump.BP_SpecialPump_C"
}
```

### System Config Reducers

| Reducer | Parameters | Description |
|---------|-----------|-------------|
| `set_system_config` | `config_key`, `config_value` | Set a system configuration key-value pair |
| `delete_system_config` | `config_key` | Delete a system configuration entry |

#### set_system_config

```json
{
  "config_key": "projectName",
  "config_value": "Snowden Towers"
}
```

### Import/Export Reducers

For exports, listen for `ExportResultEvent` and match the result to your `request_id` (`u128`).

| Reducer | Parameters | Description |
|---------|-----------|-------------|
| `import_dtdl_graph_from_json` | `graph_json`, `conflict_mode`, `config_mode` | Import a full DTDL graph with TurboTwin extensions |
| `export_graph` | `request_id` | Export the entire graph including all `$turboTwin` data |
| `export_twin` | `request_id`, `twin_id` | Export a single twin with its `$turboTwin` block |
| `export_model` | `request_id`, `dtmi` | Export a single model with its `$turboTwin` block |

#### import_dtdl_graph_from_json

```json
{
  "graph_json": "<stringified JSON>",
  "conflict_mode": "FailOnConflict",
  "config_mode": "SkipExisting"
}
```

> **Check the model diff before replacing existing data.** Both `UpdateExisting` and `MergeExisting` replace a model's contents. Removing a property from a model deletes its values on every twin of that type.

| Conflict mode | Effect |
|---|---|
| `FailOnConflict` | Stop the whole import if an item already exists. |
| `SkipExisting` | Add new items and leave existing ones alone. |
| `UpdateExisting` | Replace existing items. A twin keeps only the imported properties, position, location stream and outgoing relationships. It loses its geometry, rig and mesh-section bindings. |
| `MergeExisting` | Only available through `import_dtdl_graph_from_json_with_string_modes`. Keep other twin properties, position and relationships. Models are still replaced. |

Choose a separate mode for system configuration. `SkipExisting` adds only new keys, `UpdateExisting` merges imported keys into the current settings and `ReplaceAll` replaces all settings.

## Graph Import/Export Format

This graph is ready for import once you replace the example asset IDs, scopes, class paths and stream name with your own. The model supplies the default building asset. Building A overrides it.

```json
{
  "$systemConfig": {
    "projectName": "Snowden Towers",
    "spatialReference": "WGS84",
    "elevationUnit": "meters"
  },
  "digitalTwinsModels": [
    {
      "@id": "dtmi:example:Vehicle;1",
      "@type": "Interface",
      "@context": "dtmi:dtdl:context;4",
      "contents": []
    },
    {
      "@id": "dtmi:example:Building;1",
      "@type": "Interface",
      "@context": "dtmi:dtdl:context;4",
      "$turboTwin": {
        "visualAsset": {
          "assetPath": "building",
          "assetId": 42,
          "assetScope": "turbotwin",
          "assetSource": "AssetModule"
        },
        "ueClass": {
          "classPath": "/Game/Blueprints/BP_Building.BP_Building_C"
        }
      },
      "contents": []
    }
  ],
  "digitalTwinsGraph": {
    "digitalTwins": [
      {
        "$dtId": "building-a",
        "$metadata": { "$model": "dtmi:example:Building;1" },
        "$turboTwin": {
          "locationMode": "Static",
          "location": {
            "latitude": 47.6205,
            "longitude": -122.349,
            "elevation": 100.0
          },
          "orientation": {
            "yaw": 45.0,
            "pitch": 0.0,
            "roll": 0.0
          },
          "visualAsset": {
            "assetPath": "custom-building-a",
            "assetId": 43,
            "assetScope": "turbotwin",
            "assetSource": "AssetModule"
          },
          "ueClass": {
            "classPath": "/Game/Blueprints/BP_CustomBuilding.BP_CustomBuilding_C"
          }
        }
      },
      {
        "$dtId": "truck-1",
        "$metadata": { "$model": "dtmi:example:Vehicle;1" },
        "$turboTwin": {
          "locationMode": "Dynamic",
          "streamName": "truck_1_location",
          "location": {
            "latitude": 0.0,
            "longitude": 0.0,
            "elevation": 0.0
          },
          "orientation": {
            "yaw": 0.0,
            "pitch": 0.0,
            "roll": 0.0
          }
        }
      }
    ],
    "relationships": []
  }
}
```

Visual assets and UE class associations are automatically included in import/export. JSON without `visualAsset` or `ueClass` fields imports without errors (backward compatible).

## Common Use Cases

### Building Management

Set the building's coordinates and orientation once in `Static` mode. Use the same approach for its floors and rooms.

### Asset Tracking

Give each vehicle a `Dynamic` location and point `streamName` at its GPS stream. Check the twin's position as readings arrive.

### Sensor Networks

Call `add_twin_with_metadata` once per mounted sensor. Reuse a single model ID and give each twin its own coordinates.

### 3D Visualization

Set the standard pump mesh on the model. If one pump looks different, override its visual asset on the twin. Removing the override restores the model default.

## Next Steps

- [Core Concepts](../concepts.md) -- key terms and DTDL basics
- [TypeScript SDK](../typescript/getting-started.md) -- build applications that use the TurboTwin extension
- [Temporal Queries](../typescript/temporal-queries.md) -- query historical location data for dynamic twins
