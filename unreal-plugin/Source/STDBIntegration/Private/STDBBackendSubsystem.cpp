// Copyright 2026 Arvikasoft.


#include "STDBBackendSubsystem.h"
#include "STDBConnectionManager.h"
#include "STDBSubscriptionManager.h"
#include "WorkOSAuthSubsystem.h"
#include "Engine/Engine.h"
#include "Misc/Base64.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "ModuleBindings/Tables/TTcModuleUserTable.g.h"
#include "ModuleBindings/Types/TTcModuleUserType.g.h"

void USTDBBackendSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	DigitalTwinBackendName = "Spacetime";

	bIsConfigSet = false;
}

ESTDBReconnectReason USTDBBackendSubsystem::GetReconnectReason() const
{
	USTDBConnectionManager* ConnMgr = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
	return ConnMgr ? ConnMgr->GetReconnectReason() : ESTDBReconnectReason::None;
}

bool USTDBBackendSubsystem::InitializeBackend(const TMap<FString, FString>& Config)
{
	return UpdateConnectionConfig(Config);
}

bool USTDBBackendSubsystem::ShutdownBackend()
{
	ConnectionConfig = FSTDBAuthInfo();
	return true;
}

bool USTDBBackendSubsystem::GetConfigParamsNameAndDescription(TMap<FString, FString>& OutNameToDescription)
{
	// Passing FSTDBAuthInfo, the struct representing this backend config
	GetStructFields<FSTDBAuthInfo>(OutNameToDescription);
	return OutNameToDescription.Num() > 0;
}

bool USTDBBackendSubsystem::UpdateConnectionConfig(const TMap<FString, FString>& Config)
{
	FSTDBAuthInfo NewConfig;
	if (ConvertMapToSTDBAuthInfo(Config, NewConfig))
	{
		SetSTDBConnectionInfo(NewConfig);
		bIsConfigSet = true;
		return true;
	}
	else
	{
		bIsConfigSet = false;
		return false;
	}
}

bool USTDBBackendSubsystem::ValidateConnectionConfig(const TMap<FString, FString>& Config)
{
	//Validation is made while converting to struct
	FSTDBAuthInfo STDBConfig;
	if (!ConvertMapToSTDBAuthInfo(Config, STDBConfig))
	{
		return false;
	}

	FString CleanHost = CleanSTDBUrl(STDBConfig.Host);
	STDBConfig.Host = CleanHost;

	if (!IsUrlValid(STDBConfig.Host))
	{
		FString ErrorMessage = "URL not valid";
		UE_LOG(LogTemp, Error, TEXT("Spacetime Config Error: %s"), *ErrorMessage);
		return false;
	}

	return true;
}

bool USTDBBackendSubsystem::GetConnectionConfig(TMap<FString, FString>& OutConfig)
{
	return ConvertSTDBAuthInfoToMap(ConnectionConfig, OutConfig);
}

bool USTDBBackendSubsystem::HasValidConfiguration()
{
	return bIsConfigSet;
}

bool USTDBBackendSubsystem::SetSTDBConnectionInfo(FSTDBAuthInfo NewConnectionInfo)
{
	FSTDBAuthInfo OldAuthenticationInfo;

	bool AllVariablesSet = true;
	bool AllVariablesTheSame = true;

	FString CleanHost = CleanSTDBUrl(NewConnectionInfo.Host);
	NewConnectionInfo.Host = CleanHost;

	if (NewConnectionInfo.Host != ConnectionConfig.Host) {
		AllVariablesTheSame = false;
	}
	if (NewConnectionInfo.ModuleName != ConnectionConfig.ModuleName) {
		AllVariablesTheSame = false;
	}

	ConnectionConfig = NewConnectionInfo;
	bIsConfigSet = true;

	return true;
}

bool USTDBBackendSubsystem::GetSTDBConnectionConfig(FSTDBAuthInfo& OutAuthenticationInfo)
{
	OutAuthenticationInfo = ConnectionConfig;
	return bIsConfigSet;
}

bool USTDBBackendSubsystem::ConvertMapToSTDBAuthInfo(const TMap<FString, FString>& InConfig, FSTDBAuthInfo& OutConfig)
{
    bool ConfigIsValid = true;

    // Host
    if (InConfig.Contains(TEXT("Host")))
    {
        const FString& ConfigValue = InConfig[TEXT("Host")];
        if (!ConfigValue.IsEmpty())
        {
            OutConfig.Host = ConfigValue;
        }
        else
        {
            FString ErrorMessage = TEXT("Host is empty.");
            UE_LOG(LogTemp, Error, TEXT("Spacetime Config Error: %s"), *ErrorMessage);
            ConfigIsValid = false; // Missing required field
        }
    }
    else
    {
        FString ErrorMessage = TEXT("Host not set.");
        UE_LOG(LogTemp, Error, TEXT("Spacetime Config Error: %s"), *ErrorMessage);
        ConfigIsValid = false; // Missing required field
    }

    // ModuleName
    if (InConfig.Contains(TEXT("ModuleName")))
    {
        const FString& ConfigValue = InConfig[TEXT("ModuleName")];
        if (!ConfigValue.IsEmpty())
        {
            OutConfig.ModuleName = ConfigValue;
        }
        else
        {
            FString ErrorMessage = TEXT("ModuleName is empty.");
            UE_LOG(LogTemp, Error, TEXT("Spacetime Config Error: %s"), *ErrorMessage);
            ConfigIsValid = false; // Missing required field
        }
    }
    else
    {
        FString ErrorMessage = TEXT("ModuleName not set.");
        UE_LOG(LogTemp, Error, TEXT("Spacetime Config Error: %s"), *ErrorMessage);
        ConfigIsValid = false; // Missing required field
    }

    return ConfigIsValid;
}

