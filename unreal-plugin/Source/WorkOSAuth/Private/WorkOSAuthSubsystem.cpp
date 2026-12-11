// Copyright 2026 Arvikasoft.

#include "WorkOSAuthSubsystem.h"
#include "WorkOSAuthLogin.h"
#include "WorkOSAuthLogout.h"
#include "WorkOSAuthTokenRefresh.h"
#include "WorkOSAuthConfig.h"
#include "WorkOSAuthSaveGame.h"
#include "WorkOSAuthJWTDecoder.h"
#include "TurboTwinConfigOverrides.h"
#include "Misc/ScopeLock.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/Base64.h"
#include "Misc/SecureHash.h"
#include "Misc/AES.h"
#include "HAL/PlatformFileManager.h"
#include "HAL/PlatformMisc.h"
#include "Misc/App.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"

DEFINE_LOG_CATEGORY(LogWorkOSAuth);

void UWorkOSAuthSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	UE_LOG(LogWorkOSAuth, Log, TEXT("WorkOSAuth Subsystem initialized"));
	CurrentToken = NewObject<UWorkOSAuthToken>(this);
}

void UWorkOSAuthSubsystem::Deinitialize()
{
	UE_LOG(LogWorkOSAuth, Log, TEXT("WorkOSAuth Subsystem deinitialized"));

	// Cancel any active login operation to free up the HTTP server port
	CancelPendingLogin();

	// Cancel any active logout operation
	if (CurrentLogoutAction && CurrentLogoutAction->IsValidLowLevel())
	{
		CurrentLogoutAction = nullptr;
	}

	// Cancel any active refresh operation
	if (CurrentRefreshAction && CurrentRefreshAction->IsValidLowLevel())
	{
		CurrentRefreshAction = nullptr;
	}
	bIsRefreshing = false;

	ClearToken();
	Super::Deinitialize();
}

void UWorkOSAuthSubsystem::Tick(float DeltaTime)
{
	// Deliberately no HasValidToken() early-out: an already-expired token must still reach
	// CheckTokenExpiration so the refresh-token recovery path can run. Logged-out (no token
	// data at all) is handled cheaply inside CheckTokenExpiration.
	TimeSinceLastCheck += DeltaTime;

	if (TimeSinceLastCheck >= CheckInterval)
	{
		TimeSinceLastCheck = 0.0f;
		CheckTokenExpiration();
	}

	// Pending retry after a transient refresh failure (scheduled by HandleRefreshFailure).
	if (RefreshRetryDelay > 0.0f)
	{
		RefreshRetryDelay -= DeltaTime;
		if (RefreshRetryDelay <= 0.0f)
		{
			RefreshRetryDelay = 0.0f;
			TryRefreshToken();
		}
	}
}

bool UWorkOSAuthSubsystem::IsTickable() const
{
	return !IsTemplate();
}

TStatId UWorkOSAuthSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UWorkOSAuthSubsystem, STATGROUP_Tickables);
}

void UWorkOSAuthSubsystem::SetToken(const FWorkOSAuthTokenData& TokenData)
{
	FScopeLock Lock(&TokenLock);

	if (!CurrentToken)
	{
		CurrentToken = NewObject<UWorkOSAuthToken>(this);
	}

	CurrentToken->SetTokenData(TokenData);
	bHasWarnedExpiringSoon = false;
	bTriedRefreshAfterExpiry = false;
	TimeSinceLastCheck = 0.0f;
	FailedRefreshAttempts = 0;
	RefreshRetryDelay = 0.0f;

	UE_LOG(LogWorkOSAuth, Log,
		TEXT("Token set: User=%s, Email=%s, Expires=%s"),
		*TokenData.UserId,
		*TokenData.Email,
		*TokenData.GetExpirationDateTime().ToString()
	);

	OnTokenUpdated.Broadcast(CurrentToken);
}

UWorkOSAuthToken* UWorkOSAuthSubsystem::GetToken() const
{
	FScopeLock Lock(&TokenLock);
	return CurrentToken;
}

FString UWorkOSAuthSubsystem::GetIdToken() const
{
	FScopeLock Lock(&TokenLock);

	if (!CurrentToken || !CurrentToken->IsValid())
	{
		return FString();
	}

	return CurrentToken->GetIdToken();
}

bool UWorkOSAuthSubsystem::HasValidToken() const
{
	FScopeLock Lock(&TokenLock);

	if (!CurrentToken)
	{
		return false;
	}

	return CurrentToken->IsValid();
}

void UWorkOSAuthSubsystem::ClearToken()
{
	FScopeLock Lock(&TokenLock);

	if (CurrentToken)
	{
		FWorkOSAuthTokenData EmptyData;
		CurrentToken->SetTokenData(EmptyData);
	}

	bHasWarnedExpiringSoon = false;
	TimeSinceLastCheck = 0.0f;

	UE_LOG(LogWorkOSAuth, Log, TEXT("Token cleared"));
}

int32 UWorkOSAuthSubsystem::GetSecondsUntilExpiration() const
{
	FScopeLock Lock(&TokenLock);

	if (!CurrentToken)
	{
		return 0;
	}

	return CurrentToken->GetSecondsUntilExpiration();
}

bool UWorkOSAuthSubsystem::ShouldReAuthenticate() const
{
	FScopeLock Lock(&TokenLock);

	if (!CurrentToken)
	{
		return false;
	}

	return CurrentToken->ShouldReAuthenticate();
}

void UWorkOSAuthSubsystem::CheckTokenExpiration()
{
	bool bExpired = false;
	int32 SecondsRemaining = 0;
	{
		FScopeLock Lock(&TokenLock);

		// Logged out (no token data at all): nothing to monitor.
		if (!CurrentToken || CurrentToken->GetIdToken().IsEmpty())
		{
			return;
		}

		SecondsRemaining = CurrentToken->GetSecondsUntilExpiration();
		bExpired = CurrentToken->IsExpired();
	}

	if (bExpired)
	{
		// The id token lapsed without hitting the expiring-soon window (editor blocked,
		// machine slept, ...). The refresh token normally outlives it, so attempt one
		// silent recovery before dropping auth state.
		if (!bTriedRefreshAfterExpiry)
		{
			bTriedRefreshAfterExpiry = true;
			UE_LOG(LogWorkOSAuth, Warning, TEXT("Token has expired. Attempting refresh-token recovery..."));
			if (TryRefreshToken())
			{
				return;
			}
		}
		else if (bIsRefreshing || RefreshRetryDelay > 0.0f)
		{
			// Recovery refresh in flight or scheduled (network down); clearing the token
			// data here would drop the refresh token the retry needs.
			return;
		}

		UE_LOG(LogWorkOSAuth, Error, TEXT("Token has expired!"));
		{
			FScopeLock Lock(&TokenLock);
			FWorkOSAuthTokenData EmptyData;
			CurrentToken->SetTokenData(EmptyData);
			bHasWarnedExpiringSoon = false;
		}
		OnTokenExpired.Broadcast();
		return;
	}

	if (SecondsRemaining <= WarningThresholdSeconds && !bHasWarnedExpiringSoon)
	{
		bHasWarnedExpiringSoon = true;

		UE_LOG(LogWorkOSAuth, Warning,
			TEXT("Token expires in %d seconds. Attempting auto-refresh..."),
			SecondsRemaining
		);

		OnTokenExpiringSoon.Broadcast(SecondsRemaining);

		// Auto-trigger refresh instead of requiring manual re-authentication
		if (!TryRefreshToken())
		{
			UE_LOG(LogWorkOSAuth, Warning,
				TEXT("No refresh token available. User must re-authenticate manually.")
			);
		}
	}
}

