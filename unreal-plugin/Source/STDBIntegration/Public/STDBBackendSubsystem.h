// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "BaseClasses/DigitalTwinBackendSubsystem.h"
#include "StructsEnum/STDBStructs.h"
#include "Types/Builtins.h"
#include "ModuleBindings/Types/TTcModuleRoleType.g.h"
#include "ModuleBindings/TTcSpacetimeDBClient.g.h"
#include "ModuleBindings/Types/TTcModuleUserType.g.h"
#include "STDBConnectionManager.h"
#include "STDBBackendSubsystem.generated.h"

class UTTcDbConnection;
class UTTtDbConnection;

/**
 * Represents the current state of the Spacetime session.
 */
UENUM(BlueprintType)
enum class ESTDBSessionState : uint8
{
	/** No active connection */
	Disconnected,
	/** Connection in progress */
	Connecting,
	/** Connected but not yet subscribed */
	Connected,
	/** Subscribing to tables */
	Subscribing,
	/** Fully connected, subscribed, and synced - ready for use */
	Ready,
	/** One or more (but not all) module connections have dropped */
	Degraded,
	/** An error occurred */
	Error
};

/**
 * Classification of the most recent session error, used by UI to pick an
 * appropriate error message and recovery action.
 */
UENUM(BlueprintType)
enum class ESTDBSessionErrorKind : uint8
{
	/** No error recorded. */
	None,
	/** Token was rejected, user lacks access, or WorkOS auth failed. */
	AuthFailed,
	/** Network / server / transport failure unrelated to auth. */
	ConnectionFailed,
	/** Error of unknown kind. */
	Unknown
};

//~ Begin Delegates

/** Fired when the session is fully ready (connected, subscribed, and initial state synced) */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnSTDBSessionReady, const FString&, ConnectionName);

/** Fired when user authentication/authorization completes */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnSTDBUserAuthenticated,
	ETTcModuleRoleType, RoleType,
	bool, bSuccess,
	bool, bHasRole);

/** Fired when the session disconnects */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnSTDBSessionDisconnected, const FString&, ConnectionName);

/** Fired when session state changes */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnSTDBSessionStateChanged,
	ESTDBSessionState, NewState,
	const FString&, ConnectionName);

/** Fired when a specific module's connection state changes */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnSTDBModuleHealthChanged,
	ESTDBModuleKind, Module,
	bool, bConnected);

/**
 * Fired when a module has been reconnected on a fresh websocket.
 *
 * Both network-drop and token-refresh reconnects open a brand-new websocket via
 * STDBConnectionManager, so server-side subscriptions for that module are gone.
 * Subsystems that own module-specific subscriptions (e.g. USTDBMultiplayerSubsystem)
 * must re-subscribe and reconcile cached state when this fires.
 *
 * Distinct from OnSessionReady: this is per-module and always implies the
 * subscription surface needs to be rebuilt from scratch on the fresh socket.
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnSTDBModuleTransportReconnected,
	const FString&, ConnectionName,
	ESTDBModuleKind, Module);

//~ End Delegates

/** Tracks per-module connection health for the current session. */
USTRUCT(BlueprintType)
struct FSTDBModuleHealthState
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Session")
	bool bCoreConnected = false;

	UPROPERTY(BlueprintReadOnly, Category = "Session")
	bool bTelemetryConnected = false;

	UPROPERTY(BlueprintReadOnly, Category = "Session")
	bool bMultiplayerConnected = false;

	/** False when the project has no Telemetry deployment: bTelemetryConnected stays false and is not waited for. */
	UPROPERTY(BlueprintReadOnly, Category = "Session")
	bool bTelemetryDeployed = true;

	bool IsFullyConnected() const { return bCoreConnected && (bTelemetryConnected || !bTelemetryDeployed) && bMultiplayerConnected; }
	bool IsFullyDisconnected() const { return !bCoreConnected && !bTelemetryConnected && !bMultiplayerConnected; }
	int32 GetConnectedCount() const { return (bCoreConnected ? 1 : 0) + (bTelemetryConnected ? 1 : 0) + (bMultiplayerConnected ? 1 : 0); }
};

/**
 * Backend subsystem for Spacetime integration.
 * Handles session orchestration, connection management, and user authentication.
 */
