// Copyright 2026 Arvikasoft.

// * Spacetime Manager Subsystem
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/EngineSubsystem.h"
#include "WorkOSAuthSubsystem.h"
#include "Types/Builtins.h"
#include "Containers/Ticker.h"
#include "STDBConnectionManager.generated.h"

// Forward declarations (avoid including both binding headers in same file due to delegate name conflicts)
class UTTcDbConnection;
class UTTtDbConnection;
class UTmpDbConnection;
class UTTaDbConnection;  // asset (per-org, lazy lifecycle — mirrors bug-report)
class USTDBReconnectController;  // generic backoff/ticker reconnect scheduler

// OnConnected delegate signature: Four parameters (ConnectionId, ManagementConnection, Identity, Token)
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(
    FOnSpacetimeManagementConnectedDelegate,
    const FString&, ConnectionId,
    UTTcDbConnection*, ManagementConnection,
    FSpacetimeDBIdentity, Identity,
    const FString&, Token
);

// OnConnected delegate signature: Five parameters (ConnectionId, CoreConnection, TelemetryConnection, Identity, Token)
// TelemetryConnection is null when the project has no Telemetry deployment (USTDBConnectionManager::HasTelemetryModule).
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FiveParams(
    FOnSpacetimeDBConnectedDelegate,
    const FString&, ConnectionId,
    UTTcDbConnection*, CoreConnection,
    UTTtDbConnection*, TelemetryConnection,
    FSpacetimeDBIdentity, Identity,
    const FString&, Token
);

// OnDisconnected delegate signature: Two parameters (ConnectionId, Error)
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(
    FOnSpacetimeDBDisconnectedDelegate,
    const FString&, ConnectionId,
    const FString&, Error
);

/** Identifies which Spacetime module a connection event relates to. */
UENUM(BlueprintType)
enum class ESTDBModuleKind : uint8
{
    Core,
    Telemetry,
    Multiplayer,
    /** Global bug-report module — not per-project, lazy-connect from the widget. */
    BugReport,
    /**
     * Per-org asset module — one singleton connection shared by every project, so it is
     * keyed by its module name rather than by a project ConnectionId. Reconnect-capable
     * like Core/Telemetry/Multiplayer; deliberately NOT broadcast on OnModuleDisconnected /
     * OnModuleReconnected (those carry a ConnectionId and feed per-project health), it has
     * its own OnAssetModuleConnected / OnAssetModuleDisconnected pair.
     */
    Asset
};

/** Describes why a reconnection is happening, so downstream systems can adapt behavior. */
UENUM(BlueprintType)
enum class ESTDBReconnectReason : uint8
{
    /** Initial connection (no reconnect in progress). */
    None,
    /** Auth token was refreshed — brief disconnect/reconnect cycle. */
    TokenRefresh,
    /** Network drop — unexpected connection loss with auto-reconnect. */
    NetworkDrop
};

// OnModuleDisconnected: Fired when a specific module connection drops
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(
    FOnSpacetimeDBModuleDisconnectedDelegate,
    const FString&, ConnectionId,
    ESTDBModuleKind, Module,
    const FString&, Error
);

// OnModuleReconnected: Fired when a previously-dropped module reconnects
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(
    FOnSpacetimeDBModuleReconnectedDelegate,
    const FString&, ConnectionId,
    ESTDBModuleKind, Module
);

// OnInitialConnectFailed: Fired when a module's handshake fails before the session first connected
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(
    FOnSpacetimeDBInitialConnectFailedDelegate,
    const FString&, ConnectionId,
    const FString&, Error
);

// OnAuthenticationFailed delegate: Fired when browser auth fails or times out
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(
    FOnSpacetimeDBAuthFailedDelegate,
    const FString&, ErrorMessage
);

// Asset module (per-org): fired when the `{org_slug}-assets` connection opens successfully.
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(
    FOnAssetModuleConnectedDelegate,
    UTTaDbConnection*, Connection,
    FSpacetimeDBIdentity, Identity
);

// Asset module: fired when the connection drops or fails to establish (Error is empty on clean close).
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(
    FOnAssetModuleDisconnectedDelegate,
    const FString&, Error
);