bool UWorkOSAuthSubsystem::TryRefreshToken()
{
	if (bIsRefreshing)
	{
		UE_LOG(LogWorkOSAuth, Log, TEXT("Token refresh already in progress, skipping"));
		return true;
	}

	// Get the current refresh token
	FString RefreshToken;
	{
		FScopeLock Lock(&TokenLock);
		if (!CurrentToken)
		{
			return false;
		}
		RefreshToken = CurrentToken->GetTokenData().RefreshToken;
	}

	if (RefreshToken.IsEmpty())
	{
		UE_LOG(LogWorkOSAuth, Warning, TEXT("No refresh token available for auto-refresh"));
		return false;
	}

	bIsRefreshing = true;

	// The client the login used: a refresh token is valid only for the client that issued it.
	if (!LoginClientId.IsEmpty())
	{
		BeginRefresh(LoginClientId, RefreshToken);
		return true;
	}

	// No sign-in this session (a stored token): the client of the current instance.
	TWeakObjectPtr<UWorkOSAuthSubsystem> WeakThis(this);
	ResolveClientId([WeakThis, RefreshToken](const FString& ClientId, const FString& Error)
	{
		UWorkOSAuthSubsystem* Self = WeakThis.Get();
		if (!Self || !Self->bIsRefreshing)
		{
			return;
		}
		if (!ClientId.IsEmpty())
		{
			Self->BeginRefresh(ClientId, RefreshToken);
			return;
		}
		Self->bIsRefreshing = false;
		UE_LOG(LogWorkOSAuth, Error, TEXT("Token refresh not started: %s"), *Error);
		if (Self->bRefreshIsLoginRecovery || Self->bRefreshIsOrgSwitch)
		{
			// Someone waits on this sign-in: tell them why. The stored token stays, since the
			// instance settings failed, not the token.
			Self->bRefreshIsLoginRecovery = false;
			Self->bRefreshIsOrgSwitch = false;
			Self->OnLoginFailure.Broadcast(Error);
			return;
		}
		// A background refresh: try again later (the network may come back), never a browser.
		Self->RefreshRetryDelay = 30.0f;
	});
	return true;
}

void UWorkOSAuthSubsystem::BeginRefresh(const FString& ClientId, const FString& RefreshToken)
{
	FWorkOSAuthConfig Config;
	Config.ClientId = ClientId;
	// Same org as the login, or WorkOS refreshes into the user's default org and every
	// org-level module refuses the token on its org_id claim at the next connect.
	Config.OrganizationId = TurboTwinConfig::GetWorkOSOrganizationId();

	CurrentRefreshAction = UWorkOSAuthTokenRefresh::RefreshAccessToken(Config, RefreshToken);
	if (!CurrentRefreshAction)
	{
		UE_LOG(LogWorkOSAuth, Error, TEXT("Failed to create token refresh action"));
		bIsRefreshing = false;
		return;
	}

	CurrentRefreshAction->OnSuccess.AddDynamic(this, &UWorkOSAuthSubsystem::HandleRefreshSuccess);
	CurrentRefreshAction->OnFailure.AddDynamic(this, &UWorkOSAuthSubsystem::HandleRefreshFailure);
	CurrentRefreshAction->Activate();

	UE_LOG(LogWorkOSAuth, Log, TEXT("Token refresh initiated"));
}

void UWorkOSAuthSubsystem::ResolveClientId(TFunction<void(const FString& ClientId, const FString& Error)> Done)
{
	// A launch argument or the ini wins, and needs no network (the launcher and connection
	// profiles set it).
	const FString Configured = TurboTwinConfig::GetWorkOSClientId();
	if (!Configured.IsEmpty())
	{
		Done(Configured, FString());
		return;
	}

	const FString InstanceUrl = TurboTwinConfig::GetInstanceURL();
	if (InstanceUrl.TrimStartAndEnd().IsEmpty())
	{
		Done(FString(), TurboTwinConfig::GetMissingConnectionSettingsMessage());
		return;
	}
	FString ConfigUrl;
	FString Error;
	if (!TurboTwinConfig::GetInstanceConfigUrl(InstanceUrl, ConfigUrl, Error))
	{
		Done(FString(), Error);
		return;
	}

	const FString ServerUrl = TurboTwinConfig::GetServerURL();
	const FString Key = ConfigUrl + TEXT(" ") + ServerUrl;
	if (Key == InstanceClientIdKey && !InstanceClientId.IsEmpty())
	{
		Done(InstanceClientId, FString());
		return;
	}

	PendingClientIdCallbacks.Add(MoveTemp(Done));
	if (PendingClientIdCallbacks.Num() > 1)
	{
		// A request is in flight: this caller gets its answer, even when the instance changed
		// meanwhile. That answer is cached under its own key, so the next sign-in reads the new
		// instance's file.
		return;
	}

	UE_LOG(LogWorkOSAuth, Log, TEXT("Reading the sign-in client of the instance from %s"), *ConfigUrl);
	const TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Request = FHttpModule::Get().CreateRequest();
	Request->SetURL(ConfigUrl);
	Request->SetVerb(TEXT("GET"));
	Request->SetTimeout(15.0f);
	TWeakObjectPtr<UWorkOSAuthSubsystem> WeakThis(this);
	Request->OnProcessRequestComplete().BindLambda(
		[WeakThis, ConfigUrl, ServerUrl, Key](FHttpRequestPtr, FHttpResponsePtr Response, bool bConnected)
		{
			UWorkOSAuthSubsystem* Self = WeakThis.Get();
			if (!Self)
			{
				return;
			}
			FString ClientId;
			FString Reason;
			if (!bConnected || !Response.IsValid())
			{
				Self->FinishClientIdResolve(Key, FString(), FString::Printf(
					TEXT("Could not reach your instance at %s. Check the network connection and the Instance URL."), *ConfigUrl));
				return;
			}
			// The answer must come from the instance host itself, not from where it redirects.
			const FString EffectiveUrl = Response->GetEffectiveURL();
			if (!EffectiveUrl.IsEmpty() && !EffectiveUrl.Equals(ConfigUrl, ESearchCase::IgnoreCase))
			{
				Reason = FString::Printf(TEXT("the request was redirected to %s, which is refused."), *EffectiveUrl);
			}
			else if (Response->GetResponseCode() != 200)
			{
				Reason = FString::Printf(TEXT("it answered HTTP %d. Check that the Instance URL is the address of your TurboTwin web console."),
					Response->GetResponseCode());
			}
			else
			{
				TurboTwinConfig::ParseInstanceConfig(Response->GetContentAsString(), ServerUrl, ClientId, Reason);
			}
			Self->FinishClientIdResolve(Key, ClientId, ClientId.IsEmpty()
				? FString::Printf(TEXT("Could not get the sign-in settings of your instance (%s): %s"), *ConfigUrl, *Reason)
				: FString());
		});
	if (!Request->ProcessRequest())
	{
		FinishClientIdResolve(Key, FString(), FString::Printf(TEXT("Could not send the request to your instance at %s."), *ConfigUrl));
	}
}