UCLASS()
class STDBINTEGRATION_API USTDBBackendSubsystem : public UDigitalTwinBackendSubsystem
{
	GENERATED_BODY()

public:

    /**
    * Initialize the subsystem with default values and prepare it for use.
    * Called by the engine when the subsystem is created.
    *
    * @param Collection Reference to a collection of subsystems, allowing this subsystem to reference others if needed.
    */
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	//~ Begin Session State Getters

	/**
	 * Gets the current active connection name.
	 * @return Current connection name, or empty string if not connected.
	 */
	UFUNCTION(BlueprintPure, Category = "Session")
	FString GetCurrentConnectionName() const { return CurrentConnectionName; }

	/**
	 * Gets the current session state.
	 * @return The current ESTDBSessionState.
	 */
	UFUNCTION(BlueprintPure, Category = "Session")
	ESTDBSessionState GetSessionState() const { return SessionState; }

	/**
	 * Has the current session reached Ready at least once? Tells a drop after being live
	 * apart from a connect that is still coming up. Cleared when the session is reset.
	 */
	UFUNCTION(BlueprintPure, Category = "Session")
	bool HasSessionReachedReady() const { return bSessionReachedReady; }

	/**
	 * Gets the user identity from the current session.
	 * @return User identity, or default if not connected.
	 */
	UFUNCTION(BlueprintPure, Category = "Session")
	FSpacetimeDBIdentity GetUserIdentity() const { return UserIdentity; }

	/**
	 * Gets the user's role type for the current project.
	 * @return User role type (Reader or Writer). Check bHasModuleRole for validity.
	 */
	UFUNCTION(BlueprintPure, Category = "Session")
	ETTcModuleRoleType GetUserRoleType() const { return UserRoleType; }

	/**
	 * Whether the user has a module role assigned.
	 * @return True if the user is in the module_user table.
	 */
	UFUNCTION(BlueprintPure, Category = "Session")
	bool HasModuleRole() const { return bHasModuleRole; }

	/**
	 * Checks if the session is fully ready (connected, subscribed, and synced).
	 * @return True if session is in Ready state.
	 */
	UFUNCTION(BlueprintPure, Category = "Session")
	bool IsSessionReady() const { return SessionState == ESTDBSessionState::Ready; }

	/**
	 * Returns the reason for the current reconnection cycle, or None if this is the initial connection.
	 * Read this in HandleBackendSessionReady to distinguish first connect from token-refresh reconnect.
	 */
	UFUNCTION(BlueprintPure, Category = "Session")
	ESTDBReconnectReason GetReconnectReason() const;

	/**
	 * Classification of the most recent session error (valid when session state is Error).
	 * UI consumers use this to pick appropriate copy and recovery actions.
	 */
	UFUNCTION(BlueprintPure, Category = "Session")
	ESTDBSessionErrorKind GetLastErrorKind() const { return LastErrorKind; }

	/**
	 * Raw error string that produced the last session error, if any.
	 * Intended for logging/diagnostics, not direct UI display.
	 */
	UFUNCTION(BlueprintPure, Category = "Session")
	const FString& GetLastErrorMessage() const { return LastErrorMessage; }

	//~ End Session State Getters

	//~ Begin Delegates

	/** Fired when session is fully ready (connected, subscribed, and synced) */
	UPROPERTY(BlueprintAssignable, Category = "Session|Events")
	FOnSTDBSessionReady OnSessionReady;

	/** Fired when user authentication/authorization completes */
	UPROPERTY(BlueprintAssignable, Category = "Session|Events")
	FOnSTDBUserAuthenticated OnUserAuthenticated;

	/** Fired when the session disconnects */
	UPROPERTY(BlueprintAssignable, Category = "Session|Events")
	FOnSTDBSessionDisconnected OnSessionDisconnected;

	/** Fired when a module_user row for this user appears or changes after the role
	 *  check found none. Nothing re-runs by itself: RecheckUserRole picks the role up. */
	FSimpleMulticastDelegate OnModuleRoleGranted;

	/** Resolve the module role again and broadcast OnUserAuthenticated, as when the
	 *  user subscription first applied. */
	void RecheckUserRole() { HandleUserSubscriptionComplete(); }

