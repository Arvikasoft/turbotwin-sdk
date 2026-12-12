// Copyright 2026 Arvikasoft.

#pragma once

#include <iostream>
#include "CoreMinimal.h"
#include "Subsystems/EngineSubsystem.h"
#include "Serialization/JsonSerializer.h"
#include "JsonObjectConverter.h"
#include "StructsEnum/UtilityEnums.h"
#include "StructsEnums/DTDLTwin.h"
#include "StructsEnum/AuthenticationStructs.h"
#include "Http.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "TurboTwinInterface.h"
#include "Misc/ScopedSlowTask.h"
#include "Framework/Notifications/NotificationManager.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "UtilityLibraries/FileHelperFunctions.h"
#include "StructsEnums/DTDLModel.h"
#include <GeoReferencingSystem.h>
#include "ModuleBindings/Types/TTcModuleRoleType.g.h"
#include "ModuleBindings/Types/TTcLocationModeType.g.h"
#include "ModuleBindings/Types/TTcDigitalTwinType.g.h"
#include "ModuleBindings/Types/TTcTurboTwinMetadataType.g.h"
#include "ModuleBindings/Types/TTcProjectConfigType.g.h"
#include "ModuleBindings/TTcSpacetimeDBClient.g.h"  // For FTTcEventContext
#include "StructsEnum/OrganizationStructs.h"
#include "WorkOSAuthTokenData.h"
#include "STDBBackendSubsystem.h"
#include "UI/Markers/MarkerDisplayState.h"
#include "Containers/Ticker.h"

#include "TurboTwinSubsystem.generated.h"

class ATwinActor;
class AGeoReferencingSystem;
class USTDBBackendSubsystem;
class USTDBSubscriptionManager;
class UTwinIconClusterManager;
class UCameraSettingsSaveGame;
class UWorkOSAuthSubsystem;
class USTDBOrganizationSubsystem;
class UTurboTwinAssetMountSubsystem;
class UGameViewportClient;

//~ Begin Enums

/** High-level session flow state for the login/project-selection flow. */
UENUM(BlueprintType)
enum class ESessionFlowState : uint8
{
	/** Initial / logged out */
	Disconnected,
	/** WorkOS browser login in progress */
	Authenticating,
	/** Connecting to organization DB */
	ConnectingToOrg,
	/** Org connected, waiting for project list */
	LoadingProjects,
	/** User can pick a project */
	ProjectSelection,
	/** Connecting to selected project's core+telemetry */
	ConnectingToProject,
	/** Session active */
	Connected,
	/** Something went wrong */
	Error
};

//~ End Enums

//~ Begin Structs

/** Project info for org-backed projects. */
USTRUCT(BlueprintType)
struct TURBOTWIN_API FTurboTwinProjectInfo
{
	GENERATED_BODY()

	/** Display name shown in the UI (e.g. "Snowdon Demo"); the role is RoleName */
	UPROPERTY(BlueprintReadOnly, Category = "TurboTwin|Session")
	FString DisplayName;

	/** Module/database name (e.g. "snowdondemo-core") */
	UPROPERTY(BlueprintReadOnly, Category = "TurboTwin|Session")
	FString ModuleName;

	/** Role string (e.g. "Writer", "Admin") */
	UPROPERTY(BlueprintReadOnly, Category = "TurboTwin|Session")
	FString RoleName;

	/** Org project id (the org database's project row). */
	UPROPERTY(BlueprintReadOnly, Category = "TurboTwin|Session")
	int32 ProjectId = 0;

	/** Project description from the org, may be empty. */
	UPROPERTY(BlueprintReadOnly, Category = "TurboTwin|Session")
	FString Description;

	/** True when Latitude/Longitude/Altitude hold the project's globe location. False until
	 *  the org's get_project_locations answer arrives, and for a project without one. */
	UPROPERTY(BlueprintReadOnly, Category = "TurboTwin|Session")
	bool bHasLocation = false;

	/** Degrees, WGS84. Valid when bHasLocation. */
	UPROPERTY(BlueprintReadOnly, Category = "TurboTwin|Session")
	double Latitude = 0.0;

	/** Degrees, WGS84. Valid when bHasLocation. */
	UPROPERTY(BlueprintReadOnly, Category = "TurboTwin|Session")
	double Longitude = 0.0;

	/** Meters above the ellipsoid. Valid when bHasLocation. */
	UPROPERTY(BlueprintReadOnly, Category = "TurboTwin|Session")
	double Altitude = 0.0;
};

/** Where the session bootstrap is: signing in, syncing the project, getting its startup-map level. */
enum class ETurboTwinBootstrapStage : uint8
{
	/** Nothing to show (no session starting, or the direct-login widget owns the screen). */
	Idle,
	/** Project selector path, signed out (flow state Disconnected): the Login button. */
	SignIn,
	/** Project selector path, the WorkOS login runs in the browser (flow state Authenticating). */
	WaitingForBrowser,
	/** Connecting to the organization (flow states ConnectingToOrg, LoadingProjects), or a WorkOS login inside a project connect. */
	Connecting,
	/** Project selector path, picking a project on the globe (flow state ProjectSelection). */
	ProjectSelect,
	/** Project selector path, sign-in or the organization failed (flow state Error). Try again restarts the login. */
	SignInFailed,
	/** Connecting to the project and syncing its tables, until the session is ready. */
	LoadingProject,
	/** Session ready, startup-map travel pending, level asset not requested yet (local check, or waiting for the asset tables). */
	LevelCheck,
	/** The level pak is being downloaded and mounted (RequestMount in flight). */
	Downloading,
	/** Level mounted, OpenLevel issued; ends when the map is up (LoadingSurfaces). */
	Opening,
	/** The level (or the bootstrap map, for a project without one) is up and the ground
	 *  surfaces are not settled yet. GetBootstrapStatus reports Ready once they are, when
	 *  the world has no surface subsystem, or after 60 s without ground progress. */
	LoadingSurfaces,
	/** Travel abandoned: no level asset named after the startup map. Watches the asset tables for one. */
	NoLevel,
	/** After NoLevel, a level asset named after the startup map appeared. RetryStartupMap opens it. */
	LevelAppeared,
	/** Travel abandoned for any other reason (mount failure, asset tables never applied, map missing from the pak). */
	Error,
	/** Connected, but the user has no row in the project's module_user table. Watches the table for one. */
	NoRole,
	/** After NoRole, a role was provisioned for the user. RetryProjectRole loads the project. */
	RoleGranted,
	/** Session ready and nothing left to do: the ground surfaces are settled in the startup map, or in the bootstrap map without one. The menu hides. */
	Ready
};

/**
 * Snapshot of the session bootstrap for the bootstrap menu and the load bar.
 * Filled by UTurboTwinSubsystem::GetBootstrapStatus, cheap enough to poll every frame.
 */
struct FTurboTwinBootstrapStatus
{
	/** Current stage; see ETurboTwinBootstrapStage. */
	ETurboTwinBootstrapStage Stage = ETurboTwinBootstrapStage::Idle;

	/** The project's display name from the org project list, else the connection name. */
	FString ProjectName;

	/** The organization name (TurboTwinConfig::GetOrganizationName). */
	FString OrganizationName;

	/** Twin rows received by the current subscription sync. No total: it is not known during the initial apply. */
	int32 TwinsSynced = 0;

	/** Ground surfaces the current world renders: visible, UE-renderable ground rows
	 *  (UTurboTwinSurfaceSubsystem::GetGroundSurfaceCounts total); 0 without a surface subsystem. */
	int32 SurfaceCount = 0;

	/** Of SurfaceCount, those whose geometry reached a terminal load state. */
	int32 SurfacesSettled = 0;

	/** Ground surface pak bytes on this machine and in total (UTurboTwinSurfaceSubsystem::GetGroundSurfaceDownload). */
	int64 SurfaceBytesDone = 0;
	int64 SurfaceBytesTotal = 0;

	/** Distinct visual assets (the UI calls them assets) the twins resolve to through their twin or model asset bindings. Counted at session ready. */
	int32 ModelCount = 0;

	/** Asset id of the startup map's level pak, 0 while unknown. */
	int64 LevelAssetId = 0;

	/** Size of the level pak's current file in bytes, 0 while unknown. */
	int64 LevelSizeBytes = 0;

	/** The level needs no download: its current pak is in the download cache, or the map package exists locally. */
	bool bLevelOnThisMachine = false;

	/** Level pak download progress in [0,1], -1 when unknown (no level asset, or size unknown). */
	float DownloadProgress = -1.f;

	/** Why the travel was abandoned (NoLevel, Error), or the session flow's status message
	 *  (SignIn, ProjectSelect, SignInFailed); empty otherwise. */
	FString FailReason;

	/** A WorkOS token is held (sign-in done). The Connecting checklist starts after "Signed in" then. */
	bool bSignedIn = false;

	/** The startup map's long package path this session travels (or tried to travel) to; empty without one. */
	FString StartupMapPackage;
};

//~ End Structs

//~ Begin Delegates

/** Fired when the TurboTwin session is fully ready and twins have been spawned. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnTurboTwinSessionReady, const FString&, ConnectionName);

/** Fired when user authentication/authorization completes. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnTurboTwinUserAuthenticated,
	ETTcModuleRoleType, RoleType,
	bool, bSuccess,
	bool, bHasRole);

/** Fired when the session disconnects. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnTurboTwinSessionDisconnected, const FString&, ConnectionName);

/** Fired when session fails to connect (e.g., auth timeout, connection error). */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnTurboTwinSessionError, const FString&, ErrorMessage);