void UWorkOSAuthSubsystem::FinishClientIdResolve(const FString& Key, const FString& ClientId, const FString& Error)
{
	if (ClientId.IsEmpty())
	{
		UE_LOG(LogWorkOSAuth, Error, TEXT("%s"), *Error);
	}
	else
	{
		InstanceClientId = ClientId;
		InstanceClientIdKey = Key;
		UE_LOG(LogWorkOSAuth, Log, TEXT("Sign-in client read from the instance: %s"), *ClientId);
	}
	TArray<TFunction<void(const FString&, const FString&)>> Callbacks = MoveTemp(PendingClientIdCallbacks);
	PendingClientIdCallbacks.Reset();
	for (TFunction<void(const FString&, const FString&)>& Callback : Callbacks)
	{
		Callback(ClientId, Error);
	}
}

void UWorkOSAuthSubsystem::HandleRefreshSuccess(bool bSuccess, const FWorkOSAuthTokenData& TokenData, const FString& ErrorMessage)
{
	UE_LOG(LogWorkOSAuth, Log,
		TEXT("Token refresh succeeded: User=%s, new token expires in %d seconds"),
		*TokenData.UserId,
		TokenData.GetSecondsUntilExpiration()
	);

	bIsRefreshing = false;
	CurrentRefreshAction = nullptr;

	const bool bWasLoginRecovery = bRefreshIsLoginRecovery;
	bRefreshIsLoginRecovery = false;
	const bool bWasOrgSwitch = bRefreshIsOrgSwitch;
	bRefreshIsOrgSwitch = false;

	if (bWasOrgSwitch)
	{
		const FString ConfiguredOrgId = TurboTwinConfig::GetWorkOSOrganizationId();
		if (TokenData.OrganizationId != ConfiguredOrgId)
		{
			UE_LOG(LogWorkOSAuth, Warning, TEXT("Organization switch returned org_id '%s', expected '%s'"), *TokenData.OrganizationId, *ConfiguredOrgId);
			ClearStoredToken();
			ClearToken();
			OnLoginFailure.Broadcast(TEXT("This account could not be signed in to the organization. Ask an org admin to add it, or log in with another account."));
			return;
		}
		SetToken(TokenData);
		SaveTokenToStorage(TokenData.IdToken, TokenData.ExpiresAt, TokenData.RefreshToken, TokenData.Name);
		UE_LOG(LogWorkOSAuth, Log, TEXT("Switched the new login into organization %s"), *ConfiguredOrgId);
		OnLoginSuccess.Broadcast(TokenData);
		return;
	}

	// Storage recovery skipped StartLogin's cached-token org check (a refresh token is
	// opaque — only the refreshed access token carries the org claim), so apply it here.
	// Guards the launcher-spawned different-org case; a wrong-org token would otherwise
	// only fail later at the module connect gate.
	if (bWasLoginRecovery)
	{
		const FString ConfiguredOrgId = TurboTwinConfig::GetWorkOSOrganizationId();
		if (!ConfiguredOrgId.IsEmpty() && TokenData.OrganizationId != ConfiguredOrgId)
		{
			if (bTokenFromEnvironment)
			{
				// The CI pair refreshed into another organization: fail, never a browser, and the
				// person's stored token (on a dev PC) is not ours to clear.
				UE_LOG(LogWorkOSAuth, Error, TEXT("The CI token pair refreshed into org_id '%s', expected '%s'"),
					*TokenData.OrganizationId, *ConfiguredOrgId);
				ClearToken();
				EndEnvironmentSignIn();
				OnLoginFailure.Broadcast(TEXT("The CI token pair is for another organization."));
				return;
			}
			UE_LOG(LogWorkOSAuth, Warning,
				TEXT("Recovered token org_id '%s' does not match configured WorkOSOrganizationId '%s'. Clearing and re-authenticating."),
				*TokenData.OrganizationId, *ConfiguredOrgId);
			ClearStoredToken();
			ClearToken();
			StartLogin();
			return;
		}
	}

	// A refresh that succeeds after HandleRefreshFailure fell back to a browser login
	// (network drop) makes that login obsolete. Left pending, its timeout fires later
	// as a sign-in failure over the healthy session.
	CancelPendingLogin();

	// Update the current token
	SetToken(TokenData);

	// Save refreshed token to persistent storage (including display name from user profile).
	// A CI pair from the environment is never written to disk.
	if (!bTokenFromEnvironment)
	{
		SaveTokenToStorage(TokenData.IdToken, TokenData.ExpiresAt, TokenData.RefreshToken, TokenData.Name);
	}

	if (bWasLoginRecovery)
	{
		// Complete the login flow the recovery replaced — connection setup waits on this.
		OnLoginSuccess.Broadcast(TokenData);
	}
}

FString UWorkOSAuthSubsystem::OrgSwitchFailureMessage(const FString& ErrorMessage)
{
	if (ErrorMessage.Contains(TEXT("organization_not_found")))
	{
		return TEXT("This app signed in through a different sign-in service than the organization uses, so it cannot enter the organization. Start the app from your instance's web page, or ask an admin to check the app's launch arguments.");
	}
	if (ErrorMessage == TEXT("HTTP request failed") || ErrorMessage == TEXT("Failed to send HTTP request"))
	{
		return TEXT("Could not reach the sign-in service to enter the organization. Check the network connection and try again.");
	}
	return TEXT("This account is not a member of the organization this app signs in to. Ask an org admin to add it, or log in with another account.");
}

