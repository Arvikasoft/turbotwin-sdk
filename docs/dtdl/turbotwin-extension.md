# TurboTwin Extension

The TurboTwin extension adds spatial metadata to digital twins, enabling 3D visualization, geographic mapping, and spatial awareness. It uses a `$turboTwin` block on twins and models to store geolocation, orientation, and visual asset data.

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

No explicit origin configured. When combined with `useFirstTwinFallback: true`, the system uses the first twin with a non-zero geo-location as the project origin:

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

When `useFirstTwinFallback` is `true` (the default) and the project location mode is `None` or resolution fails, the Unreal client defers geo-referencing setup until the first twin with a non-zero geo-location arrives. That twin's location becomes the project origin.

If all resolution fails (no config, no twin fallback), the level's `GeoReferencingSystem` actor is left untouched.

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
| `assetId` | number | No | — | Asset-library asset id. This is the load-bearing link for `"AssetModule"` assets: clients resolve the asset's renditions by this id, and export/import round-trips preserve it |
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

Every asset in the org's asset library has one scope: a project, or **Organization** (shared with every project in the org). A project binds its own assets, the Organization ones, and the assets of the projects on its asset read list. The core refuses an asset of any other project.

The core cannot read the asset library, so a `visualAsset` that carries an `assetId` also states the asset's scope as `assetScope`: the project's name, or `turbotwin` for Organization. The same goes for a `projectSurfaces` entry. A graph import binds the asset only when that scope is one the project may bind. Otherwise it leaves the twin's or model's binding as it was, skips the surface, and reports an `import_warning`; the rest of the import goes through. `update_twin_from_json` refuses the whole update instead. An export does not carry the scope: the web app's graph import and the Import Studio fill it in from the assets you can see before they send the file, so a script that imports an export does the same.

There are two ways to use one project's asset in other projects:

1. **Add the project to the read list (the asset does not move).** In **Project Config > Assets**, under **Reads assets from**, an org admin adds the project that owns the asset. Members of the reading project can then see and link that project's assets, but cannot change them: writes stay with the owning project. The list names other active projects of the same org, and it is not transitive: a project reads only the projects on its own list. Under **Read by**, the same page shows which projects have this project on their list (read only there: each project changes its own list). A script sets the list with the org module's `set_project_asset_read_scopes` reducer (`project_name`, `scopes`).
2. **Move the asset to Organization (every project gets it).** In the org asset library (`/org/assets`), use the asset's **Move** action and choose Organization. A move to another project takes the asset out of the first project instead. Only asset admins and uploaders see Move, because a move needs write access to both the old and the new scope. A script makes the same move with the asset module's `update_asset` reducer and the new `scope` (`turbotwin` is Organization).

## UE Class Override

The `$turboTwin` block also supports Unreal Engine actor class overrides via `ueClass`. This allows the database to drive which Blueprint or C++ actor class is spawned for a twin, instead of using the default `ATwinActor`.

### Schema

| Field | Type | Required | Description |
|-------|------|----------|-------------|
| `classPath` | string | Yes | Full Unreal class path (e.g., `"/Game/Blueprints/BP_Pump.BP_Pump_C"`) |

### Lookup Priority

When spawning a twin actor, the UE class is resolved in this order:

1. **`twin_ue_class` table** — per-twin override (highest priority)
2. **`model_ue_class` table** — model-level default for all twins of that type
3. **Unreal project settings** — default `ATwinActor` class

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

> **Note:** The twin must already be in `Dynamic` mode, or this reducer will create metadata with `Dynamic` mode automatically.

#### delete_turbotwin_metadata

```json
{
  "twin_id": "building-a"
}
```

### Asset Reducers

Visual assets are bound to a model or a twin by a single binding row; the
binding names the asset by path and source, and scale lives on the asset's
rendition (`AssetRendition.correction_scale_*`), not on the binding.

| Reducer | Parameters | Description |
|---------|-----------|-------------|
| `set_model_asset_binding` | `dtmi`, `asset_path`, `asset_source`, `asset_module_asset_id?` | Bind a visual asset to a model (upserts by dtmi) |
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

| Reducer | Parameters | Description |
|---------|-----------|-------------|
| `import_dtdl_graph_from_json` | `graph_json`, `conflict_mode`, `config_mode` | Import a full DTDL graph with TurboTwin extensions |
| `export_graph` | *(none)* | Export the entire graph including all `$turboTwin` data |
| `export_twin` | `twin_id` | Export a single twin with its `$turboTwin` block |
| `export_model` | `dtmi` | Export a single model with its `$turboTwin` block |

#### import_dtdl_graph_from_json

```json
{
  "graph_json": "<stringified JSON>",
  "conflict_mode": "UpdateExisting",
  "config_mode": "UpdateExisting"
}
```

**Conflict modes** (how to handle existing twins/models):
- `SkipExisting` — skip items that already exist
- `UpdateExisting` — replace existing items: a twin keeps only the imported
  properties, position, location stream and outgoing relationships and loses
  its geometry, rig and mesh-section bindings, and a model keeps only the
  imported contents. The string-mode reducer
  `import_dtdl_graph_from_json_with_string_modes` also takes `MergeExisting`,
  which keeps a twin's other properties, position and relationships. It replaces
  an existing model the same way: properties the imported model lacks are
  deleted with their values on every twin
- `FailOnConflict` — fail the entire import if any item already exists

**Config modes** (how to handle system config):
- `SkipExisting` — keep existing config, only add new keys
- `UpdateExisting` — merge imported keys into existing config
- `ReplaceAll` — replace all config with the imported config

## Graph Import/Export Format

A full graph export includes `$systemConfig`, models, twins (with `$turboTwin` blocks), and relationships:

```json
{
  "$systemConfig": {
    "projectName": "Snowden Towers",
    "spatialReference": "WGS84",
    "elevationUnit": "meters"
  },
  "digitalTwinsModels": [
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
            "assetId": 42,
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

Fixed assets with known geographic positions use **static location mode**. Set the latitude, longitude, elevation, and orientation once — they persist until explicitly updated. Ideal for buildings, floors, rooms, and mounted equipment.

### Asset Tracking

Moving assets like vehicles, robots, and drones use **dynamic location mode**. Link the twin to a telemetry stream that receives GPS or positioning data. The twin's position updates in real time as new telemetry arrives.

### Sensor Networks

Deploy many sensors at fixed positions by creating each twin with metadata in a single call using `add_twin_with_metadata`. All sensors share the same model, and each gets its own static location.

### 3D Visualization

Combine location, orientation, and visual assets to render twins in 3D. Set a default visual asset on the model (applies to all twins), then override individual twins as needed. The lookup priority (twin > model > default) lets you customize rendering per instance.

## Next Steps

- [Core Concepts](../concepts.md) -- key terms and DTDL basics
- [TypeScript SDK](../typescript/getting-started.md) -- build applications that use the TurboTwin extension
- [Temporal Queries](../typescript/temporal-queries.md) -- query historical location data for dynamic twins
