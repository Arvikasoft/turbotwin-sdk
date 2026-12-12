# Level Paks

Package one Unreal app for multiple sites. Ship the shared code, UI and content once in a **base build**. Publish each site’s map separately as a **level pak** (`.pak`). When someone selects a project, the app downloads the corresponding map.

## When to use it

Use level paks when sites share the same app but differ in terrain, lighting, placed actors or baked vegetation. A site change then requires one map export and publish. A shared change requires a new base and new exports of all levels.

A single site may be simpler to ship as a full build. Use a full build for World Partition maps. Check the [limitations](#limitations) before starting.

## How it fits together

| Stage | What happens |
|---|---|
| Package | The base build contains an entry level called the **bootstrap map**, plus shared content |
| Export | `TurboTwinEditor` cooks the site’s `.umap` and removes content already in the base |
| Publish | The launcher uploads the level to the asset module of the organization that owns the site |
| Open | After sign-in, `TurboTwin` reads the project’s startup map, finds the corresponding level, mounts the pak and opens it |

## One-time setup: packaging settings

Under **Edit > Project Settings > Project > Packaging**, check two lists in `Config/DefaultGame.ini`.

1. **List of maps to include in a packaged build** (`MapsToCook`). Leave it empty or include only the bootstrap map. Keep site maps out.
2. **Additional Asset Directories to Cook** (`DirectoriesToAlwaysCook`). Remove all site-only folders. Include shared folders that site maps depend on, even if the bootstrap map doesn’t reference them. If you rely on the plugin’s bundled levels, [include them too](levels.md#a-packaged-app).

```ini
[/Script/UnrealEd.ProjectPackagingSettings]
+DirectoriesToAlwaysCook=(Path="/Game/Shared")
; no entry for /Game/SiteA or /Game/SiteB
```

Under **Project Settings > Maps & Modes > Game Default Map**, select the bootstrap map. Here’s the equivalent setting in `Config/DefaultEngine.ini`.

```ini
[/Script/EngineSettings.GameMapsSettings]
GameDefaultMap=/Game/Maps/Bootstrap.Bootstrap
```

The bootstrap map opens before sign-in, so it must ship inside the app. It can be empty or [show a globe](levels.md#with-cesium-terrain).

!!! warning "Everyone who installs the app receives the base build"
    Keep site content out of shared folders. [Inspect every base pak](#checking-the-base) after each package run for content from **all** sites.

    If **Additional Non-Asset Directories to Copy** includes `TurboTwin/Paks`, move exported levels out of `<ProjectDir>/TurboTwin/Paks/Levels/` before packaging. Otherwise the app can deliver one organization’s maps to another.

## Workflow

### 1. Package first

Package for Windows and [inspect the base](#checking-the-base). **Sign the staged Windows build before uploading it.** Export levels against that same build. Repeat the export after every new package run.

The exporter looks in `Saved/StagedBuilds/Windows`. To compare against an installed build or a CI artifact, pass `-BaseBuild=<dir>` to the commandlet.

If site content lives on another branch, merge the changes used for the base before exporting. A different content hash at the same shared path causes the exporter to [drop the site copy](#what-the-level-pak-excludes) and log a warning.

### 2. Export the level

**Close the map you’re exporting.** In the Content Browser, right-click the map and choose **Export level to pak**. You can also use **Export new level...** or the row’s **Actions > Export level pak** in the [Levels section](#managing-levels). Follow progress in the lower-right notification.

For scripts and CI, run the commandlet directly.

```powershell
& "C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" `
  "D:\MyProject\UnrealProject\MyProject.uproject" `
  -run=TurboTwinPakExport `
  -Map=/Game/Maps/SiteA `
  -stdout -unattended -nopause -nullrhi
```

Add `-BaseBuild="D:\Builds\MyProject\Windows"` to compare against a build other
than `Saved/StagedBuilds/Windows`.

Each export clears `Saved/LevelPaks/<MapStem>/` and cooks the map and all its dependencies in that folder. Large levels can take as long as a full package run.

### 3. Publish

Look in `<ProjectDir>/TurboTwin/Paks/Levels/` for `<MapStem>.pak`, `<MapStem>.mount` and `<MapStem>.asset.json`. Check the [map name](#naming-map-stems-must-be-unique-across-the-org) and destination organization before publishing.

**From the editor**, check the connected organization and launcher profile. Select **Publish** in the export notification, or right-click an exported map in the Content Browser and select **Publish level pak**.

**From a script**, stage one level’s three files in a new directory. The launcher uploads **every pak** in the directory you supply. Never point it at a folder that contains maps for other organizations.

```powershell
$ErrorActionPreference = 'Stop'
$Stem = "SiteA"
$Source = "D:\MyProject\UnrealProject\TurboTwin\Paks\Levels"
$Stage = New-Item -ItemType Directory -Path (Join-Path $env:TEMP ([guid]::NewGuid().ToString()))
foreach ($Suffix in '.pak', '.mount', '.asset.json') {
    Copy-Item -LiteralPath (Join-Path $Source "$Stem$Suffix") -Destination $Stage.FullName
}
& "$env:USERPROFILE\Documents\TurboTwin\turbotwin-launcher.exe" `
  --profile you@example.com `
  package-on-demand --asset-module my-org-assets --path $Stage.FullName --scope turbotwin
```

- `--asset-module` is `<org>-assets` of the org that owns the project.
- `--profile` picks the launcher sign-in to use. Without it the launcher uses
  the profile you signed in with last, which may belong to another org.
- `--scope turbotwin` makes the level an org-wide asset.
- The launcher path is the default install location; use your own if you set
  **Launcher Exe Path** in the TurboTwin import settings.

The asset’s name is the map filename without the extension. Republishing updates that asset and skips unchanged bytes. The app opens only assets tagged `level`. The asset description contains the map’s package path.

Level paks contain data and need no code signing. Sign the app build separately.

### 4. Set the project's startup map

Use the full package path, for example `/Game/Maps/SiteA`. You need project write access.

- **Editor**. Open **TurboTwin Editor > Assets > Levels**. Check the connected project, then choose **Actions > Set as startup map**.
- **Web console**. Under **Project Config > Unreal Client > Startup map**, choose a published level or enter a package path. The console resolves a published name such as `SiteA` to its path.
- **Python or MCP**. Call the Core reducer `set_startup_map` with the package path. Use the data server URL for your instance.

```python
import turbotwin

conn = turbotwin.connect(org="my-org", project="site-a", server="https://your-server.turbotwin.cloud")
conn.reducers.set_startup_map(map_path="/Game/Maps/SiteA")
```

An empty string clears the setting. The project export stores it as `startupMap`. If an older project stored a bare name, the app resolves the path once the corresponding level exists. Why every project of a site needs one: [Set Up a Project for the Unreal App](../guides/unreal-app-project-setup.md#why-the-startup-map-matters).

## Managing levels

Sign in on the **Auth** tab, then open **TurboTwin Editor > Assets > Levels**. This section lists published levels and local exports separately from other assets.

| Column | Meaning |
|---|---|
| Map | The map's package path, for example `/Game/Maps/SiteA` |
| Name | The map stem, which is the asset name |
| Version | The published pak's current version, or `local only` for an export not published yet |
| Size | The published pak's size (the local pak's size for a local-only row) |
| Base | The first 8 characters of the base build fingerprint the level was exported against |
| Status | `Exported + published`, `Published (not exported here)`, `Exported (not published)`, or `Map not in this project` for a level published from another project |
| Startup | A check mark on the connected project's startup map |

Each row's **Actions** menu has:

- **Export level pak**: cooks the map into `Levels/<MapStem>.pak`, as in
  [Export the level](#2-export-the-level). Needs the map in this project.
- **Publish level pak**: uploads the local export to the org, as in
  [Publish](#3-publish). Needs a local export.
- **Find in Content Browser**: selects the map asset. Needs the map in this project.
- **Set as startup map**: makes the connected project open this level.
  **Clear startup map** on the current one removes it.

A warning icon next to the name means the org holds another asset with the
same stem that is not a level. Publishing would attach the level pak to that
asset, so rename the map first (see [Naming](#naming-map-stems-must-be-unique-across-the-org)).

**In the webclient.** On the project's assets page, the **Levels** category
filter swaps the table for the same list: map, name, version, size, base
(full fingerprint on hover) and a **Startup map** chip, with the same stem
clash warning. Project writers get **Set as startup map** on each row and
**Clear** on the current one. Export and publish stay in the editor. Click a
row to open the asset's detail page.

Both places store the row's map path, a long package path such as
`/Game/Maps/SiteA`, and refuse a row whose map is not one, such as an object
path (`SiteA.SiteA`). A startup map stored earlier as a bare level name shows
as the startup map on the level with that name, and the app opens that level
once it is published.

## Naming: map stems must be unique across the org

The level pak's asset name is the map's file name without extension (its
**stem**): `/Game/Maps/SiteA` publishes as `SiteA`. Assets in an org are
matched by name across every category, so the stem must be **unique among all
asset names in the org**, models included.

- A level named like an existing model would attach to that model instead of
  becoming its own asset, and the app would not find the level.
- Two projects in one org each with a `Main.umap` collide the same way.

Give site maps distinctive names (`SiteA_Main`, not `Main`). The export warns
when the org already holds the stem under another category.

## What the level pak excludes

The pak holds what the cooker produced for the map, minus what the app already
has:

| Excluded | Why |
|----------|-----|
| Files the base ships with the same path **and** the same content hash | Already in the app. The level loads them from the base. |
| Files the base ships at the same path with a **different** hash | A site-side edit to shared content (or a shared asset recooked differently). Dropped and **logged by path**, see below. |
| Content of other on-demand paks (imported models) | Referenced softly and loaded from their own paks. Pulling them in would duplicate every model a site references. |

**Engine and plugin content.** A level pak uses the same layout as the
engine's own `pakchunk*.pak` files: its mount point is the engine root and
every entry keeps its full path, so `Engine/Content/...` and
`Plugins/<Plugin>/Content/...` files sit next to the project's own. Engine
material functions, engine materials or plugin assets that the site's
content uses and the base does not ship are simply included, filtered
against the base like everything else. No packaging setting is needed for
them.

### Editing shared content

A shared asset edited on the site side is **dropped from the level pak and
logged**, never silently shipped and never silently lost. The site sees the
base's version of that asset. If the edit is wanted, make it in the base
(package again, upload, republish the level paks), or move the asset out of
the shared folder into the site's own folder so it belongs to the level.

## At runtime

A packaged app opens a bundled map directly. Otherwise it checks `<ProjectDir>/TurboTwin/Paks/Levels/` for a local copy, then looks up the level in the signed-in organization’s asset module. It verifies and caches the download for later launches. In Play In Editor, use the local map in `Content`.

| Compatibility check | Result |
|---|---|
| Different base fingerprint | The app logs both fingerprints and tries to open the map. Re-export against the installed base |
| Different engine major or minor version | The app rejects the level before download. Use the same engine version as the app |
| No matching level in this organization | The app waits for publication. It cannot use a level from another organization |

The fingerprint is a hash of the base pak chunks. The app computes it when needed and caches the result.

### Load order

1. **Level.** During download the bootstrap map holds back project surfaces, twin spawning and model requests.
2. **Ground.** After the map opens, the app loads the project surfaces and spawns twins.
3. **Models.** The visual load queue waits for surfaces to settle, then loads the largest models first. Set `tt.VisualLoadQueue 0` to load models as twins spawn, still after the map change.

If a published map fails to open, the plugin logs the cause and tries [BlankWorld](levels.md#which-level-the-app-opens). If that fallback is unavailable, the app can remain in the current world.

### What the user sees

The full-screen menu hides HUD panels registered with `UTurboTwinUIVisibilitySubsystem`. A launch with a preset project starts with a connection panel and skips project selection.

| Screen | What to expect |
|---|---|
| Sign-in | Browser sign-in starts automatically. After cancellation or logout, choose **Login** or **Quit**. If connection fails, read the warning and select **Try again** |
| Project selector | Pick a pin on the globe or use **All projects** to search, including projects without locations. The last project used on this computer is preselected |
| Project launch | **Project data** shows synchronized twins, visible ground surfaces, level size and local availability |
| Level download | The bar shows progress, transfer rate and remaining time. Once the pak mounts, the map opens automatically |
| Ground surfaces | The menu stays open until the ground is ready or 60 seconds pass without progress |
| In the level | The HUD returns. The load bar tracks **Level**, **Surfaces** and **Twins** with a pending gray ring, active orange ring or completed green check. It fades when loading finishes |

Projects without a startup map skip the level stage.

**Choosing a site.** While the selector says “Finding project sites...”, the list can appear before the pins. Use the left and right arrows to move between sites, or choose a pin or list row. Overlapping sites separate as the camera approaches. The filter groups projects by whether they have a location. Use the account menu to confirm your organization, log out or quit. After ten idle seconds the globe turns slowly until you interact again.

**Entering the site.** Press **Enter** to start. You cannot cancel once you enter. With an Earth Orbit camera and a located project, the camera descends toward the site, slowing near 2 km and circling if the download stalls. It fades into the level at the player start. Adjust timing, altitude and field of view under **Project Settings > TurboTwin > Globe Selector**. Projects without a location or an Earth Orbit camera skip the descent.

**If loading stops.** A connection timeout returns to the selector after 30 seconds. If the level hasn’t been published, contact a project admin. The menu watches for publication and enables **Try again** when the level appears. If a download or mount fails and you see a warning, **Try again** retries without the descent.

**Custom interfaces.** Set `tt.BootstrapMenu 0` in the console or under `[SystemSettings]` in `Config/DefaultEngine.ini` to disable the menu. The load order and load bar stay in place. Supply a project at launch or drive sign-in and selection with `UTurboTwinSubsystem` through `BeginLogin`, `GetAvailableProjects` and `ConfirmProjectSelection`.

### Republish after every base upload

After a new base upload, export and publish **every level** against that base. Older paks can reference changed dependencies and fail to load. Unchanged bytes are skipped.

Model paks exported from **Assets** also record a fingerprint when a staged base exists. On a mismatch, the app logs the asset and both values and mounts the model with its own shaders. Re-export and publish to update the fingerprint.

## One app for several orgs

With the levels in paks, the base is site-free, so one app can serve every org
on your platform account:

- A platform admin creates the app as a **platform app**, visible to all
  users on the platform account (see
  [Org-Scoped vs Platform Apps](../launcher/distribution-guide.md#org-scoped-vs-platform-apps)).
- Its channel launch configuration sets **Project** to **None**, so no
  `-TurboTwinProject=` is passed and the app shows project selection at login.
- Level paks stay per org: publish each site's pak into the org that owns the
  project.

Platform admins manage channel pins. Organization admins can [pin their own projects](../launcher/distribution-guide.md#per-project-version-pins).

### Moving over from per-site apps

Older site-specific builds open their bundled maps and ignore level paks. Until you retire those apps, publish the new pak **and** rebuild the old app for each site change. Users can see both apps during the transition.

Keep the site map and site folder in the packaging settings for old builds. Apply the shared-base settings only to the new app.

## Checking the base

`UnrealPak -List` prints every file in a pak. The base can be split over
several `pakchunk*.pak` files (with **Generate Chunks** on, content lands in
`pakchunk1` and up too), so list every one of them:

```powershell
Get-ChildItem "D:\MyProject\UnrealProject\Saved\StagedBuilds\Windows\MyProject\Content\Paks\pakchunk*.pak" |
  ForEach-Object { & "C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealPak.exe" $_.FullName -List }
```

For a single pak, for example `pakchunk0` alone:

```powershell
& "C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealPak.exe" `
  "D:\MyProject\UnrealProject\Saved\StagedBuilds\Windows\MyProject\Content\Paks\pakchunk0-Windows.pak" `
  -List
```

Every site map and site folder must be absent from all of them, and the
shared content must be present. Run the same command on a level pak to see
what it carries.

## Limitations

- **Classic maps only.** World Partition maps are not supported. Streaming
  sublevels of a classic map are supported and ride in the level pak.
- **PCG** instances must be baked into the level. Generation at load is
  untested.
- **One export at a time.** The editor runs exports one after another.

## Troubleshooting

| Symptom | Likely cause |
|---------|--------------|
| Export fails: no staged build under `Saved/StagedBuilds/Windows` | Run **File → Package Project** first, or pass `-BaseBuild=<dir>`. |
| The level pak is much larger than the site content | The base was packaged before a packaging-settings change, or a shared folder is missing from **Additional Asset Directories to Cook**. Package the base again with the current settings, then export again. |
| Export fails with nothing left to pack, or the level pak is tiny | The site map is still in the base: **List of maps to include in a packaged build** names the site map, or the site folder is still in **Additional Asset Directories to Cook**. Fix the setting and package again. |
| Log lists shared files dropped because their content differs from the base | Shared content differs from the base: a site-side edit, or a site branch not merged with the branch the base was packaged from. Merge, or move the edit into the base. |
| Export warns the name already exists under another category | The map stem matches another asset in the org. Rename the map. |
| Export refuses to start: map is open | Open a different level in the editor, then export. |
| App stays on the bootstrap map | The project has no startup map, the level pak was published into a different org, or its name does not match the map stem. Check the log for the lookup line. |
| Warning about a base version mismatch | The level pak was cooked against another base. Export and publish it again against the current base. |
| Log reports an engine version mismatch | The level pak was cooked with another engine version. Export and publish it again with the engine the app was built with. |
| Old dependencies still inside a level pak | Earlier cooks stay in the map's isolated folder. Delete `Saved/LevelPaks/<MapStem>/` and export again (the next export is a full cook). |
| Users of an old per-site app do not see a level change | Old apps open their packaged map and ignore level paks. Rebuild the old app too, or retire it. |

## See also

- [App Distribution Guide](../launcher/distribution-guide.md): uploading versions, channels, pins.
- [Integration Guide](integration-guide.md): plugin setup and the login flow.
