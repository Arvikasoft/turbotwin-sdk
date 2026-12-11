// Copyright 2026 Arvikasoft.

#include "Auth/TurboTwinEditorAuthSubsystem.h"

#include "Engine/Engine.h"
#include "ProjectSettings/TurboTwinProjectSettings.h"
#include "WorkOSAuthSubsystem.h"
#include "WorkOSAuthToken.h"
#include "ModuleBindings/TTaSpacetimeDBClient.g.h"
#include "CoreConnectionCreator.h"
#include "ModuleBindings/Tables/TTcModelAssetBindingTable.g.h"
#include "ModuleBindings/Tables/TTcProjectConfigTable.g.h"
#include "ModuleBindings/Tables/TTcTwinAssetBindingTable.g.h"
#include "TurboTwinConfigOverrides.h"
#include "Framework/Notifications/NotificationManager.h"
#include "Widgets/Notifications/SNotificationList.h"

void UTurboTwinEditorAuthSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	// Delegates are bound lazily in LoginAndConnect so PIE-only sessions never pay for this.
}

void UTurboTwinEditorAuthSubsystem::Deinitialize()
{
	ClearConnectWatchdog();
	if (bDelegatesBound)
	{
		if (UWorkOSAuthSubsystem* Auth = GEngine ? GEngine->GetEngineSubsystem<UWorkOSAuthSubsystem>() : nullptr)
		{
			Auth->OnLoginSuccess.RemoveDynamic(this, &UTurboTwinEditorAuthSubsystem::HandleLoginSuccess);
			Auth->OnLoginFailure.RemoveDynamic(this, &UTurboTwinEditorAuthSubsystem::HandleLoginFailure);
			Auth->OnTokenUpdated.RemoveDynamic(this, &UTurboTwinEditorAuthSubsystem::HandleTokenUpdated);
		}
		if (USTDBConnectionManager* ConnMgr = GEngine ? GEngine->GetEngineSubsystem<USTDBConnectionManager>() : nullptr)
		{
			ConnMgr->OnAssetModuleConnected.RemoveDynamic(this, &UTurboTwinEditorAuthSubsystem::HandleAssetConnected);
			ConnMgr->OnAssetModuleDisconnected.RemoveDynamic(this, &UTurboTwinEditorAuthSubsystem::HandleAssetDisconnected);
		}
	}
	DisconnectLinkCore();
	Super::Deinitialize();
}

void UTurboTwinEditorAuthSubsystem::BindDelegatesOnce()
{
	if (bDelegatesBound)
	{
		return;
	}
	UWorkOSAuthSubsystem* Auth = GEngine ? GEngine->GetEngineSubsystem<UWorkOSAuthSubsystem>() : nullptr;
	USTDBConnectionManager* ConnMgr = GEngine ? GEngine->GetEngineSubsystem<USTDBConnectionManager>() : nullptr;
	if (!Auth || !ConnMgr)
	{
		return;
	}
	Auth->OnLoginSuccess.AddDynamic(this, &UTurboTwinEditorAuthSubsystem::HandleLoginSuccess);
	Auth->OnLoginFailure.AddDynamic(this, &UTurboTwinEditorAuthSubsystem::HandleLoginFailure);
	Auth->OnTokenUpdated.AddDynamic(this, &UTurboTwinEditorAuthSubsystem::HandleTokenUpdated);
	ConnMgr->OnAssetModuleConnected.AddDynamic(this, &UTurboTwinEditorAuthSubsystem::HandleAssetConnected);
	ConnMgr->OnAssetModuleDisconnected.AddDynamic(this, &UTurboTwinEditorAuthSubsystem::HandleAssetDisconnected);
	bDelegatesBound = true;
}