/** Fired alongside OnSessionError with a classification of the failure, so UI can pick a recovery action. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnTurboTwinSessionErrorDetailed,
	ESTDBSessionErrorKind, ErrorKind,
	const FString&, ErrorMessage);

/** Dynamic delegate: session flow state changed (for Blueprints). */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnSessionFlowStateChanged, ESessionFlowState, NewState, ESessionFlowState, OldState);

/** Dynamic delegate: project list is ready (for Blueprints). */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnProjectsReady);

/** Native delegate: session flow state changed (for Slate widget AddRaw binding). */
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnSessionFlowStateChangedNative, ESessionFlowState, ESessionFlowState);

/** Native delegate: project list is ready (for Slate widget AddRaw binding). */
DECLARE_MULTICAST_DELEGATE(FOnProjectsReadyNative);

/** Fired each time a TwinActor is spawned and registered. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnTwinActorSpawned, ATwinActor*, TwinActor, const FString&, TwinId);

/** Fired each time the time-sliced twin spawn queue drains to empty. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnAllTwinsSpawned);

/** Native delegate: GetBootstrapStatus() may return something new (for Slate widget AddRaw binding). */
DECLARE_MULTICAST_DELEGATE(FOnTurboTwinBootstrapStatusChangedNative);

//~ End Delegates

UCLASS()
class TURBOTWIN_API UTurboTwinSubsystem : public UEngineSubsystem, public ITurboTwinInterface
{
	GENERATED_BODY()


	//General @Todo
	//@Todo - Implement error handling, logging and return success/false where function can fail
	//@Todo - Move this file under folder category
	
public:
	// Begin subsystem
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	// End subsystem

	//~ Begin Session Orchestration

	/**
	 * Starts a TurboTwin session by connecting to Spacetime.
	 * Uses settings from Project Settings if parameters are empty.
	 * Automatically handles: connect → subscribe → authenticate → spawn twins.
	 *
	 * @param ConnectionName Project/connection name. Empty = use default from settings.
	 * @param ServerURL Spacetime server URL. Empty = use default from settings.
	 * @param Token Optional authentication token.
	 * @return True if session start was initiated.
	 */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Session")
	bool StartSession(const FString& ConnectionName = TEXT(""), const FString& ServerURL = TEXT(""), const FString& Token = TEXT(""));

	/**
	 * Starts a management session for user authentication before connecting to a project.
	 *
	 * @param ServerURL Spacetime server URL. Empty = use default from settings.
	 * @param Token Optional authentication token.
	 * @return True if session start was initiated.
	 */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Session")
	bool StartManagementSession(const FString& ServerURL = TEXT(""), const FString& Token = TEXT(""));

	/**
	 * Runs a project after successful authentication.
	 * Starts subscriptions and waits for initial sync before spawning twins.
	 *
	 * @param ProjectName The project to run.
	 */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Session")
	void RunProject(const FString& ProjectName);

	/**
	 * Ends the current session, clears twins, and disconnects.
	 */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Session")
	void EndSession();

	/**
	 * Sets the cached world context for twin spawning.
	 * Call this from GameMode::BeginPlay to ensure twins spawn in the correct world.
	 *
	 * @param WorldContextObject The world context object (typically GameMode).
	 */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Session")
	void SetCachedWorldContext(UObject* WorldContextObject);

	//~ End Session Orchestration

	//~ Begin Session State

	/**
	 * Gets the current connection name from STDBBackendSubsystem.
	 * This is the single source of truth for connection name.
	 *
	 * @return Current connection name, or empty string if not connected.
	 */
	UFUNCTION(BlueprintPure, Category = "TurboTwin|Session")
	FString GetCurrentConnectionName() const;

	/**
	 * Is the project session fully up (connected, subscribed and synced)?
	 *
	 * Reads the backend session state, not GetSessionFlowState(): the flow state
	 * only reaches Connected through ConnectToProject, so it stays behind on the
	 * direct-login path and after a dropped connection recovers. For per-world
	 * consumers that bind OnSessionReady: a world that begins play after the
	 * event fired (startup-map travel, any later travel) checks this to catch up.
	 *
	 * @return True while the backend session is in the Ready state.
	 */
	UFUNCTION(BlueprintPure, Category = "TurboTwin|Session")
	bool IsSessionReady() const { return BackendSubsystem && BackendSubsystem->IsSessionReady(); }

	/**
	 * Is a startup-map travel pending that will destroy World?
	 *
	 * Level first: from session ready until the project's startup map is up, the
	 * bootstrap world is about to be torn down, so per-world work (twin spawns,
	 * surfaces, model loads) holds off there. The target world reads as not
	 * pending as soon as it exists, before HandleStartupMapLoaded runs (its world
	 * subsystems begin play inside LoadMap, before PostLoadMapWithWorld). Always
	 * false for a project without a startup map.
	 *
	 * @param World The world the caller would work in. Null means "pending if any
	 *              travel is pending".
	 * @return True while a travel is pending and World is not its target.
	 */
	bool IsStartupMapTravelPending(const UWorld* World) const;

	/**
	 * Snapshot of the session bootstrap (sign-in, project sync, startup-map level)
	 * for the bootstrap menu. Built from current state on every call and cheap
	 * enough to poll every frame; OnBootstrapStatusChanged says when to re-read.
	 *
	 * @return The current status; Stage is Idle when there is nothing to show.
	 */
	FTurboTwinBootstrapStatus GetBootstrapStatus() const;

	/**
	 * Fired when GetBootstrapStatus() may have changed: every stage change (the
	 * startup-map steps, backend session state, session flow state), and at most
	 * once per frame while twin rows arrive (coalesced onto the next tick, so the
	 * last broadcast of a sync burst carries the final count).
	 */
	FOnTurboTwinBootstrapStatusChangedNative OnBootstrapStatusChanged;

	/**
	 * Try the startup-map travel again after it was abandoned: the level asset has
	 * appeared since (stage LevelAppeared), or a download or mount failed (Error).
	 * Re-runs TryOpenProjectStartupMap for the current connection, which re-arms
	 * the travel and downloads and opens the level; HandleStartupMapLoaded then
	 * respawns in the level as on a first connect.
	 *
	 * @param WorldContextObject The current world. Null uses the cached world context.
	 * @return True when a travel was issued or is in flight; false in any other stage,
	 *         or when it failed again (GetBootstrapStatus says why).
	 */
	bool RetryStartupMap(UObject* WorldContextObject);

	/**
	 * Load the project once a role was provisioned (stage RoleGranted): re-resolves
	 * the module role, which runs the project as on a first connect.
	 *
	 * @return False in any other stage.
	 */
	bool RetryProjectRole();

	/**
	 * Did this session travel to the project's startup map? True once the map is up
	 * (HandleStartupMapLoaded, both the ATurboTwinGameMode and other game mode
	 * paths) until the next StartSession, or until a new travel is armed (a PIE
	 * restart on a reused connection). The load bar shows its Level stage by it.
	 * Turns true at PostLoadMapWithWorld, after the level's actors and world
	 * subsystems began play, so read it when drawing, not once at BeginPlay.
	 */
	bool DidOpenStartupMap() const { return bDidOpenStartupMap; }

	/** Current user's role type. */
	UPROPERTY(BlueprintReadOnly, Category = "TurboTwin|Session")
	ETTcModuleRoleType UserRoleType = ETTcModuleRoleType::Reader;

	/** Whether the user has a module role assigned. */
	UPROPERTY(BlueprintReadOnly, Category = "TurboTwin|Session")
	bool bHasModuleRole = false;

	//~ End Session State

	//~ Begin Delegates

	/** Fired when session is ready and twins have been spawned. */
	UPROPERTY(BlueprintAssignable, Category = "TurboTwin|Events")
	FOnTurboTwinSessionReady OnSessionReady;

	/** Fired when user authentication completes. */
	UPROPERTY(BlueprintAssignable, Category = "TurboTwin|Events")
	FOnTurboTwinUserAuthenticated OnUserAuthenticated;

	/** Fired when session disconnects. */
	UPROPERTY(BlueprintAssignable, Category = "TurboTwin|Events")
	FOnTurboTwinSessionDisconnected OnSessionDisconnected;

	/** Fired when session fails to connect (e.g., auth timeout, connection error). */
	UPROPERTY(BlueprintAssignable, Category = "TurboTwin|Events")
	FOnTurboTwinSessionError OnSessionError;

	/**
	 * Fired alongside OnSessionError with a classification of the failure kind.
	 * UI consumers can use the ErrorKind to decide whether to offer a "Sign in as
	 * different user" action (AuthFailed) or a plain Retry (ConnectionFailed).
	 */
	UPROPERTY(BlueprintAssignable, Category = "TurboTwin|Events")
	FOnTurboTwinSessionErrorDetailed OnSessionErrorDetailed;

	/** Fired when a specific module's connection state changes (dynamic, for Blueprints). */
	UPROPERTY(BlueprintAssignable, Category = "TurboTwin|Events")
	FOnSTDBModuleHealthChanged OnModuleHealthChanged;

	/** Native version of OnModuleHealthChanged for Slate widget binding via AddRaw. */
	DECLARE_MULTICAST_DELEGATE_TwoParams(FOnModuleHealthChangedNative, ESTDBModuleKind, bool);
	FOnModuleHealthChangedNative OnModuleHealthChangedNative;