bool USTDBBackendSubsystem::ConvertSTDBAuthInfoToMap(const FSTDBAuthInfo& InConfig, TMap<FString, FString>& OutConfig)
{
	OutConfig.Empty();

	OutConfig.Add(TEXT("Host"), InConfig.Host);
	OutConfig.Add(TEXT("ModuleName"), InConfig.ModuleName);

	return true;
}

bool USTDBBackendSubsystem::IsUrlValid(const FString& Url)
{
	FRegexPattern RegexPattern(TEXT(R"(^[^\s/$.?#].[^\s]*$)"));
	FRegexMatcher Matcher(RegexPattern, Url);
	return Matcher.FindNext();
}

FString USTDBBackendSubsystem::CleanSTDBUrl(const FString& Url)
{
	FString CleanedUrl = Url;
	if (Url.StartsWith(TEXT("http://")))
	{
		CleanedUrl = Url.RightChop(7);  // Remove "http://"
	}
	else if (Url.StartsWith(TEXT("https://")))
	{
		CleanedUrl = Url.RightChop(8);  // Remove "https://"
	}
	return CleanedUrl;
}

//~ Begin Session State Management

void USTDBBackendSubsystem::SetSessionState(ESTDBSessionState NewState)
{
	if (SessionState != NewState)
	{
		SessionState = NewState;
		OnSessionStateChanged.Broadcast(NewState, CurrentConnectionName);
		UE_LOG(LogTemp, Log, TEXT("STDBBackendSubsystem: Session state changed to %d for connection '%s'"),
			static_cast<int32>(NewState), *CurrentConnectionName);
	}
}

void USTDBBackendSubsystem::ResetSessionState()
{
	CurrentConnectionName.Empty();
	SessionState = ESTDBSessionState::Disconnected;
	UserIdentity = FSpacetimeDBIdentity();
	UserRoleType = ETTcModuleRoleType::Reader;
	bHasModuleRole = false;
	ModuleHealth = FSTDBModuleHealthState();
	CachedServerURL.Empty();
	CachedToken.Empty();
	bInternalDelegatesBound = false;
	LastErrorKind = ESTDBSessionErrorKind::None;
	LastErrorMessage.Empty();
	bSessionReachedReady = false;
	bCoreRecoveryPending = false;
	bTelemetryRecoveryPending = false;
}

/**
 * Classifies a raw error message as auth-related or generic connection failure.
 * Returns AuthFailed when the message contains keywords that match how Spacetime
 * (and the underlying WebSocket layer) reports unauthorized / forbidden errors.
 */
static ESTDBSessionErrorKind ClassifyErrorKind(const FString& ErrorMessage)
{
	if (ErrorMessage.IsEmpty())
	{
		return ESTDBSessionErrorKind::Unknown;
	}

	static const TCHAR* AuthKeywords[] = {
		TEXT("unauthorized"),
		TEXT("forbidden"),
		TEXT("401"),
		TEXT("403"),
		TEXT("not authorized"),
		TEXT("does not have access"),
		TEXT("permission denied"),
		TEXT("invalid token"),
		TEXT("token expired")
	};

	for (const TCHAR* Keyword : AuthKeywords)
	{
		if (ErrorMessage.Contains(Keyword, ESearchCase::IgnoreCase))
		{
			return ESTDBSessionErrorKind::AuthFailed;
		}
	}

	return ESTDBSessionErrorKind::ConnectionFailed;
}

//~ End Session State Management

//~ Begin Session Orchestration

