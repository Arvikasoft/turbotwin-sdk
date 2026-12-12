// Copyright 2026 Arvikasoft.


#include "TurboTwinSubsystem.h"
#include <iostream>
#include "Engine/World.h"
#include "Handlers/LogHandler.h"
#include "TurboTwinConfigOverrides.h"
#include "Widgets/TurboTwinDirectLoginWidget.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Engine/Blueprint.h"
#include "TwinActor.h"
#include "Actors/TTwinActor.h"
#include "UI/Widgets/DefaultIconWidget.h"
#include "Components/Geospatial/GeoVisualComponent.h"
#include "DigitalTwinManager.h"
#include "Handlers/WorkspaceUtility.h"
#include "Kismet/GameplayStatics.h"
#include "GenericUtilityFunctions.h"
#include "Events/TurboTwinEditorEvents.h"
#include "Handlers/ModelFunctionLibrary.h"
#include "Handlers/TwinFunctionLibrary.h"
#include <JsonHelperCommon.h>
#include "JsonHelperDTDL.h"
#include "GeoreferencingFunctionLib.h"
#include "STDBConnectionManager.h"
#include "STDBSubscriptionManager.h"
#include "STDBFunctionLibrary.h"
#include "STDBSubscriptionManager.h"
#include "ModuleBindings/TTcSpacetimeDBClient.g.h"
#include "ModuleBindings/Types/TTcTurboTwinMetadataType.g.h"
#include "ModuleBindings/Tables/TTcTurbotwinMetadataTable.g.h"
#include "ModuleBindings/Tables/TTcDigitalTwinTable.g.h"
#include "Components/TwinVisualModelComponent.h"
#include "TimerManager.h"
#include "ProjectSettings/TurboTwinSettings.h"
#include "ProjectSettings/TurboTwinProjectSettings.h"
#include "Helpers/STDBHelperUtilities.h"
#include "Helpers/DtdlHelperFunctionLibrary.h"
#include "ModuleBindings/Tables/TTcModelUeClassTable.g.h"
#include "ModuleBindings/Tables/TTcTwinUeClassTable.g.h"
#include "ModuleBindings/Tables/TTcDtdlPropertyTable.g.h"
#include "ModuleBindings/Tables/TTcProjectConfigTable.g.h"
#include "ModuleBindings/Types/TTcProjectConfigType.g.h"
#include "ModuleBindings/Tables/TTcProjectSurfaceTable.g.h"
#include "ModuleBindings/Tables/TTcTwinAssetBindingTable.g.h"
#include "ModuleBindings/Tables/TTcModelAssetBindingTable.g.h"
#include "TurboTwinPakLoader.h"
#include "Misc/PackageName.h"
#include "System/AssetMountSubsystem.h"
#include "System/TurboTwinSurfaceSubsystem.h"
#include "System/TurboTwinSavedViewsSubsystem.h"
#include "Engine/GameInstance.h"
#include "Misc/ConfigCacheIni.h"
#include "ModuleBindings/Types/TTcModelUeClassType.g.h"
#include "ModuleBindings/Types/TTcTwinUeClassType.g.h"
#include "STDBBackendSubsystem.h"
#include "Clustering/TwinIconClusterManager.h"
#include "UI/Markers/MarkerDisplaySaveGame.h"
#include "UI/Camera/CameraSettingsSaveGame.h"
#include "TurboTwinToolsFrameworkSubsystem.h"
#include "WorkOSAuthSubsystem.h"
#include "STDBOrganizationSubsystem.h"
#include "STDBMultiplayerSubsystem.h"
#include "StructsEnum/OrganizationStructs.h"
#include "Engine/GameViewportClient.h"
#include "Widgets/Layout/SBorder.h"
#include "Styling/CoreStyle.h"
#include "System/TurboTwinGameUserSettings.h"
#include "Misc/CoreDelegates.h"
#include "Misc/EngineVersionComparison.h"

#if WITH_EDITOR
#include "Editor.h"   // FEditorDelegates::EndPIE (PIE stop→start detection)
#include "Editor/UnrealEdEngine.h"
#include "UnrealEdGlobals.h" // GUnrealEd (QuitApplication ends PIE)
#endif


#define LOCTEXT_NAMESPACE "UMG"

namespace
{
	/** AbandonStartupMapTravel reasons the bootstrap status tells apart from the
	 *  generic Error: no level asset (NoLevel) and no startup map any more (Ready). */
	const TCHAR* const LevelAssetNotFoundReason = TEXT("level asset not found");
	const TCHAR* const NoStartupMapReason = TEXT("no startup map to travel to any more");
	const TCHAR* const SupersededReason = TEXT("superseded by a new session");

	/** The plugin's own levels (Content/Maps). BlankWorld is the georeferenced, otherwise
	 *  empty world a project without a usable level of its own lands in; Startup is the
	 *  sign-in level. Neither may ever hold a Cesium actor. */
	const TCHAR* const PluginBlankWorldMap = TEXT("/TurboTwin/Maps/BlankWorld");
	const TCHAR* const PluginStartupMap = TEXT("/TurboTwin/Maps/Startup");

	bool IsWorldPackage(const UWorld* World, const TCHAR* MapPackage)
	{
		// PIE prefixes the package (UEDPIE_0_BlankWorld); compare on the plain name.
		return World && UWorld::RemovePIEPrefix(World->GetOutermost()->GetName()).Equals(MapPackage, ESearchCase::IgnoreCase);
	}
}

void UTurboTwinSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem initialized"));

	// Load persisted marker-display prefs so the cluster manager can restore them
	// when it initialises for a session.
	LoadMarkerDisplayState();

	// First-run hardware benchmark, when the host configured UTurboTwinGameUserSettings.
	// Deferred to PostEngineInit: engine subsystems initialise inside UEngine::Init, before
	// UGameEngine::Init validates the user settings, and that validation wipes the ini
	// branch on a fresh install (a save made earlier would be lost). PostEngineInit still
	// runs before UGameEngine::Start loads the first map. Skipped in the editor, where it
	// would set the editor viewport's scalability.
	if (!GIsEditor)
	{
#if UE_VERSION_OLDER_THAN(5, 8, 0)
		FSimpleMulticastDelegate& PostEngineInitDelegate = FCoreDelegates::OnPostEngineInit;
#else
		FSimpleMulticastDelegate& PostEngineInitDelegate = FCoreDelegates::GetOnPostEngineInit();
#endif
		PostEngineInitDelegate.AddWeakLambda(this, []()
		{
			if (UTurboTwinGameUserSettings* Settings = Cast<UTurboTwinGameUserSettings>(GEngine->GetGameUserSettings()))
			{
				Settings->RunFirstLaunchBenchmarkIfNeeded();
			}
		});
	}

	// Apply the per-user camera-settings overlay onto the in-memory UTurboTwinSettings
	// whenever a game/PIE world spins up, before its camera controller/pawn read the
	// values in BeginPlay. Deliberately NOT applied at editor startup: that would dirty
	// the settings CDO and a later Project Settings save could bake one user's personal
	// values into DefaultGame.ini (the leak this overlay exists to prevent). HandleEndPIE
	// restores the project defaults for the same reason.
	// The graphics settings re-apply the plugin tier on the same hook: the new level's
	// Cesium tilesets need it, and the first-run benchmark may have changed the level
	// after startup applied it. Never in the editor (see ApplyPluginTier).
	CameraOverlayWorldInitHandle = FWorldDelegates::OnPostWorldInitialization.AddWeakLambda(this,
		[this](UWorld* World, const UWorld::InitializationValues)
		{
			if (World && (World->WorldType == EWorldType::PIE || World->WorldType == EWorldType::Game))
			{
				ApplyCameraSettingsOverlay();

				UTurboTwinGameUserSettings* GameSettings = GIsEditor ? nullptr : Cast<UTurboTwinGameUserSettings>(GEngine->GetGameUserSettings());
				if (GameSettings)
				{
					GameSettings->ApplyPluginTierToLoadedWorld(World);
				}
			}
		});

	// Cache reference to backend subsystem
	BackendSubsystem = GEngine->GetEngineSubsystem<USTDBBackendSubsystem>();
	if (!BackendSubsystem)
	{
		UE_LOG(LogTemp, Error, TEXT("TurboTwinSubsystem: Failed to get STDBBackendSubsystem!"));
	}

	// Bind to Spacetime twin events EARLY - before subscriptions are applied
	// This ensures we catch OnInsert events for initial twins during subscription sync
	if (!bSTDBTwinDelegatesBound)
	{
		USTDBSubscriptionManager* SubManager = GEngine->GetEngineSubsystem<USTDBSubscriptionManager>();
		if (SubManager)
		{
			SubManager->OnTwinAdded.AddDynamic(this, &UTurboTwinSubsystem::HandleSTDBTwinAdded);
			SubManager->OnTwinUpdated.AddDynamic(this, &UTurboTwinSubsystem::HandleSTDBTwinUpdated);
			SubManager->OnTwinDeleted.AddDynamic(this, &UTurboTwinSubsystem::HandleSTDBTwinDeleted);
			bSTDBTwinDelegatesBound = true;
			UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem: Bound to Spacetime twin events (early binding for initial sync)"));
		}
	}

	// Shut the cluster manager down when its PIE/Game world is torn down. Without this,
	// pressing Escape with the expanded cluster grid open leaves a stale ExpandedGridWidget
	// pointer that the next PIE's AutoConnect-driven EndSession dereferences (AV).
	WorldCleanupHandle = FWorldDelegates::OnWorldCleanup.AddUObject(
		this, &UTurboTwinSubsystem::HandleWorldCleanup);

	// The startup-map travel (TryOpenProjectStartupMap) tears down the world the
	// session was set up in. Re-run that setup once the startup map is up.
	PostLoadMapHandle = FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(
		this, &UTurboTwinSubsystem::HandleStartupMapLoaded);

#if WITH_EDITOR
	// EndPIE fires only when the user stops PIE — NOT on in-PIE level travel or a
	// transient network drop — so it's the precise signal that the next play is a
	// fresh session. A PIE stop drops the persistent Spacetime websocket unintentionally,
	// so the 2nd+ play returns as a NetworkDrop "reconnect" that would otherwise skip
	// the project teleport + startup-map travel. See HandleEndPIE / HandleBackendSessionReady.
	EndPIEHandle = FEditorDelegates::EndPIE.AddUObject(this, &UTurboTwinSubsystem::HandleEndPIE);
#endif
}

void UTurboTwinSubsystem::Deinitialize()
{
	ResetSpawnQueue();

	if (BootstrapBroadcastTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(BootstrapBroadcastTickerHandle);
		BootstrapBroadcastTickerHandle.Reset();
	}
	OnBootstrapStatusChanged.Clear();

	if (FadeTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(FadeTickerHandle);
		FadeTickerHandle.Reset();
	}
	RemoveScreenFade();

	FWorldDelegates::OnWorldCleanup.Remove(WorldCleanupHandle);
	WorldCleanupHandle.Reset();

	FCoreUObjectDelegates::PostLoadMapWithWorld.Remove(PostLoadMapHandle);
	PostLoadMapHandle.Reset();

	FWorldDelegates::OnPostWorldInitialization.Remove(CameraOverlayWorldInitHandle);
	CameraOverlayWorldInitHandle.Reset();

#if WITH_EDITOR
	FEditorDelegates::EndPIE.Remove(EndPIEHandle);
	EndPIEHandle.Reset();
#endif

	// Unbind real-time twin delegates
	USTDBSubscriptionManager* SubMgr = GEngine ? GEngine->GetEngineSubsystem<USTDBSubscriptionManager>() : nullptr;
	if (SubMgr)
	{
		if (RealtimeTwinAddedHandle.IsValid())
		{
			SubMgr->OnTwinAddedNative.Remove(RealtimeTwinAddedHandle);
			RealtimeTwinAddedHandle.Reset();
		}
		if (RealtimeTwinDeletedHandle.IsValid())
		{
			SubMgr->OnTwinDeletedNative.Remove(RealtimeTwinDeletedHandle);
			RealtimeTwinDeletedHandle.Reset();
		}
		if (TwinAssetBindingChangedHandle.IsValid())
		{
			SubMgr->OnTwinAssetBindingChangedNative.Remove(TwinAssetBindingChangedHandle);
			TwinAssetBindingChangedHandle.Reset();
		}
		if (ModelAssetBindingChangedHandle.IsValid())
		{
			SubMgr->OnModelAssetBindingChangedNative.Remove(ModelAssetBindingChangedHandle);
			ModelAssetBindingChangedHandle.Reset();
		}
		SubMgr->OnModelAddedNative.Remove(ModelAddedHandle);
		SubMgr->OnModelDeletedNative.Remove(ModelDeletedHandle);
		ModelAddedHandle.Reset();
		ModelDeletedHandle.Reset();
		SubMgr->OnTwinMetadataInsertedNative.Remove(SpawnMetadataInsertedHandle);
		SubMgr->OnTwinMetadataUpdatedNative.Remove(SpawnMetadataUpdatedHandle);
		SpawnMetadataInsertedHandle.Reset();
		SpawnMetadataUpdatedHandle.Reset();
	}

	// Unbind delegates from backend subsystem
	if (BackendSubsystem && bBackendDelegatesBound)
	{
		BackendSubsystem->OnUserAuthenticated.RemoveAll(this);
		BackendSubsystem->OnSessionReady.RemoveAll(this);
		BackendSubsystem->OnSessionDisconnected.RemoveAll(this);
		BackendSubsystem->OnSessionStateChanged.RemoveAll(this);
		BackendSubsystem->OnModuleRoleGranted.RemoveAll(this);
		bBackendDelegatesBound = false;
	}

	// Unbind auth flow delegates
	UnbindAuthFlowDelegates();

	OnSessionReady.Clear();
	OnUserAuthenticated.Clear();
	OnSessionDisconnected.Clear();
	OnSessionError.Clear();
	OnSessionFlowStateChanged.Clear();
	OnProjectsReady.Clear();

	UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem deinitialized"));
}

void UTurboTwinSubsystem::CleanupTools()
{
	if (!CachedWorldContext.IsValid()) return;
	UWorld* World = CachedWorldContext.Get()->GetWorld();
	if (!World) return;

	if (auto* ToolsSub = World->GetSubsystem<UTurboTwinToolsFrameworkSubsystem>())
	{
		ToolsSub->ShutdownMainToolOnSessionEnd();
	}
}

void UTurboTwinSubsystem::StartTools()
{
	if (!CachedWorldContext.IsValid()) return;
	UWorld* World = CachedWorldContext.Get()->GetWorld();
	if (!World) return;

	if (auto* ToolsSub = World->GetSubsystem<UTurboTwinToolsFrameworkSubsystem>())
	{
		ToolsSub->StartMainTool();
	}
}

//~ Begin Session Orchestration

bool UTurboTwinSubsystem::StartSession(const FString& ConnectionName, const FString& ServerURL, const FString& Token)
{
	if (!BackendSubsystem)
	{
		UE_LOG(LogTemp, Error, TEXT("TurboTwinSubsystem::StartSession - BackendSubsystem not available!"));
		return false;
	}

	// Reset delegate state at the START of each new session to handle database switching correctly
	// This ensures delegates will be rebound when the Subscribing state is reached
	if (bSTDBTwinDelegatesBound)
	{
		USTDBSubscriptionManager* SubManager = GEngine->GetEngineSubsystem<USTDBSubscriptionManager>();
		if (SubManager)
		{
			SubManager->OnTwinAdded.RemoveDynamic(this, &UTurboTwinSubsystem::HandleSTDBTwinAdded);
			SubManager->OnTwinUpdated.RemoveDynamic(this, &UTurboTwinSubsystem::HandleSTDBTwinUpdated);
			SubManager->OnTwinDeleted.RemoveDynamic(this, &UTurboTwinSubsystem::HandleSTDBTwinDeleted);
		}
		bSTDBTwinDelegatesBound = false;
		UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem::StartSession - Reset delegate bindings for new session"));
	}

	// Clear spawn caches for fresh start
	ClearTwinSpawnCaches();

	// Fresh bootstrap status. A travel an earlier session left pending stays pending
	// until this session's ready abandons it (HandleBackendSessionReady).
	TwinsSyncedCount = 0;
	BootstrapModelCount = 0;
	bBootstrapSessionReadyHandled = false;
	bBootstrapNoRole = false;
	bBootstrapRoleGranted = false;
	bDidOpenStartupMap = false;
	BootstrapMapPackage.Reset();
	BootstrapFailReason.Reset();
	LevelAssetId = 0;
	LevelSizeBytes = 0;
	bLevelOnThisMachine = false;
	HeldTravelContext.Reset(); // a travel an earlier session's dive held never opens now
	HeldTravelMap.Reset();
	SetBootstrapLevelStage(ETurboTwinBootstrapStage::Ready);

    // Start the main tool
    StartTools();

	// Get settings and use defaults if parameters are empty
	const UTurboTwinProjectSettings* Settings = UTurboTwinProjectSettings::Get();
	const FString EffectiveConnectionName = ConnectionName.IsEmpty() ? Settings->DefaultProjectName : ConnectionName;
	const FString EffectiveServerURL = ServerURL.IsEmpty() ? Settings->DefaultServerURL : ServerURL;

	// Bind to backend subsystem delegates if not already bound
	if (!bBackendDelegatesBound)
	{
		BackendSubsystem->OnUserAuthenticated.AddDynamic(this, &UTurboTwinSubsystem::HandleBackendUserAuthenticated);
		BackendSubsystem->OnSessionReady.AddDynamic(this, &UTurboTwinSubsystem::HandleBackendSessionReady);
		BackendSubsystem->OnSessionDisconnected.AddDynamic(this, &UTurboTwinSubsystem::HandleBackendSessionDisconnected);
		BackendSubsystem->OnSessionStateChanged.AddDynamic(this, &UTurboTwinSubsystem::HandleBackendSessionStateChanged);
		BackendSubsystem->OnModuleHealthChanged.AddDynamic(this, &UTurboTwinSubsystem::HandleModuleHealthChanged);
		BackendSubsystem->OnModuleRoleGranted.AddUObject(this, &UTurboTwinSubsystem::HandleModuleRoleGranted);
		bBackendDelegatesBound = true;
	}

	UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem::StartSession - Starting session for '%s'"), *EffectiveConnectionName);
	return BackendSubsystem->StartSTDBSession(EffectiveConnectionName, EffectiveServerURL, Token);
}

bool UTurboTwinSubsystem::StartManagementSession(const FString& ServerURL, const FString& Token)
{
	if (!BackendSubsystem)
	{
		UE_LOG(LogTemp, Error, TEXT("TurboTwinSubsystem::StartManagementSession - BackendSubsystem not available!"));
		return false;
	}

	// Get settings and use defaults if parameters are empty
	const UTurboTwinProjectSettings* Settings = UTurboTwinProjectSettings::Get();
	const FString EffectiveServerURL = ServerURL.IsEmpty() ? Settings->DefaultServerURL : ServerURL;

	// Bind to backend subsystem delegates if not already bound
	if (!bBackendDelegatesBound)
	{
		BackendSubsystem->OnUserAuthenticated.AddDynamic(this, &UTurboTwinSubsystem::HandleBackendUserAuthenticated);
		BackendSubsystem->OnSessionReady.AddDynamic(this, &UTurboTwinSubsystem::HandleBackendSessionReady);
		BackendSubsystem->OnSessionDisconnected.AddDynamic(this, &UTurboTwinSubsystem::HandleBackendSessionDisconnected);
		BackendSubsystem->OnSessionStateChanged.AddDynamic(this, &UTurboTwinSubsystem::HandleBackendSessionStateChanged);
		BackendSubsystem->OnModuleHealthChanged.AddDynamic(this, &UTurboTwinSubsystem::HandleModuleHealthChanged);
		BackendSubsystem->OnModuleRoleGranted.AddUObject(this, &UTurboTwinSubsystem::HandleModuleRoleGranted);
		bBackendDelegatesBound = true;
	}

	UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem::StartManagementSession - Starting management session"));
	return BackendSubsystem->StartSTDBManagementSession(EffectiveServerURL, Token);
}

void UTurboTwinSubsystem::RunProject(const FString& ProjectName)
{
	if (!BackendSubsystem)
	{
		UE_LOG(LogTemp, Error, TEXT("TurboTwinSubsystem::RunProject - BackendSubsystem not available!"));
		return;
	}

	UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem::RunProject - Running project '%s'"), *ProjectName);
	BackendSubsystem->StartProjectSubscriptions(ProjectName);
}

void UTurboTwinSubsystem::EndSession()
{
	UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem::EndSession - Ending session"));

	// Shutdown tools and clear selection (while actors are still alive)
	CleanupTools();

	// Shutdown cluster manager before clearing twins
	if (ClusterManager)
	{
		ClusterManager->Shutdown();
	}

	// Clear twins if we have a cached world context
	if (CachedWorldContext.IsValid())
	{
		ClearTwins(CachedWorldContext.Get());
	}

	if (BackendSubsystem)
	{
		BackendSubsystem->EndSTDBSession();
	}

	UserRoleType = ETTcModuleRoleType::Reader;
	bHasModuleRole = false;

	// A travel the dive holds belongs to this session: it never opens now. A fade already
	// heading to black finds the map gone and clears (OpenHeldStartupTravel).
	HeldTravelContext.Reset();
	HeldTravelMap.Reset();
	//CachedWorldContext.Reset(); // TODO: Should we be doing this? I mean when the connection ends then the world doesn't end?
}

void UTurboTwinSubsystem::HandleWorldCleanup(UWorld* World, bool bSessionEnded, bool bCleanupResources)
{
	if (!World) return;

	const EWorldType::Type WorldType = World->WorldType;
	if (WorldType != EWorldType::PIE && WorldType != EWorldType::Game) return;

	// Spacetime session is intentionally NOT ended here: USTDBBackendSubsystem is an
	// engine subsystem that survives PIE so reconnect works. Tools framework is a
	// world subsystem and gets torn down by the engine. Twin actors live in the
	// dying world and are destroyed by UWorld::CleanupWorld. We only need to clear
	// the cluster manager's stale widget pointers before the widgets are GC'd.
	if (ClusterManager)
	{
		UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem: PIE/Game world cleanup, shutting down ClusterManager"));
		ClusterManager->Shutdown();
	}
}

#if WITH_EDITOR
void UTurboTwinSubsystem::HandleEndPIE(bool /*bIsSimulating*/)
{
	// PIE stopped. The persistent Spacetime connection stays up (so the next play needs no
	// re-login), but that means the next session-ready arrives as a NetworkDrop
	// reconnect — the branch that preserves player position and skips startup-map
	// travel. Flag the next session-ready to re-run those per-play steps, and clear the
	// geo-ref guard so it re-configures against the new play world.
	bPlaySessionEndedNeedsFreshSetup = true;
	bGeoReferencingConfigured = false;
	bUserDisconnectedFromProject = false;
	bBootstrapSessionReadyHandled = false; // the next play shows LoadingProject until its session ready
	UE_LOG(LogTemp, Log,
		TEXT("TurboTwinSubsystem: EndPIE — next session will re-run project teleport + startup-map travel"));

	// Restore the project-default camera values onto the settings CDO. During play the
	// per-user overlay (and any live slider tweaks) mutate the CDO; leaving them there
	// would let a later Project Settings save bake personal values into DefaultGame.ini.
	if (CameraProjectDefaults)
	{
		if (UTurboTwinSettings* Settings = UTurboTwinSettings::Get())
		{
			UCameraSettingsSaveGame::CopyTunables(*Settings, *CameraProjectDefaults);
		}
	}
}
#endif

void UTurboTwinSubsystem::SetCachedWorldContext(UObject* WorldContextObject)
{
	CachedWorldContext = WorldContextObject;
	UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem::SetCachedWorldContext - World context cached"));
}

FString UTurboTwinSubsystem::GetCurrentConnectionName() const
{
	if (BackendSubsystem)
	{
		return BackendSubsystem->GetCurrentConnectionName();
	}
	return FString();
}

//~ End Session Orchestration

//~ Begin Backend Subsystem Callbacks

void UTurboTwinSubsystem::HandleBackendUserAuthenticated(ETTcModuleRoleType RoleType, bool bSuccess, bool bHasRole)
{
	UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem::HandleBackendUserAuthenticated - Success: %s, HasRole: %s, Role: %d"),
		bSuccess ? TEXT("true") : TEXT("false"), bHasRole ? TEXT("true") : TEXT("false"), static_cast<int32>(RoleType));

	UserRoleType = RoleType;
	bHasModuleRole = bHasRole;

	// Forward the event
	OnUserAuthenticated.Broadcast(RoleType, bSuccess, bHasRole);

	if (!bSuccess)
	{
		UE_LOG(LogTemp, Warning, TEXT("TurboTwinSubsystem: User authentication failed"));
		if (SessionFlowState == ESessionFlowState::ConnectingToProject)
		{
			SetSessionFlowState(ESessionFlowState::Error, TEXT("Authentication failed"));
		}
		return;
	}

	if (!bHasRole)
	{
		UE_LOG(LogTemp, Warning, TEXT("TurboTwinSubsystem: User has no role for this project"));

		// The bootstrap menu shows NoRole and the backend watches module_user for a
		// role (HandleModuleRoleGranted). Org admins never land here: the backend
		// takes their role from the token claim (ResolveUserRole).
		bBootstrapNoRole = true;
		bBootstrapRoleGranted = false;
		OnBootstrapStatusChanged.Broadcast();
		if (SessionFlowState == ESessionFlowState::ConnectingToProject)
		{
			SetSessionFlowState(ESessionFlowState::Error, TEXT("No role assigned for this project"));
		}
		return;
	}

	// User authenticated successfully with a valid role - automatically run the project
	UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem: User authenticated with role %d, running project..."), static_cast<int32>(RoleType));
	RunProject(GetCurrentConnectionName());
}

