// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/EngineSubsystem.h"
#include "Tickable.h"
#include "WorkOSAuthTokenData.h"
#include "WorkOSAuthToken.h"
#include "Misc/AES.h"
#include "WorkOSAuthSubsystem.generated.h"

/** Log category for WorkOSAuth subsystem */
DECLARE_LOG_CATEGORY_EXTERN(LogWorkOSAuth, Log, All);

/**
 * Delegate fired when the authentication token is about to expire.
 * @param SecondsRemaining Number of seconds until token expiration
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnTokenExpiringSoon, int32, SecondsRemaining);

/**
 * Delegate fired when the authentication token has expired.
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnTokenExpired);

/**
 * Delegate fired when the authentication token is updated or changed.
 * @param Token The new token that was set
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnTokenUpdated, UWorkOSAuthToken*, Token);

/**
 * Delegate fired when login completes successfully.
 * @param TokenData The decoded token data received from login
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLoginSuccess, const FWorkOSAuthTokenData&, TokenData);

/**
 * Delegate fired when login fails.
 * @param ErrorMessage Description of why login failed
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLoginFailure, const FString&, ErrorMessage);

/**
 * Delegate fired when logout completes (subsystem version).
 * @param bSuccess True if logout succeeded
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnAuthLogoutComplete, bool, bSuccess);

/** What StartLogin does with a token pair from the CI environment variables (any build but Shipping). */
enum class EWorkOSEnvironmentTokenPair : uint8
{
	/** Neither variable is set: the normal login (stored token, then browser). */
	None,
	/** The access token is readable, for the configured organization and not expiring: use it. */
	UseAccessToken,
	/** No usable access token but a refresh token: refresh first, then sign in. */
	RefreshFirst,
	/** Set but unusable (unreadable, wrong organization, expired with no refresh token): fail the sign-in. */
	Invalid,
};

/**
 * Engine Subsystem for managing WorkOSAuth authentication tokens.
 *
 * This subsystem is responsible for:
 * - Storing and managing the current authentication token
 * - Monitoring token expiration and notifying listeners
 * - Providing thread-safe access to authentication credentials
 *
 * Available globally in both editor and runtime contexts via:
 * GEngine->GetEngineSubsystem<UWorkOSAuthSubsystem>()
 */
UCLASS()
class WORKOSAUTH_API UWorkOSAuthSubsystem : public UEngineSubsystem, public FTickableGameObject
{
	GENERATED_BODY()

public:
	/**
	 * Initialize the subsystem and prepare it for use.
	 * Called automatically by the engine when the subsystem is created.
	 *
	 * @param Collection Reference to the subsystem collection
	 */
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	/**
	 * Clean up the subsystem before it is destroyed.
	 * Called automatically by the engine during shutdown.
	 */
	virtual void Deinitialize() override;

	/**
	 * @brief The sign-in failure text shown when moving a fresh login into the configured
	 * organization fails.
	 *
	 * WorkOS answers organization_not_found when the organization lives in another WorkOS
	 * environment than the app's client id (the app was started with the wrong client),
	 * and no response at all when the network is down. Neither is a membership problem.
	 *
	 * @param ErrorMessage The token refresh error, as HandleRefreshFailure receives it
	 * @return The message for OnLoginFailure
	 */
	static FString OrgSwitchFailureMessage(const FString& ErrorMessage);

	/** The environment variables a CI run passes its minted token pair in (any build but Shipping). */
	static constexpr const TCHAR* CIAccessTokenVariable = TEXT("TURBOTWIN_CI_ACCESS_TOKEN");
	static constexpr const TCHAR* CIRefreshTokenVariable = TEXT("TURBOTWIN_CI_REFRESH_TOKEN");