bool USTDBBackendSubsystem::StartSTDBSession(const FString& ConnectionName, const FString& ServerURL, const FString& Token)
{
	USTDBConnectionManager* ConnManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
	if (!ConnManager)
	{
		UE_LOG(LogTemp, Error, TEXT("STDBBackendSubsystem::StartSTDBSession - Failed to get ConnectionManager!"));
		SetSessionState(ESTDBSessionState::Error);
		return false;
	}

	// End any existing session first
	EndSTDBSession();

	// Clear any error state carried over from the previous session so UI consumers
	// don't see stale messages during the new connection attempt.
	LastErrorKind = ESTDBSessionErrorKind::None;
	LastErrorMessage.Empty();

	// Cache connection parameters
	CurrentConnectionName = ConnectionName;
	CachedServerURL = ServerURL;
	CachedToken = Token;

	// Bind internal delegates if not already bound
	if (!bInternalDelegatesBound)
	{
		ConnManager->OnConnected.AddDynamic(this, &USTDBBackendSubsystem::HandleConnectionSuccess);
		ConnManager->OnAuthenticationFailed.AddDynamic(this, &USTDBBackendSubsystem::HandleAuthenticationFailed);
		ConnManager->OnModuleDisconnected.AddDynamic(this, &USTDBBackendSubsystem::HandleModuleDisconnected);
		ConnManager->OnModuleReconnected.AddDynamic(this, &USTDBBackendSubsystem::HandleModuleReconnected);
		ConnManager->OnInitialConnectFailed.AddDynamic(this, &USTDBBackendSubsystem::HandleInitialConnectFailed);
		bInternalDelegatesBound = true;
	}

	SetSessionState(ESTDBSessionState::Connecting);

	// Start the connection process (not management connection)
	ConnManager->ConnectToSpacetimeDB(ConnectionName, ServerURL, Token, false);

	UE_LOG(LogTemp, Log, TEXT("STDBBackendSubsystem::StartSTDBSession - Starting session for '%s'"), *ConnectionName);
	return true;
}

bool USTDBBackendSubsystem::StartSTDBManagementSession(const FString& ServerURL, const FString& Token)
{
	USTDBConnectionManager* ConnManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
	if (!ConnManager)
	{
		UE_LOG(LogTemp, Error, TEXT("STDBBackendSubsystem::StartSTDBManagementSession - Failed to get ConnectionManager!"));
		SetSessionState(ESTDBSessionState::Error);
		return false;
	}

	// End any existing session first
	EndSTDBSession();

	// Cache connection parameters
	CurrentConnectionName = ManagementConnectionName;
	CachedServerURL = ServerURL;
	CachedToken = Token;

	// Bind internal delegates if not already bound
	if (!bInternalDelegatesBound)
	{
		ConnManager->OnManagementConnected.AddDynamic(this, &USTDBBackendSubsystem::HandleManagementConnectionSuccess);
		bInternalDelegatesBound = true;
	}

	SetSessionState(ESTDBSessionState::Connecting);

	// Start the management connection process
	ConnManager->ConnectToSpacetimeDB(ManagementConnectionName, ServerURL, Token, true);

	UE_LOG(LogTemp, Log, TEXT("STDBBackendSubsystem::StartSTDBManagementSession - Starting management session"));
	return true;
}

void USTDBBackendSubsystem::EndSTDBSession()
{
	USTDBSubscriptionManager* SubManager = GEngine->GetEngineSubsystem<USTDBSubscriptionManager>();
	USTDBConnectionManager* ConnManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>();

	// Unbind internal delegates
	if (SubManager)
	{
		SubManager->OnUserLoaded.RemoveAll(this);
		SubManager->OnInitialStateSynced.RemoveAll(this);
		SubManager->ResetBindings();
	}

	if (ConnManager)
	{
		ConnManager->OnConnected.RemoveAll(this);
		ConnManager->OnManagementConnected.RemoveAll(this);
		ConnManager->OnAuthenticationFailed.RemoveAll(this);
		ConnManager->OnModuleDisconnected.RemoveAll(this);
		ConnManager->OnModuleReconnected.RemoveAll(this);
		ConnManager->OnInitialConnectFailed.RemoveAll(this);
		ConnManager->DisconnectAll();

		if (ConnManager->GetManagementConnection())
		{
			ConnManager->GetManagementConnection()->Disconnect();
		}

		// The reason describes this session's sockets, and a telemetry or multiplayer recovery
		// leaves it set. Carried over, the next project's first connect reads as a reconnect:
		// no level travel, no teleport, and the connect timeout then ends the session.
		ConnManager->ClearReconnectReason();
	}

	FString PreviousConnection = CurrentConnectionName;
	ResetSessionState();

	if (!PreviousConnection.IsEmpty())
	{
		OnSessionDisconnected.Broadcast(PreviousConnection);
		UE_LOG(LogTemp, Log, TEXT("STDBBackendSubsystem::EndSTDBSession - Ended session for '%s'"), *PreviousConnection);
	}
}

