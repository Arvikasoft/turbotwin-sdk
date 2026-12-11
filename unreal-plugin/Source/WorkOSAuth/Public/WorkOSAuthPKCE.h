// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "WorkOSAuthPKCE.generated.h"

/**
 * PKCE (Proof Key for Code Exchange) parameters for WorkOSAuth OAuth flow.
 *
 * PKCE prevents authorization code interception attacks by:
 * 1. Client generates random code_verifier (128 chars)
 * 2. Client creates code_challenge = SHA256(code_verifier)
 * 3. Authorization request includes code_challenge
 * 4. Token exchange includes code_verifier for validation
 *
 * Spec: RFC 7636 - https://tools.ietf.org/html/rfc7636
 */
USTRUCT(BlueprintType)
struct WORKOSAUTH_API FWorkOSAuthPKCEParams
{
	GENERATED_BODY()

	/**
	 * Code verifier - random 128-character base64url string.
	 * Used in token exchange to verify the authorization request.
	 */
	UPROPERTY(BlueprintReadOnly, Category = "WorkOSAuth|PKCE")
	FString CodeVerifier;

	/**
	 * Code challenge - SHA256 hash of code_verifier, base64url encoded.
	 * Sent in authorization request.
	 */
	UPROPERTY(BlueprintReadOnly, Category = "WorkOSAuth|PKCE")
	FString CodeChallenge;

	/**
	 * Code challenge method - always "S256" for SHA-256.
	 */
	UPROPERTY(BlueprintReadOnly, Category = "WorkOSAuth|PKCE")
	FString CodeChallengeMethod = TEXT("S256");

	/**
	 * State parameter - random 32-character string for CSRF protection.
	 * Sent in authorization request and validated in callback.
	 */
	UPROPERTY(BlueprintReadOnly, Category = "WorkOSAuth|PKCE")
	FString State;

	FWorkOSAuthPKCEParams()
		: CodeChallengeMethod(TEXT("S256"))
	{
	}
};

/**
 * Utility class for generating PKCE parameters for WorkOSAuth OAuth flow.
 */
UCLASS()
class WORKOSAUTH_API UWorkOSAuthPKCE : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Generate complete PKCE parameters (code_verifier, code_challenge, state).
	 *
	 * @return PKCE parameters ready for OAuth flow
	 */
	UFUNCTION(BlueprintCallable, Category = "WorkOSAuth|PKCE")
	static FWorkOSAuthPKCEParams GeneratePKCEParams();

	/**
	 * Generate a random code verifier (128 characters, base64url).
	 *
	 * @return Random base64url string (128 chars)
	 */
	static FString GenerateCodeVerifier();

	/**
	 * Generate code challenge from code verifier using SHA-256.
	 *
	 * @param CodeVerifier The code verifier to hash
	 * @return SHA-256 hash of verifier, base64url encoded
	 */
	static FString GenerateCodeChallenge(const FString& CodeVerifier);

	/**
	 * Generate a random state parameter (32 characters, base64url).
	 * Used for CSRF protection.
	 *
	 * @return Random base64url string (32 chars)
	 */
	static FString GenerateState();

	/**
	 * Validate PKCE parameters are correctly formatted.
	 *
	 * @param Params The PKCE parameters to validate
	 * @param OutErrorMessage Error message if validation fails
	 * @return True if valid, false otherwise
	 */
	UFUNCTION(BlueprintCallable, Category = "WorkOSAuth|PKCE")
	static bool ValidatePKCEParams(const FWorkOSAuthPKCEParams& Params, FString& OutErrorMessage);

private:
	/**
	 * Generate cryptographically secure random bytes.
	 *
	 * @param NumBytes Number of random bytes to generate
	 * @return Array of random bytes
	 */
	static TArray<uint8> GenerateRandomBytes(int32 NumBytes);

	/**
	 * Convert bytes to base64url encoding (RFC 4648).
	 * Base64url uses '-' instead of '+' and '_' instead of '/', with no padding.
	 *
	 * @param Data Bytes to encode
	 * @return Base64url-encoded string
	 */
	static FString EncodeBase64Url(const TArray<uint8>& Data);

	/**
	 * Compute SHA-256 hash of input string.
	 *
	 * @param Input String to hash
	 * @return SHA-256 hash as byte array
	 */
	static TArray<uint8> ComputeSHA256(const FString& Input);
};