/** The multiplayer subsystem of the game instance WorldContext belongs to, if any. */
static USTDBMultiplayerSubsystem* GetMultiplayerSubsystem(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	const UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	return GI ? GI->GetSubsystem<USTDBMultiplayerSubsystem>() : nullptr;
}

/** Remote avatars wait for the startup map like twins do: none spawns into a world the travel
 *  is about to tear down (it would die with it). HandleStartupMapLoaded and
 *  AbandonStartupMapTravel release them with RespawnRemotePawns. */
static void HoldRemotePawnsForStartupMap(UTurboTwinSubsystem* TwinSub, const UObject* WorldContext)
{
	if (USTDBMultiplayerSubsystem* Mp = GetMultiplayerSubsystem(WorldContext))
	{
		Mp->SetRemotePawnSpawnGate([WeakTwin = TWeakObjectPtr<UTurboTwinSubsystem>(TwinSub)](const UWorld* World)
		{
			return !WeakTwin.IsValid() || !WeakTwin->IsStartupMapTravelPending(World);
		});
	}
}

void UTurboTwinSubsystem::HandleBackendSessionReady(const FString& InConnectionName)
{
	const ESTDBReconnectReason ReconnectReason = BackendSubsystem ? BackendSubsystem->GetReconnectReason() : ESTDBReconnectReason::None;
	const bool bIsReconnect = (ReconnectReason != ESTDBReconnectReason::None);

	UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem::HandleBackendSessionReady - Session ready for '%s' (Reconnect=%s, Reason=%d)"),
		*InConnectionName, bIsReconnect ? TEXT("true") : TEXT("false"), static_cast<int32>(ReconnectReason));

	// Consume the EndPIE "fresh play" flag exactly once. A PIE stop→start returns here
	// as a NetworkDrop reconnect; this tells the reconnect branch to still re-run the
	// per-play teleport + startup-map travel that a first connect performs.
	const bool bFreshPlaySession = bPlaySessionEndedNeedsFreshSetup;
	bPlaySessionEndedNeedsFreshSetup = false;

	// EnqueueTwinSpawn logs a startup-map hold once per session ready.
	bStartupMapSpawnHoldLogged = false;

	// A map found on disk for a bare level name in an earlier session must not beat a
	// level published since: this session's asset tables may not have applied yet.
	StartupStemOnDisk = TPair<FString, FString>();
	StartupStemCacheGeneration = MIN_int32;

	// Bootstrap menu "Twins" row: the sync is complete, count once here.
	BootstrapModelCount = CountDistinctModelAssets(InConnectionName);

	if (bIsReconnect)
	{
		// --- RECONNECT PATH (token refresh or network drop) ---
		// Skip teleport, geo-ref setup, and delegate re-binding.
		// Twin actors survived the disconnect (TwinActorMap was preserved).
		// Global subscriptions re-applied via the normal StartProjectSubscriptions flow,
		// and the TwinActorMap duplicate guard prevents re-spawning.

		// Re-setup geo-referencing (flag was reset during disconnect)
		const UTurboTwinSettings* Settings = UTurboTwinSettings::Get();
		UObject* WorldContext = CachedWorldContext.IsValid() ? CachedWorldContext.Get() : nullptr;
		if (bFreshPlaySession)
		{
			// A new play world: its origin is unset and its twins are not spawned yet, so
			// run the full setup, which also arms a deferred origin again.
			SetupProjectGeoReferencing(WorldContext, InConnectionName);
		}
		else if (Settings->bAutoSetupGeoReferencingOnSessionReady && SetupGeoReferencing(WorldContext, InConnectionName))
		{
			// A real drop: the world and its twins survived. Only set the flag. Finalizing
			// would snap dynamic twins back to their static metadata position.
			bGeoReferencingConfigured = true;
		}

		// Re-subscribe existing twin actors to per-twin data on the new connection.
		// Their old per-twin subscriptions are dead (pointed to the old connection).
		int32 ResubscribedCount = 0;
		for (auto& Pair : TwinActorMap)
		{
			if (ATwinActor* Actor = Pair.Value.Get())
			{
				Actor->ResubscribeToTwinData();
				ResubscribedCount++;
			}
		}
		UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem: Re-subscribed %d twin actors after reconnect"), ResubscribedCount);

		// Re-bind real-time delegates if they were lost
		USTDBSubscriptionManager* SubMgr = GEngine->GetEngineSubsystem<USTDBSubscriptionManager>();
		if (SubMgr && !RealtimeTwinAddedHandle.IsValid())
		{
			RealtimeTwinAddedHandle = SubMgr->OnTwinAddedNative.AddUObject(
				this, &UTurboTwinSubsystem::HandleRealtimeTwinInsert);
			RealtimeTwinDeletedHandle = SubMgr->OnTwinDeletedNative.AddUObject(
				this, &UTurboTwinSubsystem::HandleRealtimeTwinDelete);
			TwinAssetBindingChangedHandle = SubMgr->OnTwinAssetBindingChangedNative.AddUObject(
				this, &UTurboTwinSubsystem::HandleTwinAssetBindingChanged);
			ModelAssetBindingChangedHandle = SubMgr->OnModelAssetBindingChangedNative.AddUObject(
				this, &UTurboTwinSubsystem::HandleModelAssetBindingChanged);
			ModelAddedHandle = SubMgr->OnModelAddedNative.AddUObject(
				this, &UTurboTwinSubsystem::HandleModelSetChanged);
			ModelDeletedHandle = SubMgr->OnModelDeletedNative.AddUObject(
				this, &UTurboTwinSubsystem::HandleModelSetChanged);
			SpawnMetadataInsertedHandle = SubMgr->OnTwinMetadataInsertedNative.AddUObject(
				this, &UTurboTwinSubsystem::HandleMetadataInsertedForSpawn);
			SpawnMetadataUpdatedHandle = SubMgr->OnTwinMetadataUpdatedNative.AddUObject(
				this, &UTurboTwinSubsystem::HandleMetadataUpdatedForSpawn);
			UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem: Re-bound real-time twin delegates after reconnect"));
		}

		// Replay on-demand "extra tables" subscriptions (registered via
		// SubscribeToTablesForTwin when the user clicks a twin to view complex
		// properties). ResubscribeToTwinData above only covers the default
		// per-twin data set, so without this the extra tables stay empty in the
		// cache after a reconnect even though bookkeeping says they were
		// subscribed.
		if (SubMgr)
		{
			SubMgr->ResubscribeAllExtraTables();
		}

		// Re-initialize cluster manager if its timer died (e.g., PIE restart destroyed the old world).
		// Initialize() is idempotent — it re-registers the timer and selection listener safely.
		if (ClusterManager)
		{
			ClusterManager->Initialize(this);
			UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem: Re-initialized cluster manager after reconnect"));
		}

		// A PIE stop→start lands here as a NetworkDrop reconnect, but it's really a
		// fresh play: a brand-new pawn at its PlayerStart, and the prebuilt startup
		// level never traveled. The reconnect path above deliberately preserves player
		// position and skips travel (correct for a genuine mid-session drop), so re-run
		// those two per-play steps here when EndPIE flagged a fresh play session.
		// Without this the 2nd+ PIE play stays on the host map with no project teleport
		// and no startup-map Datasmith meshes. TryOpenProjectStartupMap sets the
		// bootstrap stage first thing, so the last play's stale stage never shows.
		bBootstrapSessionReadyHandled = true;
		if (bFreshPlaySession)
		{
			UObject* PlayWorldContext = WorldContext
				? WorldContext
				: static_cast<UObject*>(UGenericUtilityFunctions::GetEditorOrGameWorld(this));
			UE_LOG(LogTemp, Log,
				TEXT("TurboTwinSubsystem: Reconnect is a PIE restart — re-running player teleport + startup-map travel"));
			TryOpenProjectStartupMap(InConnectionName, PlayWorldContext);
			// After the travel decision, so a pawn the travel is about to destroy is not moved.
			ApplyProjectStartPose(PlayWorldContext);
		}

		// Forward the event (downstream consumers need to know session is back)
		OnSessionReady.Broadcast(InConnectionName);

		UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem: Reconnect complete — player position preserved, %d twins re-subscribed"), ResubscribedCount);
		return;
	}

	// --- INITIAL CONNECTION PATH (unchanged) ---

	// Get world context - use cached context or try to find a valid world
	UObject* WorldContext = CachedWorldContext.IsValid() ? CachedWorldContext.Get() : nullptr;

	SetupProjectGeoReferencing(WorldContext, InConnectionName);

	// Twins are now spawned via OnTwinAdded callback (bound in Initialize())
	// The callback fires during subscription sync, catching all initial twins
	UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem: Twins spawned via OnTwinAdded callback during subscription sync"));

	// Note: bSTDBTwinDelegatesBound check removed - delegates are bound in Initialize() now
	if (!bSTDBTwinDelegatesBound)
	{
		// Fallback binding if Initialize() didn't bind (shouldn't happen)
		USTDBSubscriptionManager* SubManager = GEngine->GetEngineSubsystem<USTDBSubscriptionManager>();
		if (SubManager)
		{
			SubManager->OnTwinAdded.AddDynamic(this, &UTurboTwinSubsystem::HandleSTDBTwinAdded);
			SubManager->OnTwinUpdated.AddDynamic(this, &UTurboTwinSubsystem::HandleSTDBTwinUpdated);
			SubManager->OnTwinDeleted.AddDynamic(this, &UTurboTwinSubsystem::HandleSTDBTwinDeleted);
			bSTDBTwinDelegatesBound = true;
			UE_LOG(LogTemp, Warning, TEXT("TurboTwinSubsystem: Fallback binding to Spacetime twin events (should have been bound in Initialize)"));
		}
	}

	// Bind real-time twin spawn/delete delegates AFTER initial batch spawn
	// This ensures twins from the initial subscription sync don't trigger double-spawning
	USTDBSubscriptionManager* SubMgr = GEngine->GetEngineSubsystem<USTDBSubscriptionManager>();
	if (SubMgr)
	{
		RealtimeTwinAddedHandle = SubMgr->OnTwinAddedNative.AddUObject(
			this, &UTurboTwinSubsystem::HandleRealtimeTwinInsert);
		RealtimeTwinDeletedHandle = SubMgr->OnTwinDeletedNative.AddUObject(
			this, &UTurboTwinSubsystem::HandleRealtimeTwinDelete);
		TwinAssetBindingChangedHandle = SubMgr->OnTwinAssetBindingChangedNative.AddUObject(
			this, &UTurboTwinSubsystem::HandleTwinAssetBindingChanged);
		ModelAssetBindingChangedHandle = SubMgr->OnModelAssetBindingChangedNative.AddUObject(
			this, &UTurboTwinSubsystem::HandleModelAssetBindingChanged);
		ModelAddedHandle = SubMgr->OnModelAddedNative.AddUObject(
			this, &UTurboTwinSubsystem::HandleModelSetChanged);
		ModelDeletedHandle = SubMgr->OnModelDeletedNative.AddUObject(
			this, &UTurboTwinSubsystem::HandleModelSetChanged);
		SpawnMetadataInsertedHandle = SubMgr->OnTwinMetadataInsertedNative.AddUObject(
			this, &UTurboTwinSubsystem::HandleMetadataInsertedForSpawn);
		SpawnMetadataUpdatedHandle = SubMgr->OnTwinMetadataUpdatedNative.AddUObject(
			this, &UTurboTwinSubsystem::HandleMetadataUpdatedForSpawn);
		UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem: Bound real-time twin spawn/delete delegates"));
	}

	// Create and initialize the cluster manager for twin icon decluttering. Always
	// re-Initialize, even when the bootstrap map's EnsureClusterManager already runs it:
	// that re-reads the settings and restores the persisted marker display state.
	CreateClusterManagerIfMissing();
	ClusterManager->Initialize(this);
	UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem: Cluster manager initialized"));

	// Level first: decide the startup-map travel before anyone starts work, so the
	// bootstrap world stays idle (IsStartupMapTravelPending) while the level loads.
	// A project without startup_map, or a session already on it, gets an empty target:
	// nothing is held and everything behaves exactly as before. A different travel an
	// earlier session left pending is abandoned first: EnqueueTwinSpawn held this
	// session's sync rows for it, and the abandon queues them again. A bare level name
	// nothing resolves yet holds as itself (it matches no world) until
	// TryOpenProjectStartupMap below resolves it or abandons it like a missing level.
	FString UnresolvedStem;
	FString StartupMapTarget = GetStartupMapTravelTarget(InConnectionName, WorldContext, /*bWarnInvalid=*/ false, &UnresolvedStem);
	if (StartupMapTarget.IsEmpty())
	{
		StartupMapTarget = UnresolvedStem;
	}
	if (!PendingStartupMapPackage.IsEmpty() && !PendingStartupMapPackage.Equals(StartupMapTarget, ESearchCase::IgnoreCase))
	{
		PendingStartupMapConnection = InConnectionName; // re-queue from this session's cache
		AbandonStartupMapTravel(PendingStartupMapPackage, SupersededReason);
	}
	PendingStartupMapPackage = StartupMapTarget;
	PendingStartupMapConnection = PendingStartupMapPackage.IsEmpty() ? FString() : InConnectionName;
	HoldRemotePawnsForStartupMap(this, WorldContext);
	BootstrapMapPackage = PendingStartupMapPackage;
	bBootstrapSessionReadyHandled = true;
	SetBootstrapLevelStage(PendingStartupMapPackage.IsEmpty() ? ETurboTwinBootstrapStage::LoadingSurfaces : ETurboTwinBootstrapStage::LevelCheck);
	if (!PendingStartupMapPackage.IsEmpty())
	{
		UE_LOG(LogTemp, Log,
			TEXT("TurboTwinSubsystem: Startup map '%s' pending; holding twin spawns, surfaces and model loads until the level is up"),
			*PendingStartupMapPackage);
		// Rows the subscription sync queued before this point would spawn into the
		// bootstrap world. HandleStartupMapLoaded / ATurboTwinGameMode::BeginPlay queue
		// them again in the level.
		ResetSpawnQueue();
	}

	ApplyProjectStartPose(WorldContext);

	// Forward the event
	OnSessionReady.Broadcast(InConnectionName);

	// Open the project's drop-in startup map if ProjectConfig.StartupMap is set.
	// No-op for projects without a configured map. Issues deferred world travel,
	// so it runs after this handler returns.
	TryOpenProjectStartupMap(InConnectionName, WorldContext);

	// Transition flow state to Connected
	if (SessionFlowState == ESessionFlowState::ConnectingToProject)
	{
		SetSessionFlowState(ESessionFlowState::Connected);
	}
}

FString UTurboTwinSubsystem::GetStartupMapTravelTarget(const FString& ConnectionName, const UObject* WorldContextObject, bool bWarnInvalid,
	FString* OutUnresolvedStem) const
{
	USTDBConnectionManager* ConnectionManager = GEngine ? GEngine->GetEngineSubsystem<USTDBConnectionManager>() : nullptr;
	if (!ConnectionManager)
	{
		return FString();
	}

	UTTcDbConnection* Conn = ConnectionManager->GetCoreConnection(ConnectionName);
	if (!Conn || !Conn->Db || !Conn->Db->ProjectConfig)
	{
		return FString();
	}

	const FTTcProjectConfigType Config = Conn->Db->ProjectConfig->ConfigId->Find(0);
	if (!Config.StartupMap.IsSet())
	{
		// No project-specific startup map: keep the host's current map, unless that
		// is the plugin's sign-in level, which is not a place to show a project in.
		return BlankWorldFromPluginStartup(WorldContextObject);
	}

	FString MapPackage = Config.StartupMap.Value;
	MapPackage.TrimStartAndEndInline();
	if (MapPackage.IsEmpty())
	{
		return BlankWorldFromPluginStartup(WorldContextObject);
	}

	// A bare level name ("SiteA") travels to the map it resolves to. Unresolved, the
	// caller treats it like a missing level pak, which waits for it to be published.
	if (!MapPackage.Contains(TEXT("/")) && !MapPackage.Contains(TEXT(".")))
	{
		const FString Stem = MapPackage;
		MapPackage = ResolveStartupMapStem(Stem, WorldContextObject);
		if (MapPackage.IsEmpty())
		{
			if (OutUnresolvedStem)
			{
				*OutUnresolvedStem = Stem;
			}
			return FString();
		}
	}
	// An object path ("/Game/Maps/SiteA.SiteA") or a malformed one can never be found
	// on disk and would fall through to a pointless asset-module lookup. Say so.
	else if (!FPackageName::IsValidLongPackageName(MapPackage) || MapPackage.Contains(TEXT(".")))
	{
		if (bWarnInvalid)
		{
			UE_LOG(LogTemp, Warning,
				TEXT("TurboTwinSubsystem: StartupMap '%s' is not a long package path; expected the map's package path such as /Game/Maps/%s. Skipping travel."),
				*MapPackage, *FPackageName::GetShortName(MapPackage));
		}
		return FString();
	}

	// Already on it (PIE started in the map, a session re-ready in the level): no travel.
	// PIE prefixes the package (UEDPIE_0_SiteA); compare on the plain name.
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	if (World && UWorld::RemovePIEPrefix(World->GetOutermost()->GetName()).Equals(MapPackage, ESearchCase::IgnoreCase))
	{
		return FString();
	}
	return MapPackage;
}

FString UTurboTwinSubsystem::BlankWorldFromPluginStartup(const UObject* WorldContextObject) const
{
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	return IsWorldPackage(World, PluginStartupMap) && FPackageName::DoesPackageExist(PluginBlankWorldMap)
		? FString(PluginBlankWorldMap) : FString();
}

FString UTurboTwinSubsystem::ResolveStartupMapStem(const FString& Stem, const UObject* WorldContextObject) const
{
	const UObject* Context = WorldContextObject ? WorldContextObject : CachedWorldContext.Get();
	const UGameInstance* GameInstance = Context ? UGameplayStatics::GetGameInstance(Context) : nullptr;
	const UTurboTwinAssetMountSubsystem* AssetMount = GameInstance
		? GameInstance->GetSubsystem<UTurboTwinAssetMountSubsystem>()
		: LevelAssetMount.Get();
	const int32 Generation = AssetMount ? AssetMount->GetPakAssetRowsGeneration() : INDEX_NONE;
	if (Generation == StartupStemCacheGeneration && AssetMount == StartupStemCacheMount.Get()
		&& Stem.Equals(StartupStemCacheStem, ESearchCase::CaseSensitive))
	{
		return StartupStemCachePath;
	}

	// The published level first, then a map the drop-in paks or the project carry.
	FString Path;
	const TCHAR* Source = TEXT("the level asset");
	const int64 AssetId = (AssetMount && AssetMount->AreAssetTablesApplied()) ? AssetMount->FindPakAssetIdByName(Stem) : -1;
	if (AssetId < 0 || !AssetMount->GetLevelMapPath(AssetId, Path))
	{
		Source = TEXT("disk");
		Path = StartupStemOnDisk.Key.Equals(Stem, ESearchCase::CaseSensitive) ? StartupStemOnDisk.Value : FString();
	}

	// Log once per resolution, not on every asset row change.
	if (!Stem.Equals(StartupStemCacheStem, ESearchCase::CaseSensitive) || !Path.Equals(StartupStemCachePath, ESearchCase::IgnoreCase))
	{
		if (Path.IsEmpty())
		{
			UE_LOG(LogTemp, Verbose,
				TEXT("TurboTwinSubsystem: StartupMap '%s' names no published level asset or /Game map on disk (yet)."), *Stem);
		}
		else
		{
			UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem: StartupMap '%s' resolved to '%s' from %s"), *Stem, *Path, Source);
		}
	}
	StartupStemCacheStem = Stem;
	StartupStemCachePath = Path;
	StartupStemCacheMount = AssetMount;
	StartupStemCacheGeneration = Generation;
	return Path;
}

bool UTurboTwinSubsystem::IsStartupMapTravelPending(const UWorld* World) const
{
	if (PendingStartupMapPackage.IsEmpty())
	{
		return false;
	}
	return !World
		|| !UWorld::RemovePIEPrefix(World->GetOutermost()->GetName()).Equals(PendingStartupMapPackage, ESearchCase::IgnoreCase);
}

void UTurboTwinSubsystem::AbandonStartupMapTravel(const FString& MapPackage, const TCHAR* Reason)
{
	if (PendingStartupMapPackage.IsEmpty() || !PendingStartupMapPackage.Equals(MapPackage, ESearchCase::IgnoreCase))
	{
		return;
	}
	// The project's level cannot be opened: open the plugin's BlankWorld instead of
	// leaving the project in whatever world the host happened to be in. Not for a level
	// that is only not published yet (the NoLevel screen watches for it), a startup map
	// that was removed, or a newer session taking over. Re-armed as a normal travel, so
	// HandleStartupMapLoaded sets the session up in it. Already in BlankWorld (the retry
	// there failed again): stay, with the error stage below.
	UObject* FallbackContext = CachedWorldContext.Get();
	const UWorld* FallbackWorld = FallbackContext ? FallbackContext->GetWorld() : nullptr;
	if (FCString::Strcmp(Reason, LevelAssetNotFoundReason) != 0
		&& FCString::Strcmp(Reason, NoStartupMapReason) != 0
		&& FCString::Strcmp(Reason, SupersededReason) != 0
		&& FallbackWorld && FallbackWorld->IsGameWorld() && !FallbackWorld->bIsTearingDown && IsSessionReady()
		&& !MapPackage.Equals(PluginBlankWorldMap, ESearchCase::IgnoreCase)
		&& !IsWorldPackage(FallbackWorld, PluginBlankWorldMap)
		&& FPackageName::DoesPackageExist(PluginBlankWorldMap))
	{
		UE_LOG(LogTemp, Warning,
			TEXT("TurboTwinSubsystem: Startup map '%s' will not open (%s); opening the plugin's empty level '%s' instead."),
			*MapPackage, Reason, PluginBlankWorldMap);
		BootstrapFailReason = Reason;
		PendingStartupMapPackage = PluginBlankWorldMap; // MapPackage may alias this: not read below
		bLevelOnThisMachine = true;
		SetBootstrapLevelStage(ETurboTwinBootstrapStage::Opening);
		OpenStartupLevel(FallbackContext, PluginBlankWorldMap);
		return;
	}

	// Log before the reset: MapPackage may be a reference to PendingStartupMapPackage.
	UE_LOG(LogTemp, Warning,
		TEXT("TurboTwinSubsystem: Startup map '%s' will not open (%s); releasing the held twin spawns, surfaces and model loads in the current world."),
		*MapPackage, Reason);
	const FString ConnectionName = PendingStartupMapConnection;
	PendingStartupMapPackage.Reset();
	PendingStartupMapConnection.Reset();

	// Bootstrap status: no level asset gets the watching NoLevel screen, a startup map
	// removed from the config loads the ground in the world we stay in, anything else
	// is an error.
	BootstrapFailReason = Reason;
	LevelAssetId = 0;
	LevelSizeBytes = 0;
	bLevelOnThisMachine = false;
	SetBootstrapLevelStage(
		FCString::Strcmp(Reason, LevelAssetNotFoundReason) == 0 ? ETurboTwinBootstrapStage::NoLevel
		: FCString::Strcmp(Reason, NoStartupMapReason) == 0 ? ETurboTwinBootstrapStage::LoadingSurfaces
		: ETurboTwinBootstrapStage::Error);

	// The arming dropped the spawn queue and EnqueueTwinSpawn held every row since, so
	// queue the cached twins into the world we stay in. Game worlds only, like
	// HandleSTDBTwinAdded; nothing to spawn once the session is gone. Not into a dying
	// world either: a PIE stop fails the level pak waiter during teardown, and the
	// queue would then drain into the editor world on the next frame.
	UWorld* World = CachedWorldContext.IsValid()
		? CachedWorldContext->GetWorld()
		: UGenericUtilityFunctions::GetEditorOrGameWorld(this);
	if (World && World->IsGameWorld() && !World->bIsTearingDown && IsSessionReady())
	{
		SpawnTwinsFromSTDB(World, ConnectionName);
		if (USTDBMultiplayerSubsystem* Mp = GetMultiplayerSubsystem(World))
		{
			Mp->RespawnRemotePawns(); // held for a travel that is not coming
		}
		// The session-ready start pose was held for the travel; this world stays, so apply it now.
		ApplyProjectStartPose(World);
	}
}