/**
* Contains all parameters required to initiate a connection
* to a Spacetime dual-module instance (Core + Telemetry).
*/
USTRUCT(BlueprintType)
struct STDBINTEGRATION_API FSpacetimeConnectionParams
{
    GENERATED_BODY()

public:
    /** A unique identifier for this specific connection instance (also used as project name). */
    UPROPERTY(BlueprintReadWrite, Category = "SpacetimeDB|Connection")
    FString ConnectionName;

    /** The full WebSocket URI of the Spacetime server (e.g., "ws://localhost:3000"). */
    UPROPERTY(BlueprintReadWrite, Category = "SpacetimeDB|Connection")
    FString Uri;

    /** The OIDC authentication token (IdToken) used to authenticate the connection. */
    UPROPERTY(BlueprintReadWrite, Category = "SpacetimeDB|Connection")
    FString Token;

    /** Derive management module name from ConnectionId (e.g., "TurboTwin" -> "TurboTwin-core") */
    FString GetManagementModuleName() const { return TEXT("db-core-module"); }

    /** Derive core module name from ConnectionId (e.g., "TurboTwin" -> "TurboTwin-core") */
    FString GetCoreModuleName() const { return ConnectionName + TEXT("-core"); }

    /** Derive telemetry module name from ConnectionId (e.g., "TurboTwin" -> "TurboTwin-telemetry") */
    FString GetTelemetryModuleName() const { return ConnectionName + TEXT("-telemetry"); }

    /** Derive multiplayer module name from org config (e.g., "ttdev" -> "ttdev-mp"). Org-level, not project-level. */
    static FString GetMultiplayerModuleName();

    /** Derive asset module name from org config (e.g., "ttdev" -> "ttdev-assets"). Org-level, not project-level. */
    static FString GetAssetModuleName();
};

/**
* Tracks the connection status of both modules during connection establishment
*/
USTRUCT()
struct FPendingModuleConnection
{
    GENERATED_BODY()

    UPROPERTY()
    bool bCoreConnected = false;

    UPROPERTY()
    bool bTelemetryConnected = false;

    UPROPERTY()
    bool bMultiplayerConnected = false;

    /** False when the project has no Telemetry deployment: no Telemetry socket is opened or waited for. */
    UPROPERTY()
    bool bTelemetryRequired = true;

    UPROPERTY()
    FString Token;

    bool IsFullyConnected() const
    {
        return bCoreConnected && (bTelemetryConnected || !bTelemetryRequired) && bMultiplayerConnected;
    }
};

/**
* Container holding both Core and Telemetry module connections
*/
USTRUCT(BlueprintType)
struct FTurboTwinModuleConnections
{
    GENERATED_BODY()

    /** Core module connection (<ConnectionId>-core) */
    UPROPERTY()
    TObjectPtr<UTTcDbConnection> CoreConnection;

    /** Telemetry module connection (<ConnectionId>-telemetry); null when the project has no Telemetry deployment */
    UPROPERTY()
    TObjectPtr<UTTtDbConnection> TelemetryConnection;

    /** Multiplayer module connection ({org}-mp) */
    UPROPERTY()
    TObjectPtr<UTmpDbConnection> MultiplayerConnection;
};

UCLASS()
class STDBINTEGRATION_API USTDBConnectionManager : public UEngineSubsystem
{
    GENERATED_BODY()

public:
    // Called when the subsystem is initialized
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;

    // Called when the subsystem is de-initialized
    virtual void Deinitialize() override;

    // Call this to begin the connection process (connects to both Core and Telemetry modules)
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    void ConnectToSpacetimeDB(const FString& ConnectionId, const FString& Uri, const FString& Token, const bool& bIsManagement);

    /**
     * Connect to a project using the USTDBOrganizationSubsystem to derive module names.
     * This uses the project information from the admin database to construct
     * the correct Core and Telemetry database names.
     *
     * @param ProjectName The project name from admin database (e.g., "snowdondemo")
     * @param ServerUri The Spacetime server URI (e.g., "wss://<your instance>")
     */
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    void ConnectToProjectByName(const FString& ProjectName, const FString& ServerUri);

    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    void MakeSpacetimeManagementConnection(FSpacetimeConnectionParams ConnectionParams);

    // Call this to create a new dtdl interface
    UPROPERTY(BlueprintAssignable, Category = "SpacetimeDB|Events")
    FOnSpacetimeManagementConnectedDelegate OnManagementConnected;

