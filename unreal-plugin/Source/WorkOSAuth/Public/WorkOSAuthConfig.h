// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "WorkOSAuthPKCE.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "WorkOSAuthConfig.generated.h"



/**
 * Configuration for WorkOS AuthKit OIDC authentication.
 */
USTRUCT(BlueprintType)
struct WORKOSAUTH_API FWorkOSAuthConfig
{
	GENERATED_BODY()

	/**
	* WorkOS client ID (from WorkOS dashboard).
	* Format: "client_" followed by 26 letters and digits.
	*/
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WorkOSAuth|Config")
	FString ClientId;


	/**
	 * Authorization endpoint URL.
	 * Default: "https://api.workos.com/user_management/authorize"
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WorkOSAuth|Config")
	FString AuthorizationEndpoint = TEXT("https://api.workos.com/user_management/authorize");

	/**
	 * Token endpoint URL.
	 * Default: "https://api.workos.com/user_management/authenticate"
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WorkOSAuth|Config")
	FString TokenEndpoint = TEXT("https://api.workos.com/user_management/authenticate");

	/**
	 * Redirect URI (local callback URL).
	 * Default: "http://127.0.0.1:4000/auth/callback"
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WorkOSAuth|Config")
	FString RedirectUri = TEXT("http://127.0.0.1:4000/auth/callback");

	/**
	 * OAuth scopes to request.
	 * offline_access is required for WorkOS to return a refresh_token,
	 * which enables seamless token refresh without disconnecting the session.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WorkOSAuth|Config")
	FString Scopes = TEXT("openid profile email offline_access");

	/**
	 * WorkOS organization ID. When set, forces authentication into this specific org.
	 * This ensures the JWT contains the correct org_id claim for the target database.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WorkOSAuth|Config")
	FString OrganizationId;

	FWorkOSAuthConfig()
		: AuthorizationEndpoint(TEXT("https://api.workos.com/user_management/authorize"))
		, TokenEndpoint(TEXT("https://api.workos.com/user_management/authenticate"))
		, RedirectUri(TEXT("http://127.0.0.1:4000/auth/callback"))
		, Scopes(TEXT("openid profile email"))
	{
	}
};

/**
 * Utility class for building WorkOSAuth authorization URLs and handling OAuth flow.
 */
UCLASS()
class WORKOSAUTH_API UWorkOSAuthURLBuilder : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Build authorization URL for WorkOSAuth OAuth flow.
	 *
	 * @param Config WorkOSAuth configuration
	 * @param PKCEParams PKCE parameters (code_challenge, state)
	 * @return Complete authorization URL to open in browser
	 */
	UFUNCTION(BlueprintCallable, Category = "WorkOSAuth|URL")
	static FString BuildAuthorizationURL(
		const FWorkOSAuthConfig& Config,
		const FWorkOSAuthPKCEParams& PKCEParams
	);

	/**
	 * Parse callback URL to extract authorization code and state.
	 *
	 * @param CallbackURL Full callback URL from redirect
	 * @param OutAuthorizationCode Extracted authorization code
	 * @param OutState Extracted state parameter
	 * @param OutError Extracted error (if any)
	 * @param OutErrorDescription Extracted error description (if any)
	 * @return True if successfully parsed, false if error
	 */
	UFUNCTION(BlueprintCallable, Category = "WorkOSAuth|URL")
	static bool ParseCallbackURL(
		const FString& CallbackURL,
		FString& OutAuthorizationCode,
		FString& OutState,
		FString& OutError,
		FString& OutErrorDescription
	);

	/**
	 * URL-encode a string for use in query parameters.
	 *
	 * @param Value String to encode
	 * @return URL-encoded string
	 */
	static FString URLEncode(const FString& Value);

	/**
	 * URL-decode a string from query parameters.
	 *
	 * @param Value URL-encoded string
	 * @return Decoded string
	 */
	static FString URLDecode(const FString& Value);

	/**
	 * Parse query string into key-value pairs.
	 *
	 * @param QueryString Query string (without leading '?')
	 * @return Map of parameter names to values
	 */
	static TMap<FString, FString> ParseQueryString(const FString& QueryString);
};