void UTurboTwinEditorAuthSubsystem::LoginAndConnect()
{
	// Bind BEFORE StartLogin: the cached-token fast path broadcasts OnLoginSuccess synchronously.
	BindDelegatesOnce();

	UWorkOSAuthSubsystem* Auth = GEngine ? GEngine->GetEngineSubsystem<UWorkOSAuthSubsystem>() : nullptr;
	if (!Auth)
	{
		SetState(ETurboTwinEditorAuthState::Error, TEXT("WorkOS auth subsystem unavailable"));
		return;
	}

	bIntentionalDisconnect = false;

	if (Auth->HasValidToken())
	{
		ConnectAssetNow();
		return;
	}

	if (Auth->IsLoginInProgress())
	{
		SetState(ETurboTwinEditorAuthState::Authenticating, TEXT("Sign-in already in progress — check your browser"));
		return;
	}

	SetState(ETurboTwinEditorAuthState::Authenticating, TEXT("Opening browser for sign-in..."));
	Auth->StartLogin();
}

void UTurboTwinEditorAuthSubsystem::ConnectAssetNow()
{
	UWorkOSAuthSubsystem* Auth = GEngine ? GEngine->GetEngineSubsystem<UWorkOSAuthSubsystem>() : nullptr;
	USTDBConnectionManager* ConnMgr = GEngine ? GEngine->GetEngineSubsystem<USTDBConnectionManager>() : nullptr;
	const UTurboTwinProjectSettings* Settings = UTurboTwinProjectSettings::Get();
	if (!Auth || !ConnMgr || !Settings)
	{
		SetState(ETurboTwinEditorAuthState::Error, TEXT("Required subsystems unavailable"));
		return;
	}
	if (!Auth->HasValidToken())
	{
		SetState(ETurboTwinEditorAuthState::Error, TEXT("No valid token — sign in first"));
		return;
	}
	if (ConnMgr->IsAssetConnected())
	{
		// e.g. a PIE session already opened it; ConnectAssetModule is idempotent but skip the churn.
		bAutoReconnectArmed = true;
		SetState(ETurboTwinEditorAuthState::Connected,
			FString::Printf(TEXT("Connected to %s"), *FSpacetimeConnectionParams::GetAssetModuleName()));
		ConnectLinkCoreNow();
		return;
	}

	const FString MissingSettings = TurboTwinConfig::GetMissingConnectionSettingsMessage();
	if (!MissingSettings.IsEmpty())
	{
		SetState(ETurboTwinEditorAuthState::Error, MissingSettings);
		return;
	}

	const FString ModuleName = FSpacetimeConnectionParams::GetAssetModuleName();
	SetState(ETurboTwinEditorAuthState::Connecting, FString::Printf(TEXT("Connecting to %s..."), *ModuleName));
	StartConnectWatchdog();
	ConnMgr->ConnectAssetModule(Settings->DefaultServerURL, ModuleName, Auth->GetIdToken());
}

void UTurboTwinEditorAuthSubsystem::Disconnect()
{
	bIntentionalDisconnect = true;
	bAutoReconnectArmed = false;
	ClearConnectWatchdog();
	if (USTDBConnectionManager* ConnMgr = GEngine ? GEngine->GetEngineSubsystem<USTDBConnectionManager>() : nullptr)
	{
		ConnMgr->DisconnectAssetModule();
	}
	DisconnectLinkCore();
	OnLinkDataChangedNative.Broadcast();
	SetState(ETurboTwinEditorAuthState::LoggedOut, TEXT("Disconnected (token kept)"));
}

void UTurboTwinEditorAuthSubsystem::Logout()
{
	bIntentionalDisconnect = true;
	bAutoReconnectArmed = false;
	ClearConnectWatchdog();
	if (USTDBConnectionManager* ConnMgr = GEngine ? GEngine->GetEngineSubsystem<USTDBConnectionManager>() : nullptr)
	{
		ConnMgr->DisconnectAssetModule();
	}
	if (UWorkOSAuthSubsystem* Auth = GEngine ? GEngine->GetEngineSubsystem<UWorkOSAuthSubsystem>() : nullptr)
	{
		Auth->CancelPendingLogin(); // StartLogout does not abort an in-flight browser login
		Auth->StartLogout();
	}
	DisconnectLinkCore();
	OnLinkDataChangedNative.Broadcast();
	SetState(ETurboTwinEditorAuthState::LoggedOut, TEXT("Logged out"));
}

