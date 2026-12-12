# The Plugin's Levels

Open **Startup** to sign in and choose a project. Copy **BlankWorld** when you’re ready to build a site around its twins.

In the Content Browser, turn on **Show Plugin Content** and open **Plugins > TurboTwin Content > Maps**.

| Level | Package path | What it holds | What it is for |
|---|---|---|---|
| **Startup** | `/TurboTwin/Maps/Startup` | A player start | Sign-in and the project selector |
| **BlankWorld** | `/TurboTwin/Maps/BlankWorld` | A `GeoReferencingSystem` actor, a directional light, sky, fog, a post process volume and a player start | An empty world for the twins of a project that has no level of its own |

Both levels use `TurboTwinGameMode`. Neither includes terrain, a Cesium actor or your project content.

## See your twins with no level of your own

1. [Connect your Unreal project](install.md#3-connect-the-project-to-your-instance).
2. Open **Startup** and press **Play**.
3. Sign in and select a project.

If no startup map is set, you’ll see your twins in BlankWorld at their relative positions, without ground underneath.

## Which level the app opens

The **Game Default Map** opens before sign-in. The project’s **Startup map** determines what happens after connection. Set it in **Project Config > Unreal Client** in the web console or choose **Set as startup map** in the Unreal editor’s TurboTwin **Levels** section.

| The project's startup map | The level you pressed Play in | What the app does |
|---|---|---|
| Names a level the app can open | Any | Opens that level |
| Empty | The plugin's Startup level | Opens BlankWorld |
| Empty | A level of your own | Stays in your level |
| Names a level whose level pak is not published yet | Any | Stays, and shows a screen that waits for the level |
| Names a level that fails to open | Any | Opens BlankWorld, and the log says why |

If BlankWorld opens unexpectedly, search the log for `Startup map '<path>' will not open`. Check whether the app can reach the organization’s assets, mount the pak and find the named map.

In the editor, open maps under `/Game/` from your local project. The editor skips level paks at those paths.

**Disconnect** returns you to the project’s **Game Default Map** under **Project Settings > Maps & Modes**.

## Build your own level from BlankWorld

Plugin updates replace the bundled levels. Save a copy before making changes.

1. Open BlankWorld.
2. Choose **File > Save Current Level As** and save it under a project path such as `/Game/Maps/SiteA`.
3. Add ground, buildings and lights.
4. Press **Play** in the copy or [set it as the startup map](level-paks.md#4-set-the-projects-startup-map).

The copy keeps the game mode and `GeoReferencingSystem`. The plugin sets the origin from the project location each time a session starts.

### With Cesium terrain

For a [source build with Cesium](georeferencing.md#adding-cesium-to-your-level), add a `CesiumGeoreference` actor and your tilesets to the copy. Use your own Cesium ion token or tile endpoint. You can keep the existing `GeoReferencingSystem`. [Auto Detect](georeferencing.md#when-the-level-has-both) prefers Cesium.

| Where you need the globe | Level to copy | How to deliver it |
|---|---|---|
| Behind pins in the project selector | **Startup** | Package it as the **Game Default Map**. The selector opens before sign-in, so it can’t depend on a level pak |
| Around the twins after connection | **BlankWorld** | Include it in the app or publish a [level pak](level-paks.md) once per organization and set it as each project’s startup map. The plugin moves the origin for each project |

## What a level of your own needs

To start from an empty level, add a player start and choose `TurboTwinGameMode` in the level’s **World Settings** or the project defaults. Add [ground](limits.md#what-your-project-adds-itself) if needed. For placement while editing, add a [georeference](georeferencing.md). During play the plugin can create one using the project location.

## A packaged app

**Include the plugin’s content.** The cooker can omit BlankWorld if your project never references it. Add `/TurboTwin` under **Project Settings > Packaging > Additional Asset Directories to Cook** or add this to `Config/DefaultGame.ini`.

```ini
[/Script/UnrealEd.ProjectPackagingSettings]
+DirectoriesToAlwaysCook=(Path="/TurboTwin")
```

Without it, a packaged app that should open BlankWorld finds no such level and stays where it is.

**Start in the Startup level.** For an app with no entry level of its own, set
**Project Settings > Maps & Modes > Game Default Map** to the Startup level, or in
`Config/DefaultEngine.ini`:

```ini
[/Script/EngineSettings.GameMapsSettings]
GameDefaultMap=/TurboTwin/Maps/Startup.Startup
```

## Related

- [Install the Plugin from Fab](install.md)
- [Limits of the Fab Build](limits.md)
- [Level Paks](level-paks.md)
- [Georeferencing](georeferencing.md)