    UPROPERTY(BlueprintAssignable, Category = "SpacetimeDB|Events")
    FOnSpacetimeDBConnectedDelegate OnConnected;

    UPROPERTY(BlueprintAssignable, Category = "SpacetimeDB|Events")
    FOnSpacetimeDBDisconnectedDelegate OnDisconnected;

    /** Fired when a specific module connection drops. Identifies which module (Core/Telemetry/Multiplayer). */
    UPROPERTY(BlueprintAssignable, Category = "SpacetimeDB|Events")
    FOnSpacetimeDBModuleDisconnectedDelegate OnModuleDisconnected;

    /** Fired when a previously-dropped module successfully reconnects. */
    UPROPERTY(BlueprintAssignable, Category = "SpacetimeDB|Events")
    FOnSpacetimeDBModuleReconnectedDelegate OnModuleReconnected;

    /**
     * Fired when a module's handshake fails (e.g. the gateway answers 502) before the session
     * ever connected. The failed module keeps retrying on the reconnect backoff, and OnConnected
     * still fires once every module is in.
     */
    UPROPERTY(BlueprintAssignable, Category = "SpacetimeDB|Events")
    FOnSpacetimeDBInitialConnectFailedDelegate OnInitialConnectFailed;

    /** Fired when browser authentication fails or times out */
    UPROPERTY(BlueprintAssignable, Category = "SpacetimeDB|Events")
    FOnSpacetimeDBAuthFailedDelegate OnAuthenticationFailed;

    // New function to check the connection status
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    bool IsConnected(const FString& ConnectionId) const;

    // NEW: An explicit function to disconnect.
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    void Disconnect(const FString& ConnectionId);

    /** Disconnects all active connections. */
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    void DisconnectAll();

    /**
     * @brief Force a fresh reconnect of every dropped module of a project connection, now.
     *
     * For each of Core, Telemetry and Multiplayer whose socket is not open (plus the org
     * asset module when it is down), any stale pending handshake is torn down, the retry
     * budget is reset (also after auto-reconnect gave up) and a new attempt is issued on the
     * next tick, with the usual handshake watchdog and backoff behind it. Modules that are
     * still connected are left alone. No-op during an intentional disconnect.
     *
     * Stable entry point for "Reconnect" / "Rejoin" UI; UTurboTwinSubsystem::ReconnectNow
     * forwards here with the current session's connection id.
     *
     * @param ConnectionId Project connection id (the session's connection name).
     */
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    void ReconnectNow(const FString& ConnectionId);

    /**
     * @brief Has auto-reconnect given up on any project module of this connection?
     *
     * True once Core, Telemetry or Multiplayer ran out of its retry budget, after which no
     * further attempt is made until ReconnectNow is called.
     *
     * @param ConnectionId Project connection id (the session's connection name).
     */
    UFUNCTION(BlueprintPure, Category = "SpacetimeDB")
    bool HasReconnectGivenUp(const FString& ConnectionId) const;

    /** Get both core and telemetry connections for a ConnectionId */
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    FTurboTwinModuleConnections GetModuleConnections(const FString& ConnectionId);

    /** Get only the core connection for a ConnectionId */
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    UTTcDbConnection* GetManagementConnection() { return ManagementConnection; };

    /** Get only the core connection for a ConnectionId */
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    UTTcDbConnection* GetCoreConnection(const FString& ConnectionId);

    /** Get only the telemetry connection for a ConnectionId (nullptr when not connected or not deployed, see HasTelemetryModule) */
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    UTTtDbConnection* GetTelemetryConnection(const FString& ConnectionId);

    /**
     * @brief Does this project connection have a Telemetry module?
     *
     * False when the project has no Telemetry deployment (a new project deploys Core only):
     * no Telemetry socket is opened or reconnected, and OnConnected passes a null
     * TelemetryConnection. Decided when the connection is made, from the org's
     * module_deployment rows (USTDBOrganizationSubsystem::HasTelemetryDeployment).
     */
    UFUNCTION(BlueprintPure, Category = "SpacetimeDB")
    bool HasTelemetryModule(const FString& ConnectionId) const { return !ConnectionsWithoutTelemetry.Contains(ConnectionId); }

    /** Get only the multiplayer connection for a ConnectionId */
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    UTmpDbConnection* GetMultiplayerConnection(const FString& ConnectionId);

