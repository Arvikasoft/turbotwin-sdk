// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "WorkOSAuthTokenData.h"
#include "WorkOSAuthJWTDecoder.generated.h"

/**
 * Utility class for decoding JWT (JSON Web Tokens) from WorkOSAuth.
 */
UCLASS()
class WORKOSAUTH_API UWorkOSAuthJWTDecoder : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Decode an ID token and populate token data structure.
	 */
	UFUNCTION(BlueprintCallable, Category = "WorkOSAuth|JWT")
	static bool DecodeIdToken(
		const FString& IdToken,
		FWorkOSAuthTokenData& OutTokenData,
		FString& OutErrorMessage
	);

	/**
	 * Extract claims from ID token as a JSON object.
	 */
	static bool ExtractClaims(
		const FString& IdToken,
		TSharedPtr<FJsonObject>& OutClaims,
		FString& OutErrorMessage
	);

	/**
	 * Base64url decode a string.
	 */
	static bool Base64UrlDecode(const FString& Base64UrlString, TArray<uint8>& OutDecoded);

	/**
	 * Validate JWT format (3 parts separated by dots).
	 */
	static bool ValidateJWTFormat(const FString& JwtToken, FString& OutErrorMessage);

private:
	static bool ParseClaims(
		const TSharedPtr<FJsonObject>& Claims,
		const FString& IdToken,
		FWorkOSAuthTokenData& OutTokenData
	);

	static FString Base64UrlToBase64(const FString& Base64Url);
};
