// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "EditorSubsystem.h"
#include "STDBConnectionManager.h"     // FSpacetimeDBIdentity + asset delegate param types
#include "ModuleBindings/TTcSpacetimeDBClient.g.h" // UTTcDbConnection + subscription context types
                                               // (same precedent as STDBSubscriptionManager.h)
#include "WorkOSAuthTokenData.h"       // FWorkOSAuthTokenData
#include "Containers/Ticker.h"
#include "TurboTwinEditorAuthSubsystem.generated.h"

class UTTaDbConnection;
class UWorkOSAuthToken;

/** State of the editor-time (no PIE) login + asset-module connection flow. */
UENUM()
enum class ETurboTwinEditorAuthState : uint8
{
	/** No valid token in use by this flow (may still have a cached token on disk). */
	LoggedOut,
	/** WorkOS browser PKCE login in flight. */
	Authenticating,
	/** Token valid, asset-module WebSocket connecting. */
	Connecting,
	/** Asset module connected. */
	Connected,
	/** Login or connection failed; StatusMessage carries the reason. */
	Error
};

/** Native delegate for Slate (args: NewState, OldState). */
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnEditorAuthStateChangedNative, ETurboTwinEditorAuthState, ETurboTwinEditorAuthState);

/**
 * @brief Editor-time login + asset-module-only connection for the TurboTwin Editor tab.
 *
 * Drives UWorkOSAuthSubsystem (browser PKCE) then USTDBConnectionManager::ConnectAssetModule
 * directly. Deliberately does NOT use UTurboTwinSubsystem::BeginLogin — that flow hard-wires
 * an org-DB connect and its Connected state means "project session live".
 *
 * Owns reconnect: the connection manager has no auto-reconnect for the asset module (token
 * refresh DisconnectAll()s it and only revives project connections), so this subsystem
 * re-issues ConnectAssetModule after unexpected drops while it holds a valid token.
 */
