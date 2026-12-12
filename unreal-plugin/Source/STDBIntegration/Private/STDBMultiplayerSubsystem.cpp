// Copyright 2026 Arvikasoft.

#include "STDBMultiplayerSubsystem.h"
#include "STDBBackendSubsystem.h"
#include "STDBConnectionManager.h"
#include "STDBOrganizationSubsystem.h"
#include "TurboTwinConfigOverrides.h"
#include "STDBFunctionLibrary.h"
#include "WorkOSAuthSubsystem.h"
#include "ModuleBindings/TmpSpacetimeDBClient.g.h"
#include "ModuleBindings/Tables/TmpPresenceStateTable.g.h"
#include "ModuleBindings/Tables/TmpPresenceClientTable.g.h"
#include "ModuleBindings/Tables/TmpMyAvatarStatesTable.g.h"
#include "ModuleBindings/Tables/TmpMyChatMessagesTable.g.h"
#include "ModuleBindings/Tables/TmpPlayerCommandEventTable.g.h"
#include "ModuleBindings/Tables/TmpMyPlayerFocusesTable.g.h"
#include "ModuleBindings/Tables/TmpMySessionsTable.g.h"
#include "ModuleBindings/Tables/TmpDiscoverableSessionsTable.g.h"
#include "ModuleBindings/Tables/TmpUserTokenRequestEventTable.g.h"
#include "ModuleBindings/Tables/TmpMyScopePeersTable.g.h"
#include "ModuleBindings/Tables/TmpMyScopePeerAppsTable.g.h"
#include "ModuleBindings/Types/TmpPresenceStateType.g.h"
#include "ModuleBindings/Types/TmpSessionParticipantType.g.h"
#include "ModuleBindings/Types/TmpSessionType.g.h"
#include "GeoreferencingFunctionLib.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/GameViewportClient.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/StringBuilder.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

DEFINE_LOG_CATEGORY_STATIC(LogSTDBMultiplayerSubsystem, Log, All);

// Defined next to LeaveSession; declared here because presence-ready uses it first.
static uint64 FindOrgLobbySessionId(const UTmpDbConnection* Conn);

/** Get a world with a ticking timer manager, handling PIE where GetTickingWorld(GetGameInstance()) may not tick. */
static UWorld* GetTickingWorld(UGameInstance* GI)
{
	if (GI)
	{
		UWorld* World = GI->GetWorld();
		if (World) return World;
	}
	// Fallback: find any Game or PIE world
	if (GEngine)
	{
		UWorld* Fallback = GEngine->GetCurrentPlayWorld();
		if (Fallback) return Fallback;
	}
	return nullptr;
}

// -----  FTickableGameObject Interface  -----

void USTDBMultiplayerSubsystem::Tick(float DeltaTime)
{
	TickInterpolation(DeltaTime);
}

bool USTDBMultiplayerSubsystem::IsTickable() const
{
	return !IsTemplate() && RemotePlayers.Num() > 0;
}

TStatId USTDBMultiplayerSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(USTDBMultiplayerSubsystem, STATGROUP_Tickables);
}

// -----  USubsystem Interface  -----

void USTDBMultiplayerSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	USTDBBackendSubsystem* BackendSub = GEngine->GetEngineSubsystem<USTDBBackendSubsystem>();
	if (!BackendSub)
	{
		UE_LOG(LogSTDBMultiplayerSubsystem, Warning, TEXT("Initialize: BackendSubsystem not available"));
		return;
	}

	BackendSub->OnSessionReady.AddDynamic(this, &USTDBMultiplayerSubsystem::HandleCoreSessionReady);
	BackendSub->OnSessionDisconnected.AddDynamic(this, &USTDBMultiplayerSubsystem::HandleCoreSessionDisconnected);
	BackendSub->OnModuleTransportReconnected.AddDynamic(this, &USTDBMultiplayerSubsystem::HandleModuleTransportReconnected);
	bBackendDelegatesBound = true;

	if (USTDBOrganizationSubsystem* Org = GEngine->GetEngineSubsystem<USTDBOrganizationSubsystem>())
	{
		Org->OnProjectsUpdated.AddUniqueDynamic(this, &USTDBMultiplayerSubsystem::HandleOrgProjectsUpdated);
	}

	UE_LOG(LogSTDBMultiplayerSubsystem, Log, TEXT("Initialize: Bound to BackendSubsystem delegates. GameInstance=%s"),
		GetGameInstance() ? *GetGameInstance()->GetName() : TEXT("null"));
}

void USTDBMultiplayerSubsystem::Deinitialize()
{
	CleanupMultiplayer();

	if (bBackendDelegatesBound)
	{
		if (USTDBBackendSubsystem* BackendSub = GEngine->GetEngineSubsystem<USTDBBackendSubsystem>())
		{
			BackendSub->OnSessionReady.RemoveAll(this);
			BackendSub->OnSessionDisconnected.RemoveAll(this);
			BackendSub->OnModuleTransportReconnected.RemoveAll(this);
		}
		bBackendDelegatesBound = false;
	}
	if (USTDBOrganizationSubsystem* Org = GEngine ? GEngine->GetEngineSubsystem<USTDBOrganizationSubsystem>() : nullptr)
	{
		Org->OnProjectsUpdated.RemoveAll(this);
	}

	Super::Deinitialize();
}

// -----  Internal Callbacks  -----

void USTDBMultiplayerSubsystem::HandleCoreSessionReady(const FString& ConnectionName)
{
	UE_LOG(LogSTDBMultiplayerSubsystem, Log, TEXT("HandleCoreSessionReady: Connection '%s', GameInstance=%s"),
		*ConnectionName, GetGameInstance() ? *GetGameInstance()->GetName() : TEXT("null"));

	CachedConnectionName = ConnectionName;

	USTDBConnectionManager* ConnMgr = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
	if (!ConnMgr)
	{
		UE_LOG(LogSTDBMultiplayerSubsystem, Error, TEXT("HandleCoreSessionReady: ConnectionManager not available"));
		return;
	}

	UTmpDbConnection* CurrentMp = ConnMgr->GetMultiplayerConnection(ConnectionName);
	if (!CurrentMp)
	{
		UE_LOG(LogSTDBMultiplayerSubsystem, Error, TEXT("HandleCoreSessionReady: MP connection not available for '%s'"), *ConnectionName);
		return;
	}

	// If HardReattachMp is driving recovery on a fresh MP socket, it owns the
	// re-subscribe flow (Phase 1 + Phase 2 + RegisterPresence + optional EnterSession).
	// Don't double-subscribe here — doing so would create duplicate subscriptions
	// on the new socket and race with the reattach's own applied callbacks.
	//
	// EXCEPTION: if the connection the reattach is waiting on has itself been
	// replaced (e.g. a token refresh landed mid-reattach), its applied-callbacks
	// live on a dead socket and will never fire — the flag would stay latched
	// forever and every future session-ready would be skipped. Restart the
	// reattach on the current connection instead.
	if (bHardReattachInProgress)
	{
		if (CurrentMp != MpConnection)
		{
			UE_LOG(LogSTDBMultiplayerSubsystem, Log,
				TEXT("HandleCoreSessionReady: MP connection replaced while HardReattach in flight — restarting HardReattachMp."));
			HardReattachMp();
		}
		else
		{
			UE_LOG(LogSTDBMultiplayerSubsystem, Log,
				TEXT("HandleCoreSessionReady: HardReattach in progress — skipping subscribe flow."));
		}
		return;
	}

	// Token-refresh reconnects replace every module connection with a new
	// UTmpDbConnection on a new socket WITHOUT a tracked module-disconnect, so
	// HandleModuleTransportReconnected never fires on that path. Our Phase-1
	// subscription handle then belongs to the dead connection: presence /
	// participant deltas silently stop while Phase 2 (re-asserted below on the
	// fresh connection) keeps working. Detect the swap by object identity and
	// rebuild MP state exactly like a tracked fresh-socket reconnect.
	if (MpSubscriptionHandle && MpConnection && CurrentMp != MpConnection)
	{
		UE_LOG(LogSTDBMultiplayerSubsystem, Log,
			TEXT("HandleCoreSessionReady: MP connection object replaced (untracked reconnect, e.g. token refresh) — running HardReattachMp."));
		HardReattachMp();
		return;
	}

	MpConnection = CurrentMp;
	BindReducerErrorLogging();

	// Already bound (e.g., SessionReady re-broadcast after a module reconnect we've
	// already handled). Phase 1 (presence / discovery) is intact, so don't rebuild it.
	//
	// BUT the Phase-1 flags do NOT prove Phase 2 (session-scoped data: chat, avatar,
	// focus, commands) is still healthy. A core reconnect can leave Phase 1 bound while
	// the session-scoped subscription silently goes stale — which strands CHAT (delivered
	// via the my_chat_messages view) while COMMANDS keep arriving (their subscription is a
	// literal `WHERE session_id=<id>` query, immune to view/membership state). Symptom:
	// new chat rows land in the DB but never reach the client, yet fly-to / highlight
	// still work.
	//
	// So when Phase 1 is already bound, still re-assert Phase 2 for the active session.
	// SubscribeToSessionData tears down + rebuilds idempotently, and its
	// HandleSessionDataApplied re-binds the session-scoped callbacks and re-sets the chat
	// widget's active session — recovering chat after a reconnect.
	if (MpSubscriptionHandle && bRemoteSubscriptionsBound)
	{
		if (SessionId != 0)
		{
			UE_LOG(LogSTDBMultiplayerSubsystem, Log,
				TEXT("HandleCoreSessionReady: reconnect — presence subscription intact; re-subscribing session-scoped data (chat/avatar/focus/commands) for session_id=%llu to recover chat."),
				SessionId);
			SubscribeToSessionData(SessionId);
		}
		else
		{
			UE_LOG(LogSTDBMultiplayerSubsystem, Log,
				TEXT("HandleCoreSessionReady: reconnect — presence subscription intact and no active session (SessionId=0); nothing to re-subscribe."));
		}
		return;
	}

	SetupMpSubscription();
}

void USTDBMultiplayerSubsystem::HandleModuleTransportReconnected(const FString& ConnectionName, ESTDBModuleKind Module)
{
	if (Module != ESTDBModuleKind::Multiplayer)
	{
		return;
	}

	if (!CachedConnectionName.IsEmpty() && ConnectionName != CachedConnectionName)
	{
		UE_LOG(LogSTDBMultiplayerSubsystem, Log,
			TEXT("HandleModuleTransportReconnected: Ignoring MP reconnect for '%s' (active='%s')"),
			*ConnectionName, *CachedConnectionName);
		return;
	}

	UE_LOG(LogSTDBMultiplayerSubsystem, Log,
		TEXT("HandleModuleTransportReconnected: MP fresh-socket reconnect for '%s' — running HardReattachMp."),
		*ConnectionName);

	CachedConnectionName = ConnectionName;
	HardReattachMp();
}

void USTDBMultiplayerSubsystem::HardReattachMp()
{
	UE_LOG(LogSTDBMultiplayerSubsystem, Log,
		TEXT("HardReattachMp: Rebuilding MP state on fresh socket. PreservedSessionId=%llu, PrevPresenceId=%llu"),
		SessionId, PresenceId);

	bHardReattachInProgress = true;

	// Preserve the session we were in before the drop. Re-registration in
	// register_presence resets active_session_id to the default session, so we
	// need to re-issue enter_session once presence comes back.
	PendingReattachSessionId = SessionId;

	// Resolve the fresh MP connection (a new UTmpDbConnection object on the new socket).
	USTDBConnectionManager* ConnMgr = GEngine ? GEngine->GetEngineSubsystem<USTDBConnectionManager>() : nullptr;
	UTmpDbConnection* FreshMp = ConnMgr ? ConnMgr->GetMultiplayerConnection(CachedConnectionName) : nullptr;
	if (!FreshMp)
	{
		UE_LOG(LogSTDBMultiplayerSubsystem, Error,
			TEXT("HardReattachMp: Could not resolve fresh MP connection for '%s'."), *CachedConnectionName);
		bHardReattachInProgress = false;
		return;
	}

	// Drop stale subscription handles without Unsubscribe — the old socket is gone,
	// calling Unsubscribe would attempt to send on a dead connection.
	MpSubscriptionHandle = nullptr;
	SessionDataSubscriptionHandle = nullptr;
	UserTokenRequestSubscriptionHandle = nullptr;
	ScopePeersSubscriptionHandle = nullptr;
	ScopePeerAppsSubscriptionHandle = nullptr;
	ChatRoomCommandsSubscriptionHandle = nullptr;
	// The roster comes back with the fresh socket's my_scope_peers (RefreshProjectPeers
	// diffs it against the sets kept here).
	bScopePeersApplied = false;

	// Unbind any table callbacks we might still have attached to the old Db proxies.
	// RemoveAll is a no-op if nothing is bound; harmless on the new Db as well since
	// we'll re-bind from SetupRemotePlayerTracking below.
	if (MpConnection && MpConnection->Db)
	{
		if (MpConnection->Db->PresenceState)
		{
			MpConnection->Db->PresenceState->OnInsert.RemoveAll(this);
			MpConnection->Db->PresenceState->OnUpdate.RemoveAll(this);
			MpConnection->Db->PresenceState->OnDelete.RemoveAll(this);
		}
		if (MpConnection->Db->PresenceClient)
		{
			MpConnection->Db->PresenceClient->OnInsert.RemoveAll(this);
			MpConnection->Db->PresenceClient->OnDelete.RemoveAll(this);
		}
		if (MpConnection->Db->MyAvatarStates)
		{
			MpConnection->Db->MyAvatarStates->OnInsert.RemoveAll(this);
			MpConnection->Db->MyAvatarStates->OnUpdate.RemoveAll(this);
		}
		if (MpConnection->Db->PlayerCommandEvent)
		{
			MpConnection->Db->PlayerCommandEvent->OnInsert.RemoveAll(this);
		}
		if (MpConnection->Db->MyPlayerFocuses)
		{
			MpConnection->Db->MyPlayerFocuses->OnInsert.RemoveAll(this);
			MpConnection->Db->MyPlayerFocuses->OnUpdate.RemoveAll(this);
			MpConnection->Db->MyPlayerFocuses->OnDelete.RemoveAll(this);
		}
		if (MpConnection->Db->MySessions)
		{
			MpConnection->Db->MySessions->OnInsert.RemoveAll(this);
		}
		if (MpConnection->Db->DiscoverableSessions)
		{
			MpConnection->Db->DiscoverableSessions->OnInsert.RemoveAll(this);
		}
		if (MpConnection->Db->UserTokenRequestEvent)
		{
			MpConnection->Db->UserTokenRequestEvent->OnInsert.RemoveAll(this);
		}
		if (MpConnection->Db->MyScopePeers)
		{
			MpConnection->Db->MyScopePeers->OnInsert.RemoveAll(this);
			MpConnection->Db->MyScopePeers->OnUpdate.RemoveAll(this);
			MpConnection->Db->MyScopePeers->OnDelete.RemoveAll(this);
		}
		if (MpConnection->Db->MyScopePeerApps)
		{
			MpConnection->Db->MyScopePeerApps->OnInsert.RemoveAll(this);
			MpConnection->Db->MyScopePeerApps->OnUpdate.RemoveAll(this);
			MpConnection->Db->MyScopePeerApps->OnDelete.RemoveAll(this);
		}
	}

	// Reset guards so SetupMpSubscription / SetupRemotePlayerTracking run from scratch.
	bRemoteSubscriptionsBound = false;
	bPlayerFocusBound = false;
	bSessionDataSubscribed = false;
	bPresenceReady = false;

	// Despawn pawns + clear session-scoped caches. RemotePlayers map is kept so we
	// can diff against the fresh presence scan in ReconcileRemotePlayersFromPresenceScan.
	DespawnAllRemotePawns();
	InterpolationBuffers.Empty();
	PlayerSelections.Empty();
	LastSyncedTwinIds.Empty();
	// PresenceClient binding gets re-seeded in SetupRemotePlayerTracking on the fresh socket.
	UnrealClientsByPresence.Empty();

	// Stop polling timers that may still be active from before the drop.
	if (UWorld* World = GetTickingWorld(GetGameInstance()))
	{
		World->GetTimerManager().ClearTimer(PresenceCheckTimer);
	}

	// Swap to the fresh connection and start Phase 1 over.
	MpConnection = FreshMp;
	BindReducerErrorLogging();

	// Guard against sending subscribe frames on a socket the SDK hasn't fully
	// attached its Db bindings to yet. If IsActive is false, defer one tick.
	if (!MpConnection->IsActive())
	{
		UE_LOG(LogSTDBMultiplayerSubsystem, Log,
			TEXT("HardReattachMp: Fresh MP connection not active yet — deferring subscribe."));
		if (UWorld* World = GetTickingWorld(GetGameInstance()))
		{
			World->GetTimerManager().SetTimerForNextTick(
				FTimerDelegate::CreateUObject(this, &USTDBMultiplayerSubsystem::SetupMpSubscription));
			return;
		}
	}

	SetupMpSubscription();
}

void USTDBMultiplayerSubsystem::HandleCoreSessionDisconnected(const FString& ConnectionName)
{
	if (ConnectionName != CachedConnectionName)
	{
		return;
	}

	UE_LOG(LogSTDBMultiplayerSubsystem, Log, TEXT("HandleCoreSessionDisconnected: '%s'"), *ConnectionName);

	// Try to leave the MP session gracefully
	if (bPresenceReady && MpConnection && MpConnection->IsActive())
	{
		MpConnection->Reducers->LeaveSession(PresenceId);
		UE_LOG(LogSTDBMultiplayerSubsystem, Log, TEXT("HandleCoreSessionDisconnected: Called LeaveSession for PresenceId=%llu"), PresenceId);
	}

	CleanupMultiplayer();
	OnMultiplayerDisconnected.Broadcast();
}

// -----  Internal Flow  -----