    /**
     * @brief DEBUG/TEST — kill a live module socket as if the network dropped under us.
     *
     * Closes the websocket straight on the SDK connection object, deliberately bypassing
     * USTDBConnectionManager::Disconnect(). That bypass is the entire point: Disconnect()
     * raises `bDisconnectingIntentionally`, which suppresses ScheduleModuleReconnect. Going
     * direct leaves the flag false, so OnCoreModuleDisconnect takes the *spontaneous drop*
     * branch — ESTDBReconnectReason::NetworkDrop plus an auto-reconnect.
     *
     * This is the ONLY faithful way to reproduce the reconnect state-leak from the editor or
     * a packaged build. The UI Disconnect button does NOT reproduce it: that path runs
     * EndSTDBSession -> ResetBindings -> UnsubscribeGlobals and ClearTwins, which happens to
     * scrub the very bookkeeping that leaks here. TurboTwin.DumpSubscriptionState shows it.
     *
     * @param ConnectionId Project connection id. Empty picks the first live connection.
     * @param Module       Which module's socket to close.
     * @return true if a socket was actually closed.
     */
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Debug")
    bool SimulateSocketDrop(const FString& ConnectionId, ESTDBModuleKind Module);

    /** DEBUG — id of the first tracked project connection, or "" when none. */
    UFUNCTION(BlueprintPure, Category = "SpacetimeDB|Debug")
    FString GetFirstConnectionId() const;

    //~ Begin Asset module (per-org, lazy lifecycle — mirrors bug-report)

    /** Open a per-org `{org_slug}-assets` connection. Idempotent. */
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Asset")
    void ConnectAssetModule(const FString& ServerUri, const FString& ModuleName, const FString& Token);

    /** Close the asset connection if it's open. */
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Asset")
    void DisconnectAssetModule();

    /** Pointer to the live asset connection (nullptr when not connected). */
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Asset")
    UTTaDbConnection* GetAssetConnection() const { return AssetConnection; }

    /** Convenience: has the asset OnConnect event fired and the connection is still alive? */
    UFUNCTION(BlueprintPure, Category = "SpacetimeDB|Asset")
    bool IsAssetConnected() const { return bAssetConnected && AssetConnection != nullptr; }

    /** Fired when the asset connection is fully open. */
    UPROPERTY(BlueprintAssignable, Category = "SpacetimeDB|Asset")
    FOnAssetModuleConnectedDelegate OnAssetModuleConnected;

    /** Fired when the asset connection drops or fails to establish. */
    UPROPERTY(BlueprintAssignable, Category = "SpacetimeDB|Asset")
    FOnAssetModuleDisconnectedDelegate OnAssetModuleDisconnected;

    //~ End Asset module

    /** Get all active connection IDs */
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    TArray<FString> GetActiveConnectionIds() const;

    /**
     * Enable or disable automatic authentication for connections.
     * When enabled, the connection manager will attempt to use tokens
     * from UWorkOSAuthSubsystem automatically.
     *
     * @param bEnabled True to enable auto-authentication
     */
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Auth")
    void SetAuthenticationEnabled(bool bEnabled);

    /**
     * Set whether authentication is required for connections.
     * When true, connections will fail if no valid auth token is available.
     *
     * @param bRequired True to require authentication
     */
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Auth")
    void SetAuthenticationRequired(bool bRequired);

    /**
     * Check if authentication is currently enabled.
     *
     * @return True if authentication is enabled
     */
    UFUNCTION(BlueprintPure, Category = "SpacetimeDB|Auth")
    bool IsAuthenticationEnabled();

    /**
     * Check if authentication is currently required.
     *
     * @return True if authentication is required
     */
    UFUNCTION(BlueprintPure, Category = "SpacetimeDB|Auth")
    bool IsAuthenticationRequired();

    /** Returns the reason for the current reconnection, or None if this is the initial connection. */
    UFUNCTION(BlueprintPure, Category = "SpacetimeDB")
    ESTDBReconnectReason GetReconnectReason() const { return CurrentReconnectReason; }

    /** Clears the reconnect reason after the full reconnection cycle completes. */
    void ClearReconnectReason() { CurrentReconnectReason = ESTDBReconnectReason::None; }

protected:

    // Delegate handlers for Management module connection events
    UFUNCTION()
    void OnManagementModuleConnect(UTTcDbConnection* Connection, FSpacetimeDBIdentity Identity, const FString& Token);