	/**
	 * @brief Decide what StartLogin does with a CI token pair. Pure: reads nothing, writes nothing.
	 *
	 * An access token that decodes, is for ConfiguredOrgId (when set) and has more than a minute
	 * left is used as it is, with RefreshToken kept for later refreshes. An unusable access token
	 * with a refresh token beside it means refresh first; without one, the pair is Invalid. A token
	 * for another organization is Invalid even with a refresh token: the refresh would come back
	 * in the configured organization only if the user is a member, and the mismatch is the clue.
	 *
	 * @param NowUnix Seconds since the Unix epoch (FDateTime::UtcNow().ToUnixTimestamp() in StartLogin)
	 * @param OutTokenData The decoded token, with RefreshToken set, for UseAccessToken
	 * @param OutReason One line saying why, without any token text (it is logged)
	 */
	static EWorkOSEnvironmentTokenPair ClassifyEnvironmentTokenPair(const FString& AccessToken, const FString& RefreshToken,
		const FString& ConfiguredOrgId, int64 NowUnix, FWorkOSAuthTokenData& OutTokenData, FString& OutReason);

	//~ Begin FTickableGameObject Interface
	/**
	 * Tick function to monitor token expiration.
	 * Checks token status periodically and broadcasts expiration warnings.
	 *
	 * @param DeltaTime Time since last tick in seconds
	 */
	virtual void Tick(float DeltaTime) override;

	/**
	 * Determines whether this object should be ticked.
	 * @return True if the subsystem should tick (always returns true)
	 */
	virtual bool IsTickable() const override;

	/**
	 * Get the stat ID for performance tracking.
	 * @return Stat ID for this tickable object
	 */
	virtual TStatId GetStatId() const override;

	/**
	 * Get the tickable type for this object.
	 * @return Always ticks regardless of pause state
	 */
	virtual ETickableTickType GetTickableTickType() const override { return ETickableTickType::Always; }

	/**
	 * Tick in the editor as well as in game worlds. The Spacetime session is engine-scoped and
	 * deliberately survives PIE stop/start, so token expiry monitoring and auto-refresh must
	 * keep running after PIE closes. Without this, FTickableGameObject stops ticking when no
	 * game world exists, the token silently expires, and every later reconnect fails with
	 * "no valid auth token".
	 * @return True so the expiry check also runs while only the editor world is ticking
	 */
	virtual bool IsTickableInEditor() const override { return true; }
	//~ End FTickableGameObject Interface

	/**
	 * Store a new authentication token in the subsystem.
	 * This will replace any existing token and broadcast the OnTokenUpdated event.
	 *
	 * @param TokenData The decoded token data to store
	 */
	UFUNCTION(BlueprintCallable, Category = "WorkOSAuth")
	void SetToken(const FWorkOSAuthTokenData& TokenData);

	/**
	 * Get the current authentication token object.
	 *
	 * @return The current token, or nullptr if no token is set
	 */
	UFUNCTION(BlueprintPure, Category = "WorkOSAuth")
	UWorkOSAuthToken* GetToken() const;

	/**
	 * Get the raw ID token string for use with Spacetime connections.
	 *
	 * @return The JWT ID token string, or empty string if no token is set
	 */
	UFUNCTION(BlueprintPure, Category = "WorkOSAuth")
	FString GetIdToken() const;

	/**
	 * Check if the subsystem has a valid (non-expired) token.
	 *
	 * @return True if a token exists and has not expired
	 */
	UFUNCTION(BlueprintPure, Category = "WorkOSAuth")
	bool HasValidToken() const;

	/**
	 * Clear the current authentication token.
	 * This will broadcast the OnTokenUpdated event with nullptr.
	 */
	UFUNCTION(BlueprintCallable, Category = "WorkOSAuth")
	void ClearToken();

	/**
	 * Get the number of seconds until the current token expires.
	 *
	 * @return Seconds until expiration, or 0 if no token or already expired
	 */
	UFUNCTION(BlueprintPure, Category = "WorkOSAuth")
	int32 GetSecondsUntilExpiration() const;

	/**
	 * Check if the user should re-authenticate due to token expiration.
	 * Returns true if token is expired or will expire within the warning threshold.
	 *
	 * @return True if re-authentication is recommended
	 */
	UFUNCTION(BlueprintPure, Category = "WorkOSAuth")
	bool ShouldReAuthenticate() const;

