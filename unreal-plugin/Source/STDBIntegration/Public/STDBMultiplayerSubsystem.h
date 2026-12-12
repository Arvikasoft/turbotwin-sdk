// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Tickable.h"
#include "ModuleBindings/TmpSpacetimeDBClient.g.h"
#include "ModuleBindings/Types/TmpPresenceStateType.g.h"
#include "ModuleBindings/Types/TmpPresenceClientType.g.h"
#include "ModuleBindings/Types/TmpAvatarStateType.g.h"
#include "ModuleBindings/Types/TmpPlayerCommandEventType.g.h"
#include "ModuleBindings/Types/TmpCommandTypeType.g.h"
#include "ModuleBindings/Types/TmpPlayerFocusType.g.h"
#include "ModuleBindings/Types/TmpUserTokenRequestEventType.g.h"
#include "ModuleBindings/Types/TmpSessionType.g.h"
#include "ModuleBindings/Types/TmpClientScopeType.g.h"
#include "ModuleBindings/Types/TmpClientAppType.g.h"
// Org bindings: the per-project chat join is gated by the ORG module, and the
// procedure callback signature is declared there.
#include "ModuleBindings/TToSpacetimeDBClient.g.h"
#include "Interfaces/RemotePlayerInterface.h"
#include "STDBMultiplayerSubsystem.generated.h"

class UTmpSubscriptionHandle;

// -----  Interpolation Structs  -----

/** A single network snapshot of a remote player's transform. */
struct FAvatarSnapshot
{
	FVector Position = FVector::ZeroVector;
	FRotator Rotation = FRotator::ZeroRotator;
	FVector Velocity = FVector::ZeroVector;
	uint64 SequenceNumber = 0;
	double ArrivalTime = 0.0;   // FPlatformTime::Seconds() when received
	bool bValid = false;
};

/** Buffered interpolation state for one remote player (Valve-style "one update behind"). */
struct FInterpolationState
{
	FAvatarSnapshot From;
	FAvatarSnapshot To;
	double InterpolationDuration = 0.1;  // Adapted from actual inter-arrival time
	double ElapsedTime = 0.0;
	bool bExtrapolating = false;
	int32 SnapshotCount = 0;             // 0=none, 1=snap, 2+=interp
};

// -----  Structs  -----

/** Information about a player's focus/selection state. */
USTRUCT(BlueprintType)
struct STDBINTEGRATION_API FPlayerFocusInfo
{
	GENERATED_BODY()

	uint64 PresenceId = 0;

	UPROPERTY(BlueprintReadOnly, Category = "TurboTwin|Multiplayer")
	FString AvatarColor;

	UPROPERTY(BlueprintReadOnly, Category = "TurboTwin|Multiplayer")
	TArray<FString> SelectedTwinIds;
};

/** Information about a remote player, decoupled from raw binding types. */
USTRUCT(BlueprintType)
struct STDBINTEGRATION_API FMultiplayerRemotePlayerInfo
{
	GENERATED_BODY()

	uint64 PresenceId = 0;

	UPROPERTY(BlueprintReadOnly, Category = "TurboTwin|Multiplayer")
	FString DisplayName;

	UPROPERTY(BlueprintReadOnly, Category = "TurboTwin|Multiplayer")
	FString AvatarColor;

	UPROPERTY(BlueprintReadOnly, Category = "TurboTwin|Multiplayer")
	FVector Position = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "TurboTwin|Multiplayer")
	FRotator Rotation = FRotator::ZeroRotator;

	UPROPERTY(BlueprintReadOnly, Category = "TurboTwin|Multiplayer")
	FVector Velocity = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "TurboTwin|Multiplayer")
	bool bIsConnected = false;

	ETmpActorTypeType ActorType = ETmpActorTypeType::Player;

	UPROPERTY(BlueprintReadOnly, Category = "TurboTwin|Multiplayer")
	FString AssociatedTwinId;
};

// -----  Delegates  -----

/** Fired when MP presence is ready (joined session, PresenceId known) */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnMultiplayerPresenceReady, int64, PresenceId);

/** Fired when MP session disconnects or cleans up */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnMultiplayerDisconnected);

/** Fired when a remote player joins (presence becomes connected) */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRemotePlayerJoined, int64, PresenceId);

/** Fired when a remote player leaves (presence disconnects or is deleted) */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRemotePlayerLeft, int64, PresenceId);

/** Fired when a remote player's avatar position/rotation changes */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRemotePlayerMoved, int64, PresenceId);

/** Fired when the remote player list changes (join, leave, name/color change) */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnRemotePlayerListChanged);