void USTDBMultiplayerSubsystem::SetupMpSubscription()
{
	if (!MpConnection)
	{
		return;
	}

	// Guard: don't create duplicate Phase 1 subscriptions (e.g. on Degraded→Ready re-entry)
	if (MpSubscriptionHandle)
	{
		UE_LOG(LogSTDBMultiplayerSubsystem, Log, TEXT("SetupMpSubscription: Phase 1 subscription already active, skipping."));
		return;
	}

	// Phase 1: Discovery — always active.
	// Presence is org-wide (public). Sessions discovered via view.
	// Session-scoped data (avatar, focus, chat, commands) subscribes in Phase 2.
	// presence_client is public and per-connection — needed to tell whether each
	// remote presence has an active Unreal client (gates avatar pawn spawning).
	TArray<FString> Queries;
	Queries.Add(TEXT("SELECT * FROM presence_state"));
	Queries.Add(TEXT("SELECT * FROM presence_client"));
	Queries.Add(TEXT("SELECT * FROM discoverable_sessions"));
	Queries.Add(TEXT("SELECT * FROM my_sessions"));
	Queries.Add(TEXT("SELECT * FROM my_session_participants"));

	UTmpSubscriptionBuilder* SubBuilder = MpConnection->SubscriptionBuilder();

	// Wait for subscription to be applied before calling register_presence.
	// Using a fixed timer was causing a race condition: if the subscription
	// took longer than 0.5s, register_presence would create a presence row before
	// the client could see it, and the 30s heartbeat cleanup would mark it stale.
	FTmpOnSubscriptionApplied OnApplied;
	OnApplied.BindDynamic(this, &USTDBMultiplayerSubsystem::HandleMpSubscriptionApplied);

	FTmpOnSubscriptionError OnError;
	OnError.BindDynamic(this, &USTDBMultiplayerSubsystem::HandleMpSubscriptionError);

	SubBuilder->OnApplied(OnApplied);
	SubBuilder->OnError(OnError);

	MpSubscriptionHandle = SubBuilder->Subscribe(Queries);

	UE_LOG(LogSTDBMultiplayerSubsystem, Log, TEXT("SetupMpSubscription: Subscribed (project '%s'). Waiting for OnApplied before joining."), *CachedConnectionName);

	SubscribeUserTokenRequests();
	SubscribeScopePeers();
	SubscribeScopePeerApps();
	SubscribeChatRoomCommands(); // after a reattach the room is still known
}

void USTDBMultiplayerSubsystem::SubscribeScopePeers()
{
	if (!MpConnection || ScopePeersSubscriptionHandle)
	{
		return;
	}

	FTmpOnSubscriptionApplied OnApplied;
	OnApplied.BindDynamic(this, &USTDBMultiplayerSubsystem::HandleScopePeersApplied);
	FTmpOnSubscriptionError OnError;
	OnError.BindDynamic(this, &USTDBMultiplayerSubsystem::HandleScopePeersError);

	UTmpSubscriptionBuilder* SubBuilder = MpConnection->SubscriptionBuilder();
	SubBuilder->OnApplied(OnApplied);
	SubBuilder->OnError(OnError);
	ScopePeersSubscriptionHandle = SubBuilder->Subscribe({ TEXT("SELECT * FROM my_scope_peers") });
}

void USTDBMultiplayerSubsystem::HandleScopePeersApplied(FTmpSubscriptionEventContext Context)
{
	if (MpConnection && MpConnection->Db && MpConnection->Db->MyScopePeers)
	{
		MpConnection->Db->MyScopePeers->OnInsert.AddUniqueDynamic(this, &USTDBMultiplayerSubsystem::HandleScopePeerInsert);
		MpConnection->Db->MyScopePeers->OnUpdate.AddUniqueDynamic(this, &USTDBMultiplayerSubsystem::HandleScopePeerUpdate);
		MpConnection->Db->MyScopePeers->OnDelete.AddUniqueDynamic(this, &USTDBMultiplayerSubsystem::HandleScopePeerDelete);
	}
	bScopePeersApplied = true;
	UE_LOG(LogSTDBMultiplayerSubsystem, Log, TEXT("HandleScopePeersApplied: project roster available."));
	RefreshProjectPeers();
}

void USTDBMultiplayerSubsystem::HandleScopePeersError(FTmpErrorContext Context)
{
	// An {org}-mp that has not applied the update with the view: the lobby list and the
	// avatars stay org-wide until it does.
	UE_LOG(LogSTDBMultiplayerSubsystem, Warning,
		TEXT("HandleScopePeersError: no project roster (my_scope_peers), lists stay org-wide: %s"), *Context.Error);
}

void USTDBMultiplayerSubsystem::HandleScopePeerInsert(const FTmpEventContext& Context, const FTmpClientScopeType& NewRow)
{
	RefreshProjectPeers();
}

void USTDBMultiplayerSubsystem::HandleScopePeerUpdate(const FTmpEventContext& Context, const FTmpClientScopeType& OldRow, const FTmpClientScopeType& NewRow)
{
	RefreshProjectPeers();
}

void USTDBMultiplayerSubsystem::HandleScopePeerDelete(const FTmpEventContext& Context, const FTmpClientScopeType& DeletedRow)
{
	RefreshProjectPeers();
}

void USTDBMultiplayerSubsystem::PushClientApp()
{
	if (!MpConnection || !MpConnection->Reducers)
	{
		return;
	}
	// The app's display name from the manifest the launcher writes into the install root.
	// No manifest (the editor, a build not installed by the launcher) or no display_name
	// (an older launcher): no name at all, never a stand-in, so the list shows the client
	// kind alone. The server takes at most 40 characters. An older {org}-mp without the
	// reducer refuses it into HandleUnhandledReducerError, which changes nothing else.
	FString ManifestText;
	TSharedPtr<FJsonObject> Manifest;
	FString App;
	if (!FFileHelper::LoadFileToString(ManifestText, *FPaths::Combine(FPaths::RootDir(), TEXT(".turbotwin.json")))
		|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(ManifestText), Manifest) || !Manifest.IsValid()
		|| !Manifest->TryGetStringField(TEXT("display_name"), App))
	{
		return;
	}
	App.TrimStartAndEndInline();
	if (!App.IsEmpty())
	{
		MpConnection->Reducers->SetClientApp(App.Left(40));
	}
}

void USTDBMultiplayerSubsystem::SubscribeScopePeerApps()
{
	if (!MpConnection || ScopePeerAppsSubscriptionHandle)
	{
		return;
	}

	FTmpOnSubscriptionApplied OnApplied;
	OnApplied.BindDynamic(this, &USTDBMultiplayerSubsystem::HandleScopePeerAppsApplied);
	FTmpOnSubscriptionError OnError;
	OnError.BindDynamic(this, &USTDBMultiplayerSubsystem::HandleScopePeerAppsError);

	UTmpSubscriptionBuilder* SubBuilder = MpConnection->SubscriptionBuilder();
	SubBuilder->OnApplied(OnApplied);
	SubBuilder->OnError(OnError);
	ScopePeerAppsSubscriptionHandle = SubBuilder->Subscribe({ TEXT("SELECT * FROM my_scope_peer_apps") });
}

void USTDBMultiplayerSubsystem::HandleScopePeerAppsApplied(FTmpSubscriptionEventContext Context)
{
	if (MpConnection && MpConnection->Db && MpConnection->Db->MyScopePeerApps)
	{
		MpConnection->Db->MyScopePeerApps->OnInsert.AddUniqueDynamic(this, &USTDBMultiplayerSubsystem::HandleScopePeerAppInsert);
		MpConnection->Db->MyScopePeerApps->OnUpdate.AddUniqueDynamic(this, &USTDBMultiplayerSubsystem::HandleScopePeerAppUpdate);
		MpConnection->Db->MyScopePeerApps->OnDelete.AddUniqueDynamic(this, &USTDBMultiplayerSubsystem::HandleScopePeerAppDelete);
	}
	RefreshProjectPeers();
}

void USTDBMultiplayerSubsystem::HandleScopePeerAppsError(FTmpErrorContext Context)
{
	// An {org}-mp that has not applied the update with the view: lists show no app names.
	UE_LOG(LogSTDBMultiplayerSubsystem, Log,
		TEXT("HandleScopePeerAppsError: no app names (my_scope_peer_apps): %s"), *Context.Error);
}

void USTDBMultiplayerSubsystem::HandleScopePeerAppInsert(const FTmpEventContext& Context, const FTmpClientAppType& NewRow)
{
	RefreshProjectPeers();
}

void USTDBMultiplayerSubsystem::HandleScopePeerAppUpdate(const FTmpEventContext& Context, const FTmpClientAppType& OldRow, const FTmpClientAppType& NewRow)
{
	RefreshProjectPeers();
}

void USTDBMultiplayerSubsystem::HandleScopePeerAppDelete(const FTmpEventContext& Context, const FTmpClientAppType& DeletedRow)
{
	RefreshProjectPeers();
}

TArray<FString> USTDBMultiplayerSubsystem::GetClientAppsInCurrentRoom(uint64 InPresenceId, ETmpClientTypeType ClientType) const
{
	TArray<FString> Apps;
	const auto* Names = IsProjectLobby() ? ProjectAppNames.Find(InPresenceId) : nullptr;
	if (Names)
	{
		for (const TPair<ETmpClientTypeType, FString>& Name : *Names)
		{
			if (Name.Key == ClientType)
			{
				Apps.Add(Name.Value);
			}
		}
	}
	return Apps;
}

bool USTDBMultiplayerSubsystem::IsProjectRosterActive() const
{
	// Only once the room answered: a join whose answer was lost (the SDK drops pending
	// procedure callbacks when the org socket closes) must not leave the lobby empty.
	// And only once this socket's own row is in it: until set_client_scope lands the view
	// lists nobody, which would hide everyone for a moment and despawn their pawns.
	return bScopePeersApplied && !ProjectChatScope.IsEmpty() && ProjectPresenceIds.Contains(PresenceId);
}

void USTDBMultiplayerSubsystem::RespawnRemotePawns()
{
	for (auto It = SpawnedRemotePawns.CreateIterator(); It; ++It)
	{
		if (!IsValid(It->Value.Get()))
		{
			It.RemoveCurrent();
		}
	}
	ApplyPawnRoomScope();
}

bool USTDBMultiplayerSubsystem::IsProjectLobby() const
{
	return SessionId != 0 && SessionId == DefaultSessionId && IsProjectRosterActive();
}

bool USTDBMultiplayerSubsystem::IsInCurrentRoom(uint64 InPresenceId) const
{
	return !IsProjectLobby() || ProjectPresenceIds.Contains(InPresenceId);
}

bool USTDBMultiplayerSubsystem::HasUnrealClientInCurrentRoom(uint64 InPresenceId) const
{
	return IsProjectLobby() ? ProjectUnrealPresenceIds.Contains(InPresenceId) : HasUnrealClient(InPresenceId);
}

TArray<ETmpClientTypeType> USTDBMultiplayerSubsystem::GetClientTypesInCurrentRoom(uint64 InPresenceId) const
{
	TArray<ETmpClientTypeType> Types;
	if (IsProjectLobby())
	{
		if (ProjectUnrealPresenceIds.Contains(InPresenceId))
		{
			Types.Add(ETmpClientTypeType::UnrealClient);
		}
		if (ProjectWebPresenceIds.Contains(InPresenceId))
		{
			Types.Add(ETmpClientTypeType::Webclient);
		}
		return Types;
	}
	if (HasUnrealClient(InPresenceId))
	{
		Types.Add(ETmpClientTypeType::UnrealClient);
	}
	else if (MpConnection && MpConnection->Db && MpConnection->Db->PresenceState)
	{
		const FTmpPresenceStateType Presence = MpConnection->Db->PresenceState->PresenceId->Find(InPresenceId);
		if (Presence.PresenceId == InPresenceId)
		{
			Types.Add(Presence.ClientType);
		}
	}
	return Types;
}

void USTDBMultiplayerSubsystem::RefreshProjectPeers()
{
	// The cache holds every project room this user ever joined; keep this project's rows.
	// The SDK fills every table's cache before any callback of a transaction, so the
	// presence and client rows a peer socket's row depends on are already here.
	TSet<uint64> Peers;
	TSet<uint64> UnrealPeers;
	TSet<uint64> WebPeers;
	decltype(ProjectAppNames) AppNames;
	if (!ProjectChatScope.IsEmpty() && MpConnection && MpConnection->Db && MpConnection->Db->MyScopePeers
		&& MpConnection->Db->PresenceState && MpConnection->Db->PresenceClient)
	{
		for (const FTmpClientScopeType& Row : MpConnection->Db->MyScopePeers->Iter())
		{
			if (Row.Scope != ProjectChatScope)
			{
				continue;
			}
			// The view does not read presence_client (a heartbeat must not re-run it), so a
			// socket the stale sweep took offline is skipped here, until it registers again.
			const FTmpPresenceClientType Client = MpConnection->Db->PresenceClient->ConnectionId->Find(Row.ConnectionId);
			const FTmpPresenceStateType Presence = MpConnection->Db->PresenceState->UserIdentity->Find(Row.UserIdentity);
			if (Client.PresenceId == 0 || Presence.PresenceId == 0)
			{
				continue;
			}
			Peers.Add(Presence.PresenceId);
			// Per socket: a user's Unreal client in another project does not count here.
			if (Client.ClientType == ETmpClientTypeType::UnrealClient)
			{
				UnrealPeers.Add(Presence.PresenceId);
			}
			else if (Client.ClientType == ETmpClientTypeType::Webclient)
			{
				WebPeers.Add(Presence.PresenceId);
			}
			// The socket's app name (set_client_app), for the hover on its kind's icon. None on a
			// server without my_scope_peer_apps: that subscription failed and the view stays empty.
			if (MpConnection->Db->MyScopePeerApps)
			{
				const FTmpClientAppType App = MpConnection->Db->MyScopePeerApps->ConnectionId->Find(Row.ConnectionId);
				if (!App.App.IsEmpty())
				{
					AppNames.FindOrAdd(Presence.PresenceId).AddUnique(TPair<ETmpClientTypeType, FString>(Client.ClientType, App.App));
				}
			}
		}
	}

	// The names take part, so a socket that leaves while its presence stays (another socket of
	// the same kind) still rebuilds the lists. Arrays follow Iter() order: a reorder only costs
	// one extra rebuild.
	auto SameSet = [](const TSet<uint64>& A, const TSet<uint64>& B) { return A.Num() == B.Num() && A.Includes(B); };
	const bool bSetsChanged = !SameSet(Peers, ProjectPresenceIds) || !SameSet(UnrealPeers, ProjectUnrealPresenceIds)
		|| !SameSet(WebPeers, ProjectWebPresenceIds) || !AppNames.OrderIndependentCompareEqual(ProjectAppNames);
	if (bSetsChanged)
	{
		ProjectPresenceIds = MoveTemp(Peers);
		ProjectUnrealPresenceIds = MoveTemp(UnrealPeers);
		ProjectWebPresenceIds = MoveTemp(WebPeers);
		ProjectAppNames = MoveTemp(AppNames);
	}
	const bool bActive = IsProjectRosterActive(); // reads the sets just stored
	if (!bSetsChanged && bActive == bProjectRosterWasActive)
	{
		return;
	}
	bProjectRosterWasActive = bActive;

	UE_LOG(LogSTDBMultiplayerSubsystem, Log, TEXT("RefreshProjectPeers: roster %s, %d in '%s' (%d Unreal)."),
		bActive ? TEXT("active") : TEXT("inactive"), ProjectPresenceIds.Num(), *ProjectChatScope, ProjectUnrealPresenceIds.Num());

	ApplyPawnRoomScope();
	OnRemotePlayerListChanged.Broadcast();
}

void USTDBMultiplayerSubsystem::ApplyPawnRoomScope()
{
	TArray<uint64> Spawned;
	SpawnedRemotePawns.GetKeys(Spawned);
	for (const uint64 Id : Spawned)
	{
		if (!HasUnrealClientInCurrentRoom(Id))
		{
			DespawnRemotePawn(Id);
		}
	}

	// my_avatar_states holds the active session's rows only; the session check mirrors the
	// other spawn paths. SpawnRemotePawn refuses anyone outside the room.
	if (!MpConnection || !MpConnection->Db || !MpConnection->Db->MyAvatarStates)
	{
		return;
	}
	for (const FTmpAvatarStateType& Avatar : MpConnection->Db->MyAvatarStates->Iter())
	{
		if ((SessionId != 0 && Avatar.SessionId != SessionId) || SpawnedRemotePawns.Contains(Avatar.PresenceId)
			|| !HasUnrealClientInCurrentRoom(Avatar.PresenceId))
		{
			continue;
		}
		FMultiplayerRemotePlayerInfo* Info = RemotePlayers.Find(Avatar.PresenceId);
		if (!Info)
		{
			continue;
		}
		Info->Position = FVector(Avatar.PositionX, Avatar.PositionY, Avatar.PositionZ);
		Info->Rotation = FRotator(Avatar.RotationPitch, Avatar.RotationYaw, Avatar.RotationRoll);
		SpawnRemotePawn(Avatar.PresenceId);
	}
}

void USTDBMultiplayerSubsystem::PushClientScope()
{
	if (ProjectChatScope.IsEmpty() || !MpConnection || !MpConnection->Reducers)
	{
		return;
	}
	// Rejections (an older {org}-mp without the reducer) reach HandleUnhandledReducerError.
	MpConnection->Reducers->SetClientScope(FStdbMultiplayerModuleBindingsOptionalString(ProjectChatScope));
}

void USTDBMultiplayerSubsystem::SubscribeUserTokenRequests()
{
	if (!MpConnection || UserTokenRequestSubscriptionHandle)
	{
		return;
	}

	// The identity arrives with the server's first message, which can still be in
	// flight here on a fresh reattach socket. HandleMpSubscriptionApplied calls
	// this again, by which point it is always set.
	FSpacetimeDBIdentity OwnIdentity;
	if (!MpConnection->TryGetIdentity(OwnIdentity))
	{
		UE_LOG(LogSTDBMultiplayerSubsystem, Log, TEXT("SubscribeUserTokenRequests: identity not known yet, retrying once Phase 1 applies."));
		return;
	}

	// Event tables are not reachable through views, so filter the table directly.
	// ToHex() carries a 0x prefix; strip it for the x'..' literal.
	FString IdentityHex = OwnIdentity.ToHex();
	IdentityHex.RemoveFromStart(TEXT("0x"));

	FTmpOnSubscriptionError OnError;
	OnError.BindDynamic(this, &USTDBMultiplayerSubsystem::HandleUserTokenRequestSubscriptionError);

	UTmpSubscriptionBuilder* SubBuilder = MpConnection->SubscriptionBuilder();
	SubBuilder->OnError(OnError);
	UserTokenRequestSubscriptionHandle = SubBuilder->Subscribe(
		{ FString::Printf(TEXT("SELECT * FROM user_token_request_event WHERE user_identity = x'%s'"), *IdentityHex) });

	UE_LOG(LogSTDBMultiplayerSubsystem, Log, TEXT("SubscribeUserTokenRequests: Subscribed to user token requests."));
}

