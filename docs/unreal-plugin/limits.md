# Limits of the Fab Build

This page lists what the plugin on Fab supports, what it leaves out, and what your project must
add itself. The install steps are in [Install the Plugin from Fab](install.md).

## Engine and platform

| | Supported |
|---|---|
| Unreal Engine | 5.8 only |
| Platform | Windows (Win64) only, in the editor and in a packaged app |
| Account | A TurboTwin account. The plugin signs in to your instance and connects only to an `https` or `wss` server under `turbotwin.cloud`, or to `localhost` |

Every module of the plugin lists Win64 as its only platform in the plugin descriptor.

## What the Fab build leaves out

Some features of the plugin are compiled in only when the plugin is built in a project that
enables another plugin. Fab builds the plugin on its own, so the Fab build has these features off:

| Feature | What it gives | Without it |
|---|---|---|
| Cesium georeferencing | The Cesium georeference, globe and terrain, and `3dtiles` renditions of your assets | The plugin places twins with Unreal's `GeoReferencingSystem` actor. A `3dtiles` rendition is skipped |
| Point clouds | `laz` and `las` renditions of your assets | Those renditions are skipped |

Enabling Cesium for Unreal or the LiDAR Point Cloud plugin in your own project does not turn these
features on in the Fab build. The choice is made when the plugin is compiled.

A skipped format is handled like any format the app cannot load: the next format in the rendition
priority list loads instead. When an asset has no other format, the twin shows only its marker, and
the log names the format. Give such an asset a `pak` or `glb` rendition. The formats, what each one
needs and its limits are in [Asset Formats](asset-formats.md). What a level needs for twins to land
in the right place is in [Georeferencing](georeferencing.md).

USD files load only in the editor (Play In Editor), never in a packaged app. This is the same in
every build of the plugin. See [Asset Formats](asset-formats.md).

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

- **The connection values.** The plugin has no built-in instance. Set your instance URL and the
  other connection values, or apply a connection profile from the web console. See
  [Install the Plugin from Fab](install.md#3-connect-the-project-to-your-instance).
- **The game mode, in a level of your own.** The plugin's two levels set `TurboTwinGameMode`
  themselves. Set it on your own level or for the project. See [First run](install.md#first-run).
- **A level with your site in it.** The plugin has a sign-in level and an empty world, so a project
  with no level shows its twins. Ground, buildings and lights are yours: copy the empty level into
  your project and build on it. See [The Plugin's Levels](levels.md).
- **The startup map.** When the project in the web console names a **Startup map** (under
  **Project Config > Unreal Client**, or set from the Levels section of the TurboTwin Editor tab),
  the app opens that level after it connects. In the editor,
  name a level that is in your project. When the level fails to open, the app opens the plugin's
  empty level and the log says why. With the field empty the app stays in the level you pressed
  **Play** in, or opens the empty level from the plugin's sign-in level. See
  [Which level the app opens](levels.md#which-level-the-app-opens).
- **Two packaging settings.** A packaged app has the plugin's levels only when your project cooks
  the plugin's content. See [A packaged app](levels.md#a-packaged-app).
- **Ground.** The Fab build has no Cesium terrain. Ground comes from the surfaces of your project
  in TurboTwin (see [Terrain & Surfaces](../guides/terrain-surfaces.md)) or from a landscape or
  mesh in your level. The plugin clamps twins only to ground that blocks its `TerrainTrace` channel, see
  [What the Plugin Adds to Your Project](project-additions.md#engineini-the-terraintrace-channel-and-the-turbotwinterrain-profile).

## Related

- [Install the Plugin from Fab](install.md)
- [The Plugin's Levels](levels.md)
- [Asset Formats](asset-formats.md)
- [Georeferencing](georeferencing.md)
- [What the Plugin Adds to Your Project](project-additions.md)