void USTDBBackendSubsystem::StartProjectSubscriptions(const FString& ProjectName)
{
	USTDBSubscriptionManager* SubManager = GEngine->GetEngineSubsystem<USTDBSubscriptionManager>();
	if (!SubManager)
	{
		UE_LOG(LogTemp, Error, TEXT("STDBBackendSubsystem::StartProjectSubscriptions - Failed to get SubscriptionManager!"));
		SetSessionState(ESTDBSessionState::Error);
		return;
	}

	// Bind to initial state synced to know when we're ready
	SubManager->OnInitialStateSynced.RemoveAll(this);
	SubManager->OnInitialStateSynced.AddDynamic(this, &USTDBBackendSubsystem::HandleInitialStateSynced);

	SetSessionState(ESTDBSessionState::Subscribing);

	// Start subscriptions using the project name for both core and telemetry
	SubManager->StartSubscriptions(ProjectName, ProjectName);

	UE_LOG(LogTemp, Log, TEXT("STDBBackendSubsystem::StartProjectSubscriptions - Starting subscriptions for project '%s'"), *ProjectName);
}

//~ End Session Orchestration

//~ Begin Internal Callbacks

void USTDBBackendSubsystem::HandleConnectionSuccess(const FString& ConnectionId, UTTcDbConnection* CoreConnection,
	UTTtDbConnection* TelemetryConnection, FSpacetimeDBIdentity Identity, const FString& TokenRef)
{
	UE_LOG(LogTemp, Log, TEXT("STDBBackendSubsystem::HandleConnectionSuccess - Connected to '%s'"), *ConnectionId);

	UserIdentity = Identity;
	CachedToken = TokenRef; // the token the core admitted; empty at StartSTDBSession when login ran later

	// All modules are connected when OnConnected fires, except Telemetry when the project has
	// none (a new project deploys Core only): then TelemetryConnection is null.
	const USTDBConnectionManager* ConnMgr = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
	ModuleHealth.bTelemetryDeployed = !ConnMgr || ConnMgr->HasTelemetryModule(ConnectionId);
	ModuleHealth.bCoreConnected = true;
	ModuleHealth.bTelemetryConnected = ModuleHealth.bTelemetryDeployed;
	ModuleHealth.bMultiplayerConnected = true;
	if (!ModuleHealth.bTelemetryDeployed)
	{
		UE_LOG(LogTemp, Log, TEXT("STDBBackendSubsystem: Telemetry is not deployed for this project ('%s'); telemetry streams and history stay empty."), *ConnectionId);
	}

	// The normal subscribe flow covers these sockets, so drops recorded while connecting are moot.
	bCoreRecoveryPending = false;
	bTelemetryRecoveryPending = false;

	// A failed first handshake (HandleInitialConnectFailed) that the retries got past.
	LastErrorKind = ESTDBSessionErrorKind::None;
	LastErrorMessage.Empty();

	SetSessionState(ESTDBSessionState::Connected);

	// Open the per-org asset module connection now that we have the server URI +
	// token from the project session. The asset module is a per-org singleton
	// (not in the ConnectionId-keyed map) — see USTDBConnectionManager for the
	// lifecycle. The mount subsystem (UTurboTwinAssetMountSubsystem) waits on
	// FSTDBHelperUtilities::GetAssetConnection() and gracefully degrades if
	// this open call doesn't fire yet.
	if (USTDBConnectionManager* ConnManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>())
	{
		const FString AssetModuleName = FSpacetimeConnectionParams::GetAssetModuleName();
		if (!CachedServerURL.IsEmpty() && !TokenRef.IsEmpty())
		{
			ConnManager->ConnectAssetModule(CachedServerURL, AssetModuleName, TokenRef);
		}
		else
		{
			UE_LOG(LogTemp, Warning,
				TEXT("STDBBackendSubsystem::HandleConnectionSuccess - missing server URL or token; skipping asset module connect"));
		}
	}

	// Update the subscription manager with the new connection
	USTDBSubscriptionManager* SubManager = GEngine->GetEngineSubsystem<USTDBSubscriptionManager>();
	if (SubManager)
	{
		SubManager->UpdateConnectionHandler(ConnectionId, CoreConnection, TelemetryConnection, Identity, TokenRef);

		// Bind delegates for insert/update/delete events on database tables
		SubManager->BindDelegates(ConnectionId, ConnectionId);

		// Try to get identity and subscribe to user data
		if (CoreConnection->TryGetIdentity(UserIdentity))
		{
			SubManager->OnUserLoaded.RemoveAll(this);
			SubManager->OnUserLoaded.AddDynamic(this, &USTDBBackendSubsystem::HandleUserSubscriptionComplete);
			SubManager->SubscribeToUser();
			UE_LOG(LogTemp, Log, TEXT("STDBBackendSubsystem: User subscription requested for identity: %s"), *UserIdentity.ToHex());
		}
	}
}

