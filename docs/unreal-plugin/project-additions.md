# What the Plugin Adds to Your Project

Before enabling TurboTwin in an existing project, check **Project Settings > Engine > Collision**. The plugin reserves the first custom trace channel for terrain. If you already use that slot, choose one of the options below.

## Configuration

Unreal merges the plugin’s configuration when you enable it. Leave the files in the plugin’s `Config` folder.

### `Engine.ini`: the `TerrainTrace` channel and the `TurboTwinTerrain` profile

| Entry | What it is |
|---|---|
| Trace channel `TerrainTrace` on `ECC_GameTraceChannel1` | Default response Ignore. Ground surfaces block it, and the plugin traces it to clamp twins to the terrain and to snap to the ground |
| Collision profile `TurboTwinTerrain` | Object type WorldStatic, query and physics, blocks every channel including `TerrainTrace`. The plugin applies it to its ground surfaces. It shows under **Project Settings > Engine > Collision > Preset** |

To make twins follow a landscape, imported mesh or Cesium tileset, set the actor’s response to `TerrainTrace` to **Block** or use the `TurboTwinTerrain` profile.

**If you already use `ECC_GameTraceChannel1`**, check its name and settings. An identical definition of `TerrainTrace` needs no changes. For a different definition, choose one of these approaches.

- **Move your channel.** Choose a free slot under **Project Settings > Engine > Collision** and update collision presets, C++ traces and Blueprints that reference the old slot.
- **Change the plugin’s channel.** Under **Project Settings > Plugins > TurboTwin > Terrain > Terrain Trace Channel**, select a channel your ground blocks. Choose **None** to disable terrain tracing.

### `Game.ini`: effect definitions in the Asset Manager

In **Project Settings > Game > Asset Manager**, look for `TurboTwinEffect`. Unreal scans `/Game` and the plugin content for `UTurboTwinEffectDefinition` assets and includes each one in packaged builds. This lets the plugin play effects by name.

To change how list widgets display search matches and JSON, replace the default `DT_SearchTextStyle` and `DT_JsonSyntax` tables under **Project Settings > Plugins > TurboTwin Rich Text**.

### `DefaultTurboTwin.ini`: redirects for renamed classes

`CoreRedirects` maps older class, struct and function names to current names. Leave these entries in place so older Blueprints and levels still load.

## Engine plugins the descriptor enables

These plugins come with the engine. The TurboTwin descriptor enables them for your project.

| Plugin | Required |
|---|---|
| GeometryScripting | Yes |
| ScriptableToolsFramework | Yes |
| EnhancedInput | Yes |
| AudioCapture | Yes |
| Interchange | Yes |
| InterchangeAssets | Yes |
| Niagara | Yes |
| EngineCameras | Yes |
| GeoReferencing | Enabled, marked optional |
| USDImporter | Enabled, marked optional |
| MeshModelingToolsetExp | Enabled, marked optional (an experimental engine plugin) |

For a [source installation](integration-guide.md#plugin-installation), install the Spacetime Unreal SDK (`SpacetimeDbSdk`) alongside TurboTwin. The descriptor marks it optional because the Fab build bundles it.

### Optional plugins you enable yourself

To use these formats, enable the corresponding plugin in your `.uproject` and rebuild TurboTwin from source. Rebuild again if you change the setting.

| Plugin | Gives you | Details |
|---|---|---|
| CesiumForUnreal | The Cesium georeference, terrain and globe, and `3dtiles` renditions | [Georeferencing](georeferencing.md) |
| LidarPointCloud | `laz` and `las` point cloud renditions | [Asset Formats](asset-formats.md) |

The plugin on Fab is built without both, whatever your project enables. See
[Limits of the Fab Build](limits.md#what-the-fab-build-leaves-out).

## Platforms

Every module lists Win64 as its only platform in the descriptor. The plugin supports Windows
(Win64), see [Limits of the Fab Build](limits.md#engine-and-platform).

## Related

- [Install the Plugin from Fab](install.md)
- [Integration Guide](integration-guide.md)
- [Georeferencing](georeferencing.md)
- [Asset Formats](asset-formats.md)
- [Module Reference](modules.md)