void UWorkOSAuthSubsystem::HandleRefreshFailure(bool bSuccess, const FWorkOSAuthTokenData& TokenData, const FString& ErrorMessage)
{
	UE_LOG(LogWorkOSAuth, Error, TEXT("Token refresh failed: %s"), *ErrorMessage);

	// Clean up
	bIsRefreshing = false;
	CurrentRefreshAction = nullptr;

	// The post-login organization switch failed: the account cannot enter the configured
	// org. Retrying cannot help; say why (OrgSwitchFailureMessage).
	if (bRefreshIsOrgSwitch)
	{
		bRefreshIsOrgSwitch = false;
		ClearStoredToken();
		ClearToken();
		OnLoginFailure.Broadcast(OrgSwitchFailureMessage(ErrorMessage));
		return;
	}

	// Transient failures (network blip, WorkOS 5xx) get retried on a short backoff — a
	// browser popup over a running app is the last resort. invalid_grant means the
	// refresh token itself is dead (consumed by another instance, or revoked), so
	// retrying with the same token cannot succeed.
	++FailedRefreshAttempts;

	// No response at all means the network is down, not that the refresh token is bad. A
	// browser login cannot finish offline either (it times out into an auth failure that
	// ends the session), so keep the refresh token and retry until the network is back.
	const bool bNoResponse = ErrorMessage == TEXT("HTTP request failed") || ErrorMessage == TEXT("Failed to send HTTP request");
	if (bNoResponse)
	{
		RefreshRetryDelay = FMath::Min(5.0f * FailedRefreshAttempts, 30.0f);
		UE_LOG(LogWorkOSAuth, Warning, TEXT("No response from WorkOS; retrying token refresh in %.0f seconds (attempt %d)"),
			RefreshRetryDelay, FailedRefreshAttempts + 1);
		return;
	}

	const bool bRefreshTokenDead = ErrorMessage.Contains(TEXT("invalid_grant"));
	if (!bRefreshTokenDead && FailedRefreshAttempts < MaxRefreshAttempts)
	{
		RefreshRetryDelay = 5.0f * FailedRefreshAttempts;
		UE_LOG(LogWorkOSAuth, Warning, TEXT("Retrying token refresh in %.0f seconds (attempt %d of %d)"),
			RefreshRetryDelay, FailedRefreshAttempts + 1, MaxRefreshAttempts);
		return;
	}

	FailedRefreshAttempts = 0;
	bRefreshIsLoginRecovery = false;

	if (bTokenFromEnvironment)
	{
		// The CI pair's refresh token is dead: fail the sign-in. No browser in an unattended run,
		// and the stored token (on a dev PC, someone's own) is not the one that failed.
		ClearToken();
		EndEnvironmentSignIn();
		OnLoginFailure.Broadcast(FString::Printf(TEXT("The CI token pair could not be refreshed: %s"), *ErrorMessage));
		return;
	}

	// The stored refresh token is the one that just failed — clear storage so the
	// StartLogin fallback goes straight to the browser instead of looping back here.
	ClearStoredToken();
	UE_LOG(LogWorkOSAuth, Warning, TEXT("Falling back to browser re-authentication"));
	StartLogin();
}

void UWorkOSAuthSubsystem::StartLoginWithClientId(FString ClientId, bool bAutoOpenBrowser, float TimeoutSeconds)
{
	UE_LOG(LogWorkOSAuth, Log, TEXT("Starting WorkOSAuth login flow"));

	CancelPendingLogin();

	// Build config with default SpacetimeDB endpoints
	FWorkOSAuthConfig Config;
	Config.ClientId = ClientId;
	// The refreshes of this sign-in use the same client.
	LoginClientId = ClientId;

	// Resolve WorkOS org ID via TurboTwinConfig (cmdline > ini), so per-app launch_args from the
	// launcher can target different WorkOS orgs without rebuilding the binary.
	const FString ConfigOrgId = TurboTwinConfig::GetWorkOSOrganizationId();
	if (!ConfigOrgId.IsEmpty())
	{
		Config.OrganizationId = ConfigOrgId;
		UE_LOG(LogWorkOSAuth, Log, TEXT("Using WorkOS Organization ID: %s"), *ConfigOrgId);
	}

	// Create login action
	CurrentLoginAction = UWorkOSAuthLogin::Login(Config, bAutoOpenBrowser, TimeoutSeconds);

	if (!CurrentLoginAction)
	{
		UE_LOG(LogWorkOSAuth, Error, TEXT("Failed to create login action!"));
		OnLoginFailure.Broadcast(TEXT("Failed to create login action"));
		return;
	}

	// Bind delegates
	CurrentLoginAction->OnSuccess.AddDynamic(this, &UWorkOSAuthSubsystem::HandleLoginSuccess);
	CurrentLoginAction->OnFailure.AddDynamic(this, &UWorkOSAuthSubsystem::HandleLoginFailure);

	// Start login
	CurrentLoginAction->Activate();

	UE_LOG(LogWorkOSAuth, Log, TEXT("Login action activated"));
}


void UWorkOSAuthSubsystem::StartLogin(bool bAutoOpenBrowser, float TimeoutSeconds)
{
	UE_LOG(LogWorkOSAuth, Log, TEXT("StartLogin called"));

	// Resolve WorkOS org ID via TurboTwinConfig for cached-token validation, so a cached token
	// for the wrong org gets cleared when the launcher spawns us against a different app/org.
	const FString ConfiguredOrgId = TurboTwinConfig::GetWorkOSOrganizationId();

	// A CI run passes a minted token pair in the environment (any build but Shipping): no
	// stored token, no browser. Returns false when the variables are not set.
	if (TryLoginFromEnvironment(ConfiguredOrgId))
	{
		return;
	}

	// First, try to load a stored token
	FString StoredToken;
	FString StoredRefreshToken;
	FString StoredDisplayName;
	int64 ExpiresAt;

	if (TryLoadTokenFromStorage(StoredToken, ExpiresAt, StoredRefreshToken, StoredDisplayName))
	{
		UE_LOG(LogWorkOSAuth, Log, TEXT("Loaded valid token from storage, attempting to decode and validate"));

		// Decode the JWT to populate all fields properly
		FWorkOSAuthTokenData TokenData;
		FString ErrorMessage;

		if (UWorkOSAuthJWTDecoder::DecodeIdToken(StoredToken, TokenData, ErrorMessage))
		{
			UE_LOG(LogWorkOSAuth, Log, TEXT("Successfully decoded stored token: User=%s, Email=%s, OrgId=%s"),
				*TokenData.UserId, *TokenData.Email, *TokenData.OrganizationId);

			// Validate cached token's org_id matches the configured org
			if (!ConfiguredOrgId.IsEmpty() && TokenData.OrganizationId != ConfiguredOrgId)
			{
				UE_LOG(LogWorkOSAuth, Warning,
					TEXT("Cached token org_id '%s' does not match configured WorkOSOrganizationId '%s'. Clearing cached token and re-authenticating."),
					*TokenData.OrganizationId, *ConfiguredOrgId);
				ClearStoredToken();
				// The refresh token belongs to the wrong-org session too — don't recover with it.
				StoredRefreshToken.Empty();
				// Fall through to browser authentication
			}
			else
			{
				// Restore refresh token and display name from storage
				// (display name is not in the JWT — it comes from the WorkOS user profile)
				TokenData.RefreshToken = StoredRefreshToken;
				if (TokenData.Name.IsEmpty() && !StoredDisplayName.IsEmpty())
				{
					TokenData.Name = StoredDisplayName;
				}

				// Verify the decoded expiration matches what we stored
				if (TokenData.ExpiresAt != ExpiresAt)
				{
					UE_LOG(LogWorkOSAuth, Warning, TEXT("Token expiration mismatch! Stored=%lld, Decoded=%lld"),
						ExpiresAt, TokenData.ExpiresAt);
				}

				// Set the token in the subsystem
				SetToken(TokenData);

				// Broadcast success (simulate login completion)
				OnLoginSuccess.Broadcast(TokenData);
				return;
			}
		}
		else
		{
			UE_LOG(LogWorkOSAuth, Warning, TEXT("Failed to decode stored token: %s. Clearing and re-authenticating."), *ErrorMessage);
			ClearStoredToken();
			// Storage is corrupt — don't trust its refresh token either.
			StoredRefreshToken.Empty();
			// Fall through to browser authentication
		}
	}
	else if (!StoredRefreshToken.IsEmpty())
	{
		// The stored access token lapsed (normal with WorkOS's short TTLs) but the
		// long-lived refresh token survived — recover silently instead of popping a
		// browser. HandleRefreshSuccess broadcasts OnLoginSuccess (org-checked there,
		// since only the refreshed access token carries the org claim); failure retries
		// then falls back to browser login via HandleRefreshFailure.
		UE_LOG(LogWorkOSAuth, Log, TEXT("Stored access token lapsed; attempting silent refresh-token recovery"));
		{
			FScopeLock Lock(&TokenLock);
			if (!CurrentToken)
			{
				CurrentToken = NewObject<UWorkOSAuthToken>(this);
			}
			// Seed only the refresh token; no OnTokenUpdated broadcast for a not-yet-valid token.
			FWorkOSAuthTokenData RecoveryData;
			RecoveryData.RefreshToken = StoredRefreshToken;
			RecoveryData.Name = StoredDisplayName;
			CurrentToken->SetTokenData(RecoveryData);
		}
		bRefreshIsLoginRecovery = true;
		if (TryRefreshToken())
		{
			return;
		}
		bRefreshIsLoginRecovery = false;
		// Fall through to browser authentication
	}

	// An unattended or automation test run has no one to sign in, so a browser there only opens a
	// page nobody answers. FApp::IsUnattended() is true for -unattended (every CI run passes it)
	// OR while automation tests run (GIsAutomationTesting), so tests started from an editor with
	// no stored token get this too. Fail the sign-in instead, in every build: a stored token and
	// the refresh recovery above still sign in.
	if (FApp::IsUnattended())
	{
		UE_LOG(LogWorkOSAuth, Warning, TEXT("No valid stored token, and this is an unattended or automation test run: not opening a browser to sign in"));
		OnLoginFailure.Broadcast(TEXT("Sign-in needs a browser, and this is an unattended or automation test run."));
		return;
	}

	// No valid stored token, proceed with browser authentication
	UE_LOG(LogWorkOSAuth, Log, TEXT("No valid stored token, starting browser authentication"));

	// The desktop client of the user's instance (launch argument > ini > the instance's
	// config.json): each instance is its own sign-in project, so no id is built in.
	if (bResolvingForLogin)
	{
		UE_LOG(LogWorkOSAuth, Log, TEXT("Already reading the instance's sign-in client; the sign-in continues when it arrives"));
		return;
	}
	bResolvingForLogin = true;
	TWeakObjectPtr<UWorkOSAuthSubsystem> WeakThis(this);
	ResolveClientId([WeakThis, bAutoOpenBrowser, TimeoutSeconds](const FString& ClientId, const FString& Error)
	{
		UWorkOSAuthSubsystem* Self = WeakThis.Get();
		if (!Self || !Self->bResolvingForLogin)
		{
			return; // cancelled (CancelPendingLogin) while the request was in flight
		}
		Self->bResolvingForLogin = false;
		if (ClientId.IsEmpty())
		{
			UE_LOG(LogWorkOSAuth, Error, TEXT("Sign-in not started: %s"), *Error);
			Self->OnLoginFailure.Broadcast(Error);
			return;
		}
		UE_LOG(LogWorkOSAuth, Log, TEXT("Using WorkOS Client ID: %s"), *ClientId);
		Self->StartLoginWithClientId(ClientId, bAutoOpenBrowser, TimeoutSeconds);
	});
}