/** Fired after a remote player pawn is spawned. Projects can customize the pawn here. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnRemotePawnSpawned, int64, PresenceId, APawn*, Pawn);

/** Fired when a player command event is received (after filtering). */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnPlayerCommandReceived, const FTmpPlayerCommandEventType&, Command);

/** Fired when any player's focus/selection state changes. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnPlayerFocusChanged);

/** Fired when session data subscription is applied after joining/switching sessions. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnSessionJoined, int64, SessionId);

/** Fired when leaving a session (before switching to a new one). */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnSessionLeft);

/** Fired when another user or agent invites us to a session (SessionParticipant inserted where we're not Owner). */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnSessionInvitation, int64, SessionId, ETmpSessionTypeType, SessionType);

/** Fired when GetChatSessionId() changes because the open project's chat room was joined. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnChatSessionChanged, int64, ChatSessionId);

/**
 * Manages the local user's multiplayer presence via the TurboTwin MP module,
 * and tracks remote player presences for consumers to react to.
 *
 * Lifecycle:
 *   BackendSubsystem::OnSessionReady  ->  subscribe presence_state + presence_client + session views
 *   ->  JoinSession  ->  poll for presence row  ->  start heartbeat + position sync
 *   ->  bind remote callbacks  ->  OnPresenceReady
 *
 * Consumers bind to OnPresenceReady, OnRemotePlayerJoined/Left/Moved, OnRemotePlayerListChanged.
 */
UCLASS()
class STDBINTEGRATION_API USTDBMultiplayerSubsystem : public UGameInstanceSubsystem, public FTickableGameObject
{
	GENERATED_BODY()

public:

	// -----  USubsystem Interface  -----

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	//~ Begin FTickableGameObject Interface
	virtual void Tick(float DeltaTime) override;
	virtual bool IsTickable() const override;
	virtual TStatId GetStatId() const override;
	virtual ETickableTickType GetTickableTickType() const override { return ETickableTickType::Conditional; }
	//~ End FTickableGameObject Interface

	// -----  Public API  -----

	/** Whether local presence has been established in the MP module */
	UFUNCTION(BlueprintPure, Category = "TurboTwin|Multiplayer")
	bool IsPresenceReady() const { return bPresenceReady; }

	/** The local user's presence ID in the MP module */
	UFUNCTION(BlueprintPure, Category = "TurboTwin|Multiplayer")
	int64 GetPresenceId() const { return static_cast<int64>(PresenceId); }

	/** True if the remote presence currently has at least one client connection of type UnrealClient.
	 *  Gates avatar pawn spawning here, and is the right question for any "is this user in the 3D
	 *  world" check in a game: presence_state.client_type is one value per user, re-derived by the
	 *  server, while this reads the per-connection rows as they arrive. */
	bool HasUnrealClient(uint64 InPresenceId) const;

	/** Whether a presence belongs in the current room's player list and 3D world. In the
	 *  lobby that is the people with a client in the open project (the project's Default
	 *  room replaces the org-wide one); in any other session, or on a server without
	 *  my_scope_peers, everyone the session already admits. Fires OnRemotePlayerListChanged
	 *  when it changes. */
	bool IsInCurrentRoom(uint64 InPresenceId) const;

	/** HasUnrealClient, narrowed like IsInCurrentRoom: in the project lobby it asks whether
	 *  the presence has an Unreal client in THIS project, so someone whose Unreal client is
	 *  in another project is a web user here. Gates remote pawn spawning. */
	bool HasUnrealClientInCurrentRoom(uint64 InPresenceId) const;

	/** The client kinds to show for a presence in the current room, Unreal first. In the
	 *  project lobby these are the kinds of its sockets in THIS project, so a user with Unreal
	 *  and a web tab here has both, and one whose Unreal client is in another project is only
	 *  a web user here. Elsewhere one kind, as before: Unreal when HasUnrealClient, else the
	 *  presence's own client_type. Changes ride OnRemotePlayerListChanged. */
	TArray<ETmpClientTypeType> GetClientTypesInCurrentRoom(uint64 InPresenceId) const;

	/** The app names (set_client_app) behind a presence's sockets of one client kind in the
	 *  open project's room, for the hover on a list's client icon. Empty outside the project
	 *  lobby, on a server without my_scope_peer_apps, and when no socket named its app.
	 *  Changes ride OnRemotePlayerListChanged. */
	TArray<FString> GetClientAppsInCurrentRoom(uint64 InPresenceId, ETmpClientTypeType ClientType) const;

	/** The default session ID the user joined */
	UFUNCTION(BlueprintPure, Category = "TurboTwin|Multiplayer")
	int64 GetSessionId() const { return static_cast<int64>(SessionId); }

