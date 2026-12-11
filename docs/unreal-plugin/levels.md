# The Plugin's Levels

The plugin has two levels of its own, so a project with no level can show its twins. This page
says what they hold, which level the app opens, how to build your own level from them, and what a
packaged app needs.

Both are in the plugin's content, under **Plugins > TurboTwin Content > Maps** in the Content
Browser. Turn on **Show Plugin Content** in the Content Browser settings to see them.

| Level | Package path | What it holds | What it is for |
|---|---|---|---|
| **Startup** | `/TurboTwin/Maps/Startup` | A player start | Sign-in and the project selector |
| **BlankWorld** | `/TurboTwin/Maps/BlankWorld` | A `GeoReferencingSystem` actor, a directional light, sky, fog, a post process volume and a player start | An empty world for the twins of a project that has no level of its own |

Both set `TurboTwinGameMode` in their World Settings, so they need no Game Mode setting in your
project. Neither holds terrain, a Cesium actor or any content of a project.

## See your twins with no level of your own

1. Connect the project to your instance, as in
   [Install the Plugin from Fab](install.md#3-connect-the-project-to-your-instance).
2. Open the **Startup** level and press **Play**.
3. Sign in and pick a project.

The app then opens the level of that project (next section). For a project that names no level it
opens BlankWorld. The twins sit at their real positions relative to each other, on no ground.

## Which level the app opens

After the app has connected to a project, it decides by the project's **Startup map** (in the web
console, under **Project Config > Unreal Client**, or **Set as startup map** in the Levels section
of the TurboTwin Editor tab):

| The project's startup map | The level you pressed Play in | What the app does |
|---|---|---|
| Names a level the app can open | Any | Opens that level |
| Empty | The plugin's Startup level | Opens BlankWorld |
| Empty | A level of your own | Stays in your level |
| Names a level whose level pak is not published yet | Any | Stays, and shows a screen that waits for the level |
| Names a level that fails to open | Any | Opens BlankWorld, and the log says why |

A level fails to open when its level pak does not mount, when the pak holds no map of that name, or
when the app cannot reach the assets of the organization. The log line starts with
`Startup map '<path>' will not open` and ends with
`opening the plugin's empty level '/TurboTwin/Maps/BlankWorld' instead`.

In the editor, a startup map that is published as a level pak of project content (a path below
`/Game/`) is not mounted. Open that level from your project's own files, or expect BlankWorld.

**Disconnect** takes the app back to the **Game Default Map** of your project
(**Project Settings > Maps & Modes**). See [A packaged app](#a-packaged-app) for the value to set.

## Build your own level from BlankWorld

Never edit the plugin's levels: an update of the plugin replaces them. Make a copy.

1. Open BlankWorld.
2. **File > Save Current Level As**, into a folder of your project, such as `/Game/Maps/SiteA`.
3. Add your ground, buildings and lights to the copy.
4. Press **Play** in the copy, or name it as the project's startup map. See
   [Set the project's startup map](level-paks.md#4-set-the-projects-startup-map).

The copy keeps the `GeoReferencingSystem` actor and the Game Mode. The values saved in the actor do
not matter: the plugin sets its origin from the project's location each time a session starts. See
[Georeferencing](georeferencing.md).

### With Cesium terrain

The plugin's levels hold no Cesium actor, and the build on Fab has no Cesium support (see
[Limits of the Fab Build](limits.md)). In a build with Cesium for Unreal, add Cesium to your copy,
never to the plugin's level:

1. Copy BlankWorld into your project, as above.
2. Add a `CesiumGeoreference` actor and your tilesets to the copy, with your own Cesium ion token or
   tile endpoint. The steps are in
   [Adding Cesium to your level](georeferencing.md#adding-cesium-to-your-level).
3. Remove the `GeoReferencingSystem` actor from the copy, or keep it: with both in a level the
   Cesium georeference is used. See
   [When the level has both](georeferencing.md#when-the-level-has-both).

An app with Cesium wants a copy of **both** levels, and they reach the app in different ways:

| Copy of | Why | How it reaches the app |
|---|---|---|
| **Startup** | The plugin's Startup level holds no globe, so the project selector shows its pins on empty space. A copy with a Cesium georeference and a globe tileset gives the selector a visible globe, so the user sees where in the world each project is | Inside the app, as its **Game Default Map** (**Project Settings > Maps & Modes**). It is shown before sign-in, so it cannot be a level pak |
| **BlankWorld** | The world of every project that has no level of its own. The plugin moves the georeference to each project's location, so one copy serves all of them | In the app, or published once per organization as a [level pak](level-paks.md) and set as the startup map of each project |

## What a level of your own needs

A level made from nothing works too. It needs:

- **The Game Mode.** `TurboTwinGameMode`, in the World Settings of the level or for the project.
- **A player start.**
- **A georeference, or none.** A `GeoReferencingSystem` actor or a Cesium georeference. With
  neither, the plugin adds a `GeoReferencingSystem` while the game runs and sets it from the
  project's location.
- **Ground, when twins should stand on it.** See [Limits of the Fab Build](limits.md#what-your-project-adds-itself).

## A packaged app

Two settings of your project make the plugin's levels work in a packaged app.

**Cook the plugin's content.** The cooker packages only what a level it cooks refers to, and nothing
in your project refers to BlankWorld. Add the plugin's content under
**Project Settings > Packaging > Additional Asset Directories to Cook**, or in
`Config/DefaultGame.ini`:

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
