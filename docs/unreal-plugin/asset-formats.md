# Asset Formats in Unreal

An asset in TurboTwin can have several renditions, one per format. The Unreal plugin loads one
rendition for each twin and each surface. It walks the rendition priority list and takes the
first format the asset has and the app can load. This page lists every format the plugin knows,
what loads it, what your project must enable for it, and its limits.

## Formats

| Format | Loaded by | Your project needs | Limits |
|---|---|---|---|
| `pak` | Mounts the cooked pak (downloaded once, cached between sessions) | Nothing | Must be cooked for the app's engine version. Fastest, streams with Nanite. The format to ship heavy models in |
| `3dtiles` | Streams the tileset through Cesium for Unreal at the twin's placement | Cesium for Unreal | Tiles load as the camera moves, and only loaded tiles collide and can be clicked. Point and splat tiles never collide. The selection outline covers the tiles loaded when the twin was selected |
| `glb`, `gltf` | Imports the file at runtime | Nothing | No Nanite (a heavy model belongs in a `pak`). Files up to 512 MB. Over 300 mesh nodes, a model imports as one combined mesh. A skinned model draws in its bind pose: only rigid node animations play. A `gltf` must keep its buffers and textures next to the `.gltf` file, not in subfolders |
| `laz`, `las` | Decodes the point cloud at runtime | The LiDAR Point Cloud plugin | Files up to 2 GB. Every point stays in memory while the twin is shown. Not solid: a pawn walks through it |
| `usd`, `usda`, `usdc`, `usdz` | The Unreal USD runtime | USD Importer | Editor (Play In Editor) only. A packaged app skips USD; convert the model to a `pak`. See [Integration Guide](integration-guide.md#visual-model-setup) |
| `gsplat` | Not loaded | | The web viewer only. Build 3D Tiles from it, and Unreal streams those |

A format the app cannot load is skipped, and the next one in the list loads instead. The log
names the format it skipped and why.

### Formats that need an optional plugin

`pak` and `glb`/`gltf` load in every build. Two formats depend on a plugin that your project
enables, and the support for each is compiled in when the plugin is built:

| Format | Loads when |
|---|---|
| `3dtiles` | Your `.uproject` enabled Cesium for Unreal when the plugin was built, and Cesium is enabled when the app starts |
| `laz`, `las` | Your `.uproject` enabled the LiDAR Point Cloud plugin (`LidarPointCloud`) when the plugin was built |

After you enable or disable one of these plugins, rebuild. A build without the support treats the
format like any other format it cannot load. When an asset has no other rendition the build can
load, the log says that the asset has a rendition in that format `but this build cannot load that
format`, no model loads for the twin, and only its marker shows. Add a `pak` or `glb` rendition, or
enable the plugin and rebuild.

The plugin on Fab is built without both, so it never loads `3dtiles`, `laz` or `las`. See
[Limits of the Fab Build](limits.md#what-the-fab-build-leaves-out).

### Rendition priority

The default order is `pak`, `3dtiles`, `glb`, `gltf`, `laz`, `usd`, `usda`, `usdc`, `usdz`. An
organisation admin can save its own order in the web client (**Assets**, **Rendition Priority**,
client **Unreal**). A saved order is used as written: a format left out of it is never loaded,
even when a later plugin version adds it to the default. The dialog shows the default formats a
saved order leaves out, with a button to add them.

### When a new rendition is published

A twin swaps to a newly published rendition while the app runs, when that rendition comes
earlier in the priority list than the one it shows (for example a `pak` published for an asset
the twin draws from its `glb`). A new version of the rendition a twin shows replaces it too.
A surface switches to a newly published better format, but keeps the version it loaded of the
same format until the app restarts.

## Highlight and transparency

The highlight and transparency commands, and the Transparent, Wireframe and Highlight cascade
effects, act on the meshes of a twin's model.

| Format | Highlight | Transparency |
|---|---|---|
| `pak` with a mesh | Yes | Yes |
| `pak` with an actor (a Blueprint, an effect) | Depends on the actor | Only parts with material slots fade (a Niagara effect has none) |
| `3dtiles` | Yes, including tiles that stream in later | Yes, including tiles that stream in later. A tileset with no tiles loaded yet when the command arrives does not fade; send it again once the tiles show |
| `glb`, `gltf` (one mesh, a node hierarchy, an animated part) | Yes | Yes |
| `glb` with a skin | Yes | Yes |
| `laz`, `las` | Yes | Yes, with a dithered point material |
| `usd` (editor only) | Yes | Yes |
| Surface | No | No |

A surface is terrain, never a twin, so commands that target twins do not reach it.

## Related

- [Integration Guide](integration-guide.md)
- [3D Tiles Streaming](../guides/3d-tiles.md)
- [Terrain Surfaces](../guides/terrain-surfaces.md)
- [Cascade Rules](../guides/cascade-rules.md)
- [Georeferencing](georeferencing.md)
- [What the Plugin Adds to Your Project](project-additions.md)