	/** The session a chat window shows: the active session while it has a chat of its own
	 *  (Onboarding, Collaboration, Review), otherwise the open project's chat room. 0 until
	 *  that room is joined. Never the org-wide lobby: everyone in the org reads that one. */
	UFUNCTION(BlueprintPure, Category = "TurboTwin|Multiplayer")
	int64 GetChatSessionId() const;

	/** GetChatSessionId's rule, pure so it is testable without a connection.
	 *  @param ActiveType The active session's type; unset while its row has not arrived. */
	static uint64 PickChatSessionId(uint64 ActiveSessionId, uint64 LobbySessionId,
		TOptional<ETmpSessionTypeType> ActiveType, uint64 ProjectRoomId);

	/** Whether a `join_project_session` answer belongs to the project the join asked for.
	 *  The answer names no project, but its room key does: the org module mints `project:{id}`.
	 *  A ProjectId of 0 (no join pending) matches nothing. */
	static bool IsJoinAnswerForProject(const FString& AnswerScope, int32 ProjectId);

	/** HandleCommandEventInsert's filter, pure so it is testable without a connection.
	 *  A command is ours when it targets this presence or nobody, and its session is the
	 *  active session or the chat session (an agent in the project's chat room answers
	 *  from there). While the active session is not set yet, any session passes.
	 *  @param TargetPresenceId The command's target; unset for a session-wide command.
	 *  @param ChatSessionId GetChatSessionId(); 0 matches nothing. */
	static bool AcceptsPlayerCommand(uint64 CommandSessionId, TOptional<uint64> TargetPresenceId,
		uint64 OwnPresenceId, uint64 ActiveSessionId, uint64 ChatSessionId);

	/** Raw access to the MP connection */
	UTmpDbConnection* GetMpConnection() const { return MpConnection; }

	// -----  Remote Player API  -----

	/** Get info for a specific remote player. Returns false if not found. */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Multiplayer")
	bool GetRemotePlayerInfo(int64 InPresenceId, FMultiplayerRemotePlayerInfo& OutInfo) const;

	/** Get info for all currently tracked remote players. */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Multiplayer")
	TArray<FMultiplayerRemotePlayerInfo> GetAllRemotePlayers() const;

	/** Get the number of tracked remote players. */
	UFUNCTION(BlueprintPure, Category = "TurboTwin|Multiplayer")
	int32 GetRemotePlayerCount() const { return RemotePlayers.Num(); }

	/** Get the avatar color for a presence ID (local or remote). Returns empty string if not found. */
	FString GetAvatarColorForPresence(uint64 InPresenceId) const;

	/** Set the local user's display name (calls UpdateDisplayName reducer). */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Multiplayer")
	void SetLocalDisplayName(const FString& NewDisplayName);

	/** Get the local user's cached display name. */
	UFUNCTION(BlueprintPure, Category = "TurboTwin|Multiplayer")
	FString GetLocalDisplayName() const { return CachedDisplayName; }

	// -----  Remote Pawn Spawning API  -----

	/** Set the pawn class to spawn for remote players. Must be called before presence connects. */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Multiplayer")
	void SetRemotePawnClass(TSubclassOf<APawn> InPawnClass);

	/** Get the spawned pawn for a remote player. Returns nullptr if not spawned. */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Multiplayer")
	APawn* GetRemotePawn(int64 InPresenceId) const;

	/** Lets the host hold remote pawn spawns while the world is about to be replaced (a
	 *  startup-map travel: an intro, a level download), so no pawn dies with that world.
	 *  The gate gets the world a pawn would spawn into and returns false to hold it.
	 *  RespawnRemotePawns releases the held spawns. */
	void SetRemotePawnSpawnGate(TFunction<bool(const UWorld*)> InGate) { RemotePawnSpawnGate = MoveTemp(InGate); }

	/** Spawns every remote pawn that is due in the current world, replacing any whose world
	 *  is gone. The host calls it once its level is up, or its travel was abandoned. */
	void RespawnRemotePawns();

	/** Get all currently spawned remote pawns. */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Multiplayer")
	TMap<int64, APawn*> GetAllRemotePawns() const;

	// -----  Session Switching API  -----

	/** Switch to a different session. Tears down current session data and subscribes to new session. */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Multiplayer")
	void EnterSession(int64 NewSessionId);

	/** Leave the current session and return to the server-assigned default (free-roam) session.
	 *  No-op if already in the default session or the default id isn't known yet. */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Multiplayer")
	void LeaveSession();

	/** Sync local twin selection to the multiplayer module. */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Multiplayer")
	void SyncSelectionToMP(const TArray<FString>& TwinIds);

