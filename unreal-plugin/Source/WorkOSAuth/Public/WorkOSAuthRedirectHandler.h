// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "UObject/NoExportTypes.h"
#include "WorkOSAuthRedirectHandler.generated.h"

/**
 * Delegate called when OAuth callback is received.
 *
 * @param bSuccess True if callback received successfully
 * @param AuthorizationCode The authorization code from OAuth provider
 * @param State The state parameter (for CSRF validation)
 * @param Error Error code if callback failed
 * @param ErrorDescription Detailed error description
 */
DECLARE_DELEGATE_FiveParams(
	FOnOAuthCallbackReceived,
	bool /*bSuccess*/,
	const FString& /*AuthorizationCode*/,
	const FString& /*State*/,
	const FString& /*Error*/,
	const FString& /*ErrorDescription*/
);

/**
 * Local HTTP server for handling OAuth redirect callbacks.
 *
 * Listens on 127.0.0.1 ports 4000-4010 for OAuth redirect from WorkOS.
 * When authorization completes, user is redirected to http://127.0.0.1:{port}/auth/callback?code=...
 * This handler captures the code and triggers the callback delegate.
 *
 * Implementation note: This is a simplified handler. For production use, consider:
 * - Using Unreal's HTTP server module if available
 * - Adding HTTPS support
 * - More robust error handling
 */
UCLASS()
class WORKOSAUTH_API UWorkOSAuthRedirectHandler : public UObject
{
	GENERATED_BODY()

public:
	/**
	 * Start listening for OAuth redirect on localhost.
	 * Tries ports 4000-4010 until one succeeds.
	 *
	 * @param OutPort The port that was successfully bound
	 * @param OutErrorMessage Error message if failed to start
	 * @return True if started successfully
	 */
	bool StartListening(int32& OutPort, FString& OutErrorMessage);

	/**
	 * Stop listening for OAuth redirect and close the server.
	 */
	void StopListening();

	/**
	 * Check if handler is currently listening.
	 *
	 * @return True if listening
	 */
	bool IsListening() const { return bIsListening; }

	/**
	 * Get the port currently being listened on.
	 *
	 * @return Port number (0 if not listening)
	 */
	int32 GetPort() const { return CurrentPort; }

	/**
	 * Set callback delegate to be called when redirect is received.
	 *
	 * @param Callback Delegate to call
	 */
	void SetCallback(const FOnOAuthCallbackReceived& Callback)
	{
		OnCallbackReceived = Callback;
	}

	/**
	 * Simulate receiving a callback URL (for testing).
	 *
	 * @param CallbackURL The full callback URL
	 */
	void SimulateCallback(const FString& CallbackURL);

	/**
	 * Tick function to check for incoming connections.
	 * Call this periodically while waiting for callback.
	 */
	void Tick(float DeltaTime);

protected:
	/** Whether handler is currently listening */
	bool bIsListening = false;

	/** Current port being listened on */
	int32 CurrentPort = 0;

	/** Callback delegate */
	FOnOAuthCallbackReceived OnCallbackReceived;

	/** Minimum port to try */
	static constexpr int32 MinPort = 4000;

	/** Maximum port to try */
	static constexpr int32 MaxPort = 4010;

	/** Listener socket */
	class FSocket* ListenerSocket = nullptr;

	/** Time waiting for connection (in seconds) */
	float TimeWaiting = 0.0f;

	/** Maximum time to wait for connection (2 minutes) */
	static constexpr float MaxWaitTime = 120.0f;

private:
	/**
	 * Try to bind and listen on a specific port.
	 *
	 * @param Port Port to listen on
	 * @return True if successfully bound
	 */
	bool TryBindPort(int32 Port);

	/**
	 * Check for pending connections and handle them.
	 */
	void CheckForConnections();

	/**
	 * Handle incoming HTTP connection.
	 *
	 * @param ConnectionSocket The connected socket
	 */
	void HandleConnection(class FSocket* ConnectionSocket);

	/**
	 * Parse HTTP request and extract callback parameters.
	 *
	 * @param RequestData Raw HTTP request data
	 * @param OutCallbackURL The extracted callback URL
	 * @return True if successfully parsed
	 */
	bool ParseHTTPRequest(const FString& RequestData, FString& OutCallbackURL);

	/**
	 * Send HTTP response to browser.
	 *
	 * @param ConnectionSocket Socket to send response to
	 * @param bSuccess Whether authentication was successful
	 */
	void SendHTTPResponse(class FSocket* ConnectionSocket, bool bSuccess);

	/**
	 * Handle parsed callback URL.
	 *
	 * @param CallbackURL The full callback URL
	 */
	void HandleRequest(const FString& CallbackURL);
};