EWorkOSEnvironmentTokenPair UWorkOSAuthSubsystem::ClassifyEnvironmentTokenPair(const FString& AccessToken, const FString& RefreshToken,
	const FString& ConfiguredOrgId, int64 NowUnix, FWorkOSAuthTokenData& OutTokenData, FString& OutReason)
{
#if UE_BUILD_SHIPPING
	OutReason = TEXT("CI tokens are not read in Shipping builds");
	return EWorkOSEnvironmentTokenPair::None;
#else
	// An access token with less than this left would expire before the project session is up.
	constexpr int64 MinSecondsLeft = 60;

	if (AccessToken.IsEmpty() && RefreshToken.IsEmpty())
	{
		OutReason = TEXT("not set");
		return EWorkOSEnvironmentTokenPair::None;
	}
	if (AccessToken.IsEmpty())
	{
		OutReason = TEXT("refresh token only: refreshing first");
		return EWorkOSEnvironmentTokenPair::RefreshFirst;
	}

	FWorkOSAuthTokenData Decoded;
	FString DecodeError;
	if (!UWorkOSAuthJWTDecoder::DecodeIdToken(AccessToken, Decoded, DecodeError))
	{
		if (!RefreshToken.IsEmpty())
		{
			OutReason = FString::Printf(TEXT("the access token does not decode (%s): refreshing first"), *DecodeError);
			return EWorkOSEnvironmentTokenPair::RefreshFirst;
		}
		OutReason = FString::Printf(TEXT("the access token does not decode (%s) and there is no refresh token"), *DecodeError);
		return EWorkOSEnvironmentTokenPair::Invalid;
	}

	if (!ConfiguredOrgId.IsEmpty() && Decoded.OrganizationId != ConfiguredOrgId)
	{
		OutReason = FString::Printf(TEXT("the access token is for org_id '%s', this build signs in to '%s'"), *Decoded.OrganizationId, *ConfiguredOrgId);
		return EWorkOSEnvironmentTokenPair::Invalid;
	}

	if (Decoded.ExpiresAt - NowUnix <= MinSecondsLeft)
	{
		if (!RefreshToken.IsEmpty())
		{
			OutReason = TEXT("the access token has expired or is about to: refreshing first");
			return EWorkOSEnvironmentTokenPair::RefreshFirst;
		}
		OutReason = TEXT("the access token has expired and there is no refresh token");
		return EWorkOSEnvironmentTokenPair::Invalid;
	}

	Decoded.RefreshToken = RefreshToken;
	OutTokenData = MoveTemp(Decoded);
	OutReason = FString::Printf(TEXT("signed in as %s, %lld s left"), *OutTokenData.Email, OutTokenData.ExpiresAt - NowUnix);
	return EWorkOSEnvironmentTokenPair::UseAccessToken;
#endif
}