	/** When true (default), SDK automatically spawns/despawns pawns. Set false to handle manually. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TurboTwin|Multiplayer")
	bool bAutoSpawnRemotePawns = true;

	// -----  Delegates  -----

	UPROPERTY(BlueprintAssignable, Category = "TurboTwin|Multiplayer|Events")
	FOnMultiplayerPresenceReady OnPresenceReady;

	UPROPERTY(BlueprintAssignable, Category = "TurboTwin|Multiplayer|Events")
	FOnMultiplayerDisconnected OnMultiplayerDisconnected;

	UPROPERTY(BlueprintAssignable, Category = "TurboTwin|Multiplayer|Events")
	FOnRemotePlayerJoined OnRemotePlayerJoined;

	UPROPERTY(BlueprintAssignable, Category = "TurboTwin|Multiplayer|Events")
	FOnRemotePlayerLeft OnRemotePlayerLeft;

	UPROPERTY(BlueprintAssignable, Category = "TurboTwin|Multiplayer|Events")
	FOnRemotePlayerMoved OnRemotePlayerMoved;

	UPROPERTY(BlueprintAssignable, Category = "TurboTwin|Multiplayer|Events")
	FOnRemotePlayerListChanged OnRemotePlayerListChanged;

	UPROPERTY(BlueprintAssignable, Category = "TurboTwin|Multiplayer|Events")
	FOnRemotePawnSpawned OnRemotePawnSpawned;

	UPROPERTY(BlueprintAssignable, Category = "TurboTwin|Multiplayer|Events")
	FOnPlayerCommandReceived OnPlayerCommandReceived;

	UPROPERTY(BlueprintAssignable, Category = "TurboTwin|Multiplayer|Events")
	FOnPlayerFocusChanged OnPlayerFocusChanged;

	UPROPERTY(BlueprintAssignable, Category = "TurboTwin|Multiplayer|Events")
	FOnSessionJoined OnSessionJoined;

	UPROPERTY(BlueprintAssignable, Category = "TurboTwin|Multiplayer|Events")
	FOnSessionLeft OnSessionLeft;

	UPROPERTY(BlueprintAssignable, Category = "TurboTwin|Multiplayer|Events")
	FOnSessionInvitation OnSessionInvitation;

	UPROPERTY(BlueprintAssignable, Category = "TurboTwin|Multiplayer|Events")
	FOnChatSessionChanged OnChatSessionChanged;

	// -----  Player Focus API  -----

	/** Get focus/selection state for all players (local + remote). */
	TArray<FPlayerFocusInfo> GetAllPlayerFocusStates() const;

	// -----  User Token Relay  -----

	/**
	 * Decides whether an agent's user_token_request_event row gets answered with this
	 * client's WorkOS token. Pure, so it is testable without a connection.
	 * @param Request            The request row.
	 * @param OwnIdentity        This MP connection's own identity.
	 * @param Token              The current WorkOS access token (only checked for emptiness).
	 * @param TokenExpiresAtUnix Token expiry, unix seconds.
	 * @param NowUnix            Current time, unix seconds.
	 * @param OutReason          Why the request is dropped; empty when answering.
	 * @return True when the request should be answered.
	 */
	static bool ShouldAnswerUserTokenRequest(const FTmpUserTokenRequestEventType& Request,
		const FSpacetimeDBIdentity& OwnIdentity, const FString& Token,
		int64 TokenExpiresAtUnix, int64 NowUnix, FString& OutReason);

private:

	// -----  Internal Callbacks (bound to BackendSubsystem delegates)  -----

	/** Called when the core/telemetry/mp session is fully ready */
	UFUNCTION()
	void HandleCoreSessionReady(const FString& ConnectionName);

	/** Called when the core session disconnects */
	UFUNCTION()
	void HandleCoreSessionDisconnected(const FString& ConnectionName);

	/**
	 * Called when a module's transport layer has reconnected on a fresh websocket.
	 * For Module=Multiplayer this triggers HardReattachMp(); other modules are ignored.
	 */
	UFUNCTION()
	void HandleModuleTransportReconnected(const FString& ConnectionName, ESTDBModuleKind Module);

	// -----  Remote Presence Callbacks (bound to table delegates)  -----

	UFUNCTION()
	void HandlePresenceInsert(const FTmpEventContext& Context, const FTmpPresenceStateType& NewRow);

	UFUNCTION()
	void HandlePresenceUpdate(const FTmpEventContext& Context, const FTmpPresenceStateType& OldRow, const FTmpPresenceStateType& NewRow);

	UFUNCTION()
	void HandlePresenceDelete(const FTmpEventContext& Context, const FTmpPresenceStateType& DeletedRow);