void USTDBBackendSubsystem::HandleManagementConnectionSuccess(const FString& ConnectionId, UTTcDbConnection* ManagementConnection,
	FSpacetimeDBIdentity Identity, const FString& TokenRef)
{
	UE_LOG(LogTemp, Log, TEXT("STDBBackendSubsystem::HandleManagementConnectionSuccess - Management connected"));

	UserIdentity = Identity;
	SetSessionState(ESTDBSessionState::Connected);

	// Update the subscription manager with the management connection
	USTDBSubscriptionManager* SubManager = GEngine->GetEngineSubsystem<USTDBSubscriptionManager>();
	if (SubManager)
	{
		SubManager->UpdateManagementConnectionHandler(ConnectionId, ManagementConnection, Identity, TokenRef);

		// Subscribe to user data for management
		SubManager->OnUserLoaded.RemoveAll(this);
		SubManager->OnUserLoaded.AddDynamic(this, &USTDBBackendSubsystem::HandleUserSubscriptionComplete);
		SubManager->SubscribeToUser();
		UE_LOG(LogTemp, Log, TEXT("STDBBackendSubsystem: Management user subscription requested for identity: %s"), *Identity.ToHex());
	}
}

void USTDBBackendSubsystem::HandleUserSubscriptionComplete()
{
	UE_LOG(LogTemp, Log, TEXT("STDBBackendSubsystem::HandleUserSubscriptionComplete - User subscription completed"));

	bool bSuccess = ResolveUserRole();

	// Broadcast authentication result
	OnUserAuthenticated.Broadcast(UserRoleType, bSuccess, bHasModuleRole);

	if (bSuccess && bHasModuleRole)
	{
		UE_LOG(LogTemp, Log, TEXT("STDBBackendSubsystem: User authenticated with role: %d"), static_cast<int32>(UserRoleType));
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("STDBBackendSubsystem: User authentication failed or user has no module role"));
	}

	// No role yet: watch the subscribed module_user table for this user's row. The
	// connection is per session, so a stale binding dies with the old connection.
	if (bSuccess && !bHasModuleRole)
	{
		USTDBConnectionManager* ConnectionManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
		UTTcDbConnection* Conn = ConnectionManager ? ConnectionManager->GetCoreConnection(CurrentConnectionName) : nullptr;
		if (Conn && Conn->Db && Conn->Db->ModuleUser)
		{
			Conn->Db->ModuleUser->OnInsert.AddUniqueDynamic(this, &USTDBBackendSubsystem::HandleModuleUserInsert);
			Conn->Db->ModuleUser->OnUpdate.AddUniqueDynamic(this, &USTDBBackendSubsystem::HandleModuleUserUpdate);
		}
	}
}

void USTDBBackendSubsystem::HandleModuleUserInsert(const FTTcEventContext& /*Context*/, const FTTcModuleUserType& NewRow)
{
	if (!bHasModuleRole && NewRow.Identity == UserIdentity)
	{
		UE_LOG(LogTemp, Log, TEXT("STDBBackendSubsystem: module role %d provisioned for this user"), static_cast<int32>(NewRow.Role));
		OnModuleRoleGranted.Broadcast();
	}
}

void USTDBBackendSubsystem::HandleModuleUserUpdate(const FTTcEventContext& Context, const FTTcModuleUserType& /*OldRow*/, const FTTcModuleUserType& NewRow)
{
	HandleModuleUserInsert(Context, NewRow);
}

/** True if the JWT's `role` claim is a WorkOS org admin role. Same values as
 *  shared-jwt-claims `role_is_org_admin`. No signature check: display only. */
static bool TokenRoleIsOrgAdmin(const FString& Jwt)
{
	TArray<FString> Parts;
	if (Jwt.ParseIntoArray(Parts, TEXT("."), false) < 2)
	{
		return false;
	}
	FString Payload = Parts[1].Replace(TEXT("-"), TEXT("+")).Replace(TEXT("_"), TEXT("/"));
	Payload.Append(FString::ChrN((4 - Payload.Len() % 4) % 4, TEXT('=')));
	TArray<uint8> Bytes;
	if (!FBase64::Decode(Payload, Bytes))
	{
		return false;
	}
	const FString Json = FString(FUTF8ToTCHAR(reinterpret_cast<const ANSICHAR*>(Bytes.GetData()), Bytes.Num()));
	TSharedPtr<FJsonObject> Claims;
	FString Role;
	return FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Claims) && Claims.IsValid()
		&& Claims->TryGetStringField(TEXT("role"), Role)
		&& (Role == TEXT("admin") || Role == TEXT("super_admin"));
}