	/** Gets the per-module connection health state. */
	UFUNCTION(BlueprintPure, Category = "TurboTwin|Session")
	FSTDBModuleHealthState GetModuleHealth() const;

	/**
	 * @brief Is the live session missing a module it had before?
	 *
	 * True once the session reached Ready and Core, Telemetry or Multiplayer has since
	 * dropped and not come back (auto-reconnect may still be trying, see HasReconnectGivenUp).
	 * False while the first connect is still coming up and when there is no session.
	 */
	UFUNCTION(BlueprintPure, Category = "TurboTwin|Session")
	bool IsConnectionLost() const;

	/**
	 * @brief Has auto-reconnect given up on the current session?
	 *
	 * True once a dropped project module ran out of reconnect retries. Nothing reconnects by
	 * itself after that; call ReconnectNow.
	 */
	UFUNCTION(BlueprintPure, Category = "TurboTwin|Session")
	bool HasReconnectGivenUp() const;

	/**
	 * @brief Reconnect every dropped module of the current session now.
	 *
	 * Resets the reconnect retry budget (also after auto-reconnect gave up), tears down any
	 * hung handshake and attempts on the next tick. Connected modules are left alone, and
	 * recovery (re-subscribe, OnModuleTransportReconnected) runs exactly as for an automatic
	 * reconnect. No-op without a session. Forwards to USTDBConnectionManager::ReconnectNow.
	 */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Session")
	void ReconnectNow();

	/** Fired when the session flow state changes (dynamic, for Blueprints). */
	UPROPERTY(BlueprintAssignable, Category = "TurboTwin|Events")
	FOnSessionFlowStateChanged OnSessionFlowStateChanged;

	/** Fired when the project list is ready (dynamic, for Blueprints). */
	UPROPERTY(BlueprintAssignable, Category = "TurboTwin|Events")
	FOnProjectsReady OnProjectsReady;

	/** Fired each time a TwinActor is spawned and registered. Consumer subsystems can
	 *  bind to this instead of scanning all actors in OnSessionReady. */
	UPROPERTY(BlueprintAssignable, Category = "TurboTwin|Events")
	FOnTwinActorSpawned OnTwinActorSpawned;

	/** @brief Fired each time the time-sliced spawn queue drains to empty.
	 *  Spawning is spread across frames (see TwinSpawnTimeBudgetMs), so
	 *  SpawnTwinsFromSTDB returning true only means "queue started". Bind here for
	 *  end-of-bulk-spawn work (loading screens, one-shot sweeps). Can fire more than
	 *  once per session: a later realtime insert restarts the queue, and its drain
	 *  broadcasts again, so keep handlers idempotent. */
	UPROPERTY(BlueprintAssignable, Category = "TurboTwin|Events")
	FOnAllTwinsSpawned OnAllTwinsSpawned;

	/** Native version of OnSessionFlowStateChanged (for Slate widget AddRaw binding). */
	FOnSessionFlowStateChangedNative OnSessionFlowStateChangedNative;

	/** Native version of OnProjectsReady (for Slate widget AddRaw binding). */
	FOnProjectsReadyNative OnProjectsReadyNative;

	//~ End Delegates

	//~ Begin Session Flow API

	/**
	 * Start the login flow for this world.
	 *
	 * If a project name is resolved (from -TurboTwinProject= launch arg or DefaultGame.ini),
	 * creates a UTurboTwinDirectLoginWidget and auto-connects. Otherwise starts the WorkOS
	 * login for the project selector: the bootstrap menu (UTurboTwinBootstrapMenuSubsystem)
	 * draws sign-in, the browser wait, the organization connect and the globe project
	 * selector itself, so no widget is created. Arriving already connected (the startup map
	 * after travel) only re-runs the fresh-play setup.
	 *
	 * Call from consumer GameMode::BeginPlay() instead of manually creating widgets.
	 *
	 * For the live-session strip (name, role, Disconnect), place a
	 * UTurboTwinConnectionStatusWidget wherever the host wants it.
	 *
	 * @param Title  Optional title displayed on the direct-login widget (e.g. "Acme Ops").
	 * @return The direct-login widget, or null on the project selector path.
	 */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Session")
	UWidget* ShowLoginUI(const FText& Title = FText());

	/** Pins the widget created by ShowLoginUI against GC. A bare UWidget (not
	 *  UUserWidget) gets NO GC keeper from TakeWidget, so without this strong
	 *  ref the UObject is collected while its Slate tree still renders in the
	 *  viewport, and every [this]-capturing lambda reads freed memory: garbage
	 *  status text, hidden panels reappearing, then a crash in Slate prepass
	 *  (a crash seen in packaged builds). The next ShowLoginUI call pulls the old tree
	 *  out of the viewport before replacing this, so the unpinned widget dies
	 *  with nothing still ticking it (another crash seen in packaged builds). */
	UPROPERTY()
	TObjectPtr<UWidget> ActiveLoginWidget;

	/**
	 * Entry point for the login flow.
	 * Starts WorkOS auth (or skips if already authed), connects to org DB, then project selection.
	 */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Session")
	void BeginLogin();

	/**
	 * Connect to a project by module name.
	 * Ends any existing session, starts a new one, and transitions to ConnectingToProject.
	 *
	 * @param ModuleName The module/database name (e.g. "snowdondemo-core").
	 */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Session")
	void ConnectToProject(const FString& ModuleName);

	/**
	 * Disconnect from the current project but keep auth/org alive.
	 * Returns to ProjectSelection state.
	 */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Session")
	void DisconnectFromProject();

	/**
	 * Full logout: end session, disconnect org, clear auth token.
	 * Returns to Disconnected state.
	 */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Session")
	void Logout();

	/**
	 * Clears the locally cached WorkOS auth token (in-memory + persisted SaveGame slot)
	 * and ends any active session, without calling WorkOS's logout endpoint.
	 *
	 * Intended as a recovery path when the cached token is accepted locally but
	 * rejected by Spacetime (e.g. the signed-in account has no access to the
	 * configured project). After calling this, the next StartSession() call will
	 * have no token and will trigger a fresh browser login.
	 */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Auth")
	void ForgetAuthAndReconnect();

	/**
	 * Aborts an in-flight WorkOS browser login, if one is running.
	 *
	 * EndSession()/Logout() tear down the Spacetime session but do not cancel a pending
	 * login, so its callback listener stays bound and IsLoginInProgress() stays true,
	 * making the next connect attempt queue behind the dead login until it times out.
	 * Call this when the user cancels so the next connect starts a fresh login.
	 */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Auth")
	void CancelPendingAuth();

	/**
	 * Cancel what the session flow is doing (the bootstrap menu's Cancel button): a browser
	 * login is aborted and logged out, an organization connect is logged out, a project
	 * connect is disconnected. Does nothing in any other flow state.
	 */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Session")
	void CancelSessionFlow();

	/**
	 * Connect to the project picked in the project selector (its Confirm button): remembers
	 * it as the last-used project (GetLastUsedProject), connects (ConnectToProject) and gives
	 * the connect 30 seconds before it is dropped back to the selector.
	 *
	 * @param ModuleName The project's module name (FTurboTwinProjectInfo::ModuleName).
	 */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Session")
	void ConfirmProjectSelection(const FString& ModuleName);

	/** The module name ConfirmProjectSelection last connected to on this machine, or empty. */
	UFUNCTION(BlueprintPure, Category = "TurboTwin|Session")
	FString GetLastUsedProject() const;

	/**
	 * @brief Hold the startup-map travel for the globe dive (the bootstrap menu's Confirm).
	 *
	 * While on, TryOpenProjectStartupMap does not call OpenLevel when the level is ready: it
	 * keeps the travel (stage Opening, IsStartupTravelHeld) until ReleaseHeldStartupTravel. Off
	 * opens a still-held travel at once, as if no dive had run. Nothing else turns it on, so
	 * the direct-login path, retries and every other caller keep the immediate OpenLevel.
	 */
	void SetGlobeDiveActive(bool bActive);

	/** @brief True while the globe dive holds a startup-map travel that is ready to open. */
	bool IsStartupTravelHeld() const { return !HeldTravelMap.IsEmpty(); }

	/**
	 * @brief Fade the screen to black, then open the held startup-map travel.
	 *
	 * The fade is a full-screen Slate overlay under the bootstrap menu (GlobeFadeOutSeconds),
	 * owned by this engine subsystem so it survives OpenLevel. OpenLevel is called on the
	 * first fade tick that starts black, so a black frame is on screen before LoadMap blocks.
	 * The new map fades in from PostLoadMapWithWorld (GlobeFadeInSeconds). No-op without a
	 * held travel.
	 */
	void ReleaseHeldStartupTravel();

	/**
	 * Quit (the bootstrap menu's Quit button): ends a live session, then ends PIE in the
	 * editor or quits the app.
	 *
	 * @param WorldContextObject The current world. Null uses the current play world.
	 */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Session", meta = (WorldContext = "WorldContextObject"))
	void QuitApplication(UObject* WorldContextObject);

	/**
	 * Returns the cached list of available projects (org + legacy merged).
	 */
	UFUNCTION(BlueprintPure, Category = "TurboTwin|Session")
	const TArray<FTurboTwinProjectInfo>& GetAvailableProjects() const { return CachedProjects; }

	/**
	 * Returns the current session flow state.
	 */
	UFUNCTION(BlueprintPure, Category = "TurboTwin|Session")
	ESessionFlowState GetSessionFlowState() const { return SessionFlowState; }