	UFUNCTION()
	void HandleAvatarInsert(const FTmpEventContext& Context, const FTmpAvatarStateType& NewRow);

	// -----  PresenceClient Callbacks (per-connection client tracking)  -----

	UFUNCTION()
	void HandlePresenceClientInsert(const FTmpEventContext& Context, const FTmpPresenceClientType& NewRow);

	UFUNCTION()
	void HandlePresenceClientDelete(const FTmpEventContext& Context, const FTmpPresenceClientType& DeletedRow);

	/** Shared avatar update logic. Bound to MyAvatarStates->OnUpdate — the view declares a
	 *  primary_key (SpacetimeDB 2.6.0+), so position changes now arrive as OnUpdate, not delete+insert.
	 *  Also invoked from HandleAvatarInsert for the initial snapshot / freshly-spawned avatars.
	 *  OldRow is unused (the snapshot is built entirely from NewRow). */
	UFUNCTION()
	void HandleAvatarUpdate(const FTmpEventContext& Context, const FTmpAvatarStateType& OldRow, const FTmpAvatarStateType& NewRow);

	UFUNCTION()
	void HandleCommandEventInsert(const FTmpEventContext& Context, const FTmpPlayerCommandEventType& NewRow);

	void DispatchCommand(const FTmpPlayerCommandEventType& Cmd);

	// -----  Player Focus Callbacks (bound to table delegates)  -----

	UFUNCTION()
	void HandlePlayerFocusInsert(const FTmpEventContext& Context, const FTmpPlayerFocusType& NewRow);

	UFUNCTION()
	void HandlePlayerFocusUpdate(const FTmpEventContext& Context, const FTmpPlayerFocusType& OldRow, const FTmpPlayerFocusType& NewRow);

	UFUNCTION()
	void HandlePlayerFocusDelete(const FTmpEventContext& Context, const FTmpPlayerFocusType& DeletedRow);

	/** Fired when a new SessionParticipant row appears for the local user (invitation). */
	UFUNCTION()
	void HandleMySessionInsert(const FTmpEventContext& Context, const FTmpSessionParticipantType& NewRow);

	/** Parse SelectedTwinIdsJson into array of twin IDs. */
	static TArray<FString> ParseSelectedTwinIdsJson(const FString& Json);

	// -----  Internal Flow  -----

	/** Phase 1: Subscribes to presence_state, presence_client, discoverable_sessions, my_sessions, my_session_participants (discovery — always active) */
	void SetupMpSubscription();

	/** Phase 2: Subscribes to session-scoped data (presence, avatar, focus, chat, commands) */
	void SubscribeToSessionData(uint64 InSessionId);

	/** Tears down Phase 2 subscription and clears remote player state */
	void UnsubscribeSessionData();

	/** Called when Phase 2 subscription is confirmed applied by the server */
	UFUNCTION()
	void HandleSessionDataApplied(FTmpSubscriptionEventContext Context);

	/** Called when Phase 2 subscription fails */
	UFUNCTION()
	void HandleSessionDataError(FTmpErrorContext Context);

	/** Called when the MP subscription is confirmed applied by the server */
	UFUNCTION()
	void HandleMpSubscriptionApplied(FTmpSubscriptionEventContext Context);

	/** Called when the MP subscription fails */
	UFUNCTION()
	void HandleMpSubscriptionError(FTmpErrorContext Context);

	/** Binds the connection-level reducer-error logger onto MpConnection (idempotent). */
	void BindReducerErrorLogging();

	/**
	 * Logs any mp reducer that the server rejected and that had no explicit
	 * per-reducer callback bound. Every MP call site in this subsystem (and in the
	 * chat widget) is fire-and-forget, so without this a rejected reducer is
	 * completely silent — see the comment on the definition.
	 */
	UFUNCTION()
	void HandleUnhandledReducerError(const FTmpReducerEventContext& Context, const FString& Error);

	/**
	 * Opens the identity-filtered user_token_request_event subscription on its own
	 * handle, so a failure there never takes the Phase 1 batch down. Idempotent.
	 */
	void SubscribeUserTokenRequests();

	UFUNCTION()
	void HandleUserTokenRequestSubscriptionError(FTmpErrorContext Context);

	/** Answers an agent's user-token request with the current WorkOS token via grant_user_token. */
	UFUNCTION()
	void HandleUserTokenRequestInsert(const FTmpEventContext& Context, const FTmpUserTokenRequestEventType& NewRow);

	/** Logs a rejected grant_user_token with audience and request id. Never logs the token. */
	UFUNCTION()
	void HandleGrantUserTokenResult(const FTmpReducerEventContext& Context, const FSpacetimeDBIdentity& AgentIdentity,
		const FString& Audience, const FString& AccessToken, uint64 ExpiresAtMs, uint64 RequestId);