	/** Fired when session state changes */
	UPROPERTY(BlueprintAssignable, Category = "Session|Events")
	FOnSTDBSessionStateChanged OnSessionStateChanged;

	/** Fired when a specific module's connection state changes */
	UPROPERTY(BlueprintAssignable, Category = "Session|Events")
	FOnSTDBModuleHealthChanged OnModuleHealthChanged;

	/**
	 * Fired when a module has been reconnected on a fresh websocket.
	 * Subsystems owning module-specific subscriptions must re-subscribe here.
	 */
	UPROPERTY(BlueprintAssignable, Category = "Session|Events")
	FOnSTDBModuleTransportReconnected OnModuleTransportReconnected;

	/** Gets the per-module connection health for the current session. */
	UFUNCTION(BlueprintPure, Category = "Session")
	FSTDBModuleHealthState GetModuleHealth() const { return ModuleHealth; }

	//~ End Delegates

	//~ Begin Session Orchestration

	/**
	 * Starts a session connection to a Spacetime project.
	 * This orchestrates the full connection flow: connect → subscribe → authenticate.
	 * Listen to OnSessionStateChanged and OnSessionReady for progress updates.
	 *
	 * @param ConnectionName Unique name for this connection (e.g., project name).
	 * @param ServerURL The Spacetime server URL.
	 * @param Token Optional authentication token.
	 * @return True if connection process started successfully.
	 */
	UFUNCTION(BlueprintCallable, Category = "Session")
	bool StartSTDBSession(const FString& ConnectionName, const FString& ServerURL, const FString& Token = TEXT(""));

	/**
	 * Starts a management session connection to Spacetime.
	 * Used for accessing management functions before connecting to a specific project.
	 *
	 * @param ServerURL The Spacetime server URL.
	 * @param Token Optional authentication token.
	 * @return True if connection process started successfully.
	 */
	UFUNCTION(BlueprintCallable, Category = "Session")
	bool StartSTDBManagementSession(const FString& ServerURL, const FString& Token = TEXT(""));

	/**
	 * Ends the current session and disconnects from Spacetime.
	 * Cleans up all subscriptions and resets session state.
	 */
	UFUNCTION(BlueprintCallable, Category = "Session")
	void EndSTDBSession();

	/**
	 * Starts subscriptions for the current connection and waits for initial sync.
	 * Call this after the session is connected to begin receiving data.
	 *
	 * @param ProjectName The project name to subscribe to.
	 */
	UFUNCTION(BlueprintCallable, Category = "Session")
	void StartProjectSubscriptions(const FString& ProjectName);

	//~ End Session Orchestration

	//~ Begin Backend Interface

    /**
    * Initializes the backend for Spacetime using the provided configuration.
    *
    * @param Config A map of configuration parameters required to connect and authenticate with Spacetime.
    * @return true if initialization succeeds, false otherwise.
    */
    virtual bool InitializeBackend(const TMap<FString, FString>& Config) override;

    /**
    * Shut down the backend for Spacetime.
    *
    * @return true if shutdown succeeds, false otherwise.
    */
    virtual bool ShutdownBackend() override;

    /**
    * Get config parameter names and descriptions for Spacetime.
    *
    * @return true if parameters retrieved successfully, false otherwise.
    */
    virtual bool GetConfigParamsNameAndDescription(TMap<FString, FString>& OutNameToDescription) override;


    //Config


    /**
     * Validates and updates the configuration for the Spacetime backend.
     *
     * @param Config A map representing key-value pairs of configuration parameters (e.g., Host, Module).
     * @return true if the configuration is valid and updated successfully, false otherwise.
     */
    virtual bool UpdateConnectionConfig(const TMap<FString, FString>& Config) override;

    /**
     * Validates the input config without setting it for the Spacetime backend.
     *
     * @param Config A map representing key-value pairs of configuration parameters (e.g., Host, Module).
     * @return true if the configuration is valid, false otherwise.
     */
    virtual bool ValidateConnectionConfig(const TMap<FString, FString>& Config) override;

    /**
     * Retrieves the current configuration of the Spacetime backend.
     *
     * @param OutConfig A reference to a map that will be populated with the current Spacetime configuration parameters.
     * @return true if the configuration was retrieved successfully, false otherwise.
     */
    virtual bool GetConnectionConfig(TMap<FString, FString>& OutConfig) override;