bool UWorkOSAuthSubsystem::TryLoginFromEnvironment(const FString& ConfiguredOrgId)
{
#if UE_BUILD_SHIPPING
	return false;
#else
	// A repeat StartLogin while the CI sign-in is active answers from it: a module connect that
	// finds no valid token yet (the first refresh still in flight, IsLoginInProgress() false)
	// calls StartLogin again, and must not reach the stored token or the browser.
	if (bTokenFromEnvironment)
	{
		const bool bRefreshPending = bIsRefreshing || RefreshRetryDelay > 0.0f;
		if (bRefreshPending)
		{
			return true; // HandleRefreshSuccess broadcasts OnLoginSuccess, or the failure ends it
		}
		if (HasValidToken())
		{
			FWorkOSAuthTokenData Current;
			{
				FScopeLock Lock(&TokenLock);
				Current = CurrentToken ? CurrentToken->GetTokenData() : FWorkOSAuthTokenData();
			}
			OnLoginSuccess.Broadcast(Current); // as a stored token answers each StartLogin
			return true;
		}
		EndEnvironmentSignIn(); // the CI token is gone (cleared or expired): the normal rules
	}

	// Read once per subsystem: a later StartLogin (after a logout or a failed CI sign-in) is a
	// person's, not the CI run's.
	if (bEnvironmentChecked)
	{
		return false;
	}
	bEnvironmentChecked = true;

	const FString AccessToken = FPlatformMisc::GetEnvironmentVariable(CIAccessTokenVariable);
	const FString RefreshToken = FPlatformMisc::GetEnvironmentVariable(CIRefreshTokenVariable);
	// Out of the process environment at once: the browser, the crash reporter and any other
	// child process would inherit them.
	FPlatformMisc::SetEnvironmentVar(CIAccessTokenVariable, TEXT(""));
	FPlatformMisc::SetEnvironmentVar(CIRefreshTokenVariable, TEXT(""));
	FWorkOSAuthTokenData TokenData;
	FString Reason;
	const EWorkOSEnvironmentTokenPair Pair = ClassifyEnvironmentTokenPair(
		AccessToken, RefreshToken, ConfiguredOrgId, FDateTime::UtcNow().ToUnixTimestamp(), TokenData, Reason);
	if (Pair == EWorkOSEnvironmentTokenPair::None)
	{
		return false;
	}

	// The one line a CI token pair logs (never the tokens themselves).
	UE_LOG(LogWorkOSAuth, Display, TEXT("Signing in with the CI token pair from %s / %s (not a Shipping build; not saved, no browser): %s"),
		CIAccessTokenVariable, CIRefreshTokenVariable, *Reason);

	switch (Pair)
	{
	case EWorkOSEnvironmentTokenPair::UseAccessToken:
		bTokenFromEnvironment = true;
		SetToken(TokenData);
		OnLoginSuccess.Broadcast(TokenData);
		return true;

	case EWorkOSEnvironmentTokenPair::RefreshFirst:
	{
		// As the stored-token recovery does: seed only the refresh token; HandleRefreshSuccess
		// checks the organization and broadcasts OnLoginSuccess.
		{
			FScopeLock Lock(&TokenLock);
			if (!CurrentToken)
			{
				CurrentToken = NewObject<UWorkOSAuthToken>(this);
			}
			FWorkOSAuthTokenData RecoveryData;
			RecoveryData.RefreshToken = RefreshToken;
			CurrentToken->SetTokenData(RecoveryData);
		}
		bTokenFromEnvironment = true;
		bRefreshIsLoginRecovery = true;
		if (TryRefreshToken())
		{
			return true;
		}
		bRefreshIsLoginRecovery = false;
		ClearToken();
		EndEnvironmentSignIn();
		OnLoginFailure.Broadcast(TEXT("The CI token pair could not be refreshed."));
		return true;
	}

	default:
		// Set but unusable: fail the sign-in. The flag stays off, so a person's own login in this
		// process later follows the normal rules.
		OnLoginFailure.Broadcast(FString::Printf(TEXT("The CI token pair is not usable: %s"), *Reason));
		return true;
	}
#endif
}

void UWorkOSAuthSubsystem::EndEnvironmentSignIn()
{
	if (bTokenFromEnvironment)
	{
		UE_LOG(LogWorkOSAuth, Log, TEXT("The CI token pair's sign-in has ended"));
	}
	bTokenFromEnvironment = false;
}

void UWorkOSAuthSubsystem::StartLogout()
{
	UE_LOG(LogWorkOSAuth, Log, TEXT("Starting WorkOSAuth logout flow"));
	LoginClientId.Empty();

	// Cancel any existing logout action
	if (CurrentLogoutAction && CurrentLogoutAction->IsValidLowLevel())
	{
		UE_LOG(LogWorkOSAuth, Warning, TEXT("Existing logout action already in progress"));
		CurrentLogoutAction = nullptr;
	}

	// Create logout action
	CurrentLogoutAction = UWorkOSAuthLogout::Logout();

	if (!CurrentLogoutAction)
	{
		UE_LOG(LogWorkOSAuth, Error, TEXT("Failed to create logout action!"));
		OnLogoutComplete.Broadcast(false);
		return;
	}

	// Bind delegate
	CurrentLogoutAction->OnComplete.AddDynamic(this, &UWorkOSAuthSubsystem::HandleLogoutComplete);

	// Start logout
	CurrentLogoutAction->Activate();
}

void UWorkOSAuthSubsystem::ProvideCallbackURL(const FString& CallbackURL)
{
	UE_LOG(LogWorkOSAuth, Log, TEXT("Providing callback URL: %s"), *CallbackURL);

	if (!CurrentLoginAction)
	{
		UE_LOG(LogWorkOSAuth, Warning, TEXT("No active login action. Start login first."));
		return;
	}

	CurrentLoginAction->ProvideCallbackURL(CallbackURL);
}

bool UWorkOSAuthSubsystem::IsLoginInProgress() const
{
	return bResolvingForLogin || (CurrentLoginAction != nullptr && CurrentLoginAction->IsValidLowLevel());
}

void UWorkOSAuthSubsystem::CancelPendingLogin()
{
	bResolvingForLogin = false;
	if (CurrentLoginAction && CurrentLoginAction->IsValidLowLevel())
	{
		UE_LOG(LogWorkOSAuth, Log, TEXT("Cancelling pending login operation"));
		// CancelLogin() reports the cancel through OnFailure on a later game-thread tick.
		// Unbind first: a cancelled login is not a failed sign-in, and forwarding it as
		// OnLoginFailure would put a live session into the auth Error state.
		CurrentLoginAction->OnSuccess.RemoveAll(this);
		CurrentLoginAction->OnFailure.RemoveAll(this);
		CurrentLoginAction->CancelLogin();
		CurrentLoginAction = nullptr;
	}
}

void UWorkOSAuthSubsystem::HandleLoginSuccess(bool bSuccess, const FWorkOSAuthTokenData& TokenData, const FString& ErrorMessage)
{
	UE_LOG(LogWorkOSAuth, Log, TEXT("Login succeeded: User=%s, Email=%s"), *TokenData.UserId, *TokenData.Email);

	// A person's own (browser) login replaces any CI token: their token is saved as usual.
	EndEnvironmentSignIn();

	// Clean up login action
	CurrentLoginAction = nullptr;

	// The login no longer forces the org's SSO (BuildAuthorizationURL), so the token can
	// belong to another org or none. Move it into the configured org first, like the
	// webclient's switchToOrganization; HandleRefreshSuccess/Failure finish the login.
	const FString ConfiguredOrgId = TurboTwinConfig::GetWorkOSOrganizationId();
	if (!ConfiguredOrgId.IsEmpty() && TokenData.OrganizationId != ConfiguredOrgId)
	{
		UE_LOG(LogWorkOSAuth, Log, TEXT("Login token is for org '%s'; switching to %s"), *TokenData.OrganizationId, *ConfiguredOrgId);
		bRefreshIsOrgSwitch = true;
		if (TryRefreshToken())
		{
			return;
		}
		bRefreshIsOrgSwitch = false;
		OnLoginFailure.Broadcast(TEXT("Signed in, but the session could not be moved into the organization."));
		return;
	}

	// Save token to persistent storage (including refresh token and display name)
	SaveTokenToStorage(TokenData.IdToken, TokenData.ExpiresAt, TokenData.RefreshToken, TokenData.Name);

	// Token is already stored in subsystem by the login action
	// Broadcast to external listeners
	OnLoginSuccess.Broadcast(TokenData);
}