	/** Logs a rejected heartbeat, and registers again when the server no longer knows this connection. */
	UFUNCTION()
	void HandleHeartbeatResult(const FTmpReducerEventContext& Context, uint64 InPresenceId);

	/** Registers this connection, then polls until our presence row appears (CheckForPresence). */
	void JoinMpSession();

	/** Calls register_presence for this connection, with the display name from the WorkOS token. */
	void RegisterPresenceOnServer();

	/** Timer callback: polls presence_state (filtered by our identity) until our row appears */
	void CheckForPresence();

	/** Called once presence row is found — starts heartbeat, position sync, and remote tracking */
	void OnPresenceEstablished();

	/** Binds to PresenceState and AvatarState table callbacks, performs initial scan */
	void SetupRemotePlayerTracking();

	/**
	 * Hard-reattach the MP module after its websocket was closed and reopened
	 * on a fresh socket. Tears down stale subscription handles and table-event
	 * bindings, re-runs Phase 1 discovery subscription, and queues Phase 2
	 * re-subscription for the preserved SessionId (if any) once presence is
	 * re-established. Reconciles RemotePlayers against the fresh presence scan.
	 */
	void HardReattachMp();

	/**
	 * Diff RemotePlayers against a fresh presence_state scan after reattach.
	 * Despawns+removes stale entries, adds newly-discovered ones, fires join/leave
	 * events per change, then OnRemotePlayerListChanged once at the end.
	 */
	void ReconcileRemotePlayersFromPresenceScan();

	/** Sends a heartbeat to keep presence alive */
	void SendHeartbeat();

	/** Sends camera/pawn position to avatar_state */
	void SendPositionUpdate();

	/**
	 * Writes the geodetic camera pose (WGS84 lat/lon/elev, compass heading, pitch,
	 * vertical FOV, aspect) to avatar_state via update_avatar_state, leaving every
	 * engine-local column untouched. Called from SendPositionUpdate only once the
	 * camera has settled. Returns true if the call was sent.
	 */
	bool SendGeoCameraPose(const FVector& CameraLocation, const FRotator& CameraRotation);

	/** Cleans up timers, remote players, connection, and state */
	void CleanupMultiplayer();

	/** Join the open project's Default CHAT session through the ORG module's
	 *  `join_project_session` procedure — the only place project access can be checked,
	 *  since `{org}-mp` cannot read `project_user` / `project.is_public`. Membership only:
	 *  presence, avatars and cursors stay org-wide. */
	void JoinProjectChatSession();

	/** Keeps the room's scope from the procedure's `{success, data:{scope}}` envelope. */
	UFUNCTION()
	void HandleJoinProjectSessionResult(const FTToProcedureEventContext& Context, const FString& Result, bool bSuccess);

	/** Asks for the join again: at presence time the org connection or its project list may
	 *  not be there yet, and a refused join (no access yet) can succeed after a grant. */
	UFUNCTION()
	void HandleOrgProjectsUpdated();

	/** The room's session row can reach this socket after the procedure answer on the org socket. */
	UFUNCTION()
	void HandleDiscoverableSessionInsert(const FTmpEventContext& Context, const FTmpSessionType& NewRow);

	/** Finds the Default session carrying ProjectChatScope and broadcasts OnChatSessionChanged. */
	void ResolveProjectChatSession();

	/** Opens player_command_event for the project's chat room, so a command the room's agent
	 *  targets at us arrives (Phase 2 filters on the active session only). Idempotent; a no-op
	 *  until the room is resolved. */
	void SubscribeChatRoomCommands();

	/** Tells the server which project room this socket is in (set_client_scope). Sent when the
	 *  join answers and on every new socket: a reconnect has a new connection id, and the server
	 *  dropped the old socket's row. */
	void PushClientScope();

	/** Opens my_scope_peers on its own handle, so an older server without the view fails only
	 *  this subscription and the lists stay org-wide. Idempotent. */
	void SubscribeScopePeers();

	UFUNCTION()
	void HandleScopePeersApplied(FTmpSubscriptionEventContext Context);

	UFUNCTION()
	void HandleScopePeersError(FTmpErrorContext Context);

	UFUNCTION()
	void HandleScopePeerInsert(const FTmpEventContext& Context, const FTmpClientScopeType& NewRow);

	UFUNCTION()
	void HandleScopePeerUpdate(const FTmpEventContext& Context, const FTmpClientScopeType& OldRow, const FTmpClientScopeType& NewRow);