bool USTDBBackendSubsystem::ResolveUserRole()
{
	bHasModuleRole = false;
	UserRoleType = ETTcModuleRoleType::Reader;

	USTDBConnectionManager* ConnectionManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
	if (!ConnectionManager)
	{
		UE_LOG(LogTemp, Error, TEXT("ResolveUserRole: Could not get STDBConnectionManager."));
		return false;
	}

	UTTcDbConnection* Conn = ConnectionManager->GetCoreConnection(CurrentConnectionName);
	if (!Conn || !Conn->Db)
	{
		UE_LOG(LogTemp, Error, TEXT("ResolveUserRole: Invalid Connection or Db"));
		return false;
	}

	if (!Conn->Db->ModuleUser)
	{
		UE_LOG(LogTemp, Error, TEXT("ResolveUserRole: ModuleUser table is not available in the cache."));
		return false;
	}

	FTTcModuleUserType UserRef = Conn->Db->ModuleUser->Identity->Find(UserIdentity);
	FTTcModuleUserType DefaultUser;

	if (UserRef == DefaultUser)
	{
		// A WorkOS org admin has no module_user row: the core grants Writer from the
		// token's role claim (shared-auth effective_role), and our socket proves the
		// connect gate admitted us. Mirror that rule. A forged claim gains nothing:
		// the server re-checks every reducer.
		if (TokenRoleIsOrgAdmin(CachedToken))
		{
			UE_LOG(LogTemp, Log, TEXT("ResolveUserRole: no module_user row; org admin token, using Writer."));
			UserRoleType = ETTcModuleRoleType::Writer;
			bHasModuleRole = true;
			return true;
		}
		UE_LOG(LogTemp, Warning, TEXT("ResolveUserRole: User identity not found in module_user table."));
		return true; // Table accessible, user just has no role
	}

	UserRoleType = UserRef.Role;
	bHasModuleRole = true;
	return true;
}

void USTDBBackendSubsystem::HandleInitialStateSynced()
{
	UE_LOG(LogTemp, Log, TEXT("STDBBackendSubsystem::HandleInitialStateSynced - Initial state synced for '%s'"), *CurrentConnectionName);

	// Mark the session as having reached a live state. HandleModuleDisconnected
	// uses this to distinguish "rejected during initial connect" (likely auth)
	// from "dropped after being live" (likely transport).
	bSessionReachedReady = true;

	SetSessionState(ESTDBSessionState::Ready);
	OnSessionReady.Broadcast(CurrentConnectionName);

	// Clear the reconnect reason now that the full cycle is complete.
	// Downstream handlers (TurboTwinSubsystem) read the reason during the synchronous broadcast above.
	USTDBConnectionManager* ConnMgr = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
	if (ConnMgr && ConnMgr->GetReconnectReason() != ESTDBReconnectReason::None)
	{
		UE_LOG(LogTemp, Log, TEXT("STDBBackendSubsystem: Clearing reconnect reason after full reconnection cycle"));
		ConnMgr->ClearReconnectReason();
	}
}

void USTDBBackendSubsystem::HandleAuthenticationFailed(const FString& ErrorMessage)
{
	// A late sign-in failure (e.g. a fallback browser login timing out after a refresh
	// already succeeded) must not tear down a session that is up on a valid token.
	const UWorkOSAuthSubsystem* Auth = GEngine ? GEngine->GetEngineSubsystem<UWorkOSAuthSubsystem>() : nullptr;
	if ((SessionState == ESTDBSessionState::Ready || SessionState == ESTDBSessionState::Degraded)
		&& Auth && Auth->HasValidToken())
	{
		UE_LOG(LogTemp, Warning, TEXT("STDBBackendSubsystem::HandleAuthenticationFailed - ignored, the session is live on a valid token: %s"), *ErrorMessage);
		return;
	}

	UE_LOG(LogTemp, Error, TEXT("STDBBackendSubsystem::HandleAuthenticationFailed - Auth failed: %s"), *ErrorMessage);

	// Record classification before the state change so OnSessionStateChanged listeners
	// (e.g. TurboTwinSubsystem::HandleBackendSessionStateChanged) can read the reason
	// synchronously and pick an appropriate user-facing message.
	LastErrorKind = ESTDBSessionErrorKind::AuthFailed;
	LastErrorMessage = ErrorMessage;

	SetSessionState(ESTDBSessionState::Error);
}