	/**
	 * Returns a human-readable status/error message for the current flow state.
	 */
	UFUNCTION(BlueprintPure, Category = "TurboTwin|Session")
	FString GetSessionFlowStatusMessage() const { return FlowStatusMessage; }

	//~ End Session Flow API

	//~ Begin Clustering

	/** Get the twin icon cluster manager. May be nullptr if session not active. */
	UFUNCTION(BlueprintPure, Category = "TurboTwin|Clustering")
	UTwinIconClusterManager* GetClusterManager() const { return ClusterManager; }

	/**
	 * @brief The cluster manager, created and initialized on demand.
	 *
	 * Session ready creates it for the project's twins; screens that cluster markers before
	 * any project session (the globe project selector on the bootstrap map) call this to
	 * get one running in the current world. Initializes only when the manager is not already
	 * running, so calling it every frame is cheap. Every twin already in the twin registry is
	 * registered with a freshly created manager.
	 * @return The running cluster manager.
	 */
	UTwinIconClusterManager* EnsureClusterManager();

	//~ End Clustering

	//~ Begin Marker Display Controls

	/** Hide/show all twin markers. Persisted across sessions. */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Markers")
	void SetHideAllMarkers(bool bHide);

	/** Hide/show the name labels on twin markers. Persisted across sessions. */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Markers")
	void SetHideMarkerLabels(bool bHide);

	/** Scale the distance thresholds that drive marker sizing (1.0 = default). Persisted. */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Markers")
	void SetMarkerDistanceScale(float Scale);

	/** Choose what hides a marker behind it: nothing, terrain only, or everything. Persisted. */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Markers")
	void SetMarkerOcclusionMode(EMarkerOcclusionMode Mode);

	/** Hide/show every twin's geospatial property shapes (shown by default). Persisted. */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Markers")
	void SetHideGeospatial(bool bHide);

	/** Apply a full marker-display state in one shot (single cluster apply + single save). */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Markers")
	void SetMarkerDisplayState(const FMarkerDisplayState& State);

	/** Current marker-display preferences (for initialising UI controls). */
	UFUNCTION(BlueprintPure, Category = "TurboTwin|Markers")
	FMarkerDisplayState GetMarkerDisplayState() const { return DesiredMarkerState; }

	//~ End Marker Display Controls

	/**
	 * Snapshot the camera tunables of UTurboTwinSettings into the per-user
	 * SaveGame slot (called by the camera panel on slider release / reset).
	 */
	void SaveCameraSettingsOverlay();

	/** Generates DTDL model JSON format */
	UFUNCTION(BlueprintCallable, Category = Authentication)
	FString GetJsonStringFromModel(FDTDLModel Model);

	/** Generates DTDL model JSON format */
	UFUNCTION(BlueprintCallable, Category = Authentication)
	FString LoadJSONFile(FString FilePath);

	/** Status property returns from the GetStatus() method */
	FString CurrentStatus;

	/**
	* Validates whether the given string conforms to the Digital Twin Model Identifier (DTMI) format.
	*
	* A DTMI consists of three components: scheme, path, and version.
	* - Scheme must always be "dtmi".
	* - Path is made up of one or more segments separated by colons (`:`), where each segment:
	*   - Must be non-empty.
	*   - Can only contain letters, digits, and underscores.
	*   - Cannot start with a digit or end with an underscore.
	* - Version (if present) is separated from the path by a semicolon (`;`) and must be:
	*   - A single integer (e.g., `1`), or
	*   - A two-part version (e.g., `1.2`).
	*
	* Additional rules:
	* - DTMI cannot exceed 4096 characters in length.
	* - Reserved prefixes (`dtmi:dtdl:` and `dtmi:standard:`) are not allowed.
	* - If no version is specified, the format is still valid.
	*
	* @param Id The string to validate as a DTMI.
	* @return True if the string is a valid DTMI, false otherwise.
	*/
	UFUNCTION(BlueprintPure, Category = "Model")
	bool ValidateDTMI(const FString Id);

	// @Todo - This should be an enum that is coverted to string array
	UFUNCTION(BlueprintCallable, Category = "DTDL")
	TArray<FString> GetPropertyTypes();

	// @Todo - This should be an enum that is coverted to string array
	UFUNCTION(BlueprintCallable, Category = "DTDL")
	TArray<FString> GetSchemaTypes(ESchemaGroup SchemaGroup);

	UFUNCTION(BlueprintCallable, Category = "DTDL")
	void DeleteModel(const FString& ModelFilePath);


	/**
	* Finds a twin actor in the scene by its unique Twin ID.
	* @param InTwinId - The unique identifier of the twin to find.
	* @param TwinActor - Reference to the twin actor if found.
	* @return True if a twin actor with the specified ID exists in the scene; false otherwise.
	*/
	bool GetTwinActorInSceneById(FString InTwinId, ATwinActor*& TwinActor);


	/**
	 * Retrieves all twin actors currently in the scene.
	 * @param TwinActors - Array to store references to all twin actors found in the scene.
	 * @return True if twin actors are found; false if no twin actors exist in the scene.
	 */
	bool GetAllTwinActorsInScene(TArray<ATwinActor*>& TwinActors);

	/**
	 * @brief Snapshot of the registered twin actors, appended to TwinActors.
	 *
	 * TwinActorMap is the authoritative registry of the game world's twins: twins are never
	 * placed in the editor, so every twin actor comes from a runtime spawn path and registers
	 * itself in ATwinActor::SetTwinId (and unregisters in EndPlay). A map copy therefore
	 * replaces a full-world actor scan for anything running per frame or per timer tick.
	 * Temporary/preview actors stay out of the map: they have no committed twin row.
	 *
	 * @param World Only actors belonging to this world are returned (PIE safety). Pass nullptr for all.
	 * @param TwinActors Array the valid entries are appended to.
	 */
	void GetRegisteredTwinActors(const UWorld* World, TArray<ATwinActor*>& TwinActors) const;

	/** Twin ids the spawn queue skipped because no actor class resolved. They
	 *  count as ready in the load bar: there is nothing more to wait for. */
	const TSet<FString>& GetUnspawnableTwinIds() const { return UnspawnableTwinIds; }

	/** @brief Registers a TwinActor in the registry map. Called by ATwinActor::SetTwinId. */
	void RegisterTwinActor(const FString& TwinId, ATwinActor* Actor);

	/** @brief Unregisters a TwinActor from the registry map. */
	void UnregisterTwinActor(const FString& TwinId);

	/**
	 * @brief Unregisters TwinId, but only while its entry still points at Actor.
	 *
	 * Keeps a departing actor from clobbering a replacement that already claimed the id
	 * (re-spawn of the same twin, or a twin id moved between actors).
	 */
	void UnregisterTwinActorIfCurrent(const FString& TwinId, const ATwinActor* Actor);

	//@Todo - Why does this function exist specifically for spawning in Editor, should not be a difference to spawning in Runtime and editor.
	//Rename to show what kind of twin is being spawnd (Actor) and from what data (local) ex. SpawnTwinActorsFromLocalWorkspace
	UFUNCTION(BlueprintCallable, Category = "Fetching")
	void SpawnTwinsInEditor();

	UFUNCTION(BlueprintCallable, Category = "Fetching")
	void StartFetchingRelationships();

	UFUNCTION(BlueprintCallable, Category = "Fetching")
	void StartFetchingRelationshipsLocally();

	UFUNCTION(BlueprintCallable, Category = "Fetching")
	void ShowRelationshipHighlight();

	UFUNCTION(BlueprintPure, Category = "Workspace")
	FString GetCurrentTwinFromRelationshipProcess();

	UFUNCTION(BlueprintPure, Category = "Workspace")
	float GetFetchingProgressPercent();

	UFUNCTION()
	virtual void FetchTwinsCompleted_Implementation(bool bEditor) override;

	// @Todo - Rename function, add input instead of saving using last index. Also no callback in this function, how do we know when it is done
	UFUNCTION()
	void GetTwinRelationships();

	/** @deprecated Relationships are auto-synced via Spacetime subscriptions */
	UFUNCTION(BlueprintCallable, Category = "Fetching")
	void UpdateRelationships(const FString& TwinId);

	/**
	* Deletes all twin actors in the scene
	*/
	UFUNCTION(BlueprintCallable, Category = "Twins")
	void DeleteAllTwinActors();

	UFUNCTION(BlueprintCallable, Category = "Twins")
	bool DeleteOrphanedTwinActors(TArray<ATwinActor*> ActorsToDelete);

	//~ Begin Spacetime Twin Spawning

	/**
	 * Resolves which ATwinActor subclass to spawn for a specific twin.
	 * Priority: Spacetime twin_ue_class > Spacetime model_ue_class > Unreal TwinClassFallbacks >
	 *           Unreal ModelClassFallbacks > LocationMode default > nullptr (skip).
	 *
	 * @param TwinId The unique twin identifier.
	 * @param Dtmi The DTDL model identifier.
	 * @param LocationMode The twin's location mode from TurboTwinMetadata.
	 * @param ConnectionName Optional Spacetime connection name (empty = default connection).
	 * @return The resolved class, or nullptr if the twin should not be spawned.
	 */
	UFUNCTION(BlueprintCallable, Category = "Spawning")
	static TSubclassOf<ATwinActor> ResolveTwinActorClass(
		const FString& TwinId,
		const FString& Dtmi,
		ETTcLocationModeType LocationMode,
		const FString& ConnectionName = TEXT(""));