	/**
	 * Start the WorkOSAuth login flow.
	 * Uses default configuration from SpacetimeDB (auth.spacetimedb.com).
	 *
	 * @param bAutoOpenBrowser If true, automatically opens browser for authentication
	 * @param TimeoutSeconds Timeout for waiting for callback (default: 120 = 2 minutes)
	 */
	UFUNCTION(BlueprintCallable, Category = "WorkOSAuth")
	void StartLogin(bool bAutoOpenBrowser = true, float TimeoutSeconds = 120.0f);

	/**
	 * Start the WorkOSAuth login flow.
	 * Uses default configuration from SpacetimeDB (auth.spacetimedb.com).
	 *
	 * @param ClientId Client ID for OAuth authentication
	 * @param bAutoOpenBrowser If true, automatically opens browser for authentication
	 * @param TimeoutSeconds Timeout for waiting for callback (default: 120 = 2 minutes)
	 */
	UFUNCTION(BlueprintCallable, Category = "WorkOSAuth")
	void StartLoginWithClientId(FString ClientId, bool bAutoOpenBrowser = true, float TimeoutSeconds = 120.0f);

	/**
	 * Calls Done with the desktop sign-in client id: the launch argument or ini value at once
	 * (no network), else the id this session already read from the instance, else
	 * workos.desktopClientId from the instance's config.json (async, on the game thread).
	 * On failure ClientId is empty and Error is the text to show the user.
	 */
	void ResolveClientId(TFunction<void(const FString& ClientId, const FString& Error)> Done);

	/**
	 * Start the logout flow.
	 * Clears the current authentication token.
	 */
	UFUNCTION(BlueprintCallable, Category = "WorkOSAuth")
	void StartLogout();

	/**
	 * Provide callback URL manually (for testing or when auto-capture fails).
	 *
	 * @param CallbackURL The full callback URL from browser redirect
	 */
	UFUNCTION(BlueprintCallable, Category = "WorkOSAuth")
	void ProvideCallbackURL(const FString& CallbackURL);

	/**
	 * Check if a login operation is currently in progress.
	 *
	 * @return True if login is active
	 */
	UFUNCTION(BlueprintPure, Category = "WorkOSAuth")
	bool IsLoginInProgress() const;

	/**
	 * Cancel any pending login operation.
	 * Use this to reset auth state between PIE sessions or when restarting login.
	 */
	UFUNCTION(BlueprintCallable, Category = "WorkOSAuth")
	void CancelPendingLogin();

	/**
	 * Try to load a previously saved token from persistent storage.
	 * The token must be valid (not expired) to be loaded successfully.
	 *
	 * @param OutIdentityToken The decrypted identity token (if successful)
	 * @param OutExpiresAt Unix timestamp when the token expires
	 * @param OutRefreshToken The decrypted refresh token (if available)
	 * @return True if a valid token was loaded from storage
	 */
	bool TryLoadTokenFromStorage(FString& OutIdentityToken, int64& OutExpiresAt, FString& OutRefreshToken, FString& OutDisplayName);

	/**
	 * Save the current token to persistent storage with encryption.
	 * If encryption is not supported on the platform, the token will NOT be saved.
	 *
	 * @param IdentityToken The identity token to save
	 * @param ExpiresAt Unix timestamp when the token expires
	 * @param RefreshToken The refresh token to save (optional)
	 * @param DisplayName User display name from WorkOS profile (optional, not in JWT)
	 * @return True if token was successfully encrypted and saved
	 */
	bool SaveTokenToStorage(const FString& IdentityToken, int64 ExpiresAt, const FString& RefreshToken = FString(), const FString& DisplayName = FString());

	/**
	 * Clear any stored token from persistent storage.
	 * Call this on explicit logout to ensure credentials are removed.
	 */
	void ClearStoredToken();

	/** Event fired when the token is about to expire (within warning threshold) */
	UPROPERTY(BlueprintAssignable, Category = "WorkOSAuth|Events")
	FOnTokenExpiringSoon OnTokenExpiringSoon;

	/** Event fired when the token has expired */
	UPROPERTY(BlueprintAssignable, Category = "WorkOSAuth|Events")
	FOnTokenExpired OnTokenExpired;

	/** Event fired when the token is updated or cleared */
	UPROPERTY(BlueprintAssignable, Category = "WorkOSAuth|Events")
	FOnTokenUpdated OnTokenUpdated;