	UFUNCTION()
	void HandleScopePeerDelete(const FTmpEventContext& Context, const FTmpClientScopeType& DeletedRow);

	/** Names this socket's app (set_client_app) on every new socket, as PushClientScope does:
	 *  the display_name the launcher wrote into the install's .turbotwin.json. No manifest or
	 *  no display_name (the editor, an older launcher): nothing is sent, so no app name. */
	void PushClientApp();

	/** Opens my_scope_peer_apps on its own handle, so a server without the view fails only
	 *  this subscription and the lists show no app names. Idempotent. */
	void SubscribeScopePeerApps();

	UFUNCTION()
	void HandleScopePeerAppsApplied(FTmpSubscriptionEventContext Context);

	UFUNCTION()
	void HandleScopePeerAppsError(FTmpErrorContext Context);

	UFUNCTION()
	void HandleScopePeerAppInsert(const FTmpEventContext& Context, const FTmpClientAppType& NewRow);

	UFUNCTION()
	void HandleScopePeerAppUpdate(const FTmpEventContext& Context, const FTmpClientAppType& OldRow, const FTmpClientAppType& NewRow);

	UFUNCTION()
	void HandleScopePeerAppDelete(const FTmpEventContext& Context, const FTmpClientAppType& DeletedRow);

	/** The roster is in effect: the server has my_scope_peers and the open project's room has
	 *  answered. Until then, and after a failed or lost join, the lists stay org-wide. */
	bool IsProjectRosterActive() const;

	/** In the org lobby with the project roster in effect (IsInCurrentRoom's narrowing case). */
	bool IsProjectLobby() const;

	/** Rebuilds the project presence sets from my_scope_peers, then despawns pawns that left
	 *  the room, spawns the ones that entered it, and broadcasts OnRemotePlayerListChanged
	 *  when anything changed. */
	void RefreshProjectPeers();

	/** Despawns remote pawns outside the current room and spawns in-room ones from their
	 *  my_avatar_states row. */
	void ApplyPawnRoomScope();

	// -----  State  -----

	UPROPERTY()
	TObjectPtr<UTmpDbConnection> MpConnection;

	uint64 PresenceId = 0;
	uint64 SessionId = 0;
	/** Server-assigned default (free-roam) session, captured the first time presence resolves.
	 *  `LeaveSession()` returns here. register_presence resets the presence to the ORG-WIDE
	 *  Default on connect, and per-project chat does NOT move it; presence and the
	 *  spatial views stay org-wide. */
	uint64 DefaultSessionId = 0;
	/** Connection prefix we have already asked the org module to join us to, so the
	 *  per-project chat join fires once per project rather than once per presence poll. */
	FString ProjectChatJoinRequested;
	/** The org connection that request went out on: its answer is lost if that socket closes. */
	TWeakObjectPtr<UTToDbConnection> ProjectChatJoinConnection;
	/** Id of the project the last join asked for; 0 when none. A late answer for a project
	 *  closed meanwhile carries another id and is dropped. */
	int32 ProjectChatJoinProjectId = 0;
	/** Room key the org module answered (`project:{id}`). Server-minted, only checked here. */
	FString ProjectChatScope;
	/** The open project's chat room; 0 until joined and its session row has arrived. */
	uint64 ProjectChatSessionId = 0;
	/** my_scope_peers applied on this socket (the server has the view). */
	bool bScopePeersApplied = false;
	/** IsProjectRosterActive() at the last RefreshProjectPeers, to broadcast its flips. */
	bool bProjectRosterWasActive = false;
	/** Presences with a socket in the open project's room (local included). */
	TSet<uint64> ProjectPresenceIds;
	/** The subset whose socket in this room is an Unreal client. */
	TSet<uint64> ProjectUnrealPresenceIds;
	/** The subset whose socket in this room is a web client. */
	TSet<uint64> ProjectWebPresenceIds;
	/** The app names (set_client_app) of each presence's sockets in this room, as (client kind,
	 *  name) pairs. Built with the sets above, so a name change rebuilds the lists too. */
	TMap<uint64, TArray<TPair<ETmpClientTypeType, FString>>> ProjectAppNames;
	uint64 SequenceNumber = 0;
	bool bPresenceReady = false;
	bool bSessionDataSubscribed = false;

	// Project/module prefix, e.g. "turbotwindev-snowdondemo" — the "-core" db name is this
	// plus "-core".
	FString CachedConnectionName;
	FString CachedDisplayName;
	FString CachedAvatarColor;

	FTimerHandle HeartbeatTimer;
	FTimerHandle PositionSyncTimer;
	FTimerHandle PresenceCheckTimer;

	FVector LastPosition = FVector::ZeroVector;
	double LastPositionTime = 0.0;