bool UTurboTwinSubsystem::TryOpenProjectStartupMap(const FString& ConnectionName, UObject* WorldContextObject)
{
	FString UnresolvedStem;
	FString MapPackage = GetStartupMapTravelTarget(ConnectionName, WorldContextObject, /*bWarnInvalid=*/ true, &UnresolvedStem);
	if (MapPackage.IsEmpty() && UnresolvedStem.IsEmpty())
	{
		// A travel still pending away from this world was decided earlier (config since
		// cleared, connection gone before the asset-tables retry): it will not happen now.
		if (IsStartupMapTravelPending(WorldContextObject ? WorldContextObject->GetWorld() : nullptr))
		{
			AbandonStartupMapTravel(PendingStartupMapPackage, NoStartupMapReason);
		}
		// No travel (no startup map, or already on it): this world's ground comes next.
		SetBootstrapLevelStage(ETurboTwinBootstrapStage::LoadingSurfaces);
		return false;
	}
	// A bare level name nothing resolves yet arms as itself, which matches no world and
	// no package: the level asset lookup below takes it from there, and only where that
	// finds no level (or cannot run) a /Game map of that name on disk.
	if (MapPackage.IsEmpty())
	{
		MapPackage = UnresolvedStem;
	}
	// That disk fallback: the map a Levels/<stem>.pak just mounted, or one the project
	// carries. Remembered, so the caller starts over with it resolved (that re-arms
	// with the path, or releases the hold when this world already is the map).
	const auto FindUnresolvedStemOnDisk = [this, &UnresolvedStem]()
	{
		FString OnDisk;
		if (UnresolvedStem.IsEmpty()
			|| !FPackageName::SearchForPackageOnDisk(UnresolvedStem + FPackageName::GetMapPackageExtension(), &OnDisk)
			|| !OnDisk.StartsWith(TEXT("/Game/")))
		{
			return false;
		}
		StartupStemOnDisk = TPair<FString, FString>(UnresolvedStem, OnDisk);
		StartupStemCacheGeneration = MIN_int32; // re-resolve
		return true;
	};

	// Arm before any work (the initial-connection path of HandleBackendSessionReady
	// already did, with the same values). Every branch below that ends without a
	// travel abandons it, so the current world is never held idle for nothing.
	PendingStartupMapPackage = MapPackage;
	PendingStartupMapConnection = ConnectionName;
	HoldRemotePawnsForStartupMap(this, WorldContextObject);
	BootstrapMapPackage = MapPackage;
	BootstrapFailReason.Reset();
	LevelAssetId = 0;
	LevelSizeBytes = 0;
	bLevelOnThisMachine = false;
	bDidOpenStartupMap = false; // a PIE restart on a reused connection travels again
	SetBootstrapLevelStage(ETurboTwinBootstrapStage::LevelCheck);

	if (!WorldContextObject)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("TurboTwinSubsystem: StartupMap '%s' configured but no world context — cannot OpenLevel."), *MapPackage);
		AbandonStartupMapTravel(MapPackage, TEXT("no world context"));
		return false;
	}

	// Mount the drop-in paks (content + Levels/) so the map package AND its
	// placed-actor mesh references resolve before travel. Idempotent — already
	// mounted paks are skipped. This runs regardless of the lazy per-twin
	// setting: a prebuilt level needs its meshes resolvable at load time, and
	// those placed meshes are not twin-driven AcquirePakForStem mounts.
	FTurboTwinPakLoader::MountAllPaks();
	FTurboTwinPakLoader::RescanAssetRegistry();
	FTurboTwinPakLoader::LoadShaderLibraries();

	if (UnresolvedStem.IsEmpty() && FPackageName::DoesPackageExist(MapPackage))
	{
		UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem: Opening project startup map '%s'"), *MapPackage);
		bLevelOnThisMachine = true;
		SetBootstrapLevelStage(ETurboTwinBootstrapStage::Opening);
		OpenStartupLevel(WorldContextObject, MapPackage);
		return true;
	}

	// Not on disk: fetch it as a level pak from the org asset module (asset
	// name = map stem, category Pak), mount, then travel from the callback.
	UGameInstance* GameInstance = UGameplayStatics::GetGameInstance(WorldContextObject);
	UTurboTwinAssetMountSubsystem* AssetMount =
		GameInstance ? GameInstance->GetSubsystem<UTurboTwinAssetMountSubsystem>() : nullptr;
	if (!AssetMount)
	{
		if (FindUnresolvedStemOnDisk())
		{
			return TryOpenProjectStartupMap(ConnectionName, WorldContextObject);
		}
		UE_LOG(LogTemp, Warning,
			TEXT("TurboTwinSubsystem: StartupMap '%s' configured but package not found after mounting drop-in paks, "
			     "and no asset mount subsystem to fetch a level pak. Skipping travel."),
			*MapPackage);
		AbandonStartupMapTravel(MapPackage, TEXT("no asset mount subsystem"));
		return false;
	}
	// The level asset lookup, its download progress and the NoLevel watch all use it.
	LevelAssetMount = AssetMount;

	// The core session can be ready before the asset module's my_asset snapshot.
	// Retry this whole call once when it applies; a newer call replaces an older
	// pending retry, so at most one binding exists.
	if (!AssetMount->AreAssetTablesApplied())
	{
		// No asset module in play: the tables never apply, so the disk is all there is.
		if (!FSTDBHelperUtilities::GetAssetConnection() && !AssetMount->IsAssetModuleExpected() && FindUnresolvedStemOnDisk())
		{
			return TryOpenProjectStartupMap(ConnectionName, WorldContextObject);
		}
		if (UTurboTwinAssetMountSubsystem* PreviousSource = StartupMapTablesAppliedSource.Get())
		{
			PreviousSource->OnAssetTablesApplied.Remove(StartupMapTablesAppliedHandle);
		}
		const TWeakObjectPtr<UObject> WeakContext(WorldContextObject);
		const TWeakObjectPtr<UTurboTwinAssetMountSubsystem> WeakMount(AssetMount);
		StartupMapTablesAppliedSource = AssetMount;
		StartupMapTablesAppliedHandle = AssetMount->OnAssetTablesApplied.AddWeakLambda(this,
			[this, ConnectionName, MapPackage, WeakContext, WeakMount]()
			{
				// Remove destroys this closure immediately, so copy every capture
				// first and touch nothing captured after it.
				UTurboTwinSubsystem* Self = this;
				const FString Conn = ConnectionName;
				const FString Map = MapPackage;
				UObject* Context = WeakContext.Get();
				UTurboTwinAssetMountSubsystem* Mount = WeakMount.Get();
				const FDelegateHandle Handle = Self->StartupMapTablesAppliedHandle;

				if (Mount)
				{
					Mount->OnAssetTablesApplied.Remove(Handle);
				}
				Self->StartupMapTablesAppliedHandle.Reset();
				Self->StartupMapTablesAppliedSource.Reset();

				if (!Context)
				{
					UE_LOG(LogTemp, Log,
						TEXT("TurboTwinSubsystem: Asset tables applied but the world context is gone; skipping startup-map retry for '%s'."),
						*Conn);
					Self->AbandonStartupMapTravel(Map, TEXT("world context gone before the asset tables applied"));
					return;
				}
				Self->TryOpenProjectStartupMap(Conn, Context);
			});
		UE_LOG(LogTemp, Warning,
			TEXT("TurboTwinSubsystem: StartupMap '%s' not found in the local Paks dir (is Levels/<Map>.pak present?); "
			     "waiting for the asset tables to apply before looking up its level pak."),
			*MapPackage);

		// Do not hold this world on a wait that may never end. No asset module in play
		// (the load queue's test): release now. Otherwise bound the wait like the load
		// queue's tables degrade. The retry above stays bound and still travels (and
		// re-arms) if the tables apply later.
		if (!FSTDBHelperUtilities::GetAssetConnection() && !AssetMount->IsAssetModuleExpected())
		{
			AbandonStartupMapTravel(MapPackage, TEXT("no asset module to fetch the level pak"));
		}
		else if (UWorld* World = WorldContextObject->GetWorld())
		{
			FTimerHandle TablesWaitTimer;
			World->GetTimerManager().SetTimer(TablesWaitTimer, FTimerDelegate::CreateWeakLambda(this, [this, MapPackage]()
			{
				if (StartupMapTablesAppliedHandle.IsValid())
				{
					AbandonStartupMapTravel(MapPackage, TEXT("asset tables did not apply within 60 s"));
				}
			}), 60.0f, /*bLoop=*/ false);
		}
		return true;
	}

	// Same level name as the NoLevel watch (HandlePakAssetRowsChanged).
	const FString MapStem = !StartupStemCachePath.IsEmpty() && StartupStemCachePath.Equals(MapPackage, ESearchCase::IgnoreCase)
		? StartupStemCacheStem
		: FPackageName::GetShortName(MapPackage);
	const int64 AssetId = AssetMount->FindPakAssetIdByName(MapStem);
	// A level asset whose pak is still uploading (no current version yet) cannot mount: same as none.
	if (AssetId < 0 || AssetMount->GetPakSizeBytes(AssetId) <= 0)
	{
		if (FindUnresolvedStemOnDisk())
		{
			return TryOpenProjectStartupMap(ConnectionName, WorldContextObject);
		}
		UE_LOG(LogTemp, Warning,
			TEXT("TurboTwinSubsystem: StartupMap '%s' configured but package not found after mounting drop-in paks, "
			     "and no uploaded level asset named '%s' in '%s' (is Levels/<Map>.pak present in the Paks dir, or the level pak "
			     "published to this org with package-on-demand?). Skipping travel."),
			*MapPackage, *MapStem, *FSpacetimeConnectionParams::GetAssetModuleName());
		// Moves to NoLevel, which watches the asset tables for the level (HandlePakAssetRowsChanged).
		AbandonStartupMapTravel(MapPackage, LevelAssetNotFoundReason);
		return false;
	}

	UE_LOG(LogTemp, Log,
		TEXT("TurboTwinSubsystem: StartupMap '%s' not found locally; mounting level pak '%s' (asset %lld)."),
		*MapPackage, *MapStem, AssetId);

	// Before RequestMount: a warm cache runs the callback (Opening) inside it.
	LevelAssetId = AssetId;
	LevelSizeBytes = AssetMount->GetPakSizeBytes(AssetId);
	bLevelOnThisMachine = AssetMount->IsPakCached(AssetId);
	SetBootstrapLevelStage(ETurboTwinBootstrapStage::Downloading);

	// Hash this app's pak chunks while the level downloads, so the base check in the
	// callback finds the fingerprint ready (later sessions read it from the cache).
	FTurboTwinPakLoader::StartBaseFingerprintAsync();

	// Self-contained: may run synchronously inside RequestMount (warm cache),
	// re-entrantly inside the session-ready handler, or after a download that
	// outlived the world. Captures by value plus a weak pointer to this subsystem,
	// used only to abandon the pending travel on the branches that skip it.
	const TWeakObjectPtr<UObject> WeakContext(WorldContextObject);
	const TWeakObjectPtr<UTurboTwinAssetMountSubsystem> WeakMount(AssetMount);
	const TWeakObjectPtr<UTurboTwinSubsystem> WeakSelf(this);
	AssetMount->RequestMount(AssetId, FOnAssetMountReady::CreateLambda(
		[MapPackage, ConnectionName, WeakContext, WeakMount, WeakSelf, AssetId](bool bSuccess, const FString& Error)
		{
			if (!bSuccess)
			{
				UE_LOG(LogTemp, Warning,
					TEXT("TurboTwinSubsystem: Level pak for StartupMap '%s' (asset %lld, '%s') failed to mount: %s. Skipping travel."),
					*MapPackage, AssetId, *ConnectionName, *Error);
				if (UTurboTwinSubsystem* Self = WeakSelf.Get())
				{
					Self->AbandonStartupMapTravel(MapPackage, TEXT("level pak failed to mount"));
				}
				return;
			}

			UObject* Context = WeakContext.Get();
			if (!Context)
			{
				UE_LOG(LogTemp, Log,
					TEXT("TurboTwinSubsystem: Level pak for StartupMap '%s' mounted but the world context is gone; skipping travel."),
					*MapPackage);
				if (UTurboTwinSubsystem* Self = WeakSelf.Get())
				{
					Self->AbandonStartupMapTravel(MapPackage, TEXT("world context gone before the level pak mounted"));
				}
				return;
			}

			// Pinning is a rule, not a mechanism: warn on base drift and still try. base_build
			// is the fingerprint of the base's pak chunks the level was exported against
			// (FTurboTwinPakLoader::ComputePakSetFingerprint); this app hashes its own chunks
			// the same way. An engine mismatch is refused earlier by the mount pre-flight.
			const FString LevelJson = WeakMount.IsValid() ? WeakMount->GetLevelMetadataJson(AssetId) : FString();
			TSharedPtr<FJsonObject> Level;
			const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(LevelJson);
			if (!LevelJson.IsEmpty() && FJsonSerializer::Deserialize(Reader, Level) && Level.IsValid())
			{
				FString PakBaseBuild;
				const FString RunningBaseBuild = FTurboTwinPakLoader::GetBaseFingerprint();
				if (Level->TryGetStringField(TEXT("base_build"), PakBaseBuild) && !PakBaseBuild.IsEmpty())
				{
					if (RunningBaseBuild.IsEmpty())
					{
						UE_LOG(LogTemp, Log,
							TEXT("TurboTwinSubsystem: no base fingerprint for this build (editor, or no pak chunks); skipping the level pak base check for '%s'."),
							*MapPackage);
					}
					else if (!PakBaseBuild.Equals(RunningBaseBuild, ESearchCase::IgnoreCase))
					{
						UE_LOG(LogTemp, Warning,
							TEXT("TurboTwinSubsystem: Level pak for '%s' was exported against base %s but this app's pak chunks hash to %s. "
							     "Re-export and republish the level pak (rule: after every base upload). Trying anyway."),
							*MapPackage, *PakBaseBuild, *RunningBaseBuild);
					}
				}
			}

			if (!FPackageName::DoesPackageExist(MapPackage))
			{
				UE_LOG(LogTemp, Warning,
					TEXT("TurboTwinSubsystem: Level pak for StartupMap '%s' mounted but the package still does not exist "
					     "(does the pak's mount point match the map's package root?). Skipping travel."),
					*MapPackage);
				if (UTurboTwinSubsystem* Self = WeakSelf.Get())
				{
					Self->AbandonStartupMapTravel(MapPackage, TEXT("map package missing from the level pak"));
				}
				return;
			}

			UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem: Opening project startup map '%s' from level pak"), *MapPackage);
			UTurboTwinSubsystem* Self = WeakSelf.Get();
			if (Self && Self->PendingStartupMapPackage.Equals(MapPackage, ESearchCase::IgnoreCase))
			{
				Self->SetBootstrapLevelStage(ETurboTwinBootstrapStage::Opening);
			}
			if (Self)
			{
				Self->OpenStartupLevel(Context, MapPackage); // held while the globe dive runs
			}
			else
			{
				UGameplayStatics::OpenLevel(Context, FName(*MapPackage));
			}
		}));
	return true;
}

void UTurboTwinSubsystem::HandleStartupMapLoaded(UWorld* World)
{
	// The globe dive's black overlay crossed the travel (raw viewport content outlives the
	// world): fade the new map in, at its own PlayerStart. Any map, so a failed travel that
	// lands on the default map is not left black either.
	if (FadeOverlay.IsValid() && !bOpenHeldTravelAtBlack && World && World->IsGameWorld())
	{
		const UTurboTwinSettings* FadeSettings = UTurboTwinSettings::Get();
		StartScreenFade(World, 0.f, FadeSettings ? FadeSettings->GlobeFadeInSeconds : 0.f);
	}

	if (PendingStartupMapPackage.IsEmpty() || !World || !World->IsGameWorld())
	{
		return;
	}
	// PIE prefixes the package (UEDPIE_0_SiteA); compare on the plain name.
	const FString LoadedPackage = UWorld::RemovePIEPrefix(World->GetOutermost()->GetName());
	if (!LoadedPackage.Equals(PendingStartupMapPackage, ESearchCase::IgnoreCase))
	{
		return;
	}
	const FString ConnectionName = PendingStartupMapConnection;
	PendingStartupMapPackage.Reset();
	PendingStartupMapConnection.Reset();
	bDidOpenStartupMap = true;
	LevelAssetId = 0;
	LevelSizeBytes = 0;
	// Mirrors EnsureFreshPlaySessionSetup minus the travel itself. The session was set
	// up in the bootstrap world: geo-ref found no GeoReferencingSystem there (the level
	// carries it), the teleport moved a pawn that no longer exists, and the twin actors
	// spawned by the subscription sync were destroyed with that world. The world
	// context switches before the stage: GetBootstrapStatus reads the level's surface
	// subsystem through it.
	CachedWorldContext = World;
	SetBootstrapLevelStage(ETurboTwinBootstrapStage::LoadingSurfaces);

	UE_LOG(LogTemp, Log,
		TEXT("TurboTwinSubsystem: Startup map '%s' is up; re-running geo-ref, teleport and twin spawn for '%s' in the new world"),
		*LoadedPackage, *ConnectionName);

	// Twin actors saved in the level came back with it. Direct login clears them through
	// AutoConnect -> EndSession, but a session already up when the level loads never gets
	// there, and a saved actor would hold the subscription of the twin spawned below, which
	// then never reports ready. Before the geo-ref setup: this also resets its cached system.
	ClearTwins(World);

	bGeoReferencingConfigured = false;
	SetupProjectGeoReferencing(World, ConnectionName);
	ApplyProjectStartPose(World);

	// Every host game mode: ClearTwins above dropped the queue ATurboTwinGameMode::BeginPlay built.
	SpawnTwinsFromSTDB(World, ConnectionName);
	// Remote avatars held for the travel, or spawned into the bootstrap world that just died.
	if (USTDBMultiplayerSubsystem* Mp = GetMultiplayerSubsystem(World))
	{
		Mp->RespawnRemotePawns();
	}
	if (ClusterManager)
	{
		ClusterManager->Initialize(this);
	}
}

bool UTurboTwinSubsystem::RetryStartupMap(UObject* WorldContextObject)
{
	if (BootstrapLevelStage != ETurboTwinBootstrapStage::LevelAppeared && BootstrapLevelStage != ETurboTwinBootstrapStage::Error)
	{
		UE_LOG(LogTemp, Warning, TEXT("TurboTwinSubsystem::RetryStartupMap - nothing to retry in stage %d"),
			static_cast<int32>(BootstrapLevelStage));
		return false;
	}
	UObject* Context = WorldContextObject ? WorldContextObject : CachedWorldContext.Get();
	UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem::RetryStartupMap - retrying startup map '%s'"), *BootstrapMapPackage);
	return TryOpenProjectStartupMap(GetCurrentConnectionName(), Context);
}

bool UTurboTwinSubsystem::RetryProjectRole()
{
	if (!bBootstrapRoleGranted || !BackendSubsystem)
	{
		return false;
	}
	UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem::RetryProjectRole - loading '%s' with the provisioned role"), *GetCurrentConnectionName());
	bBootstrapNoRole = false;
	bBootstrapRoleGranted = false;
	OnBootstrapStatusChanged.Broadcast();
	BackendSubsystem->RecheckUserRole(); // -> HandleBackendUserAuthenticated -> RunProject
	return true;
}

void UTurboTwinSubsystem::HandleModuleRoleGranted()
{
	if (bBootstrapNoRole && !bBootstrapRoleGranted)
	{
		bBootstrapRoleGranted = true;
		OnBootstrapStatusChanged.Broadcast();
	}
}

FTurboTwinBootstrapStatus UTurboTwinSubsystem::GetBootstrapStatus() const
{
	FTurboTwinBootstrapStatus Status;

	// Stage. Before session ready it comes from the flow state (project selector
	// path) and the backend state (direct login, which never sets a flow state).
	// Once HandleBackendSessionReady armed the level stage it stays through a
	// reconnect resync (token refresh, network drop); before that, a Ready backend
	// state still means LoadingProject (it is set before OnSessionReady fires).
	const ESTDBSessionState BackendState = BackendSubsystem ? BackendSubsystem->GetSessionState() : ESTDBSessionState::Disconnected;
	const bool bProjectConnecting = BackendState == ESTDBSessionState::Connecting
		|| BackendState == ESTDBSessionState::Connected
		|| BackendState == ESTDBSessionState::Subscribing
		|| BackendState == ESTDBSessionState::Ready
		|| BackendState == ESTDBSessionState::Degraded;
	const UWorkOSAuthSubsystem* AuthSubsystem = GEngine ? GEngine->GetEngineSubsystem<UWorkOSAuthSubsystem>() : nullptr;
	// An Error after ready (network drop, failed sign-in) keeps that stage too: falling
	// through to Idle held the HUD with no menu shown, hiding the connection strip's
	// Reconnect and the bug-report button while inside the project.
	if (bBootstrapSessionReadyHandled && (bProjectConnecting || BackendState == ESTDBSessionState::Error))
	{
		Status.Stage = BootstrapLevelStage;
	}
	else if (bBootstrapNoRole && bProjectConnecting)
	{
		Status.Stage = bBootstrapRoleGranted ? ETurboTwinBootstrapStage::RoleGranted : ETurboTwinBootstrapStage::NoRole;
	}
	else if (SessionFlowState == ESessionFlowState::Authenticating)
	{
		Status.Stage = ETurboTwinBootstrapStage::WaitingForBrowser;
	}
	else if (SessionFlowState == ESessionFlowState::ConnectingToOrg
		|| SessionFlowState == ESessionFlowState::LoadingProjects
		|| (bProjectConnecting && AuthSubsystem && AuthSubsystem->IsLoginInProgress()))
	{
		Status.Stage = ETurboTwinBootstrapStage::Connecting;
	}
	else if (bProjectConnecting || SessionFlowState == ESessionFlowState::ConnectingToProject)
	{
		Status.Stage = ETurboTwinBootstrapStage::LoadingProject;
	}
	else if (bProjectSelectorFlow)
	{
		// The project selector path, before a project connects. Its flow message (a cancel,
		// a timeout, why sign-in failed) rides along as FailReason.
		switch (SessionFlowState)
		{
		case ESessionFlowState::Disconnected:
			Status.Stage = ETurboTwinBootstrapStage::SignIn;
			break;
		case ESessionFlowState::ProjectSelection:
			Status.Stage = ETurboTwinBootstrapStage::ProjectSelect;
			break;
		case ESessionFlowState::Error:
			Status.Stage = ETurboTwinBootstrapStage::SignInFailed;
			break;
		default:
			break;
		}
	}
	Status.bSignedIn = AuthSubsystem && AuthSubsystem->HasValidToken();

	// Names. The project list has the display name, keyed by the module name the connect
	// used (as the connection strip reads it). Only an exact module name: a slug test
	// matched a shorter project whose slug ends the name ("site" in
	// "...-alice-testing-site"). Without a list entry, the slug alone shows.
	const FString ConnectionName = GetCurrentConnectionName();
	Status.OrganizationName = TurboTwinConfig::GetOrganizationName();
	Status.ProjectName = ConnectionName.IsEmpty() ? TurboTwinConfig::GetProjectName() : ConnectionName;
	if (!Status.OrganizationName.IsEmpty() && Status.ProjectName.StartsWith(Status.OrganizationName + TEXT("-"), ESearchCase::IgnoreCase))
	{
		Status.ProjectName = Status.ProjectName.RightChop(Status.OrganizationName.Len() + 1);
	}
	// Remembered once resolved: the org socket idles during a long level download and
	// may be dropped, which must not turn the title back into the slug.
	if (!ConnectionName.IsEmpty() && CachedProjectDisplayNameFor.Equals(ConnectionName, ESearchCase::IgnoreCase) && !CachedProjectDisplayName.IsEmpty())
	{
		Status.ProjectName = CachedProjectDisplayName;
	}
	if (!ConnectionName.IsEmpty() && !CachedProjectDisplayNameFor.Equals(ConnectionName, ESearchCase::IgnoreCase))
	{
		const FTurboTwinProjectInfo* Project = CachedProjects.FindByPredicate([&ConnectionName](const FTurboTwinProjectInfo& P)
		{
			return P.ModuleName.Equals(ConnectionName, ESearchCase::IgnoreCase);
		});
		if (Project && !Project->DisplayName.IsEmpty())
		{
			Status.ProjectName = Project->DisplayName;
			CachedProjectDisplayName = Project->DisplayName;
			CachedProjectDisplayNameFor = ConnectionName;
		}
	}

	// Project data.
	Status.TwinsSynced = TwinsSyncedCount;
	Status.ModelCount = BootstrapModelCount;

	// Ground surfaces, from the current world's surface subsystem: the bootstrap world
	// (it subscribes the rows to count them even while a travel is pending), then the
	// level once HandleStartupMapLoaded switched the world context. Not from a world
	// being torn down, whose subsystems are gone.
	UWorld* World = CachedWorldContext.IsValid()
		? CachedWorldContext->GetWorld()
		: UGenericUtilityFunctions::GetEditorOrGameWorld(this);
	const bool bLiveWorld = World && World->IsGameWorld() && !World->bIsTearingDown;
	const UTurboTwinSurfaceSubsystem* Surfaces = bLiveWorld ? World->GetSubsystem<UTurboTwinSurfaceSubsystem>() : nullptr;
	if (Surfaces)
	{
		Surfaces->GetGroundSurfaceCounts(Status.SurfacesSettled, Status.SurfaceCount);
		Surfaces->GetGroundSurfaceDownload(Status.SurfaceBytesDone, Status.SurfaceBytesTotal);
	}

	// LoadingSurfaces ends when the ground is settled, latched so a later surface change
	// never brings the menu back. The asset tables must have applied first, or a ground
	// row whose renditions have not synced reads as unrenderable and the count as done
	// (the visual load queue's gate waits the same way). A world with no surface
	// subsystem has no ground to wait for; a world in teardown waits for the next one.
	if (Status.Stage == ETurboTwinBootstrapStage::LoadingSurfaces && !bLoadingSurfacesResolved && bLiveWorld)
	{
		bool bSettled = !Surfaces;
		if (Surfaces)
		{
			UGameInstance* GameInstance = World->GetGameInstance();
			const UTurboTwinAssetMountSubsystem* Mount = GameInstance ? GameInstance->GetSubsystem<UTurboTwinAssetMountSubsystem>() : nullptr;
			const bool bAssetModuleInPlay = Mount && (FSTDBHelperUtilities::GetAssetConnection() != nullptr || Mount->IsAssetModuleExpected());
			bSettled = (!bAssetModuleInPlay || Mount->AreAssetTablesApplied()) && Surfaces->AreGroundSurfacesSettled();
		}
		bLoadingSurfacesResolved = bSettled;
	}
	// The 60 s cap is a stall timeout: any ground progress (bytes or a settled surface)
	// restarts it, so a large terrain pak that keeps downloading keeps the menu up.
	if (Status.Stage == ETurboTwinBootstrapStage::LoadingSurfaces && !bLoadingSurfacesResolved
		&& (Status.SurfaceBytesDone != LoadingSurfacesBytesSeen || Status.SurfacesSettled != LoadingSurfacesSettledSeen))
	{
		LoadingSurfacesBytesSeen = Status.SurfaceBytesDone;
		LoadingSurfacesSettledSeen = Status.SurfacesSettled;
		LoadingSurfacesSince = FPlatformTime::Seconds();
	}
	if (Status.Stage == ETurboTwinBootstrapStage::LoadingSurfaces && !bLoadingSurfacesResolved
		&& FPlatformTime::Seconds() - LoadingSurfacesSince >= 60.0)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("TurboTwinSubsystem: no ground surface progress for 60 s (%d of %d settled); reporting the bootstrap as Ready anyway."),
			Status.SurfacesSettled, Status.SurfaceCount);
		bLoadingSurfacesResolved = true;
	}
	if (Status.Stage == ETurboTwinBootstrapStage::LoadingSurfaces && bLoadingSurfacesResolved)
	{
		Status.Stage = ETurboTwinBootstrapStage::Ready;
	}

	// Site level.
	// Before the travel is armed, read the configured map straight from ProjectConfig
	// (empty until the row syncs, and for a project without one), so the menu can
	// hide the site level rows when there is nothing to show. A bare level name nothing
	// resolves yet reports itself, as the arming does.
	Status.StartupMapPackage = BootstrapMapPackage;
	if (Status.StartupMapPackage.IsEmpty())
	{
		FString UnresolvedStem;
		Status.StartupMapPackage = GetStartupMapTravelTarget(GetCurrentConnectionName(), nullptr, /*bWarnInvalid=*/ false, &UnresolvedStem);
		if (Status.StartupMapPackage.IsEmpty())
		{
			Status.StartupMapPackage = UnresolvedStem;
		}
	}
	const bool bFlowMessageStage = Status.Stage == ETurboTwinBootstrapStage::SignIn
		|| Status.Stage == ETurboTwinBootstrapStage::ProjectSelect
		|| Status.Stage == ETurboTwinBootstrapStage::SignInFailed;
	Status.FailReason = bFlowMessageStage ? FlowStatusMessage : BootstrapFailReason;
	Status.LevelAssetId = LevelAssetId;
	Status.LevelSizeBytes = LevelSizeBytes;
	Status.bLevelOnThisMachine = bLevelOnThisMachine;
	const UTurboTwinAssetMountSubsystem* AssetMount = LevelAssetMount.Get();
	Status.DownloadProgress = (AssetMount && LevelAssetId > 0) ? AssetMount->GetDownloadProgress(LevelAssetId) : -1.f;
	return Status;
}