void UWorkOSAuthSubsystem::HandleLoginFailure(bool bSuccess, const FWorkOSAuthTokenData& TokenData, const FString& ErrorMessage)
{
	UE_LOG(LogWorkOSAuth, Error, TEXT("Login failed: %s"), *ErrorMessage);

	// Broadcast to external listeners
	OnLoginFailure.Broadcast(ErrorMessage);

	// Clean up login action
	CurrentLoginAction = nullptr;
}

void UWorkOSAuthSubsystem::HandleLogoutComplete(bool bSuccess)
{
	if (bSuccess)
	{
		UE_LOG(LogWorkOSAuth, Log, TEXT("Logout succeeded"));

		// Clear stored token on successful logout (kept when the session was the CI pair's:
		// ClearStoredToken skips it while bTokenFromEnvironment is set)
		ClearStoredToken();
	}
	else
	{
		UE_LOG(LogWorkOSAuth, Warning, TEXT("Logout failed"));
	}
	EndEnvironmentSignIn(); // logged out: the CI token is no longer the current one

	// Broadcast to external listeners
	OnLogoutComplete.Broadcast(bSuccess);

	// Clean up logout action
	CurrentLogoutAction = nullptr;
}

bool UWorkOSAuthSubsystem::TryLoadTokenFromStorage(FString& OutIdentityToken, int64& OutExpiresAt, FString& OutRefreshToken, FString& OutDisplayName)
{
	UE_LOG(LogWorkOSAuth, Log, TEXT("Attempting to load token from storage"));

	// Try to load the save game
	UWorkOSAuthSaveGame* SaveGame = Cast<UWorkOSAuthSaveGame>(
		UGameplayStatics::LoadGameFromSlot(SaveSlotName, 0)
	);

	if (!SaveGame)
	{
		UE_LOG(LogWorkOSAuth, Log, TEXT("No saved token found"));
		return false;
	}

	// Validate that we have encrypted data
	if (SaveGame->EncryptedIdentityToken.IsEmpty())
	{
		UE_LOG(LogWorkOSAuth, Warning, TEXT("Save game exists but has no encrypted token"));
		return false;
	}

	// Decrypt the refresh token first (optional - may not exist in older saves). It is
	// long-lived and stays usable after the short-lived access token lapses, so it must
	// be returned even when the access token below is rejected — the caller uses it for
	// silent recovery instead of forcing a browser login.
	// Refresh tokens are opaque strings, not JWTs — skip JWT validation
	if (!SaveGame->EncryptedRefreshToken.IsEmpty())
	{
		FString DecryptedRefreshToken;
		if (DecryptToken(SaveGame->EncryptedRefreshToken, DecryptedRefreshToken, /*bValidateAsJWT=*/ false))
		{
			OutRefreshToken = DecryptedRefreshToken;
		}
		else
		{
			UE_LOG(LogWorkOSAuth, Warning, TEXT("Failed to decrypt stored refresh token (non-fatal)"));
		}
	}
	OutDisplayName = SaveGame->DisplayName;

	// Check if the access token is still usable. An expired access token is the NORMAL
	// case with short TTLs (WorkOS defaults to 5 minutes) — keep storage intact so the
	// refresh token above survives; the next successful save overwrites it anyway.
	if (!IsTokenValid(SaveGame->ExpiresAtUnixTime))
	{
		UE_LOG(LogWorkOSAuth, Log, TEXT("Stored access token has expired%s"),
			OutRefreshToken.IsEmpty()
				? TEXT("; no refresh token available")
				: TEXT("; refresh token available for silent recovery"));
		return false;
	}

	// Try to decrypt the token
	FString DecryptedToken;
	if (!DecryptToken(SaveGame->EncryptedIdentityToken, DecryptedToken))
	{
		UE_LOG(LogWorkOSAuth, Error, TEXT("Failed to decrypt stored token"));
		return false;
	}

	// Success! Return the decrypted token
	OutIdentityToken = DecryptedToken;
	OutExpiresAt = SaveGame->ExpiresAtUnixTime;

	UE_LOG(LogWorkOSAuth, Log, TEXT("Successfully loaded token from storage (expires in %d seconds)"),
		SaveGame->ExpiresAtUnixTime - FDateTime::UtcNow().ToUnixTimestamp());

	return true;
}

bool UWorkOSAuthSubsystem::SaveTokenToStorage(const FString& IdentityToken, int64 ExpiresAt, const FString& RefreshToken, const FString& DisplayName)
{
	UE_LOG(LogWorkOSAuth, Log, TEXT("Attempting to save token to storage"));

	// Try to encrypt the token
	FString EncryptedToken;
	if (!EncryptToken(IdentityToken, EncryptedToken))
	{
		UE_LOG(LogWorkOSAuth, Error,
			TEXT("Failed to encrypt token - token will not be persisted. ")
			TEXT("Platform may not support encryption. User will need to re-authenticate next session."));
		return false;
	}

	// Create or update save game
	UWorkOSAuthSaveGame* SaveGame = Cast<UWorkOSAuthSaveGame>(
		UGameplayStatics::CreateSaveGameObject(UWorkOSAuthSaveGame::StaticClass())
	);

	if (!SaveGame)
	{
		UE_LOG(LogWorkOSAuth, Error, TEXT("Failed to create save game object"));
		return false;
	}

	// Store encrypted data
	SaveGame->EncryptedIdentityToken = EncryptedToken;
	SaveGame->ExpiresAtUnixTime = ExpiresAt;
	SaveGame->LastAuthTime = FDateTime::UtcNow().ToUnixTimestamp();

	// Encrypt and store refresh token if provided
	if (!RefreshToken.IsEmpty())
	{
		FString EncryptedRefreshToken;
		if (EncryptToken(RefreshToken, EncryptedRefreshToken))
		{
			SaveGame->EncryptedRefreshToken = EncryptedRefreshToken;
		}
		else
		{
			UE_LOG(LogWorkOSAuth, Warning, TEXT("Failed to encrypt refresh token (non-fatal)"));
		}
	}

	// Store display name (not in JWT, so persisted separately)
	SaveGame->DisplayName = DisplayName;

	// Save to disk
	if (!UGameplayStatics::SaveGameToSlot(SaveGame, SaveSlotName, 0))
	{
		UE_LOG(LogWorkOSAuth, Error, TEXT("Failed to save token to disk"));
		return false;
	}

	UE_LOG(LogWorkOSAuth, Log, TEXT("Successfully saved token to storage"));
	return true;
}