    /**
     * Checks if the backend currently has a valid configuration.
     *
     * @return true if the backend is configured and connected, false otherwise.
     */
    virtual bool HasValidConfiguration() override;

    /**
    * Sets the Spacetime connection information.
    * This includes the server host and module name.
    *
    * @param NewConnectionInfo The new connection info.
    * @return true if the connection info was successfully set, false otherwise.
    */
    UFUNCTION(BlueprintCallable, Category = "Authentication")
    bool SetSTDBConnectionInfo(FSTDBAuthInfo NewConnectionInfo);

    /**
     * Retrieves the current Spacetime connection information.
     *
     * @param OutAuthenticationInfo Reference to a struct to hold the retrieved connection info.
     * @return true if connection info is set and retrieved successfully, false otherwise.
     */
    UFUNCTION(BlueprintCallable, Category = "Authentication")
    bool GetSTDBConnectionConfig(FSTDBAuthInfo& OutAuthenticationInfo);

private:

    //Config

     /**
     * Converts a map of configuration values into an FSTDBAuthInfo struct.
     *
     * @param InConfig The input map containing key-value pairs for configuration.
     * @param OutConfig A reference to an FSTDBAuthInfo struct to be populated with the parsed data.
     * @return true if the map was successfully converted, false otherwise.
     */
    bool ConvertMapToSTDBAuthInfo(const TMap<FString, FString>& InConfig, FSTDBAuthInfo& OutConfig);

    /**
     * Converts an FSTDBAuthInfo struct into a map of configuration values.
     *
     * @param InConfig The FSTDBAuthInfo struct to be converted.
     * @param OutConfig A reference to a map that will be populated with key-value configuration pairs.
     * @return true if the struct was successfully converted, false otherwise.
     */
    bool ConvertSTDBAuthInfoToMap(const FSTDBAuthInfo& InConfig, TMap<FString, FString>& OutConfig);

    /**
     * Checks if the given URL is syntactically valid.
     *
     * @param Url The URL string to validate.
     * @return true if the URL appears to be valid according to the current regex rules, false otherwise.
     */
    bool IsUrlValid(const FString& Url);

    /**
     * Cleans the given Spacetime URL by removing any leading "http://" or "https://" prefixes.
     * This ensures the host field is stored without a protocol prefix, making it easier to handle uniformly.
     *
     * @param Url The URL string to clean.
     * @return A cleaned version of the URL without leading protocols.
     */
    FString CleanSTDBUrl(const FString& Url);

    /** Cached STDB-specific configurations. */
    FSTDBAuthInfo ConnectionConfig;

	//~ Begin Auth

	/**
	 * Resolves the current user's module role from the ModuleUser table cache.
	 * Updates UserRoleType and bHasModuleRole members.
	 *
	 * @return True if the table was accessible (even if user has no role).
	 */
	bool ResolveUserRole();

	//~ End Auth

	//~ Begin Session State Management

	/**
	 * Updates the session state and broadcasts the state change delegate.
	 *
	 * @param NewState The new session state.
	 */
	void SetSessionState(ESTDBSessionState NewState);

	/**
	 * Resets all session state to defaults.
	 */
	void ResetSessionState();

	//~ End Session State Management

	//~ Begin Session State

	/** Current active connection name (used for reducer calls) */
	FString CurrentConnectionName;

	/** Current session state */
	ESTDBSessionState SessionState = ESTDBSessionState::Disconnected;

	/** User identity from the current session */
	FSpacetimeDBIdentity UserIdentity;

	/** User's role type for the current project */
	ETTcModuleRoleType UserRoleType = ETTcModuleRoleType::Reader;

	/** Whether the user has a module role assigned */
	bool bHasModuleRole = false;

	/** Per-module connection health */
	FSTDBModuleHealthState ModuleHealth;

	/** Classification of the last session error, cleared when a new session starts. */
	ESTDBSessionErrorKind LastErrorKind = ESTDBSessionErrorKind::None;

	/** Raw error string recorded alongside LastErrorKind (for logs / diagnostics). */
	FString LastErrorMessage;

	/**
	 * Whether the current session has reached the Ready state at least once.
	 * Used to distinguish "dropped during initial connect" (likely auth rejection
	 * from the Spacetime server — empty WebSocket close reason) from "dropped after
	 * being live for a while" (likely transport/network failure).
	 */
	bool bSessionReachedReady = false;