void USTDBMultiplayerSubsystem::HandleUserTokenRequestSubscriptionError(FTmpErrorContext Context)
{
	UE_LOG(LogSTDBMultiplayerSubsystem, Error, TEXT("HandleUserTokenRequestSubscriptionError: user token request subscription FAILED: %s"), *Context.Error);
}

bool USTDBMultiplayerSubsystem::ShouldAnswerUserTokenRequest(const FTmpUserTokenRequestEventType& Request,
	const FSpacetimeDBIdentity& OwnIdentity, const FString& Token,
	int64 TokenExpiresAtUnix, int64 NowUnix, FString& OutReason)
{
	OutReason.Empty();
	if (Request.UserIdentity != OwnIdentity)
	{
		OutReason = TEXT("addressed to another identity");
	}
	else if (Token.IsEmpty())
	{
		OutReason = TEXT("no WorkOS token available");
	}
	else if (TokenExpiresAtUnix <= NowUnix)
	{
		OutReason = TEXT("WorkOS token missing expiry or already expired");
	}
	return OutReason.IsEmpty();
}

void USTDBMultiplayerSubsystem::HandleUserTokenRequestInsert(const FTmpEventContext& Context, const FTmpUserTokenRequestEventType& NewRow)
{
	if (!MpConnection || !MpConnection->Reducers)
	{
		return;
	}

	// Every audience is answered: the module only lets agents request, and only
	// for a session participant with a connected presence.
	UWorkOSAuthSubsystem* AuthSub = GEngine ? GEngine->GetEngineSubsystem<UWorkOSAuthSubsystem>() : nullptr;
	const UWorkOSAuthToken* AuthToken = AuthSub ? AuthSub->GetToken() : nullptr;
	const FString Token = AuthToken ? AuthToken->GetIdToken() : FString();
	const int64 ExpiresAt = AuthToken ? AuthToken->GetTokenData().ExpiresAt : 0;

	FString Reason;
	if (!ShouldAnswerUserTokenRequest(NewRow, LocalIdentity, Token, ExpiresAt, FDateTime::UtcNow().ToUnixTimestamp(), Reason))
	{
		UE_LOG(LogSTDBMultiplayerSubsystem, Warning,
			TEXT("HandleUserTokenRequestInsert: not answering token request (audience=%s, request=%llu): %s"),
			*NewRow.Audience, NewRow.RequestId, *Reason);
		return;
	}

	// Never log the token value.
	UE_LOG(LogSTDBMultiplayerSubsystem, Log,
		TEXT("HandleUserTokenRequestInsert: answering token request (audience=%s, request=%llu)"),
		*NewRow.Audience, NewRow.RequestId);

	MpConnection->Reducers->GrantUserToken(
		NewRow.AgentIdentity, NewRow.Audience, Token, static_cast<uint64>(ExpiresAt) * 1000, NewRow.RequestId);
}

void USTDBMultiplayerSubsystem::HandleGrantUserTokenResult(const FTmpReducerEventContext& Context,
	const FSpacetimeDBIdentity& AgentIdentity, const FString& Audience, const FString& AccessToken,
	uint64 ExpiresAtMs, uint64 RequestId)
{
	// Binding this handler takes grant_user_token out of HandleUnhandledReducerError,
	// so log the failure here. AccessToken is never logged.
	if (!Context.Event.Status.IsFailed())
	{
		return;
	}

	UE_LOG(LogSTDBMultiplayerSubsystem, Warning,
		TEXT("HandleGrantUserTokenResult: grant_user_token REJECTED (audience=%s, request=%llu): %s"),
		*Audience, RequestId, *Context.Event.Status.GetAsFailed());
}

void USTDBMultiplayerSubsystem::HandleHeartbeatResult(const FTmpReducerEventContext& Context, uint64 InPresenceId)
{
	// Binding this handler takes heartbeat out of HandleUnhandledReducerError, so log the failure here.
	if (!Context.Event.Status.IsFailed())
	{
		return;
	}

	const FString Reason = Context.Event.Status.GetAsFailed();
	UE_LOG(LogSTDBMultiplayerSubsystem, Warning,
		TEXT("HandleHeartbeatResult: heartbeat REJECTED for presence %llu: %s"), InPresenceId, *Reason);

	// The server swept this socket's presence_client row (a game-thread stall past its 30 s limit, say)
	// and no longer revives the presence without one. Register again; if that resets the session, the
	// next SendHeartbeat reconcile re-enters this client's own.
	if (Reason.Contains(TEXT("not registered")) && bPresenceReady && !bHardReattachInProgress)
	{
		RegisterPresenceOnServer();
	}
}

void USTDBMultiplayerSubsystem::HandleMpSubscriptionApplied(FTmpSubscriptionEventContext Context)
{
	UE_LOG(LogSTDBMultiplayerSubsystem, Log, TEXT("HandleMpSubscriptionApplied: MP subscription applied — calling JoinMpSession."));
	// No-op when SetupMpSubscription already opened it.
	SubscribeUserTokenRequests();
	JoinMpSession();
}

void USTDBMultiplayerSubsystem::HandleMpSubscriptionError(FTmpErrorContext Context)
{
	UE_LOG(LogSTDBMultiplayerSubsystem, Error, TEXT("HandleMpSubscriptionError: MP subscription FAILED: %s"), *Context.Error);
}

void USTDBMultiplayerSubsystem::JoinMpSession()
{
	if (!MpConnection || !MpConnection->IsActive())
	{
		UE_LOG(LogSTDBMultiplayerSubsystem, Error, TEXT("JoinMpSession: MP connection not active"));
		return;
	}

	RegisterPresenceOnServer();

	// Start polling for our presence row to appear
	UWorld* World = GetTickingWorld(GetGameInstance());
	UE_LOG(LogSTDBMultiplayerSubsystem, Log, TEXT("JoinMpSession: GetTickingWorld=%s for CheckForPresence timer"),
		World ? *World->GetName() : TEXT("null"));
	if (World)
	{
		World->GetTimerManager().SetTimer(
			PresenceCheckTimer,
			FTimerDelegate::CreateUObject(this, &USTDBMultiplayerSubsystem::CheckForPresence),
			0.2f, // Check every 200ms
			true   // Repeating
		);
	}
	else
	{
		UE_LOG(LogSTDBMultiplayerSubsystem, Warning, TEXT("JoinMpSession: No ticking world! CheckForPresence will not run."));
	}
}

void USTDBMultiplayerSubsystem::RegisterPresenceOnServer()
{
	// Resolve display name from WorkOS auth token
	FString DisplayName;
	if (UWorkOSAuthSubsystem* AuthSub = GEngine->GetEngineSubsystem<UWorkOSAuthSubsystem>())
	{
		if (UWorkOSAuthToken* Token = AuthSub->GetToken())
		{
			DisplayName = Token->GetName();
			if (DisplayName.IsEmpty())
			{
				DisplayName = Token->GetEmail();
			}
		}
	}

	// Fallback to identity hex prefix
	if (DisplayName.IsEmpty())
	{
		FSpacetimeDBIdentity Identity;
		if (MpConnection->TryGetIdentity(Identity))
		{
			DisplayName = FString::Printf(TEXT("User-%s"), *Identity.ToHex().Left(8));
		}
		else
		{
			DisplayName = TEXT("Unknown");
		}
	}

	// Empty optionals for server-defaulted fields
	FStdbMultiplayerModuleBindingsOptionalString EmptyOptionalString;
	FStdbMultiplayerModuleBindingsOptionalString EmptyAgentType;
	FStdbMultiplayerModuleBindingsOptionalString EmptyAssociatedTwinId;

	// Register presence — org-wide, no project/scope parameter.
	MpConnection->Reducers->RegisterPresence(
		DisplayName,                            // DisplayName
		EmptyOptionalString,                    // AvatarColor (server picks)
		ETmpClientTypeType::UnrealClient,       // ClientType
		TEXT("1.0"),                            // ClientVersion
		ETmpActorTypeType::Player,              // ActorType
		EmptyAgentType,                         // AgentType (not an agent)
		EmptyAssociatedTwinId                   // AssociatedTwinId
	);

	UE_LOG(LogSTDBMultiplayerSubsystem, Log, TEXT("RegisterPresenceOnServer: Called register_presence as '%s'"), *DisplayName);
}

void USTDBMultiplayerSubsystem::CheckForPresence()
{
	if (!MpConnection || !MpConnection->Db || !MpConnection->Db->PresenceState)
	{
		return;
	}

	// Find our presence by identity (presence is org-wide, no project_id filter)
	FSpacetimeDBIdentity OurIdentity;
	if (!MpConnection->TryGetIdentity(OurIdentity))
	{
		return;
	}

	// user_identity is a unique index; Find returns a default row (PresenceId == 0) when absent
	const FTmpPresenceStateType OurPresence = MpConnection->Db->PresenceState->UserIdentity->Find(OurIdentity);
	const FTmpPresenceStateType* MatchedPresence = (OurPresence.PresenceId != 0 && OurPresence.IsConnected) ? &OurPresence : nullptr;

	if (!MatchedPresence)
	{
		// Presence row hasn't appeared yet, keep polling
		return;
	}

	PresenceId = MatchedPresence->PresenceId;
	CachedDisplayName = MatchedPresence->DisplayName;
	CachedAvatarColor = MatchedPresence->AvatarColor;

	if (MatchedPresence->ActiveSessionId.bHasValue)
	{
		SessionId = MatchedPresence->ActiveSessionId.Value;
		// Cache the ORG-WIDE default session so LeaveSession() can route back to free-roam.
		// Read it from the session list, not from the presence row: a
		// register_presence beside another live socket of the same user (a portal tab) keeps
		// the row's active session, so the row can still point at a managed session
		// here, and caching that made leaving a no-op. The row is the fallback
		// only when the lobby is not in discoverable_sessions yet.
		const uint64 Lobby = FindOrgLobbySessionId(MpConnection.Get());
		DefaultSessionId = Lobby != 0 ? Lobby : MatchedPresence->ActiveSessionId.Value;
	}

	// Chat is per-project: join this project's Default CHAT session so
	// `my_chat_messages` carries it. Membership only — it does not touch the
	// spatial session above. Access is checked by the ORG module, which is the
	// only database that can read `project_user` / `project.is_public`.
	JoinProjectChatSession();

	// Stop polling
	UWorld* World = GetTickingWorld(GetGameInstance());
	if (World)
	{
		World->GetTimerManager().ClearTimer(PresenceCheckTimer);
	}

	UE_LOG(LogSTDBMultiplayerSubsystem, Log, TEXT("CheckForPresence: Found presence. PresenceId=%llu, SessionId=%llu, Project='%s', DisplayName='%s'"),
		PresenceId, SessionId, *CachedConnectionName, *CachedDisplayName);

	OnPresenceEstablished();
}

void USTDBMultiplayerSubsystem::JoinProjectChatSession()
{
	if (CachedConnectionName.IsEmpty() || ProjectChatJoinRequested == CachedConnectionName)
	{
		return; // no project open, or already asked for this one
	}

	USTDBOrganizationSubsystem* Org = GEngine ? GEngine->GetEngineSubsystem<USTDBOrganizationSubsystem>() : nullptr;
	UTToDbConnection* OrgConn = Org ? Org->GetOrgConnection() : nullptr;
	if (!OrgConn || !OrgConn->Procedures)
	{
		// A direct project login opens no org connection, and only the org module can let us
		// into the room. Open one; its project list (HandleOrgProjectsUpdated) asks again.
		if (Org && Org->GetUserState() != EOrgUserState::Connecting)
		{
			UE_LOG(LogSTDBMultiplayerSubsystem, Log,
				TEXT("JoinProjectChatSession: no org connection, opening one for the project chat join."));
			Org->ConnectToOrgDBWithAuth(TurboTwinConfig::GetServerURL());
		}
		return;
	}

	// The org module keys the join by project_name; we hold the connection
	// PREFIX. Match through the same resolver that built the prefix so a
	// renamed / hand-published core DB still resolves.
	FString ProjectName;
	int32 ProjectId = 0;
	for (const FProjectAccess& Access : Org->GetAccessibleProjects())
	{
		if (Org->GetConnectionPrefixForProject(Access.Project.Id, Access.Project.ProjectName) == CachedConnectionName)
		{
			ProjectName = Access.Project.ProjectName;
			ProjectId = Access.Project.Id;
			break;
		}
	}
	if (ProjectName.IsEmpty())
	{
		UE_LOG(LogSTDBMultiplayerSubsystem, Warning,
			TEXT("JoinProjectChatSession: no accessible project matches prefix '%s' yet; asking again when the project list updates."),
			*CachedConnectionName);
		return;
	}

	ProjectChatJoinRequested = CachedConnectionName;
	ProjectChatJoinConnection = OrgConn;
	ProjectChatJoinProjectId = ProjectId;

	FTToOnJoinProjectSessionComplete Callback;
	Callback.BindDynamic(this, &USTDBMultiplayerSubsystem::HandleJoinProjectSessionResult);
	OrgConn->Procedures->JoinProjectSession(ProjectName, Callback);

	UE_LOG(LogSTDBMultiplayerSubsystem, Log,
		TEXT("JoinProjectChatSession: called join_project_session('%s')."), *ProjectName);
}

void USTDBMultiplayerSubsystem::HandleJoinProjectSessionResult(
	const FTToProcedureEventContext& Context,
	const FString& Result,
	bool bSuccess)
{
	// bSuccess is the transport; a refusal ("No access to this project") is a delivered
	// {success:false} envelope, so the envelope decides.
	TSharedPtr<FJsonObject> Root;
	const TSharedPtr<FJsonObject>* Data = nullptr;
	FString Scope;
	if (!bSuccess
		|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Result), Root) || !Root.IsValid()
		|| !Root->GetBoolField(TEXT("success"))
		|| !Root->TryGetObjectField(TEXT("data"), Data) || !Data
		|| !(*Data)->TryGetStringField(TEXT("scope"), Scope) || Scope.IsEmpty())
	{
		// No access, or the org module is down. No project chat then, and never the org
		// lobby in its place: a message typed in a project must not reach the whole org.
		// HandleOrgProjectsUpdated asks again. A refusal names no room, so a late one for a
		// closed project cannot be told apart: at worst the open project's join is asked twice.
		if (ProjectChatJoinRequested.IsEmpty())
		{
			return; // a cleanup ran while the call was in flight: nothing is pending
		}
		ProjectChatJoinRequested.Reset();
		UE_LOG(LogSTDBMultiplayerSubsystem, Warning,
			TEXT("join_project_session failed, no project chat until it succeeds: %s"), *Result);
		return;
	}

	// A project switch inside one round trip lets the old project's late answer land
	// here. Its room is not the open project's: dropped, or a message typed in the new
	// project would reach the old project's members. The open project's own join is
	// still in flight (or none is pending after a cleanup), so nothing else is needed.
	if (!IsJoinAnswerForProject(Scope, ProjectChatJoinProjectId))
	{
		UE_LOG(LogSTDBMultiplayerSubsystem, Log,
			TEXT("join_project_session: dropped a late answer for a project that is no longer open."));
		return;
	}
	ProjectChatScope = Scope;
	UE_LOG(LogSTDBMultiplayerSubsystem, Log, TEXT("join_project_session: joined chat room '%s'."), *Scope);
	PushClientScope();
	RefreshProjectPeers();
	ResolveProjectChatSession();
}

void USTDBMultiplayerSubsystem::HandleOrgProjectsUpdated()
{
	if (bPresenceReady)
	{
		// The SDK drops a pending procedure callback when the org socket closes, so a join
		// sent on a connection that is gone can never answer: ask again on the new one.
		// The same connection still has the answer coming, so no second request then.
		const USTDBOrganizationSubsystem* Org = GEngine ? GEngine->GetEngineSubsystem<USTDBOrganizationSubsystem>() : nullptr;
		if (ProjectChatScope.IsEmpty() && !ProjectChatJoinRequested.IsEmpty()
			&& (!Org || ProjectChatJoinConnection.Get() != Org->GetOrgConnection()))
		{
			ProjectChatJoinRequested.Reset();
		}
		JoinProjectChatSession(); // no-op once asked for this project
	}
}

void USTDBMultiplayerSubsystem::HandleDiscoverableSessionInsert(const FTmpEventContext& Context, const FTmpSessionType& NewRow)
{
	ResolveProjectChatSession();
}

void USTDBMultiplayerSubsystem::ResolveProjectChatSession()
{
	if (ProjectChatScope.IsEmpty() || ProjectChatSessionId != 0
		|| !MpConnection || !MpConnection->Db || !MpConnection->Db->DiscoverableSessions)
	{
		return;
	}
	// A private room is in discoverable_sessions only for its members, so a match is joined.
	for (const FTmpSessionType& S : MpConnection->Db->DiscoverableSessions->Iter())
	{
		if (S.SessionType == ETmpSessionTypeType::Default && S.Scope.bHasValue && S.Scope.Value == ProjectChatScope)
		{
			ProjectChatSessionId = S.SessionId;
			UE_LOG(LogSTDBMultiplayerSubsystem, Log, TEXT("ResolveProjectChatSession: chat room '%s' is session %llu."),
				*ProjectChatScope, ProjectChatSessionId);
			SubscribeChatRoomCommands();
			OnChatSessionChanged.Broadcast(GetChatSessionId());
			return;
		}
	}
}

void USTDBMultiplayerSubsystem::SubscribeChatRoomCommands()
{
	if (!MpConnection || ChatRoomCommandsSubscriptionHandle || ProjectChatSessionId == 0)
	{
		return;
	}
	// Rows reach HandleCommandEventInsert through the table delegate Phase 2 binds;
	// AcceptsPlayerCommand keeps only those targeted at us.
	ChatRoomCommandsSubscriptionHandle = MpConnection->SubscriptionBuilder()->Subscribe(
		{ FString::Printf(TEXT("SELECT * FROM player_command_event WHERE session_id = %llu"), ProjectChatSessionId) });
}