FString UTurboTwinEditorAuthSubsystem::GetConnectedIdentityHex() const
{
	if (USTDBConnectionManager* ConnMgr = GEngine ? GEngine->GetEngineSubsystem<USTDBConnectionManager>() : nullptr)
	{
		if (UTTaDbConnection* Conn = ConnMgr->GetAssetConnection())
		{
			FSpacetimeDBIdentity Identity;
			if (Conn->TryGetIdentity(Identity))
			{
				return Identity.ToHex();
			}
		}
	}
	return FString();
}

void UTurboTwinEditorAuthSubsystem::ResetForTests(ETurboTwinEditorAuthState ForceState)
{
	ClearConnectWatchdog();
	bAutoReconnectArmed = false;
	bIntentionalDisconnect = false;
	State = ForceState; // test-only direct set — no OnStateChangedNative broadcast
	StatusMessage.Empty();
}

void UTurboTwinEditorAuthSubsystem::HandleLoginSuccess(const FWorkOSAuthTokenData& TokenData)
{
	// Only advance if WE are waiting on auth — a PIE login must not hijack the editor panel...
	// ...but a fresh valid token while LoggedOut is also fine to ignore; the user clicks Login.
	if (State != ETurboTwinEditorAuthState::Authenticating)
	{
		return;
	}
	ConnectAssetNow();
}

void UTurboTwinEditorAuthSubsystem::HandleLoginFailure(const FString& ErrorMessage)
{
	if (State != ETurboTwinEditorAuthState::Authenticating && State != ETurboTwinEditorAuthState::LoggedOut)
	{
		return;
	}
	SetState(ETurboTwinEditorAuthState::Error, FString::Printf(TEXT("Sign-in failed: %s"), *ErrorMessage));
}

void UTurboTwinEditorAuthSubsystem::HandleAssetConnected(UTTaDbConnection* Connection, FSpacetimeDBIdentity Identity)
{
	ClearConnectWatchdog();
	bAutoReconnectArmed = true;
	SetState(ETurboTwinEditorAuthState::Connected,
		FString::Printf(TEXT("Connected to %s"), *FSpacetimeConnectionParams::GetAssetModuleName()));

	// Same token, same server: bring up the link tables so the Assets tab can tell
	// which assets a twin or model actually uses.
	ConnectLinkCoreNow();
}

void UTurboTwinEditorAuthSubsystem::HandleAssetDisconnected(const FString& Error)
{
	ClearConnectWatchdog();

	if (bIntentionalDisconnect
		|| State == ETurboTwinEditorAuthState::LoggedOut
		|| State == ETurboTwinEditorAuthState::Authenticating)
	{
		// We asked for this drop, or we never owned a connection in this state yet —
		// LoggedOut hasn't tried to connect at all, and Authenticating is still waiting on
		// the WorkOS login and hasn't issued ConnectAssetModule yet. Either way this is a
		// stale echo (e.g. the old connection's async disconnect confirmation arriving after
		// Disconnect() -> immediate LoginAndConnect() moved us into Authenticating) and must
		// not be allowed to kill a session we don't yet — or no longer — attribute to.
		return;
	}

	UWorkOSAuthSubsystem* Auth = GEngine ? GEngine->GetEngineSubsystem<UWorkOSAuthSubsystem>() : nullptr;

	// One automatic reconnect per successful connection: covers token-refresh DisconnectAll()
	// and PIE EndSession teardown. A second consecutive failure lands in Error.
	if (bAutoReconnectArmed && Auth && Auth->HasValidToken())
	{
		bAutoReconnectArmed = false;
		UE_LOG(LogTemp, Log, TEXT("EditorAuth: asset connection dropped (%s) — reconnecting"), *Error);
		ConnectAssetNow();
		return;
	}

	SetState(ETurboTwinEditorAuthState::Error,
		Error.IsEmpty() ? TEXT("Asset module connection closed") : FString::Printf(TEXT("Connection lost: %s"), *Error));
}

void UTurboTwinEditorAuthSubsystem::HandleTokenUpdated(UWorkOSAuthToken* Token)
{
	// Silent refresh: the connection manager DisconnectAll()s and only revives project
	// connections. If our drop callback ran first, reconnect already happened; if the
	// connection somehow survives, do nothing.
	if (State == ETurboTwinEditorAuthState::Connected)
	{
		USTDBConnectionManager* ConnMgr = GEngine ? GEngine->GetEngineSubsystem<USTDBConnectionManager>() : nullptr;
		if (ConnMgr && !ConnMgr->IsAssetConnected())
		{
			ConnectAssetNow();
		}
	}
}

