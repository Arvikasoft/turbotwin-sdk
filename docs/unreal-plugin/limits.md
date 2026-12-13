# Limits of the Fab Build

The plugin is not on Fab yet: today you [install it from GitHub](install.md) and build it with your project, with every feature available. This page describes the prebuilt Fab build that is planned.

Use the Fab build for a Windows project that needs standard meshes and Unreal georeferencing. For Cesium terrain, 3D Tiles or LiDAR point clouds, [build the plugin from source](integration-guide.md#plugin-installation).

## Engine and platform

| | Supported |
|---|---|
| Unreal Engine | 5.8 only |
| Platform | Windows (Win64) only, in the editor and in a packaged app |
| Account | A TurboTwin account. The plugin signs in to your instance and connects only to an `https` or `wss` server under `turbotwin.cloud`, or to `localhost` |

## What the Fab build leaves out

The Fab build ships with two integrations disabled. Enabling either dependency in your own project only takes effect when you recompile TurboTwin with it.

| Feature | What it gives | Without it |
|---|---|---|
| Cesium georeferencing | The Cesium georeference, globe and terrain, and `3dtiles` renditions of your assets | The plugin places twins with Unreal's `GeoReferencingSystem` actor. A `3dtiles` rendition is skipped |
| Point clouds | `laz` and `las` renditions of your assets | Those renditions are skipped |

If the app skips a format, it tries the next supported rendition. **If you see a marker without a model**, check the log for the skipped format. Add a `pak` or `glb` rendition and check the [rendition priority](asset-formats.md#rendition-priority).

USD works in Play In Editor only. For a packaged app, supply another [supported format](asset-formats.md).

## Settings the plugin adds

The plugin adds these panels under **Project Settings > Plugins**:

| Panel | What it holds |
|---|---|
| **TurboTwin Project** | The connection: instance URL, server URL, organization, project, sign-in. Also the per-project class fallbacks |
| **TurboTwin** | App-wide behaviour: twin actor defaults, visual models, camera, materials, terrain, icon clustering |
| **TurboTwin Common** | The style of the plugin's widgets |
| **TurboTwin Rich Text** | The two style tables of the list widgets |
| **TurboTwin Import** | The editor's import, export and publish settings. Saved in `DefaultEditor.ini` |

The plugin also adds a trace channel, a collision profile, an Asset Manager entry and a set of
engine plugins to your project. [What the Plugin Adds to Your Project](project-additions.md) lists
them and says what can conflict with your own setup.

## What your project adds itself

1. **Apply a [connection profile](install.md#3-connect-the-project-to-your-instance)** from your web console. The plugin ships without a connection to any instance.
2. **Choose a level.** Start with [Startup and BlankWorld](levels.md) to check sign-in and placement. For your own level, [set the game mode](install.md#first-run) to `TurboTwinGameMode`.
3. **Add ground if needed.** Use [TurboTwin surfaces](../guides/terrain-surfaces.md), an Unreal landscape or a mesh. To clamp twins to the ground, make it block [`TerrainTrace`](project-additions.md#engineini-the-terraintrace-channel-and-the-turbotwinterrain-profile).
4. **Choose the [startup map](levels.md#which-level-the-app-opens).** In the web console, open **Project Config > Unreal Client**. In the editor, choose a map that exists in your project. If the project has no startup map, the plugin stays in your level or opens BlankWorld from Startup.
5. **Before packaging**, [include the plugin content and choose a default map](levels.md#a-packaged-app).

## Related

- [Install the Plugin](install.md)
- [The Plugin's Levels](levels.md)
- [Asset Formats](asset-formats.md)
- [Georeferencing](georeferencing.md)
- [What the Plugin Adds to Your Project](project-additions.md)