void UTurboTwinSubsystem::SetBootstrapLevelStage(ETurboTwinBootstrapStage NewStage)
{
	const bool bWatchForLevel = NewStage == ETurboTwinBootstrapStage::NoLevel || NewStage == ETurboTwinBootstrapStage::LevelAppeared;
	UTurboTwinAssetMountSubsystem* AssetMount = LevelAssetMount.Get();
	if (bWatchForLevel && !LevelAssetWatchHandle.IsValid() && AssetMount)
	{
		LevelAssetWatchHandle = AssetMount->OnPakAssetRowsChanged.AddUObject(this, &UTurboTwinSubsystem::HandlePakAssetRowsChanged);
	}
	else if (!bWatchForLevel && LevelAssetWatchHandle.IsValid())
	{
		if (AssetMount)
		{
			AssetMount->OnPakAssetRowsChanged.Remove(LevelAssetWatchHandle);
		}
		LevelAssetWatchHandle.Reset();
	}

	if (NewStage == ETurboTwinBootstrapStage::LoadingSurfaces)
	{
		LoadingSurfacesSince = FPlatformTime::Seconds();
		LoadingSurfacesBytesSeen = 0;
		LoadingSurfacesSettledSeen = 0;
		bLoadingSurfacesResolved = false;
	}
	BootstrapLevelStage = NewStage;
	OnBootstrapStatusChanged.Broadcast();
}

void UTurboTwinSubsystem::HandlePakAssetRowsChanged()
{
	// Bound while NoLevel or LevelAppeared. In LevelAppeared it keeps the size and
	// cache state current.
	UTurboTwinAssetMountSubsystem* AssetMount = LevelAssetMount.Get();
	if (!AssetMount || BootstrapMapPackage.IsEmpty())
	{
		return;
	}
	// The asset row is minted before its pak is uploaded: wait for a current version
	// with a primary file (nonzero size), or RetryStartupMap would fail to mount.
	// The level is named after the configured stem when the map was given as one (an
	// unresolved one is BootstrapMapPackage itself), else after the map path's stem.
	const FString LevelStem = !StartupStemCachePath.IsEmpty() && StartupStemCachePath.Equals(BootstrapMapPackage, ESearchCase::IgnoreCase)
		? StartupStemCacheStem
		: FPackageName::GetShortName(BootstrapMapPackage);
	const int64 AssetId = AssetMount->FindPakAssetIdByName(LevelStem);
	if (AssetId < 0 || AssetMount->GetPakSizeBytes(AssetId) <= 0)
	{
		return;
	}
	if (BootstrapLevelStage == ETurboTwinBootstrapStage::NoLevel)
	{
		UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem: Level asset %lld for startup map '%s' appeared; RetryStartupMap can open it now"),
			AssetId, *BootstrapMapPackage);
	}
	LevelAssetId = AssetId;
	LevelSizeBytes = AssetMount->GetPakSizeBytes(AssetId);
	bLevelOnThisMachine = AssetMount->IsPakCached(AssetId);
	SetBootstrapLevelStage(ETurboTwinBootstrapStage::LevelAppeared);
}

int32 UTurboTwinSubsystem::CountDistinctModelAssets(const FString& ConnectionName) const
{
	UTTcDbConnection* Conn = FSTDBHelperUtilities::GetCoreConnection(ConnectionName);
	if (!Conn || !Conn->Db || !Conn->Db->DigitalTwin || !Conn->Db->TwinAssetBinding
		|| !Conn->Db->ModelAssetBinding || !Conn->Db->ModelAssetBinding->Dtmi)
	{
		return 0;
	}
	// A binding names its asset by asset-module id, or by path for disk assets.
	auto ModelKey = [](const FString& AssetPath, const FStdbCoreModuleBindingsOptionalUInt64& AssetId)
	{
		return AssetId.bHasValue ? FString::Printf(TEXT("#%llu"), AssetId.Value) : AssetPath;
	};

	TSet<FString> Models;
	TSet<FString> TwinsWithOwnBinding;
	for (const FTTcTwinAssetBindingType& Binding : Conn->Db->TwinAssetBinding->Iter())
	{
		TwinsWithOwnBinding.Add(Binding.TwinId);
		Models.Add(ModelKey(Binding.AssetPath, Binding.AssetModuleAssetId));
	}
	TSet<FString> Dtmis;
	for (const FTTcDigitalTwinType& Twin : Conn->Db->DigitalTwin->Iter())
	{
		if (!TwinsWithOwnBinding.Contains(Twin.TwinId))
		{
			Dtmis.Add(Twin.Dtmi);
		}
	}
	for (const FString& Dtmi : Dtmis)
	{
		const FTTcModelAssetBindingType Binding = Conn->Db->ModelAssetBinding->Dtmi->Find(Dtmi);
		if (!Binding.Dtmi.IsEmpty())
		{
			Models.Add(ModelKey(Binding.AssetPath, Binding.AssetModuleAssetId));
		}
	}
	Models.Remove(FString());
	return Models.Num();
}

void UTurboTwinSubsystem::EnsureFreshPlaySessionSetup(UObject* WorldContextObject)
{
	// Only act when EndPIE flagged a genuine PIE stop→start. A widget re-created after
	// in-play world travel hits the same "already connected" fast path but must NOT
	// re-teleport / re-travel — the flag is false there, so this is a no-op.
	if (!bPlaySessionEndedNeedsFreshSetup)
	{
		return;
	}
	bPlaySessionEndedNeedsFreshSetup = false;

	// The persistent connection is what let the login widget short-circuit; if we're not
	// actually connected the normal login flow is running and will do the setup itself.
	const FString ConnectionName = GetCurrentConnectionName();
	if (ConnectionName.IsEmpty())
	{
		return;
	}

	// Resolve the NEW play world (the old one was torn down on stop). Prefer the caller's
	// context (the login widget), fall back to the active game/PIE world.
	UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	if (!World)
	{
		World = UGenericUtilityFunctions::GetEditorOrGameWorld(this);
	}
	if (!World)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("TurboTwinSubsystem::EnsureFreshPlaySessionSetup - no play world resolved; skipping fresh-play setup"));
		return;
	}
	CachedWorldContext = World;

	UE_LOG(LogTemp, Log,
		TEXT("TurboTwinSubsystem: Fresh PIE play on a reused connection — re-running geo-ref + teleport + startup-map travel for '%s'"),
		*ConnectionName);

	// Mirror the initial-connection path of HandleBackendSessionReady. bGeoReferencingConfigured
	// was cleared by HandleEndPIE, so geo-ref re-configures against this world.
	SetupProjectGeoReferencing(World, ConnectionName);

	// The critical step: travel to the project's startup level (its Datasmith meshes),
	// which the reused-connection play never did.
	TryOpenProjectStartupMap(ConnectionName, World);
	// After the travel decision, so a pawn the travel is about to destroy is not moved.
	ApplyProjectStartPose(World);
}

void UTurboTwinSubsystem::HandleBackendSessionDisconnected(const FString& InConnectionName)
{
	// During token refresh, the disconnect is transient — preserve state so reconnect is seamless.
	const ESTDBReconnectReason ReconnectReason = BackendSubsystem ? BackendSubsystem->GetReconnectReason() : ESTDBReconnectReason::None;
	const bool bIsTransientReconnect = (ReconnectReason == ESTDBReconnectReason::TokenRefresh);

	if (bIsTransientReconnect)
	{
		UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem::HandleBackendSessionDisconnected - Token refresh disconnect for '%s' — preserving state"), *InConnectionName);
		// Only reset geo-ref flag so it reconfigures on reconnect
		bGeoReferencingConfigured = false;
		bDeferGeoRefToFirstTwin = false;
		ClearReferencedTwinGeoRefDeferral();
		// Do NOT clear TwinActorMap, unbind delegates, or change flow state.
		// Twin actors and delegates survive the brief disconnect.
		return;
	}

	UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem::HandleBackendSessionDisconnected - Session disconnected for '%s'"), *InConnectionName);

	// Reset geo-referencing state
	bGeoReferencingConfigured = false;
	bDeferGeoRefToFirstTwin = false;
	ClearReferencedTwinGeoRefDeferral();

	// Unbind from Spacetime twin events (dynamic delegates bound in Initialize)
	if (bSTDBTwinDelegatesBound)
	{
		USTDBSubscriptionManager* SubManager = GEngine->GetEngineSubsystem<USTDBSubscriptionManager>();
		if (SubManager)
		{
			SubManager->OnTwinAdded.RemoveDynamic(this, &UTurboTwinSubsystem::HandleSTDBTwinAdded);
			SubManager->OnTwinUpdated.RemoveDynamic(this, &UTurboTwinSubsystem::HandleSTDBTwinUpdated);
			SubManager->OnTwinDeleted.RemoveDynamic(this, &UTurboTwinSubsystem::HandleSTDBTwinDeleted);
		}
		bSTDBTwinDelegatesBound = false;
		UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem: Unbound from Spacetime twin events"));
	}

	// Unbind real-time twin spawn/delete delegates (native delegates bound in HandleBackendSessionReady)
	USTDBSubscriptionManager* SubMgr = GEngine ? GEngine->GetEngineSubsystem<USTDBSubscriptionManager>() : nullptr;
	if (SubMgr)
	{
		if (RealtimeTwinAddedHandle.IsValid())
		{
			SubMgr->OnTwinAddedNative.Remove(RealtimeTwinAddedHandle);
			RealtimeTwinAddedHandle.Reset();
			UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem: Unbound RealtimeTwinAddedHandle"));
		}
		if (RealtimeTwinDeletedHandle.IsValid())
		{
			SubMgr->OnTwinDeletedNative.Remove(RealtimeTwinDeletedHandle);
			RealtimeTwinDeletedHandle.Reset();
			UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem: Unbound RealtimeTwinDeletedHandle"));
		}
		if (TwinAssetBindingChangedHandle.IsValid())
		{
			SubMgr->OnTwinAssetBindingChangedNative.Remove(TwinAssetBindingChangedHandle);
			TwinAssetBindingChangedHandle.Reset();
		}
		if (ModelAssetBindingChangedHandle.IsValid())
		{
			SubMgr->OnModelAssetBindingChangedNative.Remove(ModelAssetBindingChangedHandle);
			ModelAssetBindingChangedHandle.Reset();
		}
		SubMgr->OnModelAddedNative.Remove(ModelAddedHandle);
		SubMgr->OnModelDeletedNative.Remove(ModelDeletedHandle);
		ModelAddedHandle.Reset();
		ModelDeletedHandle.Reset();
		SubMgr->OnTwinMetadataInsertedNative.Remove(SpawnMetadataInsertedHandle);
		SubMgr->OnTwinMetadataUpdatedNative.Remove(SpawnMetadataUpdatedHandle);
		SpawnMetadataInsertedHandle.Reset();
		SpawnMetadataUpdatedHandle.Reset();
	}

	// Clear twin spawn caches (so reconnect starts fresh)
	ClearTwinSpawnCaches();

	// Forward the event
	OnSessionDisconnected.Broadcast(InConnectionName);

	// Handle flow state transition on unexpected disconnect
	if (SessionFlowState == ESessionFlowState::Connected)
	{
		// If still authenticated with org, return to project selection
		UWorkOSAuthSubsystem* AuthSubsystem = GEngine ? GEngine->GetEngineSubsystem<UWorkOSAuthSubsystem>() : nullptr;
		if (AuthSubsystem && AuthSubsystem->HasValidToken())
		{
			SetSessionFlowState(ESessionFlowState::ProjectSelection, TEXT("Disconnected from project"));
		}
		else
		{
			SetSessionFlowState(ESessionFlowState::Disconnected);
		}
	}
}

void UTurboTwinSubsystem::HandleBackendSessionStateChanged(ESTDBSessionState NewState, const FString& ConnectionName)
{
	UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem::HandleBackendSessionStateChanged - State: %d, Connection: '%s'"),
		static_cast<int32>(NewState), *ConnectionName);

	// When state changes to Subscribing, ensure twin delegates are bound BEFORE subscription sync starts
	// This is critical for reconnection scenarios - the sync fires OnTwinAdded for all existing twins
	if (NewState == ESTDBSessionState::Subscribing)
	{
		// Every sync (a reconnect too) delivers all twin rows again: count from zero.
		TwinsSyncedCount = 0;

		if (!bSTDBTwinDelegatesBound)
		{
			USTDBSubscriptionManager* SubManager = GEngine->GetEngineSubsystem<USTDBSubscriptionManager>();
			if (SubManager)
			{
				SubManager->OnTwinAdded.AddDynamic(this, &UTurboTwinSubsystem::HandleSTDBTwinAdded);
				SubManager->OnTwinUpdated.AddDynamic(this, &UTurboTwinSubsystem::HandleSTDBTwinUpdated);
				SubManager->OnTwinDeleted.AddDynamic(this, &UTurboTwinSubsystem::HandleSTDBTwinDeleted);
				bSTDBTwinDelegatesBound = true;
				UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem: Bound Spacetime twin events before subscription sync"));
			}
		}
	}

	// Forward error state to UI (but not Degraded — that's handled by module health)
	if (NewState == ESTDBSessionState::Error)
	{
		// Pull the classified failure reason from the backend so we can show a
		// message that actually helps the user recover. Falls back to the old
		// generic copy when we have no classification (e.g. Unknown/None).
		ESTDBSessionErrorKind ErrorKind = ESTDBSessionErrorKind::None;
		FString RawError;
		if (BackendSubsystem)
		{
			ErrorKind = BackendSubsystem->GetLastErrorKind();
			RawError = BackendSubsystem->GetLastErrorMessage();
		}

		FString UserFacingMessage;
		switch (ErrorKind)
		{
		case ESTDBSessionErrorKind::AuthFailed:
			UserFacingMessage = TEXT("Access denied. The signed-in account does not have permission for this project. Try signing in as a different user.");
			break;
		case ESTDBSessionErrorKind::ConnectionFailed:
			UserFacingMessage = TEXT("Unable to reach TurboTwin. Check your connection and try again.");
			break;
		default:
			UserFacingMessage = TEXT("Connection failed. Please try again.");
			break;
		}

		UE_LOG(LogTemp, Warning, TEXT("TurboTwinSubsystem: session error kind=%d raw='%s' -> '%s'"),
			static_cast<int32>(ErrorKind), *RawError, *UserFacingMessage);

		OnSessionError.Broadcast(UserFacingMessage);
		OnSessionErrorDetailed.Broadcast(ErrorKind, UserFacingMessage);
	}

	// The bootstrap stage reads the backend state (direct login sets no flow state).
	OnBootstrapStatusChanged.Broadcast();
}

void UTurboTwinSubsystem::HandleModuleHealthChanged(ESTDBModuleKind Module, bool bConnected)
{
	UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem: Module %d health changed to %s"),
		static_cast<int32>(Module), bConnected ? TEXT("Connected") : TEXT("Disconnected"));

	OnModuleHealthChanged.Broadcast(Module, bConnected);
	OnModuleHealthChangedNative.Broadcast(Module, bConnected);
}

FSTDBModuleHealthState UTurboTwinSubsystem::GetModuleHealth() const
{
	if (BackendSubsystem)
	{
		return BackendSubsystem->GetModuleHealth();
	}
	return FSTDBModuleHealthState();
}

bool UTurboTwinSubsystem::IsConnectionLost() const
{
	return BackendSubsystem
		&& !BackendSubsystem->GetCurrentConnectionName().IsEmpty()
		&& BackendSubsystem->HasSessionReachedReady()
		&& !BackendSubsystem->GetModuleHealth().IsFullyConnected();
}

bool UTurboTwinSubsystem::HasReconnectGivenUp() const
{
	const FString ConnectionName = GetCurrentConnectionName();
	const USTDBConnectionManager* ConnMgr = GEngine ? GEngine->GetEngineSubsystem<USTDBConnectionManager>() : nullptr;
	return ConnMgr && !ConnectionName.IsEmpty() && ConnMgr->HasReconnectGivenUp(ConnectionName);
}

void UTurboTwinSubsystem::ReconnectNow()
{
	const FString ConnectionName = GetCurrentConnectionName();
	USTDBConnectionManager* ConnMgr = GEngine ? GEngine->GetEngineSubsystem<USTDBConnectionManager>() : nullptr;
	if (!ConnMgr || ConnectionName.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("TurboTwinSubsystem::ReconnectNow - no session to reconnect"));
		return;
	}
	ConnMgr->ReconnectNow(ConnectionName);
}

//~ End Backend Subsystem Callbacks

FString UTurboTwinSubsystem::GetJsonStringFromModel(FDTDLModel Model)
{
    return JsonHelperDTDL::ConvertModelToJSON(Model);
}

FString UTurboTwinSubsystem::LoadJSONFile(FString FilePath)
{
    FString Result;
    JsonHelperCommon::ReadJsonFromFile(FilePath, Result);
    return Result;
}

bool UTurboTwinSubsystem::ValidateDTMI(const FString Id)
{
    const FString DTMI = Id;
    FString ErrorMessage;

    // Early exit for length constraints
    const int32 DTMI_Length = DTMI.Len();
    if (DTMI_Length > 4096) {
        ErrorMessage = TEXT("Id exceeds the maximum length of 4096 characters.");
        Handlers::LogHandler::AddMessageToLog(ErrorMessage, ELogMessageType::Error);
        return false;
    }

    // Reserved prefixes check
    if (DTMI.StartsWith(TEXT("dtmi:dtdl:")) || DTMI.StartsWith(TEXT("dtmi:standard:"))) {
        ErrorMessage = TEXT("Id uses a reserved prefix (e.g., 'dtmi:dtdl:' or 'dtmi:standard:').");
        Handlers::LogHandler::AddMessageToLog(ErrorMessage, ELogMessageType::Error);
        return false;
    }

    // Validate DTMI structure with regex
    const FString RegexPattern = TEXT("^dtmi:(?:_+[A-Za-z0-9]|[A-Za-z])(?:[A-Za-z0-9_]*[A-Za-z0-9])?(?::(?:_+[A-Za-z0-9]|[A-Za-z])(?:[A-Za-z0-9_]*[A-Za-z0-9])?)*(?:;[1-9][0-9]{0,8}(?:\\.[1-9][0-9]{0,5})?)?(?:#(?:(?:_+[A-Za-z0-9]|[A-Za-z])(?:[A-Za-z0-9_]*[A-Za-z0-9])?)?)?$");

    FRegexPattern DTMIRegex(RegexPattern);
    FRegexMatcher RegexMatcher(DTMIRegex, DTMI);

    if (!RegexMatcher.FindNext()) {
        // If regex fails, perform incremental validation to determine the exact error
        ValidateDTMIWithDetailedChecks(DTMI, ErrorMessage);
        Handlers::LogHandler::AddMessageToLog(ErrorMessage, ELogMessageType::Error);
        return false;
    }

    // If regex passes, DTMI is valid
    return true;
}

/**
 * Performs incremental validation of the DTMI components to provide detailed error feedback.
 */
bool UTurboTwinSubsystem::ValidateDTMIWithDetailedChecks(const FString& DTMI, FString& ErrorMessage)
{
    // Split DTMI into scheme, path, and version
    FString Scheme, PathAndVersion;
    if (!DTMI.Split(TEXT(":"), &Scheme, &PathAndVersion)) {
        ErrorMessage = TEXT("Id must start with the 'dtmi:' scheme.");
        return false;
    }

    if (Scheme != TEXT("dtmi")) {
        ErrorMessage = TEXT("Id scheme must be 'dtmi'.");
        return false;
    }

    FString Path, Version;
    if (PathAndVersion.Split(TEXT(";"), &Path, &Version)) {
        // Validate version if present
        if (!ValidateDTMIVersion(Version, ErrorMessage)) {
            return false;
        }
    }
    else {
        Path = PathAndVersion; // No version provided, which is valid
    }

    TArray<FString> PathSegments;
    Path.ParseIntoArray(PathSegments, TEXT(":"));

    if (PathSegments.Num() == 0) {
        ErrorMessage = TEXT("Id path must contain at least one segment.");
        return false;
    }

    for (const FString& Segment : PathSegments) {
        if (!ValidateDTMISegment(Segment, ErrorMessage)) {
            return false;
        }
    }

    // If all checks pass, DTMI is valid
    return true;
}

/**
 * Validates a single segment of the DTMI path.
 */
bool UTurboTwinSubsystem::ValidateDTMISegment(const FString& Segment, FString& ErrorMessage)
{
    // Check if segment starts with a valid character
    if (FChar::IsDigit(Segment[0])) {
        ErrorMessage = FString::Printf(TEXT("DTMI segment '%s' starts with a digit, which is not allowed."), *Segment);
        return false;
    }

    // Check if segment ends with an underscore
    if (Segment.EndsWith(TEXT("_"))) {
        ErrorMessage = FString::Printf(TEXT("DTMI segment '%s' ends with an underscore, which is not allowed."), *Segment);
        return false;
    }

    // Ensure segment only contains valid characters
    const FString AllowedCharacters = TEXT("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_");
    for (TCHAR Char : Segment) {
        int Index;
        if (!AllowedCharacters.FindChar(Char, Index)) {
            ErrorMessage = FString::Printf(TEXT("DTMI segment '%s' contains invalid character '%c'."), *Segment, Char);
            return false;
        }
    }

    return true;
}

/**
 * Validates the version part of the DTMI.
 */
bool UTurboTwinSubsystem::ValidateDTMIVersion(const FString& Version, FString& ErrorMessage)
{
    // Regex for version validation: single integer or two-part version (major.minor)
    const FString VersionRegex = TEXT(R"(^(0|[1-9][0-9]{0,8})(\.[1-9][0-9]{0,5})?$)");
    FRegexPattern VersionPattern(VersionRegex);
    FRegexMatcher VersionMatcher(VersionPattern, Version);

    if (!VersionMatcher.FindNext()) {
        ErrorMessage = FString::Printf(TEXT("DTMI version '%s' is invalid. Version must be a single integer or a two-part version (e.g., '1' or '1.2')."), *Version);
        return false;
    }

    return true;
}

TArray<FString> UTurboTwinSubsystem::GetPropertyTypes()
{
    TArray<FString> Properties;
    Properties.Add("Property");
    Properties.Add("Relationship");
    Properties.Add("Telemetry");
    Properties.Add("Component");
    Properties.Add("Geospatial");
    return Properties;
}