	/**
	 * Queues every DigitalTwin row in the Spacetime cache for time-sliced spawning.
	 * Actors are spawned over the following frames under the TwinSpawnTimeBudgetMs
	 * budget (UTurboTwinSettings) instead of in one synchronous pass, so a 10k-twin
	 * project loads progressively rather than hanging the game thread.
	 * OnAllTwinsSpawned broadcasts when the queue drains. Calling again mid-drain
	 * drops and rebuilds the queue; twins that already have a live actor are skipped
	 * at dequeue time, so a rebuilt queue never duplicates survivors.
	 *
	 * @param WorldContextObject Optional world context. Pass 'this' from GameMode/Actor for PIE support.
	 *                           If nullptr, falls back to editor world detection.
	 * @param ConnectionName The name of the Spacetime connection to use.
	 * @return True if the spawn queue was started; false on missing world/connection.
	 */
	UFUNCTION(BlueprintCallable, Category = "Spawning", meta = (WorldContext = "WorldContextObject"))
	bool SpawnTwinsFromSTDB(UObject* WorldContextObject, const FString& ConnectionName);

	/**
	 * Configures the geo-referencing system using project location from Spacetime.
	 * Sets up the AGeoReferencingSystem actor in the scene with the project's origin
	 * coordinates (latitude, longitude, altitude) from the Spacetime cache.
	 *
	 * @param WorldContextObject Optional world context. Pass 'this' from GameMode/Actor for PIE support.
	 *                           If nullptr, falls back to editor world detection.
	 * @param ConnectionName The name of the Spacetime connection to get project location from.
	 * @return True if geo-referencing was configured successfully; false otherwise.
	 */
	UFUNCTION(BlueprintCallable, Category = "Spawning", meta = (WorldContext = "WorldContextObject"))
	bool SetupGeoReferencing(UObject* WorldContextObject, const FString& ConnectionName);

	/**
	 * Repositions all existing TwinActors using the current geo-referencing configuration.
	 * Called after SetupGeoReferencing to fix positions of twins that were spawned before
	 * the geo-origin was configured (during subscription sync).
	 */
	void RepositionAllTwins(UObject* WorldContextObject, const FString& ConnectionName);

	/**
	 * Teleports the player character to the project origin (0,0,0 in Unreal coordinates).
	 * This is the center of the geo-referenced area where the project origin is set.
	 * Call this after SetupGeoReferencing to move the player to the project location.
	 *
	 * @param WorldContextObject Optional world context. Pass 'this' from GameMode/Actor for PIE support.
	 *                           If nullptr, falls back to editor world detection.
	 * @return True if the player was teleported successfully; false otherwise.
	 */
	UFUNCTION(BlueprintCallable, Category = "Spawning", meta = (WorldContext = "WorldContextObject"))
	bool TeleportPlayerToProjectOrigin(UObject* WorldContextObject);

	/**
	 * Places the camera for a project open. The one entry point for every project-open
	 * path (session ready, startup map loaded or abandoned, PIE restart, a deferred
	 * geo-reference origin resolving, the end of the globe dive): call it outside any
	 * setting check. Does nothing while a startup-map travel is pending, because the
	 * world that stays applies it. Once georeferencing is final it teleports to the
	 * project's start view (project_config.start_view_id), whatever the auto-teleport
	 * setting; without one it teleports to the project origin when the project's
	 * auto_teleport_player_to_project_origin is on.
	 *
	 * @param WorldContextObject World to place the player in. If nullptr, falls back to editor world detection.
	 */
	void ApplyProjectStartPose(UObject* WorldContextObject);

	/**
	 * Clears all spawned twin actors from the scene.
	 * This is a convenience wrapper that destroys all ATwinActor instances.
	 *
	 * @param WorldContextObject Optional world context. Pass 'this' from GameMode/Actor for PIE support.
	 *                           If nullptr, falls back to editor world detection.
	 */
	UFUNCTION(BlueprintCallable, Category = "Spawning", meta = (WorldContext = "WorldContextObject"))
	void ClearTwins(UObject* WorldContextObject);

	//~ End Spacetime Twin Spawning

	/**
	 * Opens the project's startup map (drop-in level) if one is configured.
	 *
	 * Reads ProjectConfig.StartupMap (a UE package path, e.g.
	 * "/SnowdonDemo/Maps/SnowdonTowers") from the connected core module. When
	 * set, mounts the drop-in paks (content + Levels/) so the map and its meshes
	 * resolve, then issues UGameplayStatics::OpenLevel to travel to it.
	 *
	 * A bare level name ("SnowdonTowers") resolves to the published level asset's
	 * map, else to a /Game map of that name on disk after the drop-in mount. Until
	 * one exists it goes the way of a missing level pak (NoLevel once the asset
	 * tables applied), so it opens once the level is published.
	 *
	 * No-op (returns false) when no StartupMap is configured, so projects
	 * without a drop-in level keep the host's default map.
	 *
	 * Level paks: when the package is still missing after the local mount, the
	 * map stem is looked up by name among the org asset module's Pak assets and
	 * mounted through UTurboTwinAssetMountSubsystem::RequestMount; travel then
	 * happens from the mount callback against a weak world context. If the asset
	 * tables have not applied yet, the whole call is retried once when they do.
	 * The mount callback may run synchronously inside this call (warm cache).
	 *
	 * Arms the pending travel (IsStartupMapTravelPending) and abandons it on every
	 * branch that ends without one. The asset-tables wait is bounded: released at
	 * once without an asset module, else after 60 s. Also a no-op when the current
	 * world already is the startup map.
	 *
	 * NOTE (first cut): OpenLevel triggers deferred world travel — re-spawning
	 * twins and re-running geo-ref in the post-travel world is a follow-up.
	 *
	 * @return true if travel was issued, or requested asynchronously (level pak
	 *         mount in flight, or waiting for the asset tables to apply); false
	 *         when nothing will travel.
	 */
	bool TryOpenProjectStartupMap(const FString& ConnectionName, UObject* WorldContextObject);

	/**
	 * Re-run the per-play setup (geo-ref + player teleport + startup-map travel) for a
	 * PIE restart that reused the persistent Spacetime connection instead of re-firing
	 * session-ready.
	 *
	 * On a 2nd+ PIE play the login widget's "already connected" fast path returns without
	 * re-connecting, so HandleBackendSessionReady never fires and the per-play setup that
	 * lives there is skipped — leaving the player un-teleported and the startup level
	 * (its Datasmith meshes) never travelled to. This is the one entry point that runs on
	 * every PIE BeginPlay, so the widget calls this from that fast path.
	 *
	 * No-op unless EndPIE flagged a fresh play (@ref bPlaySessionEndedNeedsFreshSetup), so
	 * the post-world-travel widget re-creation within a single play stays a no-op.
	 *
	 * @param WorldContextObject The new play world (widget/pawn context). Falls back to the
	 *                           editor/game world when null or world-less.
	 */
	void EnsureFreshPlaySessionSetup(UObject* WorldContextObject);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fetching")
	bool bFetchAllrelationships = false;

	UFUNCTION(BlueprintCallable, Category = "Twins")
	FTTcDigitalTwinType CreateEmptyTwin(const FString& ModelId, const FString& TwinId);

 
	// @Todo - Setting and getting requset in an Async environment can easely go wrong.
	/**
	* 
	*/
	UFUNCTION(BlueprintCallable, Category = "Twins")
	void SetNewTwinRequested(bool NewStatus);

	UFUNCTION(BlueprintPure, Category = "Twins")
	bool GetNewTwinRequested();

private:


	FDTDLModel TempModel;
	FString CachedTwinId;  // Used by deprecated UpdateRelationships

	TArray<FString> Log;

	TArray<ATwinActor*> LevelActors;

	int32 TotallTwins = 0;
	FString CurrentProcessingTwin;
	int32 LastTwinIndex = 0;
	FProgressNotificationHandle NotifyHandle;

	UPROPERTY()
	bool bNewTwinRequested = false;


	bool ValidateDTMIWithDetailedChecks(const FString& DTMI, FString& ErrorMessage);

	bool ValidateDTMISegment(const FString& Segment, FString& ErrorMessage);

	bool ValidateDTMIVersion(const FString& Version, FString& ErrorMessage);

	/** Shutdown tools framework (clears selection + shuts down active tool). */
	void CleanupTools();

	/** Start tools framework (starts the main interaction tool). */
	void StartTools();

	//~ Begin Backend Subsystem Callbacks

	/** Called when user authentication completes via the backend subsystem. */
	UFUNCTION()
	void HandleBackendUserAuthenticated(ETTcModuleRoleType RoleType, bool bSuccess, bool bHasRole);

	/** Called when the backend session is fully ready (connected, subscribed, and synced). */
	UFUNCTION()
	void HandleBackendSessionReady(const FString& InConnectionName);

	/** Called when the backend session disconnects. */
	UFUNCTION()
	void HandleBackendSessionDisconnected(const FString& InConnectionName);

	/** Called when the backend session state changes. */
	UFUNCTION()
	void HandleBackendSessionStateChanged(ESTDBSessionState NewState, const FString& ConnectionName);

	/** Called when a specific module's connection state changes. */
	UFUNCTION()
	void HandleModuleHealthChanged(ESTDBModuleKind Module, bool bConnected);

	//~ End Backend Subsystem Callbacks

	//~ Begin Spacetime Twin Event Callbacks

	/** Called when a new twin is inserted into Spacetime - spawns a TwinActor. */
	UFUNCTION()
	void HandleSTDBTwinAdded(const FTTcDigitalTwinType& NewTwin);

