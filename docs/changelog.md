# Changelog

Use this page to check what changed before upgrading. An entry marked **(breaking)** may require a client update. During the 0.x series, a minor release can introduce breaking changes.

- **SDK releases** cover the TypeScript, Agent and Python SDKs, viewer-react, import-core, shared-org-auth, MCP server, Claude Code plugin and Unreal plugin. Check your registry for the version you need.
- **Platform updates** reach the web console, modules, viewer and launcher when your instance updates. An unreleased change may already be available there.

Development can run ahead of your installed SDK. In Claude Code, run `/tt-status` to check compatibility with each database.

The release history follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and [Semantic Versioning](https://semver.org/).

## [Unreleased]

## [0.16.0] - 2026-12-13

- **Unreal plugin** – Fixed the UE 5.8 build without Cesium and three startup errors in the model editor. [Build TwinLab](unreal-plugin/first-project.md) to try a Blueprint with the sample building.

- Billing now recognizes an enterprise admin organization whose name exactly matches its deployment ID. Previously, provisioning could finish without registering its billing account.

- [Sharing a project](authentication.md#sharing-a-project) now explains who can redeem a share link and how to keep service credentials out of public apps.

- **Projects** – Under **Manage people**, project and organization admins can now save a list of HTTPS sites for each publication key. This preview keeps projects private.

- **Launcher** – Download links and CI upload scripts now use your deployment’s configured download endpoint.

- **Website:** Open [TurboTwin Docs](https://www.turbotwin.cloud/docs/) from the home page and search the guides without signing in.
- **Docs, Unreal plugin:** [Install the Plugin](unreal-plugin/install.md) now installs from GitHub: the clone commands for the SDK repository and the `.uproject` entries. The plugin is not on Fab yet, and the page says so.
- **Claude Code plugin:** the SDK repository is public, so the plugin installs and updates with no GitHub login and no git credential.
- **Website:** Explore a plant’s cooling water network, compare its two stations, then inspect one pump in the twin graph.
- **viewer-react:** You can import the React viewer in Node.js for server-side rendering and tests without configuring a bundler to process Material UI icons.
- **Web console:** Dashboard cards now fit narrow panels. Updated type, clearer labels and higher contrast make tables and forms easier to read. Resetting site data requires a click and explains what the browser will clear.
- **Viewer, map:** the Visibility flyout of the 3D viewer and of the twin map is now the **Display** panel: one section per layer (Markers, Geospatial shapes, Relationships, and Ground grid in the 3D viewer), each with its icon, a one-line summary of what is on and its on/off switch, and settings that fold open under a chevron. Renamed: "Tag markers" is Markers, "Labels" is Name labels, "Hide markers behind" is Hidden behind, "Distance scale" is Fade distance, "Geospatial" is Geospatial shapes. A Reset in the header puts every section but Relationships back to its defaults. Stored settings are kept.
- **viewer-react:** `ViewerVisibilityPanel` takes `onReset` (shows Reset) and `openSections` / `onOpenSectionsChange` (fold state kept by the host); its other props are unchanged. New exports for a host building its own Display panel: `DisplayHeader`, `DisplaySection`, `DisplaySwitchRow`, `DisplayOption`, `markersSummary`, `geospatialSummary`, `relationshipsSummary`. `RelationshipFilter` no longer draws its own icon and "Relationships" title: it is the body of a Relationships `DisplaySection`.
- **SDK icons:** two content concepts for the Display panel's layers: `content.geospatialShape` (ShapeLine) for twins' geospatial shapes and `content.groundGrid` (Grid4x4) for the ground grid, in `@turbotwin/sdk/icons`, viewer-react's `ContentIcon` and the Unreal plugin's `TurboTwinIcons::Content`.
- **TypeScript SDK (breaking):** Check a module's connection before accessing its tables. The types now reflect skipped and unavailable connections. Optional modules use their generated types. `isFullyConnected()` checks only selected databases and returns false when none are selected.
- **Service containers and Agent SDK (breaking):** Include every built-in database you need in `connection.modules`. The SDK skips omitted targets. A local worker using `resolveServiceConfig` without a module map opens Core and Org. Agent configuration can omit `stdbTelemetryModule`.
- **MCP server:** Set `STDB_CORE_MODULE` to connect to a new project without Telemetry.
- **Python SDK:** Project and organization lookups both include the shared asset and memory database names.
- **Web console:** Open TurboTwin guides without signing in. Bookmarks to guides in the console now take you to the same page on the public site.
- **Turbot:** Ask for the docs in chat to get a link to the public site. Ask for a specific topic to go straight to the guide.
- **Turbot:** Ask for the [spreadsheet import guide](guides/import-studio.md) to get the link in chat. Ask to import a spreadsheet to open Import Studio.
- **SDKs and coding agents:** Open [the docs](https://www.turbotwin.cloud/docs/) from package guides, Claude Code or your MCP client.

## [0.15.0] - 2026-12-12

- **TypeScript SDK:** `@turbotwin/sdk` exports `OrgDbConnection` and `SimulatorDbConnection` from its root, and the bindings of each shipped module from `@turbotwin/sdk/generated/<module>`: its connection class, tables, reducers and procedures, and its named row, enum and argument types, for example `CommandType`. See [Install the SDK Packages](typescript/packages.md).
- **Web console:** When you sign in to the development environment, review the free development terms once per account and version. Production access is separate.
- **TypeScript SDK:** the platform bindings carry `dev_terms_status` and `accept_dev_terms`, the procedures behind that review, and the `DevTermsReceipt` type.
- **viewer-react:** `@turbotwin/viewer-react` is on npm, at the same version as `@turbotwin/sdk`, which it asks for as a peer. Its 3D viewer components need a page that your TurboTwin instance serves; its map components work in any app. See [Install the SDK Packages](typescript/packages.md).
- **Codex:** Install two optional skills in your project. Use `$turbotwin` to build and check a twin in the web console or `$turbotwin-app` to build an app with the SDK.
- **Web console:** Empty projects now guide you through your first model and twin. Import Studio links to the Riverside HQ sample, flags changes to map settings and lets you review a failed graph import without uploading the file again.
- **Docs:** Explore a sample building, follow a temperature reading from Core to Telemetry and find guides by task. Updated examples cover the web app, SDKs, coding agents and Unreal.
- **Docs:** Use a coding agent to create a twin or a TypeScript app. The guide covers account setup, graph checks and import into a new Free project.
- **Docs:** new guide [Set Up a Project for the Unreal App](guides/unreal-app-project-setup.md): the settings a project needs before it runs in the Unreal desktop app (location, startup map, scene yaw, model formats, start view), why an empty startup map can leave the view tilted, and a check before you hand the project over.
- **Telemetry module:** streaming replay for every primitive telemetry type. The new grant procedure `replayTelemetryValues` takes a stream type and authorizes a replay session on that type's table (booleans, integers, strings, dates and the rest, 19 types in all). `replayTelemetry` is unchanged and stays the shorthand for doubles.
- **Web console:** the Replay tab has a schema selector, so you can replay streams of any primitive type, not only doubles. Non-numeric values are drawn as step charts with the value in the tooltip.
- **Unreal plugin:** Flying to or orbiting a twin now approaches from the clear side nearest the camera, instead of circling round to the far side. The line-of-sight check no longer counts the twin's own meshes as an obstacle, and when something else does block the view, the camera tries the directions closest to its own approach first.
- **Unreal plugin:** a project with only Core deployed, as a new project is, now finishes connecting. The plugin opens and reconnects the Telemetry module only when the project has it, the session counts as connected without it, and the Blueprint node `HasTelemetryModule` on the connection manager tells whether a project connection has Telemetry.
- **Unreal plugin:** Moving twins follow the same rule as the 3D viewer. A twin is drawn between its real positions, a little behind live (1.25 times the stream's longest recent gap, 2.5 s to 15 s), instead of guessing ahead and springing after the guess. A vehicle that waits at a stop is drawn standing at the stop, without overshooting it and rolling back, and turns no longer swing wide.
- **Multiplayer module:** `quit_session(presenceId, sessionId)` ends your membership of a session: the session and its chat history leave your lists, and a private session needs a new invitation to come back. It refuses a Default session (the org lobby or a project room), a direct message, a managed session that is not closed, and the last owner of a session that is not closed (close it first). `leave_session_scope` now always takes you back to the org lobby when you leave the session you are in, and leaving a session you are not in no longer moves you.
- **MCP server, Agent SDK:** a new `quit_session` tool ends a session membership. `leave_session` says that you stay a member.
- **Docs:** The SDK README, guides, plugin skill and MCP instructions now say a new project has only its Core database, that Telemetry, Simulator and Connector come when an org admin deploys them, and that Org, Multiplayer, Asset and Memory belong to the organization. Prose says "Spacetime" instead of "SpacetimeDB".
- **MCP server:** the server instructions and tool descriptions say "Spacetime", and list the org-wide asset database.
- **Unreal plugin:** the backend name, the Spacetime entries of the backend and data-source pickers, the connection tooltips and the log lines say "Spacetime" instead of "SpacetimeDB" or "STDB". The enum values are unchanged.
- **Multiplayer module:** the procedures `find_or_create_managed_session` and `list_my_managed_sessions`. The first creates a session or returns the one the caller already made under an `external_key`, so a create is safe to retry. The second lists the caller's own sessions a page at a time for reconciliation. See [Multiplayer sessions from your module](guides/server-modules.md#multiplayer-sessions-from-your-module).

## [0.14.0] - 2026-12-10

### Added

- **Unreal plugin:** one theme for the viewport UI. `UTurboTwinThemeLibrary`
  (`GetTheme`, `SetTheme`, `ResetTheme`) holds it, and the HUD, its panels, the
  bug report, the player list and the connection status read it when they
  build. Set your theme once, before the HUD is created, instead of calling
  `SetTheme` on each widget; a widget given its own theme with `SetTheme` keeps
  it. The default colours are now the web console's (orange `#e07012`, panels
  `#161616`), and `FTurboTwinTheme` gains `SecondaryMain`, `TextMuted`,
  `BorderSubtle` and the status colours `StatusSuccess`, `StatusWarning`,
  `StatusError` and `StatusInfo`.
- **Agent SDK:** a `snap_to_ground` tool (`createSnapTools`,
  `SNAP_TOOL_DESCRIPTIONS`) asks the user's open 3D viewer to snap the
  geospatial shapes of up to 50 twins to the ground, then reads the heights
  back and reports only what changed.
- **viewer-react:** `ViewerPage` takes a `snapRequest` (`SnapRequest`): after
  the user confirms, it snaps every geo shape of those twins, asks one miss
  question for the batch and shows a summary.
- **Web console:** Turbot can snap many twins' lines and areas to the ground
  in the 3D viewer in one confirmed batch.
- **Web console:** the Layer defaults list no longer says "Web viewer only":
  Unreal clients show the same layers, except terrain layers.
- **Unreal plugin:** a 3D Tiles layer that a project turns on in the web
  console's Layers panel now shows in a running Unreal client, and follows the
  panel live (on, off, a changed URL). The level needs a Cesium georeference.
  Imagery, Google 3D Tiles and layers made from an asset are not shown yet.
- **Unreal plugin:** the imagery layer and a Google Photorealistic 3D Tiles
  layer that a project turns on in the Layers panel now show in a running
  Unreal client too, and so does a 3D Tiles layer made from an asset. Each
  layer's attribution text is on screen with the other map credits. Imagery
  needs a ground tileset in the level. Not yet: a layer's opacity, and the
  daily request cap of a Google layer (Unreal does not count its requests).
- **viewer-react:** when only some points of a shape have ground under them,
  **Snap to ground** asks whether to fill the rest from their snapped
  neighbours along the line, keep their height, or cancel, instead of
  refusing. Hosts get the same question from `useSnapMissDialog`, and the
  heights from `resolveSnapMisses`.
- **Web console:** Snap to ground on the Twin Map asks the same question for
  points outside the terrain layer.
- **Web console:** the People page now manages the organization too. An Org
  Admin changes a person's organization role, removes them from the
  organization, cancels an invitation to it, or invites someone to the
  organization alone, all in the page itself. The separate Organization tab is
  gone, and links to it open People.
- **TypeScript SDK:** the platform bindings carry the procedures behind the
  People page: `resolve_org_people` (an Org Admin or Org Viewer reads the
  organization's people) and `invite_org_member`, `set_org_member_role`,
  `remove_org_member` and `revoke_org_invitation` (an Org Admin changes them).
  Each takes the caller's own WorkOS sign-in and answers for the organization
  that sign-in names.
- **TypeScript SDK:** viewer protocol level 40: `sampleGround` asks the 3D
  viewer for the ground height under a list of points (terrain, surfaces,
  tiles and other twins), answered by `groundSampled`.
- **viewer-react:** a right-clicked line, area or point in the 3D viewer has
  **Snap to ground**: every vertex keeps its position and takes the height
  of the ground under it (one part of a multi-part property at a time).
  When any vertex has no ground under it, nothing changes.
- **Web console:** a right-clicked line, area or point on the Twin Map has
  **Snap to ground** too, with heights from the project's terrain layer. It
  is greyed out without a terrain layer, and on surveyed ground, where
  Snap to ground in 3D gives the true height.
- **Unreal plugin:** the plugin ships two levels of its own,
  `/TurboTwin/Maps/Startup` (sign-in) and `/TurboTwin/Maps/BlankWorld` (a
  georeferenced empty world), so a blank project needs no level of its own.
  A project that names no level opens BlankWorld from Startup, and a project
  level that cannot be opened falls back to BlankWorld with the reason in the
  log.
- **MCP server:** `read_guide` gives an agent the how-to text for a task: DTDL models,
  twins, telemetry and live data, history, import, 3D models, and an app or script on
  the SDKs. The texts are the skills of the Claude Code plugin, so Codex, Antigravity and
  each other agent get the same guidance. It only reads and needs no login, and the
  server's instructions name it.
- **Web console:** the telemetry stream list has checkboxes: select several
  streams (the header box selects every filtered stream) and delete them in
  one step. Deleting a REST API spec or endpoint now asks whether to delete
  the telemetry streams its mappings fed as well.
- **Web console:** a **Gauges** dashboard widget. It shows a dial or level
  bar for each numeric stream of the selected twin, shaded where its alert
  rules fire and outlined while one is firing, and a lamp for each on/off
  stream. The scale fits the alert thresholds and the last hour of values,
  and widens with new ones; min, max, unit and style can be set per gauge.
- **Claude plugin:** a new skill, `model-from-prompt`. Ask Claude Code for a
  simple 3D model from a description or a reference image (a tank, a pump, a
  platform, a building as plain volumes). Claude builds a GLB with the
  open-source Sculta tool, checks it, uploads it to your project, links it to
  a twin and places the twin. Guide: *Make a 3D Model from a Prompt in Claude
  Code*.
- **Unreal plugin:** a `PlayEffect` command's `Volume` parameter sets the
  volume of the effect's sound and how far it carries (1 plays it as made, 2
  is louder and heard twice as far, 0 is silent). By
  convention, `Scale` sets the size of the whole effect when the effect's
  Niagara system has a float user parameter of that name.
- **TypeScript SDK:** `Icons.action.tool` in `@turbotwin/sdk/icons`, the icon for
  starting an interactive tool (Material `Construction`).
- **Unreal plugin:** the default game mode lists the people in the current
  session below the connection strip (`UTurboTwinPlayerListWidget`), and a
  click on a twin opens its details panel with every property and telemetry
  value.

### Changed

- **Unreal plugin (breaking):** geospatial polygons draw as outlines, one line per ring with holes included, like the web viewer. The blocky filled overlay on the terrain is gone, and so are the `AGeoPolygonVisualActor` properties `MaskResolution` and `DecalProjectionDepth`. The alpha of the **Geo Default Color** setting no longer sets a polygon opacity.
- **Web console:** the Unreal connection profile (Project Config > Unreal Client) now carries `InstanceURL`, the address of the console it was downloaded from. A project that applies the profile reads its sign-in settings from that instance, so it keeps signing in when the instance changes them, and a project that moves to another instance no longer keeps the old address.
- **Viewer:** Moving twins in the 3D viewer move smoothly whether their position arrives every second or every several seconds. A vehicle that waits at a stop is drawn standing at the stop, not coasting past it and jumping back. A stream that reports every few seconds is drawn a few seconds further behind live (up to 15 s), so the twin moves between real positions instead of guessing ahead.
- **Viewer:** Distant twins no longer show a large camera-facing thumbnail when they shrink below a few pixels on screen. The thumbnail stays inside the twin's marker.
- **Multiplayer module:** a presence name that holds an email address (any name
  with an `@`) is stored as `User-` and the first 8 hex digits of the user's
  identity, from `register_presence` and `update_display_name`. Nameplates, chat
  and the History page show that label instead of the address. No client change
  is needed; to show a person's name, send the name.

- **Web console:** the Feedback menu lists your reports that are still open or in
  progress, plus a finished one once, when it changed since you last looked.
  Withdrawn reports no longer show there; the Feedback page keeps them all.

- **Docs:** Getting Access says what changes while access is by invitation:
  the development instance takes each update with no notice period, and a
  change that can break an app is marked "(breaking)" here. It asks you to
  turn on automatic updates of the Claude Code plugin. The changelog header
  says which SDK version works with your instance.
- **Docs:** the documentation links go to the documentation in the web app, which needs a TurboTwin account.
- **Claude Code plugin (skills):** the telemetry guide says that a twin gets its telemetry
  links from the Telemetry of its model, so a stream named `{twinId}_{telemetryName}` needs
  no link call. The app guide names `tt-token` for a script that runs as you.
- **viewer-react:** a line's right-click menu has one **Drive** row instead of
  "Drive from start" and "Drive from end"; its submenu picks **From start** or
  **From end**.
- **Web console:** the OpenAPI import wizard takes extra query parameters as JSON
  (for parameters the spec does not declare) and treats a spec's required
  parameters as a hint with a warning. When an endpoint's test call fails, the
  wizard stops there, creates no mappings or streams, and offers **Retry** after
  you fix the connection. The endpoint's **Test** button is now **Preview
  response**.
- **Web console:** selecting another twin keeps the twin panel (and the dashboard's Focused Twin) on the tab you were on, so two twins can be compared tab by tab. A link that names a tab still opens that tab.
- **Telemetry module:** REST polling no longer counts a mapping whose `[*]`
  array or event time is missing from the response as a failure; it warns only
  when a poll writes no values at all.
- **Web console:** importing an OpenAPI spec is now one step: it sets auth and
  query parameters from the spec, tests each endpoint, creates the mappings and
  telemetry streams, and can start polling.
- **Unreal plugin:** the default HUD no longer shows the admin menu (World,
  Models, Twins) and the log panel, and a selected twin no longer shows the
  move gizmo. Turn them back on with **Enable Admin UI** in the TurboTwin
  project settings (`bEnableAdminUI`).
- **Simulator module, core module (reducer docs):** the docs of
  `create_simulation_config` give an example config for each common pattern
  and say which patterns fit a number, an on/off or a text stream. The docs of
  `create_twin_telemetry_link` say that a new twin already has one link for
  each Telemetry of its model, to the stream `{twin_id}_{telemetry_name}`.
  `get_reducer_info` in the MCP server and the Agent SDK shows both texts.
- **MCP server:** `call_reducer` runs `deploy_project_with_options`, so an
  org admin's agent can add the Telemetry, Simulator or Connector database to
  a project it created. Before, the server refused that reducer, and a
  project made with `create_project` stayed with its Core database only. The
  Agent SDK still refuses it.
- **TypeScript SDK, Agent SDK, MCP server:** `get_reducer_info` shows the
  fields of a struct parameter, for example
  `{ entries: Vec<{ key: String, value: String }> }` in place of the name
  `LocalizableString`.
- **Web 3D viewer:** a project's "clamp twins to terrain" settings now apply
  in the web viewer too, so vehicles without altitude drive on the ground,
  and so do their trails. The settings moved from the Unreal Client tab to
  Project Location, in a new Twin heights group.
- **Unreal plugin (breaking):** `VisualModelLoadingMode` now defaults to `CookedPak`. A
  project that loads raw USD files from disk sets it to `RuntimeUSD`.
- **Telemetry module:** the endpoint test call shows a value for a path
  with `[*]` the same way polling writes it: the list of values found in each
  array element. Such a path no longer shows "not found" when the response
  has it.
- **Web console:** the endpoint test result offers to remove the mappings
  whose path is not in the response (streams and stored telemetry are kept),
  and warns when only some of the mapped paths are missing.
- **Unreal plugin:** the tool buttons of the scriptable tool palette show the
  `action.tool` icon of the TurboTwin icon set (hammer and wrench), so they
  also draw in a packaged build.
- **Org module (breaking):** a Server Module that receives membership updates gets
  members only. A person invited to a project by email reaches it when they
  first sign in and join the project, no longer while the invitation is
  pending. If your module needs invitees before that, add them through your
  own reducer. Cancelling an invitation still sends the removal for that
  address.
- **MCP server:** each tool states whether it only reads (`readOnlyHint`). An
  agent that reads the hint, such as Codex, runs a read tool with no approval
  question and asks before a tool that changes something.
- **MCP server:** the server works with agents other than Claude Code. A "no
  login" answer gives the login command for an agent with no plugin, and the
  server's instructions name tools, not only plugin commands. The setup page has
  the steps for Codex, Antigravity and other MCP clients.
- **Unreal plugin (breaking):** the plugin has no built-in sign-in client. It reads the
  sign-in client of your instance from your instance URL (the address of your
  TurboTwin web console): set **Instance URL** under **Project Settings >
  Plugins > TurboTwin Project**, or `-TurboTwinInstanceURL=` at launch. A
  project that sets `WorkOSClientId` (a connection profile does) or an app
  started from the launcher is not affected and makes no extra request. A
  project that set neither signed in through a built-in client before; it now
  shows `Cannot sign in:` until the instance URL is set. The message shown when
  a connection setting is missing now starts with `Cannot sign in:` and lists
  each setting that is not set.
- **SDK:** reducer and procedure descriptions say what a call does and who may
  call it. Calls that only the platform makes say so.
- **Launcher (breaking):** the launcher answers a web page only when the page is on the
  console that started the launcher, on a TurboTwin console, or on an origin
  that an admin of your organization registered (the **Launcher CORS
  Allowlist** dialog of the Launcher page). Before, it answered each page on a
  host under the instance domain. A page of your own on another host needs its
  origin registered.
- **SDK:** the SpacetimeDB client SDKs and module crates in the SDK state
  their Apache-2.0 licence and list the changes Arvika Software Services AB
  made. The TypeScript client SDK shipped the wrong licence text before.
- **Unreal plugin:** each Blueprint node and editor property of the plugin now
  has a category. A node or property that had none before moves from the
  default group to a named one (for example **Tools Framework**, **WorkOSAuth**
  or **TurboTwin|UI**) in the Blueprint palette and the Details panel. Names
  and behaviour are unchanged, so existing Blueprints keep working.
- **SDK:** `find_twins_in` with `asOf` reads at most 5000 twin positions. When
  the search area held that many or more at that time, the answer now says it
  used only 5000 of them and that the nearest twins and the count may be
  missing. Narrow the area for a full answer. Before, nothing said so.
- **Unreal plugin:** the plugin version is now the SDK version. The **Plugins**
  window of the Unreal Editor shows it (before: `1.0` for every release).
- **Unreal plugin (breaking):** the Report Bug form and its HUD button are no longer part
  of the plugin.
- **Bug-report module (breaking):** a report takes the reporter's email address from their
  sign-in. The `reporterEmail` argument of `submitBugReport` and the `email`
  argument of `updateUserProfile` are ignored, and an email address is not
  accepted as a person's name.
- **Web console:** on the Feedback page, a person without a name shows as
  `User-` and the first eight characters of their identity. Before, their email
  address was shown as the name.
- **Docs:** the install steps for the TypeScript packages and for the Python
  SDK are each on one page ([Install the SDK Packages](typescript/packages.md),
  [Python SDK](python/getting-started.md)). The TypeScript guides, the package
  READMEs, and the `build-app` skill and `AGENTS.md` template of the Claude Code
  plugin link there and no longer repeat the `package.json` lines.

### Removed

- **Unreal plugin (breaking):** the texture `T_Plus` and the material redirector `M_LocationLine`, which nothing in the plugin used. A project asset that still points at `M_LocationLine` must point at `M_LocationGhost` instead.
- **Unreal plugin:** the "Level" box of the World dialog. Its dropdown listed five
  placeholder names and did nothing.
- **Unreal plugin (breaking):** the textures `T_GradientHorizontal` and
  `T_GradientHorizontalSteep`, which nothing in the plugin used.
- **Unreal plugin (breaking):** the material `OrbitPivotMarker` and its texture
  `Spawn_Point_TurboTwin`, which nothing in the plugin loaded. The orbit pivot dot
  on screen is unchanged.
- **Unreal plugin (breaking):** the Blueprints `BP_TwinActor` and `BP_DTManager`, the
  interface `BI_ConnectionInterface` and the textures `T_Save` and `T_TripleDot`. Use the
  C++ classes `ATwinActor` and `ADigitalTwinManager` where a level or a Blueprint used the
  two actor Blueprints.
- **Unreal plugin (breaking):** 85 content assets that nothing in the plugin used: old
  icon textures (`T_*`) and brushes (`Brush_*`) from before the icon
  vocabulary, three style data tables, two materials and the five
  `Frozen_Lake_*` textures (14 MB). The location trail materials
  (`M_LocationLines`, `M_LocationGhost`) sample two engine textures now. A
  project asset that points at one of the removed `/TurboTwin/Textures` or
  `/TurboTwin/Brushes` assets must use its own copy.
- **Unreal plugin (breaking):** 17 Blueprint assets that nothing used: the Blueprint
  originals of classes that are C++ now (`BI_*` interfaces, `BPFL_ScriptableUtility`,
  `BP_WorkspaceDragDrop`, `SCommonModelContent`), and old editor utilities
  (`TurboLog`, `UWB_Orphanedtwins`, `EUW_ScriptableToolsList` with its two
  widgets, the actor action `UA_GetRelationships`, `BP_OverlayWidgetTool`).
- **Unreal plugin (breaking):** 16 more unused content assets: the Blueprint widgets
  `WBP_MainMenu`, `WBP_ButtonsPanel`, `WBP_Log` and `WBP_LogRuntime` (the C++
  widgets replaced them), `BPFL_StyleLibrary`, `SLogData`, two more `BI_*`
  interfaces, `BP_CableActor` with `MI_Cable`, and the five textures and one
  brush only those widgets used.
- **Unreal plugin (breaking):** the plugin ships no fonts of its own any more. The
  JSON viewer and the log list use the engine's `DroidSansMono` in place of
  Consolas, and the search text style uses the engine's Roboto. The 19 font
  assets under `/TurboTwin/Blueprints/UI/Fonts` are gone.
- **Unreal plugin (breaking):** the drop-in mod loader (`UModLoader` and
  `URuntimePluginLoader`). `ATurboTwinGameMode` no longer mounts paks or loads
  plugins from a `Mods/` folder or from `TurboTwin/Paks` next to the project
  folder at startup, and no longer rescans `/Game` on every `BeginPlay`. Ship
  model content as model paks, which twins mount when they spawn.
- **Unreal plugin (breaking):** unused Blueprint classes and nodes: the
  `SpacetimeDBIntegration` example actor (use the STDB connection manager),
  `LogSpawner`, `LogSpawnerEditor` and `TurboTwinFunctionLib` with their
  `AddMessageToLog`/`SpawnLog` nodes (the log handler adds log messages).
- **Unreal plugin (breaking):** the deprecated coordinate nodes `ConvertWGS84ToUnreal`,
  `ConvertECEFToUnreal`, `ConvertLongLatHeightToUnreal`,
  `ConvertUnrealToWGS84`, `GeoToUnrealLegacy`, `UnrealToGeoLegacy`,
  `CesiumGlobalToVector` and `VectorToCesiumGlobal`, the `GlobalCoordinate`
  struct and the `PolygonShape` actor. Use `GeoToUnreal`, `UnrealToGeo`,
  `ECEFToUnreal` and the `GeographicCoordinates` struct.
- **Unreal plugin (breaking):** unused types from the TurboTwinCommon module: the
  `SourceControlSubsystem` and `TurboTwinStyleConfig` classes, the
  `TurboTwinCommonSettings` settings page, the enums `HttpMethodType`,
  `FileTreeMoveType` and `DTDLTypeExtend`, and the structs `DTDLDifference(s)`,
  `PropConvertContainer`, `TwinPrimitiveProperties`, `TwinArrayProperty`,
  `TwinMapProperty` and `TwinComponentProperty`.
- **Unreal plugin (breaking):** the unused C++ interfaces `BITwinInterface`,
  `BIModelSearchInterface` and `BIConnectionInterface`, the `DiffType` enum and
  the `TwinPropertyPolling`, `OntologyUploadInfo`, `OntologyModelInfo` and
  `OntologyDirInfo` structs.
- **Unreal plugin (breaking):** the deprecated SpacetimeDB nodes `GetSTDBBaseModels`,
  `GetSTDBModelsByParentDtmi` and `CheckSTDBModelHasChildren`. Use the DTDL
  helper nodes `GetAllRootModels`, `GetModelDescendants` and
  `GetDirectParents`.
- **Unreal plugin (breaking):** the project settings `EarthOrbitRotationInterpSpeed`,
  `ActorOrbitRotationInterpSpeed` and `CookedMeshPackageSuffix` (nothing read
  them) and `bLazyTwinPakLoading` (twins always mount their own pak when they
  spawn; the startup mount of every pak is gone), the unused
  `UTurboTwinStyleSettings` data asset class, and the plugin's dependency on
  the engine's CableComponent plugin. Remove their lines from your
  `DefaultGame.ini`; leftover lines are ignored.
- **Unreal plugin (breaking):** the unused `EditModelContentParentProgrammaticWidget`,
  `EditModelContentParentWidget` and `SearchableModelListWidget` widget classes
  and their Blueprint nodes. Models are edited in `EditModelProgrammaticWidget`.
- **Unreal plugin (breaking):** old UI widget classes that nothing created, with their
  Blueprint nodes: the enum, map, array, property-type and model-item editor
  widgets, `TwinPropItemWidget`, `ItemGroupProgrammaticWidget`, `ButtonsPanelWidget`,
  `FriendTwinsWidget`, `FriendTwinItemWidget`, `TwinArrayItemWidget`,
  `ClusterIconWidget`, `SelectPointsWidget`, `AllConfigsWidget`,
  `ScriptableToolsListItemWidget`, `TooltipPreviewWidget`,
  `DialogBackgroundWidget`, `DiffViewer`, `LogCore`, `EditPropertyWidget` and
  `SyncContextMenuWidget`. The twin, model and log panels the plugin shows are
  unchanged.
- **Unreal plugin (breaking):** the Slate widget spawner: the `SpawnSlateWidget`,
  `CloseSlateWidget`, `CloseAllSlateWidgets` and `IsSlateWidgetOpen` nodes, the
  `SlateWidgetType` enum, the `SlateOverlayWidgetTool`, the
  `TT.SpawnMainMenu`, `TT.SpawnModels` and `TT.SpawnTwins` console commands,
  and the `ChangelistWidget`, `ComponentListWidget` and `TwinInfoWidget`
  panels only it opened.
- **Unreal plugin (breaking):** the old Slate gameplay UI and its `SpawnSlateGameplayUI`,
  `RemoveSlateGameplayUI` and `IsSlateGameplayUIVisible` nodes on the
  TurboTwin subsystem. The gameplay UI is `GameplayUIProgrammaticWidget`, which
  the plugin HUD creates.
- **Unreal plugin (breaking):** the Slate model editor and the `ShowNewModelEditor`,
  `ShowEditModelEditor` and `CloseModelEditor` nodes of
  `SlateWidgetHostManager`. Models are edited in `EditModelProgrammaticWidget`.
- **Unreal plugin (breaking):** the `ShowPanel`, `HidePanel`, `HideAllPanels` and
  `IsEditorContext` nodes, the `OnModelSaved` event and the `WidgetPanelType`
  and `WidgetHostContext` enums of `SlateWidgetHostManager`. Its one node left
  is `ShowNewTwinEditor`, which opens the twin manager's new twin dialog for a
  model dropped into the viewport.

### Fixed

- **viewer-react, 3D viewer:** a geospatial line with unevenly spaced points (any thinned or imported GIS line) no longer loops at its corners on the map and in the 3D viewer. The smoothing keeps each tangent no longer than the shorter segment at its vertex; evenly spaced points, such as a hand-drawn path, draw as before.
- **Unreal plugin:** a geospatial line with unevenly spaced points no longer loops at its corners either. Its spline gets the same tangents as the 3D viewer and the map; evenly spaced points draw as before.
- **Web console:** two Org Admins who remove or demote each other on the People page at the same moment no longer leave the organization without an Org Admin. While one change that takes an Org Admin away is running, a second one is refused with "Another change to an Org Admin of this organization is under way. Try again in a minute."
- **viewer-react:** Snap to ground's **Leave as they are** (formerly Keep
  their height) is no longer greyed out when a missed vertex has no height:
  such a vertex stays without one, so it is drawn on the ground. Before, a
  line leaving the terrain layer could only be filled, which lifted its
  outer stretch off the ground there.
- **Agent SDK:** `snap_to_ground` no longer chooses how to treat points with
  no ground under them; the user decides on screen unless they said so.

- **Unreal plugin:** a packaged app started without a renderer (`-nullrhi`) no
  longer crashes when a twin or a surface has a `glb` or `gltf` model. The
  import is skipped there and the twin keeps its placeholder box.
- **Unreal plugin:** a right-drag that starts on a twin's mesh turns the
  camera in the drone and first-person views and no longer opens the twin
  context menu when the button is let go. Inside a building every turn did
  neither. A right-click where the mouse stays put still opens the menu.
- **TypeScript SDK, Agent SDK, MCP server:** `call_reducer` names the
  parameter and the shape it expects when a struct value is not an object or
  lacks a list or struct field. Before, the call failed with "Cannot read
  properties of undefined (reading 'length')".
- **Unreal plugin (breaking):** dropping a model in the viewport while playing opens the
  new twin dialog of the Twins panel, with a move gizmo on the new twin.
  It could crash the app before. The **Show New Twin Editor** node takes only
  the model and the twin actor now, and **Open Edit Widget For Twin** no
  longer takes a location.
- **Turbot:** "Where is the documentation?" now gets the link to the docs
  site of your instance. Turbot looked for a control on the screen and found
  none.
- **Agent SDK:** `createSkillTools(dirs, site)` names the docs site address in
  the `read_skill` description, so an agent can give the link without a page
  read.
- **Docs in the web console:** `/docs` typed without its last slash showed a
  page without styles. It now opens `/docs/`.
- **Unreal plugin:** a twin with no location draws its line or area when the
  geospatial property is declared on a parent model (DTDL `extends`). Before,
  only a property on the twin's own model counted.
- **Unreal plugin:** a terrain surface that failed to load shows `failed` in the
  Layers panel. Before, the row kept showing `installing…`.
- **Unreal plugin:** when the server refuses a saved-view change (for example
  for a Reader), the Saved Views panel shows the reason. Before, the panel said
  the view was saved and the refusal was only in the log.
- **Unreal plugin:** after a quick switch from one project to another, project
  chat joins the chat room of the project you have open. Before, the answer for
  the project you had just left could arrive late and set its room, so a message
  typed in the new project could reach the members of the old one.
- **Unreal plugin:** the search highlight and the JSON text in the plugin's lists
  have their style again in a project that does not set it. The two style tables
  under **Project Settings > Plugins > TurboTwin Rich Text** now default to the
  plugin's own tables. Before, they were empty unless the project set them.
- **Claude plugin:** `/tt-my-user` shows your org role, your project roles and
  your identity again. It reads them through the MCP server. Before, it sent
  SQL queries that the server answers only for the owner of a database, so it
  failed. It no longer shows a platform role, which your login cannot read.
- **Org module:** cancelling an invitation by email (`cancel_invitation`) also
  removes the invited person's pending membership from the server modules that
  receive project membership. Before, it stayed there. When a member of the
  project has that address by then, their membership stays.
- **Webclient:** the organization console no longer stops loading when the
  server refuses the organization's views: two or more views that the
  organization's module does not have yet (a module update it has not
  applied), or every view of an organization with no Credits left. Each view
  now loads on its own, so only that view's data is missing. Without Credits, a
  member's project link waits with a notice that there are no Credits, instead
  of saying that the project is not in the organization. A view refused for no
  Credits is asked for again every minute, there and on every page that loads
  a view on its own, so its data comes back once there are Credits again.
- **Org module:** a membership update that reaches those server modules late no
  longer adds a person who was removed in the meantime, or removes a person who
  was added again.
- **Docs:** the [Org Module](typescript/org-module.md) page reads projects and
  project roles from the `my_projects` and `my_project_users` views, and lists
  every project for an Org Admin or Org Viewer with `admin_list_projects`. Its
  examples subscribed to the private `project` and `project_user` tables, which
  the module refuses. The direct-connection example subscribes in one batch:
  its chained `.subscribe()` calls threw a `TypeError` after the first one.
- **Docs:** an Org Viewer sees every project, its people and its assets, but
  opens a project's twins and telemetry only with a project role or when the
  project is public. [Concepts](concepts.md) and the Org Module page said read
  access to all projects.
- **Claude plugin:** the `twin-builder` agent sets property values with the
  `update_twin_property` tool. It named an `UpdateTwinProperty` reducer, which
  does not exist.

## [0.13.1] - 2026-12-03

### Changed

- **Unreal plugin:** the server URL, the organization and the project of the
  **TurboTwin Project** settings have no built-in default any more. A project
  with no connection profile applied shows `No connection profile is applied`
  when a sign-in or a connection starts, and does not open the browser. A
  project that sets these values in its ini, a profile or the launch arguments
  is not affected.
- **Unreal plugin:** the default twin class for static and for dynamic twins is
  `TTwinActor` (**Project Settings > Plugins > TurboTwin > Spawning**). Both
  were empty, so a new project spawned no twin until they were set. A project
  that left one empty on purpose, to spawn no twins of that kind, now clears
  the field in Project Settings.
- **Unreal plugin:** a level with no georeferencing actor gets one while the
  game runs, with its origin at the project's location. Before, every twin of
  such a level was placed on the world origin. A level with its own
  `GeoReferencingSystem` actor or a Cesium georeference is not changed.
- **Web console:** the Unreal connection profile (Project Config > Unreal
  Client) writes the server URL in double quotes. Without them Unreal read the
  `//` of the URL as a comment, kept `https:`, and the plugin refused the
  server. Download the profile again and apply it, or add the quotes to the
  file you have.
- **Asset module:** `register_file` refuses a `filename` that is not one plain
  file name (no `/`, `\`, `:` or control character, no trailing `.` or space,
  not a Windows device name such as `NUL`), a `relative_path` with a segment
  that is not such a name, and a `hash` that is not 64 lower-case hex
  characters (BLAKE3). The refusal is in the `error` field of the
  `asset_file_registered_event` row, and no file row is written.
- **Asset module:** `set_file_download_url` takes an `https://` URL only, and
  only for a file of a Draft version.
- **Launcher module:** `register_file` refuses a `relative_path` with a segment
  that is not a plain file name, and `register_chunk_metadata` refuses a chunk
  hash that is not 32 to 128 hex characters.
- **Uploads:** the web console, the MCP `upload_asset` tool, the Python
  `upload_asset` and the launcher refuse a file name that the asset module
  refuses before they send bytes.
- **TypeScript SDK, Agent SDK, MCP server:** a tool that needs the telemetry,
  simulator or connector database and has no connection to it no longer
  answers as if there were an outage. `get_recent_telemetry`,
  `list_telemetry_streams`, `watch_telemetry` and `call_reducer` now say that
  either the project has no such database (a new project has only its Core
  database, and an org admin deploys the others when they are needed) or its
  connection is down. Before, they answered `Telemetry connection not
  available.` or `Module "telemetry" is not connected`. A missing core, org or
  other connection still answers `Module "<name>" is not connected`.
- **Webclient:** a selected hexagon (Dynamic) or diamond (None) twin, and a
  selected model, shows its ring without the light halo. Around those shapes
  the halo showed as a wide light disc. A round twin keeps the halo.

- **Unreal plugin:** the Blueprints `GM_TurboTwinGameMode`,
  `BP_TestPlayerController` and `BP_TurboTwinHUD` are gone. What you do: a
  project or a map that names one of them uses the C++ class
  `TurboTwinGameMode`.
- **TypeScript SDK:** the bundled SpacetimeDB client is 2.17.0 (it was 2.16.0).
  A server URL that has a path keeps the path when the client connects. Before,
  the last part of a path with no `/` at its end was dropped.

### Added

- **Unreal plugin:** a point cloud (`laz`, `las`) fades with the transparency
  command and the Transparent cascade, in a build with LiDAR support. See
  [Asset Formats](unreal-plugin/asset-formats.md#highlight-and-transparency).
- **TypeScript SDK:** `isPlainFileName` and `PLAIN_FILE_NAME_RULE`, the file
  name rule of the asset module.
- **Python SDK:** `turbotwin.assets.is_plain_file_name`, the same rule.
- **TypeScript SDK:** `moduleNotConnected(module)`, the answer a tool gives
  when a module has no connection.

### Fixed

- **MCP server:** `query_table`, `search_tables` and `poll_table_changes` read
  the tables that grow with the twins again (`digital_twin`,
  `twin_relationship_instance` and others), and `get_table_info` counts their
  rows. In 0.13.0 a user who does not own the database got `HTTP 403: access
  denied: the caller's token does not carry claims for this database` instead.
  What you do: update the plugin.
- **Agent SDK, MCP server:** the locked `cross-spawn` is 7.1.2, which fixes
  GHSA-ghv9-86vm-4v8m (command injection on Windows when it starts a batch
  file).
- **Agent SDK, Turbot:** the locked `ws` is 8.23.0, which fixes
  GHSA-37g9-w4hg-h9qr (a peer that floods pings can use up the memory).
- **Agent SDK:** a per-project agent starts on a project that has only its Core
  database. `AgentRunner` opens the project's telemetry database only when the
  org's `module_deployment` lists it as Active for that project, and otherwise
  builds the agents with an empty telemetry name. Before, the start failed
  because the telemetry database did not exist. What you do: nothing. A
  telemetry database deployed later opens at the agent's next start.
- **Webclient:** in the Spring graph, a click on an empty spot inside a Group
  by box unselects the twin. Before, the twin kept its ring until a click on
  the canvas outside the boxes.

## [0.13.0] - 2026-11-30

### Added

- **Modules:** hosted web apps. The org module has the tables `web_app` and `web_app_domain` and the procedures `create_web_app`, `delete_web_app`, `get_web_app_deploy_token`, `add_web_app_domain`, `check_web_app_domain` and `remove_web_app_domain`. `invite_project_user_by_email_for_app(projectId, email, role, appName)` sends a new address's invitation email to one of the org's web apps instead of the console. The default org subscription of `ConnectionManager` leaves out `web_app` and `web_app_domain`. See [Hosted Web Apps](guides/hosted-web-apps.md).
- **TypeScript SDK:** the icon `webApps` in `@turbotwin/sdk/icons`, for the org's hosted web apps.
- **TypeScript SDK:** `viewTableNames(tables)` lists the views among the generated table refs of a module, and `isBudgetExceeded(error)` tells whether the server refused a view because the database has no credits left.
- **import-core:** a mapping warning can name its two sheets (`warnings[].sheets`), on a question whether two sheets list the same ids.

- **TypeScript SDK:** `telemetryTableNamesWithoutValues()`: the default telemetry subscription list without the value tables (`TELEMETRY_TABLE_NAMES`).
- **TypeScript SDK:** `deployedOptionalModules(orgConnections, projectId)`: a project's Active telemetry, simulator and connector databases, from the org module's `module_deployment` rows (moved from the Agent SDK, which uses it from here). `projectIdOfDatabase(orgConnections, databaseName)`: the project a `module_deployment` row lists a database under, for a client that knows the project by name only.
- **TypeScript SDK:** `onDemandTables(getConnection)` subscribes tables only while you read them: `ensure({ core: ['digital_twin'] })` makes one subscribe per table, shared by concurrent calls, and answers `ready`, `timeout` or `error` per table. New export `OnDemandSubscription` (moved from the Agent SDK), one subscription for a fixed query list: its `ensure()` answers the same states, and after an error it answers `error` for 5 minutes on the same connection without subscribing again. A `stdb*Tables` entry can be `{ table, where }`, which subscribes only the matching rows and again after a reconnect. New keys `stdbLauncherTables`, `stdbAssetTables` and `stdbBugReportTables` set those modules' lists. What you do: nothing; the defaults are unchanged. See [Choosing the subscribed tables](typescript/connection-manager.md#choosing-the-subscribed-tables).
- **TypeScript SDK:** the read plans of the twin tools, for a consumer that reads one-off: `readTelemetry`, `readStreamLinks`, `readTwinList`, `readTwinsMissing`, `readJournal`, `readUndoJournal`, `readSpatialCore`, `readTransforms`, `readPathNetwork` and `withCalls` (moved from the Agent SDK, which uses them from here), and `anyOf`. For the table tools: `needsExactFilter`, `queryTableOneOff`, `queryTableResult`, `tableSourceName`, `countTableOverHttp` and `CachedTables` (an optional last argument of the one-off table handlers: which tables to read from the cache). `ConnectionManager.isTableCached(module, table)` and `isView(module, table)`, `isSubscriptionExcluded(module, table)`, `subscriptionQuery`, `subscriptionTableName` and `OnDemandTables.active()`.

- **Modules:** `set_module_user_roles(users)` on every project database and `set_asset_scope_grants(grants)` on the assets database set many roles or scope grants in one call, in list order (a later entry for the same identity, or identity and scope, wins). Admin service only. The org module's hourly role sync uses them: one call per database instead of one per grant. What you do: nothing; the single reducers stay.
- **viewer-react:** `SELECTION_MARK` in `@turbotwin/viewer-react/map`: how a selected twin looks in every view (its own colour, a ring in that colour a small gap outside it, a light halo outside the ring), in screen pixels. `markerSelectionRing(opts)` (types `MarkerSelectionRingOpts`, `SelectionRingReach`) draws that ring around a marker you build with `markerInnerHtml`, and `relationshipLineStyle(edge, dark)` (type `RelationshipLineStyle`) gives a relationship line's colour and casing over a base layer. Each `TILE_LAYERS` entry has `dark`: true for Satellite's dark imagery. In `@turbotwin/viewer-react/map/leaflet`, `useBaseLayer()` returns the `TileLayerId` of the base layer a `TurboTwinMap` shows now, a pick in its switcher included (`tileLayerFor(id).dark` says whether it is dark imagery), and `BaseLayerProvider` gives it to the layers of a map of your own that is not a `TurboTwinMap`.

### Changed

- **Docs, Unreal plugin:** the [Integration Guide](unreal-plugin/integration-guide.md) now takes a new project to a first connection. New: a **First run** section (set the Game Mode, apply the connection profile, press Play, what you see), the compiler and C++ project as prerequisites, updating by release tag with a note on when an instance update needs a newer plugin, and troubleshooting rows for installing and building. Corrected: sign-in listens on `127.0.0.1` ports 4000 to 4010 (the guide said `localhost` 3001 to 3010), and the engine is 5.8 everywhere (the SDK README said 5.6+). Removed: the sign-in configuration table, which listed values the plugin sets itself.
- **Modules:** `set_asset_scope_grant` no longer rewrites a grant that already holds the role, so `granted_at` is when the role was last set, not when it was last pushed.
- **MCP server:** the tools no longer need the whole project in the local cache. They read the rows they need from the server, or subscribe a view while they read it (5 minutes after the last read it is released), and give the same answers. A view that does not load puts a note before the answer ("not loaded: ..."), never an empty answer. `get_connection_status` lists those subscriptions under `onDemand`. What you do: nothing.
- **MCP server:** a session subscribes almost nothing when it connects: your org's `module_deployment` table and your own `presence_state` row. Before, it subscribed every table and view of every database it opened, and the server sent each idle session every write to them. Every other read happens when a tool runs (see the entry above). `query_table` subscribes `edit_journal` and `alert_event`, and `get_recent_telemetry` the telemetry value tables, for 5 minutes after the last read, so the Claude Code plugin's 5 s refresh reads them locally (the first read is one-off). `list_tables` counts only the tables the session holds, so `/tt-status` and `/tt-explore` count twins, models and relationships with `get_table_info`. `get_connection_status` lists what each module subscribes at connect under `standing`. What you do: nothing. The first call that reads a view can take a few seconds.
- **TypeScript SDK, Agent SDK, MCP server:** in `list_tables`, a table whose rows are not loaded has `rowCount: null` and a `rowCountNote`, never 0.
- **MCP server:** `query_table` asks for an exact filter on an indexed field for `asset_metadata`, `import_run` and the asset chunk and node tables, as it already did for the property value tables, and never reads them whole. `search_tables` skips those tables and lists them in `skipped`, and `poll_table_changes` refuses them when they are not subscribed. The one-off table handlers apply this only when a `CachedTables` argument is passed; without one they read those tables as before.
- **TypeScript SDK, Agent SDK (breaking, small):** `RowCounter` takes the module of any connected database (`AllModuleName`), not only `'core' | 'telemetry'`. A counter you typed for those two only no longer type-checks: widen its first parameter and answer a refusal string for the others. `countOverHttp` already does.
- **TypeScript SDK, Agent SDK, MCP server:** `updateToken()` keeps every open connection and its subscriptions. It stores the new token for the next connection and reconnects at once only a module that is down. Before, each refresh closed and opened every connection again and sent every subscription again: an MCP server did that every few minutes, as often as its login token was refreshed. `onReconnect` no longer fires for an open module after `updateToken()`. What you do: nothing. To change to another user or org, use `switchModules()` or a new `ConnectionManager`, as before.
- **Webclient:** a selected twin keeps its model colour in every graph and gets a ring in that colour with a thin light halo outside it, as in Unreal and the 3D viewer, in place of the orange fill and red ring. The ring keeps its width on screen at any zoom. In the Graph Atlas the selected twin is drawn larger, and its lines turn orange going out and teal coming in.
- **Webclient:** a Graph Atlas lobe takes its base model's colour, the colour the legend and every other view give that model; in Containment, its container twin's model colour. Other models, Small containers and Not contained stay grey. Group by in the Spring layout colours its groups the same way.
- **Agent SDK:** an agent on `AgentRunner` no longer subscribes the telemetry value tables (`primitive_telemetry_*`, `complex_telemetry`, `twin_transform`) all the time. Each reading rewrites a row in those tables, so the old subscription sent every reading of every stream to an agent at rest. The agent now subscribes them before a tool call, waits for the rows, and ends that subscription 5 minutes after the last tool call. The tools read the same cache and give the same answers. After a refused subscribe the agent tries again at most every 5 minutes, or at once on a new connection. Alert rules, alert events and computed channels stay subscribed. What you do: an agent that reads `connections.telemetry.db` outside a tool call (a timer, a trigger) calls the new `ensureTelemetryValues()` first; an agent that must react to each reading sets `connection.moduleTables.telemetry` to every telemetry table it reads, the value tables included. No change with `moduleTables.telemetry` set, or with your own `ConnectionManager`. See "Telemetry values are subscribed on demand" in the Agent SDK guide.
- **viewer-react (breaking, small):** a relationship row shown only by its type (`shownTypes` in `relationshipEdges`) has no direction: `RelationshipEdge.direction` is optional, and such a row gets none where it got `'outgoing'`. A row that touches a shown twin keeps `'outgoing'` or `'incoming'`. `RelationshipLinesLayer` and `TwinMap` draw a line with no direction in its relationship's own colour where they drew it orange: the pale `relationshipColor` over Satellite, and over Street and Terrain a darker shade of the same hue on a thin white casing, which keeps it visible on light map tiles (`relationshipLineStyle`). Lines with a direction stay orange out and teal in. The layers read the base layer from the `TurboTwinMap` around them, and take Satellite without one. What you do: code that reads `edge.direction` handles `undefined`. A `relationshipColorOf` that returns `relationshipColor(e.name, e.direction)` gives the pale colour on every base layer: leave the prop out to get the map's shades. A map of your own wraps its layers in `BaseLayerProvider` with the layer it shows.
- **viewer-react:** a selected marker (`TwinMap`, `ClusteredMarkersLayer`, `makeMarkerIcon`, `MoversLayer`) keeps its own colours and gets a steady ring in its fill colour that follows its shape, with a thin light halo over Satellite, in place of the orange-red outline, glow and pulsing ring. Its heading nose, its name pill and its tooltip sit outside the ring; the hit area stays the marker. A valid pick target still pulses green. A marker's name pill hangs past the tip of its heading nose, selected or not. `makeMarkerIcon` takes `halo` for a marker you draw yourself. `markerInnerHtml` with `isSelected` draws the marker's own outline, with no selection colour and no glow: draw the ring with `markerSelectionRing`. A Static marker and a None marker without a thumbnail are drawn `border-box`: in a page without a global `box-sizing: border-box` rule they were larger than their icon by twice their border width, and off their position by that width.
- **Webclient:** on the map, a relationship line shown by the relationship type filter takes its relationship's colour (darker, with a white edge, on Street and Terrain) instead of orange. The lines of the twins whose relationships you show stay orange going out and teal coming in, as in the 3D viewer. A selected twin's marker keeps its model colour and gets a ring in that colour, as in the graphs.

### Fixed

- **TypeScript SDK, Agent SDK, MCP server:** `ConnectionManager` subscribes each view in a batch of its own, after the plain tables. Before, the views shared one batch with the plain tables, and a refused view (for example, a database with no credits left) failed the whole batch, so the client saw none of that module's tables. A view refused for no credits is reported in `getStatus().viewErrors` and not retried; a view refused for another reason is retried.
- **MCP server:** after a reconnect, the presence watcher moves to the new multiplayer connection, and in agent mode the heartbeat beats on it. Before, `get_player_context` and the camera tools lost your own presence until a restart, and an agent's heartbeat went to the closed connection.
- **MCP server:** `delete_asset` refuses an asset that a twin or model binding still points at, even before those tables are loaded. Before, it could delete it.
- **MCP server:** `import_apply` records every twin it created, so `import_undo_run` can undo them. Before, a twin not yet in the local cache was left out of the run. When the project models cannot be read, `import_apply` now applies nothing and says so.
- **Webclient:** a project with no Core database (never deployed, or its first deploy refused) shows "Core is not deployed for this project" on its pages, with a Deploy Core button for an org admin. Before, every page waited on a database that does not exist. When the project's last deploy failed, that card and the project's row in Admin → Projects show why.
- **Webclient:** a click on empty canvas in the Atlas, and a tap on empty canvas or on a group box in the Spring layout, now clears the selected twin, so Hubs, Connected and Everything have a way to unselect.
- **Webclient:** at the Atlas Lobes level a click on a lobe's arc shows its hubs, like a click on its name. Before, only the name was clickable.
- **Webclient:** Atlas lobe and group names no longer overlap. A name that does not fit along its own arc is shortened with an ellipsis, or left out when the arc is too short; a lobe's tooltip gives the whole name.
- **MCP server:** `switch_project`, and a session that starts on a saved project or `STDB_PROJECT`, open a project's telemetry, simulator and connector databases only when the project has them deployed, and `switch_project` lists only the databases it opened. A new project has its core database only. Before, the server named all four databases, retried the connection to the ones that do not exist for the rest of the session, and `switch_project` reported all four. Call `switch_project` again to open a module deployed since. A project the org module does not list in `module_deployment` (its databases published outside the org's deploy flow, say) opens its core database only. `get_project_config` names a project only once its databases are open.

## [0.12.0] - 2026-11-26

### Added

- **TypeScript SDK:** the npm package holds the bug-report bindings and the subpaths `@turbotwin/sdk/bug-report` (browser-only: `installSessionLog`, `buildSystemInfoText`, `setReportContext`, `setReportRedactor`, `redactReportText`, the screenshot and attachment helpers) and `@turbotwin/sdk/bug-report-args` (Node-safe argument builders). Your own app can file bug reports into the reporter's organization: see [Feedback and bug reports](guides/feedback-and-bug-reports.md#bug-reports-from-your-own-app-for-app-developers).

- **MCP server:** `attach_bug_report_image(report_id, file_path, image_index?)` attaches a local screenshot to a bug report you filed, through the bug-report module's image slots (up to 5 per report, PNG, JPEG, WebP or GIF, up to 15 MB). It checks the file's content and refuses anything that is not one of those image types, whatever the file is called, and the extension it uploads is the detected one. Without `image_index` it takes the first free slot.

- **viewer-react:** the Layers panel's **Add layer** catalog lists the layers that ship with the viewer (`SHIPPED_LAYERS`), for every host, with or without catalogue tables: Esri World Imagery, Terrarium global elevation, and the new **TurboTwin world terrain**, a coarse global 3D Tiles layer (Copernicus DEM GLO-90 with NASA Blue Marble imagery baked in) for a whole-world view. Nothing is added to a project by itself. The catalog is sorted by kind, then name. `CatalogEntry` gains the optional `coversGround` (the layer draws its own ground). The panel shows "Two ground layers are on" when more than one shown layer draws the ground, counting imagery, Google Photorealistic 3D Tiles and each `coversGround` layer (`twoGroundLayersOn`), and "Not in the catalog" on a layer whose platform or org catalog entry no longer exists (`notInCatalogue`).

- **Viewer protocol, viewer-react:** `setLayerVisibility` takes an optional `hiddenDefaults` (`DefaultSlotKind[]`, `'Imagery' | 'Terrain'`): the built-in default slots to hide in this viewer only, for a kind the project has no layer of. The `TwinViewerHost` handle's `setLayerVisibility(hidden, shown, hiddenDefaults?)` sends it, and the Layers panel's switches for the built-in Esri imagery and Terrarium elevation now toggle your own view instead of being locked. An older viewer ignores the field.

- **Telemetry module:** edit history and undo. Creating, renaming or deleting a stream, every computed-channel, alert-rule and alert-target change, and REST endpoint, response-mapping, credential and OpenAPI spec changes now write a row to the telemetry module's own `edit_journal` (kinds `StreamChanged`, `ChannelChanged`, `AlertRuleChanged`, `IntegrationChanged`; credential values are never recorded). The procedure `undo_edit(editId)` undoes one row, and redoes on an `Undo` row: it restores configuration only, never telemetry values, so a deleted stream comes back with its stream id and description and no value until its next sample, a deleted alert rule with its delivery targets, and a deleted REST endpoint with its mappings and the credentials it had (read from the module's own history, never from the journal). Credential and OpenAPI spec changes are not undoable, and an alert rule or REST endpoint creation cannot be undone while a later target, mapping or credential change on it stands. `import_dtdl_graph_from_json` writes one `BulkImport` row naming the streams it created. `prune_edit_journal` and `set_edit_provenance` work as in the core module. Telemetry values (`send_*`) are not journaled.
- **Core module:** `EditKind` gains `StreamChanged`, `ChannelChanged`, `AlertRuleChanged` and `IntegrationChanged` at the end (shared with the telemetry module); core never writes them.
- **SDK:** `undoJournalEdit(conn, edit, module)` takes the module that journaled the row (`'core'` by default, or `'telemetry'`, which calls the telemetry module's `undo_edit` procedure). A module without a journal rejects with `NO_HISTORY_YET` ("This module does not record history yet."). `mergeJournals` merges several modules' journals newest first, each row tagged with its `module`, and `editRowId` gives a row id that stays unique across modules. `undoRowRefusal` and `isUndoableKind` know the telemetry kinds.
- **Webclient:** History shows the telemetry module's edits next to the twin edits, newest first, with an icon naming each row's module, and undoes each through its own module. A project whose telemetry module does not record history yet shows twin edits only. Ctrl+Z and Shift+Ctrl+Z undo and redo your newest edit of either kind.
- **MCP server:** `list_edits` and `undo_edit` take an optional `module` (`core` by default, or `telemetry`) for the telemetry module's journal.
- **Simulator module:** edit history and undo. Creating, changing or deleting a simulation config, setting or removing a simulated unit, setting or clearing a unit's assignment, and setting a tuning knob now write a row to the simulator module's own `edit_journal` (kinds `SimConfigChanged`, `SimUnitChanged`, `SimTuningChanged`). The procedure `undo_edit(editId)` undoes one row, and redoes on an `Undo` row: it restores configuration only, so a deleted config, unit or assignment comes back with its original id, and a running simulation picks a restored config up on its next tick. A unit's creation cannot be undone while a later assignment of it stands. Run control (start, stop, pause, resume, `set_sim_control`), the heartbeat and the telemetry connection settings are not journaled. `prune_edit_journal` and `set_edit_provenance` work as in the core module.
- **Core and telemetry modules:** `EditKind` gains `SimConfigChanged`, `SimUnitChanged` and `SimTuningChanged` at the end (shared with the simulator module); neither module writes them.
- **SDK:** `JournalModule` gains `'simulator'`: `undoJournalEdit(conn, edit, 'simulator')` calls the simulator module's `undo_edit` procedure, and `isUndoableKind` knows the simulator kinds.
- **Webclient:** History shows the simulator module's edits next to the twin and telemetry edits, and Ctrl+Z and Shift+Ctrl+Z reach them too. A project whose simulator module does not record history yet shows the other edits only.
- **MCP server:** `list_edits` and `undo_edit` accept `module: 'simulator'`.
- **Telemetry and simulator modules:** `set_edit_group(open)` opens an edit group on the caller's connection, as in the core module: the configuration edits it journals while the group is open (streams, channels, alert rules and targets, REST endpoints and mappings; simulation configs, units, assignments and tuning) join one group, which `undo_edit_group(groupId)` undoes in one transaction. Credential, OpenAPI spec, bulk and maintenance edits stay single rows. `undo_edit` refuses a row of a group and names the group.
- **Agent SDK:** `withEditProvenance` declares the chat's provenance and opens the turn's edit group on every project module the resolver returns (core, and telemetry and the simulator when connected), and `undo_last_turn` undoes the last turn in each module it wrote. A part that a later edit blocks is reported as refused, and the rest of the turn is still undone. A module without the reducers keeps single rows and journals the agent's edits as direct.
- **Turbot:** "undo that" also takes back the stream, channel, alert and REST endpoint edits of the last turn, and Turbot reports each module's part.
- **Connector module:** edit history and undo. Creating, changing or deleting a connector config writes a `ConnectorChanged` row to the connector module's own `edit_journal`, and `set_connector_secrets` writes one that says the credentials were set or removed, never their value. `undo_edit(editId)` undoes a config edit, and redoes on an `Undo` row: a deleted config comes back with its original id and its credentials, and an update undo puts back the config and the credentials it had. Undoing a credential change on its own is refused (set the credentials again), a later credential change blocks undoing the config's creation, and a restore whose name another config took is refused. A call that changes nothing journals nothing. `prune_edit_journal`, `set_edit_provenance`, `set_edit_group` and `undo_edit_group` work as in the simulator module. Connector instance status, the inline secret migration and the post-restore fixup are not journaled.
- **Core, telemetry and simulator modules:** `EditKind` gains `ConnectorChanged` at the end (shared with the connector module); none of them writes it.
- **viewer-react:** `modelDisplayName(model)` in `@turbotwin/viewer-react/map` (type `ModelLabelSource`): the name a model shows under, its display name, else the last segment of its DTMI without the version (`'Room'` for `dtmi:com:example:Room;1`). Pass `{ dtmi }` for a model with no loaded row. The webclient and the viewer name every model with it.
- **SDK, webclient, MCP server, Agent SDK:** `JournalModule` gains `'connector'`. History and Ctrl+Z read the connector module's journal too, `list_edits` and `undo_edit` accept `module: 'connector'`, and an agent turn declares its provenance, opens its group and undoes its part in the connector module when the resolver returns a connector connection.
- **import-core:** `TransformCounts.unresolvedLinks` counts the links a mapping leaves out because their target twin is in neither the file nor the project, and `TransformCounts.unverifiedLinks` counts the links sent without a check because no `ValidationContext` was given. Both are optional fields, and each non-zero count is also one spec warning. `linkLossLines(counts)` returns the same sentences, to show next to a verdict.
- **MCP server:** `import_validate` returns a `verdict` next to `ok`: `valid`, `valid, but N links have no target twin and will not be created` (or: were not checked), or `invalid: the spec has errors`. The receipt of `import_apply` has a `linkWarning` when links were not created.
- **Core module:** saved views. The new table `saved_view` holds named camera views (eye and look-at points, notes, and an optional screenshot with the client that took it). `create_saved_view(name, notes, pose, thumbnailPath?, thumbnailClient?)`, `update_saved_view(viewId, name, notes)`, `set_saved_view_capture(viewId, pose?, thumbnailPath, thumbnailClient)` (given a `pose`, the view also moves to it) and `delete_saved_view(viewId)` manage them. `set_start_view(viewId?)` sets or clears the view the project opens at, stored in the new `project_config.start_view_id`. A screenshot path is `thumbnails/<file>` or `<owner>/thumbnails/<file>`, and its client is `web` or `unreal`. Writers only. Deleting the start view clears it. Each change shows in History as a project setting that cannot be undone.
- **Org module:** a project's card can show the screenshot of its start view. The `project` row and the `my_projects` and `service_projects` views gain `start_view_thumbnail`, which the new `set_project_start_view_thumbnail(projectId, path?)` sets or clears. The path must be under `thumbnails/` or `<owner>/thumbnails/`. A Writer or Admin of the project, or an OrgAdmin, may call it. The core module does not set it: the client that sets the start view sets this too.
- **TypeScript SDK:** the core module's `saved_view` table is not part of `ConnectionManager`'s default core subscription, since a core module that has not taken the update has no such table: subscribe to it yourself where you show saved views. `@turbotwin/sdk/icons` gains `Icons.content.savedView`.
- **Multiplayer module:** `set_scope_agent(scope, agentIdentity?)` seats one agent in a project's chat room (`scope` is `project:<id>`; the room is created if it does not exist yet). With an identity, every other agent participant is removed and that agent is added. With none, every agent participant is removed. People in the room are never touched, and a repeated call changes nothing. A registered service Writer or an org-listed session service may call it, and the agent must be a service the org registered as a Writer in the module. It answers the usual `{success, data}` envelope.
- **Agent SDK:** several `AgentRunner`s can share one process, one organization each. With `ownsProcess: false` a runner starts no health server, installs no signal or crash handlers, captures and ships no logs, never calls `process.exit`, and prefixes its log lines with `[org=<org>]`. When a newer instance of the agent takes over, it stops itself and calls `onYield(reason)`. `getHealthStatus()` is public so the host can combine its runners' health. A stopped runner does not start again: build a new one. `getAgentPresenceId(connections?)` and `getCallerToken` use the runner that owns the current turn, `disposeUserTokenManager(connections)` drops a runner's token relay, `Logger` takes an optional line prefix, and `configToRunnerConfig` and `serviceConfigToRunnerConfig` take an optional `env` in place of `process.env`.
- **TypeScript SDK:** `ServiceRuntime` takes `ownsProcess` (default `true`). With `false`, for one of several services in one process, it captures, ships and flushes no logs and installs no crash handlers, since the captured log buffer is shared by the whole process: only the heartbeat runs.
- **Agent SDK:** `createMultiplayerTools` takes `askerOnlyCommands` (`true`, or a function of the session id that says where it applies). Where it applies, the camera and selection tools (`look_at_twin`, `look_at_location`, `fly_and_look_at`, `orbit_twin`, `follow_twin`, `stop_camera`, `select_twins`, `clear_selection`) ignore a `targetPresenceId` from the model and always target the person asking. When that person has no connected viewer they refuse, and never send the command to the whole session. With `true` the tools' schemas also leave out `targetPresenceId`.
- **viewer-react:** `ViewerHostValue` takes `thumbnailForTwin(twinId, dtmi)`: the picture of one twin, its own asset's, else its model's. When the host gives it, `ViewerPage` uses it instead of `thumbnailForDtmi` for the viewer's twin markers and distant-twin billboards, so a twin bound to its own asset shows that asset.

### Changed

- **Docs:** the TypeScript packages install from a package registry, and the new page [Install the SDK Packages](typescript/packages.md) gives the steps: read access, the read-only token that each developer creates (never the GitHub CLI login), the `.npmrc` file, the version to pin, CI, and troubleshooting. The getting-started pages of the TypeScript SDK, the Agent SDK and the browser client start from the packages; a clone of the SDK repository is the "from source" path. The clone commands name the folder (`turbotwin-sdk`), so the paths after them are correct. The plugin installation page says what to do when the marketplace is not found.

- **TypeScript SDK, viewer-react, import-core (breaking):** the npm package names move into the `@turbotwin` scope. `turbotwin-sdk` is now `@turbotwin/sdk`, `turbotwin-viewer-react` is `@turbotwin/viewer-react` and `turbotwin-import-core` is `@turbotwin/import-core`. The subpath entries keep their names below the new package name (`@turbotwin/sdk/service`, `@turbotwin/sdk/icons`, `@turbotwin/viewer-react/map/leaflet`). In your app, change the dependency keys in `package.json`, each import specifier, and each bundler or `tsconfig` alias. The exports and the directories of the SDK repo do not change. Older entries below keep the names of their release.
- **SDK (breaking):** `undoLastTurn(parts, scope)` replaces `undoLastTurn(conn, { onlySessionId, aboveEditId })`. Pass one `TurnModulePart` per module (`module`, `conn`, and `aboveEditId`, the turn's watermark in that module's journal) and `{ onlySessionId }`; the old call becomes `undoLastTurn([{ module: 'core', conn, aboveEditId }], { onlySessionId })`. It undoes the module written last first and returns a `summary` with one part per module, `complete`, and the undone, not undoable and blocked edits, each with its `module`. `undoJournalEdit` sends a grouped telemetry or simulator row to that module's `undo_edit_group`.
- **Org module (breaking):** only an OrgAdmin changes or removes a ProjectAdmin's project assignment. `update_project_user_role` and `remove_user_from_project` refuse any other caller when the target row is a ProjectAdmin, the caller's own row included ("Only OrgAdmin can change or remove a ProjectAdmin"). Before, one ProjectAdmin could demote or remove another. `admin_list_project_assignments` now also answers a ProjectAdmin, with the rows of their own projects only. Its `data` gains `scope` (`org` for an OrgAdmin or OrgViewer, `projects` for a ProjectAdmin) and `invitations`, the live pending invitations in that scope.

- **Server:** with the next server update of your platform account, a server stop (a deploy, a leader change, a crash) no longer skips `client_disconnected`. The first start of a database after a stop runs it once for each connection that the stop closed, before any new connection, with the connection's identity and connection id, with no token (`ctx.sender_auth().jwt()` is `None`) and with the time of the start as `ctx.timestamp`. It can run a second time for the same connection. Before, the rows that a module writes at connect and deletes at disconnect stayed after every stop. Check now that your Server Module's `client_disconnected` reads no claims, runs no membership or role check, keys rows by connection id, accepts an unknown or repeated connection and returns no error. Connections open at the stop of the update itself get no call, and rows left by earlier stops stay: delete them as [Presence](guides/server-module-operations.md#presence) shows. See [Connections open at a stop](guides/server-module-operations.md#connections-open-at-a-stop).
- **Connector module:** an `update_connector_config` call that changes neither the config nor its credentials no longer bumps `updated_at`.
- **Agent SDK, Turbot:** the spotlight id `nav-people` replaces `nav-members` and `nav-access` (the organization's People page, `/org/people`, replaces the Members and Access pages), and `navigate_route` names `/org/people`.
- **Webclient:** saving a connector config is one call, with the password inline (the module moves it into its private secret table), so one undo takes back the save with its password.
- **Org module:** `create_project` schedules the new project's Core deploy in the same call, so every project an org admin creates gets its Core database. Before, the deploy was a second call to `deploy_project_with_options`, and a client that never made it left an Active project with no database. Telemetry, Simulator and Connector are still deployed later, with `deploy_project_with_options`. An org whose service token is not set refuses `create_project`, since it could not deploy the project.
- **Webclient:** the Create Project drawer creates the project with its Core database and has no module picker or "Deploy modules after creation" box any more. Add Telemetry, Simulator or Connector from Projects → ⋮ → Deploy Modules, or from the module's page in the project.
- **viewer-react:** `relationshipColor(name)` without a direction is paler: `hsl(hue, 30%, 74%)` instead of `hsl(hue, 80%, 60%)`, so a relationship line no longer looks like a twin of the same hue. The pale colour is meant for dark backgrounds. The hue of each name and the direction colours (orange out, teal in) are unchanged. A host that calls `relationshipColor(name)` without a direction, in its own graph or legend, gets the paler colour. Map lines do not change: `RelationshipLinesLayer` and `TwinMap` pass each edge's direction, so they stay orange and teal.
- **Webclient:** the 3D viewer draws each relationship type in the same colour as the graph, the Graph Atlas and the legend. Before, it hashed the name another way, so one relationship type could be blue in the graph and purple in 3D. The relationship graph in a twin's details now uses the same colours: lines between its neighbours were grey, and the twin's own lines followed the brand colours instead of the fixed orange and teal.
- **Webclient:** the Graph Atlas draws each twin in its model's colour, the same colour as in the twin graph, the map and the 3D viewer. Before, a twin took the colour of its lobe, so one twin could be amber in the graph and teal in the Atlas. The Atlas legend now lists the models with their colours and twin counts below the relationships, and "Colour by model family" now applies to the Atlas too. A selected twin is highlighted and ringed as in the twin graph.
- **Webclient:** Graph Atlas lobes are now grey frames, so a twin's model colour is the only colour on the ring. With Group by in the Spring layout, groups are grey frames as well, and the twins inside keep the only colours.
- **Webclient:** the relationship graph in a twin's details draws each twin in its model's colour, with the twin itself larger and ringed. A twin whose model is unknown is grey.
- **import-core:** without a `ValidationContext`, a link whose target twin is not in the file is counted in `counts.unverifiedLinks` and no longer in `counts.relationships`, and its row has status `warning`. The link is still sent: the server creates it when the target twin exists. A caller that passes a context sees no change here.
- **Viewer protocol, viewer-react:** the twin gizmo offers move and rotate only, in every author mode: `'full'` no longer adds scale handles. A scale drag there changed the asset's correction for every twin that uses the asset, with no undo. Scale an asset on its asset page or with the pin-pair alignment tool.

### Fixed

- **Docs, Unreal plugin:** the recommended install method of the [Integration Guide](unreal-plugin/integration-guide.md) no longer asks for a setup script that the SDK does not hold. It gives the git commands: the submodule, the sparse checkout of the two plugin folders, `AdditionalPluginDirectories`, what a new clone needs, and the update. Git LFS is listed as a prerequisite.
- **Org module:** `delete_project` refuses a project whose deploy is queued or running, with "A deploy of this project is still running. Try again in a minute." Before, a delete right after `create_project` could land before the Core database was published: the rows went, and the Core database was published moments later with no project pointing to it. A deploy stops counting as running two minutes after it started, so a lost publish callback does not keep a project from being deleted.
- **Org module:** `deploy_project_with_options` and `deploy_project` refuse Telemetry, Simulator and Connector while the project's Core is still deploying ("Core is still deploying for this project. Deploy the other modules when Core is Active."), as in the first minute after `create_project`. Before, the call was accepted and the deploy then failed, since the platform deploys those modules only under a Core it has registered. Wait until the project's Core `module_deployment` row is Active, then deploy the rest. A deploy of Core alone is never refused, and a Core row stuck in Deploying for more than two minutes no longer holds the others back, so a deploy that includes Core repairs it.
- **Webclient:** the Deploy Modules drawer offers no module while the project's Core is still deploying and says so, and a module added to a project whose Core failed deploys Core with it.
- **Turbot:** an Import Studio proposal maps columns onto the properties and relationships a model inherits from the models it extends. Before, Turbot saw only what each model defines itself, so a column for an inherited property stayed unmapped, and a sheet whose model defines little of its own could be left out. Turbot's answer to a height question and its check of a list the twins already hold read inherited properties too.
- **Turbot:** creates and changes simulations, simulated units and connector configs from chat, and "undo that" takes them back. Before, Turbot's per-user connection opened no simulator or connector database, so every such request was refused. Turbot opens them only for a project that has them deployed.
- **Agent SDK:** `ProjectConnectionPool` takes `simulatorTables` and `connectorTables`, like `telemetryTables`: a pool with a `coreTables` list opens the simulator or the connector with only those tables.
- **Turbot:** reads and changes a project that has only its Core database, as every new project does. Before, Turbot's per-user connection always named the project's telemetry database, the connect failed on the missing database, and every project tool answered "connecting to project ... as you failed". Turbot opens telemetry only for a project that has it deployed, and telemetry history of a project without it answers "This project has no active Telemetry deployment."
- **Agent SDK:** the resolver from `createProjectResolverWithReason` names a project's telemetry database only when the org module's `module_deployment` has an Active Telemetry row for it, as for the simulator and the connector, and `createCallerTemporalConfigResolver` refuses telemetry history of such a project without a mint. `ProjectConnectionPool.acquire` switches an entry when any module of the project changed, not only its core database: a module deployed since is opened, and a module the new project does not have is closed. Before, the last project's simulator or connector stayed connected after a move to a project without one.
- **TypeScript SDK:** `SdkConfig` gains `stdbSimulatorTables` and `stdbConnectorTables`, and every table override of an optional module (these two and `stdbOrgTables`) also holds when `switchModules` registers the module later. Before, a module registered by `switchModules` subscribed every table.
- **TypeScript SDK, MCP server, Agent SDK:** `edit_journal` is subscribed in a batch of its own on each project module, so a database that has not taken the module update with the edit journal loses only its edit history, never its other tables.
- **Webclient:** in the twin graph, a twin's tooltip, the label of a cluster of leaf twins in a large graph ("12 × Pump") and the graph search results name the twin's model by its DTMI when the model has no display name ("Pump" for `dtmi:com:example:Pump;1`), as the legends do. Before, they showed the twin's own id in its place. The Models tab names such a model without its version too ("Pump", not "Pump;1").
- **Webclient:** graph search finds twins by their model's name, as its placeholder says. Before, it matched only a twin's id and display name, and a twin hidden by the level or folded into a group showed no model in the results.
- **Webclient:** the graph in the commit timeline names models as the live graph does. A twin's tooltip shows its model, graph search finds a twin by its model's name, and a cluster of leaf twins in a large graph is labelled with that name ("12 × Pump"). On the Models tab a model shows its display name, else its name from the DTMI ("Pump"). Before, every model there showed its full DTMI, and a twin showed no model at all.
- **Webclient:** on a platform account with its own branding, the outline behind the Graph Atlas labels takes the account's background colour. Before, it kept the default near-black outline.
- **Webclient:** the legend of the Spring layout names and orders models as the Graph Atlas legend does. A model without a display name shows its name from the DTMI instead of its version ("1"), and models are listed by twin count, then name. The model filter in Graph settings names models the same way.
- **Webclient:** on a platform account with its own branding, chart tooltips and grids, dialog frames and titles, entity links, the alert timeline's status pills, the series of multi-series charts, the replay status colours, the map's geo overlays and editing handles, and the twin map's cluster bubbles take the account's colours. Before, they kept the default colours.
- **Webclient:** a model has one name on every page: its display name, else the last segment of its DTMI without the version ("Room" for `dtmi:com:example:Room;1`). Before, the cascade rule editor, the Models explorer's parent chips and the model details dialog's inheritance chain, component sources and "Inherited from" hints showed the version ("Room;1"), and the twins list, a twin's card and overview, the Models explorer's tables, the model details dialog's relationship and cascade rule lists, the map, asset links and an AI render's scene description showed the full DTMI of a model with no display name. The project charts now show display names, and the timeline diff no longer shows a DTMI without a version as its namespace. Model pickers still show the full DTMI under each name.
- **import-core, webclient, MCP server:** a dry run no longer reads as valid while parent or relationship links have no target twin. Before, those links were left out with a row warning only, and a reference value that makes no twin id (`###`) was dropped with no warning at all. Now the report counts them and carries a warning, the Import Studio dry-run chip reads "valid, but N links have no target twin and will not be created", and that warning stays in sight when other warnings fold into "+N more". `ok` stays true and the import is not blocked: the rows still import, without those links.
- **Agent SDK:** a write after `undo_last_turn` or `undo_edit` in the same turn opens a new edit group with its own watermark. Before, the write joined the group that had just been undone, so neither chat nor History could undo it, and the next `undo_last_turn` went back to the earlier turn.
- **Python SDK:** a token renewal stays in the organization you signed in to. Before, it could return a token for another of your organizations (the one your session switched to last), and every later call then answered 403. The renewal now names your organization, and a renewed token for any other organization is refused with a warning: the SDK keeps your saved token until it expires, and then asks you to run `turbotwin login` again.

## [0.11.0] - 2026-11-17

### Added

- **Multiplayer module:** `set_client_app(app)` names the app behind a connection (at most 40 characters; gone when the connection closes), and members of a project room read the names of its connections through the `my_scope_peer_apps` view. Player lists show them on the hover of a client icon. See [Concepts](concepts.md#sessions).
- **SDK:** `startPresenceHeartbeat` takes `reregister`, run when the server refuses a heartbeat for a connection it no longer knows. Pass `registerAgentPresence` with the identity the presence was registered with.
- **Core module:** `set_edit_group(open)` opens an edit group on the caller's connection: the edits it journals while the group is open (moves, rotations, creations, property, wiring, relationship and binding edits) join one group, which History shows as one row and `undo_edit_group` undoes in one transaction. Undo rows, twin deletions and project-wide edits stay single rows. The `edit_provenance` row gains an `edit_group` column.
- **Agent SDK:** a turn opens a new edit group at its first write (`withEditProvenance`), so `undo_last_turn` takes back the whole turn at once. On a core module without `set_edit_group` the turn's edits stay single rows, as before.
- **MCP server:** `delete_asset` deletes an asset through the asset module's `delete_asset` procedure, which an org admin, or a Writer of the project the asset belongs to, may call; anyone else gets its refusal, and so does an upload token, also one with a Writer grant. It refuses, and deletes nothing, while a twin or model of the connected project still points at the asset, and names them. Only that project's core module is checked, so an asset linked from another project is not seen. `upload_asset` says who can delete an asset.
- **Core module:** edit groups. One call that journals two or more rows now puts them in one group, `edit_journal.edit_group` = `g:<first edit_id>`: the new `update_twin_static_pose(twinId, latitude, longitude, elevation, yaw, pitch, roll)` (a move and a rotation in one transaction, for the 3D gizmo), and `update_twin_properties_from_json` (one row per property). The new procedure `undo_edit_group(groupId)` undoes a whole group in one transaction and returns the group of its `Undo` rows; redo is the same call on that group. `undo_edit` refuses a grouped row and names its group. A group the journal cap or prune has cut (its first edit is gone) is refused.
- **SDK:** `undoJournalEdit` undoes a row of an edit group through `undo_edit_group`, so the whole group goes at once. `undoBlocker` checks a group member by member, and the new `undoGroupRefusal` and `editGroupMembers` read a group out of the live journal. `UndoCapableConnection` gains `procedures.undoEditGroup`.
- **viewer-react:** the 3D gizmo saves a drag with `update_twin_static_pose`, one edit that one undo restores. Against a core module without that reducer it saves as two calls, as before.
- **MCP server:** `list_edits` returns `editGroup` on a grouped edit, and `undo_edit` undoes the whole group.
- **Webclient:** History shows one row per edit group with an "N changes" chip, and its undo restores every change; Ctrl+Z and Shift+Ctrl+Z undo and redo a group whole.
- **import-core:** `TransformCounts.sourceRows` counts the rows of the sheets a mapping reads, since many rows can pack into one twin. `TransformCounts.lists` counts the rows that land in each list. `SpecIssue.sameTwins` names two sheets that make the same twins, and that warning now names them. `collectedSheetOf` reads the source sheet out of a collected property's description.
- **Viewer protocol:** level 35, `measure.mode` and `measureChanged.size`. `measure { mode: 'size' }` puts the measure tool in Size mode: a click on a twin pins its oriented bounding box, measured from the loaded mesh in the twin's own frame. While a box is pinned, `measureChanged` carries `size { twinId, lengthM, widthM, heightM, footprintM2, source }` (`source` is `mesh`, or `stored` while the rendition's stored bounds stand in for a mesh still loading) on a `finished` state with no points, and a `requestId` completes on the pin. Absent `mode` means `points`, as before; a viewer below 35 ignores it and stays in Points.
- **Viewer protocol:** level 34, `measure.snap`. `measure { snap: false }` turns the measure tool's snapping off: points land under the cursor and holding Shift snaps once. Absent means on, as before; Shift inverts whichever mode is on. The measurement's own first and last point still finish or close it with snapping off. A viewer below 34 ignores the field and keeps snapping.
- **viewer-react:** a **Points** / **Size** switch at the left of the measure strip, on a viewer at level 35 or higher. The switch sends `measure.mode`. In Size, a click on a twin shows its length, width, height and footprint in the strip (`L`, `W`, `H`, `Footprint`, in the units in use). A twin with no 3D asset gets the hint "No 3D asset on this twin". The multi-segment chip and the snap chip show only in Points.
- **viewer-react:** a snap chip (`ActionIcon.snap`, the magnet) in the measure strip, between the multi-segment chip and the m / ft switch. It is on by default, remembered in localStorage `tt-measure-snap`, sent as `measure.snap`, and shows only on a viewer at level 34 or higher.
- **viewer-react:** `TraceLayer` draws a route too. `line` is `'gradient'` (the default, the look it had), `'dashed'` or `'solid'`; a dashed or solid line is one colour (`color`) and marks only its first and last point. `arrows` puts an arrowhead in the middle of each segment, pointing the way the path runs, `endpoints: false` leaves out the first and last markers, and `activeIndex` draws one segment twice as wide and solid, say the one being flown. `traceArrows(points)` in `turbotwin-viewer-react/map` gives the arrows' places and angles to a host that draws a path itself.
- **viewer-react:** `GeoShapesLayer` takes `interactive` (default true), as `MoversLayer` does. With `interactive={false}` its shapes take no clicks or hover, so a click reaches the map, even on a line, say to place something there.
- **import-core:** `TransformResult.modelIds` and `ValidationReport.modelIds` name the models an import sends. `modelInfosFromTables(db)` reads a project's `ModelInfo` list from a core connection, including `extends` and relationship properties (`otherContent`). `boundedIdsJson` and `modelPropertyAdder` are exported for a caller that applies an import itself.
- **Agent SDK:** `tts.model` takes `gpt-realtime-2.1-mini`, the model OpenAI names to replace `tts-1`, `tts-1-hd` and `gpt-4o-mini-tts`, which it retires on 2027-01-06. It is the default now: see Changed. `tts-1`, `tts-1-hd` and `gpt-4o-mini-tts` stay selectable until OpenAI retires them. The model runs only on the OpenAI Realtime API, so the agent speaks each sentence over a Realtime WebSocket session and gets the same 24 kHz mono PCM as before. Its voices are `alloy`, `ash`, `ballad`, `coral`, `echo`, `sage`, `shimmer`, `verse`, `marin` and `cedar`; it has no `nova`, `fable` or `onyx`. `tts.voice` now also accepts `ash`, `coral` and `sage`, which every model takes, and `ballad`, `verse`, `marin` and `cedar`, which only `gpt-4o-mini-tts` and `gpt-realtime-2.1-mini` take, not `tts-1` or `tts-1-hd`. `REALTIME_TTS_VOICES`, `assertTtsVoiceForModel`, `DEFAULT_TTS_MODEL` and `defaultTtsVoice(model)` are exported, so an agent can check a voice from its own env and refuse it there. `configOverrides` takes a partial `tts` (type `AgentRunnerConfigOverrides`): an agent can set `enabled` and its key and leave `model` and `voice` to its config file or the SDK default.
- **TypeScript SDK:** `turbotwin-sdk/icons`, the icon vocabulary as data, with no React: one filled Material icon per content kind, view, action and status (`ICON_VOCABULARY`), each with its 24x24 path data in `Icons.<group>.<concept>`, and `iconSvg(spec, { size, fill })` for standalone SVG markup. viewer-react draws its icons from it. See [Icons](typescript/icons.md).
- **Viewer protocol:** level 35 also carries the Sightline tool. `flyAlongPath.lookAt` (a twin id or a geodetic point) aims the camera at a target for the whole flight, `setPathPlayback { playing, reverse, positionMilli? }` pauses, reverses or seeks a running path flight, and the viewer posts `pathProgress { alongM, totalM, elevM, playing, reverse }` while one runs. `sightline { enabled, reverse }` arms a start picker on drawn lines, which reports through `sightlineChanged`. A viewer below 35 drops these and flies `flyAlongPath` looking along travel.
- **Viewer protocol:** levels 36 to 38. Level 36, `sightline.lockAlongMilli`: the host moves the locked start to a station along the line, in millimetres. Level 37, `trail.live`: a live trail is a moving window that the viewer seeds from history, extends with each live row and fades out at the old end. Level 38, outbound `cameraMotionEnded { twinId }`: a `followTwin` or `orbitTwin` that the host started ended because the user took the camera, so the host can clear its follow state. An older viewer ignores the two fields and never posts the message.
- **viewer-react:** Sightline. A **Sightline** button left of Measure drives a drawn line at eye height, looking along it or at a chosen twin: click a line to place the start, then play, pause, reverse and scrub in the panel, with eye height (default 4 m) and speed (default 40 km/h). The **Drive from start** and **Drive from end** rows in the menu of a drawn line open the panel at that end and start driving. It needs a viewer at level 35, and `hidePanels={['sightline']}` leaves the button out. `TwinViewerHost` takes `sightline`, `onSightlineChanged`, `onPathProgress` and `onCameraMotionEnded`, its handle has `setPathPlayback`, and `flyAlongPath` takes `lookAt`.
- **viewer-react:** the History tool has a **Live trail** switch: a trail per moving twin, or only for the selected one, that follows the twin live and fades out at the old end, over a window of 1 to 120 minutes (default 10). A viewer below level 37 draws a fixed window.
- **viewer-react map:** `MoversLayer` takes `thumbnailUrl` per mover (the model's picture inside the marker) and `selectedId` (the selected mover, drawn larger with the selection ring). `ClusteredMarkersLayer` takes `heading` per entry and draws the nose that `MoversLayer` draws. `TwinMap` and `RelationshipLinesLayer` take `interactive` (default true; `false` lets a click through to the map). `modelColor`, `modelMarkerColors` and `relationshipColor` in `turbotwin-viewer-react/map` give a host the model and relationship colours of the webclient's map. Two relationship lines between the same two twins lie side by side instead of on one path (`bundleLanes`, for a host that draws lines itself).
- **TypeScript SDK, MCP server, Agent SDK:** `get_twin_info` says when it cut a twin's properties (it returns the values of the first 25), and lists the next 200 in `moreProperties`: name, property id and the table that holds the value.
- **TypeScript SDK, MCP server, Agent SDK:** `whats_in_my_view`, and `find_twins_in` with a frustum, return `camera.poseAgeSeconds`, and a note when the pose is older than 5 minutes: it may not be what the user sees now.
- **Multiplayer module:** `set_client_scope(scope)` says which project room a connection is in (`None` for no room). It is accepted only from a member of that room, and the row goes when the connection closes. Members of a room read who is in it through the `my_scope_peers` view, so a player list can be per project. See [Concepts](concepts.md#sessions).
- **Multiplayer module:** `cmd_hide_twin_info(session_id, target_presence_id, message)` hides every twin info panel, the off half of `cmd_show_twin_info`. A client now keeps one panel per twin, so several `cmd_show_twin_info` commands show several panels until this clears them. A client that predates it ignores the command.
- **Multiplayer module:** push-to-talk voice input, module side. A person in a session calls `get_voice_upload_url(presence_id, session_id, mime_type)` (`audio/pcm;rate=16000` or `audio/webm`), PUTs the clip to the URL and calls `submit_voice_message`, which adds a `voice_message_event` row that points at the clip (at most 30 seconds; no audio enters the database). An agent in the session fetches the clip with `get_voice_download_url` and posts the text with `submit_voice_transcript`, which adds it to the chat as the speaker's message. The Agent SDK does not transcribe clips yet: an agent that wants voice input subscribes to `voice_message_event` and makes these two calls itself.
- **Core module:** a relationship cascade rule takes the direction `SelfOnly`: it follows no relationship and puts its effect on the selected or highlighted twin itself. `relationship_name` must then be empty, `max_depth` is ignored and the Hide effect is refused. See [Cascade Rules](guides/cascade-rules.md#acting-on-the-selected-twin).
- **import-core:** `mergeSources(sources)` makes several parsed files the sheets of one source, so a parent file and its child files can be mapped and collected together; one file comes back as it is. `numericCell(value)` reads a number or numeric text and gives `NaN` for a blank cell, and `collectedRowsDigest(rows)` tells whether two collected lists hold the same rows.
- **Agent SDK:** `BaseAgent.waitIdle(ms)` waits for the work in flight without stopping the agent. `readPropertyValues(conn, name)` reads every plain value of one property across a project, and `isPackedValue(value)` tells a collected list from plain text.

### Removed

- **viewer-react (breaking):** `RELATIONSHIP_LINE_COLOR` is gone from `turbotwin-viewer-react/map/leaflet`. Without `colorOf` on `RelationshipLinesLayer` (the prop is `relationshipColorOf` on `TwinMap`), a line gets its colour from `relationshipColor`: orange for an outgoing relationship and teal for an incoming one, where every line was grey. Pass that prop a stable function that returns `'#90a4ae'` to keep the grey.
- **Server Module crates (breaking):** `email_in_whitelist` and `email_in_whitelist_opt` are gone from `shared-jwt-claims`. No TurboTwin module matches on an email address any more. A Server Module that called them compares the trimmed, lower-cased address with its own list.

### Changed

- **Agent SDK (breaking):** the default speech model is `gpt-realtime-2.1-mini` with the voice `coral`; it was `tts-1` with `nova`. Set `tts.model: 'tts-1'` to keep the old model, and with no `tts.voice` it keeps `nova`. An agent with TTS on and no `tts.model` moves to the OpenAI Realtime API (a WebSocket session) and the new voice on its next start. A config that sets only `tts.voice` to `nova`, `fable` or `onyx` gets the new model, which has none of them: the agent logs an error and speaks with `coral`. Set `tts.model` and `tts.voice` together: when a model does not take the configured voice, from any config path, the agent still starts, logs an error and speaks with the model's default voice (`nova` on `tts-1`, `tts-1-hd` and `gpt-4o-mini-tts`, `coral` on `gpt-realtime-2.1-mini`). The model and the voice are part of the TTS cache key, so a switch synthesizes every clip again: run the pre-warm in the same rollout.
- **Agent SDK (breaking):** a chat agent writes only to a twin the person named or selected. `guardWriteTargets` is a new `BaseAgentConfig` option, on by default: an `update_twin_property` or `call_reducer` call is refused when its twin is not selected or focused in the asker's viewer, not named in the last turns of the chat, not the only hit of a search for the person's own words, and not created in those turns. The model gets the refusal and asks which twin is meant. An agent that takes its orders from its own rules (a schedule, a connector) and not from chat sets `guardWriteTargets: false`.
- **TypeScript SDK, MCP server, Agent SDK (breaking):** `update_twin_property` stores a JSON string as its inner text: `"\"infill\""` is stored as `infill`, where it was stored with its quote marks. Send a text value as plain text. An object or an array is still sent as JSON, and a number or a boolean stays text that the core module reads by the property's schema.
- **Org module (breaking):** `request_free_project` is a procedure that returns its result (`{ success, data: { project_id }, error }` as JSON), not a reducer. In the generated org bindings it moved from `reducers` to `procedures`: call `conn.procedures.requestFreeProject(...)`.
- **Python SDK (breaking):** `connect()` reads only the current schema format, in one request. A failed `/schema` request raises `HttpError` with its status (it used to arrive inside a `SchemaParseError`), and a body it cannot read raises `SchemaParseError`, also when the body is not JSON. `parse_module_def_v9` is gone. Keyword names come from the server's schema, which now gives a digit its own word part: pass `condition_v_2=`, not `condition_v2=`. The attribute keeps the module's own name, such as `set_alert_condition_v2`.
- **import-core (breaking):** a MappingSpec with no `options.conflictMode` now imports in `MergeExisting`: an existing twin gets the incoming values and keeps its other properties, its position and its outgoing relationships. It was `UpdateExisting`, which deletes what the import does not carry, along with the twin's geometry, rig and mesh-section bindings. Set `conflictMode: 'UpdateExisting'` to keep that.
- **Asset module:** `delete_asset` and `delete_rendition` now also admit a caller with a Writer grant on the scope of the asset, which a project's admins and writers hold on their project. Before, only an asset Admin could delete. The Uploader role is still refused, also when it holds a Writer grant on the scope, so an upload token deletes nothing. An asset of the org-shared scope still takes an Admin, because that scope carries no grants. A caller who is refused and can read the scope gets `Writer access to scope '<scope>' required`, where it was `Admin role required`; a caller who cannot read the scope gets the reply of an id that does not exist. The module does not know which twins and models use an asset, so check that before you delete: the webclient warns, and the MCP `delete_asset` tool refuses, for the connected project only.
- **Webclient:** the Assets page and the asset detail page show Delete, for an asset and for one rendition, to a Writer of the asset's project too, not only to an asset Admin.
- **Asset module:** `get_asset_upload_url` and `get_asset_upload_urls` give no write URL for a blob path that a row of the module already references (a file, an asset thumbnail, or the stored source of a re-baked file), unless the caller is an asset Admin or Uploader. Anyone else gets the `exists` answer: `{"exists": true, "blob_path": ..., "blob_owner": ...}` with no `url` from `get_asset_upload_url`, and `{"blob_path": ..., "exists": true}` for that path in the `urls` of `get_asset_upload_urls`. Skip the upload and call `register_file` with that `blob_path`; `upload_asset` in the Python SDK and the MCP server (since 0.7.0), the webclient and the launcher already do. Upload a blob before you register the file that points at it: a registered file makes its own path referenced. The `exists` answer comes from the module's rows, not from storage: if a download of such a path later fails, an asset Admin or Uploader uploads the file again. A `tiles/` path gets a write URL only for an Admin or Uploader; anyone else's call fails, and one such path fails a whole `get_asset_upload_urls` call. Before, a Writer of one project could overwrite a blob that assets of other projects serve. Deleting an asset now also keeps a stored blob while another file names its path.
- **Asset module:** `get_blob_download_url` and `get_blob_download_urls` check the asset's scope before they sign a read of the stored full-size source of a baked file: a `whole/` path that a `source_hash` or `source_blob_path` metadata row names. The call passes for a caller who can read the scope of a file that uses that path, and for the asset roles Admin, Uploader and User. Anyone else gets `blob_path is not a file of an asset you can read: <path>`, and one such path fails a whole `get_blob_download_urls` call. Before, a role or a grant on any one scope was enough.
- **Launcher:** new asset files, thumbnails and 3D Tiles mirrors go under the org's own prefix (`{blob_owner}/whole/…`, `{blob_owner}/thumbnails/…`, `{blob_owner}/tiles/…`), with `blob_owner` from the asset module's upload answer. The `mirror_prefix` and `thumbnail_url` rows carry that prefix. The asset module accepts a `source_blob_path` metadata row on a primary file, the stored path of the full-size input a bake keeps, and `download-asset --source` reads that path first. The launcher still keeps that input at `whole/{source_hash}.{ext}` and writes no such row yet. Content stored before keeps its paths and stays readable. A module with no `blob_owner` gets the old paths.
- **Multiplayer module:** the server picks a person's avatar colour. `register_presence` ignores `avatar_color` from a person: they keep the colour of their presence row (a new row starts from a colour made from their identity) unless someone else who is connected has a colour within 30 degrees of hue, and then they get the hue farthest from everyone online. An agent (`actor_type` Agent) keeps the colour it sends. The argument stays in the signature. Before, each client sent its own colour, so two people in a room could look the same.
- **Org module:** membership updates to a Server Module carry people only. An agent or a service token of the org is no longer sent as a member; it used to arrive with a label such as `name (agent)` or `service` in place of an email. `self_register(username)` ignores its argument and stores an empty `username` in the `pending_user` row; the argument stays in the signature.
- **Viewer:** a host's geo highlight (`setGeoHighlight`, level 29) has its own look, where it was drawn in the hover colour: magenta, lines and outlines at twice the width and points at twice the size, pulsing after a short fade-in, with the same twin's other geo dimmed and the property's DTDL display name (else its name) as a label beside it. Hover and selection keep their colour. No protocol change.
- **Agent SDK:** `spotlight_ui` refuses a `targetId` it does not know, shows nothing and lists the ids it takes; before, any id was reported as shown. Its success text says the spotlight was sent, not that the user saw it: it shows only while that control is on the user's page. It now takes every item of the project and org sidebars, and the new `viewer-layers`, the Layers button of the 3D viewer (the rail's menu button while the rail is folded).
- **MCP server:** the `import_apply` and `import_undo_run` descriptions say what each conflict mode keeps and deletes, and that an undo does not revert what a run wrote onto twins that already existed.
- **Core module:** `undo_import_run` goes newest first and never deletes later work. It refuses while a later import is not undone, after a later project-wide write that has no receipt, and once the run is out of the edit history the project keeps (its newest 2000 edits, at most 7 days), which includes every run recorded before this change. It keeps a twin edited after the import, bound to a surface or followed by the project location, and counts it in `undo_skipped`. `record_import_run` now writes a row to `edit_journal`; that row does not block `undo_edit` of an earlier edit.
- **MCP server:** a session keeps the org it connected to. `switch_org` changes the org of the login profile, so a session that started again on that profile (a restarted MCP server, a resumed Claude session) used to take the new org without a word, and could write there. Such a session now refuses to connect, names both orgs, and points at `switch_login_profile` (follow the new org) or a login with `--org` (put the profile back). Two windows in two orgs need two login profiles. See [Authentication](authentication.md).
- **TypeScript SDK:** a database that answers 503 at connect (paused or starting) is retried after about 5 seconds, at most 12 times per outage, in place of the escalating backoff, which could grow to 30 minutes. A 503 from the token route keeps the escalating backoff.
- **TypeScript SDK, MCP server, Agent SDK:** `whats_in_my_view` with no `farM` reaches four camera heights, at least 2 km, so a high camera sees the ground. It stopped at 2 km. An explicit `farM` still wins.
- **TypeScript SDK:** the bundled SpacetimeDB client is 2.15.0 (it was 2.14.0), and the generated bindings come from that version. A lookup on an index of a subscribed table (`find`, `filter`) reads an index in the client cache, built at the first lookup on that index, where it scanned the table. An index that nothing reads is never built.

### Fixed

- **Agent SDK, MCP server:** an agent (the MCP server in agent mode) registers its connection again when the server refuses a heartbeat because it no longer knows that connection, for example after a long stall. Before, the agent stayed offline until it restarted. An agent runner that is shutting down does not register again.
- **SDK reducer docs:** `update_twin_static_pose` shipped with an empty description, because a `#[allow]` line between its doc comment and `#[reducer]` stopped the doc extractor. It now carries its doc, which says that all six values are absolute and all are written: read the current pose first and pass back what should not change.
- **Webclient History:** an edit group whose changes landed in one transaction shows that change once, under the list of its edits, instead of the same table under each edit.
- **Core module:** `undo_import_run` of a run whose created-id list was cut at the size cap (`created_ids_truncated`) now ends at `status = "undone_partial"`, not `"undone"`. The twins past the cut were never listed, so they stay; `twins_created - undo_deleted - undo_skipped` counts them. Such a run still counts as undone for the runs below it.
- **MCP server:** `import_undo_run` returns the run's `status` in place of `undone: true`, and `notReached` for a partial undo. `import_list_templates` shows the undo counts of a partial undo too.
- **import-core:** two sheets collecting into one property name are now an error, on one parent or on two: the second replaced the first's rows on any twin in both. One sheet collected onto two parents under one name is still fine.
- **import-core:** under Merge, two sheets making the same twins on different models are now an error when the later model does not define a column of the first: the second write re-models the twin and drops those values.
- **import-core:** under Merge, a parent derived onto an existing model no longer writes its key column as `displayName` over the name of a twin that exists.
- **Viewer measure tool:** `areaM2` is now the area of the closed loop in its own best-fit plane (Newell's method), so a wall or a bench face measures its face area instead of a near-zero footprint. Flat loops read as before. No protocol change.
- **Agent SDK:** a turn that keeps calling tools now ends in an answer. `maxToolIterationsPerTurn` could never trip: the graph hit `recursionLimit` first and threw, which left the `...` placeholder or partial text as the reply. Its default is now `floor((recursionLimit - 1) / 2) - 1` (23 at the default limit, was 25) and a larger value is clamped to that. Past it the agent makes one call with no tools that says what it found, what it did not finish, any change it made, and one narrower question to send next, and `breakerTrips` counts it.
- **Agent SDK:** every failure of a chat turn replaces the reply with a note built from what the turn did: the question, the tools it called, that a change may already be saved when a write tool ran, and what to ask next. This covers a model error, the recursion limit, `turnDeadlineMs` (which said "Please ask again"), a shutdown, and a failed or budget-stopped last call. A model error used to leave partial text with no sign of failure, or the `...` placeholder. The non-streaming fallback of `streamChatReply` sends the note where it used to throw. `isUnfinishedReply` recognises the note.
- **TypeScript SDK, MCP server, Agent SDK:** `query_table` sorts a Timestamp column by time. It kept the cache order, so `sortBy` with `limit: 1` could return a row that was not the latest. A `sortBy` that no row has now returns an error with `availableFields` instead of an unsorted result.
- **viewer-react:** `TraceLayer` restyles what it has drawn. A path that grew kept the shades its segments were drawn with, so it no longer ran evenly from blue to green, and new `colors` did not reach the markers already on the map.
- **import-core:** under `MergeExisting` with a `ValidationContext`, `transformSource` no longer sends a `proposeNew` draft of a live `dtmi:import:` model that lacks content the model has (that deleted the definitions and their values); it adds the new columns instead. A draft it cannot redirect, a routed `proposeNewByColumn` draft or a live model outside that namespace, is a spec error when it would delete live content. A parent twin entity made with `derivedFrom` stays on the model most of its twins already have (`existingTwinModels` in the context) and writes `displayName` only on the ids it creates. A `proposeNew` entity most of whose ids already live on one `dtmi:import:` model, and none on another, is imported onto that model when its draft lacks some of that model's properties: the draft is not created and its new columns are added, so a file imported after its child files keeps their collected lists. A draft that writes a relationship the model lacks is not redirected. A twin that would still move to a model that does not define all its properties is a spec error, listed first, naming the properties it would lose; a move that keeps them all is a warning. A column on a live model is read as that model's definition, because the server drops a value that does not fit with only a log line: a spec warning names a column that differs, and one no cell can fill is left out. `UpdateExisting` output does not change.
- **import-core:** `counts.twins`, `creates` and `overwrites` count each twin id once, with one spec warning for repeated ids. `createdTwinIds` gives a run's receipt each created id once, and with an `isPresent` check only those present after the apply; `runCampaign` does not filter.
- **MCP server:** `import_apply` adds a new column to a reused import-owned model before the twins that write it. It dropped the addition, so the twin chunk was rolled back.
- **Agent SDK:** the turn deadline (`turnDeadlineMs`) also ends the steps before the model stream. A turn stuck in one of them never ended and never posted its note.
- **Agent SDK:** a turn keeps its own tool results in a long thread. Past 60,000 tokens the history kept only the last 3 tool rounds, those of the turn in progress included, so a turn lost what it had found and asked again. Older turns are still cut.
- **Agent SDK:** after a multiplayer reconnect, `AgentRunner` waits up to 30 seconds for the chat turns in flight before it restarts its agents. The restart could lose an answer.
- **TypeScript SDK, MCP server, Agent SDK:** `query_table` finds a row by a numeric primary key, filters on an enum column by its tag, and takes field names in snake_case as well as camelCase. A field name that no row has is listed in `unknownFields`.
- **TypeScript SDK, MCP server, Agent SDK:** `list_twins` with a `dtmi` that no twin has says so and names the models that the project's twins use, in place of a bare zero.
- **TypeScript SDK, MCP server, Agent SDK:** `query_temporal` drops one trailing `;`. The server read it as a table alias and answered with current rows. The Agent SDK's `query_temporal` accepts a `;` inside a quoted value, and `queryPropertyAsOf` and `queryTelemetryAsOf` keep a `;` or `--` inside a twin id, a property name or a stream name.
- **TypeScript SDK:** `undoBlocker` lets an import receipt row pass, as the core module does. After an import that wrote nothing it reported every earlier edit as blocked.
- **Python SDK:** reducers and procedures are called by the name the server lists for them, so a name that ends in a version suffix such as `_v2` no longer answers 404.
- **MCP server:** a login hint no longer names `npx -y -p @turbotwin/mcp-server tt-login`, which fails until the package is on npm. It names `/tt-login` of the Claude Code plugin.
- **import-core:** with a `ValidationContext`, a relationship of a draft model must target a model of the project or a draft of the same mapping; any other target is a spec error. Such a draft used to pass validation, and its relationships were written with a target model that does not exist.
- **import-core:** a blank latitude, longitude or elevation cell states no position, so a re-import keeps the position the twin has. A blank cell was read as 0. A row with a visual asset and no position no longer clears the twin's position either.
- **viewer-react:** `TurboTwinMap` fits to `fitBounds` only once the map has a size. On a hidden tab, or in a panel not laid out yet, the fit threw `Invalid LatLng object: (NaN, NaN)`; it now waits and runs when the map is shown.
- **Telemetry module:** a `telemetry_window` or `transform_window` read that is over the server's size limit fails with a message that starts with `TEMPORAL_RESULT_TOO_LARGE` and says what to change: `samples` above 0, a shorter window or the System timebase. It used to fail with the server's raw error. On the Event timebase both procedures leave out the placeholder row a new stream starts with (its event time is the Unix epoch); the System timebase returns every row, as before.
- **Agent SDK:** a `search_twins` that finds nothing says that it reads names, ids and models only, never property values, and names the project's models, so the agent tries the user's word against them. Its answer read as "no twins match", which an agent repeated for a value that many twins held in a property.
- **viewer-react:** the Walk controls hint says to hold the right mouse button to look, as the viewer does.

## [0.10.0] - 2026-11-02

### Added

- **Viewer protocol:** level 32, `setUnits { system }` with `metric` or `imperial`. The viewer prints its lengths, elevations and move labels in that system; survey readouts keep their precision in m or ft. `?units=imperial` in the viewer URL sets the system at start.
- **viewer-react:** a `units` prop sends `setUnits` to the viewer and shows the camera speed sliders in m/s or mph. **Measure** is its own button at the top right of the stage. `ViewerPage` arms the viewer's measure tool from it and shows a readout strip (Length, Δh, Slope, Total, Area) with a multi-segment chip and, when the host passes `onUnitsChange`, an m / ft switch; `hidePanels={['measure']}` leaves the button out, `measureReadout={false}` leaves the strip out, and `onMeasureChanged` hears every `measureChanged`. `TwinViewerHost` takes a `measure` prop and `onMeasureChanged`. `fmtLength` and `fmtArea` format a measurement in the host's units.
- **TypeScript SDK, MCP server, Agent SDK:** `list_edits` takes optional `from` and `to` (ISO 8601) and reads older edits from history, back to the project's history floor. Such a result carries `source: "history"` and the floor. With only `to`, it reads the day before `to`. A core module without the history read answers that it needs a module update.
- **Core module:** `delete_twins(twin_ids)` deletes up to 200 twins as one edit, which one undo restores.
- **Agent SDK:** `read_skill` takes a link as a docs page writes it (`./`, `../`, `page.md#section`), and reads the anchor as the section.
- **TypeScript SDK:** `ServiceRuntime` takes a `reconnect` option. It runs after two heartbeats in a row get no reply within 20 s. `ConnectionManager.downForMs(module)` says how long a module has been without a stable connection.
- **Viewer protocol:** level 33, `measure` / `measureChanged`. `measure { enabled, polyline?, color? }` arms the viewer's measure tool (two clicks measure a distance; with `polyline` a click adds a point, the last point finishes and the first closes the loop with its plan area). While armed the viewer posts `measureChanged { state, points, segmentsM, totalM, riseM, slopeDeg, areaM2?, closed, armed }` on every change, in metres (`armed: false` once the tool is off, including after a second Esc in the viewer); the viewer's own segment labels follow `setUnits` (level 32). A `requestId` completes when a measurement finishes.

### Removed

- **Python SDK:** the default server. `turbotwin.client.DEFAULT_SERVER` is gone, and `connect()` needs your instance URL: pass `server=` or set `TT_SERVER`. Without either it raises `TypeError`.

### Changed

- **Turbot:** an Import Studio proposal collects any child sheet into its parent, not only drill-hole intervals: sensor readings and maintenance logs per asset, order lines per order, and a child key named differently from the parent's (BHID onto HoleID). It maps a collar or site height column (RL, z, elevation) to `geo.elevationFrom`, and asks up to 3 questions in the spec's `warnings` (code `ask`) about what it cannot tell from the file, such as whether a height is metres above sea level; an edit drops the questions it answers. An edit now sees the project's models too. When Turbot's check still reads a sheet as a child table after its one fix, the proposal arrives with that as a question instead of failing.
- **Webclient:** the Import Studio keeps everything in Turbot's mapping: parent twins made from a column's distinct values, computed columns, and Turbot's questions and notes, which an edit request sends back to Turbot. Those questions and notes show by the **Ask Turbot** box as soon as the mapping arrives, each with an **answer** button that starts a reply in the box; they no longer share the validation strip's chip limit. Hovering an `ai NN%` chip shows Turbot's reason for that column. A column can be the **Elevation (m)** of a twin's position, and picking latitude, longitude or elevation keeps the other two. Giving a column another role, or skipping its sheet, removes the parent twins made from it. With collected survey or interval (from/to) rows under a positioned parent (drill holes), the 3D preview draws each hole's trace: a point every 10 m down the survey's depth, azimuth and dip columns, or straight down to the deepest interval without a survey, spaced wider when the points would exceed the preview's 20,000.
- **Core module:** the live edit journal keeps the newest 2000 edits. Older edits stay readable with `list_edits` `from`/`to`, or with `SELECT * FROM edit_journal AS OF <time>`. An undo of an edit past the live journal answers "Edit #N is older than the edit history this project keeps".
- **Agent SDK:** `/health` answers 503 once the org connection has been down for 5 minutes, so the container host restarts the agent. `AgentRunner` replaces the org connection after two heartbeats get no reply.
- **MCP server, TypeScript SDK:** the id arguments of `upload_asset`, `download_asset`, `request_ingestion`, `ingestion_status`, `link_model_asset`, `link_twin_asset` and the `editId` of `undo_edit` are decimal strings only. A JSON number is refused with a message, because JSON rounds an integer above 2^53.
- **TypeScript SDK, MCP server:** `list_tables` and a `query_table` of an unknown table count no rows, and `get_table_stats` counts at most 20 tables. A table that is not counted answers `rowCount: null`, with the reason in `rowCountNote`. `rowCount` is a number, not a string.
- **TypeScript SDK, MCP server:** `query_table` sends a filter on any single-column index to the server as an exact match. It never reads a property value table whole, and reads another twin-sized table whole only up to 50,000 rows; a refusal names the indexed fields to filter on. `search_tables` skips property value tables (use `search_twins`) and lists the tables it skipped under `skipped`.

### Fixed

- **TypeScript SDK, MCP server:** a tool result that holds an Identity failed with "Do not know how to serialize a BigInt". The Identity is now a decimal string.
- **TypeScript SDK, MCP server:** `get_table_stats` failed with "Cannot mix BigInt and other types".
- **Python SDK:** `connect()` failed on a module with a parameter named like a Python keyword, such as `from`. The parameter is now `from_`.

## [0.9.0] - 2026-10-31

### Removed

- **Claude plugin:** `/tt-users`. It listed every user of a platform account and needed a platform operator's rights. `/tt-my-user` shows your own roles.

### Changed

- **Agent SDK:** `ProjectConnectionPool` takes `coreTables`: the core tables each per-user connection subscribes, `[]` for a pool that only calls reducers, or `'all'` (the default, as before) for every core and telemetry table. A list makes the pool core-only, with no simulator or connector connection, and opens telemetry only with `telemetryTables` (`[]` for telemetry reducer calls only). Each entry holds its tables in the agent's memory, so name only what the pool's callers read.
- **Turbot:** sending an Import Studio mapping back as the requester, checking the asker's project role at the start of a turn, and a change Turbot makes as the asker (a property update, a reducer call, an undo) no longer load the whole project into Turbot's memory. They use connections that subscribe no table, only `module_user`, or only `edit_journal`. Reading a project as the asker still loads it whole.
- **MCP server and Claude plugin:** one login profile per Claude Code session. A session starts on the active profile (or on `TT_PROFILE=<name> claude`) and keeps it until `switch_login_profile` moves it: a login, switch or logout in another session no longer moves it or the scripts it runs, and a restarted MCP server (`/mcp` reconnect) or a resumed session starts on the session's own profile. `/tt-login` still makes its profile the active one (where new sessions start, and what scripts outside Claude use) and moves the current session to it. `get_connection_status` reports `activeProfile` next to the session's `profile`.
- **MCP server and Claude plugin:** Claude can start a login itself when the login of a saved login profile has expired, or when `switch_org` needs a fresh login to that org. It shows you the Sign-in URL and Code, a browser tab opens on the confirmation page, and you confirm the code there. It tries once, never in a loop, and Claude Code may first ask you to allow the login command. A first login to an instance (`--url`, or a profile name that is not saved) still waits for you: Claude starts one only for an instance you named in the conversation. `switch_org` offers a login only when the profile's login has ended, never for an org WorkOS refuses, and takes only a WorkOS org id (`org_…`).
- **Turbot:** an Import Studio mapping request reports where it stands (picked up, designing the mapping, fixing a rule it broke, sending it back), and Turbot gives up after 85 seconds instead of leaving the studio waiting. Turbot proposes a sheet with several rows per parent (drill-hole intervals) as a collect on the parent, checks its mapping against the file's profile (a repeating or empty row-identity column, two sheets making the same twins, a twin that contains itself, an interval sheet mapped as twins), fixes a broken one once when there is time, and otherwise says which rule it breaks. A failure says why in plain words, including when the answer could not be delivered.
- **SDK:** a tool result (the SDK tool handlers, the MCP server and the agent SDK tools) carries a string longer than 4096 characters as its first 4096 characters plus a note of its full length, so one large property (such as collected rows) no longer fills a model's context. The new `serializeForTool` does this; `serializeForJson`, `TableRegistry.queryTable`, `queryPropertyAsOf` and `queryTelemetryAsOf` keep every value whole.
- **SDK, Agent SDK, MCP server:** the new read tool `query_collected_rows` (handler `queryCollectedRows`) reads a collected property whole and returns only the rows that match: `depthAt` for the interval that contains a depth, `where` filters, `fields`, `limit` (default 50, max 200). The 4096-character clip note of a JSON row array names it. Turbot always has it.
- **Webclient:** the Import Studio waits up to 90 seconds for a Turbot mapping (it was 45 seconds) and shows the seconds so far. A failed proposal or edit says why (no Writer access, a column profile, mapping or instruction over its size limit, an answer that was cut off or not valid, no answer in time) in an inline message, with Retry where a second try can help; Retry of an edit sends the same instruction again. The studio asks Turbot only for users with the Writer role: a Reader is told why and sends no request. An answer that arrives after the wait is offered with **Use it** and is never applied on its own. While a file parses, the drop zone shows how many rows were read.
- **Core module:** undo is refused only when a later edit changed the same part of the twin. A move can be undone after a later rotation or property edit, a rotation after a later move, and one property after a change to another; two edits of the same part, and creation, deletion and bulk edits, still block as before. A location or orientation save that changes nothing (the 3D gizmo saves both after every drag) is no longer recorded, so it no longer blocks undo of the move it came with.
- **Core module:** an edit is no longer blocked by a later edit that was itself undone. Moving a twin twice, undoing the second move and then undoing the first used to fail with `EditConflict` for good, because undoing the blocker redid the second move. A redo still blocks.
- **Webclient:** the Edit History panel greys out an undo or revert the server would refuse because of a later edit, and its tooltip names the edit to undo first. Hovering the button outlines that edit's row, and clicking it goes there (clearing any filter that hides it). A `#` column shows each edit's number. Undo and revert are now one icon: a project admin's revert of someone else's edit is the same icon in orange, and still asks to confirm.
- **viewer-react:** the twin map draws geospatial shapes the way the 3D viewers do: lines and rings smoothed (`smoothPath`, a closed line as a loop), and with `TwinMap`'s new `shapeColorOf(twin)` each twin's shapes in its own colour, selected or not. Relationship lines are dashed, so a link never looks like a shape.

### Added

- **MCP server and Claude plugin:** `tt-token` (the plugin's `server/token.js`) prints the access token of the login profile this Claude session is bound to, refreshed when needed, for the scripts the session runs: `TT_TOKEN=$(node "${CLAUDE_PLUGIN_ROOT}/server/token.js") python3 my_script.py`. `--profile <name>` picks another saved profile, and `--json` adds `profile`, `server_url`, `platform_db`, `org_id` and `expires_at`. It never prints a refresh token. `/tt-my-user` reads it.
- **tt-login:** `--device` signs in with a device code only and fails instead of falling back to the browser callback. A login Claude starts itself uses it, together with `--no-activate`, so it never moves your active profile.
- **Agent SDK:** `docsPageUrl(site, file, section?)` and `DocsSite`. `createSkillTools(dirs, site)` takes a `DocsSite` (a docs dir as passed in `dirs`, and its site root `url`): a `read_skill` result from a page of that dir then starts with the page's URL, plus the section anchor when a section was read. `docsPageUrl` builds that URL.
- **import-core:** `collect` on an entity of the MappingSpec packs the rows of a child sheet (drill-hole intervals, surveys, readings) into one property of each parent twin: a `string` holding a JSON array of row objects, ordered by `orderBy`, with nulls kept and dates as ISO text. `CollectMappingSchema` and `CollectMapping` are exported, and `TransformCounts.collectedRows` counts the packed rows. A child row with no parent is a warning row, every row orphaned is a spec error, and a parent over `chunkBytes` is an error row. The transform also skips a relationship from a twin to itself with a warning, refuses a collected sheet that is also mapped as twins keyed on the parent key, and warns when a `contains` child sheet makes over 10 twins per parent. In the webclient, a sheet's target can be **Collect into &lt;entity&gt;** ([Import Studio](guides/import-studio.md#one-twin-per-drill-hole)).
- **viewer-react:** `MoversLayer` in `turbotwin-viewer-react/map/leaflet`, live markers for the twins that move, on a `TurboTwinMap`: never clustered, and above the other markers (`zIndexOffset`, default 1000). Pass `movers` (`MoverEntry`: `id`, `position` and, optionally, `heading`, `label` and `modelName`) on every update; a marker is moved in place, never drawn again. A mover with a `heading` gets a nose that turns to a new heading in 0.4 s, the short way round. `colorOf`, `onClick` and `interactive` work as on `ClusteredMarkersLayer`. It needs no `leaflet.markercluster`.
- **viewer-react:** `ClusteredMarkersLayer` takes `interactive`: `false` lets a click on a marker through to the map, with no tooltip, say while the host places something there. A cluster bubble still zooms in, and switching it leaves an open spider open.
- **Viewer protocol:** level 31, `pathSegmentContextMenu { segment, x, y }` (outbound). While the draw tool edits a closed line, a right-click on a midpoint or vertex handle posts it instead of the twin's `contextMenu`, so the host can offer "Open here": open the line at that segment and re-send `drawPath { mode: 'edit' }` with the open vertices. `segment` runs from vertex `segment` to the next, the last being the closing segment; a vertex gives the segment after it, so it becomes the end. `TwinViewerHost` and `ViewerPage` take `onPathSegmentContextMenu` (`ViewerPage` hands it viewport coordinates). See [Geospatial Properties](guides/geospatial-properties.md#closed-lines).

## [0.8.0] - 2026-10-29

### Added

- **Viewer protocol:** level 30, closed lines in the draw tool (no new message). A `line` whose last coord equals its first in latitude and longitude, with at least 4 coords, is closed: `drawPath { mode: 'edit' }` gives it one handle per vertex and a midpoint on the closing segment, and `pathDrawn` and `pathChanged` report it closed, as stored. Dragging an end of an open line of 4 or more vertices onto the other end closes it, and in new mode a click on the first vertex with 3 or more placed closes the line and finishes. To open a closed line, re-send its open vertices.
- **viewer-react:** closed lines in the geo helpers. `isClosedLine(value)` is true for a `LineString` of at least 4 positions whose last equals its first in latitude and longitude (`isClosedPath` takes the position list), so `A, B, A` stays open. `verticesOf` opens a closed line as it opens a polygon ring, `valueOf` and `withPart` take `{ closed }` and append the exact copy of the first vertex, `closePath(vertices, closed)` does the same for any list, and `describe` reads "LineString · closed · 3 vertices". `GeoProperty` has `closed` and `closedParts`, and `rowDraw` sends a closed line's `coords` closed (viewer protocol 30). See [Geospatial Properties](guides/geospatial-properties.md#closed-lines).
- **TypeScript SDK:** `NUMERIC_TELEMETRY_STREAM_TYPES` supplies the numeric stream tags used by charts and alert conditions.
- **import-core:** `hierarchySourceFromExtracted(hierarchyJson, elementsJson, assetName)` builds Import Studio sheets from the object hierarchy of any converted asset, not only IFC. An IFC hierarchy gives the Spatial and Elements sheets as before. Any other hierarchy (USD, FBX, glTF, OBJ) gives one `Nodes` sheet: `Path`, `Name`, `NodeType`, `ParentPath`, `ParentName` and the objects' custom attributes as columns. `isMappableHierarchy(hierarchyJson)` is true for a hierarchy with two or more nodes. `ensureIfcHierarchy` also maps one `contains` relationship from `ParentPath` for these sheets, so the twins follow the model's tree. In the webclient, every such asset has a **Map to twins** button ([Import Studio](guides/import-studio.md)).
- **viewer-react:** `TwinMap` in `turbotwin-viewer-react/map/leaflet`, the usual 2D twin map in one component: a `TurboTwinMap` with the clustered twin markers, the shapes of the twins' Geospatial values and the relationship lines, wired together. Pass `twins` (each with its `geoObjects`) and `markers` (the ones to mark), and `relationships` to draw lines. The options of the three layers are props of `TwinMap`. A line ends on the twin's marker, or the cluster bubble that holds it, else on its first shape, and the lines are drawn again when markers move or clusters re-form. Your own layers go in as children and are added to the map before the twin layers. The ref has `zoomToTwin`, `endpointOf` and `revealTwin`. `geoAnchorOf(geoObjects)` in `turbotwin-viewer-react/map` gives the point a twin's shapes anchor it at, for a host that draws lines itself. Like `ClusteredMarkersLayer`, `TwinMap` needs the optional peer `leaflet.markercluster`.
- **viewer-react:** `ClusteredMarkersLayer` in `turbotwin-viewer-react/map/leaflet`, twin markers on a `TurboTwinMap`, clustered: markers that sit close together merge into a count bubble that lists its twins on hover and zooms in on a click. `entries` are the twins to mark (`TwinMarkerEntry`: `twinId`, `displayName`, `modelName`, `locationMode`, `position` and an optional `thumbnailUrl`), `colorOf(entry)` gives a marker's fill and outline (`MARKER_COLORS` by default), `colors` restyles the bubble (`CLUSTER_COLORS` holds the defaults), `selectedTwinId` rings a twin and keeps it out of the clusters, `pick` rings the valid targets of a relationship pick and dims the rest, and `labels` puts a name pill under every marker. `onClick`, `onContextMenu` and `onLayoutChange` report back, and the ref has `zoomToTwin`, `endpointOf` (where a twin shows right now, which `RelationshipLinesLayer` wants) and `revealTwin`. `makeMarkerIcon` in the same entry builds the icon of one marker, and `outsideView` and `relPickOf` in `turbotwin-viewer-react/map` hold the pan and pick rules for a host that draws markers itself. `leaflet.markercluster` (1.5) is a new optional peer dependency, needed only for that layer; the host imports its `MarkerCluster.css`. The selection and pick rings bring their own pulse animation, so the host defines no CSS for them.
- **viewer-react:** `GeoShapesLayer` in `turbotwin-viewer-react/map/leaflet`, the shapes of twins' Geospatial values on a `TurboTwinMap`: polygons, lines (with a wide hit area, so a thin line is easy to hover and click) and points. `geoObjects` is the list to draw and `color` the stroke and fill, and `selected` draws thicker strokes in the selection colour. The shape under the pointer takes the hover colour, and so does the property or part `highlight` names. `colors` overrides the selection and hover colours, `renderTooltip(geo)` gives a shape its tooltip, and `onGeoClick` and `onGeoContextMenu` hear a click and a right-click. `extractGeoObjects(rows)`, `withoutGeoPart`, `geoPathStyles`, `geoShapeEvents`, `geoShapeLit`, `GEO_HOVER_COLOR`, `GEO_SHAPE_COLORS` and `partsOf` in `turbotwin-viewer-react/map` hold the same rules for a host that draws shapes itself.
- **viewer-react:** `RelationshipLinesLayer` in `turbotwin-viewer-react/map/leaflet`, the relationships between placed twins as lines on a `TurboTwinMap`, drawn on one canvas renderer. `edges` is the list to draw and `endpointOf(twinId)` gives a twin's visible position (its cluster bubble when clustered), or `null` for no line. Relationships whose ends meet on the same pair of points draw as one line, with ` ×N` in its tooltip, and a dot marks the target end. `colorOf(edge)` sets a line's colour (`RELATIONSHIP_LINE_COLOR` by default), `layoutVersion` redraws the lines when markers move, and `onEdgeClick` and `onEdgeContextMenu` hear a click and a right-click. `relationshipEdges(rows, shownTwinIds, shownTypes)`, `bundleEdges`, `lineEnd` and `LIVE_END_EVENT` in `turbotwin-viewer-react/map` hold the same rules for a host that draws lines itself. An editor that takes a twin out of the cluster group fires `LIVE_END_EVENT` on the map with the twin's position, and the lines follow it.
- **viewer-react:** `TraceLayer` in `turbotwin-viewer-react/map/leaflet`, a path over time to put inside a `TurboTwinMap`: a line that shades from blue (oldest) to green (newest), a marker on the first and the last point, and, past ten points, up to nine small markers on evenly spaced points between them (every second point of a 20-point trace, every tenth of a 100-point one). `renderTooltip(point, kind)` gives a marker its tooltip, `colors` overrides the marker colours, and `TRACE_COLORS` holds the defaults. `traceSegmentColor(index, total)` and `traceWaypointIndices(total)` in `turbotwin-viewer-react/map` give a host that draws a path itself the same colours and waypoints.
- **viewer-react:** `TurboTwinMap` in a new `turbotwin-viewer-react/map/leaflet` entry, the shell of a 2D twin map: one base layer (`layer`, or Leaflet's own switcher with `layerControl`), the zoom control (`zoomControl`), a fit to `fitBounds` once per `fitKey`, and a size that follows its container. Layers are react-leaflet children and the ref is the Leaflet map. `leaflet` (1.9) and `react-leaflet` (4.2, which needs React 18) are new optional peer dependencies, needed only for that entry; `turbotwin-viewer-react/map` still loads no Leaflet. With it come `tileLayerFor(id)` and `TileLayerId`, a `turbotwin-viewer-react/map/mui` entry with `leafletControlSx` (MUI styling for Leaflet's zoom control), and `useElementResize(ref, onResize)` in the main entry.
- **viewer-react:** a `turbotwin-viewer-react/map` entry with the shared pieces of a 2D Leaflet map of twins. It imports no MUI and no SpacetimeDB, and the main entry does not re-export it. It holds `TILE_LAYERS` (the Street, Terrain and Satellite base layers), the twin-marker HTML (`markerInnerHtml`, `escapeHtml`, `safeMarkerThumbnailUrl`, `MARKER_SELECTION`, the `HEX_CLIP` and `DIAMOND_CLIP` silhouettes, `LocationModeTag`) and Terrarium ground sampling (`sampleTerrainHeight(source, lat, lon)`, with `decodeTerrarium`, `tileAt`, `sampleTile`, `bilinear` and `terrariumHeight`).
- **Docs:** the [Server Modules](guides/server-modules.md) guide now ships in the SDK and starts with a quickstart checklist: a token-safe `curl` publish, a `local-dev` Cargo feature for a local server, and how to revoke a Server Module over HTTP. New pages: [Server Module Operations](guides/server-module-operations.md) (server version and ABI rule, deploys, HTTP `/call` behaviour, rate limits, limits, data export), [Players and Identities](guides/players-and-identities.md) and [Browser Client](typescript/browser-client.md).

- **Webclient:** Admin → Services warns about a service token held outside the platform (one you copied out with Show Token and no container of the platform runs) from 15 days before it expires: a banner on the page, a warning chip on its row, and a Services entry in the sidebar badge and the dashboard's attention banner, which turns red once a token has expired. Nothing renews such a token for you: use Renew (same identity), then Show Token and hand the new copy to its holder. The expired-token banner now points to Renew, which also works on an expired token; Rotate is for a leaked token.

### Changed

- **Agent SDK:** public `/health` and `/` return only `{status, timestamp}`, with HTTP 503 for an unhealthy agent. `/agents` is removed. Detailed service, connection and agent status remains in the service heartbeat, shown in Admin → Services.
- **MCP server and Claude plugin:** the plugin's MCP server no longer lists `list_available_orgs`, which only a platform operator can use. To switch org, use `list_my_orgs` and pass the org's id to `switch_org`. `switch_org` by `orgName` is for platform operators only. `/tt-org <name>` finds the name in `list_my_orgs`.

### Fixed

- **Core module:** graph commit windows include the commit at their starting timestamp, including a one-instant window.
- **Core module:** integrity validation rejects broken references with an error count and leaves the graph unchanged.
- **TypeScript SDK:** `ConnectionManager` gives the current token to `withToken()` on each connection it builds. With bindings from the upstream `spacetimedb` npm package, the first connect was anonymous, and a module that checks the caller refused it.
- **TypeScript SDK:** when a module refuses the login, or the socket closes before the connection is ready, `connect()` rejects at once with the reason. It waited for the 30-second timeout before.
- **TypeScript SDK:** after a failed first `connect()`, `getConnections()` returns the connections object, and the retry puts the module's connection in it. A second `connect()` no longer starts a second retry chain.
- **TypeScript SDK:** `manualReconnect()`, `manualReconnectAll()` and `updateToken()` fire `onReconnect` for each module that gets a new connection.
- **TypeScript SDK:** a failed reconnect doubles the backoff once and arms one retry. A socket that closed before it was ready backed off 4 times per attempt. A second `connect()` starts from the 1-second backoff.
- **viewer-react:** `@types/leaflet` and `@types/leaflet.markercluster` are devDependencies, so a workspace that installs a copy of the package's sources typechecks `turbotwin-viewer-react/map/leaflet` without adding the Leaflet types itself. Before, its `tsc` failed with TS7016 on `leaflet`.

### Removed

- **Org module, TypeScript SDK:** the `invite_project_user` reducer (`inviteProjectUser` in the org bindings). Add a person who is already a member with `assign_user_to_project`, or call `invite_project_user_by_email` with their address. That reducer keeps its `auto_grant` argument, which is now always treated as `true`: an existing member is added to the project at once, with no invitation to accept. Any other address still gets an invitation (an email only if it has no account yet), claimed when its owner first signs in. The Invitations list on a project's **Users** tab in the web client has no **Accept** button any more; **Cancel** stays.

## [0.7.1] - 2026-10-23

### Changed

- **Claude Code plugin:** `/tt-ui-setup` asks which allow rules you want, **Reads** (recommended) or **Everything** (one rule per TurboTwin server), and adds them to `~/.claude/settings.json` after you approve the edit. **Show only** prints the read rules as before.

### Fixed

- **Org module, asset module:** deleting a project no longer deletes the assets of an asset scope that has the project's name but that the project did not make. Before, an asset that an Uploader put in a scope such as `library` was deleted when a project named `library` was created and then deleted. Now the org module claims the scope of each project on the asset module (the new reducer `claim_project_scope`): when it creates the project, every hour until the asset module confirms the claim (once a day for a scope that holds older assets), and before it deletes the project. A project claims its scope only when nothing in the scope is older than the project. So a project that existed before this release claims its own assets, and a scope that held assets before the project was made is never claimed. At deletion the org module calls the new reducer `drop_project_scope`, which deletes the scope only when the deleted project claimed it. It keeps the assets of every other scope, and removes the deleted project's grants on it. On an asset module that does not have it yet, the org module calls `drop_asset_scope` as before. Both new reducers are admin service only and are in the SDK's `DEFAULT_BLOCKED_REDUCERS`
- **Claude Code plugin:** in auto mode, the target pane's account and project picks and the session switch after `/tt-sign-in` were refused ("the request that produced this action did not ask for" it). They are now tool calls that carry your press, as the org pick already was, so they need no allow rule. A refused call from the UI now says to run `/tt-ui-setup`.

## [0.7.0] - 2026-10-23

### Added

- **Core module, TypeScript SDK:** the `edit_diff(edit_id)` procedure and the `EditFieldChange` type (`{ table, label, field, before, after }`, display strings). Reader-gated: the field-level before and after of one journal edit, read `AS OF` either side of it. See [Temporal Queries](typescript/temporal-queries.md#editdiff).
- **Viewer protocol, viewer-react:** a right-click on a relationship line posts `relationshipContextMenu` with `relationshipClicked`'s payload (`sourceTwinId, targetTwinId, name, relationshipId, members?, x, y`); the twin behind the line gets no `contextMenu`. `TwinViewerHost` gains `onRelationshipContextMenu` (canvas px) and `ViewerPage` gains `onRelationshipContextMenu` (viewport px; without it the right-click does nothing). `RelCreationModeState.retargetRelationshipId` retargets an existing relationship with its type fixed. Feature-detect with `describe`.
- **Telemetry module:** OpenAPI 3.1 specs are accepted for upload, replace and reparse (normalised to 3.0 first).
- **viewer-react:** hovering a Geospatial submenu row lights what it stands for. `MenuSubItem.hover(on)` hears the pointer enter and leave a row (and leave when its level closes); `geoMenuRows` fills it from `onHover(prop, part, on)` in its options (a property row: part null; a nested part row: that part; an Add row: nothing). `ViewerPage` gains `onGeoHover(twinId, propertyName, part, on)` for its own submenu.
- **Viewer protocol, viewer-react:** `setGeoHighlight { twinId, propertyName, part? }` draws one twin's geospatial property, or one part of a MultiPoint, MultiLineString or MultiPolygon value, in the viewer's hover colour; without `twinId` or `propertyName` it clears. The viewer also lights the line, area or point under the cursor in that colour (the part only), and never reports that hover to the host. `TwinViewerHost` and `ViewerPage` take an optional controlled `geoHighlight` (`GeoHighlight`, null clears), sent once per change; `geoHighlightMessage` builds the message. Without the prop, `ViewerPage` lights the target of its own Geospatial menu row. Needs level 29.
- **viewer-react:** submenus nest. `MenuSubItem` gains `items` and `caption`: such a row shows a chevron and, on hover or click, opens its items as another `MenuSubmenu` beside it; hovering another row, a click-away or Escape closes just that level, and a nested row closes the whole menu, then runs.
- **viewer-react:** the Geospatial submenu lists a Multi* property's parts (with `GeoProperty.parts`) behind one row per property ("roads", "MultiLineString · 3 parts"), which opens them: one row each ("part 1", or "point 1" for a MultiPoint) with Edit (Pick for a point), then "Add part" ("Pick new point") last. An unset Multi* stays a single Add row. `MenuSubItem.remove` gives a submenu row a trailing delete button: "Remove part N" on a part row, "Delete value" on a set single-shape or Point row; `geoMenuRows` takes the callbacks as an optional fifth argument (`GeoMenuRemoves`) and offers no remove without them. `ViewerPage` gains `onRemoveGeoPart(twinId, prop, part)` (without it the page writes the value without the part itself, as its shape menu did) and `onDeleteGeoValue(twinId, prop)` (without it no Delete value is offered). The shape menu gains "Delete value" for a set single shape (`GeoShapeMenuActions.onDeleteValue`).
- **Viewer protocol:** a right-click on a drawn geospatial shape posts `geoContextMenu { twinId, propertyName, part?, x, y }`, with `x`/`y` in canvas CSS pixels as for `contextMenu`, and `part` the part of a MultiPoint, MultiLineString or MultiPolygon value. The host can offer that property's menu there. A twin nearer the camera and a hovered relationship line keep their own menus, and the shape's twin gets no `contextMenu` for that click. Picking a shape (hover, click, right-click) now skips the shapes of hidden and ghosted twins, and is off while the draw tool is armed, so a click there always adds a vertex. Needs level 28.
- **viewer-react:** right-click a geospatial shape. `GeoPropertyMenu` (exported, with the pure `geoShapeMenuRows`, `geoShapeLine` and `geoShapeOf`) is the menu of one shape: the twin, the property line and the Geospatial submenu's row for that shape, for a Multi* part the Edit of that part, Add part and Remove part, then Properties; while a draw is up it offers Done and disables the rest. `ViewerPage` renders it on the viewer's `geoContextMenu` from `geoPropertiesFor`, or passes the message to `onGeoContextMenu` (viewport px) when the host sets it; `TwinViewerHost` gains `onGeoContextMenu`. `GeoProperty.parts` carries each part's vertices, so a part edits in place.
- **TypeScript SDK:** the org bindings gain the `get_service_logs(service_id)` procedure and the `ServiceLogBuffer` type. Service logs moved to the private `service_log_buffer` table, and the procedure returns a service's last 100 lines, as `{success, data: {lines}}`, to an OrgAdmin only; anyone else gets `This operation requires OrgAdmin role`. The **Admin > Services** detail dialog reads it while its Deployment tab is open.
- **viewer-react:** Multi* geospatial properties as lists of parts, each drawn or edited with the single-shape tool of its kind, so the viewer needs nothing new. The Geospatial submenu's MultiLineString and MultiPolygon rows are enabled ("Add" draws a new part), and a MultiPoint row picks a new point through `onPickGeoPoint`; `GeoProperty.partCount` gives the row its "· 2 parts". `GeoDraw.part` names the part a draw targets, and `ViewerPage` then writes the whole value with that part set on each gesture and on finish. `geoShape` adds `partKindOf`, `partValues`, `withPart`, `withoutPart` and `storedGeoValue`.
- **Agent SDK:** `isUnfinishedReply(text)`, true for an agent chat message that holds no answer: the `...` placeholder of `streamChatReply`, or the note that `subscribeToChatMessages` writes over a placeholder whose turn died with the process (see Fixed). Code that pairs questions with answers from the chat history skips both.
- **Agent SDK:** `BaseAgentConfig.turnDeadlineMs`, a turn deadline. A chat turn still running that long is aborted, model request included, and `streamChatReply` replaces its reply with "I could not finish this answer. Please ask again." (on the non-streaming fallback, a second message), so the user can ask again and the session's next message runs. It counts once in `turnStalls`. Off by default (`0`). Turbot sets `360000` (6 minutes).

### Changed

- **Core module, MCP server:** `undo_edit` lets any project Writer undo any edit; before, only the original actor could. The Undo row is journaled under the caller, and the conflict rule (only the latest live edit on a target) is unchanged. A redo of a twin creation is refused. The webclient offers a confirmed **Revert** on other people's edits to project and org admins only, and the Agent SDK's `agentUndo` tools still undo only their own chat's edits.
- **Core module:** when a model gains telemetry (`add_model_telemetry`, or a re-import that adds telemetry), existing twins of the model, its submodels and models that use it as a component schema get the telemetry links too. Auto-linking also dedupes on telemetry name and component, so a renamed stream no longer gets a second default link.
- **Telemetry module:** OpenAPI import creates GET endpoints enabled; POST, PUT, PATCH and DELETE still arrive disabled.
- **viewer-react (breaking):** `RelCreationPanel` is one form, so the relationship and the target can be picked in either order. `RelCreationModeState.step` is `'selectTarget' | 'preview'` (no `'selectRelationship'`), `onSelectRelationship` and `onSelectTarget` take `null` to clear, `onBackToSelectRelationship` and `onBackToSelectTarget` are gone, and `relWizardOptions(rels, chain, twins, mode)` returns the relationships and targets each pick leaves.
- **Org module:** the public `service_log` table is always empty. Before, every connection to the org database could read every service's log lines from it, a self-signed one with no role included. It stays in the schema so that older bindings, which subscribe to every org table, still connect; read logs with `get_service_logs`. Lines written before the update stay in the table's history, readable with a `temporal:read` token: rotate any secret that ever appeared in a service log.
- **Python SDK, MCP server:** `upload_asset` skips the upload and registers the answered `blob_path` when `get_asset_upload_url` answers `{"exists": true, "blob_path": ..., "blob_owner": ...}` with no `url`. The webclient and launcher uploads do the same. No asset module answers that yet. A coming asset module change will answer it for a blob path that a row of the module already references. Blob paths are content-addressed, so the stored blob is the one you would have uploaded. A program that calls `get_asset_upload_url` or `get_asset_upload_urls` itself should handle such an answer the same way: skip the upload and call `register_file` with the same `blob_path`.

### Fixed

- **TypeScript SDK, MCP server:** `ConnectionManager` no longer marks a module fatal ("connection closed by the SDK (no reason reported)") when it closes its own replaced connection, as `updateToken`, `manualReconnect` and `switchModules` do. Before, after a token refresh or an org switch every module showed `fatalError` while connected, a module whose next attempt failed stopped retrying, and `hasFatalError()` stayed true. Each connection attempt now starts with `fatalError` cleared.
- **MCP server:** the schema-drift line of `get_connection_status` names the fix that applies: update to the newer plugin, update a source checkout, or, on the newest plugin, wait for the next release (the instance's modules changed after it). Before, it always said to update the plugin and called the instance older.
- **TypeScript SDK, MCP server:** `undoEdit` and the `undo_edit` tool report the server's reason when `undo_before_state` refuses, instead of a bare failure.
- **TypeScript SDK, Rust connector:** the log redaction of a service's shipped lines also masks names with a prefix (`OPENAI_API_KEY=`, `DB_PASSWORD=`, `client_secret=`, `AccountKey=`) or that end in `_KEY` (`SECRET_KEY`, `AWS_SECRET_ACCESS_KEY`, `SharedAccessKey`), `PWD=` and `PASSPHRASE=`; single-quoted and spaced values (`{ password: 'hunter2' }`, `password="a b c"`); a Rust `Some("...")`; any `Authorization` or `Proxy-Authorization` scheme; the password in `scheme://user:password@host`; and a bare `sk-` key. A quoted value loses both quotes. The connector redacts before a line leaves the process; before, it shipped lines verbatim. Redaction is best effort: never log a secret on purpose.
- **Agent SDK:** `ResponsesChatModel` passes the call's abort signal to the OpenAI request, so aborting a turn also ends a model stream that stalled after its response headers. The OpenAI client's own timeout stops once the headers arrive.
- **Agent SDK:** an agent answers a chat message that arrived while it was down, deploying or reconnecting. `subscribeToChatMessages` reacted only to new rows, so a message already in the subscription when the agent started got no answer. Now, when it starts, the agent answers the newest unanswered human message of each session from the last 15 minutes, once. On the first start of a process it also replaces a `...` placeholder that is still the agent's last message in its session with "I could not finish this answer. Please ask again." A placeholder that the agent's answer follows as a second message stays as it is.
- **Org module, asset module:** deleting a project now also deletes its assets, its renders and conversion jobs, and every asset grant on it, and removes its members and pending email invites from the server modules that receive project membership. Before, they stayed, and a project created again under the same name got them back. Until that cleanup has run, the name cannot be used for a new project: about 15 seconds, plus one second per member for each server module that receives project membership, and up to 24 hours while a module it calls is unreachable or not yet updated. The org queues it as a `DropAssetScope` row in its role propagation, which calls the new asset module reducer `drop_asset_scope` (admin service only, and in the SDK's `DEFAULT_BLOCKED_REDUCERS`); on an instance whose asset module does not have it yet, the row is retried for 24 hours. The asset module then deletes, in the background, the project's stored model files that sit in the org's own storage folder and that no other asset uses: the first 200 when the cleanup runs, then 200 every 20 seconds. Files uploaded from the browser are stored there. These stay in storage: files in the older shared layout, which has no org folder and is still written today by the launcher (also for converted files), until an operator's storage sweep removes them (no fixed schedule); and thumbnails, 3D Tiles, render images and a file whose delete fails, which nothing removes yet. A project deleted before this release keeps its assets.
- **MCP server:** `upload_asset` stores the file in the org's own storage folder (`{blob_owner}/whole/...`), as the webclient and the Python SDK do, and gives the rendition the category of its format, as the launcher and the webclient do: IFC and BIM are BIM, a pak is a Pak, an image (png, jpg, jpeg, svg, webp or icon) is an Icon, and any other format is a 3D model. Before, it wrote the older shared layout (`whole/...`), which deleting a project does not reclaim, and made every rendition a 3D model, so an uploaded IFC file was missing from the Assets page's BIM filter. An org that has no storage folder yet still gets the older layout.

## [0.6.0] - 2026-10-16

### Added

- **viewer-react:** the shared menus a host's lists, graph and map use to match the viewer: `TwinContextMenu`, `ModelContextMenu`, `MenuHeader`, `MenuSubmenu`, `twinMenuItems`, `modelMenuItems` and the `MenuAction`, `MenuSubItem`, `TwinMenuActions`, `ModelMenuActions` types.
- **viewer-react:** the Create relationship wizard as `RelCreationPanel` (`RelCreationModeState`, `RelCreationPanelProps`) with `relationshipsForModel` and `validTargets`; `usePendingTwins({ coreConn, notify, onFocus? })` for draft-twin staging; `RelationshipFilter`, the Visibility panel's Relationships section; and `ViewerPage`'s `drawBar` prop (`false` with a controlled `draw` lets the host render the Cancel / Finish bar, finishing with `finishDrawPath`).
- **Telemetry module:** the `replace_openapi_spec(spec_id, name, spec_json)` reducer replaces a spec in one transaction. On a parse failure the old spec, endpoints, mappings and credentials stay; credentials of regenerated endpoints are deleted.
- **viewer-react:** live geo edits. With a level 27 viewer `ViewerPage` writes a geospatial property after every completed draw gesture (`pathChanged`), as it writes a finish but with the tool left up, so every client sees each change at once; a finish the last gesture already wrote is not written again. The page's bar for a property draw says Done instead of Cancel. `onPathChanged(msg, written)` on `ViewerPage` notifies the host after each write is sent (`written` settles with it), and on `TwinViewerHost` passes the raw report. `TwinViewerHost` no longer re-sends a `drawPath` edit whose path equals the one the viewer last reported (`geoShape.pathKey`), so a host that passes back what it wrote re-arms nothing.
- **Viewer protocol:** the armed draw tool posts `pathChanged { kind, coords }` after every completed gesture, in the `pathDrawn` shape: in edit mode after a drag ends (a midpoint insert is its drag) and after a removal, in new mode after each click once the path is valid. Mid-drag positions are never sent, and `pathDrawn` on finish is unchanged. A host that writes each one lets every client follow an edit live. Needs level 27.
- **Viewer protocol, viewer-react:** `select` takes `reveal: true`, which selects a twin without flying or zooming: the camera turns in place to face the twin only when it is outside the view, in every camera mode (in orbit the twin also becomes the pivot). `select(twinId, { reveal: true })` on the `TwinViewerHost` handle sends it, and against a viewer below level 26 sends `setSelection` instead, which selects without moving the camera. Needs level 26.
- **Viewer protocol, viewer-react:** `pendingTwins` takes `at`, a geodetic point per draft (`{ id, latE7, lonE7, elevMilli }`), and the viewer puts that draft's placeholder there instead of in its row near the scene centre. A host that stages drafts in another view, such as a map, shows them in 3D where they will be created. `setPendingTwins(ids, at?)` on the `TwinViewerHost` handle sends it. Needs level 25; an older viewer ignores `at`.
- **viewer-react:** `pendingTwins` on `ViewerPage`, a draft list the host owns (a `usePendingTwins` result). The viewer stages its model drops there, shows every draft in it as a placeholder and renders no draft panel of its own, so a host with several drop targets keeps one list and one `PendingTwinsPanel`. Without the prop the page keeps its own drafts, as before.
- **TypeScript SDK:** `haversineMeters(lat1, lon1, lat2, lon2)`, the great-circle distance in metres, exported from the package root.
- **viewer-react:** `upsertProjectSurface(coreConn, existing, input, allRows)` adds a terrain surface to a project or sends a stored one again. A field the input leaves out keeps the stored surface's value, so a re-send changes only what it names. A new surface goes on top of the stack, shown, not ground and not clipping. The viewer's pin alignment, drawn footprint and Move surface dialog use it.
- **TypeScript SDK:** `RolePropagationAction.EraseUserMemory`, a new last action in the org module's `role_propagation_log` (see Fixed).
- **Python SDK:** `turbotwin.assets.request_ingestion` takes the `"inspect"` operation. It lists the layers of a CAD source rendition as the `import/inspect` metadata of that rendition's current version, and it produces no rendition. It needs an asset module on your instance that knows the operation; an older one refuses the request.
- **Agent SDK:** `BaseAgent.callerMemoryConnections()`, which returns the asking person's own connection to the memory module, signed in with their relayed token. The agent asks for it at the start of a turn in a direct message with that person, and user notes are read and changed only over that connection. `ProjectConnectionPool.acquire` with `{ core: '', memory: '{org}-agents' }`, on a separate pool from the one holding project connections, opens such a connection, and the memory module is its only database.
- **TypeScript SDK:** the asset bindings gain `set_rendition_import_settings`, which stores how the converter reads a source rendition (coordinate system, origin, unit and layers), and the `my_asset_import_settings` view, which shows those settings to readers of the asset's scope. The default asset subscription of `ConnectionManager` leaves the view out, so it still connects to an instance whose asset module does not have the view yet.

### Changed

- **Telemetry module (breaking):** `test_rest_endpoint` is a procedure that returns its result (`{ success, data: { status_code, body_preview, extracted_values }, error }` as JSON) instead of a reducer that logged it. It needs the Writer role and writes nothing; `rest_test_schedule`, `execute_test_endpoint` and the `polling_id = 0` log rows are gone, so clients on older bindings lose the test call.
- **Telemetry module:** an OpenAPI integer without `format: int32` is detected as `int64` and mapped as Long, and an Integer mapping refuses a value outside the 32-bit range instead of wrapping it. Query parameters and the API-key query key are percent-encoded, and a `[*]` series without an event-time path writes only its last element.
- **Telemetry module:** disabling an endpoint pauses its Running polling sessions, and enabling it does not resume them. `update_rest_endpoint` deletes stored credentials when the auth type or the request origin changes.
- **Agent SDK:** every turn logs the planner's picks and one line per tool call with its arguments and result, each clipped to 200 characters.
- **Agent SDK:** `call_reducer` (from `createReducerRegistryTools`) runs at most 10 reducers in one turn. The 11th call in the same turn runs nothing and returns a refusal that sends the user to Import Studio, because more rows than that are a bulk write. A turn is one agent context (one chat reply); a call outside an agent context is not counted.
- **Agent SDK:** a stalled turn (`turnStallWarnMs`) and a chat turn that ends with no reply text, or with only whitespace, no longer add to `errorsCount`, which **Admin > Services** reads for its health label, so a chat user cannot turn that label red. They count in two new optional `AgentStatus` fields (and so `GET /agents`), next to `breakerTrips` and `budgetHalts`: `turnStalls` (1 per stall) and `emptyReplies`. Both still log an error line. The fields are additive: a client that does not know them ignores them. The **Admin > Services** detail dialog shows them in a neutral colour next to the error count.
- **TypeScript SDK, Agent SDK, MCP server, Claude Code plugin:** `turbotwin-sdk` no longer depends on `undici`. It uses the global `WebSocket` of Node.js 22 or newer (and of browsers), and importing it no longer replaces `globalThis.WebSocket` with undici's. On a runtime that has no global `WebSocket` (Node.js 20 or older), importing `turbotwin-sdk` now throws an error that says so. Before, `undici` supplied the `WebSocket` there. The getting-started page now says Node.js 22+, as `engines` already did.
- **Rust crate `shared-org-auth`:** a Server Module with no admin seat now admits only its `org_module_user` rows. Before, `verify_org_membership` fell back to permissive rules for it. The seat is seeded only at `init`, so your module's `init` must call `shared_org_auth::seed_admin_on_init`; a database published without that call needs a fresh publish with `spacetime publish --delete-data`. See [Wire the connection gate yourself](guides/server-modules.md#wire-the-connection-gate-yourself).

### Fixed

- **Telemetry module:** errors stored in the public `rest_polling.last_error` and `rest_poll_log.message` have URL query strings replaced with `<redacted>` and credential secrets scrubbed, and `execute_rest_poll` runs only from the scheduler; a direct client call is ignored.
- **TypeScript SDK, MCP server:** when an org database refuses a login, the module's `connectionError` now gives the database's own reason, for example `{org}-agents refused this login: Connection rejected: JWT org_id '…' != expected '…'`. Before, the server closed a refused connection with no reason, so `ConnectionManager` only retried and logged no error. After a refused attempt it now asks the database once over HTTP for the reason. `get_connection_status` now shows `connectionError` for a module that is not connected, and `fatalError`.
- **Python SDK:** `turbotwin.assets.upload_asset` works again on a server whose asset module names enum variants in camelCase. It sent the category as `Model3D`, which the codec and the server refuse (`unknown variant 'Model3D'`); it now sends `model3D`.
- **Core module, `update_twin_property` (MCP server and Agent SDK):** a number or boolean property is now written. The tool sends the value as text, and the core module dropped text for those types while the tool reported success. A JSON property update (`update_twin_properties_from_json`, `update_twin_from_json`) now fails and changes nothing when it cannot write every property it names, so the tool returns an error that names the property and the reason: an unknown name, a value that does not fit its type, or part of an array, map or object value that does not fit. An unknown name no longer appears in the edit history as a change. Integers outside their type's range are refused instead of wrapped. Bulk imports keep skipping a value that does not fit, with a warning.
- **Org module, agents module:** removing a person from an org now erases their private agent notes (the `user:` scope of the agents module, `/memories/user/`). It covers an org admin's `remove_admin_user` and the WorkOS `organization_membership.deleted` event, which ends in it; a WorkOS `user.deleted` event covers the person's mapped org and the public org. Before, the notes stayed for good. The erase is queued as an `EraseUserMemory` row in the org's role propagation and retried for 24 hours, so on an instance whose agents module is older than 0.5.0 it waits for the module. A person removed before this release keeps their notes. Org and project notes are shared and stay.
- **Agent SDK, agents module:** only the person a user note (`/memories/user/`) is about can read it, or an agent that uses that person's own sign-in. Before, the agents module gave every person's notes to every agent service in the org with memory access, and only the agent's own code kept them to a direct message. Now the module gives a user scope only to that person's identity, and an agent's own connection gets the org and project notes. In a direct message, an agent reads and changes the person's notes with their own sign-in, through `callerMemoryConnections()`. An agent that does not override it, or a sign-in that does not arrive within 5 seconds, leaves user notes unavailable: the `memory` tool and the `## Memory` section say so, and the turn goes on. `agent_memory` in the MCP server works as before.

## [0.5.0] - 2026-10-13

### Added

- **Viewer protocol, viewer-react:** `flyAlongPath`, a spline fly-through along a path of geodetic points for guided tours (one command for a whole drift or haul road, altitudes flown as authored), with `flyAlongPath(opts)` on the `TwinViewerHost` handle. Additive on level 7.
- **Viewer protocol:** `drawPath` takes `capture: 'ground' | 'camera'`. With `'camera'` each click drops a waypoint at the viewer camera's own position, so an underground path can be authored at drift level where there is no ground to pick. Omitted stays `'ground'`.
- **Agent SDK:** `createMemoryTool(connections)`, one `memory` tool (`view`, `create`, `str_replace`, `delete`) over notes in three directories: `/memories/org`, `/memories/project` (the project the asker has open) and `/memories/user` (the asker, only in a direct message with them). Org admins change org notes; org admins and the project's admins and writers change project notes (an agent in no project proves a writer with the tool's `canWriteProject`). Project notes are read only by people who may see the project (`canReadProject`, on `BaseAgent` and the tool, for an agent in no project), and user notes only in the direct message between that person and the agent. Each turn's prompt gets a `## Memory` section with the notes the asker may see.
- **MCP server, Claude Code plugin:** `agent_memory`, the notes the org's agents keep (what Turbot remembers), as the logged-in person sees them: read the org notes, and read and change your own notes for the agents under `/memories/user/`. Org and project notes change through Turbot. It is separate from Claude Code's own memory. `/handoff` now reads the agent's notes from the bundle first. Needs the agents module from this release on your instance; until then the tool says agent memory is not available yet.
- **Agent SDK:** a handoff bundle from `handoff_to_claude_code` carries the notes the person asking could see in that turn as `artifacts.memory`, one `{ scope, path, content }` per note. User notes are included only from a direct message with that person. A bundle may now hold 32 KiB (summary and artifacts together), up from 8 KiB.
- **TypeScript SDK:** `runMemoryCommand` and its helpers (`ensureMemorySubscription`, `memorySubscriptionReady`, `readMemoryFiles`, `validateMemoryScope`, `validateMemoryPath`): the `/memories` tree that both the agent `memory` tool and `agent_memory` run.
- **Agent SDK:** `BaseAgentConfig.turnStallWarnMs`, a log-only watchdog for streamed chat turns (`queryStream`, and the streaming path of `streamChatReply`). It is off by default (`0`): an agent turns it on by setting an interval in milliseconds. Turbot sets `180000` (3 minutes).
- **Viewer protocol:** `setPlaybackSpeed { factorMilli }` runs all timed camera motion (fly-to, `flyAlongPath`, orbit, look, focus) and the free camera at `factorMilli / 1000` times normal speed: `1000` is normal, `2000` twice as fast, `500` half as fast. The viewer clamps it to 0.1 to 8 times; `0` changes nothing. The speed applies to the whole viewer and holds until the next `setPlaybackSpeed`; a new session starts at normal speed. It paces only what the viewer renders, so a host that times its own narration scales that timing by the same factor. Needs level 24.
- **viewer-react:** `pickPoint` and `onPointPicked` on `TwinViewerHost` and `ViewerPage`. While `pickPoint` is `true`, a left click answers `onPointPicked` with the snapped WGS84 point (`pointPicked`, level 6) instead of selecting a twin. The host owns the switch: the viewer never turns it off.
- **Docs:** `example/mining-site.json`, a second example graph: an open-pit mine with 11 twins over 7 models, where the other six models build on one base model, the haul and maintenance trucks through a vehicle model.
- **Viewer protocol, viewer-react:** `finishDrawPath` (level 21) commits the armed draw tool's path from the host, exactly as `Enter` does; `drawPath { enabled: false }` still cancels. `ViewerPage` shows Cancel and Finish buttons while a path or footprint is drawn. `OverlayStyle.straight` (level 21) draws an overlay's vertices as given, without smoothing.
- **Viewer protocol, viewer-react:** `setSurfaceVisibility { hidden, shown }` (level 22) and `setLayerVisibility { hidden, shown }` (level 23) show and hide terrain surfaces and background layers in this viewer only, over the project defaults. Each message replaces both lists, and nothing is written to the database. The `TwinViewerHost` handle has `setSurfaceVisibility(hidden, shown)` and `setLayerVisibility(hidden, shown)`.
- **TypeScript SDK:** the core table `project_surface_client_state` and the reducer `set_project_surface_client_state`: a surface's default visibility for one kind of client (`"web"` or `"unreal"`). A surface with no row for a client kind follows its `enabled`.
- **viewer-react:** `canSetDefaults` on the viewer host value shows the Layers panel's Defaults dialog, which sets what every viewer sees by default. It is `false` unless the host sets it, and it only hides the dialog: the reducers behind it accept any writer. `CameraPanel` and `CAMERA_MODE_ICON` are exported, and `ViewerBuiltInPanel` has `'camera'`.
- **Agent SDK:** `createSkillTools(dirs)`, one `read_skill` tool over the markdown skills and pages in those directories, with the index in its description, plus `loadSkills`, `parseFrontmatter`, `SKILL_PAGE_LIMIT` and `SkillEntry`. Also `CALLER_READ_REFUSAL`, what a caller-scoped read tool returns when it cannot resolve the asker's project.
- **TypeScript SDK:** `ChatMessageRow`, the row type of `my_chat_messages`.
- **TypeScript SDK:** the multiplayer reducer `cmd_fly_along_path` and `CommandType.FlyAlongPath`. The waypoints travel in the new `path` column of `player_command_event`.
- **TypeScript SDK:** the multiplayer procedures `remove_managed_session_participant` and `replace_managed_session_participant`, and the core reducers `set_model_asset_binding_scoped` and `set_twin_asset_binding_scoped`.

### Changed

- **Agent SDK:** with `turnStallWarnMs` set, a streamed turn that produces no planner, model or tool output for that long now logs a `turn stalled` error, with the last graph node and any tool call it asked for. The line repeats every interval while the stall lasts, 10 lines at most, and each stall adds 1 to the agent's `errorsCount`, which **Admin > Services** shows as errors. The first output after a stall logs a `turn resumed` line. The watchdog never stops the turn. Only text tokens and whole messages count as output, so set an interval longer than your agent's tool calls, reasoning or streamed tool-call arguments can stay quiet.
- **Agent SDK:** a chat turn that ends with no reply text, or with only whitespace, now logs an error and adds 1 to `errorsCount`, whether or not `turnStallWarnMs` is set.
- **TypeScript SDK, Agent SDK, MCP server:** the table tools (`list_tables`, `get_table_info`, `query_table`, `search_tables`) never list or return `my_memory_files`. Read notes with the `memory` tool or `agent_memory`, which show only what the person asking may see.
- **Viewer protocol:** heights are orthometric metres in the project datum (above the geoid, roughly mean sea level) in both directions, the datum of the default terrain, the project origin and twin rows. The protocol docs said WGS84 ellipsoidal heights. Values for basemap, surface and twin hits do not change. Google Photorealistic 3D Tiles and other ECEF tilesets now meet the terrain: before, they drew off by the local geoid separation (about 29 m at one site). A pick on such a tileset now answers in the project datum too, and its `datum` label stays `'ellipsoidal'`. A twin placed earlier by clicking those tiles keeps its old height, off by that separation.
- **viewer-react:** the Layers panel's switches for surfaces and background layers act on this viewer only, for the session, and read-only users can use them too. Turning on an imagery, terrain or Google 3D Tiles layer turns off the others of its kind in this viewer. Project defaults are set in the Defaults dialog. The layer opacity slider is gone: no viewer ever drew it.
- **viewer-react:** the camera panel opens in the rail flyout like the other tools, every rail control has a tooltip, hovering a surface row outlines its footprint, and the context menu says Orbit instead of Follow for a Static twin.
- **MCP server:** `link_model_asset` and `link_twin_asset` send the asset's scope, and the core refuses an asset scoped to another project: only this project's assets and the org's shared ones can be linked. The result has `asset_scope`.
- **Claude Code plugin:** the status line reads `TT <host> · N/M modules`, plus any login or schema problem. The org and project show only in the band's TT row, which has the Change button.
- **TypeScript SDK:** the bundled SpacetimeDB SDKs are 2.11.0, up from 2.10.1. A generated reducer call that leaves out a string argument now throws a `TypeError`; 2.10.1 sent `""`. `ReducerRegistry.call()`, behind the `call_reducer` tools, still sends `""` for a left-out string.
- **Agent SDK:** depends on `@modelcontextprotocol/sdk` `^1.32.1` and `zod` `^3.25.76`. Before, `@modelcontextprotocol/sdk` was pinned to 1.22.0 through an `overrides` block, which is gone.

### Removed

- **MCP server, Claude Code plugin:** the agent-memory tools `form_factual_memory`, `form_experiential_memory`, `recall_factual_memories`, `recall_experiential_memories`, `recall_session_context`, `recall_shared_knowledge`, `submit_feedback`, `agent_reinforce_memory` and `agent_deprecate_memory`, and the `/tt-memory` command. The memory module no longer has the tables behind them. `get_handoff_bundle` stays.
- **Agent SDK:** `SpacetimeCheckpointSaver`, `createMemoryTools`, `autoRecallContext`, `BaseAgent.getSessionMemory` and `sharesLearnedPatterns`, and the types `CheckpointConnection`, `CheckpointConnectionSource`, `MemoryType`, `MemoryToolsOptions`, `FactualCategory` and `ExperientialCategory`. Use `createMemoryTool` for notes. Conversation state stays in process (`MemorySaver` unless you pass `checkpointer`); a thread with no state is rebuilt from the session's last 20 chat messages before the one being answered.
- **Agent SDK:** `WorkingMemory.summarize()`, `WorkingMemory.getAll()` and the `priority` option of `WorkingMemory.set()`.
- **TypeScript SDK:** the handlers behind those tools (`formFactualMemory`, `formExperientialMemory`, `recallFactualMemories`, `recallExperientialMemories`, `recallSessionContext`, `recallSharedKnowledge`, `submitFeedback`, `reinforceMemory`, `deprecateMemory`, `categoryToTag` and their `*Args` types) and the `FactualMemoryRow` and `ExperientialMemoryRow` types.
- **Agent SDK:** import mapping: `ImportMappingService`, `createImportMappingLlm`, `DEFAULT_IMPORT_MAPPING_MODEL`, `buildMappingPrompt` and `OrgImportMappingListeners`, with their option types. They are no longer part of the Agent SDK.

### Fixed

- **Agent SDK:** each turn sends the system prompt once. Before, every stored turn kept its own copy in the thread, so the model input grew by one system prompt per turn. The static prompt now leads every request (a stable prompt-cache prefix), and the per-turn part (live context, memory, time) comes just before the question.
- **Agent SDK:** `tts.model` in `turbotwin-agent.json` or `SERVICE_CONFIG_JSON` accepts every model the runtime accepts: `tts-1`, `tts-1-hd` and `gpt-4o-mini-tts`. Before, a config that named `tts-1-hd` or `gpt-4o-mini-tts` failed at load. The new exports `TTS_MODELS` and `TTS_VOICES` list the models and voices a config may name.
- **TypeScript SDK:** when the new database refuses a `ConnectionManager.switchModules` call (for example, a project the user has no role in), the old database's connection no longer stays under that module's name. Before, every reader of the module kept getting the old database's rows as if they were the new one's. The module now has no connection until a connect succeeds.
- **Agent SDK:** `navigate_route` accepts only an in-app path: one that starts with exactly one `/` and has no control characters or backslashes. Before, a path such as `//example.com` or `https://example.com` went to the web client as a navigation directive. The web client also refuses to leave its own origin.
- **Import core:** `dtdlModelsFromNormalized` gives each relationship `properties: []`. Before, the field was missing, so `add_models` failed with `Cannot read properties of undefined` on any model that has a relationship.
- **viewer-react:** in the Add layer dialog, long descriptions no longer run under the Add button.
- **MCP server, Agent SDK:** the MCP chat tools and the Agent SDK chat-history tools name the sender of each message. Before, every message from another person showed as `Unknown` (MCP server) or `User` (Agent SDK).
- **viewer-react:** `TwinViewerHost` reports a boot timeout after 30 s without boot progress, not 30 s after mount, so a slow connection no longer shows "failed to initialize" for a viewer that then loads. A viewer on another origin sends no progress and keeps the plain 30 s.
- **viewer-react:** `TwinViewerHost` lets the viewer frame write to the clipboard (`clipboard-write`), so the viewer's copy buttons also work when the viewer is on another origin.

## [0.4.2] - 2026-10-05

### Changed

- **MCP server, Python SDK:** browser login (`--browser`, and `turbotwin login`) now sends the redirect `http://127.0.0.1:<port>/callback` instead of `http://localhost:<port>/callback`. A WorkOS production environment accepts plain `http` only on `127.0.0.1`. If you use your own WorkOS client, register the `127.0.0.1` entries (ports 9876 and 9877 for the MCP server, 9878 for the Python SDK) before you update.

### Fixed

- **MCP server:** every reducer and procedure call now gives up after 30 seconds. This includes `call_reducer`, the write tools (alerts, channels, imports, assets, sessions, chat, camera) and the read tools that call a procedure, such as `list_projects` and `query_chat_history`. Before, a call that was in flight when the connection closed (for example, while the server restarted) never returned, and the tool hung until Claude Code stopped it. A timeout does not mean the call failed: the server may still have run it, so check before you retry a write.

## [0.4.1] - 2026-10-04

### Changed

- **TypeScript SDK:** the platform bindings no longer have the views `all_orgs`, `all_platform_users`, `all_provision_logs` and `all_workos_user_mappings`. Call the procedures `listOrgs` and `listProvisionLogs` instead. They answer only when the token of that call belongs to a platform operator, and return nothing to anyone else.
- **MCP server and Python SDK:** the platform org list now comes from the `list_orgs` procedure. For platform operators, `list_available_orgs` and `switch_org` by org name need this release. `switch_org` by org id works on every version.
- **Claude Code plugin:** the target pane is a tree. Click a section to open or close it, and click an item to pick it. ← and → open and close a section, and ↑ and ↓ move without opening one.

### Fixed

- **Claude Code plugin:** a click in the target pane lands on the row under the pointer. Before, it could pick the row above.
- **MCP server:** a switch to another platform account refreshes that account's token first. Before, a token in its last minutes could fail the switch. When the org lookup fails, the message now says why.

## [0.4.0] - 2026-10-04

### Added

- **Claude Code plugin:** a status line, a band above the prompt (your viewer's focus with camera buttons, where Claude works, alerts, your edits) and a target pane to switch platform account, org and project, plus `/tt-sign-in`, `/tt-edits`, `/tt-watch` and `/tt-ui-setup`. They need a Claude Code with plugin hooks; without it the plugin works as before. The UI refreshes only through read tools you allow, so it never opens a permission dialog on a timer: run `/tt-ui-setup` once and add the rules it prints. See [Claude Code UI](claude-plugin/installation.md#claude-code-ui).
- **MCP server:** `list_my_orgs` and `find_my_viewers`, and `get_connection_status` reports `presenceId` (your own viewer, for camera calls that move only your camera).

### Changed

- **Agent SDK:** every reducer and procedure call an agent makes on the chat path now gives up after 15 seconds. This includes `BaseAgent.callReducer`, which then returns `false`, and the `call_reducer` tool. Before, a call on a connection that closed mid-turn never settled, and the agent stopped answering until it restarted. A timeout does not mean the call failed: the server may still apply it, so check before you retry a write.
- **Import core:** `xlsx` now comes from SheetJS's own build (0.20.3), which clears two high-severity advisories in the npm release. On Node, legacy `.xls` files in a non-1252 codepage need the codepage table: import `turbotwin-import-core/dist/xlsx-codepages.js` once.
- **Viewer protocol:** send `auth` again every time your access token refreshes, not only after `ready`. The viewer reconnects its connections with the last token you sent, and it no longer retries with one that is more than a minute past its `exp`: it waits for your next `auth`. Send it before the token expires: a reconnect with an expired token fails, and a telemetry connection that failed stays down until the viewer reloads. `TwinViewerHost` and `ViewerPage` in viewer-react send it whenever their `token` prop changes, so pass your current token and re-render when it refreshes.

## [0.3.0] - 2026-09-28

### Added

- One release version across every SDK component. Each release is tagged
  `v<version>` in the SDK repository.
- The Claude Code plugin installs from the TurboTwin SDK plugin marketplace,
  with the MCP server bundled inside it. Requires Node.js 22 or later.

  ```bash
  claude plugin marketplace add Arvikasoft/TurboTwin-SDK
  claude plugin install turbotwin@turbotwin
  ```

- Log in by instance URL: `/tt-login --url <your instance URL>`. The login uses
  a device code, so it also works over SSH and in containers. Each instance
  gets its own login profile.
- `/tt-status` shows the installed version and whether an update is available.

### Changed

- **Breaking:** the MCP server has no built-in instance and no longer reads a
  `.env` file. Log in with `/tt-login --url <your instance URL>`. For headless
  use, set `STDB_TOKEN`, `STDB_URI`, `STDB_ORG` and `STDB_PROJECT` (the `.env`
  block from **Admin > Services**, which the server now reads as is) in the
  environment instead; see [MCP server configuration](mcp-server/setup.md#configuration).

### Not yet available

- The npm and PyPI packages are not published yet. Use the sources in this
  repository.
