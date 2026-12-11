// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintAsyncActionBase.h"
#include "WorkOSAuthConfig.h"
#include "WorkOSAuthPKCE.h"
#include "WorkOSAuthTokenData.h"
#include "WorkOSAuthRedirectHandler.h"
#include "WorkOSAuthLogin.generated.h"

/**
 * Progress states during the OAuth login flow.
 * Used to track and report the current step of authentication.
 */
UENUM(BlueprintType)
enum class EWorkOSAuthLoginProgress : uint8
{
	/** No login in progress */
	Idle,

	/** Generating PKCE parameters for secure OAuth flow */
	GeneratingPKCE,

	/** Opening the browser for user authentication */
	OpeningBrowser,

	/** Waiting for OAuth callback from the authorization server */
	WaitingForCallback,

	/** Exchanging authorization code for access token */
	ExchangingToken,

	/** Decoding and validating the received JWT token */
	DecodingToken,

	/** Login completed successfully */
	Complete,

	/** Login failed with an error */
	Failed
};

/**
 * Delegate for login progress updates.
 *
 * @param Progress Current progress state
 * @param Message Progress message
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(
	FOnLoginProgress,
	EWorkOSAuthLoginProgress, Progress,
	const FString&, Message
);

/**
 * Delegate for login completion.
 *
 * @param bSuccess True if login succeeded
 * @param TokenData The received token data
 * @param ErrorMessage Error message if failed
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(
	FOnLoginComplete,
	bool, bSuccess,
	const FWorkOSAuthTokenData&, TokenData,
	const FString&, ErrorMessage
);

/**
 * High-level async action for WorkOSAuth login.
 *
 * Orchestrates the complete OAuth PKCE flow:
 * 1. Generate PKCE parameters
 * 2. Build authorization URL
 * 3. Open browser for user authentication
 * 4. Wait for OAuth callback
 * 5. Validate state (CSRF protection)
 * 6. Exchange authorization code for token
 * 7. Decode and validate token
 * 8. Store token in subsystem
 *
 * Usage (Blueprint):
 * - Call "WorkOSAuth Login"
 * - Bind to OnSuccess/OnFailure/OnProgress
 * - Optionally provide callback URL manually if needed
 */
UCLASS()
class WORKOSAUTH_API UWorkOSAuthLogin : public UBlueprintAsyncActionBase
{
	GENERATED_BODY()

public:
	/**
	 * Start WorkOSAuth login flow.
	 *
	 * @param Config WorkOSAuth configuration
	 * @param bAutoOpenBrowser If true, automatically opens browser
	 * @param TimeoutSeconds Timeout for waiting for callback (default: 120 = 2 minutes)
	 * @return Async action object
	 */
	UFUNCTION(BlueprintCallable, Category = "WorkOSAuth", meta = (BlueprintInternalUseOnly = "true"))
	static UWorkOSAuthLogin* Login(
		const FWorkOSAuthConfig& Config,
		bool bAutoOpenBrowser = true,
		float TimeoutSeconds = 120.0f
	);

	/**
	 * Provide callback URL manually (for testing or when auto-capture fails).
	 *
	 * @param CallbackURL The full callback URL from browser redirect
	 */
	UFUNCTION(BlueprintCallable, Category = "WorkOSAuth")
	void ProvideCallbackURL(const FString& CallbackURL);

	/**
	 * Cancel the login flow.
	 */
	UFUNCTION(BlueprintCallable, Category = "WorkOSAuth")
	void CancelLogin();

	virtual void Activate() override;

	/** Called when login completes successfully */
	UPROPERTY(BlueprintAssignable, Category = "WorkOSAuth")
	FOnLoginComplete OnSuccess;

	/** Called when login fails */
	UPROPERTY(BlueprintAssignable, Category = "WorkOSAuth")
	FOnLoginComplete OnFailure;

	/** Called with progress updates during login */
	UPROPERTY(BlueprintAssignable, Category = "WorkOSAuth")
	FOnLoginProgress OnProgress;

	/**
	 * Callback invoked when OAuth redirect is received from the browser.
	 *
	 * @param bSuccess Whether the callback was successful
	 * @param AuthCode The authorization code from the OAuth server
	 * @param State The state parameter for CSRF verification
	 * @param Error Error code if callback failed
	 * @param ErrorDesc Human-readable error description if callback failed
	 */
	UFUNCTION()
	void OnOAuthCallback(bool bSuccess, const FString& AuthCode, const FString& State, const FString& Error, const FString& ErrorDesc);

	/**
	 * Callback invoked when token exchange with the OAuth server completes.
	 *
	 * @param bSuccess Whether the token exchange succeeded
	 * @param TokenData The decoded token data received from the server
	 * @param ErrorMessage Error message if exchange failed
	 */
	UFUNCTION()
	void OnTokenExchangeComplete(bool bSuccess, const FWorkOSAuthTokenData& TokenData, const FString& ErrorMessage);

protected:
	/** OAuth configuration (endpoints, client ID, etc.) */
	FWorkOSAuthConfig Config;

	/** PKCE parameters for secure OAuth flow */
	FWorkOSAuthPKCEParams PKCEParams;

	/** Whether to automatically open the browser for authentication */
	bool bAutoOpenBrowser = true;

	/** Timeout duration in seconds for the entire login flow */
	float TimeoutSeconds = 120.0f;

	/** Handler for HTTP redirect callback from OAuth server */
	UPROPERTY()
	UWorkOSAuthRedirectHandler* RedirectHandler;

	/** Global ticker handle for polling redirect handler (works in editor) */
	FTSTicker::FDelegateHandle TickerHandle;

	/** Timestamp when the login flow started (for timeout calculation) */
	double TimeoutStartTime = 0.0;

	/** Whether we're currently waiting for the OAuth callback */
	bool bIsWaitingForCallback = false;

	/** Whether the callback has been received */
	bool bCallbackReceived = false;

	/** The authorization code received from the OAuth callback */
	FString ReceivedAuthCode;

	/** The state parameter received from the OAuth callback */
	FString ReceivedState;

private:
	/**
	 * Broadcast a progress update to all listeners.
	 *
	 * @param Progress The current progress state
	 * @param Message Human-readable progress message
	 */
	void UpdateProgress(EWorkOSAuthLoginProgress Progress, const FString& Message);

	/**
	 * Start the OAuth login flow.
	 * Generates PKCE parameters, builds authorization URL, and starts listening for callback.
	 */
	void StartLoginFlow();

	/**
	 * Open the default browser to the authorization URL.
	 *
	 * @param AuthURL The authorization URL to open
	 */
	void OpenBrowser(const FString& AuthURL);

	/**
	 * Ticker callback that polls the redirect handler and checks for timeout.
	 * Runs continuously until login completes or times out.
	 *
	 * @param DeltaTime Time since last tick
	 * @return True to continue ticking, false to stop
	 */
	bool TickHandler(float DeltaTime);

	/**
	 * Exchange the authorization code for an access token.
	 * Called after successfully receiving the OAuth callback.
	 */
	void ExchangeToken();

	/**
	 * Called when the login flow times out.
	 * Cleans up and broadcasts failure.
	 */
	void OnTimeout();

	/**
	 * Clean up resources used during the login flow.
	 * Stops redirect handler and removes ticker.
	 */
	void Cleanup();

	/**
	 * Fail the login flow with an error message.
	 * Cleans up and broadcasts failure event.
	 *
	 * @param ErrorMessage The error message describing why login failed
	 */
	void FailLogin(const FString& ErrorMessage);
};