TArray<FString> UTurboTwinSubsystem::GetSchemaTypes(ESchemaGroup SchemaGroup)
{
    TArray<FString> SchemaTypes;
    if (SchemaGroup == ESchemaGroup::Simple) {
        SchemaTypes.Add("boolean");
        SchemaTypes.Add("date");
        SchemaTypes.Add("dateTime");
        SchemaTypes.Add("double");
        SchemaTypes.Add("duration");
        SchemaTypes.Add("float");
        SchemaTypes.Add("integer");
        SchemaTypes.Add("long");
        SchemaTypes.Add("string");
        SchemaTypes.Add("time");
    }
    else if (SchemaGroup == ESchemaGroup::Complex) {
        SchemaTypes.Add("array");
        SchemaTypes.Add("enum");
        SchemaTypes.Add("map");
    }
    else if (SchemaGroup == ESchemaGroup::Geospatial) {
        SchemaTypes.Add("lineString");
        SchemaTypes.Add("multiLineString");
        SchemaTypes.Add("multiPoint");
        SchemaTypes.Add("multiPolygon");
        SchemaTypes.Add("point");
        SchemaTypes.Add("polygon");
    }
    else if (SchemaGroup == ESchemaGroup::EnumType) {
        SchemaTypes.Add("string");
        SchemaTypes.Add("integer");
    }
    else {
        SchemaTypes.Add("boolean");
        SchemaTypes.Add("date");
        SchemaTypes.Add("dateTime");
        SchemaTypes.Add("double");
        SchemaTypes.Add("duration");
        SchemaTypes.Add("float");
        SchemaTypes.Add("integer");
        SchemaTypes.Add("long");
        SchemaTypes.Add("string");
        SchemaTypes.Add("time");
        SchemaTypes.Add("array");
        SchemaTypes.Add("enum");
        SchemaTypes.Add("map");
    }
    return SchemaTypes;
}

void UTurboTwinSubsystem::DeleteModel(const FString& ModelFilePath)
{
    UFileHelperFunctions::DeleteFile(ModelFilePath);
}

bool UTurboTwinSubsystem::GetTwinActorInSceneById(FString InTwinId, ATwinActor*& TwinActor)
{

    UWorld* World = UGenericUtilityFunctions::GetEditorOrGameWorld(GetWorld());
    if (!World)
    {
        return false;
    }

    // Get all TwinActors in the world
    TArray<AActor*> OutActors;
    UGameplayStatics::GetAllActorsOfClass(World, ATwinActor::StaticClass(), OutActors);
    
    for (AActor* CurrentActor : OutActors)
    {
        ATwinActor* CurrentTwinActor = Cast<ATwinActor>(CurrentActor);
        if (CurrentTwinActor) {
            if (CurrentTwinActor->GetTwinId() == InTwinId)
            {
                TwinActor = CurrentTwinActor;
                return true;
            }
        }
    }

    return false;
}


bool UTurboTwinSubsystem::GetAllTwinActorsInScene(TArray<ATwinActor*>& TwinActors)
{
    UWorld* World = UGenericUtilityFunctions::GetEditorOrGameWorld(this);
    if (!World)
    {
        return false;
    }

    // Get all TwinActors in the world
    TArray<AActor*> OutActors;
    UGameplayStatics::GetAllActorsOfClass(World, ATwinActor::StaticClass(), OutActors);

    for (AActor* CurrentActor : OutActors)
    {
        if (ATwinActor* TwinActor = Cast<ATwinActor>(CurrentActor))
        {
            TwinActors.Add(TwinActor);
        }
    }

    return !TwinActors.IsEmpty();
}

void UTurboTwinSubsystem::GetRegisteredTwinActors(const UWorld* World, TArray<ATwinActor*>& TwinActors) const
{
    TwinActors.Reserve(TwinActors.Num() + TwinActorMap.Num());

    for (const TPair<FString, TWeakObjectPtr<ATwinActor>>& Pair : TwinActorMap)
    {
        ATwinActor* TwinActor = Pair.Value.Get();
        if (TwinActor && (!World || TwinActor->GetWorld() == World))
        {
            TwinActors.Add(TwinActor);
        }
    }
}

void UTurboTwinSubsystem::SpawnTwinsInEditor()
{
    // TODO: FileTree system removed - this function needs to be reimplemented using Spacetime cache
    // For now, just log a warning and return early
    Handlers::LogHandler::AddMessageToLog("SpawnTwinsInEditor: FileTree system removed - use SpawnTwinsFromSTDB instead.", ELogMessageType::Warning);
    return;

    // Original FileTree-based implementation commented out:
    // // Get all TwinActors currently in the scene
    // TArray<ATwinActor*> TwinActors;
    // if (!GetAllTwinActorsInScene(TwinActors))
    // {
    //     Handlers::LogHandler::AddMessageToLog("No Twin Actors found in the scene.", ELogMessageType::Warning);
    //     return;
    // }
    //
    // // Get all twins from the File Tree system
    // UFileTreeSubsystem* FileTreeSubsystem = GEngine->GetEngineSubsystem<UFileTreeSubsystem>();
    // if (!FileTreeSubsystem)
    // {
    //     Handlers::LogHandler::AddMessageToLog("Failed to get FileTreeSubsystem.", ELogMessageType::Error);
    //     return;
    // }
    //
    // UFileTreeHelperTwin* TwinHelper = FileTreeSubsystem->GetFileTreeTwin(EDataSource::STDB);
    // if (!TwinHelper)
    // {
    //     Handlers::LogHandler::AddMessageToLog("Failed to get FileTreeHelperTwin from FileTreeSubsystem.", ELogMessageType::Error);
    //     return;
    // }
    //
    // TMap<FString, UFileTreeTwin*> FileTreeTwins = TwinHelper->GetFileTreeTwins();
    //
    // TSet<FString> ProcessedTwinIds;
    //
    // // Update existing twin actors or mark them for new spawning
    // for (const TPair<FString, UFileTreeTwin*>& Pair : FileTreeTwins)
    // {
    //     const FString& TwinId = Pair.Key;
    //     UFileTreeTwin* FileTreeTwin = Pair.Value;
    //
    //     if (!FileTreeTwin)
    //     {
    //         continue;
    //     }
    //
    //     FDTDLTwin TwinRef = FileTreeTwin->GetTwin();
    //     bool bFound = false;
    //
    //     for (ATwinActor* TwinActorRef : TwinActors)
    //     {
    //         if (TwinActorRef->GetTwinId() == TwinId)
    //         {
    //             bFound = true;
    //             ProcessedTwinIds.Add(TwinId);
    //
    //             // Set the actor's location if coordinates are available
    //             if (TwinRef.Coordinates.Num() == 3)
    //             {
    //                 FVector NewLoc(TwinRef.Coordinates[0], TwinRef.Coordinates[1], TwinRef.Coordinates[2]);
    //                 TwinActorRef->SetActorLocation(NewLoc);
    //             }
    //
    //             TwinActorRef->SetFileTreeTwinFromId();
    //             TwinActorRef->InitTwinActor(TwinRef);
    //
    //             if (TwinRef.TwinId.IsEmpty())
    //             {
    //                 TwinRef.TwinId = "Twin_" + FString::FromInt(FMath::RandRange(1000, 9999));
    //             }
    //
    // #if WITH_EDITOR
    //             UTurboTwinEditorEvents::OnSetActorLabelInEditor.Broadcast(TwinActorRef, TwinRef.TwinId);
    // #endif
    //             break;
    //         }
    //     }
    //
    //     // Spawn a new twin actor if no match was found
    //     if (!bFound)
    //     {
    //         if (TwinRef.TwinId.IsEmpty())
    //         {
    //             TwinRef.TwinId = "Twin_" + FString::FromInt(FMath::RandRange(1000, 9999));
    //         }
    //         ProcessedTwinIds.Add(TwinRef.TwinId);
    //     }
    // }
}


void UTurboTwinSubsystem::StartFetchingRelationships()
{
    /*LevelActors.Empty();
    
    TArray<ATwinActor*> TwinActors;
    bool TwinActorsFound = GetAllTwinActorsInScene(TwinActors);

    for (int32 i = 0; i < TwinActors.Num(); i++) {
        ATwinActor* Twin = TwinActors[i];
        if (Twin) {
            Twin->TwinRef.IncomingRelationships.Empty();
            Twin->TwinRef.OutgoingRelationships.Empty();
            LevelActors.Add(Twin);
        }
    }

    TotallTwins = LevelActors.Num();*/
    CurrentProcessingTwin = "Starting fetch...";

    LastTwinIndex = -1;

    //NotifyHandle = FSlateNotificationManager::Get().StartProgressNotification(FText::FromString("Fetching Relationships"), LevelActors.Num());

    GetTwinRelationships();
}

void UTurboTwinSubsystem::StartFetchingRelationshipsLocally()
{
    // With Spacetime, relationships are auto-synced via subscriptions.
    // This function is kept for API compatibility.
    LevelActors.Empty();

    TArray<ATwinActor*> TwinActors;
    bool TwinActorsFound = GetAllTwinActorsInScene(TwinActors);

    for (ATwinActor* Twin : TwinActors)
    {
        if (Twin)
        {
            LevelActors.Add(Twin);
        }
    }
}

void UTurboTwinSubsystem::ShowRelationshipHighlight()
{
    TArray<ATwinActor*> TwinActors;
    bool TwinActorsFound = GetAllTwinActorsInScene(TwinActors);

    for (int32 i = 0; i < TwinActors.Num(); i++) {
        ATwinActor* Twin = TwinActors[i];
        if (Twin) {
            Twin->VisualizeRelationships(false);
        }
    }
}

FString UTurboTwinSubsystem::GetCurrentTwinFromRelationshipProcess()
{
    return CurrentProcessingTwin;
}

float UTurboTwinSubsystem::GetFetchingProgressPercent()
{
    float f1 = LastTwinIndex;
    float f2 = TotallTwins;
    return f1 / f2;
}

void UTurboTwinSubsystem::FetchTwinsCompleted_Implementation(bool bEditor)
{
    FSlateNotificationManager::Get().CancelProgressNotification(NotifyHandle);
}

void UTurboTwinSubsystem::GetTwinRelationships()
{
    // TODO: FileTree system removed - need to implement using Spacetime cache
    // UFileTreeSubsystem* FileTreeSubsystem = GEngine->GetEngineSubsystem<UFileTreeSubsystem>();
    // if (FileTreeSubsystem != nullptr) {
    //     UFileTreeHelperTwin* TwinHelper = FileTreeSubsystem->GetFileTreeTwin(EDataSource::STDB);
    //     if (TwinHelper) {
    //         TMap<FString, UFileTreeTwin*> MapTwins = TwinHelper->GetFileTreeTwins();
    //
    //         TArray<UFileTreeTwin*> TwinArray;
    //         MapTwins.GenerateValueArray(TwinArray);
    //         TArray<FString> TwinIds;
    //         for (auto& FileTreeTwinRef : TwinArray) {
    //             TwinIds.Add(FileTreeTwinRef->GetTwin().TwinId);
    //         }
    //         FetchOutgoingRelationships("", TwinIds);
    //     }
    // }
}

void UTurboTwinSubsystem::UpdateRelationships(const FString& TwinId)
{
    // Deprecated: Relationships are auto-synced via Spacetime subscriptions
    CachedTwinId = TwinId;
}

void UTurboTwinSubsystem::DeleteAllTwinActors()
{
    TArray<ATwinActor*> TwinActors;
    bool TwinActorsFound = GetAllTwinActorsInScene(TwinActors);

    for (ATwinActor* TwinActor : TwinActors)
    {
        if (TwinActor)
        {
            TwinActor->Destroy();
        }
    }
}

bool UTurboTwinSubsystem::DeleteOrphanedTwinActors(TArray<ATwinActor*> ActorsToDelete)
{

    for (ATwinActor* TwinActor : ActorsToDelete)
    {
        if (TwinActor)
        {
            TwinActor->Destroy();
        }
    }

    return true;
}

//~ Begin Spacetime Twin Spawning

TSubclassOf<ATwinActor> UTurboTwinSubsystem::ResolveTwinActorClass(
    const FString& TwinId,
    const FString& Dtmi,
    ETTcLocationModeType LocationMode,
    const FString& ConnectionName)
{
    const UTurboTwinSettings* Settings = UTurboTwinSettings::Get();
    const UTurboTwinProjectSettings* ProjectSettings = UTurboTwinProjectSettings::Get();
    if (!Settings)
    {
        return nullptr;
    }

    // Priority 1: Spacetime twin_ue_class (per-twin database override — highest priority)
    UTTcDbConnection* CoreConn = FSTDBHelperUtilities::GetCoreConnection(ConnectionName);
    if (CoreConn && CoreConn->Db && CoreConn->Db->TwinUeClass && !TwinId.IsEmpty())
    {
        FTTcTwinUeClassType Row = CoreConn->Db->TwinUeClass->TwinId->Find(TwinId);
        if (!Row.TwinId.IsEmpty())
        {
            FSoftClassPath ClassPath(Row.ClassPath);
            UClass* LoadedClass = ClassPath.TryLoadClass<ATwinActor>();
            if (LoadedClass)
            {
                return LoadedClass;
            }
            UE_LOG(LogTemp, Warning, TEXT("ResolveTwinActorClass: Failed to load twin_ue_class '%s' for twin '%s', falling through"), *Row.ClassPath, *TwinId);
        }
    }

    // Priority 2: Spacetime model_ue_class (per-model database override)
    if (CoreConn && CoreConn->Db && CoreConn->Db->ModelUeClass && !Dtmi.IsEmpty())
    {
        FTTcModelUeClassType Row = CoreConn->Db->ModelUeClass->Dtmi->Find(Dtmi);
        if (!Row.Dtmi.IsEmpty())
        {
            FSoftClassPath ClassPath(Row.ClassPath);
            UClass* LoadedClass = ClassPath.TryLoadClass<ATwinActor>();
            if (LoadedClass)
            {
                return LoadedClass;
            }
            UE_LOG(LogTemp, Warning, TEXT("ResolveTwinActorClass: Failed to load model_ue_class '%s' for model '%s', falling through"), *Row.ClassPath, *Dtmi);
        }
    }

    // Priority 3: Unreal per-twin fallback (project settings)
    if (const TSoftClassPtr<ATwinActor>* TwinOverride = ProjectSettings->TwinClassFallbacks.Find(TwinId))
    {
        if (TwinOverride->IsNull())
        {
            // Key exists with null class = explicitly skip this twin
            return nullptr;
        }
        UClass* LoadedClass = TwinOverride->LoadSynchronous();
        if (LoadedClass)
        {
            return LoadedClass;
        }
        // Key exists but failed to load — treat as skip
        return nullptr;
    }

    // Priority 4: Unreal per-model fallback (project settings)
    if (const TSoftClassPtr<ATwinActor>* ModelOverride = ProjectSettings->ModelClassFallbacks.Find(Dtmi))
    {
        if (ModelOverride->IsNull())
        {
            // Key exists with null class = explicitly skip this model
            return nullptr;
        }
        UClass* LoadedClass = ModelOverride->LoadSynchronous();
        if (LoadedClass)
        {
            return LoadedClass;
        }
        // Key exists but failed to load — treat as skip
        return nullptr;
    }

    // Priority 5: LocationMode default
    TSoftClassPtr<ATwinActor> LocationDefault;
    switch (LocationMode)
    {
    case ETTcLocationModeType::Static:
        LocationDefault = Settings->DefaultStaticTwinClass;
        break;
    case ETTcLocationModeType::Dynamic:
        LocationDefault = Settings->DefaultDynamicTwinClass;
        break;
    case ETTcLocationModeType::None:
        LocationDefault = Settings->DefaultNoneTwinClass;
        // A None twin has no point location, but its geospatial properties (a road's
        // line string, an area polygon) still draw, as on the web map. The shapes hang
        // off the twin actor, so a None twin whose model declares a geospatial property
        // gets one even when None twins are skipped. The model is the test because the
        // twin's property rows are subscribed only once its actor exists.
        // The model's own properties and those it inherits via `extends` both count.
        if (LocationDefault.IsNull() && CoreConn && CoreConn->Db && CoreConn->Db->DtdlProperty && !Dtmi.IsEmpty())
        {
            TArray<FString> Dtmis = UDtdlHelperFunctionLibrary::GetModelAncestors(Dtmi, ConnectionName);
            Dtmis.AddUnique(Dtmi);
            if (Dtmis.ContainsByPredicate([CoreConn](const FString& ModelDtmi)
                {
                    return CoreConn->Db->DtdlProperty->ParentDtmi->Filter(ModelDtmi).ContainsByPredicate(
                        [](const FTTcDtdlPropertyType& P) { return P.Schema.IsGeospatial(); });
                }))
            {
                LocationDefault = Settings->DefaultStaticTwinClass;
            }
        }
        break;
    }

    if (!LocationDefault.IsNull())
    {
        UClass* LoadedClass = LocationDefault.LoadSynchronous();
        if (LoadedClass)
        {
            return LoadedClass;
        }
    }

    // No class resolved — skip this twin
    return nullptr;
}

bool UTurboTwinSubsystem::SpawnTwinsFromSTDB(UObject* WorldContextObject, const FString& ConnectionName)
{
    // Use provided context if available, otherwise fall back to editor/game world detection
    UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : UGenericUtilityFunctions::GetEditorOrGameWorld(this);
    if (!World)
    {
        UE_LOG(LogTemp, Error, TEXT("UTurboTwinSubsystem::SpawnTwinsFromSTDB - Failed to get World!"));
        return false;
    }

    USTDBConnectionManager* StdbManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
    if (!StdbManager)
    {
        UE_LOG(LogTemp, Error, TEXT("UTurboTwinSubsystem::SpawnTwinsFromSTDB - Failed to get STDBConnectionManager!"));
        return false;
    }

    // Get the connection and database cache
    UTTcDbConnection* Conn = StdbManager->GetCoreConnection(ConnectionName);
    if (!Conn || !Conn->Db || !Conn->Db->DigitalTwin)
    {
        UE_LOG(LogTemp, Error, TEXT("UTurboTwinSubsystem::SpawnTwinsFromSTDB - Invalid connection or missing DigitalTwin table!"));
        return false;
    }

    // Warm the GeoReferencingSystem cache once for the whole drain (side effect only)
    GetCachedGeoRefSystem(World);

    // NOTE: deliberately no TwinActorMap.Empty() here. Since SetTwinId owns
    // registration, emptying the map would unregister LIVE actors (blinding the
    // cluster manager) without destroying them, and the dequeue-time guard below
    // relies on the map to skip twins that already have an actor. Stale entries
    // self-clean: EndPlay and the delete handlers unregister, and a respawn
    // overwrites its own key.

    // Re-entrancy: a new bulk call drops and rebuilds the queue. Survivors are
    // skipped at dequeue time by the TwinActorMap guard, never re-spawned.
    ResetSpawnQueue();
    PendingSpawnConnectionName = ConnectionName;

    const int32 TwinCount = Conn->Db->DigitalTwin->Count();
    PendingSpawnQueue.Reserve(TwinCount);
    for (const FTTcDigitalTwinType& TwinRow : Conn->Db->DigitalTwin->Iter())
    {
        EnqueueTwinSpawn(TwinRow.TwinId, ConnectionName);
    }

    UE_LOG(LogTemp, Log, TEXT("UTurboTwinSubsystem::SpawnTwinsFromSTDB - Queued %d twins for time-sliced spawning"), TwinCount);
    return true;
}

void UTurboTwinSubsystem::EnqueueTwinSpawn(const FString& TwinId, const FString& ConnectionName)
{
    // Level first: the world TickSpawnQueue would spawn into is about to be torn down by
    // the startup-map travel. The level re-queues every cached twin (HandleStartupMapLoaded
    // or ATurboTwinGameMode::BeginPlay), a skipped travel does too (AbandonStartupMapTravel).
    const UWorld* World = CachedWorldContext.IsValid()
        ? CachedWorldContext->GetWorld()
        : UGenericUtilityFunctions::GetEditorOrGameWorld(this);
    if (IsStartupMapTravelPending(World))
    {
        if (!bStartupMapSpawnHoldLogged)
        {
            bStartupMapSpawnHoldLogged = true;
            UE_LOG(LogTemp, Verbose, TEXT("UTurboTwinSubsystem::EnqueueTwinSpawn - Startup map '%s' pending, holding twin spawns"),
                *PendingStartupMapPackage);
        }
        return;
    }

    PendingSpawnQueue.Add(TwinId);
    PendingSpawnConnectionName = ConnectionName;

    if (!SpawnTickerHandle.IsValid())
    {
        SpawnDrainSpawnedCount = 0;
        SpawnDrainSkippedCount = 0;
        SpawnTickerHandle = FTSTicker::GetCoreTicker().AddTicker(
            FTickerDelegate::CreateUObject(this, &UTurboTwinSubsystem::TickSpawnQueue));
    }
}

bool UTurboTwinSubsystem::TickSpawnQueue(float /*DeltaTime*/)
{
    // World gone (travel/teardown mid-drain): drop the queue. The game mode's
    // BeginPlay in the next world calls SpawnTwinsFromSTDB again and rebuilds it.
    UWorld* World = CachedWorldContext.IsValid()
        ? CachedWorldContext->GetWorld()
        : UGenericUtilityFunctions::GetEditorOrGameWorld(this);
    if (!World)
    {
        UE_LOG(LogTemp, Warning, TEXT("UTurboTwinSubsystem::TickSpawnQueue - World gone, dropping %d queued twins"),
            PendingSpawnQueue.Num() - PendingSpawnCursor);
        PendingSpawnQueue.Reset();
        PendingSpawnCursor = 0;
        SpawnTickerHandle.Reset();
        return false;
    }

    const double BudgetSeconds = FMath::Clamp(
        GetDefault<UTurboTwinSettings>()->TwinSpawnTimeBudgetMs, 0.5f, 20.0f) / 1000.0;
    const double StartTime = FPlatformTime::Seconds();

    int32 SpawnedThisTick = 0;
    while (PendingSpawnCursor < PendingSpawnQueue.Num()
        && (FPlatformTime::Seconds() - StartTime) < BudgetSeconds)
    {
        if (SpawnTwinFromCacheRow(PendingSpawnQueue[PendingSpawnCursor], PendingSpawnConnectionName))
        {
            SpawnedThisTick++;
        }
        else
        {
            SpawnDrainSkippedCount++;
        }
        PendingSpawnCursor++;
    }
    SpawnDrainSpawnedCount += SpawnedThisTick;

    // One dirty mark per batch is enough; the cluster manager recomputes on its own timer.
    if (ClusterManager && SpawnedThisTick > 0)
    {
        ClusterManager->MarkDirty();
    }

    if (PendingSpawnCursor < PendingSpawnQueue.Num())
    {
        return true; // Budget spent, continue next frame.
    }

    UE_LOG(LogTemp, Log, TEXT("UTurboTwinSubsystem::TickSpawnQueue - Spawn queue drained: %d spawned, %d skipped (registry size: %d)"),
        SpawnDrainSpawnedCount, SpawnDrainSkippedCount, TwinActorMap.Num());
    PendingSpawnQueue.Reset();
    PendingSpawnCursor = 0;
    SpawnTickerHandle.Reset();
    OnAllTwinsSpawned.Broadcast();
    return false;
}

