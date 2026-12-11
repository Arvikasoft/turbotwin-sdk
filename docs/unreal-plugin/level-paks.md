# Level Paks

Ships one level of your Unreal project as its own `.pak`, separate from the
packaged app. The app (the **base build**) is packaged, signed and uploaded
once; each site's map is exported from the editor as a **level pak**,
published into the org that owns the project, and downloaded by the app on
demand after the user connects.

**Module:** `TurboTwinEditor` (export), `TurboTwin` (runtime download and mount)
**Commandlet:** `-run=TurboTwinPakExport -Map=<PackagePath>`
**Output:** `<ProjectDir>/TurboTwin/Paks/Levels/<MapStem>.pak` plus its `.mount` and `.asset.json` sidecars

## When to use it

- One app serves several sites (or projects) that differ only in their map:
  Cesium actors, lighting, placed actors, baked PCG vegetation, runtime
  virtual texture volumes. Code, plugins, UI and shared content are the same.
- You want a shared fix to cost one package run, and a change to one site's
  level to cost one export and one publish, not a package run per site.
- You want one installed app to serve users from several orgs, each landing in
  their own project's level.

Stay with a full packaged build per site if you have a single site, or if your
level is a World Partition map (not supported yet, see
[Limitations](#limitations)).

Your project needs no new folder layout and no map inside a plugin. A level is
a `.umap` wherever you keep it, and you keep packaging through
**File → Package Project**.

## How it fits together

```
File → Package Project        → base build (bootstrap map, shared content)   → signed, uploaded once
TurboTwin → Export level to pak → <MapStem>.pak (the map minus the base)      → published per org
Project startup map            → <MapStem>                                   → downloaded after connect
```

1. The base build opens an empty **bootstrap map**.
2. The user signs in and picks a project.
3. The plugin reads the project's startup map. If the map is not in the build,
   it looks up an asset named after the map in the org's asset module,
   downloads the level pak, mounts it and opens the map.

## One-time setup: packaging settings

Two lines in your packaging settings decide what the base cooks, plus one
default map. Nothing else changes in how you package.

**Edit → Project Settings → Project → Packaging** (stored in
`Config/DefaultGame.ini`):

1. **List of maps to include in a packaged build** (`MapsToCook`): leave it
   empty, or list the bootstrap map only. With no entry the cooker packages
   the default map and the always-cook folders, not every map. Never list a
   site map here.
2. **Additional Asset Directories to Cook** (`DirectoriesToAlwaysCook`): take
   every site-only folder **out**, and put the shared folders the site maps
   depend on **in**. Once the site maps are out of the base, shared content
   that only they reference is no longer pulled into the base by reference,
   so it has to be listed. Engine and plugin content needs no entry: what the
   base lacks rides in the level pak.

```ini
[/Script/UnrealEd.ProjectPackagingSettings]
+DirectoriesToAlwaysCook=(Path="/Game/Shared")
; no entry for /Game/SiteA or /Game/SiteB
```

**Edit → Project Settings → Project → Maps & Modes → Game Default Map**
(stored in `Config/DefaultEngine.ini`): the bootstrap map.

```ini
[/Script/EngineSettings.GameMapsSettings]
GameDefaultMap=/Game/Maps/Bootstrap.Bootstrap
```

The bootstrap map can be empty. The site map replaces it after connect. It is
part of the app and never a level pak, since level paks are downloaded only
after sign-in. For a globe behind the project selector, see
[With Cesium terrain](levels.md#with-cesium-terrain).

!!! warning "The base ships to every user of the app"
    When one app serves several orgs, everything in the base reaches every
    user of that app. A site folder left in **Additional Asset Directories to
    Cook**, or site content sitting in a shared folder, ships to every org.
    After each package run, check the base (see [Checking the base](#checking-the-base))
    for every site's folders, not just one.

    The export writes level paks to `<ProjectDir>/TurboTwin/Paks/Levels/`.
    If your packaging copies the `TurboTwin/Paks` folder into the build
    (**Additional Non-Asset Directories to Copy**), move exported level paks
    out of it before you package the base, or they ship to every org inside
    the app.

## Workflow

### 1. Package first

Run **File → Package Project → Windows** as usual. The export compares the
level against the staged build under `Saved/StagedBuilds/Windows`, the same
bytes you sign and upload. Package before you export, and export again after
every new package run.

To compare against a different build (an installed launcher version, a build
from CI), pass `-BaseBuild=<dir>` to the commandlet.

If you keep site content on its own branch, package the base from your main
branch and merge main into the site branch before you export. The export
matches shared content by content hash, so shared assets that drifted between
the two branches are dropped and logged (see [What the level pak excludes](#what-the-level-pak-excludes)).
A clean mismatch log is your check that the merge happened.

### 2. Export the level

From the editor, either:

- right-click a map in the **Content Browser** and choose **Export level to pak**, or
- press **Export new level...** above the Levels section of the TurboTwin
  Editor tab and pick the map, or use **Export level pak** in a row's Actions
  menu there (see [Managing levels](#managing-levels)).

The export runs as a background process with a progress notification in the
bottom-right corner. Close the map first: the map being exported must not be
the level open in the editor.

For scripts and CI, run the commandlet directly:

```powershell
& "C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" `
  "D:\MyProject\UnrealProject\MyProject.uproject" `
  -run=TurboTwinPakExport `
  -Map=/Game/Maps/SiteA `
  -stdout -unattended -nopause -nullrhi
```

Add `-BaseBuild="D:\Builds\MyProject\Windows"` to compare against a build other
than `Saved/StagedBuilds/Windows`.

**Every export cooks the map's full closure.** Each map cooks into its own
folder, `Saved/LevelPaks/<MapStem>/`, which the export clears first, so that
neither another site's content nor a previous run's leftovers can end up in
the pak. The cook covers the map's full dependency closure (engine content,
shared materials, shaders): about a minute for a site-sized closure, close to
a package run on a very large one.

### 3. Publish

The export writes `<MapStem>.pak`, `<MapStem>.mount` and
`<MapStem>.asset.json` to `<ProjectDir>/TurboTwin/Paks/Levels/`.

**From the editor.** When the export finishes, its notification shows a
**Publish** button: click it and the level goes to the asset module of the
org the editor is connected to. Later, right-click the map in the Content
Browser and choose **Publish level pak**; the entry appears once an export
of that map exists. Both use the launcher sign-in for the connected org.

**From a script.** The same upload through the TurboTwin launcher's
`package-on-demand` command. It uploads every pak in the folder it is given,
and the `Levels` folder holds every site's level, each belonging to its own
org, so copy the one level's three files into a folder of their own first:

```powershell
$Stem  = "SiteA"
$Stage = "D:\MyProject\UnrealProject\Intermediate\LevelPakPublish\$Stem"
New-Item -ItemType Directory -Force $Stage | Out-Null
Copy-Item "D:\MyProject\UnrealProject\TurboTwin\Paks\Levels\$Stem.*" $Stage
& "$env:USERPROFILE\Documents\TurboTwin\turbotwin-launcher.exe" `
  --profile you@example.com `
  package-on-demand --asset-module my-org-assets --path $Stage --scope turbotwin
```

- `--asset-module` is `<org>-assets` of the org that owns the project.
- `--profile` picks the launcher sign-in to use. Without it the launcher uses
  the profile you signed in with last, which may belong to another org.
- `--scope turbotwin` makes the level an org-wide asset.
- The launcher path is the default install location; use your own if you set
  **Launcher Exe Path** in the TurboTwin import settings.

The asset is matched by name, the map stem, so a republish updates the same
asset. A republish with unchanged bytes is skipped, so publishing again is
cheap. The published asset is tagged `level` and its description is the
map's package path, so it is easy to tell from a model pak in any asset
list, and the app only ever opens assets that carry that tag.

Level paks are data. Unlike the app build, they do not need code signing.

### 4. Set the project's startup map

Each project names its level in its startup map. The stored value is the
map's long package path, such as `/Game/Maps/SiteA`.

In the editor, stay where you exported and published: in the **Levels**
section of the TurboTwin Editor tab (**Assets** tab), open the level's
**Actions** menu and choose **Set as startup map**. It applies to the project
the editor is connected to (see [Managing levels](#managing-levels)).

Outside the editor, use the **Startup map** field on the webclient's project settings page
(**Unreal Client** tab), which suggests the org's published levels. Type a
level name (`SiteA`) and the field resolves it to the published level's map
path, which is what gets stored; or type the map path itself, which also works
for a level not published yet. You can also call the core module's
`set_startup_map` reducer, for example from the Python SDK:

```python
import turbotwin

conn = turbotwin.connect(org="my-org", project="site-a", server="https://your-instance.turbotwin.cloud")
conn.reducers.set_startup_map(map_path="/Game/Maps/SiteA")
```

or through the MCP server's reducer tools. The reducer stores what it is
given, so pass the map path there. A bare level name stored anyway, for
example one typed before the level was published, still works: the app
resolves it to the published level's map and opens it once that level exists.
The startup map also travels with a project export and import (`startupMap`).
Pass an empty string to clear it; the app then stays on its own default map.

## Managing levels

**In the editor.** The **TurboTwin Editor** tab's **Assets** tab has a
collapsible **Levels** section under the asset list. It lists the org's
published levels together with local exports not published yet, and reads the
connected project's startup map. Sign in on the **Auth** tab first.
Level paks no longer appear in the asset list above; the Levels section is
their only place.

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

- **Download on demand.** After connect, if the project's startup map is not
  in the build, the plugin finds the level pak by the map stem in the org's
  asset module, downloads it once into the local download cache, verifies it,
  mounts it and opens the map. Later launches mount from the cache. Download
  progress is available through the same per-asset download progress your app
  already shows for model downloads.
- **Local drop-in.** For offline use and testing, a level pak copied into
  `<ProjectDir>/TurboTwin/Paks/Levels/` of the installed app is mounted before
  the lookup, and no download happens.
- **Version checks.** The pak records the engine version and a fingerprint
  of the base build it was exported against: a hash over the base's own pak
  chunks, so nothing has to be typed or bumped. The app hashes its own pak
  chunks the first time it needs the value and remembers the result, so
  later launches pay nothing. If the fingerprints differ, the level was
  exported against a different base: the plugin logs a warning naming both
  values and still opens the map. Re-export and publish the level to clear
  it. If the engine version (major.minor) differs, the plugin refuses the
  pak before downloading it, logs why, and the app stays on the bootstrap
  map.
- **Org isolation.** Level paks live in each org's asset module. A user of
  one org cannot resolve another org's level; the app stays on the bootstrap
  map.
- **Full builds keep working.** When the site map is packaged into the build,
  the plugin opens it directly and never consults the asset module. Projects
  without a startup map are unaffected.

The download path only runs in a packaged build. In the editor and in PIE the
map is loose under `Content`, so it opens directly.

### Load order

For a project with a startup map, the plugin loads the level first, then the
ground surfaces, then the twin models:

1. **While the level pak downloads**, the bootstrap map stays idle: no twins
   are spawned there, no project surfaces are loaded and no twin models are
   requested, so the level pak has the connection to itself and nothing is
   built only to be destroyed by the map change.
2. **After the map opens**, the project surfaces load first. The twins are
   spawned into the level, and their models load through the visual load
   queue once the ground surfaces have settled, largest first.
3. **The load bar** shows the surfaces first, then the models, with byte
   progress for each download.

If the map cannot be opened (no level pak found, the download or mount
fails), the plugin logs why and releases the hold, so the twins, surfaces and
models load on the bootstrap map instead. Projects without a startup map load
exactly as before.

The console variable `tt.VisualLoadQueue 0` turns the queue off: models then
load as soon as their twins spawn, without waiting for the surfaces, and they
still load after the map change.

### What the user sees

While a session starts, the plugin shows a full-screen bootstrap menu over the
bootstrap map. Without a preset project it is the whole sign-in flow and the
project selector; an app launched with a project shows its connect panel first
and the menu takes over once it connects. While the menu is up, the widgets
registered with `UTurboTwinUIVisibilitySubsystem` (chat, player list and
similar HUD panels) are hidden.

- **Sign in.** A card with **Login** and **Quit** (the sign-in starts by
  itself on launch, so this shows after a cancel or a logout). While the
  browser sign-in runs, the card says so and offers **Cancel**. A failed
  sign-in or organization connect shows a warning card with the reason and
  **Try again**.
- **Project selector.** Each project with a location is a pin on the globe,
  clustered like twin markers. On the left: the selected project's name and
  description, **Enter**, **<** and **>** with a counter (for example
  `3 / 12`) to step west and east through the projects on the globe, and
  **All projects**, a list with a filter box that also holds the projects
  without a location (grouped "On the map" and "Not on the map"). The account corner shows who is signed in, the organization,
  **Log out** and **Quit**. The Left and Right keys and Enter work like the
  buttons, except while you type in the filter box. The arrows, a pin click,
  a spider leg and a list row all select a project; the Earth Orbit camera
  turns to it at the current distance and its pin is highlighted. Projects at
  the same site open as a spider once the camera arrives. The last project
  used on this machine is selected at launch. The pins appear a moment after
  the list, once the organization has read every project's location; until
  then the menu says "Finding project sites...". After 10 seconds without
  input the globe turns slowly and a zoomed-in camera eases back out; any
  key, mouse move, click or wheel stops it. If the project does not connect
  within 30 seconds, the selector comes back with "Connection timed out.
  Please try again."
- **The dive.** After **Enter** on a project with a location, the camera
  turns to look straight down on the site and then descends from where it is
  to about 2 km while the project loads. The descent starts very slowly; once
  the level download reports its speed, it runs a little slower than the
  download's estimate, so it rarely has to wait and changes speed seldom. If
  the download stalls, the camera holds its height and slowly circles the
  site. Once the level is ready, the camera brakes to a few hundred
  meters above the site at an angle, the screen fades to black with the menu
  still visible, the level opens and fades in at its own player start. If
  loading fails, the camera climbs back to orbit and the warning card shows;
  **Try again** from there opens the level without the dive. Once **Enter**
  is pressed there is no cancel. The timings, altitudes and the field-of-view
  kick are the **Globe Selector** settings in Project Settings > TurboTwin. A project without a location, or a
  host without the Earth Orbit camera, opens its level without the dive.
- **Project launch.** The project name, the launch steps (signed in,
  organization connected, loading project, site level) and a **Project data**
  card: the twins synced so far, the ground surface count (visible ground
  surfaces that can be rendered), and the site level's size and whether it is
  already on this machine. There are no buttons: the site opens by itself.
- **Level download.** While the level pak downloads, one progress bar shows
  percent, megabytes, rate and time left, above three rows for what follows:
  the level, the ground surfaces (after the level) and the twins and their
  assets (after the ground). The site opens by itself once the level is
  mounted.
- **Ground surfaces.** The menu stays up after the level opens (or right after
  the launch screen for a project without a startup map), because the site is
  not usable until its ground is in. The same progress bar now follows the
  ground surface download, and the Ground surfaces row counts the surfaces
  ready. The menu closes once the ground is settled, or after 60 seconds
  without any ground progress.
- **No level published.** When the org has no level named after the project's
  startup map, a warning card asks the user to contact a project admin and
  offers **Quit** only. The screen watches the org's assets and updates by
  itself: once a level is published, the card turns green and **Try again**
  downloads it and opens the site. A failed download or mount shows the same
  card with the reason and **Try again**.
- **In the level.** The menu is gone, the HUD returns and the load bar at the
  top takes over.
  Its status row lists the stages on the left, **Level**, **Surfaces** and
  **Twins**, each with a state icon: a green check when done, an orange ring
  while running, a grey ring while pending. The count on the right follows the
  running stage ("1/2 surfaces ready" while the ground loads, then
  "250/1200 twins ready"), next to the asset count. The bar fades out once
  everything is loaded.

Projects without a startup map see the project launch screen and the ground
surfaces screen, without the site level step and rows, and the load bar
without the Level stage.

The console variable `tt.BootstrapMenu 0` (also settable under
`[SystemSettings]` in `Config/DefaultEngine.ini`) turns the menu off, for apps
that draw their own loading screen. The load order and the load bar stay as
they are. Without the menu there is no sign-in or project selector UI either,
so such an app launches with a project or drives `UTurboTwinSubsystem`
(`BeginLogin`, `GetAvailableProjects`, `ConfirmProjectSelection`) itself.

### Republish after every base upload

A level pak is cooked against one base. After you package and upload a new
base, export and publish every level pak again. A level pak cooked against an
older base may load shared content whose dependencies have changed: usually
harmless, sometimes a load failure, always a version warning in the log.
Unchanged paks are skipped on republish, so republishing everything is cheap.

Model paks exported from the Assets tab record the base fingerprint too, when
a packaged base exists under `Saved/StagedBuilds/Windows`. On a mismatch the
plugin logs a warning naming the asset and both values and mounts the pak
anyway, since a model pak carries its own shaders. Exporting and publishing
the asset again clears it: an unchanged pak is not uploaded again, only its
recorded fingerprint is updated.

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

Channel pins and per-project pins on a platform app are managed by a platform
admin. By default every project on a channel moves to a new base together;
hold a project back with a per-project pin.

### Moving over from per-site apps

While the older per-site apps (full builds with the site map packaged) are
still published, they open their packaged map and ignore level paks. A site
change shipped only as a level pak does not reach their users. Until each old
app is retired, ship site changes both ways: publish the level pak **and**
rebuild that site's old app. Keep the overlap short, since users see both apps
in the launcher.

A branch that must still produce an old-style full build keeps its site map in
**List of maps to include in a packaged build** and its site folder in
**Additional Asset Directories to Cook**. Apply the setup above only where the
shared base is packaged.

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
| App stays on the bootstrap map and the log reports an engine version mismatch | The level pak was cooked with another engine version. Export and publish it again with the engine the app was built with. |
| Old dependencies still inside a level pak | Earlier cooks stay in the map's isolated folder. Delete `Saved/LevelPaks/<MapStem>/` and export again (the next export is a full cook). |
| Users of an old per-site app do not see a level change | Old apps open their packaged map and ignore level paks. Rebuild the old app too, or retire it. |

## See also

- [App Distribution Guide](../launcher/distribution-guide.md): uploading versions, channels, pins.
- [Integration Guide](integration-guide.md): plugin setup and the login flow.