void UTurboTwinEditorAuthSubsystem::SetState(ETurboTwinEditorAuthState NewState, const FString& Message)
{
	if (State == NewState && Message == StatusMessage)
	{
		return;
	}
	const ETurboTwinEditorAuthState OldState = State;
	State = NewState;
	StatusMessage = Message;
	UE_LOG(LogTemp, Log, TEXT("EditorAuth: %d -> %d (%s)"),
		static_cast<int32>(OldState), static_cast<int32>(NewState), *Message);
	OnStateChangedNative.Broadcast(NewState, OldState);
}

void UTurboTwinEditorAuthSubsystem::StartConnectWatchdog()
{
	ClearConnectWatchdog();
	// Core ticker, NOT a world timer — must fire in the editor without PIE.
	WatchdogHandle = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateUObject(this, &UTurboTwinEditorAuthSubsystem::OnWatchdogFired),
		ConnectTimeoutSeconds);
}

bool UTurboTwinEditorAuthSubsystem::OnWatchdogFired(float /*DeltaTime*/)
{
	WatchdogHandle.Reset();
	if (State == ETurboTwinEditorAuthState::Connecting)
	{
		SetState(ETurboTwinEditorAuthState::Error,
			FString::Printf(TEXT("Timed out connecting to %s"), *FSpacetimeConnectionParams::GetAssetModuleName()));
	}
	return false; // one-shot
}

void UTurboTwinEditorAuthSubsystem::ClearConnectWatchdog()
{
	if (WatchdogHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(WatchdogHandle);
		WatchdogHandle.Reset();
	}
}

//~ Begin twin/model links
//
// The Assets tab is asset-module-only by design, but "which assets does a twin
// or model actually use" lives in the PROJECT's core module
// (twin_asset_binding / model_asset_binding). Rather than drag in a whole
// session (ConnectToSpacetimeDB opens core + telemetry + multiplayer and takes
// over the session state), open a core socket here with the two binding
// subscriptions on it and nothing else.
//
// Scope caveat, same as the webclient: this is ONE project's core, so an asset
// bound from another project reads as unlinked.

void UTurboTwinEditorAuthSubsystem::ConnectLinkCoreNow()
{
	if (LinkCoreConnection)
	{
		return; // already open (or opening)
	}

	UWorkOSAuthSubsystem* Auth = GEngine ? GEngine->GetEngineSubsystem<UWorkOSAuthSubsystem>() : nullptr;
	const UTurboTwinProjectSettings* Settings = UTurboTwinProjectSettings::Get();
	if (!Auth || !Settings || !Auth->HasValidToken())
	{
		UE_LOG(LogTemp, Log,
			TEXT("TurboTwinEditorAuth: no token yet — twin/model link filters stay disabled."));
		return;
	}

	// Database naming is {org}-{project}-core, exactly as
	// TurboTwinDirectLoginWidget::AutoConnect composes the session's connection
	// id. Project alone ("{project}-core") is not a database.
	const FString OrgName = TurboTwinConfig::GetOrganizationName().ToLower();
	const FString ProjectName = TurboTwinConfig::GetProjectName().ToLower();
	if (OrgName.IsEmpty() || ProjectName.IsEmpty())
	{
		UE_LOG(LogTemp, Log,
			TEXT("TurboTwinEditorAuth: org/project not configured (org='%s' project='%s') — twin/model link filters stay disabled."),
			*OrgName, *ProjectName);
		return;
	}

	// Deliberately NOT reusing a live session's core connection: whether one
	// exists, which project it points at, and whether anything ever subscribed
	// the binding tables on it all vary independently of this tab. Own the
	// socket and the tab's answer is the same with or without a session.
	const FString CoreModuleName = FString::Printf(TEXT("%s-%s-core"), *OrgName, *ProjectName);
	UE_LOG(LogTemp, Log, TEXT("TurboTwinEditorAuth: connecting '%s' for twin/model links."), *CoreModuleName);

	bLinkTablesApplied = false;
	LinkCoreConnection = CreateCoreConnection(
		Settings->DefaultServerURL,
		CoreModuleName,
		Auth->GetIdToken(),
		this,
		GET_FUNCTION_NAME_CHECKED(UTurboTwinEditorAuthSubsystem, HandleLinkCoreConnected),
		GET_FUNCTION_NAME_CHECKED(UTurboTwinEditorAuthSubsystem, HandleLinkCoreDisconnected));
}

