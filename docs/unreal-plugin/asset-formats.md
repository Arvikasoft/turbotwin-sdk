# Asset Formats in Unreal

Give an asset a `glb` rendition for a portable model or a cooked `pak` for a large model that needs Nanite. To stream a tileset or load a point cloud, first [check which plugins your build includes](#formats-that-need-an-optional-plugin).

A rendition is a version of an asset in a particular format. Unreal loads one rendition per twin or surface, taking the first supported format available in the [priority list](#rendition-priority).

## Formats

| Format | Loaded by | Your project needs | Limits |
|---|---|---|---|
| `pak` | Mounts the cooked pak (downloaded once, cached between sessions) | Nothing | Must be cooked for the app's engine version. Fastest, streams with Nanite. The format to ship heavy models in |
| `3dtiles` | Streams the tileset through Cesium for Unreal at the twin's placement | Cesium for Unreal | Tiles load as the camera moves, and only loaded tiles collide and can be clicked. Point and splat tiles never collide. The selection outline covers the tiles loaded when the twin was selected |
| `glb`, `gltf` | Imports the file at runtime | Nothing | No Nanite (a heavy model belongs in a `pak`). Files up to 512 MB. Over 300 mesh nodes, a model imports as one combined mesh. A skinned model draws in its bind pose: only rigid node animations play. A `gltf` must keep its buffers and textures next to the `.gltf` file, not in subfolders |
| `laz`, `las` | Decodes the point cloud at runtime | The LiDAR Point Cloud plugin | Files up to 2 GB. Every point stays in memory while the twin is shown. Not solid: a pawn walks through it |
| `usd`, `usda`, `usdc`, `usdz` | The Unreal USD runtime | USD Importer | Editor (Play In Editor) only. A packaged app skips USD; convert the model to a `pak`. See [Integration Guide](integration-guide.md#visual-model-setup) |
| `gsplat` | Not loaded | | The web viewer only. Build 3D Tiles from it, and Unreal streams those |

### Formats that need an optional plugin

Every build supports `pak`, `glb` and `gltf`. These other formats require a source build.

| Format | Loads when |
|---|---|
| `3dtiles` | Your `.uproject` enabled Cesium for Unreal when the plugin was built, and Cesium is enabled when the app starts |
| `laz`, `las` | Your `.uproject` enabled the LiDAR Point Cloud plugin (`LidarPointCloud`) when the plugin was built |

Rebuild TurboTwin whenever you enable or disable one of these plugins. The [Fab build](limits.md#what-the-fab-build-leaves-out) skips `3dtiles`, `laz` and `las`.

**If you see only a marker**, search the log for `but this build cannot load that format`. Enable the required plugin and rebuild, or add a supported rendition. Check that the format appears in your organization’s priority list.

### Rendition priority

The default order is `pak`, `3dtiles`, `glb`, `gltf`, `laz`, `usd`, `usda`, `usdc`, `usdz`. An organization admin can change it under **Assets > Rendition Priority > Unreal** in the web console.

A saved list replaces the defaults. If a new release adds a format, use the button in the dialog to add any missing defaults you want to support. Unreal skips formats absent from the saved list.

### When a new rendition is published

| Change | Twin | Surface |
|---|---|---|
| A higher-priority format becomes available, such as a `pak` for a `glb` asset | Switches while the app runs | Switches while the app runs |
| A new version of the active format arrives | Loads the new version | Keeps the current version until restart |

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
