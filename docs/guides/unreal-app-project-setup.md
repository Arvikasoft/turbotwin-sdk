# Set Up a Project for the Unreal App

A project shows in the web 3D viewer as soon as it has a location. The Unreal desktop app needs a
few more settings before it opens the site the right way. Make them when you create the project,
the same way you set its location, and before anyone runs the project in the app.

All of them are on the project's settings page in the web console, **Project Config**. An
organization admin can change them.

## Checklist

| Step | Where | What to set | What goes wrong without it |
|---|---|---|---|
| 1. Project location | **Project Location** tab, **Project origin** | Coordinates, or the twin the project follows | Twins stand on one spot, or far from the ground |
| 2. Startup map | **Unreal Client** tab, **Startup map** | The level of the site, picked from the list | The app opens a level that was not built for this site. See [Why the startup map matters](#why-the-startup-map-matters) |
| 3. Scene yaw offset | **Unreal Client** tab, **Scene orientation** | Keep the default 90 for imported models. 0 only for Unreal actors modelled facing +X | Every twin faces the wrong way |
| 4. Model formats | **Assets** tab | A `pak` rendition for heavy models | Heavy `glb` models import at runtime, slowly and without Nanite |
| 5. Telemetry | **Projects → ⋮ → Deploy Modules** | Deploy Telemetry if the app shows live readings. A new project has only Core | The app connects, but it shows no live readings |
| 6. Start view (optional) | 3D viewer, **Saved views** | One saved view marked as the start view | The camera starts at the project location instead of a chosen view |

Then run the check in [Before you hand the project over](#before-you-hand-the-project-over).

## Why the startup map matters

The startup map is the Unreal level the app opens after it connects to the project. The level
holds the site's ground, lights and georeferencing, so the app can only place the twins of a
site well in a level made for it.

When the field is empty, the app does not pick a level for the project:

| The app started in | With an empty startup map |
|---|---|
| The TurboTwin plugin's own sign-in level | Opens the plugin's empty level, BlankWorld: twins at their real positions on no ground, no terrain |
| Its own entry level (most packaged apps) | Stays in that level, which may not be built for this site |

The second case is the one to watch. The app keeps running, so nothing looks broken at first.
Signs that the level does not fit the site:

- The first distance on screen reads about 6,360 km: the camera starts at the centre of the earth.
- The lower half of the screen is black.
- The view is tilted sideways once a camera flight or a guided tour takes over, and stays tilted.

The startup map is a setting of each project. A second project of the same site needs it too.

## Set the startup map

1. Open the project, then **Project Config > Unreal Client**.
2. Click the **Startup map** field. It lists the levels published to your organization.
3. Pick the level of the site. For a site with no level of its own, ask the team that builds your
   Unreal app which level to use.
4. Leave the field. The page confirms `Startup map set to <path>`.

You can also type a level's package path, such as `/Game/Maps/SiteA`, for a level that is not
published yet. The app then waits for that level. Other ways to set it (the Python SDK, the MCP
server, a project import) are in
[Set the project's startup map](../unreal-plugin/level-paks.md#4-set-the-projects-startup-map).

## Before you hand the project over

Open the project in the Unreal app once and check:

- The app opens the site's level, and the ground loads under the twins.
- The view is level from start to end, also during a guided tour.
- The twins face the right way and stand on the ground.

## Troubleshooting

| Symptom | Cause and fix |
|---|---|
| Tilted view, a first distance of about 6,360 km, or a black lower half | No startup map. Set one, then open the project in the app again |
| The app shows a screen that waits for a level | The startup map names a level that is not published yet. Publish the level, or pick a published one |
| Twins at their real places but with no ground | The app opened BlankWorld: the startup map is empty, or the level failed to open (the app log says why). See [Which level the app opens](../unreal-plugin/levels.md#which-level-the-app-opens) |
| Every twin on the same spot | No project location. See [Georeferencing in Unreal](../unreal-plugin/georeferencing.md) |
| Every twin turned 90 degrees | Wrong scene yaw offset. Use 90 for imported models |
