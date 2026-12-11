// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintAsyncActionBase.h"
#include "Http.h"
#include "WorkOSAuthConfig.h"
#include "WorkOSAuthPKCE.h"
#include "WorkOSAuthTokenData.h"
#include "WorkOSAuthTokenExchange.generated.h"

/**
 * Delegate for token exchange completion.
 *
 * @param bSuccess True if exchange succeeded
 * @param TokenData The received token data
 * @param ErrorMessage Error message if failed
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(
	FOnTokenExchangeComplete,
	bool, bSuccess,
	const FWorkOSAuthTokenData&, TokenData,
	const FString&, ErrorMessage
);

/**
 * Async action for exchanging OAuth authorization code for ID token.
 *
 * Performs the OAuth token exchange:
 * 1. POST to token endpoint with authorization code
 * 2. Include PKCE code_verifier for validation
 * 3. Receive ID token (and optionally access/refresh tokens)
 * 4. Decode ID token and extract claims
 * 5. Return populated token data structure
 */
UCLASS()
class WORKOSAUTH_API UWorkOSAuthTokenExchange : public UBlueprintAsyncActionBase
{
	GENERATED_BODY()

public:
	/**
	 * Exchange authorization code for ID token.
	 *
	 * @param Config WorkOSAuth configuration
	 * @param AuthorizationCode The code received from OAuth callback
	 * @param PKCEParams PKCE parameters (contains code_verifier)
	 * @return Async action object
	 */
	UFUNCTION(BlueprintCallable, Category = "WorkOSAuth", meta = (BlueprintInternalUseOnly = "true"))
	static UWorkOSAuthTokenExchange* ExchangeAuthorizationCode(
		const FWorkOSAuthConfig& Config,
		const FString& AuthorizationCode,
		const FWorkOSAuthPKCEParams& PKCEParams
	);

	virtual void Activate() override;

	/** Called when token exchange completes successfully */
	UPROPERTY(BlueprintAssignable, Category = "WorkOSAuth")
	FOnTokenExchangeComplete OnSuccess;

	/** Called when token exchange fails */
	UPROPERTY(BlueprintAssignable, Category = "WorkOSAuth")
	FOnTokenExchangeComplete OnFailure;

protected:
	FWorkOSAuthConfig Config;
	FString AuthorizationCode;
	FWorkOSAuthPKCEParams PKCEParams;

private:
	void OnHttpRequestComplete(FHttpRequestPtr HttpRequest, FHttpResponsePtr HttpResponse, bool bSucceeded);
	FString BuildTokenRequestBody();
};