bool UTurboTwinSubsystem::SpawnTwinFromCacheRow(const FString& TwinId, const FString& ConnectionName)
{
    // Dequeue-time guard 1: an actor already exists (a realtime insert or a prior
    // drain won the race, or this is a reconnect/world-travel survivor).
    if (TwinActorMap.Contains(TwinId) && TwinActorMap[TwinId].IsValid())
    {
        UE_LOG(LogTemp, Verbose, TEXT("UTurboTwinSubsystem::SpawnTwinFromCacheRow - Twin '%s' already has an actor, skipping"), *TwinId);
        return false;
    }

    USTDBConnectionManager* StdbManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
    UTTcDbConnection* Conn = StdbManager ? StdbManager->GetCoreConnection(ConnectionName) : nullptr;
    if (!Conn || !Conn->Db || !Conn->Db->DigitalTwin)
    {
        return false;
    }

    // Dequeue-time guard 2: the row vanished from the cache while queued (deleted mid-load).
    const FTTcDigitalTwinType TwinRow = Conn->Db->DigitalTwin->TwinId->Find(TwinId);
    if (TwinRow.TwinId.IsEmpty())
    {
        UE_LOG(LogTemp, Verbose, TEXT("UTurboTwinSubsystem::SpawnTwinFromCacheRow - Twin '%s' no longer in cache, skipping"), *TwinId);
        return false;
    }

    UWorld* World = CachedWorldContext.IsValid()
        ? CachedWorldContext->GetWorld()
        : UGenericUtilityFunctions::GetEditorOrGameWorld(this);
    if (!World)
    {
        return false;
    }

    // Get location mode and stream name from metadata
    ETTcLocationModeType LocationMode = ETTcLocationModeType::None;
    FString DynamicLocationStreamName;
    if (Conn->Db->TurbotwinMetadata)
    {
        FTTcTurboTwinMetadataType Metadata = Conn->Db->TurbotwinMetadata->TwinId->Find(TwinId);
        FTTcTurboTwinMetadataType Default;
        if (!(Metadata == Default))
        {
            LocationMode = Metadata.LocationMode;
            DynamicLocationStreamName = Metadata.StreamName.bHasValue ? Metadata.StreamName.Value : TEXT("");
        }
    }

    // Resolve class based on TwinId, DTMI, and LocationMode
    TSubclassOf<ATwinActor> TwinClassToSpawn = ResolveTwinActorClass(TwinId, TwinRow.Dtmi, LocationMode, ConnectionName);
    if (!TwinClassToSpawn)
    {
        UE_LOG(LogTemp, Verbose, TEXT("UTurboTwinSubsystem::SpawnTwinFromCacheRow - Skipping twin '%s' (no class resolved)"), *TwinId);
        UnspawnableTwinIds.Add(TwinId);
        return false;
    }
    UnspawnableTwinIds.Remove(TwinId); // a class may resolve on a later respawn

    // Get twin metadata for geo-location BEFORE spawning to avoid spawn-at-origin-then-jump
    FVector GeoLoc = USTDBFunctionLibrary::GetTwinMetadataLocation(TwinId, ConnectionName);

    // Deferred geo-referencing: the first placed Static twin triggers it, and the origin is the
    // mean of every placed Static twin cached at that moment (the Bevy viewer's rule), not this
    // twin's own position. The subscription's initial rows land together, so the mean covers
    // the whole project; it is latched like Bevy's and later twins do not move it.
    double MeanLat = 0.0, MeanLon = 0.0, MeanAlt = 0.0;
    if (bDeferGeoRefToFirstTwin && !bGeoReferencingConfigured
        && LocationMode == ETTcLocationModeType::Static && (GeoLoc.X != 0.0 || GeoLoc.Y != 0.0)
        && USTDBFunctionLibrary::GetStaticTwinMeanGeoLocation(MeanLat, MeanLon, MeanAlt, ConnectionName))
    {
        UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem: Twin '%s' placed, geo-referencing at the static twin mean (%f, %f, %f)"),
            *TwinId, MeanLat, MeanLon, MeanAlt);

        if (UCoordinateConversionLibrary::SetupAllGeoReferencingOrigins(World, MeanLat, MeanLon, MeanAlt))
        {
            bDeferGeoRefToFirstTwin = false;
            FinalizeGeoReferencing(CachedWorldContext.Get(), ConnectionName, /*bReTeleport=*/ true);
        }
    }

    // Convert geo-coordinates to Unreal world location using WorldContext-based API
    FGeographicCoordinates GeoCoordinates;
    GeoCoordinates.Longitude = GeoLoc.Y;
    GeoCoordinates.Latitude = GeoLoc.X;
    GeoCoordinates.Altitude = GeoLoc.Z;
    FVector SpawnLocation = UCoordinateConversionLibrary::GeoToUnreal(this, GeoCoordinates);

    // Get orientation for static twins (heading is geographic: clockwise from north)
    FRotator RawOrientation = USTDBFunctionLibrary::GetTwinMetadataOrientation(TwinId, ConnectionName);
    FRotator SpawnRotation = UCoordinateConversionLibrary::GeoOrientationToUnreal(
        this, GeoCoordinates, RawOrientation.Yaw, RawOrientation.Pitch, RawOrientation.Roll);

    // Spawn the actor at the correct location and orientation directly
    FTransform SpawnTransform(SpawnRotation, SpawnLocation);
    ATwinActor* DeferredActor = World->SpawnActorDeferred<ATwinActor>(TwinClassToSpawn, SpawnTransform);
    if (!DeferredActor)
    {
        return false;
    }

    DeferredActor->SetTwinId(TwinId);
    DeferredActor->Tags.Add(*TwinId);
#if WITH_EDITOR
    DeferredActor->SetActorLabel(TwinId);
#endif
    DeferredActor->SetConnectionName(ConnectionName);
    DeferredActor->FinishSpawning(SpawnTransform);

    // Notify listeners (e.g. AssetManifestSubsystem) that a twin actor is ready
    OnTwinActorSpawned.Broadcast(DeferredActor, TwinId);

    // For dynamic twins, hide until first transform update.
    // TwinActor::OnMetadataInserted handles RegisterDynamicTwin — do NOT register
    // here to avoid a double-subscribe race that can swallow the initial transform.
    if (LocationMode == ETTcLocationModeType::Dynamic)
    {
        DeferredActor->SetActorHiddenInGame(true);
        UE_LOG(LogTemp, Verbose, TEXT("UTurboTwinSubsystem::SpawnTwinFromCacheRow - Dynamic twin '%s' hidden until first transform (stream '%s')"),
            *TwinId, *DynamicLocationStreamName);
    }

    UE_LOG(LogTemp, Verbose, TEXT("UTurboTwinSubsystem::SpawnTwinFromCacheRow - Spawned twin '%s' (LocationMode=%d) at (%f, %f, %f)"),
        *TwinId, static_cast<int32>(LocationMode), SpawnLocation.X, SpawnLocation.Y, SpawnLocation.Z);
    return true;
}

void UTurboTwinSubsystem::ResetSpawnQueue()
{
    PendingSpawnQueue.Reset();
    PendingSpawnCursor = 0;
    UnspawnableTwinIds.Reset();
    if (SpawnTickerHandle.IsValid())
    {
        FTSTicker::GetCoreTicker().RemoveTicker(SpawnTickerHandle);
        SpawnTickerHandle.Reset();
    }
}

bool UTurboTwinSubsystem::SetupGeoReferencing(UObject* WorldContextObject, const FString& ConnectionName)
{
    // Use provided context if available, otherwise fall back to editor/game world detection
    UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : UGenericUtilityFunctions::GetEditorOrGameWorld(this);
    if (!World)
    {
        UE_LOG(LogTemp, Error, TEXT("UTurboTwinSubsystem::SetupGeoReferencing - Failed to get World!"));
        return false;
    }

    // Get project geo-location from Spacetime cache
    double Latitude = 0.0;
    double Longitude = 0.0;
    double Altitude = 0.0;
    if(!USTDBFunctionLibrary::GetProjectGeoLocation(Latitude, Longitude, Altitude, ConnectionName))
    {
        UE_LOG(LogTemp, Log, TEXT("UTurboTwinSubsystem::SetupGeoReferencing - Not able to get project geo location"));
        return false;
    }

    UE_LOG(LogTemp, Log, TEXT("UTurboTwinSubsystem::SetupGeoReferencing - Project location: Lat=%f, Long=%f, Alt=%f"),
        Latitude, Longitude, Altitude);

    // Use GeoreferencingHelper to setup both GeoReferencingSystem and Cesium (if available)
    bool bSuccess = UCoordinateConversionLibrary::SetupAllGeoReferencingOrigins(World, Latitude, Longitude, Altitude);

    if (bSuccess)
    {
        UE_LOG(LogTemp, Log, TEXT("UTurboTwinSubsystem::SetupGeoReferencing - Geo-referencing configured successfully"));
    }

    return bSuccess;
}

bool UTurboTwinSubsystem::ShouldDeferGeoRefToFirstTwin(const FString& ConnectionName)
{
    USTDBConnectionManager* ConnMgr = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
    if (!ConnMgr)
    {
        return true; // Default to fallback if we can't check
    }

    UTTcDbConnection* Conn = ConnMgr->GetCoreConnection(ConnectionName);
    if (!Conn || !Conn->Db || !Conn->Db->ProjectConfig)
    {
        return true; // Default to fallback if ProjectConfig table is missing
    }

    FTTcProjectConfigType Config = Conn->Db->ProjectConfig->ConfigId->Find(0);
    return Config.UseFirstTwinFallback;
}

void UTurboTwinSubsystem::HandleDeferredGeoRefMetadataInserted(const FTTcTurboTwinMetadataType& NewRow)
{
    TryResolveDeferredReferenceGeoRef(NewRow.TwinId);
}

void UTurboTwinSubsystem::HandleDeferredGeoRefMetadataUpdated(const FTTcTurboTwinMetadataType& OldRow, const FTTcTurboTwinMetadataType& NewRow)
{
    TryResolveDeferredReferenceGeoRef(NewRow.TwinId);
}

void UTurboTwinSubsystem::TryResolveDeferredReferenceGeoRef(const FString& TwinId)
{
    if (DeferredReferenceTwinId.IsEmpty() || bGeoReferencingConfigured)
    {
        return;
    }
    if (TwinId != DeferredReferenceTwinId)
    {
        return;
    }

    const FString ConnectionName = GetCurrentConnectionName();
    UObject* WorldContext = CachedWorldContext.IsValid() ? CachedWorldContext.Get() : nullptr;

    // SetupGeoReferencing re-runs GetProjectGeoLocation, which now resolves the referenced
    // twin's Static metadata. If the metadata is Static but coords are still zero, this
    // returns false and we stay deferred (a later metadata update may resolve it).
    if (SetupGeoReferencing(WorldContext, ConnectionName))
    {
        UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem: Resolved deferred geo-ref from referenced twin '%s'"), *TwinId);
        FinalizeGeoReferencing(WorldContext, ConnectionName, /*bReTeleport=*/ true);
        ClearReferencedTwinGeoRefDeferral();
    }
}

void UTurboTwinSubsystem::SetupProjectGeoReferencing(UObject* WorldContext, const FString& ConnectionName)
{
    const UTurboTwinSettings* Settings = UTurboTwinSettings::Get();
    if (!Settings || !Settings->bAutoSetupGeoReferencingOnSessionReady)
    {
        return;
    }

    // Follow live edits of the project location (webclient Project Location tab). Without
    // this the location is read once per session and an edit only lands after a reconnect.
    // AddUnique: this runs again on every PIE play and startup-map load on the same connection.
    if (UTTcDbConnection* Conn = FSTDBHelperUtilities::GetCoreConnection(ConnectionName); Conn && Conn->Db && Conn->Db->ProjectConfig)
    {
        Conn->Db->ProjectConfig->OnInsert.AddUniqueDynamic(this, &UTurboTwinSubsystem::HandleProjectConfigInserted);
        Conn->Db->ProjectConfig->OnUpdate.AddUniqueDynamic(this, &UTurboTwinSubsystem::HandleProjectConfigUpdated);
    }

    if (SetupGeoReferencing(WorldContext, ConnectionName))
    {
        // The caller applies the start pose itself, so no re-teleport here.
        FinalizeGeoReferencing(WorldContext, ConnectionName, /*bReTeleport=*/ false);
    }
    else if (FString RefTwinId; USTDBFunctionLibrary::GetProjectLocationReferenceTwinId(RefTwinId, ConnectionName))
    {
        // TwinReference mode but the referenced twin's metadata hasn't synced yet.
        // Defer to that specific twin (NOT the first arbitrary twin) and retry when its metadata arrives.
        DeferredReferenceTwinId = RefTwinId;

        USTDBSubscriptionManager* GeoSubMgr = GEngine->GetEngineSubsystem<USTDBSubscriptionManager>();
        if (GeoSubMgr && !MetadataInsertedHandle.IsValid())
        {
            MetadataInsertedHandle = GeoSubMgr->OnTwinMetadataInsertedNative.AddUObject(
                this, &UTurboTwinSubsystem::HandleDeferredGeoRefMetadataInserted);
            MetadataUpdatedHandle = GeoSubMgr->OnTwinMetadataUpdatedNative.AddUObject(
                this, &UTurboTwinSubsystem::HandleDeferredGeoRefMetadataUpdated);
        }

        UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem: Deferring geo-ref setup to referenced twin '%s' until its metadata arrives"), *RefTwinId);
    }
    else if (ShouldDeferGeoRefToFirstTwin(ConnectionName))
    {
        bDeferGeoRefToFirstTwin = true;
        UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem: Deferring geo-ref setup to first twin with geo-location"));
    }
    else
    {
        UE_LOG(LogTemp, Warning, TEXT("TurboTwinSubsystem: No geo-referencing configured and first-twin fallback disabled"));
    }
}

void UTurboTwinSubsystem::HandleProjectConfigInserted(const FTTcEventContext& /*Context*/, const FTTcProjectConfigType& /*NewRow*/)
{
    // A project that had no config row gets its first location. Only matters while no
    // origin is set yet: a configured session that sees an insert is a resubscribe replay.
    if (!bGeoReferencingConfigured)
    {
        ReapplyProjectGeoReferencing();
    }
}

void UTurboTwinSubsystem::HandleProjectConfigUpdated(const FTTcEventContext& /*Context*/, const FTTcProjectConfigType& OldRow, const FTTcProjectConfigType& NewRow)
{
    // The same row also carries the startup map, start view and fallback toggle.
    if (OldRow.ProjectLocation == NewRow.ProjectLocation && OldRow.UseFirstTwinFallback == NewRow.UseFirstTwinFallback)
    {
        return;
    }
    ReapplyProjectGeoReferencing();
}

void UTurboTwinSubsystem::ReapplyProjectGeoReferencing()
{
    UObject* WorldContext = CachedWorldContext.IsValid() ? CachedWorldContext.Get() : nullptr;
    const FString ConnectionName = GetCurrentConnectionName();
    UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem: Project location changed, re-running geo-referencing for '%s'"), *ConnectionName);

    bGeoReferencingConfigured = false;
    bDeferGeoRefToFirstTwin = false;
    ClearReferencedTwinGeoRefDeferral();

    SetupProjectGeoReferencing(WorldContext, ConnectionName);
    if (bGeoReferencingConfigured)
    {
        // Resolved right away (SetupProjectGeoReferencing leaves the player where it is,
        // since its session-start caller places the player itself). A deferred origin
        // re-teleports when it resolves.
        ApplyProjectStartPose(WorldContext);
    }
}

void UTurboTwinSubsystem::FinalizeGeoReferencing(UObject* WorldContext, const FString& ConnectionName, bool bReTeleport)
{
    bGeoReferencingConfigured = true;

    // Geo-referencing origin changed - reposition all twins spawned before it was configured.
    RepositionAllTwins(WorldContext, ConnectionName);

    // Re-apply: deferred paths placed the player before the origin was known, so they
    // are sitting at the default (0,0) origin. Move them to the now-correct origin.
    if (bReTeleport)
    {
        ApplyProjectStartPose(WorldContext);
    }
}

void UTurboTwinSubsystem::ApplyProjectStartPose(UObject* WorldContextObject)
{
    // Not while a startup-map travel is pending: the bootstrap map has no geo-reference
    // to move, so the camera would land in empty space and the menu would sit on black.
    // HandleStartupMapLoaded applies the pose in the level, AbandonStartupMapTravel in a
    // bootstrap world that stays.
    if (IsStartupMapTravelPending(WorldContextObject ? WorldContextObject->GetWorld() : nullptr))
    {
        return;
    }

    const UTurboTwinSettings* Settings = UTurboTwinSettings::Get();

    // The project's start view wins over the origin teleport, whatever the auto-teleport
    // setting says. Only once the origin is final: GeoToUnreal is wrong before, and a
    // deferred origin calls this again from FinalizeGeoReferencing. With the automatic
    // setup off, the level's own geo-reference is all there is, so it counts as final.
    const bool bGeoFinal = bGeoReferencingConfigured || (Settings && !Settings->bAutoSetupGeoReferencingOnSessionReady);
    FTTcSavedViewType StartView;
    if (bGeoFinal && UTurboTwinSavedViewsSubsystem::FindStartView(StartView))
    {
        UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : UGenericUtilityFunctions::GetEditorOrGameWorld(this);
        if (UTurboTwinSavedViewsSubsystem::TeleportToView(World, StartView))
        {
            return;
        }
    }

    if (Settings && Settings->bEffectiveAutoTeleportPlayerToProjectOrigin)
    {
        TeleportPlayerToProjectOrigin(WorldContextObject);
    }
}

void UTurboTwinSubsystem::ClearReferencedTwinGeoRefDeferral()
{
    DeferredReferenceTwinId.Reset();

    // Remove() is a safe no-op on an invalid/default handle, so no IsValid() guard is needed.
    USTDBSubscriptionManager* SubMgr = GEngine->GetEngineSubsystem<USTDBSubscriptionManager>();
    if (SubMgr)
    {
        SubMgr->OnTwinMetadataInsertedNative.Remove(MetadataInsertedHandle);
        SubMgr->OnTwinMetadataUpdatedNative.Remove(MetadataUpdatedHandle);
    }
    MetadataInsertedHandle.Reset();
    MetadataUpdatedHandle.Reset();
}

void UTurboTwinSubsystem::RepositionAllTwins(UObject* WorldContextObject, const FString& ConnectionName)
{
    UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : UGenericUtilityFunctions::GetEditorOrGameWorld(this);
    if (!World)
    {
        UE_LOG(LogTemp, Warning, TEXT("UTurboTwinSubsystem::RepositionAllTwins - Failed to get World!"));
        return;
    }

    // Clear cached GeoRefSystem to get the newly configured one
    CachedGeoRefSystem.Reset();
    AGeoReferencingSystem* GeoRefSystem = GetCachedGeoRefSystem(World);
    if (!GeoRefSystem)
    {
        UE_LOG(LogTemp, Warning, TEXT("UTurboTwinSubsystem::RepositionAllTwins - No GeoReferencingSystem found"));
        return;
    }

    int32 RepositionedCount = 0;

    // Iterate through all TwinActors in our cache map and reposition them
    for (auto& Pair : TwinActorMap)
    {
        if (!Pair.Value.IsValid())
        {
            continue;
        }

        ATwinActor* TwinActor = Pair.Value.Get();
        const FString& TwinId = Pair.Key;

        // Get the twin's geo-location from metadata
        FVector GeoLoc = USTDBFunctionLibrary::GetTwinMetadataLocation(TwinId, ConnectionName);

        // Convert geo-coordinates to Unreal world location using WorldContext-based API
        FGeographicCoordinates GeoCoordinates;
        GeoCoordinates.Longitude = GeoLoc.Y;
        GeoCoordinates.Latitude = GeoLoc.X;
        GeoCoordinates.Altitude = GeoLoc.Z;

        FVector NewLocation = UCoordinateConversionLibrary::GeoToUnreal(TwinActor, GeoCoordinates);
        TwinActor->SetActorLocation(NewLocation);

        // Apply static orientation from metadata (heading is geographic: clockwise from north)
        FRotator RawOrientation = USTDBFunctionLibrary::GetTwinMetadataOrientation(TwinId, ConnectionName);
        TwinActor->SetActorRotation(UCoordinateConversionLibrary::GeoOrientationToUnreal(
            TwinActor, GeoCoordinates, RawOrientation.Yaw, RawOrientation.Pitch, RawOrientation.Roll));

        RepositionedCount++;
    }

    UE_LOG(LogTemp, Log, TEXT("UTurboTwinSubsystem::RepositionAllTwins - Repositioned %d twins after geo-referencing update"), RepositionedCount);
}

bool UTurboTwinSubsystem::TeleportPlayerToProjectOrigin(UObject* WorldContextObject)
{
    // Use provided context if available, otherwise fall back to editor/game world detection
    UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : UGenericUtilityFunctions::GetEditorOrGameWorld(this);
    if (!World)
    {
        UE_LOG(LogTemp, Error, TEXT("UTurboTwinSubsystem::TeleportPlayerToProjectOrigin - Failed to get World!"));
        return false;
    }

    // Get the player pawn
    APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(World, 0);
    if (!PlayerPawn)
    {
        UE_LOG(LogTemp, Warning, TEXT("UTurboTwinSubsystem::TeleportPlayerToProjectOrigin - No player pawn found"));
        return false;
    }

    // Start at project origin (0,0,0) in geo-referenced space, then apply configured offsets
    const UTurboTwinSettings* Settings = UTurboTwinSettings::Get();
    FVector TargetLocation = Settings ? Settings->PlayerSpawnOffset : FVector::ZeroVector;

    // Apply random XY offset within configured radius so multiplayer players don't overlap
    if (Settings && Settings->PlayerSpawnRandomRadius > 0.0f)
    {
        const float Angle = FMath::FRandRange(0.0f, 2.0f * PI);
        const float Radius = FMath::FRandRange(0.0f, Settings->PlayerSpawnRandomRadius);
        TargetLocation.X += Radius * FMath::Cos(Angle);
        TargetLocation.Y += Radius * FMath::Sin(Angle);
    }

    FRotator TargetRotation = PlayerPawn->GetActorRotation(); // Keep current rotation

    bool bSuccess = PlayerPawn->TeleportTo(TargetLocation, TargetRotation);

    if (bSuccess)
    {
        UE_LOG(LogTemp, Log, TEXT("UTurboTwinSubsystem::TeleportPlayerToProjectOrigin - Player teleported to (%f, %f, %f)"), TargetLocation.X, TargetLocation.Y, TargetLocation.Z);
    }
    else
    {
        UE_LOG(LogTemp, Warning, TEXT("UTurboTwinSubsystem::TeleportPlayerToProjectOrigin - Failed to teleport player"));
    }

    return bSuccess;
}

void UTurboTwinSubsystem::ClearTwins(UObject* WorldContextObject)
{
    // Use provided context if available, otherwise fall back to editor/game world detection
    UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : UGenericUtilityFunctions::GetEditorOrGameWorld(this);
    if (!World)
    {
        UE_LOG(LogTemp, Warning, TEXT("UTurboTwinSubsystem::ClearTwins - Failed to get World!"));
        return;
    }

    TArray<AActor*> ActorsToDestroy;
    UGameplayStatics::GetAllActorsOfClass(World, ATwinActor::StaticClass(), ActorsToDestroy);

    for (AActor* Actor : ActorsToDestroy)
    {
        if (Actor && !Actor->IsPendingKillPending())
        {
            Actor->Destroy();
        }
    }

    UE_LOG(LogTemp, Log, TEXT("UTurboTwinSubsystem::ClearTwins - Cleared %d twin actors"), ActorsToDestroy.Num());

    // Clear the spawn caches since we just destroyed all twins
    ClearTwinSpawnCaches();
}

//~ Begin Twin Spawn Caching

AGeoReferencingSystem* UTurboTwinSubsystem::GetCachedGeoRefSystem(UWorld* World)
{
#if GEOREF_AVAILABLE
    // Return cached if still valid
    if (CachedGeoRefSystem.IsValid())
    {
        return Cast<AGeoReferencingSystem>(CachedGeoRefSystem.Get());
    }

    // Look up and cache
    if (World)
    {
        AActor* GeoActorRef = UGameplayStatics::GetActorOfClass(World, AGeoReferencingSystem::StaticClass());
        CachedGeoRefSystem = Cast<AGeoReferencingSystem>(GeoActorRef);
        CachedSpawnWorld = World;
        return Cast<AGeoReferencingSystem>(CachedGeoRefSystem.Get());
    }
#endif
    return nullptr;
}

// The cluster manager's marker set mirrors TwinActorMap: every write to the map below is
// repeated on the manager (when one exists; a manager created later is seeded from the map
// in CreateClusterManagerIfMissing), so the twins it clusters are exactly the registry's.

void UTurboTwinSubsystem::RegisterTwinActor(const FString& TwinId, ATwinActor* Actor)
{
    if (Actor && !TwinId.IsEmpty())
    {
        if (ClusterManager)
        {
            // A different actor claiming the id drops out of the registry, so out of clustering too.
            if (const TWeakObjectPtr<ATwinActor>* Previous = TwinActorMap.Find(TwinId))
            {
                if (Previous->Get() != Actor)
                {
                    ClusterManager->UnregisterMarker(Previous->Get());
                }
            }
            ClusterManager->RegisterMarker(Actor);
        }
        TwinActorMap.Add(TwinId, Actor);
    }
}

void UTurboTwinSubsystem::UnregisterTwinActor(const FString& TwinId)
{
    if (ClusterManager)
    {
        if (const TWeakObjectPtr<ATwinActor>* Registered = TwinActorMap.Find(TwinId))
        {
            ClusterManager->UnregisterMarker(Registered->Get());
        }
    }
    TwinActorMap.Remove(TwinId);
}

void UTurboTwinSubsystem::UnregisterTwinActorIfCurrent(const FString& TwinId, const ATwinActor* Actor)
{
    const TWeakObjectPtr<ATwinActor>* Registered = TwinActorMap.Find(TwinId);
    if (Registered && Registered->Get() == Actor)
    {
        if (ClusterManager)
        {
            ClusterManager->UnregisterMarker(Registered->Get());
        }
        TwinActorMap.Remove(TwinId);
    }
}

void UTurboTwinSubsystem::CreateClusterManagerIfMissing()
{
    if (ClusterManager)
    {
        return;
    }
    ClusterManager = NewObject<UTwinIconClusterManager>(this);
    for (const TPair<FString, TWeakObjectPtr<ATwinActor>>& Pair : TwinActorMap)
    {
        ClusterManager->RegisterMarker(Pair.Value.Get());
    }
}

UTwinIconClusterManager* UTurboTwinSubsystem::EnsureClusterManager()
{
    CreateClusterManagerIfMissing();
    if (!ClusterManager->IsInitialized())
    {
        ClusterManager->Initialize(this);
    }
    return ClusterManager;
}

void UTurboTwinSubsystem::ClearTwinSpawnCaches()
{
    ResetSpawnQueue();
    if (ClusterManager)
    {
        for (const TPair<FString, TWeakObjectPtr<ATwinActor>>& Pair : TwinActorMap)
        {
            ClusterManager->UnregisterMarker(Pair.Value.Get());
        }
    }
    TwinActorMap.Empty();
    CachedGeoRefSystem.Reset();
    CachedSpawnWorld.Reset();
    UE_LOG(LogTemp, Verbose, TEXT("UTurboTwinSubsystem::ClearTwinSpawnCaches - Caches cleared"));
}

//~ End Twin Spawn Caching

//~ End Spacetime Twin Spawning

//~ Begin Real-time Twin Spawning