void UTurboTwinEditorAuthSubsystem::DisconnectLinkCore()
{
	bLinkTablesApplied = false;
	bProjectConfigApplied = false;
	if (LinkCoreConnection)
	{
		if (LinkCoreConnection->IsActive())
		{
			LinkCoreConnection->Disconnect();
		}
		LinkCoreConnection = nullptr;
	}
}

UTTcDbConnection* UTurboTwinEditorAuthSubsystem::GetLinkCoreConnection() const
{
	// Only hand out a connection whose snapshot has actually landed: before
	// OnApplied the tables are empty, and an empty table is indistinguishable
	// from "nothing is linked".
	return (bLinkTablesApplied && LinkCoreConnection && LinkCoreConnection->IsActive())
		? LinkCoreConnection.Get()
		: nullptr;
}

void UTurboTwinEditorAuthSubsystem::HandleLinkCoreConnected(UTTcDbConnection* Connection, FSpacetimeDBIdentity /*Identity*/, const FString& /*Token*/)
{
	if (Connection != LinkCoreConnection)
	{
		return; // stale connect event from a socket we already dropped
	}

	if (UTTcSubscriptionBuilder* Builder = Connection->SubscriptionBuilder())
	{
		FTTcOnSubscriptionApplied Applied;
		Applied.BindUFunction(this, FName("HandleLinkSubscriptionApplied"));
		FTTcOnSubscriptionError Failed;
		Failed.BindUFunction(this, FName("HandleLinkSubscriptionError"));
		Builder->OnApplied(Applied)
			->OnError(Failed)
			->Subscribe({
				TEXT("SELECT * FROM twin_asset_binding"),
				TEXT("SELECT * FROM model_asset_binding"),
			});
	}

	// project_config (the Levels view's startup map) on its own builder, so a
	// failure on either side never blinds the other.
	if (UTTcSubscriptionBuilder* ConfigBuilder = Connection->SubscriptionBuilder())
	{
		FTTcOnSubscriptionApplied ConfigApplied;
		ConfigApplied.BindUFunction(this, FName("HandleProjectConfigApplied"));
		ConfigBuilder->OnApplied(ConfigApplied)
			->Subscribe({ TEXT("SELECT * FROM project_config") });
	}
	if (Connection->Db && Connection->Db->ProjectConfig)
	{
		Connection->Db->ProjectConfig->OnInsert.AddDynamic(this, &UTurboTwinEditorAuthSubsystem::HandleProjectConfigRow);
		Connection->Db->ProjectConfig->OnUpdate.AddDynamic(this, &UTurboTwinEditorAuthSubsystem::HandleProjectConfigUpdate);
		Connection->Db->ProjectConfig->OnDelete.AddDynamic(this, &UTurboTwinEditorAuthSubsystem::HandleProjectConfigRow);
	}
	if (Connection->Reducers)
	{
		Connection->Reducers->OnSetStartupMap.AddDynamic(this, &UTurboTwinEditorAuthSubsystem::HandleSetStartupMapResult);
	}
}

void UTurboTwinEditorAuthSubsystem::HandleLinkCoreDisconnected(UTTcDbConnection* Connection, const FString& Error)
{
	if (Connection != LinkCoreConnection)
	{
		return;
	}
	if (!Error.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("TurboTwinEditorAuth: link core connection dropped: %s"), *Error);
	}
	LinkCoreConnection = nullptr;
	bLinkTablesApplied = false;
	bProjectConfigApplied = false;
	// Tell the Assets tab the links are gone, so its filter dims instead of
	// reporting every asset as unlinked.
	OnLinkDataChangedNative.Broadcast();
	OnStartupMapChangedNative.Broadcast();
}