void UWorkOSAuthSubsystem::ClearStoredToken()
{
	// A session from the CI pair never wrote the stored token, so a logout or a re-authenticate
	// (TurboTwinSubsystem::ForgetAuthAndReconnect) must not delete it: on a dev PC it is a person's.
	if (bTokenFromEnvironment)
	{
		UE_LOG(LogWorkOSAuth, Log, TEXT("Keeping the stored token: the current session is the CI token pair's"));
		return;
	}

	UE_LOG(LogWorkOSAuth, Log, TEXT("Clearing stored token"));

	// Delete the save game file
	if (UGameplayStatics::DoesSaveGameExist(SaveSlotName, 0))
	{
		if (UGameplayStatics::DeleteGameInSlot(SaveSlotName, 0))
		{
			UE_LOG(LogWorkOSAuth, Log, TEXT("Stored token cleared successfully"));
		}
		else
		{
			UE_LOG(LogWorkOSAuth, Warning, TEXT("Failed to delete stored token file"));
		}
	}
}

bool UWorkOSAuthSubsystem::IsTokenValid(int64 ExpiresAt) const
{
	int64 CurrentTime = FDateTime::UtcNow().ToUnixTimestamp();
	// Clock-skew buffer only. This used to be 300s — equal to WorkOS's default
	// access-token TTL, so no stored token could ever pass and the refresh token
	// was wiped on every launch. Must stay well below the shortest TTL in use.
	int64 BufferSeconds = 30;
	return (ExpiresAt - CurrentTime) > BufferSeconds;
}

FAES::FAESKey UWorkOSAuthSubsystem::GetDeviceEncryptionKey() const
{
	// Generate a device-specific encryption key based on login ID
	// This key is deterministic per user/machine but unique across different users/machines
	FString LoginId = FPlatformMisc::GetLoginId();
	FString AppSalt = TEXT("WorkOSAuth_TurboTwin_v1"); // Application-specific salt
	FString KeySource = LoginId + AppSalt;

	// Hash the key source to get a 32-byte key
	// Since UE only has SHA-1 (20 bytes), we'll use two different salts to generate 32 bytes
	FTCHARToUTF8 Utf8KeySource(*KeySource);

	// Generate first 20 bytes using SHA-1
	uint8 Hash[32];
	FSHA1::HashBuffer((uint8*)Utf8KeySource.Get(), Utf8KeySource.Length(), Hash);

	// Generate next 12 bytes using SHA-1 with a different salt
	FString KeySource2 = KeySource + TEXT("_SALT2");
	FTCHARToUTF8 Utf8KeySource2(*KeySource2);
	uint8 Hash2[20];
	FSHA1::HashBuffer((uint8*)Utf8KeySource2.Get(), Utf8KeySource2.Length(), Hash2);
	FMemory::Memcpy(Hash + 20, Hash2, 12); // Copy 12 bytes to fill remaining space

	// Create AES key from combined hash
	FAES::FAESKey Key;
	FMemory::Memcpy(Key.Key, Hash, FAES::FAESKey::KeySize);

	return Key;
}

bool UWorkOSAuthSubsystem::EncryptToken(const FString& Token, FString& OutEncrypted)
{
	// Convert token to UTF8 bytes
	FTCHARToUTF8 Utf8Token(*Token);
	TArray<uint8> TokenBytes;
	TokenBytes.Append((uint8*)Utf8Token.Get(), Utf8Token.Length());

	// AES requires data to be padded to 16-byte blocks
	// Add padding using PKCS7 scheme
	int32 PaddingNeeded = FAES::AESBlockSize - (TokenBytes.Num() % FAES::AESBlockSize);
	if (PaddingNeeded == 0)
	{
		PaddingNeeded = FAES::AESBlockSize;
	}

	for (int32 i = 0; i < PaddingNeeded; i++)
	{
		TokenBytes.Add(static_cast<uint8>(PaddingNeeded));
	}

	// Encrypt using device-specific key
	FAES::FAESKey Key = GetDeviceEncryptionKey();
	FAES::EncryptData(TokenBytes.GetData(), TokenBytes.Num(), Key);

	// Encode encrypted bytes to base64 for storage
	OutEncrypted = FBase64::Encode(TokenBytes);

	UE_LOG(LogWorkOSAuth, Log, TEXT("Token encrypted and saved to storage"));
	return true;
}

bool UWorkOSAuthSubsystem::DecryptToken(const FString& Encrypted, FString& OutToken, bool bValidateAsJWT)
{
	// Decode from base64
	TArray<uint8> EncryptedBytes;
	if (!FBase64::Decode(Encrypted, EncryptedBytes))
	{
		UE_LOG(LogWorkOSAuth, Error, TEXT("Failed to decode base64 encrypted token"));
		return false;
	}

	// Decrypt using device-specific key
	FAES::FAESKey Key = GetDeviceEncryptionKey();
	FAES::DecryptData(EncryptedBytes.GetData(), EncryptedBytes.Num(), Key);

	// Remove PKCS7 padding
	if (EncryptedBytes.Num() == 0)
	{
		UE_LOG(LogWorkOSAuth, Error, TEXT("Decrypted token is empty"));
		return false;
	}

	uint8 PaddingLength = EncryptedBytes.Last();
	if (PaddingLength > 0 && PaddingLength <= FAES::AESBlockSize && PaddingLength <= EncryptedBytes.Num())
	{
		// Verify padding is valid (all padding bytes should have the same value)
		bool bValidPadding = true;
		for (int32 i = EncryptedBytes.Num() - PaddingLength; i < EncryptedBytes.Num(); i++)
		{
			if (EncryptedBytes[i] != PaddingLength)
			{
				bValidPadding = false;
				break;
			}
		}

		if (bValidPadding)
		{
			EncryptedBytes.SetNum(EncryptedBytes.Num() - PaddingLength);
		}
	}

	// Convert decrypted bytes back to string
	// Ensure null termination for proper string conversion
	EncryptedBytes.Add(0);
	FUTF8ToTCHAR TCharData((ANSICHAR*)EncryptedBytes.GetData(), EncryptedBytes.Num() - 1);
	OutToken = FString(TCharData.Get());

	// JWT validation (skip for opaque tokens like refresh tokens)
	if (bValidateAsJWT)
	{
		// Validate that the decrypted token looks like a valid JWT
		// JWT should be printable ASCII characters (base64url + dots)
		bool bLooksValid = true;
		int32 DotCount = 0;
		for (int32 i = 0; i < OutToken.Len(); i++)
		{
			TCHAR C = OutToken[i];
			if (C == '.')
			{
				DotCount++;
			}
			else if (!FChar::IsAlnum(C) && C != '-' && C != '_')
			{
				// JWT should only contain alphanumeric, hyphens, underscores, and dots
				bLooksValid = false;
				UE_LOG(LogWorkOSAuth, Error, TEXT("Decrypted token contains invalid character at position %d (code: %d)"), i, (int32)C);
				break;
			}
		}

		// JWT must have exactly 2 dots (3 parts)
		if (DotCount != 2)
		{
			bLooksValid = false;
			UE_LOG(LogWorkOSAuth, Error, TEXT("Decrypted token has %d dots, expected 2"), DotCount);
		}

		if (!bLooksValid)
		{
			UE_LOG(LogWorkOSAuth, Error, TEXT("Decrypted token does not look like a valid JWT. This likely means the encryption key has changed or the token was corrupted."));
			return false;
		}
	}

	return true;
}
