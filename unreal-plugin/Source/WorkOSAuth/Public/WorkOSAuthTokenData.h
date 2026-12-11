// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "WorkOSAuthTokenData.generated.h"

/**
 * Token data structure for WorkOS AuthKit OIDC authentication.
 *
 * Contains access token (JWT) and extracted user claims from WorkOS.
 * WorkOS provides refresh tokens for session management.
 */
USTRUCT(BlueprintType)
struct WORKOSAUTH_API FWorkOSAuthTokenData
{
	GENERATED_BODY()

public:
	// ==================== Token Data ====================

	/**
	 * Access token (JWT) used for WebSocket authentication.
	 * Format: Bearer token for Authorization header.
	 * Note: Field kept as "IdToken" for API compatibility.
	 */
	UPROPERTY(BlueprintReadOnly, Category = "WorkOSAuth|Token")
	FString IdToken;

	/**
	 * Refresh token used to obtain a new access token when the current one expires.
	 * Returned by WorkOS during authentication and token refresh flows.
	 */
	UPROPERTY(BlueprintReadOnly, Category = "WorkOSAuth|Token")
	FString RefreshToken;

	/**
	 * Unix timestamp when token expires (iat + 900 seconds).
	 * Token expires 15 minutes after issuance.
	 */
	UPROPERTY(BlueprintReadOnly, Category = "WorkOSAuth|Token")
	int64 ExpiresAt = 0;

	/**
	 * Unix timestamp when token was issued (from 'iat' claim).
	 */
	UPROPERTY(BlueprintReadOnly, Category = "WorkOSAuth|Token")
	int64 IssuedAt = 0;

	// ==================== User Information ====================

	/**
	 * Unique user identifier (from 'sub' claim).
	 * Example: "user_01EXAMPLE0000000000000"
	 */
	UPROPERTY(BlueprintReadOnly, Category = "WorkOSAuth|User")
	FString UserId;

	/**
	 * User's email address (from 'email' claim).
	 */
	UPROPERTY(BlueprintReadOnly, Category = "WorkOSAuth|User")
	FString Email;

	/**
	 * Email verification status (from 'email_verified' claim).
	 */
	UPROPERTY(BlueprintReadOnly, Category = "WorkOSAuth|User")
	bool bEmailVerified = false;

	/**
	 * User's full name (from 'name' claim).
	 */
	UPROPERTY(BlueprintReadOnly, Category = "WorkOSAuth|User")
	FString Name;

	/**
	 * User's given name / first name (from 'given_name' claim).
	 */
	UPROPERTY(BlueprintReadOnly, Category = "WorkOSAuth|User")
	FString GivenName;

	/**
	 * User's family name / last name (from 'family_name' claim).
	 */
	UPROPERTY(BlueprintReadOnly, Category = "WorkOSAuth|User")
	FString FamilyName;

	/**
	 * Login method used (from 'login_method' claim).
	 * Example: "google"
	 */
	UPROPERTY(BlueprintReadOnly, Category = "WorkOSAuth|User")
	FString LoginMethod;

	/**
	 * WorkOSAuth project identifier (from 'project_id' claim).
	 * Example: "project_01EXAMPLE0000000000000"
	 */
	UPROPERTY(BlueprintReadOnly, Category = "WorkOSAuth|User")
	FString ProjectId;

	// ==================== Organization ====================

	/**
	 * Organization ID (from 'org_id' claim).
	 * Present when user authenticated into a specific WorkOS organization.
	 * Example: "org_<26 characters>"
	 */
	UPROPERTY(BlueprintReadOnly, Category = "WorkOSAuth|Organization")
	FString OrganizationId;

	/**
	 * AuthKit session ID (from the access token's 'sid' claim). Logout ends this browser
	 * session through the WorkOS logout URL, so the next sign-in can pick another account.
	 */
	UPROPERTY(BlueprintReadOnly, Category = "WorkOSAuth|Session")
	FString SessionId;

	// ==================== Helper Methods ====================

	/**
	 * Check if the token has expired.
	 * @return True if current time >= ExpiresAt, false otherwise
	 */
	bool IsExpired() const
	{
		return FDateTime::UtcNow().ToUnixTimestamp() >= ExpiresAt;
	}

	/**
	 * Check if the token is valid (not expired and has ID token).
	 * @return True if token is valid, false otherwise
	 */
	bool IsValid() const
	{
		return !IdToken.IsEmpty() && !IsExpired();
	}

	/**
	 * Check if re-authentication should be triggered.
	 * Triggers 3 minutes (180 seconds) before expiration to warn user.
	 * @return True if within 3 minutes of expiration, false otherwise
	 */
	bool ShouldReAuthenticate() const
	{
		int64 ReAuthThreshold = ExpiresAt - 180; // 3 minutes before expiry
		return FDateTime::UtcNow().ToUnixTimestamp() >= ReAuthThreshold;
	}

	/**
	 * Get remaining time until token expires.
	 * @return Seconds until expiration (0 if already expired)
	 */
	int32 GetSecondsUntilExpiration() const
	{
		return FMath::Max(0, static_cast<int32>(ExpiresAt - FDateTime::UtcNow().ToUnixTimestamp()));
	}

	/**
	 * Get expiration time as FDateTime.
	 * @return Expiration time
	 */
	FDateTime GetExpirationDateTime() const
	{
		return FDateTime::FromUnixTimestamp(ExpiresAt);
	}

	/**
	 * Get issued time as FDateTime.
	 * @return Issued time
	 */
	FDateTime GetIssuedDateTime() const
	{
		return FDateTime::FromUnixTimestamp(IssuedAt);
	}

	/**
	 * Reset token data to default state (clears all fields).
	 */
	void Reset()
	{
		IdToken.Empty();
		RefreshToken.Empty();
		ExpiresAt = 0;
		IssuedAt = 0;
		UserId.Empty();
		Email.Empty();
		bEmailVerified = false;
		Name.Empty();
		GivenName.Empty();
		FamilyName.Empty();
		LoginMethod.Empty();
		ProjectId.Empty();
		OrganizationId.Empty();
		SessionId.Empty();
	}

	/**
	 * Get a display-friendly string representation of the token data.
	 * @return Formatted string with user info and expiration
	 */
	FString ToString() const
	{
		if (!IsValid())
		{
			return TEXT("Invalid Token");
		}

		return FString::Printf(
			TEXT("User: %s (%s) | Org: %s | Expires: %s | %d seconds remaining"),
			*Name,
			*Email,
			*OrganizationId,
			*GetExpirationDateTime().ToString(),
			GetSecondsUntilExpiration()
		);
	}

	// Default constructor
	FWorkOSAuthTokenData()
		: ExpiresAt(0)
		, IssuedAt(0)
		, bEmailVerified(false)
	{
	}
};