int64 USTDBMultiplayerSubsystem::GetChatSessionId() const
{
	TOptional<ETmpSessionTypeType> ActiveType;
	if (SessionId != 0 && MpConnection && MpConnection->Db && MpConnection->Db->DiscoverableSessions)
	{
		for (const FTmpSessionType& S : MpConnection->Db->DiscoverableSessions->Iter())
		{
			if (S.SessionId == SessionId)
			{
				ActiveType = S.SessionType;
				break;
			}
		}
	}
	return static_cast<int64>(PickChatSessionId(SessionId, DefaultSessionId, ActiveType, ProjectChatSessionId));
}

bool USTDBMultiplayerSubsystem::IsJoinAnswerForProject(const FString& AnswerScope, int32 ProjectId)
{
	return ProjectId != 0 && AnswerScope == FString::Printf(TEXT("project:%d"), ProjectId);
}

uint64 USTDBMultiplayerSubsystem::PickChatSessionId(uint64 ActiveSessionId, uint64 LobbySessionId,
	TOptional<ETmpSessionTypeType> ActiveType, uint64 ProjectRoomId)
{
	// An active Default is the org lobby (spatial layer only); any other active session
	// carries its own chat. The type decides when its row is here, the cached lobby id otherwise.
	const bool bActiveHasOwnChat = ActiveSessionId != 0 && (ActiveType.IsSet()
		? ActiveType.GetValue() != ETmpSessionTypeType::Default
		: ActiveSessionId != LobbySessionId);
	return bActiveHasOwnChat ? ActiveSessionId : ProjectRoomId;
}

bool USTDBMultiplayerSubsystem::AcceptsPlayerCommand(uint64 CommandSessionId, TOptional<uint64> TargetPresenceId,
	uint64 OwnPresenceId, uint64 ActiveSessionId, uint64 ChatSessionId)
{
	if (TargetPresenceId.IsSet() && TargetPresenceId.GetValue() != OwnPresenceId)
	{
		return false;
	}
	// The module refuses untargeted commands in a project room, so from there only our own
	// targeted commands arrive. Before the active session is set, any session passes.
	return ActiveSessionId == 0
		|| CommandSessionId == ActiveSessionId
		|| (ChatSessionId != 0 && CommandSessionId == ChatSessionId);
}

void USTDBMultiplayerSubsystem::OnPresenceEstablished()
{
	bPresenceReady = true;

	// Reattach path: register_presence reset active_session_id to the default session,
	// but we want to land back in the session we were in before the socket dropped.
	// Re-issue enter_session before subscribing Phase 2 so the my_* views return rows
	// filtered on the preserved session.
	if (PendingReattachSessionId != 0 && PendingReattachSessionId != SessionId)
	{
		UE_LOG(LogSTDBMultiplayerSubsystem, Log,
			TEXT("OnPresenceEstablished: Reattach — re-entering preserved session %llu (server landed us in %llu)"),
			PendingReattachSessionId, SessionId);

		if (MpConnection && MpConnection->Reducers)
		{
			MpConnection->Reducers->EnterSession(PresenceId, PendingReattachSessionId, /*keep_default*/ true);
		}

		SessionId = PendingReattachSessionId;
	}

	// Every socket reports its room again: after a reattach the join does not re-run, and
	// the server dropped the old socket's row. A no-op until the first join answers.
	PushClientScope();
	PushClientApp(); // the same for its app name, which needs no join

	UE_LOG(LogSTDBMultiplayerSubsystem, Log, TEXT("OnPresenceEstablished: PresenceId=%llu, SessionId=%llu. Starting Phase 2 subscription."), PresenceId, SessionId);

	// Phase 2: Subscribe to session-scoped data now that we have a session_id.
	// Heartbeat, position sync, remote tracking, and OnPresenceReady fire
	// in HandleSessionDataApplied after the session data arrives.
	SubscribeToSessionData(SessionId);
}

void USTDBMultiplayerSubsystem::SubscribeToSessionData(uint64 InSessionId)
{
	if (!MpConnection || InSessionId == 0)
	{
		UE_LOG(LogSTDBMultiplayerSubsystem, Warning, TEXT("SubscribeToSessionData: Cannot subscribe — MpConnection=%s, SessionId=%llu"),
			MpConnection ? TEXT("valid") : TEXT("NULL"), InSessionId);
		return;
	}

	// Tear down previous Phase 2 subscription if switching sessions
	UnsubscribeSessionData();

	// Phase 2: Session-scoped spatial/interaction data via per-user views.
	// Private tables (avatar_state, player_focus, chat_message) are accessed through
	// my_* views that auto-filter by session membership. player_command_event stays
	// public (event tables don't support views) and uses a direct WHERE filter.
	TArray<FString> Queries;
	Queries.Add(TEXT("SELECT * FROM my_avatar_states"));
	Queries.Add(TEXT("SELECT * FROM my_player_focuses"));
	Queries.Add(TEXT("SELECT * FROM my_chat_messages"));
	Queries.Add(FString::Printf(TEXT("SELECT * FROM player_command_event WHERE session_id = %llu"), InSessionId));

	UTmpSubscriptionBuilder* SubBuilder = MpConnection->SubscriptionBuilder();

	FTmpOnSubscriptionApplied OnApplied;
	OnApplied.BindDynamic(this, &USTDBMultiplayerSubsystem::HandleSessionDataApplied);
	FTmpOnSubscriptionError OnError;
	OnError.BindDynamic(this, &USTDBMultiplayerSubsystem::HandleSessionDataError);

	SubBuilder->OnApplied(OnApplied);
	SubBuilder->OnError(OnError);
	SessionDataSubscriptionHandle = SubBuilder->Subscribe(Queries);

	UE_LOG(LogSTDBMultiplayerSubsystem, Log, TEXT("SubscribeToSessionData: Subscribed to session-scoped data for session_id=%llu"), InSessionId);
}

void USTDBMultiplayerSubsystem::BindReducerErrorLogging()
{
	if (!MpConnection) return;

	// AddUniqueDynamic: HandleCoreSessionReady can re-run on reconnects, and the
	// hard-reattach path swaps the connection object — binding twice would double
	// every error line.
	MpConnection->OnUnhandledReducerError.AddUniqueDynamic(
		this, &USTDBMultiplayerSubsystem::HandleUnhandledReducerError);

	if (MpConnection->Reducers)
	{
		MpConnection->Reducers->OnGrantUserToken.AddUniqueDynamic(
			this, &USTDBMultiplayerSubsystem::HandleGrantUserTokenResult);
		MpConnection->Reducers->OnHeartbeat.AddUniqueDynamic(
			this, &USTDBMultiplayerSubsystem::HandleHeartbeatResult);
	}
}

void USTDBMultiplayerSubsystem::HandleUnhandledReducerError(
	const FTmpReducerEventContext& Context, const FString& InError)
{
	// Every MP reducer this client calls is fire-and-forget: EnterSession,
	// SendChatMessage and the rest bind no per-call callback and log success
	// unconditionally. So a server-side rejection used to be invisible on BOTH
	// sides — nothing in the UI, nothing in the log.
	//
	// That is how an orientation session whose mp `session` row no longer existed
	// looked completely healthy: enter_session failed "Session not found", no
	// participant row was written, every send_chat_message was then rejected as
	// "Not a participant", and the log still read "Entered session <id>".
	//
	// This is the connection-level catch-all, so it covers any reducer that has no
	// explicit handler — not just the two above.
	//
	// CAUTION: despite the delegate's name this fires for EVERY reducer event with
	// no per-reducer handler bound, successes included — the generated
	// UTmpRemoteReducers::Invoke* still carries "TODO: Check Context.Event.Status
	// for Failed/OutOfEnergy cases / For now, just broadcast any error". The InError
	// it hands us is a fixed placeholder ("No handler registered for X"), never a
	// server message. So gate on the real status and read the real reason off the
	// event, or update_avatar_transform alone logs a failure every frame.
	//
	// A failure also arrives a SECOND time with an empty reducer name: the SDK's
	// DbConnectionBase calls ReducerEvent (typed, named, lands here when unhandled)
	// and then ReducerEventFailed, whose generated body never copies the reducer
	// in. The named copy is the one to log; a reducer with its own handler logs
	// its own failure.
	if (!Context.Event.Status.IsFailed() || Context.Event.Reducer.ReducerName.IsEmpty())
	{
		return;
	}

	UE_LOG(LogSTDBMultiplayerSubsystem, Error,
		TEXT("Reducer '%s' REJECTED by server: %s"),
		*Context.Event.Reducer.ReducerName, *Context.Event.Status.GetAsFailed());
}

void USTDBMultiplayerSubsystem::UnsubscribeSessionData()
{
	if (!bSessionDataSubscribed) return;

	// Unsubscribe the Phase 2 Spacetime subscription so QuerySets don't accumulate.
	// Without this, each session switch adds a new subscription and the server sends
	// duplicate table updates per QuerySet, causing N×callbacks for every row change.
	if (SessionDataSubscriptionHandle)
	{
		SessionDataSubscriptionHandle->Unsubscribe();
		SessionDataSubscriptionHandle = nullptr;
	}

	// Note: PresenceState callbacks are NOT unbound here — presence is Phase 1 (org-scoped).
	// Only unbind Phase 2 (session-scoped) callbacks: avatar, commands, focus.
	if (MpConnection && MpConnection->Db)
	{
		if (MpConnection->Db->MyAvatarStates)
		{
			MpConnection->Db->MyAvatarStates->OnInsert.RemoveDynamic(this, &USTDBMultiplayerSubsystem::HandleAvatarInsert);
			MpConnection->Db->MyAvatarStates->OnUpdate.RemoveDynamic(this, &USTDBMultiplayerSubsystem::HandleAvatarUpdate);
		}
		if (MpConnection->Db->PlayerCommandEvent)
		{
			MpConnection->Db->PlayerCommandEvent->OnInsert.RemoveDynamic(this, &USTDBMultiplayerSubsystem::HandleCommandEventInsert);
		}
		if (MpConnection->Db->MyPlayerFocuses)
		{
			MpConnection->Db->MyPlayerFocuses->OnInsert.RemoveDynamic(this, &USTDBMultiplayerSubsystem::HandlePlayerFocusInsert);
			MpConnection->Db->MyPlayerFocuses->OnUpdate.RemoveDynamic(this, &USTDBMultiplayerSubsystem::HandlePlayerFocusUpdate);
			MpConnection->Db->MyPlayerFocuses->OnDelete.RemoveDynamic(this, &USTDBMultiplayerSubsystem::HandlePlayerFocusDelete);
		}
		bPlayerFocusBound = false;
	}

	// Clear session-scoped remote player state (avatars, interpolation, selections)
	// Note: RemotePlayers map and spawned pawns are kept — driven by Phase 1 presence data.
	DespawnAllRemotePawns();
	InterpolationBuffers.Empty();
	PlayerSelections.Empty();

	bSessionDataSubscribed = false;

	UE_LOG(LogSTDBMultiplayerSubsystem, Log, TEXT("UnsubscribeSessionData: Cleared session data and remote player state."));
}

void USTDBMultiplayerSubsystem::HandleSessionDataApplied(FTmpSubscriptionEventContext Context)
{
	bSessionDataSubscribed = true;

	// Log the chat row count so a "chat broke after reconnect" report is unambiguous:
	// rows=0  => the my_chat_messages subscription/view delivered nothing (subscription
	//            problem — this is what the reconnect re-assert above is meant to fix);
	// rows>0 while the UI shows nothing => a widget active-session display problem.
	// (my_chat_messages is a view: no index accessors in C++, but Count() works.)
	int32 ChatRowCount = -1;
	if (MpConnection && MpConnection->Db && MpConnection->Db->MyChatMessages)
	{
		ChatRowCount = MpConnection->Db->MyChatMessages->Count();
	}
	UE_LOG(LogSTDBMultiplayerSubsystem, Log,
		TEXT("HandleSessionDataApplied: Session data ready for session_id=%llu (my_chat_messages rows=%d)"), SessionId, ChatRowCount);

	// Setup remote player tracking (bind callbacks, initial scan)
	// Note: On session switch, bRemoteSubscriptionsBound is true so this is a no-op.
	// That's fine — presence callbacks (Phase 1) stay bound across sessions.
	// When bHardReattachInProgress is set, SetupRemotePlayerTracking performs
	// reconciliation against the pre-drop RemotePlayers map.
	SetupRemotePlayerTracking();

	// Reattach is complete once Phase 2 is applied on the fresh socket and
	// remote tracking has been reconciled.
	if (bHardReattachInProgress)
	{
		UE_LOG(LogSTDBMultiplayerSubsystem, Log,
			TEXT("HandleSessionDataApplied: HardReattach complete for session_id=%llu"), SessionId);
		bHardReattachInProgress = false;
		PendingReattachSessionId = 0;
	}

	// Ensure session-scoped callbacks are bound (may have been unbound by UnsubscribeSessionData on session switch)
	if (bRemoteSubscriptionsBound && MpConnection && MpConnection->Db)
	{
		if (MpConnection->Db->MyAvatarStates)
		{
			MpConnection->Db->MyAvatarStates->OnInsert.AddUniqueDynamic(this, &USTDBMultiplayerSubsystem::HandleAvatarInsert);
			MpConnection->Db->MyAvatarStates->OnUpdate.AddUniqueDynamic(this, &USTDBMultiplayerSubsystem::HandleAvatarUpdate);
		}

		if (MpConnection->Db->PlayerCommandEvent)
		{
			MpConnection->Db->PlayerCommandEvent->OnInsert.AddUniqueDynamic(
				this, &USTDBMultiplayerSubsystem::HandleCommandEventInsert);
		}

		if (MpConnection->Db->MyPlayerFocuses)
		{
			MpConnection->Db->MyPlayerFocuses->OnInsert.AddUniqueDynamic(this, &USTDBMultiplayerSubsystem::HandlePlayerFocusInsert);
			MpConnection->Db->MyPlayerFocuses->OnUpdate.AddUniqueDynamic(this, &USTDBMultiplayerSubsystem::HandlePlayerFocusUpdate);
			MpConnection->Db->MyPlayerFocuses->OnDelete.AddUniqueDynamic(this, &USTDBMultiplayerSubsystem::HandlePlayerFocusDelete);
			bPlayerFocusBound = true;
		}

		// Rescan avatar data for the new session and spawn pawns
		if (MpConnection->Db->MyAvatarStates)
		{
			TArray<FTmpAvatarStateType> AllAvatars = MpConnection->Db->MyAvatarStates->Iter();
			for (const FTmpAvatarStateType& Avatar : AllAvatars)
			{
				if (SessionId != 0 && Avatar.SessionId != SessionId) continue;

				FMultiplayerRemotePlayerInfo* Info = RemotePlayers.Find(Avatar.PresenceId);
				if (!Info) continue;

				Info->Position = FVector(Avatar.PositionX, Avatar.PositionY, Avatar.PositionZ);
				Info->Rotation = FRotator(Avatar.RotationPitch, Avatar.RotationYaw, Avatar.RotationRoll);
				Info->Velocity = FVector(Avatar.VelocityX, Avatar.VelocityY, Avatar.VelocityZ);

				FInterpolationState& InterpState = InterpolationBuffers.FindOrAdd(Avatar.PresenceId);
				InterpState.To.Position = Info->Position;
				InterpState.To.Rotation = Info->Rotation;
				InterpState.To.Velocity = Info->Velocity;
				InterpState.To.SequenceNumber = Avatar.SequenceNumber;
				InterpState.To.ArrivalTime = FPlatformTime::Seconds();
				InterpState.To.bValid = true;
				InterpState.SnapshotCount = 1;

				// Only spawn for presences with an active UnrealClient connection.
				// Web-only presences have an avatar_state row too (created by
				// register_presence), so without this gate this rescan re-spawns
				// their pawn on every session-data-applied event (initial join AND
				// every local reconnect) and it never despawns. See
				// docs/mp-multi-client-presence-fix.md §5.1.
				if (!SpawnedRemotePawns.Contains(Avatar.PresenceId) && HasUnrealClient(Avatar.PresenceId))
				{
					SpawnRemotePawn(Avatar.PresenceId);
				}
			}
		}

		// Rescan focus data for the new session
		if (MpConnection->Db->MyPlayerFocuses)
		{
			PlayerSelections.Empty();
			TArray<FTmpPlayerFocusType> AllFocus = MpConnection->Db->MyPlayerFocuses->Iter();
			for (const FTmpPlayerFocusType& Focus : AllFocus)
			{
				TArray<FString> TwinIds = ParseSelectedTwinIdsJson(Focus.SelectedTwinIdsJson);
				if (TwinIds.Num() > 0)
				{
					PlayerSelections.Add(Focus.PresenceId, MoveTemp(TwinIds));
				}
			}
			if (PlayerSelections.Num() > 0)
			{
				OnPlayerFocusChanged.Broadcast();
			}
		}
	}

	// Start heartbeat + position sync timers (if not already running)
	UWorld* World = GetTickingWorld(GetGameInstance());
	if (World)
	{
		if (!World->GetTimerManager().IsTimerActive(HeartbeatTimer))
		{
			World->GetTimerManager().SetTimer(
				HeartbeatTimer,
				FTimerDelegate::CreateUObject(this, &USTDBMultiplayerSubsystem::SendHeartbeat),
				10.0f, true
			);
		}

		if (!World->GetTimerManager().IsTimerActive(PositionSyncTimer))
		{
			LastPositionTime = FPlatformTime::Seconds();
			World->GetTimerManager().SetTimer(
				PositionSyncTimer,
				FTimerDelegate::CreateUObject(this, &USTDBMultiplayerSubsystem::SendPositionUpdate),
				0.1f, true
			);
		}
	}

	OnPresenceReady.Broadcast(static_cast<int64>(PresenceId));
	OnSessionJoined.Broadcast(static_cast<int64>(SessionId));
}

void USTDBMultiplayerSubsystem::HandleSessionDataError(FTmpErrorContext Context)
{
	UE_LOG(LogSTDBMultiplayerSubsystem, Error, TEXT("HandleSessionDataError: Phase 2 subscription FAILED: %s"), *Context.Error);
}