	/**
	 * Set when the core socket drops; cleared when a core rebuild consumes it or a session starts.
	 * Drops overlap, so HandleModuleReconnected recovers from this rather than from whichever
	 * module happened to reconnect last. Deliberately NOT cleared in HandleInitialStateSynced:
	 * a sync still queued from a socket that has since closed would erase a real core drop.
	 */
	bool bCoreRecoveryPending = false;

	/** Telemetry counterpart of bCoreRecoveryPending. Multiplayer needs none: it reattaches on OnModuleTransportReconnected. */
	bool bTelemetryRecoveryPending = false;

	//~ End Session State

	//~ Begin Internal Callbacks

	/** Called when Spacetime connection succeeds. */
	UFUNCTION()
	void HandleConnectionSuccess(const FString& ConnectionId, UTTcDbConnection* CoreConnection,
		UTTtDbConnection* TelemetryConnection, FSpacetimeDBIdentity Identity, const FString& TokenRef);

	/** Called when management connection succeeds. */
	UFUNCTION()
	void HandleManagementConnectionSuccess(const FString& ConnectionId, UTTcDbConnection* ManagementConnection,
		FSpacetimeDBIdentity Identity, const FString& TokenRef);

	/** Called when user subscription completes. */
	UFUNCTION()
	void HandleUserSubscriptionComplete();

	/** module_user watch while the user has no role: broadcasts OnModuleRoleGranted for this user's row. */
	UFUNCTION()
	void HandleModuleUserInsert(const FTTcEventContext& Context, const FTTcModuleUserType& NewRow);
	UFUNCTION()
	void HandleModuleUserUpdate(const FTTcEventContext& Context, const FTTcModuleUserType& OldRow, const FTTcModuleUserType& NewRow);

	/** Called when initial state sync completes. */
	UFUNCTION()
	void HandleInitialStateSynced();

	/** Called when browser authentication fails or times out. */
	UFUNCTION()
	void HandleAuthenticationFailed(const FString& ErrorMessage);

	/** Called when a specific module connection drops. */
	UFUNCTION()
	void HandleModuleDisconnected(const FString& ConnectionId, ESTDBModuleKind Module, const FString& Error);

	/** Called when a previously-dropped module reconnects. */
	UFUNCTION()
	void HandleModuleReconnected(const FString& ConnectionId, ESTDBModuleKind Module);

	/** Called when a module cannot connect at all before the session first connected (it keeps retrying). */
	UFUNCTION()
	void HandleInitialConnectFailed(const FString& ConnectionId, const FString& Error);

	/**
	 * Rebuilds core-module subscriptions after a reconnect opened a fresh socket.
	 *
	 * The auto-reconnect path (NetworkDrop / TokenRefresh) does not re-fire OnConnected,
	 * so the SubscriptionManager's cached PrimarySTDBConnection still points at the dead
	 * socket and the server holds no subscription state. This repoints it at the live
	 * connection, rebinds the core table event delegates, restarts the base project
	 * subscriptions, and replays any explicit per-twin extra-table subscriptions
	 * (SubscribeToTablesForTwin) that would otherwise be silently lost on reconnect.
	 *
	 * Also replays telemetry-module subscriptions when the telemetry socket was replaced too
	 * (full disconnect, or Core and Telemetry both dropped during a Degraded episode).
	 */
	void RecoverCoreSubscriptionsAfterReconnect();

	/**
	 * Replays telemetry-module subscriptions after the telemetry socket reconnected on its
	 * own (partial drop where the core connection stayed alive). Repoints the
	 * SubscriptionManager's telemetry connection at the fresh socket, then replays per-twin
	 * telemetry, named streams, and per-stream transforms. The core data path is untouched.
	 */
	void RecoverTelemetrySubscriptionsAfterReconnect();

	//~ End Internal Callbacks

	/** Name used for management connections. */
	FString ManagementConnectionName = TEXT("ManagementConnection");

	/** Cached server URL for reconnection. */
	FString CachedServerURL;

	/** Cached token for reconnection. */
	FString CachedToken;

	/** Whether internal delegates are currently bound. */
	bool bInternalDelegatesBound = false;

};