	/** Called when a twin is updated in Spacetime - updates existing TwinActor. */
	UFUNCTION()
	void HandleSTDBTwinUpdated(const FTTcDigitalTwinType& OldTwin, const FTTcDigitalTwinType& NewTwin);

	/** Called when a twin is deleted from Spacetime - destroys the TwinActor. */
	UFUNCTION()
	void HandleSTDBTwinDeleted(const FTTcDigitalTwinType& DeletedTwin);

	//~ End Spacetime Twin Event Callbacks

	/** Cached reference to the backend subsystem. */
	UPROPERTY()
	TObjectPtr<USTDBBackendSubsystem> BackendSubsystem;

	/** Whether delegates are bound to the backend subsystem. */
	bool bBackendDelegatesBound = false;

	/** Whether delegates are bound to Spacetime twin events. */
	bool bSTDBTwinDelegatesBound = false;

	/** Whether geo-referencing has been successfully configured this session. */
	bool bGeoReferencingConfigured = false;

	/** Whether we are deferring geo-ref setup waiting for first twin with geo-location. */
	bool bDeferGeoRefToFirstTwin = false;

	/** TwinId of the project-location reference twin we're waiting on (non-empty == deferral active, TwinReference mode). */
	FString DeferredReferenceTwinId;

	/** Handles for the metadata insert/update delegates used by the TwinReference deferral. */
	FDelegateHandle MetadataInsertedHandle;
	FDelegateHandle MetadataUpdatedHandle;

	/** One-shot OnAssetTablesApplied binding that retries TryOpenProjectStartupMap
	 *  once the asset tables apply (level pak lookup), and the subsystem it is on.
	 *  Invalid handle == no retry pending. */
	FDelegateHandle StartupMapTablesAppliedHandle;
	TWeakObjectPtr<UTurboTwinAssetMountSubsystem> StartupMapTablesAppliedSource;

	/** The startup map a travel is pending to (package path) and the connection it
	 *  belongs to. Armed by HandleBackendSessionReady before OnSessionReady and by
	 *  TryOpenProjectStartupMap; HandleStartupMapLoaded consumes them when that
	 *  map's world comes up, AbandonStartupMapTravel when the travel will not
	 *  happen. Empty == no travel pending. */
	/** The project display name GetBootstrapStatus resolved for CachedProjectDisplayNameFor (a
	 *  connection name). Kept so a dropped org socket, whose project list empties, does not
	 *  turn the bootstrap menu title back into the slug. Mutable: filled from the const getter. */
	mutable FString CachedProjectDisplayName;
	mutable FString CachedProjectDisplayNameFor;

	FString PendingStartupMapPackage;
	FString PendingStartupMapConnection;
	FDelegateHandle PostLoadMapHandle;

	/** EnqueueTwinSpawn logged its "held for the startup map" line since the last session ready. */
	bool bStartupMapSpawnHoldLogged = false;

	//~ Begin Bootstrap Status (see GetBootstrapStatus)

	/** Stage reported once the session is ready: Ready, or one of the startup-map
	 *  stages. Changed only through SetBootstrapLevelStage. */
	ETurboTwinBootstrapStage BootstrapLevelStage = ETurboTwinBootstrapStage::Ready;

	/** HandleBackendSessionReady armed BootstrapLevelStage for this session, so
	 *  GetBootstrapStatus reports it through reconnect resyncs. Reset by StartSession
	 *  and HandleEndPIE. */
	bool bBootstrapSessionReadyHandled = false;

	/** The role check found no module_user row (stage NoRole), and one appeared since
	 *  (RoleGranted). Reset by StartSession and RetryProjectRole. */
	bool bBootstrapNoRole = false;
	bool bBootstrapRoleGranted = false;

	/** Backend OnModuleRoleGranted: NoRole -> RoleGranted. */
	void HandleModuleRoleGranted();

	/** The startup map this session travels or tried to travel to. Unlike
	 *  PendingStartupMapPackage it survives an abandoned travel (the NoLevel watch
	 *  and RetryStartupMap need it); reset by StartSession. */
	FString BootstrapMapPackage;

	/** AbandonStartupMapTravel's reason for the last abandoned travel; cleared on arming. */
	FString BootstrapFailReason;

	/** The startup map's level pak: asset id (0 unknown), current file size, and
	 *  whether it needs no download. Set where the asset id resolves (and by the
	 *  NoLevel watch), cleared with PendingStartupMapPackage. */
	int64 LevelAssetId = 0;
	int64 LevelSizeBytes = 0;
	bool bLevelOnThisMachine = false;

	/** The asset mount subsystem the level pak is looked up and mounted on. */
	TWeakObjectPtr<UTurboTwinAssetMountSubsystem> LevelAssetMount;

	/** OnPakAssetRowsChanged binding on LevelAssetMount, valid while NoLevel or LevelAppeared. */
	FDelegateHandle LevelAssetWatchHandle;

	/** Twin rows HandleSTDBTwinAdded received since the last subscription sync started. */
	int32 TwinsSyncedCount = 0;

	/** Distinct model assets of the cached twins, counted at session ready. */
	int32 BootstrapModelCount = 0;

	/** See DidOpenStartupMap. */
	bool bDidOpenStartupMap = false;

	/** FPlatformTime::Seconds of the last ground progress in LoadingSurfaces: stage entry,
	 *  then each change of the two values below. The 60 s stall cap counts from it.
	 *  Mutable: GetBootstrapStatus is const. */
	mutable double LoadingSurfacesSince = 0.0;

	/** SurfaceBytesDone and SurfacesSettled as GetBootstrapStatus last saw them in LoadingSurfaces. */
	mutable int64 LoadingSurfacesBytesSeen = 0;
	mutable int32 LoadingSurfacesSettledSeen = 0;

	/** GetBootstrapStatus resolved LoadingSurfaces to Ready; latched so a later surface
	 *  change (a layer toggled on, a new ground row) does not bring the menu back.
	 *  Reset each time LoadingSurfaces is set. Mutable: GetBootstrapStatus is const. */
	mutable bool bLoadingSurfacesResolved = false;

	/** Core-ticker handle of the next-tick OnBootstrapStatusChanged broadcast for twin rows; invalid when none is scheduled. */
	FTSTicker::FDelegateHandle BootstrapBroadcastTickerHandle;

	/** Set the startup-map stage and broadcast OnBootstrapStatusChanged. Binds the
	 *  level asset watch (HandlePakAssetRowsChanged) while NoLevel or LevelAppeared
	 *  and unbinds it in every other stage. LoadingSurfaces restarts its 60 s stall cap. */
	void SetBootstrapLevelStage(ETurboTwinBootstrapStage NewStage);

	/** The NoLevel watch: when a level asset named after the startup map (the configured
	 *  bare level name, else BootstrapMapPackage's stem)
	 *  is in the asset tables with an uploaded pak, record it and move to LevelAppeared. */
	void HandlePakAssetRowsChanged();

	/** Distinct model assets (asset-module id, else asset path) the cached twins
	 *  resolve to: the twin's own binding, else its DTMI's model binding. Walks every
	 *  twin once, so session ready only. */
	int32 CountDistinctModelAssets(const FString& ConnectionName) const;

	//~ End Bootstrap Status

	/** The plugin's BlankWorld level when the current world is the plugin's Startup
	 *  level and the project names no level of its own; empty otherwise. */
	FString BlankWorldFromPluginStartup(const UObject* WorldContextObject) const;

	/**
	 * The startup map this session should travel to, or empty when it should not.
	 * Shared by the arming in HandleBackendSessionReady and TryOpenProjectStartupMap
	 * so the two cannot disagree.
	 * A bare level name (no "/", no ".") resolves through ResolveStartupMapStem.
	 *
	 * @param ConnectionName  Core connection whose ProjectConfig.startup_map is read.
	 * @param WorldContextObject The current world; empty result when it already is the
	 *                        map. Null skips that check.
	 * @param bWarnInvalid    Log the "not a long package path" warning (TryOpen only,
	 *                        so it is not logged twice).
	 * @param OutUnresolvedStem Receives the bare level name when nothing resolves it
	 *                        (yet); untouched otherwise.
	 * @return The map's long package path, or empty.
	 */
	FString GetStartupMapTravelTarget(const FString& ConnectionName, const UObject* WorldContextObject, bool bWarnInvalid,
		FString* OutUnresolvedStem = nullptr) const;

	/**
	 * The long package path of a startup map configured as a bare level name: the
	 * published level asset's map (GetLevelMapPath) once the asset tables applied, else
	 * the /Game map TryOpenProjectStartupMap found on disk for it, else empty. Cached
	 * (StartupStemCache*): it runs on every GetBootstrapStatus poll.
	 *
	 * @param Stem               The bare level name (the level asset's name, the map's stem).
	 * @param WorldContextObject Finds the asset mount subsystem; null uses CachedWorldContext.
	 * @return The map's long package path, or empty.
	 */
	FString ResolveStartupMapStem(const FString& Stem, const UObject* WorldContextObject) const;

	/** ResolveStartupMapStem's last result (Path, empty when unresolved) and its key:
	 *  the stem and the asset tables it looked in (mount, GetPakAssetRowsGeneration). */
	mutable FString StartupStemCacheStem;
	mutable FString StartupStemCachePath;
	mutable TWeakObjectPtr<const UTurboTwinAssetMountSubsystem> StartupStemCacheMount;
	mutable int32 StartupStemCacheGeneration = MIN_int32;