void UTurboTwinSubsystem::HandleRealtimeTwinInsert(const FTTcDigitalTwinType& NewTwin)
{
	const UTurboTwinSettings* Settings = UTurboTwinSettings::Get();
	if (!Settings || !Settings->bAutoSpawnTwinsOnSessionReady)
	{
		return;
	}

	// Get world context
	UWorld* World = CachedWorldContext.IsValid()
		? CachedWorldContext->GetWorld()
		: UGenericUtilityFunctions::GetEditorOrGameWorld(this);
	if (!World)
	{
		UE_LOG(LogTemp, Warning, TEXT("TurboTwinSubsystem::HandleRealtimeTwinInsert - No world available for spawning"));
		return;
	}

	// Never spawn into the editor world (see HandleSTDBTwinAdded).
	if (!World->IsGameWorld())
	{
		return;
	}

	// Get connection name
	FString ConnectionName = GetCurrentConnectionName();
	if (ConnectionName.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("TurboTwinSubsystem::HandleRealtimeTwinInsert - No active connection"));
		return;
	}

	// Time-sliced: the initial sync delivers every row through this callback in one
	// burst, so spawning inline here is the 10k one-frame hang. Enqueue instead; the
	// dequeue-time guards handle already-spawned and since-deleted twins.
	EnqueueTwinSpawn(NewTwin.TwinId, ConnectionName);
}

void UTurboTwinSubsystem::HandleRealtimeTwinDelete(const FTTcDigitalTwinType& DeletedTwin)
{
	// Use cache map first (O(1)), fallback to scene search
	ATwinActor* ExistingActor = nullptr;
	if (TwinActorMap.Contains(DeletedTwin.TwinId) && TwinActorMap[DeletedTwin.TwinId].IsValid())
	{
		ExistingActor = TwinActorMap[DeletedTwin.TwinId].Get();
	}
	else if (!GetTwinActorInSceneById(DeletedTwin.TwinId, ExistingActor) || !ExistingActor)
	{
		return;
	}

	UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem::HandleRealtimeTwinDelete - Destroying Twin ID: %s"), *DeletedTwin.TwinId);

	// Unregister from cache before destroying
	UnregisterTwinActor(DeletedTwin.TwinId);

	if (ExistingActor && !ExistingActor->IsPendingKillPending())
	{
		ExistingActor->Destroy();
	}
}

void UTurboTwinSubsystem::HandleMetadataInsertedForSpawn(const FTTcTurboTwinMetadataType& NewRow)
{
	// Only twins a spawn attempt already skipped: during the initial sync the set is
	// empty or the twin is still queued, so this is a no-op there.
	if (UnspawnableTwinIds.Contains(NewRow.TwinId))
	{
		EnqueueTwinSpawn(NewRow.TwinId, GetCurrentConnectionName());
	}
}

void UTurboTwinSubsystem::HandleMetadataUpdatedForSpawn(const FTTcTurboTwinMetadataType& OldRow, const FTTcTurboTwinMetadataType& NewRow)
{
	if (OldRow.LocationMode != NewRow.LocationMode)
	{
		HandleMetadataInsertedForSpawn(NewRow);
	}
}

//~ End Real-time Twin Spawning

//~ Begin Live Visual-Asset Re-linking

void UTurboTwinSubsystem::HandleTwinAssetBindingChanged(const FString& TwinId)
{
	if (TwinId.IsEmpty())
	{
		return;
	}
	DirtyVisualTwinIds.Add(TwinId);

	UWorld* World = UGenericUtilityFunctions::GetEditorOrGameWorld(GetWorld());
	if (World && !World->GetTimerManager().IsTimerActive(DirtyVisualTimerHandle))
	{
		DirtyVisualTimerHandle = World->GetTimerManager().SetTimerForNextTick(
			this, &UTurboTwinSubsystem::FlushDirtyVisuals);
	}
}

void UTurboTwinSubsystem::HandleModelAssetBindingChanged(const FString& Dtmi)
{
	if (Dtmi.IsEmpty())
	{
		return;
	}
	DirtyVisualDtmis.Add(Dtmi);

	UWorld* World = UGenericUtilityFunctions::GetEditorOrGameWorld(GetWorld());
	if (World && !World->GetTimerManager().IsTimerActive(DirtyVisualTimerHandle))
	{
		DirtyVisualTimerHandle = World->GetTimerManager().SetTimerForNextTick(
			this, &UTurboTwinSubsystem::FlushDirtyVisuals);
	}
}

void UTurboTwinSubsystem::FlushDirtyVisuals()
{
	DirtyVisualTimerHandle.Invalidate();

	if (DirtyVisualTwinIds.Num() == 0 && DirtyVisualDtmis.Num() == 0)
	{
		return;
	}

	const TSet<FString> TwinIds = MoveTemp(DirtyVisualTwinIds);
	const TSet<FString> Dtmis = MoveTemp(DirtyVisualDtmis);
	DirtyVisualTwinIds.Reset();
	DirtyVisualDtmis.Reset();

	int32 Refreshed = 0;
	for (const TPair<FString, TWeakObjectPtr<ATwinActor>>& Pair : TwinActorMap)
	{
		ATwinActor* Actor = Pair.Value.Get();
		if (!IsValid(Actor))
		{
			continue;
		}

		bool bAffected = TwinIds.Contains(Actor->GetTwinId());
		if (!bAffected && Dtmis.Num() > 0)
		{
			// Model-level binding: only twins of that DTMI care. One indexed
			// digital_twin lookup per twin is far cheaper than asking every twin
			// to re-resolve its whole visual.
			if (UTTcDbConnection* CoreConn = FSTDBHelperUtilities::GetCoreConnection(Actor->GetConnectionName()))
			{
				if (CoreConn->Db && CoreConn->Db->DigitalTwin)
				{
					const FTTcDigitalTwinType Row = CoreConn->Db->DigitalTwin->TwinId->Find(Actor->GetTwinId());
					bAffected = !Row.Dtmi.IsEmpty() && Dtmis.Contains(Row.Dtmi);
				}
			}
		}
		if (!bAffected)
		{
			continue;
		}

		if (UTwinVisualModelComponent* Visual = Actor->FindComponentByClass<UTwinVisualModelComponent>())
		{
			// No-op unless the resolve actually moved, so a reconnect's re-insert
			// storm costs a resolve per affected twin and nothing else.
			Visual->RefreshVisualIfStale();
			++Refreshed;
		}
	}

	UE_LOG(LogTemp, Log,
		TEXT("TurboTwinSubsystem: asset-binding change swept %d twin(s) (%d twin ids, %d dtmis)"),
		Refreshed, TwinIds.Num(), Dtmis.Num());
}

void UTurboTwinSubsystem::HandleModelSetChanged(const FTTcDtdlInterfaceType& /*Model*/)
{
	UWorld* World = UGenericUtilityFunctions::GetEditorOrGameWorld(GetWorld());
	if (World && !World->GetTimerManager().IsTimerActive(ModelColorTimerHandle))
	{
		ModelColorTimerHandle = World->GetTimerManager().SetTimerForNextTick(
			this, &UTurboTwinSubsystem::FlushModelColors);
	}
}

void UTurboTwinSubsystem::FlushModelColors()
{
	ModelColorTimerHandle.Invalidate();

	for (const TPair<FString, TWeakObjectPtr<ATwinActor>>& Pair : TwinActorMap)
	{
		if (ATTwinActor* Actor = Cast<ATTwinActor>(Pair.Value.Get()))
		{
			if (UDefaultIconWidget* Icon = Actor->GetIconWidget())
			{
				Icon->RefreshModelColor();
			}
		}
	}
}

//~ End Live Visual-Asset Re-linking

FTTcDigitalTwinType UTurboTwinSubsystem::CreateEmptyTwin(const FString& ModelId, const FString& TwinId)
{
    // Create new twin struct and set required params
    // Note: Actual twin creation should use Spacetime reducer calls, not this local struct creation
    FTTcDigitalTwinType Twin;
    Twin.TwinId = TwinId;
    Twin.Dtmi = ModelId;

    return Twin;
}

void UTurboTwinSubsystem::SetNewTwinRequested(bool NewStatus)
{
    bNewTwinRequested = NewStatus;
}

bool UTurboTwinSubsystem::GetNewTwinRequested()
{
    return bNewTwinRequested;
}

//~ Begin Spacetime Twin Event Callbacks

void UTurboTwinSubsystem::HandleSTDBTwinAdded(const FTTcDigitalTwinType& NewTwin)
{
	// All twins are spawned via this callback - both initial (during subscription sync) and new ones
	UE_LOG(LogTemp, Verbose, TEXT("TurboTwinSubsystem::HandleSTDBTwinAdded - Spawning twin '%s' (DTMI: %s)"), *NewTwin.TwinId, *NewTwin.Dtmi);

	// Bootstrap menu "N synced": the sync delivers every row in one burst, so announce
	// it on the next tick (at most once per frame) with the count reached by then.
	++TwinsSyncedCount;
	if (!BootstrapBroadcastTickerHandle.IsValid())
	{
		BootstrapBroadcastTickerHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this, [this](float)
		{
			BootstrapBroadcastTickerHandle.Reset();
			OnBootstrapStatusChanged.Broadcast();
			return false;
		}));
	}

	// Get world context
	UWorld* World = CachedWorldContext.IsValid() ? CachedWorldContext->GetWorld() : UGenericUtilityFunctions::GetEditorOrGameWorld(this);
	if (!World)
	{
		UE_LOG(LogTemp, Error, TEXT("TurboTwinSubsystem::HandleSTDBTwinAdded - Failed to get World!"));
		return;
	}

	// Never spawn into the editor world: twin actors would land in the outliner and could
	// be saved into the level. Play startup re-spawns cached twins via
	// ATurboTwinGameMode::BeginPlay -> SpawnTwinsFromSTDB, so skipping here loses nothing.
	if (!World->IsGameWorld())
	{
		UE_LOG(LogTemp, Verbose, TEXT("TurboTwinSubsystem::HandleSTDBTwinAdded - Skipping twin '%s' (not a game world)"), *NewTwin.TwinId);
		return;
	}

	// Time-sliced: "all twins are spawned via this callback" includes the initial
	// subscription sync, which delivers every row in one burst. Spawning inline here
	// was the 10k one-frame hang. Enqueue instead; SpawnTwinFromCacheRow carries the
	// full former body (defer-georef, dynamic hide, OnTwinActorSpawned) and the
	// dequeue-time guards handle already-spawned and since-deleted twins.
	EnqueueTwinSpawn(NewTwin.TwinId, GetCurrentConnectionName());
}

void UTurboTwinSubsystem::HandleSTDBTwinUpdated(const FTTcDigitalTwinType& OldTwin, const FTTcDigitalTwinType& NewTwin)
{
	UE_LOG(LogTemp, Verbose, TEXT("TurboTwinSubsystem::HandleSTDBTwinUpdated - Twin '%s' updated"), *NewTwin.TwinId);

	// Find the existing TwinActor
	ATwinActor* TwinActor = nullptr;
	if (!GetTwinActorInSceneById(NewTwin.TwinId, TwinActor))
	{
		UE_LOG(LogTemp, Warning, TEXT("TurboTwinSubsystem::HandleSTDBTwinUpdated - Could not find TwinActor for '%s'"), *NewTwin.TwinId);
		return;
	}

	// Note: Position updates are handled by TwinActor via ITurboTwinListener::OnMetadataUpdated interface callback.
	// This callback is for DigitalTwin table updates (DTMI changes, etc.), which are rare.
	// If the DTMI changed, we might need to update the actor's model reference.
	if (OldTwin.Dtmi != NewTwin.Dtmi)
	{
		UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem::HandleSTDBTwinUpdated - Twin '%s' DTMI changed from '%s' to '%s'"),
			*NewTwin.TwinId, *OldTwin.Dtmi, *NewTwin.Dtmi);
		// TwinActor can refresh its model data if needed
	}
}

void UTurboTwinSubsystem::HandleSTDBTwinDeleted(const FTTcDigitalTwinType& DeletedTwin)
{
	UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem::HandleSTDBTwinDeleted - Deleting twin '%s'"), *DeletedTwin.TwinId);

	// Find the existing TwinActor using cache map first (O(1)), fallback to scene search
	ATwinActor* TwinActor = nullptr;
	if (TwinActorMap.Contains(DeletedTwin.TwinId) && TwinActorMap[DeletedTwin.TwinId].IsValid())
	{
		TwinActor = TwinActorMap[DeletedTwin.TwinId].Get();
	}
	else if (!GetTwinActorInSceneById(DeletedTwin.TwinId, TwinActor))
	{
		UE_LOG(LogTemp, Warning, TEXT("TurboTwinSubsystem::HandleSTDBTwinDeleted - Could not find TwinActor for '%s'"), *DeletedTwin.TwinId);
		return;
	}

	// Unregister from cache before destroying
	UnregisterTwinActor(DeletedTwin.TwinId);

	// Destroy the actor
	if (TwinActor && !TwinActor->IsPendingKillPending())
	{
		TwinActor->Destroy();
		UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem::HandleSTDBTwinDeleted - Successfully destroyed twin '%s'"), *DeletedTwin.TwinId);
	}

	// Notify cluster manager that twin set changed
	if (ClusterManager)
	{
		ClusterManager->MarkDirty();
	}
}

//~ End Spacetime Twin Event Callbacks

//~ Begin Marker Display Controls

const FString UTurboTwinSubsystem::MarkerDisplaySaveSlot = TEXT("TurboTwinMarkerDisplay");

void UTurboTwinSubsystem::SetHideAllMarkers(bool bHide)
{
	DesiredMarkerState.bHideAllMarkers = bHide;
	if (ClusterManager) { ClusterManager->SetHideAllMarkers(bHide); }
	SaveMarkerDisplayState();
}

void UTurboTwinSubsystem::SetHideMarkerLabels(bool bHide)
{
	DesiredMarkerState.bHideLabels = bHide;
	if (ClusterManager) { ClusterManager->SetHideLabels(bHide); }
	SaveMarkerDisplayState();
}

void UTurboTwinSubsystem::SetMarkerDistanceScale(float Scale)
{
	DesiredMarkerState.DistanceScale = FMath::Clamp(Scale, 0.1f, 5.0f);
	if (ClusterManager) { ClusterManager->SetDistanceScale(DesiredMarkerState.DistanceScale); }
	SaveMarkerDisplayState();
}

void UTurboTwinSubsystem::SetMarkerOcclusionMode(EMarkerOcclusionMode Mode)
{
	DesiredMarkerState.OcclusionMode = Mode;
	if (ClusterManager) { ClusterManager->SetOcclusionMode(Mode); }
	RefreshGeospatialVisibility(); // geo lines follow the occlusion setting
	SaveMarkerDisplayState();
}

void UTurboTwinSubsystem::SetHideGeospatial(bool bHide)
{
	DesiredMarkerState.bHideGeospatial = bHide;
	RefreshGeospatialVisibility();
	SaveMarkerDisplayState();
}

void UTurboTwinSubsystem::RefreshGeospatialVisibility()
{
	TArray<ATwinActor*> Twins;
	GetRegisteredTwinActors(nullptr, Twins);
	for (ATwinActor* Twin : Twins)
	{
		if (UGeoVisualComponent* Geo = Twin->FindComponentByClass<UGeoVisualComponent>())
		{
			Geo->RefreshVisibility();
		}
	}
}

void UTurboTwinSubsystem::SetMarkerDisplayState(const FMarkerDisplayState& State)
{
	DesiredMarkerState = State;
	DesiredMarkerState.DistanceScale = FMath::Clamp(State.DistanceScale, 0.1f, 5.0f);
	if (ClusterManager) { ClusterManager->ApplyMarkerDisplayState(DesiredMarkerState); }
	RefreshGeospatialVisibility();
	SaveMarkerDisplayState();
}

void UTurboTwinSubsystem::LoadMarkerDisplayState()
{
	if (UMarkerDisplaySaveGame* Loaded = Cast<UMarkerDisplaySaveGame>(
			UGameplayStatics::LoadGameFromSlot(MarkerDisplaySaveSlot, 0)))
	{
		DesiredMarkerState.bHideAllMarkers = Loaded->bHideAllMarkers;
		DesiredMarkerState.bHideLabels = Loaded->bHideLabels;
		DesiredMarkerState.DistanceScale = Loaded->DistanceScale;
		DesiredMarkerState.OcclusionMode = Loaded->ResolveOcclusionMode();
		DesiredMarkerState.bHideGeospatial = Loaded->bHideGeospatial;
	}
	// Absent slot -> keep struct defaults.
}

void UTurboTwinSubsystem::SaveMarkerDisplayState()
{
	UMarkerDisplaySaveGame* SaveGame = Cast<UMarkerDisplaySaveGame>(
		UGameplayStatics::CreateSaveGameObject(UMarkerDisplaySaveGame::StaticClass()));
	if (!SaveGame) { return; }

	SaveGame->bHideAllMarkers = DesiredMarkerState.bHideAllMarkers;
	SaveGame->bHideLabels = DesiredMarkerState.bHideLabels;
	SaveGame->DistanceScale = DesiredMarkerState.DistanceScale;
	SaveGame->bHasOcclusionMode = true;
	SaveGame->OcclusionMode = DesiredMarkerState.OcclusionMode;
	SaveGame->bHideGeospatial = DesiredMarkerState.bHideGeospatial;

	UGameplayStatics::SaveGameToSlot(SaveGame, MarkerDisplaySaveSlot, 0);
}

//~ End Marker Display Controls

//~ Begin Camera Settings Overlay

const FString UTurboTwinSubsystem::CameraSettingsSaveSlot = TEXT("TurboTwinCameraSettings");

void UTurboTwinSubsystem::ApplyCameraSettingsOverlay()
{
	UTurboTwinSettings* Settings = UTurboTwinSettings::Get();
	if (!Settings)
	{
		return;
	}

	// Capture the project defaults before the first apply (or first in-play tweak) so
	// HandleEndPIE can put them back on the settings CDO.
	if (!CameraProjectDefaults)
	{
		CameraProjectDefaults = NewObject<UCameraSettingsSaveGame>(this);
		UCameraSettingsSaveGame::CopyTunables(*CameraProjectDefaults, *Settings);
	}

	// The slot is read from disk at most once per process; saves keep the cache current.
	if (!bCameraOverlayLoadAttempted && !CameraOverlayCache)
	{
		bCameraOverlayLoadAttempted = true;
		CameraOverlayCache = Cast<UCameraSettingsSaveGame>(
			UGameplayStatics::LoadGameFromSlot(CameraSettingsSaveSlot, 0));
	}

	// Absent slot: the user never tweaked the panel; keep the project defaults.
	if (CameraOverlayCache)
	{
		UCameraSettingsSaveGame::CopyTunables(*Settings, *CameraOverlayCache);
	}
}

void UTurboTwinSubsystem::SaveCameraSettingsOverlay()
{
	const UTurboTwinSettings* Settings = UTurboTwinSettings::Get();
	if (!Settings)
	{
		return;
	}

	if (!CameraOverlayCache)
	{
		CameraOverlayCache = Cast<UCameraSettingsSaveGame>(
			UGameplayStatics::CreateSaveGameObject(UCameraSettingsSaveGame::StaticClass()));
		if (!CameraOverlayCache)
		{
			return;
		}
	}

	UCameraSettingsSaveGame::CopyTunables(*CameraOverlayCache, *Settings);
	UGameplayStatics::SaveGameToSlot(CameraOverlayCache, CameraSettingsSaveSlot, 0);
}

//~ End Camera Settings Overlay

//~ Begin Session Flow

void UTurboTwinSubsystem::SetSessionFlowState(ESessionFlowState NewState, const FString& Message)
{
	if (SessionFlowState == NewState)
	{
		return;
	}

	ESessionFlowState OldState = SessionFlowState;
	SessionFlowState = NewState;
	FlowStatusMessage = Message;
	if (NewState != ESessionFlowState::ConnectingToProject && ConnectTimeoutHandle.IsValid())
	{
		// The selector connect finished either way: its timeout must not hit a later connect.
		FTSTicker::GetCoreTicker().RemoveTicker(ConnectTimeoutHandle);
		ConnectTimeoutHandle.Reset();
	}

	UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem::SetSessionFlowState - %d → %d (%s)"),
		static_cast<int32>(OldState), static_cast<int32>(NewState), *Message);

	// Broadcast to both dynamic (BP) and native (Slate) delegates
	OnSessionFlowStateChanged.Broadcast(NewState, OldState);
	OnSessionFlowStateChangedNative.Broadcast(NewState, OldState);
	OnBootstrapStatusChanged.Broadcast();
}

void UTurboTwinSubsystem::BindAuthFlowDelegates()
{
	if (bAuthFlowDelegatesBound)
	{
		return;
	}

	UWorkOSAuthSubsystem* AuthSubsystem = GEngine ? GEngine->GetEngineSubsystem<UWorkOSAuthSubsystem>() : nullptr;
	USTDBOrganizationSubsystem* OrgSubsystem = GEngine ? GEngine->GetEngineSubsystem<USTDBOrganizationSubsystem>() : nullptr;

	if (AuthSubsystem)
	{
		AuthSubsystem->OnLoginSuccess.AddDynamic(this, &UTurboTwinSubsystem::HandleWorkOSLoginSuccess);
		AuthSubsystem->OnLoginFailure.AddDynamic(this, &UTurboTwinSubsystem::HandleWorkOSLoginFailure);
	}

	if (OrgSubsystem)
	{
		OrgSubsystem->OnUserStateChanged.AddDynamic(this, &UTurboTwinSubsystem::HandleOrgUserStateChanged);
		OrgSubsystem->OnProjectsUpdated.AddDynamic(this, &UTurboTwinSubsystem::HandleOrgProjectsUpdated);
		OrgSubsystem->OnOrgDisconnected.AddDynamic(this, &UTurboTwinSubsystem::HandleOrgDisconnected);
	}

	bAuthFlowDelegatesBound = true;
	UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem: Auth flow delegates bound"));
}

void UTurboTwinSubsystem::UnbindAuthFlowDelegates()
{
	if (!bAuthFlowDelegatesBound)
	{
		return;
	}

	UWorkOSAuthSubsystem* AuthSubsystem = GEngine ? GEngine->GetEngineSubsystem<UWorkOSAuthSubsystem>() : nullptr;
	USTDBOrganizationSubsystem* OrgSubsystem = GEngine ? GEngine->GetEngineSubsystem<USTDBOrganizationSubsystem>() : nullptr;

	if (AuthSubsystem)
	{
		AuthSubsystem->OnLoginSuccess.RemoveDynamic(this, &UTurboTwinSubsystem::HandleWorkOSLoginSuccess);
		AuthSubsystem->OnLoginFailure.RemoveDynamic(this, &UTurboTwinSubsystem::HandleWorkOSLoginFailure);
	}

	if (OrgSubsystem)
	{
		OrgSubsystem->OnUserStateChanged.RemoveDynamic(this, &UTurboTwinSubsystem::HandleOrgUserStateChanged);
		OrgSubsystem->OnProjectsUpdated.RemoveDynamic(this, &UTurboTwinSubsystem::HandleOrgProjectsUpdated);
		OrgSubsystem->OnOrgDisconnected.RemoveDynamic(this, &UTurboTwinSubsystem::HandleOrgDisconnected);
	}

	bAuthFlowDelegatesBound = false;
	UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem: Auth flow delegates unbound"));
}

void UTurboTwinSubsystem::BuildProjectList()
{
	CachedProjects.Empty();
	ProjectLookupMap.Empty();

	// Add organization projects from org DB
	USTDBOrganizationSubsystem* OrgSubsystem = GEngine ? GEngine->GetEngineSubsystem<USTDBOrganizationSubsystem>() : nullptr;
	if (OrgSubsystem && OrgSubsystem->IsConnectedToOrgDB())
	{
		for (const FProjectAccess& Access : OrgSubsystem->GetAccessibleProjects())
		{
			FString RoleStr;
			switch (Access.Role)
			{
			case EProjectUserRole::ProjectAdmin:
				RoleStr = TEXT("Admin");
				break;
			case EProjectUserRole::ProjectWriter:
				RoleStr = TEXT("Writer");
				break;
			case EProjectUserRole::ProjectReader:
				RoleStr = TEXT("Reader");
				break;
			default:
				RoleStr = TEXT("Unknown");
				break;
			}

			FString ModuleName = OrgSubsystem->GetConnectionPrefixForProject(Access.Project.Id, Access.Project.ProjectName);

			FTurboTwinProjectInfo Info;
			Info.DisplayName = Access.Project.DisplayName.IsEmpty() ? Access.Project.ProjectName : Access.Project.DisplayName;
			Info.ModuleName = ModuleName;
			Info.RoleName = RoleStr;
			Info.ProjectId = Access.Project.Id;
			Info.Description = Access.Project.Description;
			FVector Location;
			if (OrgSubsystem->FindProjectLocation(Access.Project.Id, Location))
			{
				Info.bHasLocation = true;
				Info.Latitude = Location.X;
				Info.Longitude = Location.Y;
				Info.Altitude = Location.Z;
			}

			CachedProjects.Add(Info);
			ProjectLookupMap.Add(ModuleName, Info);
		}

		// Globe pins: the org reads every project core, so this answers late. The list never
		// waits for it: projects show "No location set" until the answer lands, which fires
		// OnProjectsUpdated and so rebuilds this list with the locations. Sent once per org
		// connection. This is the only place the selector gets project locations from.
		OrgSubsystem->RequestProjectLocations();
	}

	UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem::BuildProjectList - %d projects available"), CachedProjects.Num());
}

