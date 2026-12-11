# TurboTwin Unreal Engine Integration Guide

This guide walks you through integrating the TurboTwin plugin into your Unreal Engine project, from initial setup through connecting to SpacetimeDB and spawning digital twins in a geospatial scene.

## Prerequisites

| Requirement | Details |
|-------------|---------|
| Unreal Engine | 5.8. The plugin is built and tested on this version only |
| A C++ project and compiler | The plugin ships as source and is compiled with your project. Install Visual Studio with the C++ workload that [Epic lists for your engine version](https://dev.epicgames.com/documentation/en-us/unreal-engine/setting-up-visual-studio-development-environment-for-cplusplus-projects-in-unreal-engine). A Blueprint-only project becomes a C++ project when you add a C++ class in the editor (**Tools > New C++ Class**) |
| SpacetimeDB SDK | The `SpacetimeDbSdk` Unreal plugin (included in the SDK repository) |
| Cesium for Unreal | Optional. Needed only for the Cesium globe and terrain, and for streaming `3dtiles` renditions of your assets (install from the [Cesium website](https://cesium.com/platform/cesium-for-unreal/)). Without it, `3dtiles` renditions are skipped and the next loadable format is used |
| LiDAR Point Cloud | Optional. The engine's built-in `LidarPointCloud` plugin, needed only for `laz` and `las` point cloud renditions. Without it, those renditions are skipped and the next loadable format is used |
| Platform | Windows (Win64) |
| Git with [Git LFS](https://git-lfs.com/) | The plugin's binary assets are stored in Git LFS. Without it, a clone holds small pointer files in place of the assets |

The TurboTwin plugin also enables and depends on several built-in Unreal plugins: GeoReferencing, EnhancedInput, ScriptableToolsFramework, GeometryScripting, and optionally USDImporter and MeshModelingToolsetExp.

The plugin builds and runs without Cesium for Unreal and without LiDAR Point Cloud. Support for each is compiled in only when your `.uproject` file enables that plugin, see [Optional plugins](#optional-plugins). [Asset Formats](asset-formats.md) lists which formats need which plugin.

## Plugin Installation

To install the plugin from Fab, follow [Install the Plugin from Fab](install.md); its limits are in [Limits of the Fab Build](limits.md). The rest of this section adds the plugin from source.

There are three ways to add TurboTwin to your project. The git submodule (Method 1) is recommended, because an update is one git command and your repository records which SDK commit it uses.

### Method 1: Git Submodule (Recommended)

This method adds the SDK repository as a git submodule and uses Unreal's `AdditionalPluginDirectories` for plugin discovery. Run the commands in the root of your project repository.

**1. Add the SDK submodule:**

```bash
git lfs install
git submodule add https://github.com/Arvikasoft/TurboTwin-SDK.git SDK/TurboTwin-SDK
```

The plugin's binary assets are in Git LFS, so `git lfs install` comes first.

**2. Keep only the two Unreal plugin folders in the submodule:**

```bash
git -C SDK/TurboTwin-SDK sparse-checkout set --cone unreal-plugin unreal-spacetimedb-sdk
```

The rest of the SDK is not Unreal code, and Unreal must not scan it for plugins.

**3. Tell Unreal where the plugins are.** Add `AdditionalPluginDirectories` to your `.uproject` file. The path is relative to the folder of the `.uproject` file:

```json
{
    "AdditionalPluginDirectories": [
        "../SDK/TurboTwin-SDK"
    ]
}
```

This value fits the layout below, where the `.uproject` file is in a subfolder. If your `.uproject` file is in the repository root, use `"SDK/TurboTwin-SDK"`.

Your project structure will look like:

```
YourProject/
├── SDK/
│   └── TurboTwin-SDK/          # Git submodule (sparse checkout)
│       ├── unreal-plugin/       # TurboTwin plugin
│       └── unreal-spacetimedb-sdk/  # SpacetimeDB SDK plugin
└── UnrealProject/
    ├── YourProject.uproject     # With AdditionalPluginDirectories
    ├── Source/
    └── Config/
```

**On each new clone of your project,** get the submodule and set the sparse checkout again. The sparse checkout is a local setting: git does not store it in your repository.

```bash
git submodule update --init SDK/TurboTwin-SDK
git -C SDK/TurboTwin-SDK sparse-checkout set --cone unreal-plugin unreal-spacetimedb-sdk
```

**Updating plugins:** move the submodule to a release tag, then commit the new pin. The Unreal plugin is released with the SDK: each `v<version>` tag of the SDK repository holds the plugin of that release, and the changelog in that repository lists what changed. The `main` branch moves between releases, so pin a tag, not `main`.

```bash
git -C SDK/TurboTwin-SDK fetch --tags
git -C SDK/TurboTwin-SDK checkout v0.12.0   # the release you move to
git add SDK/TurboTwin-SDK
git commit -m "Update the TurboTwin SDK"
```

**When you must update:** a pinned plugin keeps working while your instance gets new features. It stops reading a table when an update of your instance changes the shape of that table: the log then shows a deserialization (BSATN) error for the table. Move to the newest release tag and rebuild.

Everyone else: after a `git pull` that brings a new pin, run `git submodule update SDK/TurboTwin-SDK`. The sparse checkout is kept. Or run `git config submodule.recurse true` once, and `git pull` does this for you.

### Method 2: Clone Without a Submodule

For a project that is not a git repository. You get the same layout and the same one-command update as Method 1, without a submodule. Run the commands in the folder of your `.uproject` file.

```bash
git lfs install
git clone --filter=blob:none --sparse --branch v0.12.0 https://github.com/Arvikasoft/TurboTwin-SDK.git SDK/TurboTwin-SDK
git -C SDK/TurboTwin-SDK sparse-checkout set --cone unreal-plugin unreal-spacetimedb-sdk
```

Replace `v0.12.0` with the release you want. Then add `AdditionalPluginDirectories` to your `.uproject` file, as in step 3 of Method 1, with the value `"SDK/TurboTwin-SDK"`.

To update, move the clone to a newer release tag and rebuild:

```bash
git -C SDK/TurboTwin-SDK fetch --tags
git -C SDK/TurboTwin-SDK checkout v0.12.0   # the release you move to
```

### Method 3: Manual Copy

For projects that prefer static plugin copies.

**1. Clone the [SDK repository](https://github.com/Arvikasoft/TurboTwin-SDK).**

**2. Copy the plugin folders into your project's `Plugins/` directory:**

- Copy `unreal-plugin/` to `Plugins/TurboTwin/`
- Copy `unreal-spacetimedb-sdk/` to `Plugins/SpacetimeDbSdk/`

```
YourProject/
├── Plugins/
│   ├── TurboTwin/
│   │   ├── TurboTwin.uplugin
│   │   ├── Source/
│   │   └── Content/
│   └── SpacetimeDbSdk/
│       ├── SpacetimeDbSdk.uplugin
│       └── Source/
├── Source/
├── Config/
└── YourProject.uproject
```

> **Note:** With manual copies, you must re-copy the plugin folders each time you want to update to a newer version of TurboTwin.

### Post-Installation (All Methods)

1. Add the TurboTwin plugins to your `.uproject` file's `Plugins` array (if not already present):

```json
{
    "Plugins": [
        {
            "Name": "TurboTwin",
            "Enabled": true
        },
        {
            "Name": "SpacetimeDbSdk",
            "Enabled": true
        }
    ]
}
```

#### Optional plugins

Add these entries to the same `Plugins` array only for the features you want. Leave an entry out, and the plugin is built without that feature: nothing else is needed to turn it off.

| Entry | Gives you | Install |
|-------|-----------|---------|
| `CesiumForUnreal` | The Cesium globe and terrain, and `3dtiles` renditions | From the [Cesium website](https://cesium.com/platform/cesium-for-unreal/) |
| `LidarPointCloud` | `laz` and `las` point cloud renditions | Nothing, it ships with the engine |

```json
{ "Name": "CesiumForUnreal", "Enabled": true },
{ "Name": "LidarPointCloud", "Enabled": true }
```

Rebuild after you add or remove one of these entries, because the support is decided at compile time. A twin whose asset has only a rendition that needs a plugin you left out shows only its marker, with no model, and the log names the format that could not load.

2. If your game module depends on TurboTwin classes directly, add the relevant modules to your `Build.cs`:

```csharp
PublicDependencyModuleNames.AddRange(new string[]
{
    "TurboTwin",
    "TurboTwinCommon",
    "STDBIntegration",
    "WorkOSAuth",
    "GeoreferencingHelper"
});
```

3. Regenerate project files and build.

## Plugin Settings

The plugin registers two panels under **Project Settings > Plugins**:

| Panel | Class | What goes there |
|-------|-------|-----------------|
| **TurboTwin** | `UTurboTwinSettings` | App-wide behaviour: twin actor defaults, visual models, camera, materials, icon clustering. The same for every project the build opens. |
| **TurboTwin Project** | `UTurboTwinProjectSettings` | The project the editor connects to: `InstanceURL`, `DefaultServerURL`, `DefaultOrganizationName`, `DefaultProjectName`, `WorkOSOrganizationId`, `WorkOSClientId`, plus the per-project class fallbacks (`ModelClassFallbacks`, `TwinClassFallbacks`) and `TwinVisualRegions`. |

Launch arguments override the connection values, so a packaged build needs no per-project ini. A launch from the webclient passes `-TurboTwinOrg=`, `-TurboTwinServerURL=` and `-TurboTwinWorkOSOrgId=`. An app's channel launch arguments can add `-TurboTwinProject=`, `-TurboTwinInstanceURL=`, `-TurboTwinWorkOSClientId=` and the other overrides. The plugin connects only to an `https`/`wss` server under `turbotwin.cloud`, or to `localhost`; it refuses and logs any other server URL. It also refuses a cleartext `localhost` URL when an HTTP proxy is set, and every URL when engine config weakens the websocket's TLS certificate check. In the editor, keep one ini per target under `Config/TurboTwinProfiles/` (a `[/Script/TurboTwin.TurboTwinProjectSettings]` section, written by the Auth panel's Export button) and switch with its Apply button.

### Connect the editor to your instance

The plugin knows two addresses. **Your instance URL** is the address of your TurboTwin web console, the page you sign in to (`InstanceURL`). The **server URL** is the server your twins come from (`DefaultServerURL`). They are different hosts, and one server can serve more than one instance, so the plugin cannot work out one from the other. A connection profile exported from the web console sets everything the plugin needs.

You do not type the connection values by hand. In the webclient, open **Project Config > Unreal Client** and press **Download** in the **Connection profile** row, under Unreal Editor development. Put the downloaded ini in `Config/TurboTwinProfiles/` of your Unreal project, press **Apply** for it in the Auth panel of the TurboTwin Editor tab, and sign in. The page shows the whole file as plain text. Some browsers block the download of an `.ini` file they cannot check: in that case press **Copy** and paste the text into a new `.ini` file in that folder. The profile carries the server URL, your instance URL, the organization, the project and the sign-in settings of your instance. Sign-in runs on TurboTwin's own identity provider, so you never create a WorkOS application yourself.

If you write the `[/Script/TurboTwin.TurboTwinProjectSettings]` section yourself, in a profile or in `Config/DefaultGame.ini`, copy all the values the page shows and do not stop at the server, organization and project. `WorkOSOrganizationId` is the one that signs you in to the right organization. Without it the sign-in names no organization, so a user who is a member of more than one can get a token for another organization, and the connection to your project can then be refused. `WorkOSClientId` can be left out when you set `InstanceURL`, as described below.

### Sign-in and your instance URL

The plugin has no built-in sign-in client: each instance has its own. At the first sign-in of a session the plugin reads it from `https://<your instance URL>/config.json`, and keeps it until the instance URL or the server URL changes. Set the instance URL under **Project Settings > Plugins > TurboTwin Project > Instance URL**, or in the ini in double quotes:

```ini
[/Script/TurboTwin.TurboTwinProjectSettings]
InstanceURL="https://your-instance.turbotwin.cloud"
DefaultServerURL="https://your-server.turbotwin.cloud"
```

You can paste the address with or without `https://`, and with a page path: the plugin keeps only the host. It reads the file only over `https` and only from a host under `turbotwin.cloud`, and refuses an `http://` address or any other host. The file names the server of the instance; when that is not your server URL, the sign-in stops and the message names both addresses, so you can correct the one that is wrong.

When the sign-in cannot start, the plugin says why and opens no browser:

| Message starts with | What to do |
|---|---|
| `Cannot sign in: ... the Instance URL ... not set` | Set the instance URL, or apply a connection profile. |
| `The Instance URL '...' is refused` | Use the `https` address of your web console under `turbotwin.cloud`. |
| `Could not reach your instance at ...` | Check the network connection and the instance URL. |
| `Could not get the sign-in settings of your instance (...)` | The address is not a TurboTwin web console, or its server is not your server URL: the rest of the message says which. |

The `WorkOSClientId` setting and the `-TurboTwinWorkOSClientId=` launch argument still win over the instance URL, and with either one the plugin reads no file. Use them to sign in without that request, for example on a machine that cannot reach the web console. An app started from the launcher gets the launch argument.

Put the server URL in double quotes, as the downloaded profile does: `DefaultServerURL="https://your-instance.turbotwin.cloud"`. Unreal reads `//` in a value without quotes as the start of a comment, so the URL is cut to `https:` and the plugin refuses it.

Until a profile is applied, the server, organization and project fields under **Project Settings > Plugins > TurboTwin Project** are empty. The plugin has no built-in instance to connect to: **Play** then shows `Cannot sign in:` with the settings that are not set, and does not open the browser.

Scene yaw, auto teleport and the terrain clamps are project data and have no ini field: set the scene yaw in the webclient under Project Config > Unreal Client, and the terrain clamps under Project Config > Project Location, in the Twin heights group (the web 3D viewer uses them too). Auto teleport has no control: every project teleports the player to its origin. All of them reach the Unreal client as the `Effective*` properties on `UTurboTwinSettings`.

## First run

No code is needed to see your twins in the editor: set the game mode, connect the project and press **Play**. The steps are in [First run](install.md#first-run) on the install page.

## After the first run

Your twins are on screen. These are the usual next steps, in the order most projects take them.

### 1. Move around

`TurboTwinGameMode` already uses the plugin's camera, so there is nothing to set up. Hold the right mouse button and move the mouse to look around, fly with `W` `A` `S` `D`, go up and down with `E` and `Q`, and change speed with the mouse wheel. `Escape` opens the menu, and its Controls page lists the keys of each camera mode. `H` hides and shows the HUD.

See [Camera System](camera-system.md) for the camera modes and for flying the camera to a twin from your own code, and the [Keybindings Reference](keybindings.md) for every key.

### 2. Give the twins a model

A twin with no model shows a default mesh. So does a twin whose asset has only formats your project cannot load, and the log names the format it skipped.

1. In the web client, open the project's **Assets** page and add the file with **New Asset**.
2. Pick the asset in the **Visual Asset** section when you create a model or a twin. An asset on a model is the default for every twin of that model. An asset on one twin wins over the model's.

A `glb` or `gltf` file loads with nothing more in your project. A heavy model belongs in a `pak`. [Asset Formats](asset-formats.md) lists every format, what your project must enable for it and its limits. [Visual Assets](../dtdl/turbotwin-extension.md#visual-assets) describes how an asset is bound to a twin or a model, and which assets a project can use.

### 3. Use your own actor for a twin

Twins spawn as `TTwinActor`. To spawn your own Blueprint or C++ class for a model or for one twin, set its class path as the `ueClass` of that model or twin. The class must derive from `ATwinActor`. This is stored with the project, so every Unreal app that opens the project spawns the same class: the class must exist in that app. See [UE Class Override](../dtdl/turbotwin-extension.md#ue-class-override).

To change the class for every twin that has no `ueClass`, set the two defaults under **Project Settings > Plugins > TurboTwin > Spawning**.

### 4. Use your own level

Twins spawn in whichever level is open when the session starts, so in the editor you open your level and press **Play**. Set the Game Mode on that level, or for the project, as in [First run](install.md#first-run).

- **Let the project choose the level.** In the web client, set **Startup map** under **Project Config > Unreal Client** to the package path of the level, such as `/Game/Maps/SiteA`. The app opens that level after it connects. With the field empty the app stays in the level it is in, or opens the plugin's empty level when that is the plugin's sign-in level. See [Which level the app opens](levels.md#which-level-the-app-opens) and [Set the project's startup map](level-paks.md#4-set-the-projects-startup-map).
- **Start from the plugin's empty level.** Copy BlankWorld into your project and build on the copy. See [Build your own level from BlankWorld](levels.md#build-your-own-level-from-blankworld).
- **Where the camera starts.** Save a view in the web client and make it the project's start view. See [Saved Views](../guides/saved-views.md).
- **Ground under the twins.** A drone survey or a designed surface is a surface of the project, not a twin. See [Terrain & Surfaces](../guides/terrain-surfaces.md).
- **Cesium terrain.** Enable Cesium for Unreal as in [Optional plugins](#optional-plugins) and add your tilesets to your level. See [Geospatial Setup with Cesium](#geospatial-setup-with-cesium).

### 5. Package and ship the app

Package the project with **File > Package Project**, as for any Unreal project. Three things differ from the editor:

- **Connection.** A packaged app takes its project from the launch arguments only, never from its ini. The server and the organization come from the launch arguments too, and from the ini packaged with the app when an argument is missing. A launch from the web client passes them. Started without a project, the app shows the sign-in and the project selector. See [Plugin Settings](#plugin-settings).
- **USD.** A packaged app does not load USD files. Convert those models to a `pak`. See [Visual Model Setup](#visual-model-setup).
- **Levels.** One app can serve several sites: the app is packaged once and each site's level is published as its own level pak. See [Level Paks](level-paks.md).

To give the app to your users, upload the packaged build as an app version. They install and start it from the web client, through the TurboTwin launcher on their machine. See the [App Distribution Guide](../launcher/distribution-guide.md).

## Driving the session from your own code

The sections from here on are for apps that drive sign-in, the connection or the session from their own code. The built-in flow above needs none of them.

## How sign-in works

Sign-in needs no setup beyond the connection profile. TurboTwin uses [WorkOS](https://workos.com/) for OAuth 2.0 authentication via the PKCE flow, on TurboTwin's own identity provider. The `WorkOSAuth` module is standalone and has no dependency on SpacetimeDB.

### How It Works

1. The built-in Game Mode, or your own code, calls `StartLogin()` on the auth subsystem.
2. The plugin generates PKCE parameters (code verifier and challenge).
3. A local HTTP server starts on `127.0.0.1`, on the first free port from 4000 to 4010, to receive the OAuth callback. There is nothing to register for it.
4. The user's default browser opens to the WorkOS AuthKit login page.
5. After the user authenticates, WorkOS redirects to the local server with an authorization code.
6. The plugin exchanges the code for JWT tokens, extracts claims, and encrypts the tokens to disk (AES-256).
7. On subsequent launches, the stored token is loaded automatically, skipping browser login while the stored refresh token is accepted: an expired access token is renewed silently with it.

### Login Flow (C++)

```cpp
// Get the auth subsystem (Engine Subsystem, available globally)
UWorkOSAuthSubsystem* Auth = GEngine->GetEngineSubsystem<UWorkOSAuthSubsystem>();

// Bind event handlers
Auth->OnLoginSuccess.AddDynamic(this, &UMyClass::HandleLoginSuccess);
Auth->OnLoginFailure.AddDynamic(this, &UMyClass::HandleLoginFailure);

// Start the OAuth login flow (opens browser)
Auth->StartLogin();
```

### Checking Auth State

```cpp
if (Auth->HasValidToken())
{
    FString IdToken = Auth->GetIdToken();
    int32 SecondsLeft = Auth->GetSecondsUntilExpiration();

    UWorkOSAuthToken* Token = Auth->GetToken();
    FWorkOSAuthTokenData Data = Token->GetTokenData();
    // Data.UserId, Data.Email, Data.Name
}
```

### Token Refresh

Access tokens are short-lived (minutes; the lifetime is set per WorkOS application). The `UWorkOSAuthSubsystem` automatically monitors expiration on a 60-second tick interval. When the token is close to expiry, `OnTokenExpiringSoon` fires and the subsystem attempts a refresh using the stored refresh token. If refresh fails, it falls back to browser re-authentication.

When a WorkOS organization is configured (`-TurboTwinWorkOSOrgId=<id>` on the command line, else `WorkOSOrganizationId` in the TurboTwin Project settings), the refresh asks for a token in that organization, the same one the login used, so the refreshed token keeps the `org_id` your organization's modules check. A stored login from another organization therefore switches to the configured one without a browser sign-in when the user is a member of both. With no organization configured, the refresh request names no organization.

### Logout

```cpp
Auth->StartLogout();
```

This clears the in-memory token, deletes the encrypted save file, and broadcasts `OnLogoutComplete`.

## Connecting to SpacetimeDB

The `STDBIntegration` module handles all SpacetimeDB communication. The `USTDBConnectionManager` is an Engine Subsystem that integrates with WorkOSAuth automatically.

### Automatic Connection (Recommended)

When authentication is enabled (default), the connection manager handles login and token passing for you:

```cpp
// Get the connection manager
USTDBConnectionManager* ConnMgr =
    GEngine->GetEngineSubsystem<USTDBConnectionManager>();

// Connect -- if no token is available, login is triggered automatically
ConnMgr->ConnectToSpacetimeDB(
    "my-project",                                // Project name
    "wss://your-server.turbotwin.cloud",         // Server URL
    "",                                          // Token (empty = use auth subsystem)
    false                                        // bForceNewConnection
);
```

The connection manager uses lazy delegate binding: if `UWorkOSAuthSubsystem` is not yet initialized, delegates are bound on first use via `EnsureAuthDelegatesBound()`.

### Using the TurboTwin Subsystem

For the typical workflow of connecting, authenticating, and spawning twins, use `UTurboTwinSubsystem` which orchestrates the full session lifecycle:

```cpp
// Get the TurboTwin subsystem (Engine Subsystem)
UTurboTwinSubsystem* TT = GEngine->GetEngineSubsystem<UTurboTwinSubsystem>();

// Bind session events
TT->OnSessionReady.AddDynamic(this, &UMyClass::HandleSessionReady);
TT->OnUserAuthenticated.AddDynamic(this, &UMyClass::HandleAuthenticated);
TT->OnSessionDisconnected.AddDynamic(this, &UMyClass::HandleDisconnected);
TT->OnSessionError.AddDynamic(this, &UMyClass::HandleError);

// Start a full session (connect + auth + spawn twins)
TT->StartSession(TEXT("my-project"));
```

### Session Types

| Method | Description |
|--------|-------------|
| `StartSession(ProjectName)` | Full session: connect, authenticate, subscribe, spawn twins |
| `StartManagementSession()` | Auth-only session with no project (for admin/management UIs) |
| `RunProject(ProjectName)` | Start a project after an existing authentication |
| `EndSession()` | Disconnect, cleanup, and destroy spawned actors |

### Session Events

| Delegate | Fires When |
|----------|------------|
| `OnSessionReady` | Session is connected, authenticated, and twins are spawned |
| `OnUserAuthenticated` | Authentication completes (before twin spawning) |
| `OnSessionDisconnected` | Session is ended or lost |
| `OnSessionError` | Connection or authentication failure |

### Built-in Sign-in and Project Selector

`ATurboTwinGameMode` starts the login flow in `BeginPlay` by calling `UTurboTwinSubsystem::ShowLoginUI()`; a host with its own Game Mode calls it from its `BeginPlay`. When a project is preset (`-TurboTwinProject=<name>` on the command line, or `DefaultProjectName` in the editor), it shows a small connect panel, connects to that project and returns the panel widget. Otherwise it returns `nullptr` and the bootstrap menu takes over: a browser sign-in, then a globe project selector where each project with a location is a pin on the Earth Orbit globe, and **Enter** flies the camera down to the site while the project loads. See [What the user sees](level-paks.md#what-the-user-sees) for every screen and the **Globe Selector** settings. Apps that draw their own UI drive the same flow through `BeginLogin`, `GetAvailableProjects`, `ConfirmProjectSelection` and `CancelSessionFlow`.

Upgrading from an earlier plugin release:

- `UTurboTwinLoginWidget` (the old project selector dialog) is removed. Drop any include of `Widgets/TurboTwinLoginWidget.h` and any cast to that class. `ETurboTwinConnectionState` now lives in `Widgets/TurboTwinDirectLoginWidget.h`.
- `DefaultLoginWidgetClass`, `ULoginWidget` and `ATurboTwinGameMode::ShowLoginDialog` are removed (2026-10). `ATurboTwinGameMode` always starts the built-in flow through `ShowLoginUI`; a `DefaultLoginWidgetClass=None` line left in your ini is ignored. A host that needs its own login widget shows it from its own Game Mode instead.

## Twin Spawning

After a session is established, twins can be spawned from the SpacetimeDB client cache.

### Automatic Spawning (via StartSession)

When you call `StartSession`, twins are spawned automatically once subscriptions are fulfilled and `OnSessionReady` fires.

### Manual Spawning

```cpp
// After authentication and subscription
TT->SetCachedWorldContext(this);  // Set the world for actor spawning
TT->SetupGeoReferencing(this, TEXT("my-project"));
TT->SpawnTwinsFromSTDB(this, TEXT("my-project"));
```

### Querying Spawned Twins

```cpp
// Find a specific twin by ID
ATwinActor* Twin = TT->GetTwinActorInSceneById(TEXT("sensor-001"));

// Get all twins
TArray<ATwinActor*> AllTwins = TT->GetAllTwinActorsInScene();

// Clear all spawned twins
TT->ClearTwins();
```

### DTDL Utilities

TurboTwin models are based on the [Digital Twins Definition Language (DTDL)](https://aka.ms/dtdl).

```cpp
// Validate a DTDL model identifier
bool bValid = TT->ValidateDTMI(TEXT("dtmi:com:example:Thermostat;1"));

// Get property type definitions for a model
TArray<FDTDLProperty> Properties = TT->GetPropertyTypes(TEXT("dtmi:com:example:Thermostat;1"));

// Create a new empty twin instance
TT->CreateEmptyTwin(TEXT("my-twin-id"), TEXT("dtmi:com:example:Thermostat;1"));
```

## Geospatial Setup with Cesium

TurboTwin positions digital twins using real-world GPS coordinates (WGS84). The `GeoreferencingHelper` module converts between GPS and Unreal coordinate systems, optionally integrating with Cesium for Unreal for 3D globe visualization and terrain.

### Setting the Geographic Origin

All coordinate conversions are relative to an origin point. Set this once at session start:

```cpp
// Configure both Unreal GeoReferencing and Cesium origins
UCoordinateConversionLibrary::SetupAllGeoReferencingOrigins(
    GetWorld(),
    59.3293,   // Latitude
    18.0686,   // Longitude
    0.0        // Altitude (meters above sea level)
);
```

You can also configure them separately:

```cpp
// Unreal GeoReferencing only
UCoordinateConversionLibrary::SetupGeoReferencingOrigin(GetWorld(), Lat, Lon, Alt);

// Cesium only (if available)
UCoordinateConversionLibrary::SetupCesiumGeoreferenceOrigin(GetWorld(), Lat, Lon, Alt);

// Check Cesium availability
bool bCesiumAvailable = UCoordinateConversionLibrary::IsCesiumGeoReferencingAvailable(GetWorld());
```

### Coordinate Conversion

Convert between WGS84 (GPS) and Unreal world coordinates. The conversion uses
the georeference of the level (Cesium or `AGeoReferencingSystem`, as the
project settings choose), so set the origin first:

```cpp
// GPS to Unreal (FGeographicCoordinates takes longitude, latitude, altitude)
FGeographicCoordinates TwinGPS(18.0700, 59.3300, 10.0);
FVector WorldPos = UCoordinateConversionLibrary::GeoToUnreal(this, TwinGPS);

// Unreal to GPS
FGeographicCoordinates BackToGPS =
    UCoordinateConversionLibrary::UnrealToGeo(this, SomeActor->GetActorLocation());
```

### Using with Unreal's GeoReferencingSystem

For projects using Epic's built-in `AGeoReferencingSystem` actor:

```cpp
AGeoReferencingSystem* GeoRef = GetWorld()->GetActorOfClass<AGeoReferencingSystem>();

// Convert using the GeoReferencingSystem
FVector UnrealPos = UCoordinateConversionLibrary::GeoToUnreal(GeoRef, GeoCoordinates);
FGeographicCoordinates GeoPos = UCoordinateConversionLibrary::UnrealToGeo(GeoRef, UnrealPos);
```

### Adding Cesium World Terrain

After configuring the origin, add Cesium 3D Tilesets for terrain and building data via the Cesium for Unreal plugin. See the [Cesium for Unreal documentation](https://cesium.com/learn/unreal/) for details on adding Cesium ion assets, configuring world terrain, and setting up photogrammetry tilesets.

TurboTwin's coordinate system is automatically aligned with Cesium's georeference when you use `SetupAllGeoReferencingOrigins`.

### Asset formats

Every format the plugin loads, what your project needs for it, and its limits (including which formats support highlight and transparency) are on [Asset Formats](asset-formats.md).

### 3D Tiles renditions of your assets

When a twin's or a surface's asset has no `pak` rendition but has a `3dtiles` rendition, the plugin streams the tileset through Cesium for Unreal at the twin's placement. This works only when Cesium for Unreal is enabled in your project. Without it the `3dtiles` rendition is skipped, the next format in the rendition priority list loads instead (for example the `laz` of a point cloud), and the log names the format it could not load. See [3D Tiles Streaming](../guides/3d-tiles.md).

## Visual Model Setup

> **USD files are not supported in packaged apps.** A packaged Unreal app does not
> load `.usd`, `.usda`, `.usdc` or `.usdz` files at runtime, neither from the
> `TurboTwin/Models/` folder below nor as a USD rendition of an asset. The Unreal
> Engine USD runtime that ships with the installed engine is built with USD
> disabled for packaged games. The plugin therefore skips USD renditions in a
> packaged app and loads the next format in the rendition priority list.
>
> Loading USD in a packaged app would need an Unreal Engine built from source, so
> that the USD runtime is compiled together with your game. The plugin does not
> support that setup today: it skips USD in every packaged build, whichever engine
> built it. Contact TurboTwin support if your project needs USD files to load in a
> packaged app.
>
> To show a USD model in a packaged app, convert it to a `pak` rendition: import it
> in the editor and export a pak. A pak also loads fastest
> and streams with Nanite.

The rest of this section describes loading USD files from disk, which works in the
editor only (Play In Editor). Use it while developing, not for what you ship.

TurboTwin loads 3D models (USD format) from a `TurboTwin/` folder under your Unreal project directory.

### File Placement

Place USD model files in `TurboTwin/Models/` relative to your `.uproject` file:

```
YourProject/
├── YourProject.uproject
├── TurboTwin/
│   └── Models/
│       ├── Pump/
│       │   └── pump.usd
│       └── Sensor/
│           └── sensor.usd
└── ...
```

The `TurboTwin/Models/` folder is auto-created on first model load if it doesn't exist.

### Asset Path Convention

The `assetPath` stored in the database is relative to the models folder. For example, an asset path of `Pump/pump.usd` resolves to:

```
{ProjectDir}/TurboTwin/Models/Pump/pump.usd
```

The `Models` subfolder is configurable via **Project Settings > Plugins > TurboTwin > Visual Models > ModelsRootPath**.

### Supported Formats

This folder takes USD formats only: `.usd`, `.usda`, `.usdc`, `.usdz`, in the editor only. The `USDImporter` plugin must be enabled in your project.

## Subscriptions and Real-Time Data

The `STDBIntegration` module manages subscriptions to SpacetimeDB tables. Incoming changes (twins created, properties updated, telemetry received) are surfaced through event handlers.

### Event Handlers

| Handler | Events |
|---------|--------|
| `USTDBCoreTwinEventHandler` | Twin inserts, updates, deletes |
| `USTDBPropertyEventHandler` | Property value changes |
| `USTDBTelemetryEventHandler` | Incoming telemetry data |

These handlers are used internally by `UTurboTwinSubsystem` to keep spawned `ATwinActor` instances in sync with the database.

## Troubleshooting

### Installing and building

| Issue | Cause | Solution |
|-------|-------|----------|
| "Missing modules" prompt when the project opens | The plugin is not compiled yet | Build the project in Visual Studio, which shows the real error. See [Prerequisites](#prerequisites) for the compiler |
| Plugin assets do not load, or `.uasset` files are a few hundred bytes | Git LFS was not installed when the submodule was cloned | Run `git lfs install`, then `git -C SDK/TurboTwin-SDK lfs pull` |
| The TurboTwin plugin is not found | The `AdditionalPluginDirectories` path is not relative to the folder of the `.uproject` file, or a new clone has no sparse checkout yet | Check the path, and run the two commands for a new clone in [Method 1](#method-1-git-submodule-recommended) |
| Compile errors in engine headers | The engine is not 5.8 | Build with Unreal Engine 5.8 |

### Signing in and connecting

| Issue | Cause | Solution |
|-------|-------|----------|
| `Cannot sign in: ... not set` when you press Play or sign in | The server URL, the organization, or the instance URL is empty | Apply a connection profile, or set the instance URL. See [Connect the editor to your instance](#connect-the-editor-to-your-instance) |
| `Could not get the sign-in settings of your instance` or `Could not reach your instance` | The instance URL is wrong, unreachable, or names another server than the server URL | Read the rest of the message. See [Sign-in and your instance URL](#sign-in-and-your-instance-url) |
| `Refusing to connect to untrusted server 'https:'` in the log | The server URL was written without quotes, and Unreal cut it at `//` | Put the value in double quotes, or apply the downloaded profile |
| Sign-in succeeds, then an empty `WebSocket Connection Error` | The sign-in settings belong to another instance than the organization | Download the connection profile again and apply it. See [Connect the editor to your instance](#connect-the-editor-to-your-instance) |
| Deserialization (BSATN) error for a table in the log | Your instance was updated and the table changed shape | Move the SDK to the newest release tag and rebuild. See [Method 1](#method-1-git-submodule-recommended) |
| Browser does not open during login | Ports 4000--4010 blocked, or platform issue | Check firewall. Copy the URL from the log manually. |
| OAuth callback never received | Redirect port conflict | Ensure one of the ports 4000--4010 is free on `127.0.0.1` |
| Token expired immediately | System clock skew | Sync system clock; re-authenticate |
| "Auth subsystem is not accessible" | Engine subsystem init order | Handled automatically by lazy delegate binding |
| Twins not appearing | World context not set | Ensure `SetCachedWorldContext` is called before spawning |
| Coordinate positions wrong | Origin mismatch | Verify `SetupAllGeoReferencingOrigins` uses the correct origin |
| Decryption failed on stored token | Save file from different machine | Delete the save game file and re-authenticate |

## Next Steps

- [After the first run](#after-the-first-run) lists the usual steps once your twins are on screen.
- See the [Module Reference](modules.md) for details on all C++ modules in the plugin.
- Refer to the SpacetimeDB documentation for server-side module development.
- See the Cesium for Unreal documentation for advanced geospatial features.