void USTDBBackendSubsystem::HandleModuleDisconnected(const FString& ConnectionId, ESTDBModuleKind Module, const FString& Error)
{
	// Only handle events for our active session
	if (ConnectionId != CurrentConnectionName)
	{
		return;
	}

	switch (Module)
	{
	case ESTDBModuleKind::Core:         ModuleHealth.bCoreConnected = false; bCoreRecoveryPending = true; break;
	case ESTDBModuleKind::Telemetry:    ModuleHealth.bTelemetryConnected = false; bTelemetryRecoveryPending = true; break;
	case ESTDBModuleKind::Multiplayer:  ModuleHealth.bMultiplayerConnected = false; break;
	}

	UE_LOG(LogTemp, Warning, TEXT("STDBBackendSubsystem: Module %d disconnected for '%s'. Health: Core=%d Tel=%d MP=%d"),
		static_cast<int32>(Module), *ConnectionId,
		ModuleHealth.bCoreConnected, ModuleHealth.bTelemetryConnected, ModuleHealth.bMultiplayerConnected);

	OnModuleHealthChanged.Broadcast(Module, false);

	if (ModuleHealth.IsFullyDisconnected())
	{
		// During token refresh, this is a transient disconnect — use Degraded, not Error,
		// to avoid triggering error toasts and session-end flow in TurboTwinSubsystem.
		if (GetReconnectReason() == ESTDBReconnectReason::TokenRefresh)
		{
			SetSessionState(ESTDBSessionState::Degraded);
		}
		else
		{
			// Classify the failure so the UI can distinguish "access denied" from
			// generic transport errors. Only overwrite the error kind if we haven't
			// already recorded a more specific reason (e.g. HandleAuthenticationFailed
			// ran first for the WorkOS browser-flow case).
			if (LastErrorKind == ESTDBSessionErrorKind::None)
			{
				ESTDBSessionErrorKind Classified = ClassifyErrorKind(Error);

				// Heuristic for the common "wrong user" case: when Spacetime
				// rejects the token at WebSocket upgrade, the close frame carries
				// no reason body, so the SDK reports an empty Error string and
				// keyword matching can't classify it. If the drop happened before
				// the session ever reached Ready, treat it as an auth failure —
				// transient network/transport errors at that stage would normally
				// produce a non-empty reason from the underlying WebSocket layer.
				if (!bSessionReachedReady
					&& Classified != ESTDBSessionErrorKind::AuthFailed)
				{
					UE_LOG(LogTemp, Warning, TEXT("STDBBackendSubsystem: Full disconnect before session reached Ready (reason='%s'); assuming auth rejection"), *Error);
					Classified = ESTDBSessionErrorKind::AuthFailed;
				}

				LastErrorKind = Classified;
				LastErrorMessage = Error;
			}
			SetSessionState(ESTDBSessionState::Error);
		}
	}
	else if (SessionState == ESTDBSessionState::Ready)
	{
		SetSessionState(ESTDBSessionState::Degraded);
	}
}

void USTDBBackendSubsystem::HandleModuleReconnected(const FString& ConnectionId, ESTDBModuleKind Module)
{
	// Only handle events for our active session
	if (ConnectionId != CurrentConnectionName)
	{
		return;
	}

	switch (Module)
	{
	case ESTDBModuleKind::Core:         ModuleHealth.bCoreConnected = true; break;
	case ESTDBModuleKind::Telemetry:    ModuleHealth.bTelemetryConnected = true; break;
	case ESTDBModuleKind::Multiplayer:  ModuleHealth.bMultiplayerConnected = true; break;
	}

	UE_LOG(LogTemp, Log, TEXT("STDBBackendSubsystem: Module %d reconnected for '%s'. Health: Core=%d Tel=%d MP=%d"),
		static_cast<int32>(Module), *ConnectionId,
		ModuleHealth.bCoreConnected, ModuleHealth.bTelemetryConnected, ModuleHealth.bMultiplayerConnected);

	OnModuleHealthChanged.Broadcast(Module, true);

	// Every module reconnect happens on a brand-new websocket (both NetworkDrop and
	// TokenRefresh paths in STDBConnectionManager call DisconnectAll + Connect),
	// so the server has no subscription state for this module. Notify per-module
	// subscription owners so they can re-subscribe and reconcile cached tables.
	// Fire before the state transition so listeners see the signal regardless of
	// which branch runs below.
	OnModuleTransportReconnected.Broadcast(ConnectionId, Module);

	if (ModuleHealth.IsFullyConnected())
	{
		if (SessionState == ESTDBSessionState::Error)
		{
			// Error means all modules disconnected: every socket is fresh and the
			// server holds no subscription state. Rebuild the full core subscription
			// set (digital_twin, properties, models, ...) plus any explicit extra
			// tables on the new connections.
			UE_LOG(LogTemp, Log, TEXT("STDBBackendSubsystem: Recovering from Error - re-subscribing to project '%s'"), *CurrentConnectionName);
			RecoverCoreSubscriptionsAfterReconnect();
		}
		else if (SessionState == ESTDBSessionState::Degraded)
		{
			// Partial-disconnect recovery. Recover every socket replaced and not yet recovered
			// (bCoreRecoveryPending / bTelemetryRecoveryPending), not just the module that came
			// back last: drops overlap (e.g. Core and Telemetry both down, Core back first).
			// Sockets that stayed alive are left alone, so delegates are never double-bound:
			//  - Core: its websocket is new and carries no subscriptions, so rebuild the core
			//    subscriptions (this also replays telemetry if that socket was replaced too).
			//    StartProjectSubscriptions drives the session back to Ready via
			//    HandleInitialStateSynced, so don't force Ready here.
			//  - Telemetry: its websocket is new and holds no telemetry subscription
			//    state, so replay the telemetry subscriptions directly.
			//  - Multiplayer: already reattached above via OnModuleTransportReconnected.
			if (bCoreRecoveryPending)
			{
				UE_LOG(LogTemp, Log, TEXT("STDBBackendSubsystem: Core dropped during Degraded - rebuilding core subscriptions for '%s'"), *CurrentConnectionName);
				RecoverCoreSubscriptionsAfterReconnect();
			}
			else
			{
				if (bTelemetryRecoveryPending)
				{
					UE_LOG(LogTemp, Log, TEXT("STDBBackendSubsystem: Telemetry dropped during Degraded - replaying telemetry subscriptions for '%s'"), *CurrentConnectionName);
					RecoverTelemetrySubscriptionsAfterReconnect();
				}
				SetSessionState(ESTDBSessionState::Ready);
				OnSessionReady.Broadcast(CurrentConnectionName);
			}
		}
	}
}