	/** Event fired when login completes successfully */
	UPROPERTY(BlueprintAssignable, Category = "WorkOSAuth|Events")
	FOnLoginSuccess OnLoginSuccess;

	/** Event fired when login fails */
	UPROPERTY(BlueprintAssignable, Category = "WorkOSAuth|Events")
	FOnLoginFailure OnLoginFailure;

	/** Event fired when logout completes */
	UPROPERTY(BlueprintAssignable, Category = "WorkOSAuth|Events")
	FOnAuthLogoutComplete OnLogoutComplete;

protected:
	/** The currently active authentication token */
	UPROPERTY()
	UWorkOSAuthToken* CurrentToken;

	/** Time accumulated since last expiration check */
	float TimeSinceLastCheck = 0.0f;

	/** How often to check for token expiration (in seconds) */
	static constexpr float CheckInterval = 60.0f;

	/** Time threshold (in seconds) before expiration to fire warning event and trigger refresh.
	 * Set to 60s for more aggressive refresh timing to ensure token doesn't expire during reconnection. */
	static constexpr int32 WarningThresholdSeconds = 60;

	/** Whether we've already warned about the token expiring soon */
	bool bHasWarnedExpiringSoon = false;

	/** Whether we've already attempted the one-shot refresh recovery after the id token
	 * lapsed (missed the expiring-soon window, e.g. editor blocked or machine slept).
	 * Reset whenever a new token is set. */
	bool bTriedRefreshAfterExpiry = false;

	/** Whether a token refresh is currently in progress */
	bool bIsRefreshing = false;

	/** Consecutive failed refresh attempts. Reset whenever a token is set. */
	int32 FailedRefreshAttempts = 0;

	/** Seconds until the next automatic refresh retry (0 = none scheduled). Counted
	 * down in Tick. */
	float RefreshRetryDelay = 0.0f;

	/** Refresh failures with an HTTP response (e.g. WorkOS 5xx) are retried this many
	 * times on a short backoff before falling back to interactive browser login —
	 * a browser popup over a running app is the last resort, not the first response.
	 * A failure with no response (network down) never counts: it retries every 30 s at most. */
	static constexpr int32 MaxRefreshAttempts = 3;

	/** True while a refresh initiated from StartLogin() storage recovery is in flight:
	 * success must broadcast OnLoginSuccess (connection setup waits on it), and final
	 * failure clears storage before falling back to browser login. */
	bool bRefreshIsLoginRecovery = false;

	/** True while the refresh right after a browser login moves the new token into the
	 * configured organization (the webclient's switchToOrganization): the login itself
	 * never forces the org's SSO, so an account from another IdP can sign in. Success
	 * broadcasts OnLoginSuccess; failure (not a member) broadcasts OnLoginFailure. */
	bool bRefreshIsOrgSwitch = false;

	/** True while the current token is the CI pair from the environment (never in Shipping): set only
	 * when the pair is used, cleared when that token stops being the current one (a failed refresh,
	 * a wrong organization, a logout, a person's own login). While set the token is never saved,
	 * the stored token is never cleared, and a failed refresh fails the sign-in instead of opening a
	 * browser. */
	bool bTokenFromEnvironment = false;

	/** The CI variables are read (and then removed from the process) once per subsystem. */
	bool bEnvironmentChecked = false;

	/** StartLogin's CI path. True = handled: the pair was used, failed, or its sign-in is still
	 * active (refreshing, waiting to retry, or holding a valid token), so a repeat StartLogin (a
	 * module connect while the first refresh is in flight) never reaches the stored token or the
	 * browser. False = not set (or Shipping, where the body is compiled out): the normal login. */
	bool TryLoginFromEnvironment(const FString& ConfiguredOrgId);

	/** The CI pair's token is no longer the current one: back to the normal rules. */
	void EndEnvironmentSignIn();

	friend struct FWorkOSAuthSubsystemTestAccess;

	/** The client id of the current sign-in (set by StartLoginWithClientId). A refresh uses it:
	 * a refresh token is valid only for the client that issued it. Cleared on logout. */
	FString LoginClientId;