    UFUNCTION()
    void OnManagementModuleDisconnect(UTTcDbConnection* Connection, const FString& Error);

    // Delegate handlers for Core module connection events
    UFUNCTION()
    void OnCoreModuleConnect(UTTcDbConnection* Connection, FSpacetimeDBIdentity Identity, const FString& Token);

    UFUNCTION()
    void OnCoreModuleDisconnect(UTTcDbConnection* Connection, const FString& Error);

    // Delegate handlers for Telemetry module connection events
    UFUNCTION()
    void OnTelemetryModuleConnect(UTTtDbConnection* Connection, FSpacetimeDBIdentity Identity, const FString& Token);

    UFUNCTION()
    void OnTelemetryModuleDisconnect(UTTtDbConnection* Connection, const FString& Error);

    // Delegate handlers for Multiplayer module connection events
    UFUNCTION()
    void OnMultiplayerModuleConnect(UTmpDbConnection* Connection, FSpacetimeDBIdentity Identity, const FString& Token);

    UFUNCTION()
    void OnMultiplayerModuleDisconnect(UTmpDbConnection* Connection, const FString& Error);

    // Failed-handshake handlers (the SDK reports these apart from OnDisconnect)
    UFUNCTION()
    void OnCoreModuleConnectError(const FString& Error);

    UFUNCTION()
    void OnTelemetryModuleConnectError(const FString& Error);

    UFUNCTION()
    void OnMultiplayerModuleConnectError(const FString& Error);

    UFUNCTION()
    void OnAssetModuleConnectError(const FString& Error);

    /** Retry the project-session sockets of one module kind whose handshake just failed. */
    void HandleModuleConnectError(const TArray<FString>& FailedConnectionIds, ESTDBModuleKind Module, const FString& Error);

    // Delegate handlers for Asset module connection events
    UFUNCTION()
    void OnAssetModuleConnect(UTTaDbConnection* Connection, FSpacetimeDBIdentity Identity, const FString& Token);

    UFUNCTION()
    void OnAssetModuleDisconnect(UTTaDbConnection* Connection, const FString& Error);

    UFUNCTION()
    void OnAuthLoginSuccess(const FWorkOSAuthTokenData& TokenData);

    UFUNCTION()
    void OnAuthLoginFailure(const FString& ErrorMessage);

    //~ Token Expiration Callbacks

    UFUNCTION()
    void OnAuthTokenExpiringSoon(int32 SecondsUntilExpiry);

    UFUNCTION()
    void OnAuthTokenExpired();

    /** Handler for token refresh/update. Live sockets are left alone (the server only
     * validates the JWT at the WebSocket handshake); the fresh token is read from the
     * auth subsystem wherever a new socket is opened. */
    UFUNCTION()
    void OnAuthTokenUpdated(UWorkOSAuthToken* Token);

private:

    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    void MakeSpacetimeDBConnection(FSpacetimeConnectionParams ConnectionParams);

    /** Helper to check if both modules are connected and broadcast OnConnected event */
    void CheckAndBroadcastFullConnection(const FString& ConnectionId, struct FSpacetimeDBIdentity Identity);

    // An array to temporarily store connection params waiting for Auth login to be completed.
    UPROPERTY()
    TArray<FSpacetimeConnectionParams> PendingConnectionAfterLogin;

    // Map of ConnectionId -> Module Connections (holds both Core and Telemetry connections)
    UPROPERTY()
    TMap<FString, FTurboTwinModuleConnections> Connections;

    // Map to track pending connections (waiting for both modules to connect)
    UPROPERTY()
    TMap<FString, FPendingModuleConnection> PendingConnections;

    // Temporary maps to associate connection objects with ConnectionId during connection process
    UPROPERTY()
    TMap<TObjectPtr<UTTcDbConnection>, FString> PendingCoreConnectionIds;

    UPROPERTY()
    TMap<TObjectPtr<UTTtDbConnection>, FString> PendingTelemetryConnectionIds;

    UPROPERTY()
    TMap<TObjectPtr<UTmpDbConnection>, FString> PendingMultiplayerConnectionIds;

    /** Whether to use authentication subsystem for connections */
    UPROPERTY()
    bool bUseAuthentication = false;

    /** Whether to require authentication (fail if no token available) */
    UPROPERTY()
    bool bRequireAuthForConnection = false;