void USTDBMultiplayerSubsystem::EnterSession(int64 NewSessionId)
{
	const uint64 NewId = static_cast<uint64>(NewSessionId);
	if (!MpConnection || !bPresenceReady || NewId == SessionId)
	{
		UE_LOG(LogSTDBMultiplayerSubsystem, Log, TEXT("EnterSession: Skipped — MpConn=%s, PresenceReady=%s, NewSessionId=%llu, CurrentSessionId=%llu"),
			MpConnection ? TEXT("valid") : TEXT("NULL"),
			bPresenceReady ? TEXT("true") : TEXT("false"),
			NewId, SessionId);
		return;
	}

	UE_LOG(LogSTDBMultiplayerSubsystem, Log, TEXT("EnterSession: Switching from session %llu to %llu"), SessionId, NewId);

	// 1. Tear down Phase 2 for old session
	UnsubscribeSessionData();
	OnSessionLeft.Broadcast();

	// 2. Call enter_session reducer (keep_default=true)
	MpConnection->Reducers->EnterSession(PresenceId, NewId, true);

	// 3. Update local state
	SessionId = NewId;

	// 4. Subscribe Phase 2 for new session
	SubscribeToSessionData(NewId);
}

/** The org lobby: the one Default session with no scope (project rooms are Default with a
 *  `project:` scope and are chat membership only). 0 when discoverable_sessions has not
 *  delivered it yet. */
static uint64 FindOrgLobbySessionId(const UTmpDbConnection* Conn)
{
	if (!Conn || !Conn->Db || !Conn->Db->DiscoverableSessions)
	{
		return 0;
	}
	for (const FTmpSessionType& S : Conn->Db->DiscoverableSessions->Iter())
	{
		if (S.SessionType == ETmpSessionTypeType::Default && !S.Scope.bHasValue)
		{
			return S.SessionId;
		}
	}
	return 0;
}

void USTDBMultiplayerSubsystem::LeaveSession()
{
	// Return to free-roam by re-entering the cached default session. EnterSession
	// no-ops when already there (NewId == SessionId) or when the default isn't
	// known yet (DefaultSessionId == 0 -> skipped by its own guard). The default
	// is Open, so enter_session auto-adds us.
	if (DefaultSessionId == 0 || DefaultSessionId == SessionId)
	{
		// Not cached yet, or cached as the very session being left (the presence row can
		// sit in a managed session at registration when another socket of the same user
		// kept it there): resolve the org lobby from the session list instead.
		if (const uint64 Lobby = FindOrgLobbySessionId(MpConnection.Get()))
		{
			DefaultSessionId = Lobby;
		}
	}
	if (DefaultSessionId == 0)
	{
		UE_LOG(LogSTDBMultiplayerSubsystem, Log, TEXT("LeaveSession: No default session cached yet; skipping."));
		return;
	}
	EnterSession(static_cast<int64>(DefaultSessionId));
}

void USTDBMultiplayerSubsystem::SetupRemotePlayerTracking()
{
	if (!MpConnection || !MpConnection->Db || bRemoteSubscriptionsBound)
	{
		return;
	}

	const bool bReattaching = bHardReattachInProgress;

	// Cache local identity for filtering
	MpConnection->TryGetIdentity(LocalIdentity);

	// Bind to PresenceState table callbacks
	if (MpConnection->Db->PresenceState)
	{
		MpConnection->Db->PresenceState->OnInsert.AddDynamic(this, &USTDBMultiplayerSubsystem::HandlePresenceInsert);
		MpConnection->Db->PresenceState->OnUpdate.AddDynamic(this, &USTDBMultiplayerSubsystem::HandlePresenceUpdate);
		MpConnection->Db->PresenceState->OnDelete.AddDynamic(this, &USTDBMultiplayerSubsystem::HandlePresenceDelete);
	}

	// Bind to PresenceClient table callbacks (per-connection client tracking).
	// We seed UnrealClientsByPresence from the initial Iter() below, then
	// keep it in sync via OnInsert/OnDelete. This map gates avatar pawn spawning
	// — a presence only gets a pawn if it has at least one UnrealClient row.
	if (MpConnection->Db->PresenceClient)
	{
		MpConnection->Db->PresenceClient->OnInsert.AddDynamic(this, &USTDBMultiplayerSubsystem::HandlePresenceClientInsert);
		MpConnection->Db->PresenceClient->OnDelete.AddDynamic(this, &USTDBMultiplayerSubsystem::HandlePresenceClientDelete);

		// Reset and seed from current view.
		UnrealClientsByPresence.Empty();
		TArray<FTmpPresenceClientType> AllClients = MpConnection->Db->PresenceClient->Iter();
		for (const FTmpPresenceClientType& Client : AllClients)
		{
			if (Client.ClientType == ETmpClientTypeType::UnrealClient)
			{
				UnrealClientsByPresence.FindOrAdd(Client.PresenceId).Add(Client.ConnectionId);
			}
		}
	}

	// Bind to AvatarState view callbacks. The view declares a primary_key (SpacetimeDB 2.6.0+),
	// so position changes arrive as OnUpdate; OnInsert still fires for the initial snapshot
	// and freshly-appearing avatars (which drives the lazy pawn spawn). Bind both.
	if (MpConnection->Db->MyAvatarStates)
	{
		MpConnection->Db->MyAvatarStates->OnInsert.AddDynamic(this, &USTDBMultiplayerSubsystem::HandleAvatarInsert);
		MpConnection->Db->MyAvatarStates->OnUpdate.AddDynamic(this, &USTDBMultiplayerSubsystem::HandleAvatarUpdate);
	}

	// Bind to PlayerCommandEvent table callbacks
	if (MpConnection->Db->PlayerCommandEvent)
	{
		MpConnection->Db->PlayerCommandEvent->OnInsert.AddDynamic(
			this, &USTDBMultiplayerSubsystem::HandleCommandEventInsert);
	}

	// Bind to PlayerFocus table callbacks
	if (MpConnection->Db->MyPlayerFocuses)
	{
		MpConnection->Db->MyPlayerFocuses->OnInsert.AddDynamic(this, &USTDBMultiplayerSubsystem::HandlePlayerFocusInsert);
		MpConnection->Db->MyPlayerFocuses->OnUpdate.AddDynamic(this, &USTDBMultiplayerSubsystem::HandlePlayerFocusUpdate);
		MpConnection->Db->MyPlayerFocuses->OnDelete.AddDynamic(this, &USTDBMultiplayerSubsystem::HandlePlayerFocusDelete);
		bPlayerFocusBound = true;
	}

	// Bind to MySessions inserts for session invitation notifications
	if (MpConnection->Db->MySessions)
	{
		MpConnection->Db->MySessions->OnInsert.AddDynamic(this, &USTDBMultiplayerSubsystem::HandleMySessionInsert);
	}
	if (MpConnection->Db->DiscoverableSessions)
	{
		MpConnection->Db->DiscoverableSessions->OnInsert.AddUniqueDynamic(this, &USTDBMultiplayerSubsystem::HandleDiscoverableSessionInsert);
	}
	ResolveProjectChatSession(); // the join answer and the room row can both beat this binding

	// Agent requests for this user's token. Session-independent, so only the full
	// teardowns unbind it (never UnsubscribeSessionData).
	if (MpConnection->Db->UserTokenRequestEvent)
	{
		MpConnection->Db->UserTokenRequestEvent->OnInsert.AddUniqueDynamic(
			this, &USTDBMultiplayerSubsystem::HandleUserTokenRequestInsert);
	}

	bRemoteSubscriptionsBound = true;

	// Initial scan: sync RemotePlayers with the cached presence_state view.
	// On reattach, RemotePlayers may be stale — diff against the fresh scan so we
	// despawn players who left while we were disconnected and fire join events for
	// newcomers. OnRemotePlayerListChanged fires once at the end.
	int32 AddedCount = 0;
	int32 RemovedCount = 0;
	TSet<uint64> SeenPresenceIds;
	bool bAnyAdded = false;

	if (MpConnection->Db->PresenceState)
	{
		TArray<FTmpPresenceStateType> AllPresences = MpConnection->Db->PresenceState->Iter();
		for (const FTmpPresenceStateType& Presence : AllPresences)
		{
			if (Presence.UserIdentity == LocalIdentity) continue;
			// Track both Players and Agents as remote participants. Agents have no
			// avatar_state and no UnrealClient row, so they appear in the player
			// list but never spawn an avatar pawn (see the spawn gates below).
			if (!Presence.IsConnected) continue;

			SeenPresenceIds.Add(Presence.PresenceId);

			const bool bWasTracked = RemotePlayers.Contains(Presence.PresenceId);

			FMultiplayerRemotePlayerInfo Info;
			Info.PresenceId = static_cast<int64>(Presence.PresenceId);
			Info.DisplayName = Presence.DisplayName;
			Info.AvatarColor = Presence.AvatarColor;
			Info.bIsConnected = true;
			Info.ActorType = Presence.ActorType;
			if (Presence.AssociatedTwinId.bHasValue)
			{
				Info.AssociatedTwinId = Presence.AssociatedTwinId.Value;
			}

			RemotePlayers.Add(Presence.PresenceId, Info);
			bAnyAdded = true;

			if (!bWasTracked)
			{
				++AddedCount;
				UE_LOG(LogSTDBMultiplayerSubsystem, Log, TEXT("SetupRemotePlayerTracking: Found remote player '%s' (PresenceId=%llu)"),
					*Info.DisplayName, Presence.PresenceId);
				if (bReattaching)
				{
					// On first-time bind, pawn spawn is deferred to HandleAvatarInsert.
					// On reattach we fire the join event so UI updates; avatar arrival
					// still drives the actual pawn spawn via HandleAvatarInsert.
					OnRemotePlayerJoined.Broadcast(Info.PresenceId);
				}
			}
		}
	}

	// Reattach only: drop any stale entries that weren't in the fresh scan.
	if (bReattaching)
	{
		TArray<uint64> StaleIds;
		for (const TPair<uint64, FMultiplayerRemotePlayerInfo>& Pair : RemotePlayers)
		{
			if (!SeenPresenceIds.Contains(Pair.Key))
			{
				StaleIds.Add(Pair.Key);
			}
		}
		for (uint64 StaleId : StaleIds)
		{
			UE_LOG(LogSTDBMultiplayerSubsystem, Log,
				TEXT("SetupRemotePlayerTracking: Reattach — dropping stale remote player (PresenceId=%llu)"), StaleId);
			DespawnRemotePawn(StaleId);
			InterpolationBuffers.Remove(StaleId);
			RemotePlayers.Remove(StaleId);
			OnRemotePlayerLeft.Broadcast(static_cast<int64>(StaleId));
			++RemovedCount;
		}

		if (AddedCount > 0 || RemovedCount > 0)
		{
			OnRemotePlayerListChanged.Broadcast();
		}

		UE_LOG(LogSTDBMultiplayerSubsystem, Log,
			TEXT("SetupRemotePlayerTracking: Reattach reconciliation complete. Added=%d Removed=%d Total=%d"),
			AddedCount, RemovedCount, RemotePlayers.Num());
	}

	// Populate avatar positions for known remote players and initialize interpolation
	if (MpConnection->Db->MyAvatarStates)
	{
		TArray<FTmpAvatarStateType> AllAvatars = MpConnection->Db->MyAvatarStates->Iter();
		for (const FTmpAvatarStateType& Avatar : AllAvatars)
		{
			// Only process avatars from the current session
			if (SessionId != 0 && Avatar.SessionId != SessionId) continue;

			FMultiplayerRemotePlayerInfo* Info = RemotePlayers.Find(Avatar.PresenceId);
			if (Info)
			{
				Info->Position = FVector(Avatar.PositionX, Avatar.PositionY, Avatar.PositionZ);
				Info->Rotation = FRotator(Avatar.RotationPitch, Avatar.RotationYaw, Avatar.RotationRoll);
				Info->Velocity = FVector(Avatar.VelocityX, Avatar.VelocityY, Avatar.VelocityZ);

				// Initialize interpolation buffer with first snapshot (snap, no lerp yet)
				FInterpolationState& InterpState = InterpolationBuffers.FindOrAdd(Avatar.PresenceId);
				InterpState.To.Position = Info->Position;
				InterpState.To.Rotation = Info->Rotation;
				InterpState.To.Velocity = Info->Velocity;
				InterpState.To.SequenceNumber = Avatar.SequenceNumber;
				InterpState.To.ArrivalTime = FPlatformTime::Seconds();
				InterpState.To.bValid = true;
				InterpState.SnapshotCount = 1;
			}
		}
	}

	// Initial scan: populate player focus/selection data
	if (MpConnection->Db->MyPlayerFocuses)
	{
		TArray<FTmpPlayerFocusType> AllFocus = MpConnection->Db->MyPlayerFocuses->Iter();
		for (const FTmpPlayerFocusType& Focus : AllFocus)
		{
			TArray<FString> TwinIds = ParseSelectedTwinIdsJson(Focus.SelectedTwinIdsJson);
			if (TwinIds.Num() > 0)
			{
				PlayerSelections.Add(Focus.PresenceId, MoveTemp(TwinIds));
			}
		}
		if (PlayerSelections.Num() > 0)
		{
			OnPlayerFocusChanged.Broadcast();
		}
	}

	// Broadcast for any initially found players
	if (bAnyAdded)
	{
		for (const auto& Pair : RemotePlayers)
		{
			OnRemotePlayerJoined.Broadcast(Pair.Value.PresenceId);
		}
		OnRemotePlayerListChanged.Broadcast();

		// Spawn pawns for remote players that have avatar data in current session
		// AND have at least one active UnrealClient row. Without the UnrealClient gate,
		// web-only users would also get a pawn at their stale avatar_state position
		// (Bug B' — see docs/mp-multi-client-presence-fix.md §5.1).
		for (const auto& Pair : RemotePlayers)
		{
			if (InterpolationBuffers.Contains(Pair.Key) && HasUnrealClient(Pair.Key))
			{
				SpawnRemotePawn(Pair.Key);
			}
		}
	}

	UE_LOG(LogSTDBMultiplayerSubsystem, Log, TEXT("SetupRemotePlayerTracking: Bound callbacks, found %d existing remote players"), RemotePlayers.Num());
}

// -----  Remote Presence Callbacks  -----

void USTDBMultiplayerSubsystem::HandlePresenceInsert(const FTmpEventContext& Context, const FTmpPresenceStateType& NewRow)
{
	// Skip local user. Track both Players and Agents (agents never spawn a pawn:
	// no avatar_state, no UnrealClient row).
	if (NewRow.UserIdentity == LocalIdentity) return;
	if (!NewRow.IsConnected) return;

	// Skip if already tracked (initial scan may have added this)
	if (RemotePlayers.Contains(NewRow.PresenceId)) return;

	FMultiplayerRemotePlayerInfo Info;
	Info.PresenceId = static_cast<int64>(NewRow.PresenceId);
	Info.DisplayName = NewRow.DisplayName;
	Info.AvatarColor = NewRow.AvatarColor;
	Info.bIsConnected = true;
	Info.ActorType = NewRow.ActorType;
	if (NewRow.AssociatedTwinId.bHasValue)
	{
		Info.AssociatedTwinId = NewRow.AssociatedTwinId.Value;
	}

	RemotePlayers.Add(NewRow.PresenceId, Info);

	UE_LOG(LogSTDBMultiplayerSubsystem, Log, TEXT("HandlePresenceInsert: Remote player joined '%s' (PresenceId=%llu)"),
		*Info.DisplayName, NewRow.PresenceId);

	OnRemotePlayerJoined.Broadcast(Info.PresenceId);
	OnRemotePlayerListChanged.Broadcast();
	// Pawn spawning deferred to HandleAvatarInsert (session-filtered)
}

void USTDBMultiplayerSubsystem::HandlePresenceUpdate(const FTmpEventContext& Context, const FTmpPresenceStateType& OldRow, const FTmpPresenceStateType& NewRow)
{
	// Skip local user. Track both Players and Agents (agents never spawn a pawn).
	if (NewRow.UserIdentity == LocalIdentity) return;

	bool bWasTracked = RemotePlayers.Contains(NewRow.PresenceId);

	if (NewRow.IsConnected && !bWasTracked)
	{
		// Newly connected: add to tracked
		FMultiplayerRemotePlayerInfo Info;
		Info.PresenceId = static_cast<int64>(NewRow.PresenceId);
		Info.DisplayName = NewRow.DisplayName;
		Info.AvatarColor = NewRow.AvatarColor;
		Info.bIsConnected = true;
		Info.ActorType = NewRow.ActorType;
		if (NewRow.AssociatedTwinId.bHasValue)
		{
			Info.AssociatedTwinId = NewRow.AssociatedTwinId.Value;
		}

		RemotePlayers.Add(NewRow.PresenceId, Info);

		UE_LOG(LogSTDBMultiplayerSubsystem, Log, TEXT("HandlePresenceUpdate: Remote player connected '%s' (PresenceId=%llu)"),
			*Info.DisplayName, NewRow.PresenceId);

		OnRemotePlayerJoined.Broadcast(Info.PresenceId);
		OnRemotePlayerListChanged.Broadcast();
		// Pawn spawning deferred to HandleAvatarInsert (session-filtered)
	}
	else if (!NewRow.IsConnected && bWasTracked)
	{
		// Disconnected: remove from tracked
		UE_LOG(LogSTDBMultiplayerSubsystem, Log, TEXT("HandlePresenceUpdate: Remote player disconnected (PresenceId=%llu)"),
			NewRow.PresenceId);

		DespawnRemotePawn(NewRow.PresenceId);
		InterpolationBuffers.Remove(NewRow.PresenceId);
		RemotePlayers.Remove(NewRow.PresenceId);

		OnRemotePlayerLeft.Broadcast(static_cast<int64>(NewRow.PresenceId));
		OnRemotePlayerListChanged.Broadcast();
	}
	else if (bWasTracked)
	{
		// Update name/color/etc.
		FMultiplayerRemotePlayerInfo* Info = RemotePlayers.Find(NewRow.PresenceId);
		if (Info)
		{
			bool bListChanged = (Info->DisplayName != NewRow.DisplayName) || (Info->AvatarColor != NewRow.AvatarColor);
			Info->DisplayName = NewRow.DisplayName;
			Info->AvatarColor = NewRow.AvatarColor;
			if (NewRow.AssociatedTwinId.bHasValue)
			{
				Info->AssociatedTwinId = NewRow.AssociatedTwinId.Value;
			}

			if (bListChanged)
			{
				UE_LOG(LogSTDBMultiplayerSubsystem, Log, TEXT("HandlePresenceUpdate: Remote player info changed '%s' (PresenceId=%llu)"),
					*Info->DisplayName, NewRow.PresenceId);
				OnRemotePlayerListChanged.Broadcast();
				UpdateRemotePawnInfo(NewRow.PresenceId);
			}
		}

		// Detect session switch: despawn pawn when remote player leaves our session,
		// HandleAvatarInsert will re-spawn via lazy spawn if they return.
		if (SessionId != 0)
		{
			const uint64 OldActive = OldRow.ActiveSessionId.bHasValue ? OldRow.ActiveSessionId.Value : 0;
			const uint64 NewActive = NewRow.ActiveSessionId.bHasValue ? NewRow.ActiveSessionId.Value : 0;

			if (OldActive == SessionId && NewActive != SessionId)
			{
				DespawnRemotePawn(NewRow.PresenceId);
				InterpolationBuffers.Remove(NewRow.PresenceId);
				UE_LOG(LogSTDBMultiplayerSubsystem, Log,
					TEXT("HandlePresenceUpdate: Remote player '%s' left session %llu (now in %llu)"),
					*NewRow.DisplayName, SessionId, NewActive);
				OnRemotePlayerListChanged.Broadcast();
			}
			else if (OldActive != SessionId && NewActive == SessionId)
			{
				UE_LOG(LogSTDBMultiplayerSubsystem, Log,
					TEXT("HandlePresenceUpdate: Remote player '%s' entered session %llu"),
					*NewRow.DisplayName, SessionId);
				OnRemotePlayerListChanged.Broadcast();
			}
		}
	}
}

