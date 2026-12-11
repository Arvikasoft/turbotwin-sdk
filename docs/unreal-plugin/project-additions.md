# What the Plugin Adds to Your Project

Enabling the TurboTwin plugin changes more than the plugin folder. Its `Config` folder adds
settings to your project's configuration, and its descriptor (`TurboTwin.uplugin`) enables a set
of engine plugins. This page lists both, so you know what to expect and what can conflict with
your own setup.

## Configuration

Unreal merges these files from the plugin's `Config` folder into your project's configuration
when the plugin is enabled. You do not copy anything into your own `Config` folder.

### `Engine.ini`: the `TerrainTrace` channel and the `TurboTwinTerrain` profile

| Entry | What it is |
|---|---|
| Trace channel `TerrainTrace` on `ECC_GameTraceChannel1` | Default response Ignore. Ground surfaces block it, and the plugin traces it to clamp twins to the terrain and to snap to the ground |
| Collision profile `TurboTwinTerrain` | Object type WorldStatic, query and physics, blocks every channel including `TerrainTrace`. The plugin applies it to its ground surfaces. It shows under **Project Settings > Engine > Collision > Preset** |

Both show in **Project Settings > Engine > Collision** like your own entries.

Other terrain in your level (Cesium tilesets, imported meshes) is clamped to only when it blocks
`TerrainTrace`: set that channel to Block on those actors, or give them the `TurboTwinTerrain`
profile.

**If your project already uses `ECC_GameTraceChannel1`.** The plugin reserves that slot for
`TerrainTrace`. When your project defines its own channel there:

1. Move your channel to a free slot (Game Trace Channel 2 and up) under **Project Settings >
   Engine > Collision**, and update what refers to it (collision presets, trace calls in code
   or Blueprints that name the slot).
2. Or keep your channel and point the plugin at another one: set **Project Settings > Plugins >
   TurboTwin > Terrain > Terrain Trace Channel** to a channel your ground blocks. **None** turns
   terrain tracing off.

A project that defines `TerrainTrace` on slot 1 itself, with the same settings, has no conflict.

### `Game.ini`: effect definitions in the Asset Manager

Adds the primary asset type `TurboTwinEffect` to **Project Settings > Game > Asset Manager**. It
scans `/Game` and the plugin's content for effect definitions (`UTurboTwinEffectDefinition`) and
cooks every one into a packaged build, so the effects the plugin plays by name are always there.

It also sets the two style tables of **Project Settings > Plugins > TurboTwin Rich Text** to the
plugin's own `DT_SearchTextStyle` and `DT_JsonSyntax`. They style the search matches and the JSON
text in the list widgets. Pick other tables there to change the look.

### `DefaultTurboTwin.ini`: redirects for renamed classes

The plugin's own settings branch. It holds `CoreRedirects` that map old class, struct and
function names of the plugin to the current ones, so Blueprints and levels saved with an older
plugin version still load. You do not need to change anything here.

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

The descriptor also names `SpacetimeDbSdk` (enabled, marked optional). It is not an engine plugin:
it is the SpacetimeDB Unreal SDK that you install next to TurboTwin, see
[Plugin Installation](integration-guide.md#plugin-installation). The plugin on Fab holds the SDK
inside its own folder, so a Fab install has no second plugin.

### Optional plugins you enable yourself

The descriptor names these but leaves them off. Your project enables them, and the plugin compiles
the matching support only when your `.uproject` enables them (rebuild after a change):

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
