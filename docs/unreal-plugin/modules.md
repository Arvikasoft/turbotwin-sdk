# TurboTwin Unreal Plugin -- Module Reference

The TurboTwin plugin declares 13 C++ modules in its `.uplugin`, plus dependency-loaded companion modules (`ToolsFrameworkEditor`, `STDBBugReportModuleBindings`) that are not listed in the `.uplugin` but are built as dependencies. This page provides a reference for each module's purpose, key classes, and dependencies.

## Module Overview

| Module | Type | Description |
|--------|------|-------------|
| [TurboTwin](#turbotwin) | Runtime | Core plugin -- session management, twin actors, DTDL, UI |
| [TurboTwinCommon](#turbotwincommon) | Runtime | Shared types, structures, and utilities |
| [TurboTwinEditor](#turbotwineditor) | Editor | Editor mode, menu, and debugging utilities |
| [WorkOSAuth](#workosauth) | Runtime | Standalone OAuth 2.0 authentication (WorkOS) |
| [STDBIntegration](#stdbintegration) | Runtime | SpacetimeDB connection, subscriptions, event handling |
| [STDBCoreModuleBindings](#stdbcoremodulebindings) | Runtime | Auto-generated C++ bindings for the core SpacetimeDB module |
| [STDBTelemetryModuleBindings](#stdbtelemetrymodulebindings) | Runtime | Auto-generated C++ bindings for the telemetry SpacetimeDB module |
| [STDBOrgModuleBindings](#stdborgmodulebindings) | Runtime | Auto-generated C++ bindings for the org SpacetimeDB module |
| [STDBMultiplayerModuleBindings](#stdbmultiplayermodulebindings) | Runtime | Auto-generated C++ bindings for the multiplayer SpacetimeDB module |
| [STDBAssetModuleBindings](#stdbassetmodulebindings) | Runtime | Auto-generated C++ bindings for the asset SpacetimeDB module |
| [GeoreferencingHelper](#georeferencinghelper) | Runtime | WGS84 coordinate conversion, Cesium integration |
| [ToolsFramework](#toolsframework) | Runtime | Interactive tools framework (tool lifecycle, undo/redo, input) |
| [TurboTwinAssets](#turbotwinassets) | Runtime | The actor that shows a twin's or a surface's asset, mesh caching, and USD loading in the editor |
| [TurboTwinUSD](#turbotwinusd) | Runtime | The cooked-pak manifest class only (a contract of every cooked pak) |

Companion modules (built as dependencies, not declared in `.uplugin`):

| Module | Type | Description |
|--------|------|-------------|
| [STDBBugReportModuleBindings](#stdbbugreportmodulebindings) | Runtime | Auto-generated C++ bindings for the bug-report SpacetimeDB module |
| ToolsFrameworkEditor | Editor | Bridges the Editor's input system to the runtime ToolsFramework (see the TurboTwinEditor note) |

---

## TurboTwin

Main runtime module for digital twin visualization and interaction.

**Key Classes:**

| Class | Description |
|-------|-------------|
| `UTurboTwinSubsystem` | Engine subsystem orchestrating the full session lifecycle: connect, authenticate, subscribe, spawn twins |
| `ATwinActor` | Actor representing a digital twin in the scene |
| `UDigitalTwinManager` | Manages local twin data and workspace files |

**UTurboTwinSubsystem API:**

| Function | Description |
|----------|-------------|
| `StartSession` | Connect to SpacetimeDB, authenticate, and spawn twins |
| `StartManagementSession` | Auth-only session (no project) |
| `RunProject` | Start a project after authentication |
| `EndSession` | Disconnect and cleanup |
| `SpawnTwinsFromSTDB` | Spawn twin actors from SpacetimeDB client cache |
| `SetupGeoReferencing` | Configure geo-origin from project data |
| `ClearTwins` | Destroy all spawned twin actors |
| `GetTwinActorInSceneById` | Find a spawned twin by ID |
| `GetAllTwinActorsInScene` | Get all spawned twin actors |
| `ValidateDTMI` | Validate a DTDL model identifier |
| `GetPropertyTypes` | Get property type definitions for a model |
| `CreateEmptyTwin` | Create a new twin instance |

**Events:**

| Delegate | Fires When |
|----------|------------|
| `OnSessionReady` | Session connected and twins spawned |
| `OnUserAuthenticated` | Authentication completes |
| `OnSessionDisconnected` | Session ends |
| `OnSessionError` | Connection or authentication failure |

**Dependencies:** STDBIntegration, GeoreferencingHelper, GeoReferencing (Epic), TurboTwinCommon

---

## TurboTwinCommon

Shared types, structures, and utilities used across all TurboTwin modules.

**Key Contents:**

| Category | Description |
|----------|-------------|
| DTDL Structures | `FDTDLModel`, `FDTDLTwin`, `FDTDLProperty`, `FDTDLRelationship`, `FDTDLComponent` |
| JSON Helpers | `JsonHelperDTDL` (DTDL parsing), `JsonHelperCommon` (general utilities) |
| Base Classes | `UDigitalTwinBackendSubsystem` (abstract backend base) |
| Interfaces | `ILogInterface` for log message broadcasting |
| Styles | `CustomSlateStyles` for UI theming |
| UI Widgets | `UScriptableToolCloseButtons`, `UScriptableToolItemWidget` |

**Dependencies:** Minimal (leaf module). Depended upon by TurboTwin, STDBIntegration, ToolsFramework.

---

## TurboTwinEditor

Editor-specific tools and modes for TurboTwin development workflows.

**Key Classes:**

| Class | Description |
|-------|-------------|
| `FTurboTwinEditorModule` | Module class -- adds TurboTwin menu, bridges editor selection events |
| `UTurboTwinToolEdMode` | Primary editor mode integrating with ToolsFramework. Set as default on startup. |

**Dependencies:** TurboTwin, ToolsFramework, ToolsFrameworkEditor, UnrealEd, InteractiveToolsFramework

> **Note:** ToolsFrameworkEditor is a companion editor module that bridges the Editor's input system with the ToolsFramework. It is not listed in `.uplugin` (it may be loaded as an editor-only dependency). Its key class `UToolsFrameworkEdMode` forwards viewport input events to the runtime tools subsystem.

---

## WorkOSAuth

Standalone OAuth 2.0 authentication module using [WorkOS](https://workos.com/) as the identity provider. This module has **no dependency on SpacetimeDB** and can be used independently by any system that needs WorkOS authentication.

**Key Classes:**

| Class | Description |
|-------|-------------|
| `UWorkOSAuthSubsystem` | Engine subsystem -- token lifecycle, expiration monitoring, login/logout |
| `UWorkOSAuthLogin` | Async action orchestrating the full OAuth PKCE login flow |
| `UWorkOSAuthLogout` | Async action for logout and token cleanup |
| `UWorkOSAuthToken` | Blueprint-friendly UObject wrapper for token data |
| `FWorkOSAuthTokenData` | USTRUCT with JWT claims (UserId, Email, Name, expiration) |
| `FWorkOSAuthConfig` | OAuth configuration (client ID, endpoints, redirect URI) |
| `UWorkOSAuthTokenExchange` | HTTP client exchanging authorization code for JWT tokens |
| `UWorkOSAuthTokenRefresh` | HTTP client for automatic token refresh |
| `UWorkOSAuthPKCE` | PKCE code verifier and code challenge generation |
| `UWorkOSAuthJWTDecoder` | JWT parsing, base64url decoding, claim extraction |
| `UWorkOSAuthRedirectHandler` | Local HTTP server (`127.0.0.1`, ports 4000--4010) for OAuth callbacks |
| `UWorkOSAuthSaveGame` | USaveGame with AES-256 encryption for token persistence |

**OAuth Flow:**

1. `StartLogin()` generates PKCE parameters and starts a local HTTP server.
2. The user's browser opens to the WorkOS AuthKit login page.
3. After authentication, WorkOS redirects to `localhost` with an authorization code.
4. The plugin exchanges the code for JWT tokens and stores them encrypted on disk.
5. On subsequent launches, stored tokens are loaded automatically.

**Events:**

| Delegate | Fires When |
|----------|------------|
| `OnLoginSuccess` | Login completes with valid token |
| `OnLoginFailure` | Login fails |
| `OnLogoutComplete` | Logout completes |
| `OnTokenExpiringSoon` | Token is close to expiration |
| `OnTokenUpdated` | Token is refreshed |

**Dependencies:** Core, CoreUObject, Engine, HTTP, Json, JsonUtilities, Sockets, Networking. No SpacetimeDB dependency.

---

## STDBIntegration

SpacetimeDB integration layer providing real-time database connectivity, subscriptions, and event handling.

**Key Classes:**

| Class | Description |
|-------|-------------|
| `USTDBBackendSubsystem` | Main subsystem managing all SpacetimeDB operations |
| `USTDBConnectionManager` | Engine subsystem managing multiple database connections. Integrates with WorkOSAuth via lazy delegate binding. |
| `USTDBConnection` | Individual database connection |
| `UCoreConnectionCreator` | Factory for core module connections |
| `USTDBSubscriptionManager` | Manages data subscriptions |
| `USTDBCoreTwinEventHandler` | Handles twin create/update/delete events |
| `USTDBPropertyEventHandler` | Handles property change events |
| `USTDBTelemetryEventHandler` | Handles telemetry data events |
| `UDtdlHelperFunctionLibrary` | DTDL inheritance chain queries and model content lookups |

**Connection with Auth:**

`USTDBConnectionManager` integrates with `UWorkOSAuthSubsystem` automatically:
- On `Initialize()`, it binds to the auth subsystem's delegates.
- If the auth subsystem is not ready, binding is deferred via `EnsureAuthDelegatesBound()`.
- When `ConnectToSpacetimeDB()` is called without a token, it reads the token from the auth subsystem or triggers login if needed.

**Dependencies:** STDBCoreModuleBindings, STDBTelemetryModuleBindings, STDBOrgModuleBindings, STDBMultiplayerModuleBindings, SpacetimeDbSdk, WorkOSAuth

---

## Generated Code Naming Conventions

The auto-generated binding modules use prefixes and suffixes to identify their origin:

| Convention | Meaning |
|------------|---------|
| `TTc` prefix | Core module bindings (e.g., `TTcDigitalTwin`, `TTcDtdlModel`) |
| `TTt` prefix | Telemetry module bindings (e.g., `TTtPrimitiveTelemetryDouble`) |
| `Tmp` prefix | Multiplayer module bindings (e.g., `TmpPresenceStateType`, `UTmpDbConnection`) |
| `.g.h` suffix | Generated header file -- do not edit manually |

Each binding module generates its own delegate types with identical names (e.g. `FTTcOnConnectDelegate` and `FTmpOnConnectDelegate`), so including two binding headers in the same translation unit is a type collision. Do not include binding headers directly in consumer code -- use `USTDBConnectionManager`'s getters (`GetCoreConnection`, `GetTelemetryConnection`, `GetMultiplayerConnection`) instead.

---

## STDBCoreModuleBindings

Auto-generated C++ bindings for the SpacetimeDB **core** module. Do not edit manually.

**Contents:**

| Type | Description |
|------|-------------|
| Tables | C++ structs matching SpacetimeDB core tables (twins, models, properties, relationships) |
| Reducers | C++ wrappers for calling core module reducers |
| Types | Shared type definitions |

Bindings are regenerated from the Rust source module when the schema changes.

**Dependencies:** SpacetimeDbSdk

---

## STDBTelemetryModuleBindings

Auto-generated C++ bindings for the SpacetimeDB **telemetry** module. Do not edit manually.

**Contents:**

| Type | Description |
|------|-------------|
| Tables | Telemetry data tables (time-series data) |
| Reducers | Telemetry write and query operations |
| Types | Telemetry-specific type definitions |

Bindings are regenerated from the Rust source module when the schema changes.

**Dependencies:** SpacetimeDbSdk

---

## STDBOrgModuleBindings

Auto-generated C++ bindings for the SpacetimeDB **org** module. Do not edit manually.

This module provides Unreal-side bindings for the organization management module, enabling operations such as querying organization members, projects, and deployments from within the Unreal client.

**Contents:**

| Type | Description |
|------|-------------|
| Tables | C++ structs matching SpacetimeDB org tables |
| Reducers | C++ wrappers for org management reducers |
| Types | Org-specific type definitions |

Bindings are regenerated from the Rust source module when the schema changes.

**Dependencies:** SpacetimeDbSdk

---

## STDBMultiplayerModuleBindings

Auto-generated C++ bindings for the SpacetimeDB **multiplayer** module. Do not edit manually.

Unlike the core and telemetry modules, which are deployed per project (`{org}-{project}-core`, `{org}-{project}-telemetry`), the multiplayer module is **deployed once per organization** at `{org}-mp` and shared across every project that organization owns. Generated types use the `Tmp` prefix to keep them unambiguous alongside the `TTc` / `TTt` bindings.

**Contents:**

| Type | Description |
|------|-------------|
| Tables | Presence, avatar state, sessions, session participants, player focus, chat messages, player command events |
| Per-user views | `my_presence`, `my_avatar_states`, `my_session_camera_poses`, `my_player_focuses`, `my_chat_messages`, `my_sessions`, `my_session_participants`, `my_scope_peers` (which project each live connection is in), `my_scope_peer_apps` (the app name each of those connections gave itself) -- server-filtered by session membership |
| Reducers | `join_session`, `leave_session`, `enter_session`, `create_session`, `send_heartbeat`, `update_display_name` (full list in `STDBMultiplayerModuleBindings/Public/ModuleBindings/Reducers/`) |
| Types | `TmpPresenceStateType`, `TmpAvatarStateType`, `TmpPlayerCommandEventType`, `TmpPlayerFocusType`, `TmpSessionParticipantType`, `TmpActorTypeType` (full list in `STDBMultiplayerModuleBindings/Public/ModuleBindings/Types/`) |
| Connection | `UTmpDbConnection`, `UTmpSubscriptionHandle`, `UTmpSubscriptionBuilder` |

The primary Unreal consumer of these bindings is `USTDBMultiplayerSubsystem` (in the `STDBIntegration` module), which manages the discovery and session-scoped subscriptions and exposes a high-level API to game code (`OnPresenceReady`, `GetAllRemotePlayers`, `EnterSession`, `SetRemotePawnClass`, and so on). Projects should use that subsystem rather than calling into the `Tmp` bindings directly.

Bindings are regenerated from the Rust source module when the schema changes.

**Dependencies:** SpacetimeDbSdk

---

## STDBAssetModuleBindings

Auto-generated C++ bindings for the SpacetimeDB **asset** module. Do not edit manually.

Provides Unreal-side types and reducers for the asset service -- 3D model assets, renditions, and their attributes -- consumed when resolving a twin's visual model. Generated types use the `TTa` prefix.

**Contents:**

| Type | Description |
|------|-------------|
| Tables | Asset, rendition, and attribute tables |
| Reducers | Asset command, rendition, and attribute operations |
| Types | Asset-specific type definitions |

Bindings are regenerated from the Rust source module when the schema changes.

**Dependencies:** SpacetimeDbSdk

---

## STDBBugReportModuleBindings

Auto-generated C++ bindings for the SpacetimeDB **bug-report** module. Do not edit manually.

This module is not declared in `.uplugin`; it is built as a dependency of `TurboTwin` and `STDBIntegration`, which use it to submit in-app bug reports. Generated types use the `TTb` prefix.

**Contents:**

| Type | Description |
|------|-------------|
| Tables | Bug-report and attachment tables |
| Reducers | Bug-report submission and comment operations |
| Types | Bug-report-specific type definitions |

Bindings are regenerated from the Rust source module when the schema changes.

**Dependencies:** SpacetimeDbSdk

---

## GeoreferencingHelper

Coordinate transformation and geo-referencing utilities for positioning digital twins using real-world GPS coordinates.

**Key Classes:**

| Class | Description |
|-------|-------------|
| `UCoordinateConversionLibrary` | Blueprint function library for coordinate operations |

**UCoordinateConversionLibrary API:**

| Function | Description |
|----------|-------------|
| `SetupAllGeoReferencingOrigins` | Configure both Unreal GeoReferencing and Cesium origins (recommended) |
| `SetupGeoReferencingOrigin` | Configure Unreal's GeoReferencingSystem origin |
| `SetupCesiumGeoreferenceOrigin` | Configure Cesium's georeference origin |
| `IsCesiumGeoReferencingAvailable` | Check if Cesium for Unreal is available |
| `GeoToUnreal` | FGeographicCoordinates (GPS) to Unreal world position, through the level's georeference |
| `UnrealToGeo` | Unreal world position to FGeographicCoordinates |

**Dependencies:** GeoReferencing (Epic, required), CesiumForUnreal (optional)

---

## ToolsFramework

Runtime/Editor interactive tools framework built on Unreal's Interactive Tools system. Provides infrastructure for creating tools that work in both Editor and Runtime contexts.

**Key Classes:**

| Class | Description |
|-------|-------------|
| `UToolsFrameworkSubsystem` | World subsystem managing tool context, registration, and lifecycle |
| `USceneHistoryManager` | Undo/redo history for scene modifications |
| `AToolsFrameworkHUD` | HUD class for rendering tool overlays |
| `AToolsFrameworkPlayerController` | Player controller with tools input integration |
| `FScopedToolTransaction` | RAII wrapper for automatic transaction lifecycle |
| `UBlueprintableToolCommandChange` | Blueprint-inheritable base for custom undo/redo changes |
| `UToolPropertyWidget` | Slate widget for runtime tool property editing |

**UToolsFrameworkSubsystem API:**

| Function | Description |
|----------|-------------|
| `RegisterTool` | Register a tool by name |
| `RegisterScriptableTool` | Register a Blueprint-based tool |
| `BeginToolByName` | Activate a tool |
| `GetActiveTool` | Get currently active tool |
| `AcceptActiveTool` | Accept/complete current tool |
| `ShutdownActiveTool` | Cancel or complete tool |
| `Undo` / `Redo` | Perform undo/redo operations |
| `BeginUndoTransaction` / `EndUndoTransaction` | Manual transaction control |

**Dependencies:** InteractiveToolsFramework (Epic), ScriptableToolsFramework (Epic)

---

## TurboTwinAssets

The actor that shows a twin's or a surface's asset (from a pak, a glb or gltf, a point cloud, or USD in the editor), the mesh caches behind it, and runtime loading of USD (Universal Scene Description) files. Before December 2026 this code was the TurboTwinUSD module; the plugin redirects the moved class names.

Runtime USD loading works in the editor only. Packaged apps do not load USD files; they load the pak a USD model is converted to (see [Visual Model Setup](integration-guide.md#visual-model-setup)).

**Key Classes:**

| Class | Description |
|-------|-------------|
| `UUSDStageFunctionLibrary` | Blueprint library for opening USD stages and enumerating meshes |
| `UAsyncLoadUSDMeshes` | Async action that loads USD meshes off the game thread |
| `UCookedMeshCache` / `UUSDMeshCache` | Caches for cooked/loaded meshes to avoid re-parsing |
| `ATwinAssetActor` | Shows a twin's or a surface's asset (pak, glb or gltf, point cloud, USD in the editor), sharing loaded meshes between instances. Named `AUSDMeshInstanceActor` before December 2026 |

**Dependencies:** Core, CoreUObject, Engine, PhysicsCore, TurboTwinUSD

---

## TurboTwinUSD

Holds only `UCookedUsdManifest`, the data asset every cooked pak carries, and its three structs. Every cooked pak references this class by its path, `/Script/TurboTwinUSD.CookedUsdManifest`, and a packaged app looks it up by exactly that path, so this module keeps its name and these types never move. Depends on Core, CoreUObject and Engine only.

---

## Module Dependency Graph

```
TurboTwinCommon (leaf)
    ^
    |
    +--- TurboTwin ---------> STDBIntegration -----> SpacetimeDbSdk
    |        |                     |
    |        v                     +---> STDBCoreModuleBindings
    |   GeoreferencingHelper       +---> STDBTelemetryModuleBindings
    |        |                     +---> STDBOrgModuleBindings
    |        v                     +---> STDBMultiplayerModuleBindings
    |   GeoReferencing (Epic)      +---> STDBAssetModuleBindings
    |   CesiumForUnreal (optional)  +---> STDBBugReportModuleBindings
    |                              +---> WorkOSAuth
    +--- TurboTwinAssets ----> TurboTwinUSD (cooked-pak manifest)
    |
    +--- ToolsFramework -----> InteractiveToolsFramework (Epic)
    |                          ScriptableToolsFramework (Epic)
    |
    +--- TurboTwinEditor (Editor only)
    |        |
    |        +---> TurboTwin
    |        +---> ToolsFramework
    |        +---> ToolsFrameworkEditor

WorkOSAuth (standalone, no SpacetimeDB dependency)
```