UCLASS()
class TURBOTWINEDITOR_API UTurboTwinEditorAuthSubsystem : public UEditorSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** Start the flow: cached/valid token connects immediately, otherwise opens the browser. */
	void LoginAndConnect();

	/** Drop the asset connection, keep the WorkOS token. Returns to LoggedOut. */
	void Disconnect();

	/** Drop the asset connection AND log out of WorkOS (clears the stored token). */
	void Logout();

	ETurboTwinEditorAuthState GetState() const { return State; }
	FString GetStatusMessage() const { return StatusMessage; }

	/** Identity of the live asset connection as hex, or empty when not connected. */
	FString GetConnectedIdentityHex() const;

	/** Fired on every state change (native, for Slate AddRaw/AddSP binding). */
	FOnEditorAuthStateChangedNative OnStateChangedNative;

	//~ Begin twin/model links (Assets tab "Linked to twin/model" filter)
	/**
	 * The core connection carrying twin_asset_binding / model_asset_binding, or
	 * nullptr while nothing is subscribed. This subsystem owns the connection
	 * and its two subscriptions, so the answer does not depend on whether a
	 * project session happens to be running.
	 */
	UTTcDbConnection* GetLinkCoreConnection() const;

	/** Fired when the link snapshot changes: subscription applied, or connection dropped. */
	FSimpleMulticastDelegate OnLinkDataChangedNative;
	//~ End twin/model links

	//~ Begin project startup map (Levels view)
	/**
	 * @brief The configured project's startup map (project_config.startup_map), read over
	 * the link core connection, which also subscribes project_config.
	 * @param OutMap Receives the map's long package path, or empty when none is set.
	 * @return False while unknown: no link core connection, or its project_config
	 *         snapshot has not landed yet.
	 */
	bool GetProjectStartupMap(FString& OutMap) const;

	/** @brief Fired when the project_config snapshot lands, its row changes, or the connection drops. */
	FSimpleMulticastDelegate OnStartupMapChangedNative;

	UFUNCTION() void HandleProjectConfigApplied(const FTTcSubscriptionEventContext& Context);
	UFUNCTION() void HandleProjectConfigRow(const FTTcEventContext& Context, const FTTcProjectConfigType& Row);
	UFUNCTION() void HandleProjectConfigUpdate(const FTTcEventContext& Context, const FTTcProjectConfigType& OldRow, const FTTcProjectConfigType& NewRow);
	/** @brief Toasts a rejected set_startup_map call (for example a viewer role); success shows via the row update. */
	UFUNCTION() void HandleSetStartupMapResult(const FTTcReducerEventContext& Context, const FStdbCoreModuleBindingsOptionalString& MapPath);
	//~ End project startup map


	/**
	 * Test hook: force state (default LoggedOut), clear message + reconnect arm, cancel the
	 * watchdog. ForceState sets State directly WITHOUT broadcasting OnStateChangedNative —
	 * test-only, used to deterministically reach a state (e.g. Authenticating) that isn't
	 * otherwise reachable without a live WorkOS/network round trip.
	 */
	void ResetForTests(ETurboTwinEditorAuthState ForceState = ETurboTwinEditorAuthState::LoggedOut);

	//~ Delegate handlers — public so automation tests can drive the state machine directly.
	UFUNCTION() void HandleLoginSuccess(const FWorkOSAuthTokenData& TokenData);
	UFUNCTION() void HandleLoginFailure(const FString& ErrorMessage);
	UFUNCTION() void HandleAssetConnected(UTTaDbConnection* Connection, FSpacetimeDBIdentity Identity);
	UFUNCTION() void HandleAssetDisconnected(const FString& Error);
	UFUNCTION() void HandleTokenUpdated(UWorkOSAuthToken* Token);
	UFUNCTION() void HandleLinkCoreConnected(UTTcDbConnection* Connection, FSpacetimeDBIdentity Identity, const FString& Token);
	UFUNCTION() void HandleLinkCoreDisconnected(UTTcDbConnection* Connection, const FString& Error);
	UFUNCTION() void HandleLinkSubscriptionApplied(const FTTcSubscriptionEventContext& Context);
	UFUNCTION() void HandleLinkSubscriptionError(const FTTcErrorContext& Context);

private:
	void SetState(ETurboTwinEditorAuthState NewState, const FString& Message = TEXT(""));
	void BindDelegatesOnce();
	/** Issue ConnectAssetModule with the current token; requires HasValidToken. */
	void ConnectAssetNow();
	/**
	 * Open a core connection for the configured project purely to read the two
	 * asset-binding tables. Idempotent; a live session's core is deliberately
	 * not reused, since nothing guarantees it points at this project or ever
	 * subscribed the binding tables.
	 */
	void ConnectLinkCoreNow();
	void DisconnectLinkCore();
	void StartConnectWatchdog();
	void ClearConnectWatchdog();
	bool OnWatchdogFired(float DeltaTime);

	ETurboTwinEditorAuthState State = ETurboTwinEditorAuthState::LoggedOut;
	FString StatusMessage;
	bool bDelegatesBound = false;
	/** Armed on Connected; a single automatic reconnect is spent on unexpected disconnect. */
	bool bAutoReconnectArmed = false;
	/** Set around intentional Disconnect/Logout so the drop callback doesn't reconnect. */
	bool bIntentionalDisconnect = false;
	/** Link-only core connection owned by this subsystem (see ConnectLinkCoreNow). */
	UPROPERTY()
	TObjectPtr<UTTcDbConnection> LinkCoreConnection;
	/** True once the binding subscription applied on LinkCoreConnection. */
	bool bLinkTablesApplied = false;
	/** True once the project_config subscription applied on LinkCoreConnection. */
	bool bProjectConfigApplied = false;

	FTSTicker::FDelegateHandle WatchdogHandle;
	static constexpr float ConnectTimeoutSeconds = 30.0f;
};
