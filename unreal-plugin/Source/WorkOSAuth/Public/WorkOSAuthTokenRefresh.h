// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintAsyncActionBase.h"
#include "Http.h"
#include "WorkOSAuthConfig.h"
#include "WorkOSAuthTokenData.h"
#include "WorkOSAuthTokenRefresh.generated.h"

/**
 * Delegate for token refresh completion.
 *
 * @param bSuccess True if refresh succeeded
 * @param TokenData The refreshed token data
 * @param ErrorMessage Error message if failed
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(
	FOnTokenRefreshComplete,
	bool, bSuccess,
	const FWorkOSAuthTokenData&, TokenData,
	const FString&, ErrorMessage
);

/**
 * Async action for refreshing an expired or expiring access token
 * using a refresh token via WorkOS API.
 *
 * Flow:
 * 1. POST to WorkOS authenticate endpoint with grant_type=refresh_token
 * 2. Receive new access_token + refresh_token
 * 3. Decode new access token and extract claims
 * 4. Return populated token data structure
 */
UCLASS()
class WORKOSAUTH_API UWorkOSAuthTokenRefresh : public UBlueprintAsyncActionBase
{
	GENERATED_BODY()

public:
	/**
	 * Refresh an access token using a refresh token.
	 *
	 * @param Config WorkOS configuration (needs ClientId and TokenEndpoint)
	 * @param RefreshToken The refresh token from previous authentication
	 * @return Async action object
	 */
	UFUNCTION(BlueprintCallable, Category = "WorkOSAuth", meta = (BlueprintInternalUseOnly = "true"))
	static UWorkOSAuthTokenRefresh* RefreshAccessToken(
		const FWorkOSAuthConfig& Config,
		const FString& RefreshToken
	);

	virtual void Activate() override;

	/** Called when token refresh completes successfully */
	UPROPERTY(BlueprintAssignable, Category = "WorkOSAuth")
	FOnTokenRefreshComplete OnSuccess;

	/** Called when token refresh fails */
	UPROPERTY(BlueprintAssignable, Category = "WorkOSAuth")
	FOnTokenRefreshComplete OnFailure;

protected:
	FWorkOSAuthConfig Config;
	FString RefreshToken;

private:
	void OnHttpRequestComplete(FHttpRequestPtr HttpRequest, FHttpResponsePtr HttpResponse, bool bSucceeded);
	FString BuildRefreshRequestBody();
};