	/** A bare startup-map level name and the /Game map TryOpenProjectStartupMap found
	 *  for it on disk once no level asset named it (Key, Value). Reset on every
	 *  session ready, so a level published since is looked up first again. */
	TPair<FString, FString> StartupStemOnDisk;

	/**
	 * The travel to MapPackage will not happen: clear the pending flag and queue the
	 * cached twins into the current world, which was held idle for the travel. No-op
	 * unless MapPackage is the one pending, so a stale callback cannot clear a newer
	 * travel. Surfaces and the visual load queue re-check the flag on their own.
	 * A level that failed to open travels to the plugin's BlankWorld level instead.
	 */
	void AbandonStartupMapTravel(const FString& MapPackage, const TCHAR* Reason);

	/** FCoreUObjectDelegates::PostLoadMapWithWorld. When the world is the pending
	 *  startup map, re-runs the per-world session setup the travel destroyed:
	 *  geo-referencing against the level's own GeoReferencingSystem, the project
	 *  teleport, and the cached-twin spawn (plus cluster manager re-init) for
	 *  hosts whose game mode is not ATurboTwinGameMode, which does that itself
	 *  in BeginPlay. */
	void HandleStartupMapLoaded(UWorld* World);

	/** Checks if the ProjectConfig has use_first_twin_fallback enabled. */
	bool ShouldDeferGeoRefToFirstTwin(const FString& ConnectionName);

	/**
	 * Geo-reference setup for a world the project opens in (session ready, startup map
	 * loaded, PIE restart): resolves the project origin and finalizes it, or arms the
	 * deferral (referenced twin, else first twin with a location) that finalizes it later.
	 * No-op when bAutoSetupGeoReferencingOnSessionReady is off.
	 */
	void SetupProjectGeoReferencing(UObject* WorldContext, const FString& ConnectionName);

	/** Marks geo-ref configured, repositions all twins, and (when bReTeleport) applies the project start pose again at the now-correct origin. */
	void FinalizeGeoReferencing(UObject* WorldContext, const FString& ConnectionName, bool bReTeleport);

	/** Native handler: referenced twin's metadata inserted - retry deferred geo-ref. */
	void HandleDeferredGeoRefMetadataInserted(const FTTcTurboTwinMetadataType& NewRow);

	/** Native handler: referenced twin's metadata updated - retry deferred geo-ref. */
	void HandleDeferredGeoRefMetadataUpdated(const FTTcTurboTwinMetadataType& OldRow, const FTTcTurboTwinMetadataType& NewRow);

	/** Retry SetupGeoReferencing once the referenced twin's metadata is available; re-teleports on success. */
	void TryResolveDeferredReferenceGeoRef(const FString& TwinId);

	/** Unbinds the TwinReference metadata delegates and clears the deferral state. */
	void ClearReferencedTwinGeoRefDeferral();

	/** project_config row arrived after the session started (first location set on a project that had none). */
	UFUNCTION()
	void HandleProjectConfigInserted(const FTTcEventContext& Context, const FTTcProjectConfigType& NewRow);

	/** project_config row changed: a new project location re-runs the geo-reference setup live. */
	UFUNCTION()
	void HandleProjectConfigUpdated(const FTTcEventContext& Context, const FTTcProjectConfigType& OldRow, const FTTcProjectConfigType& NewRow);

	/** Drops the current origin and any deferral, then resolves the project location again and moves twins and player to it. */
	void ReapplyProjectGeoReferencing();

	/** Set of TwinIds that existed at initial load (to filter out false "new" events from subscription replay). */
	TSet<FString> InitialTwinIds;

	/** World context object for spawning (set during StartSession). */
	UPROPERTY()
	TWeakObjectPtr<UObject> CachedWorldContext;

	//~ Begin Real-time Twin Spawning

	/** Handles real-time twin insert events from STDBSubscriptionManager. */
	void HandleRealtimeTwinInsert(const FTTcDigitalTwinType& NewTwin);

	/** Handles real-time twin delete events from STDBSubscriptionManager. */
	void HandleRealtimeTwinDelete(const FTTcDigitalTwinType& DeletedTwin);

	/** Delegate handle for OnTwinAddedNative binding. */
	FDelegateHandle RealtimeTwinAddedHandle;

	/** Delegate handle for OnTwinDeletedNative binding. */
	FDelegateHandle RealtimeTwinDeletedHandle;

	//~ End Real-time Twin Spawning

	//~ Begin Live Visual-Asset Re-linking

	/**
	 * A twin_asset_binding row for @p TwinId changed (webclient "Visual Asset"
	 * picker). Marks the twin dirty; the sweep below does the work.
	 */
	void HandleTwinAssetBindingChanged(const FString& TwinId);

	/** Same for a model_asset_binding row: every twin of that DTMI may be affected. */
	void HandleModelAssetBindingChanged(const FString& Dtmi);

	/**
	 * Ask each dirty twin's UTwinVisualModelComponent to re-resolve and swap if
	 * its visual actually changed.
	 *
	 * Coalesced onto a next-tick timer rather than run per row event: a reconnect
	 * re-inserts every binding row, and one editing click can touch several rows.
	 */
	void FlushDirtyVisuals();

	/** Twin ids whose per-twin binding changed since the last sweep. */
	TSet<FString> DirtyVisualTwinIds;

	/** DTMIs whose model binding changed since the last sweep. */
	TSet<FString> DirtyVisualDtmis;

	/** Next-tick timer running FlushDirtyVisuals; invalid when no sweep is pending. */
	FTimerHandle DirtyVisualTimerHandle;

	/** Delegate handle for OnTwinAssetBindingChangedNative binding. */
	FDelegateHandle TwinAssetBindingChangedHandle;

	/** Delegate handle for OnModelAssetBindingChangedNative binding. */
	FDelegateHandle ModelAssetBindingChangedHandle;

	/**
	 * A dtdl_interface row came or went. Model colours are ranked over the whole
	 * model set, so the hues after it shift: re-tint every twin marker. Coalesced
	 * onto a next-tick timer like FlushDirtyVisuals (a subscription apply inserts
	 * every model row).
	 */
	void HandleModelSetChanged(const FTTcDtdlInterfaceType& Model);

	/** Re-tint every twin marker for the current model set. */
	void FlushModelColors();

	/** Next-tick timer running FlushModelColors; invalid when none is pending. */
	FTimerHandle ModelColorTimerHandle;

	/** Delegate handles for OnModelAddedNative / OnModelDeletedNative. */
	FDelegateHandle ModelAddedHandle;
	FDelegateHandle ModelDeletedHandle;

	/**
	 * A turbotwin_metadata row arrived or changed its location mode. A twin skipped at
	 * spawn for lack of an actor class (None mode while DefaultNoneTwinClass is unset)
	 * gets queued again, so switching it to Static or Dynamic spawns it.
	 */
	void HandleMetadataInsertedForSpawn(const FTTcTurboTwinMetadataType& NewRow);
	void HandleMetadataUpdatedForSpawn(const FTTcTurboTwinMetadataType& OldRow, const FTTcTurboTwinMetadataType& NewRow);

	/** Delegate handles for the two handlers above. */
	FDelegateHandle SpawnMetadataInsertedHandle;
	FDelegateHandle SpawnMetadataUpdatedHandle;

	//~ End Live Visual-Asset Re-linking

	/** Twin icon cluster manager - detects and manages overlapping twin icons. */
	UPROPERTY()
	TObjectPtr<UTwinIconClusterManager> ClusterManager;

	/** Create ClusterManager if missing and register every twin of TwinActorMap with it.
	 *  Does not Initialize. Twins registered later reach it through RegisterTwinActor. */
	void CreateClusterManagerIfMissing();

	/**
	 * Durable marker-display preferences. Held on the engine subsystem (which
	 * survives session/PIE recreate) and re-applied to ClusterManager each time it
	 * is initialised. Loaded from / saved to a SaveGame slot.
	 */
	FMarkerDisplayState DesiredMarkerState;

	/** SaveGame slot name for DesiredMarkerState. */
	static const FString MarkerDisplaySaveSlot;

	/** Load DesiredMarkerState from the SaveGame slot (defaults if absent). */
	void LoadMarkerDisplayState();

	/** Persist DesiredMarkerState to the SaveGame slot. */
	void SaveMarkerDisplayState();

	/** Push DesiredMarkerState.bHideGeospatial to every registered twin's geo shapes. */
	void RefreshGeospatialVisibility();

	/**
	 * World-cleanup hook: shuts down ClusterManager when the PIE/Game world that
	 * spawned its widgets is torn down, so the next PIE start does not dereference
	 * stale UClusterExpandedGridWidget pointers held by this engine subsystem.
	 */
	void HandleWorldCleanup(UWorld* World, bool bSessionEnded, bool bCleanupResources);

	/** Delegate handle for FWorldDelegates::OnWorldCleanup binding. */
	FDelegateHandle WorldCleanupHandle;

	//~ Begin Camera Settings Overlay
	// Per-user camera-panel tweaks live in a SaveGame slot, never in DefaultGame.ini
	// (see UCameraSettingsSaveGame). This subsystem owns the lifecycle, mirroring the
	// marker-display persistence above.

	/** Delegate handle for the OnPostWorldInitialization binding that applies the per-user camera-settings overlay to game/PIE worlds. */
	FDelegateHandle CameraOverlayWorldInitHandle;

	/** SaveGame slot name for the camera-settings overlay. */
	static const FString CameraSettingsSaveSlot;

	/** In-memory copy of the per-user overlay. Loaded from the slot once per process, updated on every save. Null when the user has never tweaked the panel. */
	UPROPERTY(Transient)
	TObjectPtr<UCameraSettingsSaveGame> CameraOverlayCache;