void USTDBMultiplayerSubsystem::HandlePresenceDelete(const FTmpEventContext& Context, const FTmpPresenceStateType& DeletedRow)
{
	if (!RemotePlayers.Contains(DeletedRow.PresenceId))
	{
		return;
	}

	UE_LOG(LogSTDBMultiplayerSubsystem, Log, TEXT("HandlePresenceDelete: Remote player removed (PresenceId=%llu)"),
		DeletedRow.PresenceId);

	DespawnRemotePawn(DeletedRow.PresenceId);
	InterpolationBuffers.Remove(DeletedRow.PresenceId);
	RemotePlayers.Remove(DeletedRow.PresenceId);

	OnRemotePlayerLeft.Broadcast(static_cast<int64>(DeletedRow.PresenceId));
	OnRemotePlayerListChanged.Broadcast();
}

bool USTDBMultiplayerSubsystem::HasUnrealClient(uint64 InPresenceId) const
{
	const TSet<FSpacetimeDBConnectionId>* Clients = UnrealClientsByPresence.Find(InPresenceId);
	return Clients && Clients->Num() > 0;
}

void USTDBMultiplayerSubsystem::HandlePresenceClientInsert(const FTmpEventContext& Context, const FTmpPresenceClientType& NewRow)
{
	// Any client kind: a socket the stale sweep took offline rejoins the project roster when
	// it registers again (my_scope_peers itself does not change on that).
	RefreshProjectPeers();

	// Only track UnrealClient rows — other client types (Webclient, AgentProcess) don't get avatars.
	if (NewRow.ClientType != ETmpClientTypeType::UnrealClient) return;

	// Don't track our own local client — pawn spawning skips local user anyway.
	if (NewRow.PresenceId == PresenceId) return;

	TSet<FSpacetimeDBConnectionId>& Clients = UnrealClientsByPresence.FindOrAdd(NewRow.PresenceId);
	const bool bFirstUnrealClient = (Clients.Num() == 0);
	Clients.Add(NewRow.ConnectionId);

	UE_LOG(LogSTDBMultiplayerSubsystem, Log,
		TEXT("HandlePresenceClientInsert: UnrealClient row appeared for PresenceId=%llu (count=%d)"),
		NewRow.PresenceId, Clients.Num());

	if (!bFirstUnrealClient) return;

	// First UnrealClient row for this presence — eligible to spawn an avatar pawn if we
	// already have avatar data for them in the current session.
	if (bAutoSpawnRemotePawns
		&& RemotePlayers.Contains(NewRow.PresenceId)
		&& !SpawnedRemotePawns.Contains(NewRow.PresenceId)
		&& InterpolationBuffers.Contains(NewRow.PresenceId))
	{
		SpawnRemotePawn(NewRow.PresenceId);
	}

	// HasUnrealClient flipped to true: lists that tag 3D users must refresh.
	OnRemotePlayerListChanged.Broadcast();
}

void USTDBMultiplayerSubsystem::HandlePresenceClientDelete(const FTmpEventContext& Context, const FTmpPresenceClientType& DeletedRow)
{
	RefreshProjectPeers(); // any client kind: an offline socket leaves the project roster

	if (DeletedRow.ClientType != ETmpClientTypeType::UnrealClient) return;
	if (DeletedRow.PresenceId == PresenceId) return;

	TSet<FSpacetimeDBConnectionId>* Clients = UnrealClientsByPresence.Find(DeletedRow.PresenceId);
	if (!Clients || Clients->Remove(DeletedRow.ConnectionId) == 0) return;

	if (Clients->Num() == 0)
	{
		UnrealClientsByPresence.Remove(DeletedRow.PresenceId);

		UE_LOG(LogSTDBMultiplayerSubsystem, Log,
			TEXT("HandlePresenceClientDelete: last UnrealClient gone for PresenceId=%llu — despawning pawn"),
			DeletedRow.PresenceId);

		// Last UnrealClient row gone for this presence — despawn the pawn. The presence
		// itself may still be online via web/agent; that's fine, we just have no avatar
		// to show. Players stay in the list (driven by SessionParticipant), but their
		// 3D-client tag comes from HasUnrealClient, so the list must refresh.
		DespawnRemotePawn(DeletedRow.PresenceId);
		InterpolationBuffers.Remove(DeletedRow.PresenceId);
		OnRemotePlayerListChanged.Broadcast();
	}
	else
	{
		UE_LOG(LogSTDBMultiplayerSubsystem, Log,
			TEXT("HandlePresenceClientDelete: UnrealClient closed for PresenceId=%llu (%d still alive)"),
			DeletedRow.PresenceId, Clients->Num());
	}
}

void USTDBMultiplayerSubsystem::HandleAvatarInsert(const FTmpEventContext& Context, const FTmpAvatarStateType& NewRow)
{
	// Only process avatar data from the current session
	if (SessionId != 0 && NewRow.SessionId != SessionId) return;

	// OnInsert fires for the initial subscription snapshot and for freshly-appearing avatars;
	// in-place position changes now arrive via HandleAvatarUpdate (the view declares a
	// primary_key as of SpacetimeDB 2.6.0). Seed/refresh known remote players here.
	FMultiplayerRemotePlayerInfo* Info = RemotePlayers.Find(NewRow.PresenceId);
	if (!Info)
	{
		return;
	}

	// Lazy spawn: the first avatar row for this player in the current session triggers spawn,
	// but ONLY if the presence has an active UnrealClient row. Web-only presences have an
	// avatar_state row too (created by register_presence at zeros/last position); the gate
	// keeps them from spawning a pawn. (Pre-2.6.0 the row re-fired as delete+insert on every
	// move and the gate also stopped repeated re-spawns; moves now arrive via OnUpdate.)
	// See docs/mp-multi-client-presence-fix.md §5.1.
	if (!SpawnedRemotePawns.Contains(NewRow.PresenceId) && HasUnrealClient(NewRow.PresenceId))
	{
		SpawnRemotePawn(NewRow.PresenceId);
	}

	// Delegate to the same logic as HandleAvatarUpdate
	FTmpAvatarStateType Dummy;
	HandleAvatarUpdate(Context, Dummy, NewRow);
}

void USTDBMultiplayerSubsystem::HandleAvatarUpdate(const FTmpEventContext& Context, const FTmpAvatarStateType& OldRow, const FTmpAvatarStateType& NewRow)
{
	// Only process avatar data from the current session
	if (SessionId != 0 && NewRow.SessionId != SessionId) return;

	FMultiplayerRemotePlayerInfo* Info = RemotePlayers.Find(NewRow.PresenceId);
	if (!Info)
	{
		return;
	}

	// Build snapshot from incoming data
	FAvatarSnapshot NewSnapshot;
	NewSnapshot.Position = FVector(NewRow.PositionX, NewRow.PositionY, NewRow.PositionZ);
	NewSnapshot.Rotation = FRotator(NewRow.RotationPitch, NewRow.RotationYaw, NewRow.RotationRoll);
	NewSnapshot.Velocity = FVector(NewRow.VelocityX, NewRow.VelocityY, NewRow.VelocityZ);
	NewSnapshot.SequenceNumber = NewRow.SequenceNumber;
	NewSnapshot.ArrivalTime = FPlatformTime::Seconds();
	NewSnapshot.bValid = true;

	FInterpolationState& InterpState = InterpolationBuffers.FindOrAdd(NewRow.PresenceId);

	// Drop out-of-order packets
	if (InterpState.To.bValid && NewSnapshot.SequenceNumber <= InterpState.To.SequenceNumber)
	{
		return;
	}

	InterpState.SnapshotCount++;

	if (InterpState.SnapshotCount == 1)
	{
		// First snapshot: snap directly
		InterpState.To = NewSnapshot;
		Info->Position = NewSnapshot.Position;
		Info->Rotation = NewSnapshot.Rotation;
		Info->Velocity = NewSnapshot.Velocity;
		UpdateRemotePawnTransform(NewRow.PresenceId);
	}
	else
	{
		// Second+ snapshot: shift buffer, begin interpolation
		double InterArrival = NewSnapshot.ArrivalTime - InterpState.To.ArrivalTime;

		// Capture current visual position as From (not old To)
		// This eliminates the discontinuity between where the pawn IS
		// and where interpolation starts from
		FAvatarSnapshot CurrentVisual;
		CurrentVisual.Position = Info->Position;
		CurrentVisual.Rotation = Info->Rotation;
		CurrentVisual.Velocity = Info->Velocity;
		CurrentVisual.ArrivalTime = InterpState.To.ArrivalTime;
		CurrentVisual.SequenceNumber = InterpState.To.SequenceNumber;
		CurrentVisual.bValid = true;

		InterpState.From = CurrentVisual;
		InterpState.To = NewSnapshot;
		InterpState.ElapsedTime = 0.0;
		InterpState.bExtrapolating = false;

		// Smooth InterpolationDuration via exponential moving average (70% old, 30% new), clamped
		if (InterArrival > 0.0)
		{
			InterpState.InterpolationDuration =
				FMath::Clamp(InterpState.InterpolationDuration * 0.7 + InterArrival * 0.3, 0.05, 0.5);
		}
	}

	OnRemotePlayerMoved.Broadcast(Info->PresenceId);
}

// -----  Command Event Handling  -----

namespace
{
	template <int32 N>
	void AppendStringArray(TStringBuilder<N>& Sb, const TArray<FString>& Items, int32 MaxItems = 8)
	{
		Sb << TEXT("[");
		const int32 ShownCount = FMath::Min(Items.Num(), MaxItems);
		for (int32 i = 0; i < ShownCount; ++i)
		{
			if (i > 0) Sb << TEXT(", ");
			Sb << Items[i];
		}
		if (Items.Num() > MaxItems)
		{
			Sb.Appendf(TEXT(", ... (+%d more)"), Items.Num() - MaxItems);
		}
		Sb << TEXT("]");
	}

	template <int32 N>
	void AppendCommandTarget(TStringBuilder<N>& Sb, const FTmpCommandTargetType& Target)
	{
		if (Target.IsTwin())
		{
			Sb.Appendf(TEXT("Twin(%s)"), *Target.GetAsTwin());
			return;
		}
		if (Target.IsLocation())
		{
			const FTmpCommandLocationType Loc = Target.GetAsLocation();
			if (Loc.Altitude.bHasValue)
			{
				Sb.Appendf(TEXT("Location(%.6f, %.6f, %.1f)"), Loc.Latitude, Loc.Longitude, Loc.Altitude.Value);
			}
			else
			{
				Sb.Appendf(TEXT("Location(%.6f, %.6f)"), Loc.Latitude, Loc.Longitude);
			}
			return;
		}
		Sb << TEXT("<unknown>");
	}

	FString FormatPlayerCommand(const FTmpPlayerCommandEventType& Cmd)
	{
		TStringBuilder<512> Sb;
		// The reflected name, so a command type added to the module is named here without a code change.
		Sb << StaticEnum<ETmpCommandTypeType>()->GetNameStringByValue(static_cast<int64>(Cmd.CommandType));
		if (Cmd.EffectName.bHasValue)
		{
			Sb.Appendf(TEXT(" effect=\"%s\""), *Cmd.EffectName.Value);
		}
		Sb.Appendf(TEXT(" from Presence=%llu session=%llu"), Cmd.SourcePresenceId, Cmd.SessionId);
		if (Cmd.TargetPresenceId.bHasValue)
		{
			Sb.Appendf(TEXT(" target=%llu"), Cmd.TargetPresenceId.Value);
		}
		if (Cmd.TwinIds.Num() > 0)
		{
			Sb << TEXT(" twins=");
			AppendStringArray(Sb, Cmd.TwinIds);
		}
		if (Cmd.PropertyNames.Num() > 0)
		{
			Sb << TEXT(" properties=");
			AppendStringArray(Sb, Cmd.PropertyNames);
		}
		if (Cmd.Latitude.bHasValue)  Sb.Appendf(TEXT(" lat=%.6f"), Cmd.Latitude.Value);
		if (Cmd.Longitude.bHasValue) Sb.Appendf(TEXT(" lon=%.6f"), Cmd.Longitude.Value);
		if (Cmd.Altitude.bHasValue)  Sb.Appendf(TEXT(" alt=%.1f"), Cmd.Altitude.Value);
		if (Cmd.FlyTarget.bHasValue)
		{
			Sb << TEXT(" fly=");
			AppendCommandTarget(Sb, Cmd.FlyTarget.Value);
		}
		if (Cmd.LookAtTarget.bHasValue)
		{
			Sb << TEXT(" lookAt=");
			AppendCommandTarget(Sb, Cmd.LookAtTarget.Value);
		}
		if (Cmd.LookAtBlendStart.bHasValue) Sb.Appendf(TEXT(" blendStart=%.2f"), Cmd.LookAtBlendStart.Value);
		if (Cmd.Distance.bHasValue)         Sb.Appendf(TEXT(" distance=%.1f"), Cmd.Distance.Value);
		if (Cmd.Pitch.bHasValue)            Sb.Appendf(TEXT(" pitch=%.1f"), Cmd.Pitch.Value);
		if (Cmd.RotateSpeed.bHasValue)      Sb.Appendf(TEXT(" rotateSpeed=%.1f"), Cmd.RotateSpeed.Value);
		if (Cmd.DurationMs.bHasValue)       Sb.Appendf(TEXT(" durationMs=%u"), Cmd.DurationMs.Value);
		if (Cmd.EffectParams.bHasValue && Cmd.EffectParams.Value.Num() > 0)
		{
			Sb << TEXT(" params=[");
			for (int32 i = 0; i < Cmd.EffectParams.Value.Num(); ++i)
			{
				Sb.Appendf(TEXT("%s%s=%g"), i > 0 ? TEXT(", ") : TEXT(""), *Cmd.EffectParams.Value[i].Name, Cmd.EffectParams.Value[i].Value);
			}
			Sb << TEXT("]");
		}
		if (Cmd.Message.bHasValue && !Cmd.Message.Value.IsEmpty())
		{
			Sb.Appendf(TEXT(" message=\"%s\""), *Cmd.Message.Value);
		}
		return FString(Sb.ToString());
	}
}

void USTDBMultiplayerSubsystem::HandleCommandEventInsert(const FTmpEventContext& Context, const FTmpPlayerCommandEventType& NewRow)
{
	const TOptional<uint64> Target = NewRow.TargetPresenceId.bHasValue
		? TOptional<uint64>(NewRow.TargetPresenceId.Value) : TOptional<uint64>();
	if (!AcceptsPlayerCommand(NewRow.SessionId, Target, PresenceId, SessionId,
		static_cast<uint64>(GetChatSessionId())))
	{
		return;
	}

	UE_LOG(LogSTDBMultiplayerSubsystem, Log, TEXT("HandleCommandEventInsert: %s"), *FormatPlayerCommand(NewRow));

	DispatchCommand(NewRow);
}

void USTDBMultiplayerSubsystem::DispatchCommand(const FTmpPlayerCommandEventType& Cmd)
{
	// Broadcast to consumers (TurboTwin module handles highlight/camera dispatch)
	OnPlayerCommandReceived.Broadcast(Cmd);
}

// -----  Player Focus Callbacks  -----

TArray<FString> USTDBMultiplayerSubsystem::ParseSelectedTwinIdsJson(const FString& Json)
{
	TArray<FString> Result;
	if (Json.IsEmpty() || Json == TEXT("[]"))
	{
		return Result;
	}

	TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
	TSharedPtr<FJsonValue> Parsed;
	if (FJsonSerializer::Deserialize(Reader, Parsed) && Parsed.IsValid() && Parsed->Type == EJson::Array)
	{
		const TArray<TSharedPtr<FJsonValue>>& Arr = Parsed->AsArray();
		Result.Reserve(Arr.Num());
		for (const TSharedPtr<FJsonValue>& Val : Arr)
		{
			FString Str;
			if (Val->TryGetString(Str))
			{
				Result.Add(MoveTemp(Str));
			}
		}
	}
	return Result;
}

void USTDBMultiplayerSubsystem::HandlePlayerFocusInsert(const FTmpEventContext& Context, const FTmpPlayerFocusType& NewRow)
{
	UE_LOG(LogSTDBMultiplayerSubsystem, Log, TEXT("HandlePlayerFocusInsert: PresenceId=%llu, SessionId=%llu, FocusedTwin=%s, Selected=%s, LocalPresence=%llu"),
		NewRow.PresenceId, NewRow.SessionId,
		NewRow.FocusedTwinId.bHasValue ? *NewRow.FocusedTwinId.Value : TEXT("(none)"),
		*NewRow.SelectedTwinIdsJson, PresenceId);

	// Local player's selection is handled optimistically in SyncSelectionToMP —
	// subscription callbacks from our own reducers would overwrite with stale data.
	if (bPresenceReady && NewRow.PresenceId == PresenceId) return;

	TArray<FString> TwinIds = ParseSelectedTwinIdsJson(NewRow.SelectedTwinIdsJson);
	if (TwinIds.Num() > 0)
	{
		PlayerSelections.Add(NewRow.PresenceId, MoveTemp(TwinIds));
	}
	else
	{
		PlayerSelections.Remove(NewRow.PresenceId);
	}
	OnPlayerFocusChanged.Broadcast();
}