    // Asset module (per-org, lazy-connected from UTurboTwinAssetMountSubsystem
    // or any consumer that needs `Asset` / `AssetFile` / `AssetMetadata`).
    UPROPERTY()
    TObjectPtr<UTTaDbConnection> AssetConnection = nullptr;

    UPROPERTY()
    bool bAssetConnected = false;

    /**
     * Server URI and module name of the last requested asset connection, kept so a
     * spontaneous drop can rebuild it (the token is NOT kept — it is short-lived and
     * re-minted per attempt). Cleared by DisconnectAssetModule: an empty module name is
     * what tells OnAssetModuleDisconnect the drop was intentional, since that callback
     * can arrive after DisconnectAll has already lowered bDisconnectingIntentionally.
     */
    UPROPERTY()
    FString AssetServerUri;

    UPROPERTY()
    FString AssetModuleName;

    /** Controller key for the asset module's reconnect slot (empty until first connect). */
    FName AssetReconnectKey() const { return MakeReconnectKey(AssetModuleName, ESTDBModuleKind::Asset); }

    UPROPERTY()
    UTTcDbConnection* ManagementConnection;

    UPROPERTY()
    UTTcDbConnection* PendingManagementConnection;

    UPROPERTY()
    FString ManagementConnectionName;

    UPROPERTY()
    bool bIsManagementConnection = false;

    /** Whether auth delegates have been bound */
    bool bAuthDelegatesBound = false;

    /** Ensure auth delegates are bound (lazy binding for initialization order) */
    void EnsureAuthDelegatesBound(UWorkOSAuthSubsystem* AuthSubsystem);

    /** Map of ConnectionId -> URI (for reconnection after token refresh) */
    UPROPERTY()
    TMap<FString, FString> ConnectionUris;

    /**
     * ConnectionIds whose project has no Telemetry deployment, set by MakeSpacetimeDBConnection.
     * Reconnects follow it too; a Telemetry deployed while the client runs is picked up on the next connect.
     */
    TSet<FString> ConnectionsWithoutTelemetry;

    //~ Begin Auto-Reconnect

    /**
     * Shared, binding-agnostic reconnect scheduler (owns backoff, ticker, and retry state).
     * The same controller type is reusable by customer-side connection subsystems so the
     * reconnect logic is not duplicated per module. See USTDBReconnectController.
     */
    UPROPERTY()
    TObjectPtr<USTDBReconnectController> ReconnectController;

    /** Build the controller key that identifies a (connection, module) reconnect slot. */
    static FName MakeReconnectKey(const FString& ConnectionId, ESTDBModuleKind Module);

    /** Set to true during intentional disconnects to suppress auto-reconnect */
    bool bDisconnectingIntentionally = false;

    /** Tracks why the current reconnection is happening (None = initial connect). */
    ESTDBReconnectReason CurrentReconnectReason = ESTDBReconnectReason::None;

    /**
     * Schedule a reconnect attempt for a specific module with exponential backoff, or on the
     * next tick with a reset retry budget when bImmediate is set (ReconnectNow).
     */
    void ScheduleModuleReconnect(const FString& ConnectionId, ESTDBModuleKind Module, bool bImmediate = false);

    /** On any module reconnect: restart the modules that ran out of retries during the same outage. */
    void RetryGivenUpModules();

    /**
     * Tear down a module's pending (not yet connected) socket: drop it from the pending map so
     * a late connect lands on the "untracked connection" path, then close it. Used when the
     * reconnect watchdog abandons a hung handshake.
     */
    void AbandonPendingModuleConnection(const FString& ConnectionId, ESTDBModuleKind Module);

    /** Whether the module's live socket for ConnectionId is open. */
    bool IsModuleSocketActive(const FString& ConnectionId, ESTDBModuleKind Module) const;

    /**
     * Execute a single reconnect attempt for a specific module.
     * @return true if a real connection attempt was issued (advance backoff); false if it
     *         was deferred (e.g. no auth token) or skipped (intentional disconnect / session ended).
     */
    bool AttemptModuleReconnect(const FString& ConnectionId, ESTDBModuleKind Module);

    /** Cancel all pending reconnect timers. If ConnectionId is empty, cancels all. */
    void CancelReconnects(const FString& ConnectionId = TEXT(""));

    //~ End Auto-Reconnect
};