void USTDBBackendSubsystem::HandleInitialConnectFailed(const FString& ConnectionId, const FString& Error)
{
	if (ConnectionId != CurrentConnectionName)
	{
		return;
	}

	// The handshake itself failed (the server or gateway is unreachable or answering 5xx), so
	// this is not the auth heuristic in HandleModuleDisconnected. The connection manager keeps
	// retrying; HandleConnectionSuccess moves the session on when every module is in.
	UE_LOG(LogTemp, Warning, TEXT("STDBBackendSubsystem: Initial connect failing for '%s' (%s); retrying"), *ConnectionId, *Error);
	LastErrorKind = ESTDBSessionErrorKind::ConnectionFailed;
	LastErrorMessage = Error;
	SetSessionState(ESTDBSessionState::Error);
}

void USTDBBackendSubsystem::RecoverCoreSubscriptionsAfterReconnect()
{
	USTDBSubscriptionManager* SubManager = GEngine->GetEngineSubsystem<USTDBSubscriptionManager>();
	USTDBConnectionManager* ConnMgr = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
	if (!SubManager || !ConnMgr)
	{
		UE_LOG(LogTemp, Error, TEXT("STDBBackendSubsystem::RecoverCoreSubscriptionsAfterReconnect - Missing subsystem (SubManager=%d, ConnMgr=%d)"),
			SubManager != nullptr, ConnMgr != nullptr);
		return;
	}

	// Covers both sockets (telemetry is replayed below if it was replaced), so nothing stays owed.
	bCoreRecoveryPending = false;
	bTelemetryRecoveryPending = false;

	// Auto-reconnect (NetworkDrop / TokenRefresh) does not re-fire OnConnected, so the
	// SubscriptionManager's PrimarySTDBConnection still points at the dead socket. Repoint
	// it at the fresh connections before re-subscribing. UpdateConnectionHandler only swaps
	// in a connection when the cached one is null or inactive, so this is a no-op when the
	// pointers are already current.
	UTTcDbConnection* CoreConnection = ConnMgr->GetCoreConnection(CurrentConnectionName);
	UTTtDbConnection* TelemetryConnection = ConnMgr->GetTelemetryConnection(CurrentConnectionName);
	SubManager->UpdateConnectionHandler(CurrentConnectionName, CoreConnection, TelemetryConnection, UserIdentity, FString());

	// Re-bind table event delegates to the fresh socket's table objects.
	SubManager->BindDelegates(CurrentConnectionName, CurrentConnectionName);

	// Re-issue the base project subscriptions (digital_twin, properties, models, ...).
	StartProjectSubscriptions(CurrentConnectionName);

	// Replay explicit per-twin extra-table subscriptions (SubscribeToTablesForTwin), which
	// are otherwise lost because the reconnect path never re-runs them.
	SubManager->ResubscribeAllExtraTables();

	// If the telemetry socket was replaced too (full disconnect, or Core and Telemetry both
	// dropped while Degraded), UpdateConnectionHandler above already repointed it, so replay the
	// telemetry subscriptions. ResubscribeAllTelemetry skips the replay when that socket survived.
	SubManager->ResubscribeAllTelemetry();
}

void USTDBBackendSubsystem::RecoverTelemetrySubscriptionsAfterReconnect()
{
	USTDBSubscriptionManager* SubManager = GEngine->GetEngineSubsystem<USTDBSubscriptionManager>();
	USTDBConnectionManager* ConnMgr = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
	if (!SubManager || !ConnMgr)
	{
		UE_LOG(LogTemp, Error, TEXT("STDBBackendSubsystem::RecoverTelemetrySubscriptionsAfterReconnect - Missing subsystem (SubManager=%d, ConnMgr=%d)"),
			SubManager != nullptr, ConnMgr != nullptr);
		return;
	}

	bTelemetryRecoveryPending = false;

	// Repoint the telemetry connection at the fresh socket. The core connection stayed
	// alive, so UpdateConnectionHandler leaves PrimarySTDBConnection untouched (still active)
	// and only swaps in the new telemetry connection.
	UTTcDbConnection* CoreConnection = ConnMgr->GetCoreConnection(CurrentConnectionName);
	UTTtDbConnection* TelemetryConnection = ConnMgr->GetTelemetryConnection(CurrentConnectionName);
	SubManager->UpdateConnectionHandler(CurrentConnectionName, CoreConnection, TelemetryConnection, UserIdentity, FString());

	SubManager->ResubscribeAllTelemetry();
}

//~ End Internal Callbacks