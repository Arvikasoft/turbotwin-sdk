# TurboTwin Unreal Engine Integration Guide

The plugin comes as source and is compiled with your project. [Install the Plugin](install.md) is the short path from a clone to your first twins. This guide covers the other ways to install, the optional Cesium and LiDAR support, and how to customize an Unreal client.

To check your setup, start with the plugin’s [built-in levels](levels.md). Once the twins appear, you can [add a model, customize a level or package the app](#after-the-first-run).

## Prerequisites

| Requirement | Details |
|-------------|---------|
| Unreal Engine | 5.8. The plugin is built and tested on this version only |
| A C++ project and compiler | The plugin ships as source and is compiled with your project. Install Visual Studio with the C++ workload that [Epic lists for your engine version](https://dev.epicgames.com/documentation/en-us/unreal-engine/setting-up-visual-studio-development-environment-for-cplusplus-projects-in-unreal-engine). A Blueprint-only project becomes a C++ project when you add a C++ class in the editor (**Tools > New C++ Class**) |
| Spacetime SDK | The `SpacetimeDbSdk` Unreal plugin (included in the SDK repository) |
| Cesium for Unreal | Optional. Needed only for the Cesium globe and terrain, and for streaming `3dtiles` renditions of your assets (install from the [Cesium website](https://cesium.com/platform/cesium-for-unreal/)). Without it, `3dtiles` renditions are skipped and the next loadable format is used |
| LiDAR Point Cloud | Optional. The engine's built-in `LidarPointCloud` plugin, needed only for `laz` and `las` point cloud renditions. Without it, those renditions are skipped and the next loadable format is used |
| Platform | Windows (Win64) |
| Git with [Git LFS](https://git-lfs.com/) | A clone without Git LFS contains pointer files in place of binary assets |

The plugin uses several built-in Unreal plugins, including GeoReferencing, EnhancedInput, ScriptableToolsFramework and GeometryScripting. See [what the plugin enables](project-additions.md) for the full list.

To compile support for Cesium or LiDAR, enable the corresponding plugin in your `.uproject` file. See [Optional plugins](#optional-plugins) and [Asset Formats](asset-formats.md).

## Plugin Installation

For a blank project, [start with TwinLab](first-project.md). [Install the Plugin](install.md) uses Method 2. Choose one of the three methods below.

### Method 1: Git Submodule (Recommended)

Use a submodule to record exactly which SDK commit your project builds against. Run these commands from the root of your project repository.

**1. Enable Git LFS and add the SDK submodule.**

```bash
git lfs install
git submodule add https://github.com/Arvikasoft/TurboTwin-SDK.git SDK/TurboTwin-SDK
```

**2. Limit the checkout to the two Unreal plugin folders.**

```bash
git -C SDK/TurboTwin-SDK sparse-checkout set --cone unreal-plugin unreal-spacetimedb-sdk
```

This keeps Unreal from scanning unrelated SDK files for plugins.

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
│       └── unreal-spacetimedb-sdk/  # Spacetime SDK plugin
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

**Choose a release.** Each SDK release tag includes the corresponding Unreal plugin. Replace `TAG` with the exact [release tag](https://github.com/Arvikasoft/TurboTwin-SDK/tags), including the leading `v`, then commit the pin. Use the same steps to upgrade.

```bash
git -C SDK/TurboTwin-SDK fetch --tags
git -C SDK/TurboTwin-SDK checkout TAG
git add SDK/TurboTwin-SDK
git commit -m "Update the TurboTwin SDK"
```

After pulling a changed pin, run `git submodule update SDK/TurboTwin-SDK` and rebuild. Git remembers the sparse checkout. To update submodules automatically on pull, set `git config submodule.recurse true`.

**If the log shows a BSATN deserialization error for a table**, the instance may be using a newer schema. Check the release notes, update the plugin to a compatible tag and rebuild.

### Method 2: Clone Without a Submodule

Run these commands in the directory containing your `.uproject` file. This gets the latest public release.

```bash
git lfs install
git clone --filter=blob:none --sparse https://github.com/Arvikasoft/TurboTwin-SDK.git SDK/TurboTwin-SDK
git -C SDK/TurboTwin-SDK sparse-checkout set --cone unreal-plugin unreal-spacetimedb-sdk
```

Add `AdditionalPluginDirectories` to your `.uproject` file, as in step 3 of Method 1, with the value `"SDK/TurboTwin-SDK"`.

To update, replace `TAG` with the newer release tag and rebuild.

```bash
git -C SDK/TurboTwin-SDK fetch --tags
git -C SDK/TurboTwin-SDK checkout TAG
```

### Method 3: Manual Copy

Clone the [SDK repository](https://github.com/Arvikasoft/TurboTwin-SDK) with Git LFS enabled. Copy both folders from the same release into your project.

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

To upgrade, replace both folders from the new release.

### Post-Installation (All Methods)

Add both entries to the existing `Plugins` array in your `.uproject`. Preserve other enabled plugins.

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
[
    { "Name": "CesiumForUnreal", "Enabled": true },
    { "Name": "LidarPointCloud", "Enabled": true }
]
```

Rebuild after enabling or disabling either plugin. If a twin’s only rendition requires a missing plugin, the log names the unsupported format. See [asset formats](asset-formats.md) for alternatives.

#### Build the project

If your game module uses TurboTwin classes directly, add the modules it needs to `Build.cs`.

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

Regenerate project files and build in Visual Studio.

## Plugin Settings

Start with these two panels under **Project Settings > Plugins**. The [full list](limits.md#settings-the-plugin-adds) includes editor and widget settings.

| Panel | Class | What goes there |
|-------|-------|-----------------|
| **TurboTwin** | `UTurboTwinSettings` | App-wide behaviour: twin actor defaults, visual models, camera, materials, icon clustering. The same for every project the build opens. |
| **TurboTwin Project** | `UTurboTwinProjectSettings` | The project the editor connects to: `InstanceURL`, `DefaultServerURL`, `DefaultOrganizationName`, `DefaultProjectName`, `WorkOSOrganizationId`, `WorkOSClientId`, plus the per-project class fallbacks (`ModelClassFallbacks`, `TwinClassFallbacks`) and `TwinVisualRegions`. |

Launch arguments take precedence over saved settings. The web console supplies `-TurboTwinOrg=`, `-TurboTwinServerURL=` and `-TurboTwinWorkOSOrgId=`. A channel can also supply `-TurboTwinProject=`, `-TurboTwinInstanceURL=` and `-TurboTwinWorkOSClientId=`.

Use HTTPS or WSS for servers under `turbotwin.cloud`. The plugin also accepts `localhost`, but rejects cleartext local connections through an HTTP proxy. It refuses all connections if the engine configuration relaxes WebSocket certificate checks.

### Connect the editor to your instance

The **instance URL** opens your web console. The **server URL** connects to your data. A server can host multiple instances, so copy both addresses from the same connection profile.

1. Open **Project Config > Unreal Client** in the web console.
2. Select **Download** in the **Connection profile** row. If your browser blocks `.ini` files, select **Copy** and paste the text into a new `.ini` file.
3. Save the file in `Config/TurboTwinProfiles/` in your Unreal project.
4. In the **Auth** panel of the TurboTwin Editor tab, choose **Apply** beside the profile and sign in. Use a separate profile for each instance. **Export** saves the current settings.

For manual setup, copy the complete `[/Script/TurboTwin.TurboTwinProjectSettings]` section into a profile or `Config/DefaultGame.ini`. Include `WorkOSOrganizationId` so members of multiple organizations sign in to the intended one. TurboTwin supplies the sign-in application.

### Sign-in and your instance URL

At first sign-in, the plugin reads `/config.json` from your instance. It reuses the sign-in settings until you change the instance or server URL. Set the instance in **Project Settings > Plugins > TurboTwin Project > Instance URL** or use quoted values in the profile. This excerpt shows only the two addresses.

```ini
[/Script/TurboTwin.TurboTwinProjectSettings]
InstanceURL="https://your-instance.turbotwin.cloud"
DefaultServerURL="https://your-server.turbotwin.cloud"
```

Always quote URLs in `.ini` files. Unreal treats an unquoted `//` as the start of a comment and truncates the value to `https:`.

You can paste a host or a full console page URL. The plugin keeps the host, fetches the configuration over HTTPS and checks that the server matches your settings. If sign-in stops before opening the browser, use the message to identify the missing or incorrect value.

| Message starts with | What to do |
|---|---|
| `Cannot sign in: ... the Instance URL ... not set` | Set the instance URL, or apply a connection profile. |
| `The Instance URL '...' is refused` | Use the `https` address of your web console under `turbotwin.cloud`. |
| `Could not reach your instance at ...` | Check the network connection and the instance URL. |
| `Could not get the sign-in settings of your instance (...)` | The address is not a TurboTwin web console, or its server is not your server URL: the rest of the message says which. |

A configured `WorkOSClientId` or `-TurboTwinWorkOSClientId=` skips the configuration request. The launcher passes the client ID when starting an app.

Set **Scene yaw offset** under **Project Config > Unreal Client** and **Twin heights** under **Project Config > Project Location** in the web console. The client reads these through the `Effective*` properties on `UTurboTwinSettings`. Each project moves the player to its origin automatically.

## First run

[Open Startup, press Play and select a project](install.md#first-run). The built-in game mode handles the session.

## After the first run

### 1. Move around

Hold the right mouse button and drag to look around. Use WASD to fly, E and Q to rise and descend, and **Shift + mouse wheel** to change speed. Press H to toggle the HUD. Open **Controls** from the gear menu to check the current mode.

See [camera controls](keybindings.md) and [programmatic flights](camera-system.md#flying-to-locations).

### 2. Give the twins a model

1. In the web console, open **Assets > New Asset** and add a file. Start with `glb` or `gltf`. A cooked `pak` is a good choice for heavy models.
2. In **Visual Config → Visual Asset**, select the asset on the model to apply it to all its twins, or on one twin to override that default.
3. Check the result in Unreal. If the expected model is missing, look for a skipped format in the log. Check [format support](asset-formats.md) and [asset scope](../dtdl/turbotwin-extension.md#visual-assets).

### 3. Use your own actor for a twin

Twins spawn as `TTwinActor`. For a single twin, use **Digital Twins → select the twin → Visual Config → Advanced → UE Actor Class**. Try the [thermostat Blueprint](first-project.md#4-make-a-blueprint-respond). To spawn your own Blueprint or C++ class for a model or for one twin, set its class path as the `ueClass` of that model or twin. The class must derive from `ATwinActor`. This is stored with the project, so every Unreal app that opens the project spawns the same class: the class must exist in that app. See [UE Class Override](../dtdl/turbotwin-extension.md#ue-class-override).

To change the class for every twin that has no `ueClass`, set the two defaults under **Project Settings > Plugins > TurboTwin > Spawning**.

### 4. Use your own level

- **To test a level**, [set the game mode](install.md#first-run), open the level and press **Play**. You can [start with a copy of BlankWorld](levels.md#build-your-own-level-from-blankworld).
- **To open a specific level after connection**, set [Startup map](level-paks.md#4-set-the-projects-startup-map) under **Project Config > Unreal Client** to a package path such as `/Game/Maps/SiteA`. [Check which level opens](levels.md#which-level-the-app-opens) if you leave it blank.
- **To choose the first camera view**, set a [saved view](../guides/saved-views.md) as the start view.
- **To add ground**, use a [project surface](../guides/terrain-surfaces.md) or [Cesium tilesets](#geospatial-setup-with-cesium).

### 5. Package and ship the app

Before packaging, [include the plugin maps](levels.md#a-packaged-app) and [convert USD assets](#visual-model-setup) to `pak`. For multiple sites, package one app and publish each level as a separate [level pak](level-paks.md).

A packaged app takes the project from launch arguments. If no project is specified, the user signs in and selects one. Server and organization values fall back to the packaged settings when launch arguments are missing.

Package the project, sign the staged Windows build **before upload**, then follow the [app distribution guide](../launcher/distribution-guide.md). Users install and open the app through the TurboTwin launcher.

## Driving the session from your own code

If you use the built-in game mode, you can skip to [troubleshooting](#troubleshooting). For custom flows, choose [the session subsystem](#using-the-turbotwin-subsystem) to manage sign-in and spawning together, or use the lower-level connection and authentication APIs.

## How sign-in works

Sign-in needs no setup beyond the connection profile. TurboTwin uses [WorkOS](https://workos.com/) for OAuth 2.0 authentication via the PKCE flow, on TurboTwin's own identity provider. The `WorkOSAuth` module is standalone and has no dependency on Spacetime.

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

`UWorkOSAuthSubsystem` checks expiry every 60 seconds. As expiry approaches, it fires `OnTokenExpiringSoon` and attempts a refresh. If the refresh fails, the user signs in again in the browser.

A refresh uses the organization specified by `-TurboTwinWorkOSOrgId=` or `WorkOSOrganizationId`. This keeps `org_id` aligned with the project, even when the previous session belonged to another organization the user can access. Without a configured organization, the request omits it.

### Logout

```cpp
Auth->StartLogout();
```

This clears the in-memory token, deletes the encrypted save file, and broadcasts `OnLogoutComplete`.

## Connecting to Spacetime

The `STDBIntegration` module handles all Spacetime communication. The `USTDBConnectionManager` is an Engine Subsystem that integrates with WorkOSAuth automatically.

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
    false                                        // bIsManagement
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
| `OnSessionReady` | The project session is ready |
| `OnAllTwinsSpawned` | The actor spawn queue empties |
| `OnUserAuthenticated` | Authentication completes (before twin spawning) |
| `OnSessionDisconnected` | Session is ended or lost |
| `OnSessionError` | Connection or authentication failure |

### Built-in Sign-in and Project Selector

`ATurboTwinGameMode` calls `UTurboTwinSubsystem::ShowLoginUI()` from `BeginPlay`. A custom game mode can do the same.

| Project selection | Result |
|---|---|
| `-TurboTwinProject=<name>` set, or `DefaultProjectName` set in the editor | The plugin shows a connection panel, starts the project and returns the panel widget |
| No project specified | The method returns `nullptr`. The built-in sign-in flow opens the [project selector](level-paks.md#what-the-user-sees). Select a site and choose **Enter** to fly there while it loads |

For a custom interface, use `BeginLogin`, `GetAvailableProjects`, `ConfirmProjectSelection` and `CancelSessionFlow`.

Upgrading from an earlier plugin release:

- `UTurboTwinLoginWidget` (the old project selector dialog) is removed. Drop any include of `Widgets/TurboTwinLoginWidget.h` and any cast to that class. `ETurboTwinConnectionState` now lives in `Widgets/TurboTwinDirectLoginWidget.h`.
- `DefaultLoginWidgetClass`, `ULoginWidget` and `ATurboTwinGameMode::ShowLoginDialog` are removed (2026-10). `ATurboTwinGameMode` always starts the built-in flow through `ShowLoginUI`; a `DefaultLoginWidgetClass=None` line left in your ini is ignored. A host that needs its own login widget shows it from its own Game Mode instead.

## Twin Spawning

### Automatic Spawning (via StartSession)

`StartSession` uses the subscribed client cache to spawn actors over multiple frames. If your loading screen depends on all actors being present, listen for `OnAllTwinsSpawned`. It fires each time the queue empties, including after later inserts. Make your handler safe to run more than once.

### Manual Spawning

```cpp
// After authentication and subscription
TT->SetCachedWorldContext(this);  // Set the world for actor spawning
TT->SetupGeoReferencing(this, TEXT("my-project"));
TT->SpawnTwinsFromSTDB(this, TEXT("my-project"));
```

### Querying Spawned Twins

```cpp
ATwinActor* Twin = nullptr;
if (TT->GetTwinActorInSceneById(TEXT("sensor-001"), Twin))
{
    // Use the actor here.
}

TArray<ATwinActor*> AllTwins;
TT->GetAllTwinActorsInScene(AllTwins);
```

To remove the spawned actors from the current world, call `TT->ClearTwins(this)` with a valid world context.

### DTDL Utilities

This example checks a [model identifier](../dtdl/modeling-guide.md) and creates a local twin value. To persist a twin, call a server reducer.

```cpp
const FString ModelId = TEXT("dtmi:com:example:Thermostat;1");
if (TT->ValidateDTMI(ModelId))
{
    auto Draft = TT->CreateEmptyTwin(ModelId, TEXT("my-twin-id"));
}
TArray<FString> ContentKinds = TT->GetPropertyTypes();
```

`GetPropertyTypes()` lists the available content kinds, such as Property and Telemetry.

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
if (auto* GeoRef = AGeoReferencingSystem::GetGeoReferencingSystem(GetWorld()))
{
    FVector UnrealPos = UCoordinateConversionLibrary::GeoToUnreal(GeoRef, TwinGPS);
    FGeographicCoordinates GeoPos = UCoordinateConversionLibrary::UnrealToGeo(GeoRef, UnrealPos);
}
```

### Adding Cesium World Terrain

[Add Cesium to your level](georeferencing.md#adding-cesium-to-your-level) and configure tilesets for terrain, buildings or imagery. `SetupAllGeoReferencingOrigins` sets the same origin for both georeferences. See the [Cesium for Unreal documentation](https://cesium.com/learn/unreal/) for tile sources.

### Asset formats

Check [asset formats](asset-formats.md) for file limits, required plugins and support for highlighting and transparency.

### 3D Tiles renditions of your assets

When the [priority list](asset-formats.md#rendition-priority) selects `3dtiles`, Cesium streams the asset at the twin or surface location. Without Cesium support, the app logs the skipped format and tries the next one. See [3D Tiles streaming](../guides/3d-tiles.md).

## Visual Model Setup

> **USD works only in Play In Editor.** Every packaged build skips `.usd`, `.usda`, `.usdc` and `.usdz` files, even with a custom engine build. The restriction applies to local files and asset renditions. The app tries the next supported rendition. Before shipping, import the model in the editor and export a cooked `pak`. Contact TurboTwin support if your project requires packaged USD playback.

For local previews, enable `USDImporter` and place the files alongside your Unreal project as shown below.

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

The `STDBIntegration` module manages subscriptions to Spacetime tables. Incoming changes (twins created, properties updated, telemetry received) are surfaced through event handlers.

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
- See [Server Modules](../guides/server-modules.md) to write and publish a server-side module of your own.
- See the Cesium for Unreal documentation for advanced geospatial features.