	/** Camera rotation at the previous position tick, for the geo-pose settle test. */
	FRotator LastCameraRotation = FRotator::ZeroRotator;
	/** True once the geo pose has been published for the current rest position. Cleared
	 *  the moment the camera moves again, so exactly one write happens per settle. */
	bool bGeoPosePublished = false;

	/** Whether we've bound to BackendSubsystem delegates */
	bool bBackendDelegatesBound = false;

	/**
	 * True while HardReattachMp is driving recovery on a fresh MP socket.
	 * Used to suppress the OnSessionReady reconnect short-circuit in
	 * HandleCoreSessionReady so we don't race with the reattach flow.
	 */
	bool bHardReattachInProgress = false;

	/**
	 * Session we were in before the MP socket dropped. Preserved across reattach
	 * so OnPresenceEstablished can re-issue enter_session if re-registration
	 * reset us to the default session. 0 if no preserved session.
	 */
	uint64 PendingReattachSessionId = 0;

	// -----  Interpolation State  -----

	TMap<uint64, FInterpolationState> InterpolationBuffers;

	static constexpr double ExpectedUpdateInterval = 0.1;
	static constexpr double MaxExtrapolationTime = 0.1;
	static constexpr double ExtrapolationThresholdFactor = 1.5;

	void TickInterpolation(float DeltaTime);

	// -----  Remote Player State  -----

	TMap<uint64, FMultiplayerRemotePlayerInfo> RemotePlayers;
	FSpacetimeDBIdentity LocalIdentity;
	bool bRemoteSubscriptionsBound = false;

	/** PresenceId → connection ids of that presence's PresenceClient rows with
	 *  client_type == UnrealClient. Maintained by HandlePresenceClientInsert/Delete
	 *  and seeded from PresenceClient->Iter() in SetupRemotePlayerTracking.
	 *  Gates avatar pawn spawning so web-only presences don't get pawns.
	 *  A set, not a count: one connection seen twice must count once. A plain count
	 *  read 2 for a single Unreal socket after a reseed and never reached 0. */
	TMap<uint64, TSet<FSpacetimeDBConnectionId>> UnrealClientsByPresence;

	// -----  Subscription Handles  -----

	/** Phase 1 (discovery) subscription handle — unsubscribed on cleanup or re-entry */
	UPROPERTY()
	TObjectPtr<UTmpSubscriptionHandle> MpSubscriptionHandle;

	/** Phase 2 (session-scoped) subscription handle — unsubscribed on session switch */
	UPROPERTY()
	TObjectPtr<UTmpSubscriptionHandle> SessionDataSubscriptionHandle;

	/** Identity-scoped user_token_request_event subscription. Session-independent:
	 *  only the full teardowns (HardReattachMp, CleanupMultiplayer) clear it. */
	UPROPERTY()
	TObjectPtr<UTmpSubscriptionHandle> UserTokenRequestSubscriptionHandle;

	/** my_scope_peers, on its own handle. Like the token one, only full teardowns clear it. */
	UPROPERTY()
	TObjectPtr<UTmpSubscriptionHandle> ScopePeersSubscriptionHandle;

	/** my_scope_peer_apps, on its own handle (an older server has no such view). */
	UPROPERTY()
	TObjectPtr<UTmpSubscriptionHandle> ScopePeerAppsSubscriptionHandle;

	/** player_command_event of the project's chat room. Only full teardowns clear it. */
	UPROPERTY()
	TObjectPtr<UTmpSubscriptionHandle> ChatRoomCommandsSubscriptionHandle;

	// -----  Selection Sync State  -----

	TArray<FString> LastSyncedTwinIds;

	// -----  Player Focus Tracking State  -----

	/** PresenceId → selected twin IDs, for all players (local + remote). */
	TMap<uint64, TArray<FString>> PlayerSelections;

	/** Whether player focus callbacks are bound. */
	bool bPlayerFocusBound = false;

	// -----  Pawn Spawning State  -----

	UPROPERTY()
	TSubclassOf<APawn> RemotePawnClass;

	UPROPERTY()
	TMap<uint64, TObjectPtr<APawn>> SpawnedRemotePawns;

	/** SetRemotePawnSpawnGate; unset means spawn into any world. */
	TFunction<bool(const UWorld*)> RemotePawnSpawnGate;

	void SpawnRemotePawn(uint64 InPresenceId);
	void DespawnRemotePawn(uint64 InPresenceId);
	void DespawnAllRemotePawns();
	void UpdateRemotePawnTransform(uint64 InPresenceId);
	void UpdateRemotePawnInfo(uint64 InPresenceId);
};