void USTDBMultiplayerSubsystem::HandlePlayerFocusUpdate(const FTmpEventContext& Context, const FTmpPlayerFocusType& OldRow, const FTmpPlayerFocusType& NewRow)
{
	UE_LOG(LogSTDBMultiplayerSubsystem, Log, TEXT("HandlePlayerFocusUpdate: PresenceId=%llu, SessionId=%llu, Selected=%s"),
		NewRow.PresenceId, NewRow.SessionId, *NewRow.SelectedTwinIdsJson);

	// Local player's selection is handled optimistically in SyncSelectionToMP.
	if (bPresenceReady && NewRow.PresenceId == PresenceId) return;

	// Only broadcast if selection actually changed
	if (OldRow.SelectedTwinIdsJson == NewRow.SelectedTwinIdsJson) return;

	TArray<FString> TwinIds = ParseSelectedTwinIdsJson(NewRow.SelectedTwinIdsJson);
	if (TwinIds.Num() > 0)
	{
		PlayerSelections.Add(NewRow.PresenceId, MoveTemp(TwinIds));
	}
	else
	{
		PlayerSelections.Remove(NewRow.PresenceId);
	}
	OnPlayerFocusChanged.Broadcast();
}

void USTDBMultiplayerSubsystem::HandlePlayerFocusDelete(const FTmpEventContext& Context, const FTmpPlayerFocusType& DeletedRow)
{
	// Local player's selection is handled optimistically in SyncSelectionToMP.
	if (bPresenceReady && DeletedRow.PresenceId == PresenceId) return;

	// View tables deliver updates as insert(new)+delete(old) pairs.
	// The delete of the OLD row can arrive AFTER the insert of the NEW row.
	// Only remove if the current data matches the deleted row (no newer insert landed).
	TArray<FString>* Current = PlayerSelections.Find(DeletedRow.PresenceId);
	if (Current)
	{
		TArray<FString> DeletedTwinIds = ParseSelectedTwinIdsJson(DeletedRow.SelectedTwinIdsJson);
		if (*Current != DeletedTwinIds)
		{
			UE_LOG(LogSTDBMultiplayerSubsystem, Log, TEXT("HandlePlayerFocusDelete: Skipping stale delete for PresenceId=%llu (newer insert already applied)"), DeletedRow.PresenceId);
			return;
		}
	}

	UE_LOG(LogSTDBMultiplayerSubsystem, Log, TEXT("HandlePlayerFocusDelete: Removing selections for PresenceId=%llu"), DeletedRow.PresenceId);

	if (PlayerSelections.Remove(DeletedRow.PresenceId) > 0)
	{
		OnPlayerFocusChanged.Broadcast();
	}
}

void USTDBMultiplayerSubsystem::HandleMySessionInsert(const FTmpEventContext& Context, const FTmpSessionParticipantType& NewRow)
{
	// Skip if this is our own session creation (we're the Owner)
	if (NewRow.Role == ETmpSessionRoleType::Owner) return;

	// Skip if not for our identity
	if (NewRow.UserIdentity != LocalIdentity) return;

	// Look up the session type from discoverable_sessions
	ETmpSessionTypeType SessType = ETmpSessionTypeType::Collaboration;
	if (MpConnection && MpConnection->Db && MpConnection->Db->DiscoverableSessions)
	{
		TArray<FTmpSessionType> Sessions = MpConnection->Db->DiscoverableSessions->Iter();
		for (const FTmpSessionType& S : Sessions)
		{
			if (S.SessionId == NewRow.SessionId)
			{
				SessType = S.SessionType;
				break;
			}
		}
	}

	UE_LOG(LogSTDBMultiplayerSubsystem, Log, TEXT("HandleMySessionInsert: Invited to session %llu (type=%d)"),
		NewRow.SessionId, static_cast<int32>(SessType));

	OnSessionInvitation.Broadcast(static_cast<int64>(NewRow.SessionId), SessType);
}

TArray<FPlayerFocusInfo> USTDBMultiplayerSubsystem::GetAllPlayerFocusStates() const
{
	TArray<FPlayerFocusInfo> Result;
	Result.Reserve(PlayerSelections.Num());
	for (const auto& Pair : PlayerSelections)
	{
		FPlayerFocusInfo Info;
		Info.PresenceId = Pair.Key;
		Info.AvatarColor = GetAvatarColorForPresence(Pair.Key);
		Info.SelectedTwinIds = Pair.Value;
		Result.Add(MoveTemp(Info));
	}
	return Result;
}

FString USTDBMultiplayerSubsystem::GetAvatarColorForPresence(uint64 InPresenceId) const
{
	// Check local player first
	if (InPresenceId == PresenceId && !CachedAvatarColor.IsEmpty())
	{
		return CachedAvatarColor;
	}

	const FMultiplayerRemotePlayerInfo* Info = RemotePlayers.Find(InPresenceId);
	if (Info)
	{
		return Info->AvatarColor;
	}

	// Fallback: non-Player presences (e.g. agents) aren't tracked in RemotePlayers,
	// but their PresenceState row still carries an avatar_color. Look it up via the
	// presence_id unique index so commands sent by agents get the correct color.
	if (MpConnection && MpConnection->Db && MpConnection->Db->PresenceState && MpConnection->Db->PresenceState->PresenceId)
	{
		const FTmpPresenceStateType Found = MpConnection->Db->PresenceState->PresenceId->Find(InPresenceId);
		if (Found.PresenceId == InPresenceId)
		{
			return Found.AvatarColor;
		}
	}
	return FString();
}

// -----  Interpolation  -----

void USTDBMultiplayerSubsystem::TickInterpolation(float DeltaTime)
{
	for (auto& Pair : InterpolationBuffers)
	{
		const uint64 PlayerId = Pair.Key;
		FInterpolationState& State = Pair.Value;

		if (State.SnapshotCount < 2)
		{
			continue;
		}

		FMultiplayerRemotePlayerInfo* Info = RemotePlayers.Find(PlayerId);
		if (!Info)
		{
			continue;
		}

		State.ElapsedTime += DeltaTime;
		const double Alpha = FMath::Clamp(State.ElapsedTime / State.InterpolationDuration, 0.0, 1.0);

		if (State.ElapsedTime <= State.InterpolationDuration)
		{
			// Normal interpolation between From and To
			Info->Position = FMath::Lerp(State.From.Position, State.To.Position, Alpha);
			Info->Rotation = FQuat::Slerp(State.From.Rotation.Quaternion(), State.To.Rotation.Quaternion(), Alpha).Rotator();
			Info->Velocity = FMath::Lerp(State.From.Velocity, State.To.Velocity, Alpha);
			State.bExtrapolating = false;
		}
		else
		{
			const double OvershootTime = State.ElapsedTime - State.InterpolationDuration;

			if (OvershootTime <= MaxExtrapolationTime && State.To.Velocity.SizeSquared() > SMALL_NUMBER)
			{
				// Brief velocity extrapolation beyond last known position
				Info->Position = State.To.Position + State.To.Velocity * OvershootTime;
				Info->Rotation = State.To.Rotation;
				Info->Velocity = State.To.Velocity;
				State.bExtrapolating = true;
			}
			else
			{
				// Freeze at last extrapolated position
				if (!State.bExtrapolating || State.To.Velocity.SizeSquared() > SMALL_NUMBER)
				{
					// First freeze frame: compute final position and apply once
					Info->Position = State.To.Position + State.To.Velocity * FMath::Min(OvershootTime, MaxExtrapolationTime);
					Info->Rotation = State.To.Rotation;
					Info->Velocity = FVector::ZeroVector;
					State.bExtrapolating = true;
					UpdateRemotePawnTransform(PlayerId);
				}
				continue;
			}
		}

		UpdateRemotePawnTransform(PlayerId);
	}
}

// -----  Public API  -----

bool USTDBMultiplayerSubsystem::GetRemotePlayerInfo(int64 InPresenceId, FMultiplayerRemotePlayerInfo& OutInfo) const
{
	const FMultiplayerRemotePlayerInfo* Info = RemotePlayers.Find(static_cast<uint64>(InPresenceId));
	if (Info)
	{
		OutInfo = *Info;
		return true;
	}
	return false;
}

TArray<FMultiplayerRemotePlayerInfo> USTDBMultiplayerSubsystem::GetAllRemotePlayers() const
{
	TArray<FMultiplayerRemotePlayerInfo> Result;
	RemotePlayers.GenerateValueArray(Result);
	return Result;
}

void USTDBMultiplayerSubsystem::SetLocalDisplayName(const FString& NewDisplayName)
{
	if (!bPresenceReady || !MpConnection || !MpConnection->IsActive())
	{
		return;
	}

	CachedDisplayName = NewDisplayName;
	MpConnection->Reducers->UpdateDisplayName(PresenceId, NewDisplayName);

	UE_LOG(LogSTDBMultiplayerSubsystem, Log, TEXT("SetLocalDisplayName: Updated to '%s'"), *NewDisplayName);
}

void USTDBMultiplayerSubsystem::SyncSelectionToMP(const TArray<FString>& TwinIds)
{
	if (!bPresenceReady || !MpConnection || !MpConnection->IsActive())
	{
		return;
	}

	// Deduplicate: compare sorted TwinIds against last synced, skip if same
	TArray<FString> SortedIds = TwinIds;
	SortedIds.Sort();
	if (SortedIds == LastSyncedTwinIds)
	{
		return;
	}
	LastSyncedTwinIds = SortedIds;

	// Optimistic local update: reflect selection in PlayerSelections immediately
	// so the border subsystem can render the local ring without waiting for
	// the server round-trip (subscription callbacks may not fire for self-originated changes).
	if (TwinIds.Num() > 0)
	{
		PlayerSelections.Add(PresenceId, TwinIds);
	}
	else
	{
		PlayerSelections.Remove(PresenceId);
	}
	OnPlayerFocusChanged.Broadcast();

	// Send current session ID so focus/selection data is tagged to the correct session
	FStdbMultiplayerModuleBindingsOptionalUInt64 CurrentSessionOpt;
	CurrentSessionOpt.bHasValue = true;
	CurrentSessionOpt.Value = SessionId;

	// Update focused twin (first selected, or clear if empty)
	FStdbMultiplayerModuleBindingsOptionalString TwinIdOpt;
	FStdbMultiplayerModuleBindingsOptionalString TwinDtmiOpt;

	if (TwinIds.Num() > 0)
	{
		TwinIdOpt.bHasValue = true;
		TwinIdOpt.Value = TwinIds[0];

		// Look up DTMI from Spacetime cache
		FString Dtmi = USTDBFunctionLibrary::GetTwinDtmi(TwinIds[0], CachedConnectionName);
		if (!Dtmi.IsEmpty())
		{
			TwinDtmiOpt.bHasValue = true;
			TwinDtmiOpt.Value = Dtmi;
		}
	}

	MpConnection->Reducers->UpdateFocusedTwin(PresenceId, CurrentSessionOpt, TwinIdOpt, TwinDtmiOpt);

	// Serialize TwinIds as JSON array for UpdateSelectedTwins
	FString JsonArray = TEXT("[");
	for (int32 i = 0; i < TwinIds.Num(); i++)
	{
		if (i > 0) JsonArray += TEXT(",");
		JsonArray += FString::Printf(TEXT("\"%s\""), *TwinIds[i]);
	}
	JsonArray += TEXT("]");

	MpConnection->Reducers->UpdateSelectedTwins(PresenceId, CurrentSessionOpt, JsonArray);

	UE_LOG(LogSTDBMultiplayerSubsystem, Log, TEXT("SyncSelectionToMP: FocusedTwin=%s, SelectedCount=%d"),
		TwinIds.Num() > 0 ? *TwinIds[0] : TEXT("(none)"), TwinIds.Num());
}

// -----  Existing Flow (unchanged)  -----

void USTDBMultiplayerSubsystem::SendHeartbeat()
{
	if (!MpConnection || !MpConnection->IsActive() || !bPresenceReady)
	{
		return;
	}

	MpConnection->Reducers->Heartbeat(PresenceId);

	// Reconcile the session on every beat: the server's word on where this presence is must match
	// where this client believes it is. After a fresh-socket reconnect the re-registration lands
	// the presence in the default session and the reattach re-enters the preserved one, and that
	// re-entry has been seen not to take (a group leader's client in its run's lobby
	// while its presence sat in the default session, so nobody counted it in the room). Re-issuing
	// enter_session is idempotent when it did take.
	if (SessionId != 0 && !bHardReattachInProgress && MpConnection->Db && MpConnection->Db->PresenceState)
	{
		const FTmpPresenceStateType Mine = MpConnection->Db->PresenceState->PresenceId->Find(PresenceId);
		if (Mine.PresenceId == PresenceId && Mine.ActiveSessionId.bHasValue && Mine.ActiveSessionId.Value != SessionId)
		{
			UE_LOG(LogSTDBMultiplayerSubsystem, Warning,
				TEXT("SendHeartbeat: presence %llu is in session %llu on the server but this client is in %llu; re-entering."),
				PresenceId, Mine.ActiveSessionId.Value, SessionId);
			MpConnection->Reducers->EnterSession(PresenceId, SessionId, /*keep_default*/ true);
		}
	}
}

void USTDBMultiplayerSubsystem::SendPositionUpdate()
{
	if (!MpConnection || !MpConnection->IsActive() || !bPresenceReady)
	{
		return;
	}

	UWorld* World = GetTickingWorld(GetGameInstance());
	if (!World)
	{
		return;
	}

	APlayerController* PC = World->GetFirstPlayerController();
	if (!PC)
	{
		return;
	}

	APawn* Pawn = PC->GetPawn();
	if (!Pawn)
	{
		return;
	}

	FVector Location;
	FRotator Rotation;

	if (PC->PlayerCameraManager)
	{
		Location = PC->PlayerCameraManager->GetCameraLocation();
		Rotation = PC->PlayerCameraManager->GetCameraRotation();
	}
	else
	{
		PC->GetPlayerViewPoint(Location, Rotation);  // fallback
	}

	// Compute velocity from position delta
	double CurrentTime = FPlatformTime::Seconds();
	double DeltaTime = CurrentTime - LastPositionTime;
	FVector Velocity = FVector::ZeroVector;
	if (DeltaTime > SMALL_NUMBER)
	{
		Velocity = (Location - LastPosition) / DeltaTime;
	}

	// Settle test for the geodetic pose: has the camera moved since the previous
	// tick of this same 10 Hz timer? 1 uu (1 cm) and 0.05 degrees are below what a
	// user can hold still through, and above float noise in the camera manager.
	const bool bCameraMoved = !Location.Equals(LastPosition, 1.0)
		|| !Rotation.Equals(LastCameraRotation, 0.05f);
	LastCameraRotation = Rotation;

	LastPosition = Location;
	LastPositionTime = CurrentTime;

	// Send current session ID so avatar_state tracks the player's actual session
	FStdbMultiplayerModuleBindingsOptionalUInt64 CurrentSessionOpt;
	CurrentSessionOpt.bHasValue = true;
	CurrentSessionOpt.Value = SessionId;

	MpConnection->Reducers->UpdateAvatarTransform(
		PresenceId,
		CurrentSessionOpt,
		Location.X, Location.Y, Location.Z,
		static_cast<float>(Rotation.Pitch), static_cast<float>(Rotation.Yaw), static_cast<float>(Rotation.Roll),
		static_cast<float>(Velocity.X), static_cast<float>(Velocity.Y), static_cast<float>(Velocity.Z),
		++SequenceNumber
	);

	// The engine-local transform above streams at the full 10 Hz cadence; the
	// geodetic pose rides the same timer but fires ONCE per settle (the web
	// client publishes on chat send instead). Agents ask "what is in my view"
	// about a camera that has stopped, and each write is a second reducer call
	// plus three georeferencing conversions.
	if (bCameraMoved)
	{
		bGeoPosePublished = false;
	}
	else if (!bGeoPosePublished)
	{
		bGeoPosePublished = SendGeoCameraPose(Location, Rotation);
	}
}