	/** workos.desktopClientId read from the instance, and the config.json address and server
	 * URL it was read and checked for. A change of either reads the file again. */
	FString InstanceClientId;
	FString InstanceClientIdKey;

	/** Callers waiting on the config.json request in flight (empty when none is). */
	TArray<TFunction<void(const FString&, const FString&)>> PendingClientIdCallbacks;

	/** True while StartLogin waits on ResolveClientId before it opens the browser. */
	bool bResolvingForLogin = false;

	/** Hands the config.json result to every waiting caller. */
	void FinishClientIdResolve(const FString& Key, const FString& ClientId, const FString& Error);

	/** Starts the refresh request once the client id is known. */
	void BeginRefresh(const FString& ClientId, const FString& RefreshToken);

	/** Thread-safe lock for token access */
	mutable FCriticalSection TokenLock;

	/** Current login action (if active) */
	UPROPERTY()
	class UWorkOSAuthLogin* CurrentLoginAction;

	/** Current logout action (if active) */
	UPROPERTY()
	class UWorkOSAuthLogout* CurrentLogoutAction;

	/** Current refresh action (if active) */
	UPROPERTY()
	class UWorkOSAuthTokenRefresh* CurrentRefreshAction;

private:
	/**
	 * Check if the current token is expired or about to expire.
	 * Broadcasts expiration events as needed.
	 */
	void CheckTokenExpiration();

	/**
	 * Internal callback when login succeeds.
	 */
	UFUNCTION()
	void HandleLoginSuccess(bool bSuccess, const FWorkOSAuthTokenData& TokenData, const FString& ErrorMessage);

	/**
	 * Internal callback when login fails.
	 */
	UFUNCTION()
	void HandleLoginFailure(bool bSuccess, const FWorkOSAuthTokenData& TokenData, const FString& ErrorMessage);

	/**
	 * Internal callback when logout completes.
	 */
	UFUNCTION()
	void HandleLogoutComplete(bool bSuccess);

	/**
	 * Internal callback when token refresh succeeds.
	 */
	UFUNCTION()
	void HandleRefreshSuccess(bool bSuccess, const FWorkOSAuthTokenData& TokenData, const FString& ErrorMessage);

	/**
	 * Internal callback when token refresh fails.
	 */
	UFUNCTION()
	void HandleRefreshFailure(bool bSuccess, const FWorkOSAuthTokenData& TokenData, const FString& ErrorMessage);

	/**
	 * Attempt to refresh the current token using the stored refresh token.
	 * @return True if refresh was initiated, false if no refresh token available
	 */
	bool TryRefreshToken();

	/**
	 * Check if a token is still valid based on expiry time.
	 * Uses a small clock-skew buffer only. The buffer must stay well below the
	 * access-token TTL: WorkOS defaults to 5-minute access tokens, and a buffer
	 * >= the TTL makes every stored token look expired (which used to wipe the
	 * refresh token and force browser login on every launch).
	 *
	 * @param ExpiresAt Unix timestamp when the token expires
	 * @return True if token is valid (not expired with buffer)
	 */
	bool IsTokenValid(int64 ExpiresAt) const;

	/**
	 * Generate a device-specific AES encryption key.
	 * The key is derived from the machine ID and application salt.
	 *
	 * @return AES-256 key unique to this device
	 */
	FAES::FAESKey GetDeviceEncryptionKey() const;

	/**
	 * Encrypt a string using AES-256 with device-specific key.
	 *
	 * @param Token The plaintext string to encrypt
	 * @param OutEncrypted The encrypted string (base64 encoded)
	 * @return True if encryption succeeded
	 */
	bool EncryptToken(const FString& Token, FString& OutEncrypted);

	/**
	 * Decrypt a string using AES-256 with device-specific key.
	 *
	 * @param Encrypted The encrypted string (base64 encoded)
	 * @param OutToken The decrypted plaintext string
	 * @param bValidateAsJWT If true, validates the result looks like a JWT (default: true)
	 * @return True if decryption succeeded
	 */
	bool DecryptToken(const FString& Encrypted, FString& OutToken, bool bValidateAsJWT = true);

	/** Save game slot name for token storage */
	static constexpr const TCHAR* SaveSlotName = TEXT("WorkOSAuthToken");
};