void UTurboTwinEditorAuthSubsystem::HandleLinkSubscriptionApplied(const FTTcSubscriptionEventContext& /*Context*/)
{
	bLinkTablesApplied = true;
	UE_LOG(LogTemp, Log, TEXT("TurboTwinEditorAuth: asset-binding subscription applied (%d twin + %d model rows)."),
		LinkCoreConnection && LinkCoreConnection->Db && LinkCoreConnection->Db->TwinAssetBinding ? LinkCoreConnection->Db->TwinAssetBinding->Count() : -1,
		LinkCoreConnection && LinkCoreConnection->Db && LinkCoreConnection->Db->ModelAssetBinding ? LinkCoreConnection->Db->ModelAssetBinding->Count() : -1);
	OnLinkDataChangedNative.Broadcast();
}

void UTurboTwinEditorAuthSubsystem::HandleLinkSubscriptionError(const FTTcErrorContext& /*Context*/)
{
	// Deploy skew: a core module predating the binding tables rejects this
	// subscription. project_config rides its own builder, so just stay unknown.
	bLinkTablesApplied = false;
	UE_LOG(LogTemp, Warning,
		TEXT("TurboTwinEditorAuth: asset-binding subscription unavailable (core module not republished?) — link filters stay disabled."));
	OnLinkDataChangedNative.Broadcast();
}
//~ End twin/model links

//~ Begin project startup map
bool UTurboTwinEditorAuthSubsystem::GetProjectStartupMap(FString& OutMap) const
{
	OutMap.Reset();
	if (!bProjectConfigApplied || !LinkCoreConnection || !LinkCoreConnection->IsActive()
		|| !LinkCoreConnection->Db || !LinkCoreConnection->Db->ProjectConfig)
	{
		return false;
	}
	// Single-row table (config_id 0); no row = nothing configured yet = no startup map.
	for (const FTTcProjectConfigType& Config : LinkCoreConnection->Db->ProjectConfig->Iter())
	{
		if (Config.StartupMap.bHasValue)
		{
			OutMap = Config.StartupMap.Value;
		}
		break;
	}
	return true;
}

void UTurboTwinEditorAuthSubsystem::HandleProjectConfigApplied(const FTTcSubscriptionEventContext& /*Context*/)
{
	bProjectConfigApplied = true;
	OnStartupMapChangedNative.Broadcast();
}

void UTurboTwinEditorAuthSubsystem::HandleProjectConfigRow(const FTTcEventContext& /*Context*/, const FTTcProjectConfigType& /*Row*/)
{
	OnStartupMapChangedNative.Broadcast();
}

void UTurboTwinEditorAuthSubsystem::HandleProjectConfigUpdate(const FTTcEventContext& /*Context*/, const FTTcProjectConfigType& /*OldRow*/, const FTTcProjectConfigType& /*NewRow*/)
{
	OnStartupMapChangedNative.Broadcast();
}

void UTurboTwinEditorAuthSubsystem::HandleSetStartupMapResult(const FTTcReducerEventContext& Context, const FStdbCoreModuleBindingsOptionalString& /*MapPath*/)
{
	// Success needs no toast: the project_config row update moves the check mark.
	FString Error;
	if (Context.Event.Status.IsFailed())
	{
		Error = Context.Event.Status.GetAsFailed();
	}
	else if (Context.Event.Status.IsOutOfEnergy())
	{
		Error = TEXT("out of energy");
	}
	else
	{
		return;
	}
	UE_LOG(LogTemp, Warning, TEXT("TurboTwinEditorAuth: set_startup_map rejected: %s"), *Error);
	FNotificationInfo Info(FText::Format(NSLOCTEXT("TurboTwinEditorAuth", "SetStartupMapFailed", "Set startup map failed: {0}"), FText::FromString(Error)));
	Info.ExpireDuration = 8.0f;
	if (TSharedPtr<SNotificationItem> Item = FSlateNotificationManager::Get().AddNotification(Info))
	{
		Item->SetCompletionState(SNotificationItem::CS_Fail);
	}
}
//~ End project startup map