UWidget* UTurboTwinSubsystem::ShowLoginUI(const FText& Title)
{
	// Tear down a previous login UI before replacing the GC pin below. Viewport
	// widget content outlives the world, so after OpenLevel (TryOpenProjectStartupMap,
	// DisconnectFromProject) the host's GameMode calls us again on the new map while
	// the old Slate tree is still parented in the viewport and still prepassed every
	// frame. Overwriting ActiveLoginWidget drops the old UObject's only strong ref, GC
	// collects it, and its [this]-capturing attribute lambdas then read freed memory —
	// garbage status text first, then an access violation in FText::FromString during
	// Slate prepass (seen in packaged builds).
	if (ActiveLoginWidget)
	{
		if (GEngine && GEngine->GameViewport)
		{
			if (TSharedPtr<SWidget> OldSlate = ActiveLoginWidget->GetCachedWidget())
			{
				GEngine->GameViewport->RemoveViewportWidgetContent(OldSlate.ToSharedRef());
			}
		}
		ActiveLoginWidget->ReleaseSlateResources(true);
		ActiveLoginWidget = nullptr;
	}

	const FString ProjectName = TurboTwinConfig::GetProjectName();

	if (!ProjectName.IsEmpty() && !bUserDisconnectedFromProject)
	{
		// Project name available (from cmdline or ini) → direct auto-connect
		UE_LOG(LogTemp, Log, TEXT("[TurboTwin] ShowLoginUI: Project '%s' resolved, using DirectLoginWidget"), *ProjectName);
		bProjectSelectorFlow = false;

		auto* DirectLogin = NewObject<UTurboTwinDirectLoginWidget>(GetTransientPackage());
		if (!Title.IsEmpty())
		{
			DirectLogin->TitleText = Title;
		}
		TSharedRef<SWidget> SlateWidget = DirectLogin->TakeWidget();
		SlateWidget->SetVisibility(EVisibility::SelfHitTestInvisible);
		GEngine->GameViewport->AddViewportWidgetContent(SlateWidget);
		ActiveLoginWidget = DirectLogin; // pin against GC: Slate holds no ref to the UObject
		DirectLogin->AutoConnect();
		return DirectLogin;
	}

	// No project name → the project selector. The bootstrap menu draws every one of its
	// stages (GetBootstrapStatus), so there is no widget to create here.
	bProjectSelectorFlow = true;

	// Already in a live project session: this is the startup map after world travel. Do
	// NOT call BeginLogin, which resets the flow to ProjectSelection over the loaded map.
	// A PIE stop→start reuses the live connection, so HandleBackendSessionReady never
	// re-fires and the per-play setup (teleport + startup-map travel) would be skipped;
	// EnsureFreshPlaySessionSetup re-runs it when EndPIE flagged a fresh play.
	if (SessionFlowState == ESessionFlowState::Connected)
	{
		UE_LOG(LogTemp, Log, TEXT("[TurboTwin] ShowLoginUI: already connected, no re-login"));
		EnsureFreshPlaySessionSetup(GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr);
		return nullptr;
	}

	UE_LOG(LogTemp, Log, TEXT("[TurboTwin] ShowLoginUI: No project name, starting the WorkOS login for the project selector"));
	// The org connection can outlive a world (PIE again, a return to the bootstrap map):
	// ask for the globe locations anew instead of reusing an earlier, possibly empty, answer.
	if (USTDBOrganizationSubsystem* Org = GEngine ? GEngine->GetEngineSubsystem<USTDBOrganizationSubsystem>() : nullptr)
	{
		Org->RefreshProjectLocations();
	}
	BeginLogin();
	return nullptr;
}

void UTurboTwinSubsystem::BeginLogin()
{
	const UTurboTwinProjectSettings* Settings = UTurboTwinProjectSettings::Get();
	if (!Settings)
	{
		SetSessionFlowState(ESessionFlowState::Error, TEXT("Settings not available"));
		return;
	}

	// Before the browser opens: a sign-in with no server or organization can only fail later.
	const FString MissingSettings = TurboTwinConfig::GetMissingConnectionSettingsMessage();
	if (!MissingSettings.IsEmpty())
	{
		UE_LOG(LogTemp, Error, TEXT("[TurboTwin] BeginLogin: %s"), *MissingSettings);
		SetSessionFlowState(ESessionFlowState::Error, MissingSettings);
		return;
	}

	// Ensure auth flow delegates are bound
	BindAuthFlowDelegates();

	UWorkOSAuthSubsystem* AuthSubsystem = GEngine ? GEngine->GetEngineSubsystem<UWorkOSAuthSubsystem>() : nullptr;
	USTDBOrganizationSubsystem* OrgSubsystem = GEngine ? GEngine->GetEngineSubsystem<USTDBOrganizationSubsystem>() : nullptr;

	if (!AuthSubsystem)
	{
		SetSessionFlowState(ESessionFlowState::Error, TEXT("Auth subsystem not available"));
		return;
	}

	// Check if already authenticated
	if (AuthSubsystem->HasValidToken())
	{
		// Check if org is already connected with projects. A connection to an org the
		// settings no longer name falls through: ConnectToOrgDB replaces it.
		if (OrgSubsystem && OrgSubsystem->GetUserState() == EOrgUserState::Connected_Registered
			&& OrgSubsystem->IsConnectedToCurrentOrg())
		{
			TArray<FProjectAccess> Projects = OrgSubsystem->GetAccessibleProjects();
			if (Projects.Num() > 0)
			{
				// Already have everything, go straight to project selection
				UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem::BeginLogin - Already authed+org connected, going to ProjectSelection"));
				BuildProjectList();
				SetSessionFlowState(ESessionFlowState::ProjectSelection);
				OnProjectsReady.Broadcast();
				OnProjectsReadyNative.Broadcast();
				return;
			}
		}

		// Have token but org not connected — connect to org
		UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem::BeginLogin - Token valid, connecting to org DB"));
		SetSessionFlowState(ESessionFlowState::ConnectingToOrg, TEXT("Connecting to organization..."));

		if (OrgSubsystem)
		{
			OrgSubsystem->ConnectToOrgDBWithAuth(Settings->DefaultServerURL);
		}
		return;
	}

	// No token — start WorkOS login
	UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem::BeginLogin - Starting WorkOS authentication"));
	SetSessionFlowState(ESessionFlowState::Authenticating, TEXT("Opening browser for authentication..."));
	AuthSubsystem->StartLogin();
}

void UTurboTwinSubsystem::ConnectToProject(const FString& ModuleName)
{
	if (ModuleName.IsEmpty())
	{
		SetSessionFlowState(ESessionFlowState::Error, TEXT("No project selected"));
		return;
	}

	const UTurboTwinProjectSettings* Settings = UTurboTwinProjectSettings::Get();
	if (!Settings)
	{
		SetSessionFlowState(ESessionFlowState::Error, TEXT("Settings not available"));
		return;
	}

	// End any existing project session
	EndSession();

	SetSessionFlowState(ESessionFlowState::ConnectingToProject, FString::Printf(TEXT("Connecting to %s..."), *ModuleName));

	FString ServerURL = Settings->DefaultServerURL;
	UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem::ConnectToProject - Connecting to '%s' at '%s'"), *ModuleName, *ServerURL);

	if (!StartSession(ModuleName, ServerURL))
	{
		SetSessionFlowState(ESessionFlowState::ProjectSelection, TEXT("Failed to start connection"));
	}
}

void UTurboTwinSubsystem::DisconnectFromProject()
{
	UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem::DisconnectFromProject"));

	EndSession();
	bUserDisconnectedFromProject = true;

	// Return to project selection (auth and org stay alive)
	SetSessionFlowState(ESessionFlowState::ProjectSelection, TEXT("Disconnected from project"));

	// Travel back to the host's default (login) map. Otherwise the now-empty project
	// picker sits on top of the still-loaded project startup map (e.g. SnowdonTowers).
	// On the default map a fresh login widget spawns and runs BeginLogin (auth + org are
	// still alive), which rebuilds and broadcasts the project list — so the picker is
	// populated and the user can reconnect from a clean black screen.
	if (UObject* WorldContext = CachedWorldContext.Get())
	{
		// Read GameDefaultMap straight from config (avoids a link dependency on the
		// EngineSettings module just for UGameMapsSettings::GetGameDefaultMap).
		FString DefaultMap;
		GConfig->GetString(TEXT("/Script/EngineSettings.GameMapsSettings"), TEXT("GameDefaultMap"), DefaultMap, GEngineIni);
		int32 DotIdx = INDEX_NONE;
		if (DefaultMap.FindChar(TEXT('.'), DotIdx)) // strip "/TurboTwin/Maps/Startup.Startup" → package name
		{
			DefaultMap.LeftInline(DotIdx);
		}
		if (!DefaultMap.IsEmpty())
		{
			UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem::DisconnectFromProject - Returning to default map '%s'"), *DefaultMap);
			UGameplayStatics::OpenLevel(WorldContext, FName(*DefaultMap));
		}
	}
}

void UTurboTwinSubsystem::Logout()
{
	UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem::Logout - Full logout"));

	// End project session
	EndSession();

	// Disconnect from org DB
	if (USTDBOrganizationSubsystem* OrgSubsystem = GEngine ? GEngine->GetEngineSubsystem<USTDBOrganizationSubsystem>() : nullptr)
	{
		OrgSubsystem->DisconnectFromOrgDB();
	}

	// Clear auth token
	if (UWorkOSAuthSubsystem* AuthSubsystem = GEngine ? GEngine->GetEngineSubsystem<UWorkOSAuthSubsystem>() : nullptr)
	{
		AuthSubsystem->StartLogout();
	}

	// Clear cached projects
	CachedProjects.Empty();
	ProjectLookupMap.Empty();

	SetSessionFlowState(ESessionFlowState::Disconnected, TEXT("Logged out"));
}

void UTurboTwinSubsystem::ForgetAuthAndReconnect()
{
	UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem::ForgetAuthAndReconnect - Clearing cached WorkOS token and ending session"));

	// Tear down the current (likely-failing) session first so the next connect
	// attempt starts from a clean slate.
	EndSession();

	// Deliberately skip StartLogout() here — that hits the WorkOS server and may
	// hang or fail when the token is the problem. We only need the local copy gone
	// so the next StartSession() falls through to a fresh browser login.
	if (UWorkOSAuthSubsystem* AuthSubsystem = GEngine ? GEngine->GetEngineSubsystem<UWorkOSAuthSubsystem>() : nullptr)
	{
		AuthSubsystem->ClearToken();
		AuthSubsystem->ClearStoredToken();
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("TurboTwinSubsystem::ForgetAuthAndReconnect - WorkOSAuthSubsystem unavailable; cached token may persist"));
	}

	// Leave the caller (typically the login widget) responsible for kicking off
	// the next connection so it can control timing and status display.
}

void UTurboTwinSubsystem::CancelPendingAuth()
{
	if (UWorkOSAuthSubsystem* AuthSubsystem = GEngine ? GEngine->GetEngineSubsystem<UWorkOSAuthSubsystem>() : nullptr)
	{
		AuthSubsystem->CancelPendingLogin();
	}
}

void UTurboTwinSubsystem::CancelSessionFlow()
{
	UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem::CancelSessionFlow (state=%d)"), static_cast<int32>(SessionFlowState));

	FString Message;
	switch (SessionFlowState)
	{
	case ESessionFlowState::Authenticating:
		Logout();
		// Logout()/StartLogout() do not abort an in-flight WorkOS browser login, so the
		// pending login keeps its callback listener bound and IsLoginInProgress() stays
		// true. Cancel it so the next Login starts a fresh login instead of queuing
		// behind the dead attempt until its timeout fires.
		CancelPendingAuth();
		Message = TEXT("Authentication cancelled");
		break;

	case ESessionFlowState::ConnectingToOrg:
	case ESessionFlowState::LoadingProjects:
		Logout();
		Message = TEXT("Connection cancelled");
		break;

	case ESessionFlowState::ConnectingToProject:
		DisconnectFromProject();
		Message = TEXT("Connection cancelled");
		break;

	default:
		return;
	}

	// The state change above set its own message; the menu shows this one instead.
	FlowStatusMessage = Message;
	OnBootstrapStatusChanged.Broadcast();
}

namespace
{
	/** Per-user config section and key of the last project ConfirmProjectSelection connected to. */
	const TCHAR* const ProjectSelectorConfigSection = TEXT("TurboTwin.ProjectSelector");
	const TCHAR* const LastUsedProjectConfigKey = TEXT("LastUsedProject");

	/** Seconds a selector connect may take before it is dropped back to the project list. */
	constexpr float SelectorConnectTimeoutSeconds = 30.0f;
}

void UTurboTwinSubsystem::ConfirmProjectSelection(const FString& ModuleName)
{
	UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem::ConfirmProjectSelection - '%s'"), *ModuleName);

	if (ModuleName.IsEmpty())
	{
		SetSessionFlowState(ESessionFlowState::Error, TEXT("Please select a project"));
		return;
	}

	if (GConfig)
	{
		GConfig->SetString(ProjectSelectorConfigSection, LastUsedProjectConfigKey, *ModuleName, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}

	ConnectToProject(ModuleName);

	// A connect that never completes would leave the user on the loading screen for good.
	FTSTicker::GetCoreTicker().RemoveTicker(ConnectTimeoutHandle);
	ConnectTimeoutHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this, [this](float)
	{
		ConnectTimeoutHandle.Reset();
		if (SessionFlowState == ESessionFlowState::ConnectingToProject)
		{
			UE_LOG(LogTemp, Warning, TEXT("TurboTwinSubsystem: project connect timed out after %.0f seconds"), SelectorConnectTimeoutSeconds);
			// DisconnectFromProject without its default-map travel: no project level loads
			// before session ready, so the selector world stays and a globe dive climbs back.
			EndSession();
			bUserDisconnectedFromProject = true;
			SetSessionFlowState(ESessionFlowState::ProjectSelection, TEXT("Connection timed out. Please try again."));
		}
		return false; // one shot
	}), SelectorConnectTimeoutSeconds);
}

FString UTurboTwinSubsystem::GetLastUsedProject() const
{
	FString ModuleName;
	if (GConfig)
	{
		GConfig->GetString(ProjectSelectorConfigSection, LastUsedProjectConfigKey, ModuleName, GGameUserSettingsIni);
	}
	return ModuleName;
}

//~ Begin Globe Dive

namespace
{
	/** Viewport ZOrder of the fade overlay: under the bootstrap menu (200), so the menu stays visible over black. */
	constexpr int32 ScreenFadeZOrder = 190;

	/** Longest frame the fade advances by, so the LoadMap hitch does not swallow the fade-in. */
	constexpr float MaxFadeStepSeconds = 1.f / 30.f;
}

void UTurboTwinSubsystem::SetGlobeDiveActive(bool bActive)
{
	bGlobeDiveActive = bActive;
	// Off before the release: nobody will fade for the held travel, so it opens as it would have.
	if (!bActive && IsStartupTravelHeld() && !bOpenHeldTravelAtBlack)
	{
		OpenHeldStartupTravel();
	}
}

void UTurboTwinSubsystem::OpenStartupLevel(UObject* WorldContextObject, const FString& MapPackage)
{
	if (!bGlobeDiveActive)
	{
		UGameplayStatics::OpenLevel(WorldContextObject, FName(*MapPackage));
		return;
	}
	UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem: Startup map '%s' is ready; the globe dive holds the travel until its fade is black"), *MapPackage);
	HeldTravelContext = WorldContextObject;
	HeldTravelMap = MapPackage;
	OnBootstrapStatusChanged.Broadcast();
}

void UTurboTwinSubsystem::ReleaseHeldStartupTravel()
{
	if (!IsStartupTravelHeld() || bOpenHeldTravelAtBlack)
	{
		return;
	}
	const UObject* Context = HeldTravelContext.Get();
	const UTurboTwinSettings* Settings = UTurboTwinSettings::Get();
	bOpenHeldTravelAtBlack = StartScreenFade(Context ? Context->GetWorld() : nullptr, 1.f, Settings ? Settings->GlobeFadeOutSeconds : 0.f);
	if (!bOpenHeldTravelAtBlack)
	{
		OpenHeldStartupTravel(); // no viewport to fade in: travel now, as without a dive
	}
}

void UTurboTwinSubsystem::OpenHeldStartupTravel()
{
	UObject* Context = HeldTravelContext.Get();
	const FString MapPackage = HeldTravelMap;
	HeldTravelContext.Reset();
	HeldTravelMap.Reset();
	bOpenHeldTravelAtBlack = false;
	bGlobeDiveActive = false; // the dive ends with this travel; later travels open at once
	if (MapPackage.IsEmpty())
	{
		FadeTarget = 0.f; // a new session dropped the travel: nothing will load under the black
		return;
	}
	const UWorld* World = Context ? Context->GetWorld() : nullptr;
	if (!World || World->bIsTearingDown)
	{
		FadeTarget = 0.f;
		AbandonStartupMapTravel(MapPackage, TEXT("world context gone before the globe dive opened the level"));
		return;
	}
	UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem: Opening project startup map '%s' after the globe dive"), *MapPackage);
	UGameplayStatics::OpenLevel(Context, FName(*MapPackage));
}

bool UTurboTwinSubsystem::StartScreenFade(UWorld* World, float Target, float Seconds)
{
	if (!FadeViewport.IsValid())
	{
		FadeOverlay.Reset(); // its viewport is gone (PIE ended): the widget went with it
	}
	if (!FadeOverlay.IsValid())
	{
		UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr;
		if (Target <= 0.f || !Viewport)
		{
			return false;
		}
		FadeAlpha = 0.f;
		const TWeakObjectPtr<UTurboTwinSubsystem> WeakThis(this);
		FadeOverlay = SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor_Lambda([WeakThis]()
			{
				return FSlateColor(FLinearColor(0.f, 0.f, 0.f, WeakThis.IsValid() ? WeakThis->FadeAlpha : 0.f));
			})
			.Visibility(EVisibility::HitTestInvisible);
		Viewport->AddViewportWidgetContent(FadeOverlay.ToSharedRef(), ScreenFadeZOrder);
		FadeViewport = Viewport;
	}
	FadeTarget = Target;
	FadeRate = Seconds > 0.f ? 1.f / Seconds : 0.f;
	if (!FadeTickerHandle.IsValid())
	{
		FadeTickerHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UTurboTwinSubsystem::TickScreenFade));
	}
	return true;
}

bool UTurboTwinSubsystem::TickScreenFade(float DeltaTime)
{
	if (!FadeViewport.IsValid())
	{
		FadeOverlay.Reset();
		FadeTickerHandle.Reset();
		if (bOpenHeldTravelAtBlack)
		{
			OpenHeldStartupTravel(); // abandons it: the world went with the viewport
		}
		return false;
	}
	// The core ticker runs after Slate painted this frame, so a fade that was black when this
	// tick began has been on screen: OpenLevel now, and LoadMap runs on the next engine tick.
	if (bOpenHeldTravelAtBlack && FadeAlpha >= 1.f - KINDA_SMALL_NUMBER)
	{
		OpenHeldStartupTravel();
	}
	FadeAlpha = FadeRate > 0.f
		? FMath::FInterpConstantTo(FadeAlpha, FadeTarget, FMath::Min(DeltaTime, MaxFadeStepSeconds), FadeRate)
		: FadeTarget;
	if (FadeTarget <= 0.f && FadeAlpha <= KINDA_SMALL_NUMBER)
	{
		FadeTickerHandle.Reset();
		RemoveScreenFade();
		return false;
	}
	return true;
}

void UTurboTwinSubsystem::RemoveScreenFade()
{
	UGameViewportClient* Viewport = FadeViewport.Get();
	if (Viewport && FadeOverlay.IsValid())
	{
		Viewport->RemoveViewportWidgetContent(FadeOverlay.ToSharedRef());
	}
	FadeOverlay.Reset();
	FadeViewport.Reset();
	FadeAlpha = 0.f;
	FadeTarget = 0.f;
}

//~ End Globe Dive

void UTurboTwinSubsystem::QuitApplication(UObject* WorldContextObject)
{
	if (SessionFlowState == ESessionFlowState::Connected)
	{
		EndSession();
	}

#if WITH_EDITOR
	// In PIE, end the play session instead of quitting the editor.
	if (GUnrealEd && GUnrealEd->IsPlayingSessionInEditor())
	{
		GUnrealEd->RequestEndPlayMap();
		return;
	}
#endif

	UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	if (!World && GEngine)
	{
		World = GEngine->GetCurrentPlayWorld();
	}

	if (World)
	{
		UKismetSystemLibrary::QuitGame(World, nullptr, EQuitPreference::Quit, false);
	}
	else
	{
		FGenericPlatformMisc::RequestExit(false);
	}
}

//~ Begin Auth Flow Callbacks

void UTurboTwinSubsystem::HandleWorkOSLoginSuccess(const FWorkOSAuthTokenData& TokenData)
{
	UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem::HandleWorkOSLoginSuccess - Auth succeeded, connecting to org DB"));

	if (SessionFlowState != ESessionFlowState::Authenticating)
	{
		return; // Not our flow
	}

	SetSessionFlowState(ESessionFlowState::ConnectingToOrg, TEXT("Connecting to organization..."));

	const UTurboTwinProjectSettings* Settings = UTurboTwinProjectSettings::Get();
	USTDBOrganizationSubsystem* OrgSubsystem = GEngine ? GEngine->GetEngineSubsystem<USTDBOrganizationSubsystem>() : nullptr;

	if (OrgSubsystem && Settings)
	{
		OrgSubsystem->ConnectToOrgDBWithAuth(Settings->DefaultServerURL);
	}
	else
	{
		SetSessionFlowState(ESessionFlowState::Error, TEXT("Organization subsystem not available"));
	}
}

void UTurboTwinSubsystem::HandleWorkOSLoginFailure(const FString& ErrorMessage)
{
	UE_LOG(LogTemp, Warning, TEXT("TurboTwinSubsystem::HandleWorkOSLoginFailure - %s"), *ErrorMessage);

	if (SessionFlowState == ESessionFlowState::Authenticating)
	{
		SetSessionFlowState(ESessionFlowState::Error, FString::Printf(TEXT("Login failed: %s"), *ErrorMessage));
	}
}

void UTurboTwinSubsystem::HandleOrgUserStateChanged(EOrgUserState NewState)
{
	UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem::HandleOrgUserStateChanged - OrgState: %d, FlowState: %d"),
		static_cast<int32>(NewState), static_cast<int32>(SessionFlowState));

	if (SessionFlowState == ESessionFlowState::ConnectingToOrg)
	{
		switch (NewState)
		{
		case EOrgUserState::Connected_Registered:
			SetSessionFlowState(ESessionFlowState::LoadingProjects, TEXT("Loading projects..."));
			break;
		case EOrgUserState::Connected_NeedsRegistration:
		case EOrgUserState::Connected_Pending:
			FlowStatusMessage = TEXT("Registering with organization...");
			break;
		case EOrgUserState::Error:
			SetSessionFlowState(ESessionFlowState::Error, TEXT("Failed to connect to organization"));
			break;
		default:
			break;
		}
	}
	else if (SessionFlowState == ESessionFlowState::LoadingProjects)
	{
		if (NewState == EOrgUserState::Error || NewState == EOrgUserState::NotConnected)
		{
			SetSessionFlowState(ESessionFlowState::Error, TEXT("Organization connection lost"));
		}
	}
}

void UTurboTwinSubsystem::HandleOrgProjectsUpdated()
{
	UE_LOG(LogTemp, Log, TEXT("TurboTwinSubsystem::HandleOrgProjectsUpdated - FlowState: %d"), static_cast<int32>(SessionFlowState));

	if (SessionFlowState == ESessionFlowState::LoadingProjects || SessionFlowState == ESessionFlowState::ConnectingToOrg)
	{
		BuildProjectList();

		// Zero projects waits only until the list is the server's full answer; after that
		// it is "nothing shared with you", and the selector shows its empty state (with
		// Log out) instead of leaving a member-only account on the loading screen.
		const USTDBOrganizationSubsystem* Org = GEngine ? GEngine->GetEngineSubsystem<USTDBOrganizationSubsystem>() : nullptr;
		if (CachedProjects.Num() > 0 || (Org && Org->IsProjectListFinal()))
		{
			SetSessionFlowState(ESessionFlowState::ProjectSelection);
			OnProjectsReady.Broadcast();
			OnProjectsReadyNative.Broadcast();
		}
	}
	else if (SessionFlowState == ESessionFlowState::ProjectSelection)
	{
		// Projects updated while in selection — refresh the list
		BuildProjectList();
		OnProjectsReady.Broadcast();
		OnProjectsReadyNative.Broadcast();
	}
}

void UTurboTwinSubsystem::HandleOrgDisconnected(const FString& Error)
{
	UE_LOG(LogTemp, Warning, TEXT("TurboTwinSubsystem::HandleOrgDisconnected - %s"), *Error);

	if (SessionFlowState == ESessionFlowState::ConnectingToOrg ||
		SessionFlowState == ESessionFlowState::LoadingProjects)
	{
		SetSessionFlowState(ESessionFlowState::Error, FString::Printf(TEXT("Org disconnected: %s"), *Error));
	}
	else if (SessionFlowState == ESessionFlowState::ProjectSelection)
	{
		SetSessionFlowState(ESessionFlowState::Error, TEXT("Organization connection lost"));
	}
}

//~ End Auth Flow Callbacks

//~ End Session Flow

#undef LOCTEXT_NAMESPACE