	/** Project-default camera values captured from UTurboTwinSettings before the first apply/tweak. Restored onto the settings object on EndPIE so a later editor Project Settings save cannot bake per-user values into DefaultGame.ini. */
	UPROPERTY(Transient)
	TObjectPtr<UCameraSettingsSaveGame> CameraProjectDefaults;

	/** True once the SaveGame slot load has been attempted (so an absent slot is not re-read from disk on every world init). */
	bool bCameraOverlayLoadAttempted = false;

	/** Capture project defaults (first time), then copy the cached overlay onto the in-memory UTurboTwinSettings. Called from the world-init hook for game/PIE worlds, before camera actors BeginPlay. */
	void ApplyCameraSettingsOverlay();

	//~ End Camera Settings Overlay

	/**
	 * Set by EndPIE so the NEXT backend session-ready re-runs the per-play setup
	 * (teleport to project origin + open the project startup map) even though the
	 * persistent Spacetime connection reports the play as a NetworkDrop reconnect.
	 *
	 * A PIE stop drops the websocket unintentionally (HandleWorldCleanup keeps the
	 * session alive so there's no re-login), so the 2nd+ play comes back through the
	 * reconnect branch of HandleBackendSessionReady, which deliberately preserves
	 * player position and skips startup-map travel — correct for a genuine mid-session
	 * blip, wrong for a fresh play. Consumed exactly once. Editor-only concept: a
	 * packaged build never "restarts" a session in-process.
	 */
	bool bPlaySessionEndedNeedsFreshSetup = false;

	/**
	 * Set by DisconnectFromProject. The default map it travels to calls ShowLoginUI again,
	 * and with a project resolved (cmdline or ini) that would pick the auto-connecting
	 * DirectLoginWidget and drop the user straight back into the project they just left.
	 * While set, ShowLoginUI uses the project selector instead. Cleared on EndPIE so the
	 * next play auto-connects as usual.
	 */
	bool bUserDisconnectedFromProject = false;

#if WITH_EDITOR
	/** Handle for the FEditorDelegates::EndPIE binding (editor PIE-restart detection). */
	FDelegateHandle EndPIEHandle;

	/** EndPIE hook: flags the next session-ready as a fresh play (see bPlaySessionEndedNeedsFreshSetup). */
	void HandleEndPIE(bool bIsSimulating);
#endif

	//~ Begin Twin Spawn Caching (performance optimization)

	/** Cached GeoReferencingSystem - avoids expensive GetActorOfClass per twin (nullptr on WASM). */
	TWeakObjectPtr<UObject> CachedGeoRefSystem;

	/** TwinId → TwinActor map for O(1) lookup instead of iterating all actors. */
	UPROPERTY()
	TMap<FString, TWeakObjectPtr<ATwinActor>> TwinActorMap;

	/** See GetUnspawnableTwinIds. Cleared with the spawn queue. */
	TSet<FString> UnspawnableTwinIds;

	/** Cached World reference for spawn operations. */
	UPROPERTY()
	TWeakObjectPtr<UWorld> CachedSpawnWorld;

	/** Gets or caches the GeoReferencingSystem for coordinate conversion (returns nullptr on WASM). */
	AGeoReferencingSystem* GetCachedGeoRefSystem(UWorld* World);

	/** Clears all twin spawn caches. Called on disconnect/session end. */
	void ClearTwinSpawnCaches();

	//~ End Twin Spawn Caching

	//~ Begin Time-Sliced Twin Spawning

	/** TwinIds waiting to be spawned. Drained by TickSpawnQueue under the frame budget.
	 *  Duplicate enqueues are harmless: the dequeue-time TwinActorMap guard skips a twin
	 *  that already has a live actor. */
	TArray<FString> PendingSpawnQueue;

	/** Read position into PendingSpawnQueue (cursor instead of RemoveAt(0) shifting). */
	int32 PendingSpawnCursor = 0;

	/** Connection the queued twins spawn against (stamped when the queue starts). */
	FString PendingSpawnConnectionName;

	/** Per-drain counters for the completion log. */
	int32 SpawnDrainSpawnedCount = 0;
	int32 SpawnDrainSkippedCount = 0;

	/** Core-ticker handle driving TickSpawnQueue; invalid while the queue is idle. */
	FTSTicker::FDelegateHandle SpawnTickerHandle;

	/** Push one twin onto the spawn queue and make sure the drain ticker runs. */
	void EnqueueTwinSpawn(const FString& TwinId, const FString& ConnectionName);

	/** Per-frame drain: spawns queued twins until TwinSpawnTimeBudgetMs is spent.
	 *  Returns false (removing the ticker) once the queue is empty. */
	bool TickSpawnQueue(float DeltaTime);

	/** Spawn one twin from the current Spacetime cache row. Skips (returning false) when the
	 *  row is gone, an actor already exists, or no class resolves. */
	bool SpawnTwinFromCacheRow(const FString& TwinId, const FString& ConnectionName);

	/** Drop the queue and stop the drain ticker (world gone, subsystem teardown). */
	void ResetSpawnQueue();

	//~ End Time-Sliced Twin Spawning

	//~ Begin Session Flow State

	/** Current high-level session flow state. */
	ESessionFlowState SessionFlowState = ESessionFlowState::Disconnected;

	/** Human-readable status/error message for the current flow state. */
	FString FlowStatusMessage;

	/** Cached project list from org DB. */
	TArray<FTurboTwinProjectInfo> CachedProjects;

	/** Lookup map: ModuleName → FTurboTwinProjectInfo (for quick role lookup). */
	TMap<FString, FTurboTwinProjectInfo> ProjectLookupMap;

	/** Whether auth flow delegates (WorkOS + Org) are currently bound. */
	bool bAuthFlowDelegatesBound = false;

	/** True while ShowLoginUI runs the project selector (no project name resolved), so the
	 *  bootstrap menu draws the sign-in and selector stages. False on the direct-login path,
	 *  whose widget draws those itself. */
	bool bProjectSelectorFlow = false;

	/** One-shot timer ConfirmProjectSelection arms against a project connect that never completes. */
	FTSTicker::FDelegateHandle ConnectTimeoutHandle;

	//~ Begin Globe Dive (SetGlobeDiveActive, ReleaseHeldStartupTravel)

	/** The bootstrap menu's dive runs: TryOpenProjectStartupMap holds the travel instead of opening it. */
	bool bGlobeDiveActive = false;

	/** The startup-map travel the dive holds (OpenLevel arguments). Empty map == nothing held. */
	TWeakObjectPtr<UObject> HeldTravelContext;
	FString HeldTravelMap;

	/** ReleaseHeldStartupTravel ran: the fade opens the held travel once a black frame was painted. */
	bool bOpenHeldTravelAtBlack = false;

	/** The full-screen black overlay and the viewport it is in, while a fade runs or holds black. */
	TSharedPtr<SWidget> FadeOverlay;
	TWeakObjectPtr<UGameViewportClient> FadeViewport;

	/** Overlay opacity now, where it is heading (0 clear, 1 black), and how fast (per second, 0 = at once). */
	float FadeAlpha = 0.f;
	float FadeTarget = 0.f;
	float FadeRate = 0.f;

	/** Core ticker that animates the overlay; valid exactly while the overlay exists. */
	FTSTicker::FDelegateHandle FadeTickerHandle;

	/** TryOpenProjectStartupMap's OpenLevel: holds the travel while the globe dive runs, else opens it now. */
	void OpenStartupLevel(UObject* WorldContextObject, const FString& MapPackage);

	/** Open the held travel now, or abandon it when its world is gone. */
	void OpenHeldStartupTravel();

	/**
	 * Fade the overlay toward Target over Seconds, adding it to World's game viewport first when
	 * there is none. @return False when no overlay could be shown (no viewport, or fading in with none).
	 */
	bool StartScreenFade(UWorld* World, float Target, float Seconds);

	/** Core ticker: animate the fade, open a released travel once black was painted, remove the overlay when clear. */
	bool TickScreenFade(float DeltaTime);

	/** Take the overlay out of its viewport and forget it (the ticker stops by itself). */
	void RemoveScreenFade();

	//~ End Globe Dive

	/** Sets the session flow state and broadcasts delegates. */
	void SetSessionFlowState(ESessionFlowState NewState, const FString& Message = TEXT(""));

	/** Binds delegates to WorkOS and Org subsystems for the login flow. */
	void BindAuthFlowDelegates();

	/** Unbinds auth flow delegates. */
	void UnbindAuthFlowDelegates();

	/** Builds the merged project list from org projects + legacy settings. */
	void BuildProjectList();

	//~ Begin Auth Flow Callbacks

	/** Called when WorkOS login succeeds. */
	UFUNCTION()
	void HandleWorkOSLoginSuccess(const FWorkOSAuthTokenData& TokenData);

	/** Called when WorkOS login fails. */
	UFUNCTION()
	void HandleWorkOSLoginFailure(const FString& ErrorMessage);

	/** Called when the org subsystem user state changes. */
	UFUNCTION()
	void HandleOrgUserStateChanged(EOrgUserState NewState);

	/** Called when the org subsystem project list updates. */
	UFUNCTION()
	void HandleOrgProjectsUpdated();

	/** Called when the org connection disconnects. */
	UFUNCTION()
	void HandleOrgDisconnected(const FString& Error);

	//~ End Auth Flow Callbacks

	//~ End Session Flow State
};