bool USTDBMultiplayerSubsystem::SendGeoCameraPose(const FVector& CameraLocation, const FRotator& CameraRotation)
{
	UWorld* World = GetTickingWorld(GetGameInstance());
	if (!World || !MpConnection || !MpConnection->IsActive())
	{
		return false;
	}

	// ENGINE -> GEO throughout this function (the reverse of the GeoToUnreal /
	// GeoOrientationToUnreal direction used when placing twins).
	// UnrealToGeo routes to whichever georeferencing system the project uses
	// (Cesium or AGeoReferencingSystem), so the pose lands in the same WGS84
	// frame the twins were placed in.
	const FGeographicCoordinates Geo = UCoordinateConversionLibrary::UnrealToGeo(World, CameraLocation);

	// Heading and pitch by probing: convert a point one baseline ahead of the
	// camera and read the bearing off the two geographic coordinates.
	// GeoOrientationToUnreal goes the other way, building Forward =
	// North*cos(Heading) + East*sin(Heading) in engine space and then applying the
	// project scene-yaw offset (Cesium path: ESU yaw = Heading - 90). Probing
	// inverts that whole chain, georeference actor transform and scene yaw
	// included, without re-deriving ENU vectors or reaching into the scene-yaw
	// setting, which is private to GeoreferencingFunctionLib.cpp.
	// Two probes, not one: the yaw-only probe keeps the heading defined when the
	// camera looks straight down, the full-forward probe carries the pitch.
	const double ProbeUu = 10000.0; // 100 m; curvature drop over that span is sub-mm
	const FGeographicCoordinates AheadFlat = UCoordinateConversionLibrary::UnrealToGeo(
		World, CameraLocation + FRotator(0.0, CameraRotation.Yaw, 0.0).Vector() * ProbeUu);
	const FGeographicCoordinates AheadFull = UCoordinateConversionLibrary::UnrealToGeo(
		World, CameraLocation + CameraRotation.Vector() * ProbeUu);

	// Degrees -> local metres, flat-earth over a 100 m baseline:
	//   north = dLat_rad * R,  east = dLon_rad * R * cos(lat)
	constexpr double EarthRadiusM = 6378137.0;
	const double CosLat = FMath::Cos(FMath::DegreesToRadians(Geo.Latitude));
	auto ToLocalMetres = [&](const FGeographicCoordinates& To, double& OutNorth, double& OutEast, double& OutUp)
	{
		OutNorth = FMath::DegreesToRadians(To.Latitude - Geo.Latitude) * EarthRadiusM;
		OutEast = FMath::DegreesToRadians(To.Longitude - Geo.Longitude) * EarthRadiusM * CosLat;
		OutUp = To.Altitude - Geo.Altitude;
	};

	double FlatNorth = 0.0, FlatEast = 0.0, FlatUp = 0.0;
	ToLocalMetres(AheadFlat, FlatNorth, FlatEast, FlatUp);

	// With no georeferencing system in the level UnrealToGeo returns a default
	// FGeographicCoordinates for every input, so the 100 m probe comes back with
	// zero displacement. Publishing that would put the avatar on null island.
	// Returning true latches the settle so we do not re-probe at 10 Hz.
	if (FMath::IsNearlyZero(FlatNorth) && FMath::IsNearlyZero(FlatEast))
	{
		UE_LOG(LogSTDBMultiplayerSubsystem, Verbose,
			TEXT("SendGeoCameraPose: no georeferencing system resolved, skipping geo pose"));
		return true;
	}

	double FullNorth = 0.0, FullEast = 0.0, FullUp = 0.0;
	ToLocalMetres(AheadFull, FullNorth, FullEast, FullUp);

	// Compass bearing, the module's convention: 0 = north, clockwise (90 = east).
	//   heading = atan2(east, north), wrapped into [0, 360)
	double HeadingDeg = FMath::RadiansToDegrees(FMath::Atan2(FlatEast, FlatNorth));
	if (HeadingDeg < 0.0)
	{
		HeadingDeg += 360.0;
	}

	// Pitch above the local horizontal plane, positive up:
	//   pitch = atan2(up, hypot(north, east))   (straight up/down gives +/-90)
	const double PitchDeg = FMath::RadiansToDegrees(
		FMath::Atan2(FullUp, FMath::Sqrt(FullNorth * FullNorth + FullEast * FullEast)));

	// Aspect from the viewport, since UCameraComponent::AspectRatio only governs
	// the render when bConstrainAspectRatio is set.
	float Aspect = 16.0f / 9.0f;
	if (GEngine && GEngine->GameViewport)
	{
		FVector2D ViewportSize = FVector2D::ZeroVector;
		GEngine->GameViewport->GetViewportSize(ViewportSize);
		if (ViewportSize.Y > 0.0)
		{
			Aspect = static_cast<float>(ViewportSize.X / ViewportSize.Y);
		}
	}

	APlayerController* PC = World->GetFirstPlayerController();
	float HFovDeg = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetFOVAngle() : 90.0f;
	if (PC && PC->PlayerCameraManager)
	{
		if (AActor* ViewTarget = PC->PlayerCameraManager->GetViewTarget())
		{
			if (UCameraComponent* Cam = ViewTarget->FindComponentByClass<UCameraComponent>())
			{
				HFovDeg = Cam->FieldOfView;
				if (Cam->bConstrainAspectRatio)
				{
					Aspect = Cam->AspectRatio;
				}
			}
		}
	}

	// UCameraComponent::FieldOfView is HORIZONTAL; the module column is vertical:
	//   vfov = 2 * atan( tan(hfov / 2) / aspect )
	const float VFovDeg = FMath::RadiansToDegrees(
		2.0f * FMath::Atan(FMath::Tan(FMath::DegreesToRadians(HFovDeg) * 0.5f) / Aspect));

	FStdbMultiplayerModuleBindingsOptionalUInt64 CurrentSessionOpt;
	CurrentSessionOpt.bHasValue = true;
	CurrentSessionOpt.Value = SessionId;

	// update_avatar_state is the delta reducer: every unset optional leaves its
	// column alone, so this writes the seven geo columns and nothing else. The
	// engine-local transform keeps coming from update_avatar_transform above, and
	// both share the one monotonic sequence number.
	MpConnection->Reducers->UpdateAvatarState(
		PresenceId,
		CurrentSessionOpt,
		FStdbMultiplayerModuleBindingsOptionalDouble(), // position_x
		FStdbMultiplayerModuleBindingsOptionalDouble(), // position_y
		FStdbMultiplayerModuleBindingsOptionalDouble(), // position_z
		FStdbMultiplayerModuleBindingsOptionalFloat(),  // rotation_pitch
		FStdbMultiplayerModuleBindingsOptionalFloat(),  // rotation_yaw
		FStdbMultiplayerModuleBindingsOptionalFloat(),  // rotation_roll
		FStdbMultiplayerModuleBindingsOptionalFloat(),  // look_x
		FStdbMultiplayerModuleBindingsOptionalFloat(),  // look_y
		FStdbMultiplayerModuleBindingsOptionalFloat(),  // look_z
		FStdbMultiplayerModuleBindingsOptionalFloat(),  // velocity_x
		FStdbMultiplayerModuleBindingsOptionalFloat(),  // velocity_y
		FStdbMultiplayerModuleBindingsOptionalFloat(),  // velocity_z
		++SequenceNumber,
		FStdbMultiplayerModuleBindingsOptionalDouble(Geo.Latitude),
		FStdbMultiplayerModuleBindingsOptionalDouble(Geo.Longitude),
		FStdbMultiplayerModuleBindingsOptionalDouble(Geo.Altitude),
		FStdbMultiplayerModuleBindingsOptionalFloat(static_cast<float>(HeadingDeg)),
		FStdbMultiplayerModuleBindingsOptionalFloat(static_cast<float>(PitchDeg)),
		FStdbMultiplayerModuleBindingsOptionalFloat(VFovDeg),
		FStdbMultiplayerModuleBindingsOptionalFloat(Aspect)
	);

	return true;
}

void USTDBMultiplayerSubsystem::CleanupMultiplayer()
{
	UWorld* World = GetGameInstance() ? GetTickingWorld(GetGameInstance()) : nullptr;
	if (World)
	{
		World->GetTimerManager().ClearTimer(HeartbeatTimer);
		World->GetTimerManager().ClearTimer(PositionSyncTimer);
		World->GetTimerManager().ClearTimer(PresenceCheckTimer);
	}

	// Unbind remote player callbacks
	if (bRemoteSubscriptionsBound && MpConnection && MpConnection->Db)
	{
		if (MpConnection->Db->PresenceState)
		{
			MpConnection->Db->PresenceState->OnInsert.RemoveAll(this);
			MpConnection->Db->PresenceState->OnUpdate.RemoveAll(this);
			MpConnection->Db->PresenceState->OnDelete.RemoveAll(this);
		}
		if (MpConnection->Db->PresenceClient)
		{
			MpConnection->Db->PresenceClient->OnInsert.RemoveAll(this);
			MpConnection->Db->PresenceClient->OnDelete.RemoveAll(this);
		}
		if (MpConnection->Db->MyAvatarStates)
		{
			MpConnection->Db->MyAvatarStates->OnInsert.RemoveAll(this);
			MpConnection->Db->MyAvatarStates->OnUpdate.RemoveAll(this);
		}
		if (MpConnection->Db->PlayerCommandEvent)
		{
			MpConnection->Db->PlayerCommandEvent->OnInsert.RemoveAll(this);
		}
		if (bPlayerFocusBound && MpConnection->Db->MyPlayerFocuses)
		{
			MpConnection->Db->MyPlayerFocuses->OnInsert.RemoveAll(this);
			MpConnection->Db->MyPlayerFocuses->OnUpdate.RemoveAll(this);
			MpConnection->Db->MyPlayerFocuses->OnDelete.RemoveAll(this);
		}
		if (MpConnection->Db->UserTokenRequestEvent)
		{
			MpConnection->Db->UserTokenRequestEvent->OnInsert.RemoveAll(this);
		}
		if (MpConnection->Db->DiscoverableSessions)
		{
			MpConnection->Db->DiscoverableSessions->OnInsert.RemoveAll(this);
		}
	}
	bRemoteSubscriptionsBound = false;
	bPlayerFocusBound = false;
	PlayerSelections.Empty();

	// Destroy all remote pawns before clearing player data
	DespawnAllRemotePawns();

	// Broadcast left for all tracked remote players before clearing
	for (const auto& Pair : RemotePlayers)
	{
		OnRemotePlayerLeft.Broadcast(Pair.Value.PresenceId);
	}
	if (RemotePlayers.Num() > 0)
	{
		OnRemotePlayerListChanged.Broadcast();
	}
	RemotePlayers.Empty();
	InterpolationBuffers.Empty();
	UnrealClientsByPresence.Empty();

	// Unsubscribe Spacetime subscriptions so they don't linger on the connection.
	// Only send when the MP socket is still live; during PIE/world teardown the
	// connection is already gone, so Unsubscribe() would just log
	// "WebSocket is not connected". Always clear the local handles.
	const bool bMpLive = MpConnection && MpConnection->IsActive();
	if (SessionDataSubscriptionHandle)
	{
		if (bMpLive) SessionDataSubscriptionHandle->Unsubscribe();
		SessionDataSubscriptionHandle = nullptr;
	}
	if (MpSubscriptionHandle)
	{
		if (bMpLive) MpSubscriptionHandle->Unsubscribe();
		MpSubscriptionHandle = nullptr;
	}
	if (UserTokenRequestSubscriptionHandle)
	{
		if (bMpLive) UserTokenRequestSubscriptionHandle->Unsubscribe();
		UserTokenRequestSubscriptionHandle = nullptr;
	}
	if (ScopePeersSubscriptionHandle)
	{
		if (bMpLive) ScopePeersSubscriptionHandle->Unsubscribe();
		ScopePeersSubscriptionHandle = nullptr;
	}
	if (MpConnection && MpConnection->Db && MpConnection->Db->MyScopePeers)
	{
		MpConnection->Db->MyScopePeers->OnInsert.RemoveAll(this);
		MpConnection->Db->MyScopePeers->OnUpdate.RemoveAll(this);
		MpConnection->Db->MyScopePeers->OnDelete.RemoveAll(this);
	}
	if (ScopePeerAppsSubscriptionHandle)
	{
		if (bMpLive) ScopePeerAppsSubscriptionHandle->Unsubscribe();
		ScopePeerAppsSubscriptionHandle = nullptr;
	}
	if (ChatRoomCommandsSubscriptionHandle)
	{
		if (bMpLive) ChatRoomCommandsSubscriptionHandle->Unsubscribe();
		ChatRoomCommandsSubscriptionHandle = nullptr;
	}
	if (MpConnection && MpConnection->Db && MpConnection->Db->MyScopePeerApps)
	{
		MpConnection->Db->MyScopePeerApps->OnInsert.RemoveAll(this);
		MpConnection->Db->MyScopePeerApps->OnUpdate.RemoveAll(this);
		MpConnection->Db->MyScopePeerApps->OnDelete.RemoveAll(this);
	}
	// The socket is already down here (DisconnectAll ran first); the server dropped this
	// socket's client_scope row when it closed.
	bScopePeersApplied = false;
	bProjectRosterWasActive = false;
	ProjectPresenceIds.Empty();
	ProjectUnrealPresenceIds.Empty();
	ProjectWebPresenceIds.Empty();
	ProjectAppNames.Empty();

	MpConnection = nullptr;
	bPresenceReady = false;
	bSessionDataSubscribed = false;
	// A reattach that was in flight when the session ended can never complete
	// (its applied-callbacks died with the socket). Left set, this flag would
	// make HandleCoreSessionReady skip the subscribe flow for the entire next
	// session — MP would never initialize again until an app restart.
	bHardReattachInProgress = false;
	PendingReattachSessionId = 0;
	PresenceId = 0;
	SessionId = 0;
	// The room belongs to the project being closed; the next one joins its own.
	ProjectChatJoinRequested.Reset();
	ProjectChatJoinProjectId = 0;
	ProjectChatScope.Reset();
	ProjectChatSessionId = 0;
	SequenceNumber = 0;
	CachedConnectionName.Empty();
	CachedDisplayName.Empty();
	CachedAvatarColor.Empty();
	LastPosition = FVector::ZeroVector;
	LastPositionTime = 0.0;
	LastCameraRotation = FRotator::ZeroRotator;
	bGeoPosePublished = false;
	LocalIdentity = FSpacetimeDBIdentity();
	LastSyncedTwinIds.Empty();

	UE_LOG(LogSTDBMultiplayerSubsystem, Log, TEXT("CleanupMultiplayer: State reset"));
}

// -----  Pawn Spawning  -----

void USTDBMultiplayerSubsystem::SetRemotePawnClass(TSubclassOf<APawn> InPawnClass)
{
	RemotePawnClass = InPawnClass;
	UE_LOG(LogSTDBMultiplayerSubsystem, Log, TEXT("SetRemotePawnClass: %s"),
		InPawnClass ? *InPawnClass->GetName() : TEXT("None"));
}

APawn* USTDBMultiplayerSubsystem::GetRemotePawn(int64 InPresenceId) const
{
	const TObjectPtr<APawn>* Found = SpawnedRemotePawns.Find(static_cast<uint64>(InPresenceId));
	return Found ? Found->Get() : nullptr;
}

TMap<int64, APawn*> USTDBMultiplayerSubsystem::GetAllRemotePawns() const
{
	TMap<int64, APawn*> Result;
	for (const auto& Pair : SpawnedRemotePawns)
	{
		if (Pair.Value)
		{
			Result.Add(static_cast<int64>(Pair.Key), Pair.Value.Get());
		}
	}
	return Result;
}

void USTDBMultiplayerSubsystem::SpawnRemotePawn(uint64 InPresenceId)
{
	if (!bAutoSpawnRemotePawns || !RemotePawnClass) return;
	// A pawn whose world was torn down (a level change) is gone: spawn it again.
	if (const TObjectPtr<APawn>* Existing = SpawnedRemotePawns.Find(InPresenceId))
	{
		if (IsValid(Existing->Get())) return;
		SpawnedRemotePawns.Remove(InPresenceId);
	}
	// In the project lobby only people whose Unreal client is in this project get a pawn.
	if (!HasUnrealClientInCurrentRoom(InPresenceId)) return;

	const FMultiplayerRemotePlayerInfo* Info = RemotePlayers.Find(InPresenceId);
	if (!Info) return;

	UWorld* World = GetGameInstance() ? GetTickingWorld(GetGameInstance()) : nullptr;
	if (!World) return;
	// The host holds spawns while this world is about to be replaced; RespawnRemotePawns releases them.
	if (RemotePawnSpawnGate && !RemotePawnSpawnGate(World)) return;

	// Use deferred spawn so we can disable auto-possession before the pawn's lifecycle runs.
	// Without this, pawn classes that set AutoPossessPlayer = Player0 would steal the local
	// player's controller the moment a remote pawn is spawned.
	FTransform SpawnTransform(Info->Rotation.Quaternion(), Info->Position);
	APawn* Pawn = World->SpawnActorDeferred<APawn>(
		RemotePawnClass, SpawnTransform, nullptr, nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Pawn) return;

	Pawn->AutoPossessPlayer = EAutoReceiveInput::Disabled;
	Pawn->AutoPossessAI = EAutoPossessAI::Disabled;
	UGameplayStatics::FinishSpawningActor(Pawn, SpawnTransform);

	SpawnedRemotePawns.Add(InPresenceId, Pawn);

	// Call IRemotePlayerTarget::InitializeRemotePlayer if the pawn implements it
	if (Pawn->Implements<URemotePlayerTarget>())
	{
		IRemotePlayerTarget::Execute_InitializeRemotePlayer(
			Pawn, Info->DisplayName, Info->AvatarColor, Info->AssociatedTwinId);
	}

	UE_LOG(LogSTDBMultiplayerSubsystem, Log,
		TEXT("SpawnRemotePawn: Spawned '%s' for '%s' (PresenceId=%llu)"),
		*RemotePawnClass->GetName(), *Info->DisplayName, InPresenceId);

	OnRemotePawnSpawned.Broadcast(static_cast<int64>(InPresenceId), Pawn);
}

void USTDBMultiplayerSubsystem::DespawnRemotePawn(uint64 InPresenceId)
{
	TObjectPtr<APawn>* Found = SpawnedRemotePawns.Find(InPresenceId);
	if (!Found) return;

	if (*Found && (*Found)->IsValidLowLevel())
	{
		(*Found)->Destroy();
	}
	SpawnedRemotePawns.Remove(InPresenceId);
	InterpolationBuffers.Remove(InPresenceId);

	UE_LOG(LogSTDBMultiplayerSubsystem, Log,
		TEXT("DespawnRemotePawn: Destroyed pawn for PresenceId=%llu"), InPresenceId);
}

void USTDBMultiplayerSubsystem::DespawnAllRemotePawns()
{
	for (auto& Pair : SpawnedRemotePawns)
	{
		if (Pair.Value && Pair.Value->IsValidLowLevel())
		{
			Pair.Value->Destroy();
		}
	}
	SpawnedRemotePawns.Empty();
}

void USTDBMultiplayerSubsystem::UpdateRemotePawnTransform(uint64 InPresenceId)
{
	TObjectPtr<APawn>* Found = SpawnedRemotePawns.Find(InPresenceId);
	if (!Found || !(*Found)) return;

	const FMultiplayerRemotePlayerInfo* Info = RemotePlayers.Find(InPresenceId);
	if (!Info) return;

	APawn* Pawn = Found->Get();
	if (Pawn->Implements<URemotePlayerTarget>())
	{
		IRemotePlayerTarget::Execute_UpdateRemoteTransform(
			Pawn, Info->Position, Info->Rotation, Info->Velocity);
	}
	else
	{
		Pawn->SetActorLocationAndRotation(Info->Position, Info->Rotation);
	}
}

void USTDBMultiplayerSubsystem::UpdateRemotePawnInfo(uint64 InPresenceId)
{
	TObjectPtr<APawn>* Found = SpawnedRemotePawns.Find(InPresenceId);
	if (!Found || !(*Found)) return;

	const FMultiplayerRemotePlayerInfo* Info = RemotePlayers.Find(InPresenceId);
	if (!Info) return;

	APawn* Pawn = Found->Get();
	if (Pawn->Implements<URemotePlayerTarget>())
	{
		IRemotePlayerTarget::Execute_OnRemotePlayerInfoChanged(
			Pawn, Info->DisplayName, Info->AvatarColor, Info->AssociatedTwinId);
	}
}
