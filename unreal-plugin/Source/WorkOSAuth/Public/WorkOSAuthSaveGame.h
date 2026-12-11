// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "WorkOSAuthSaveGame.generated.h"

/**
 * Save game object for persisting SpacetimeDB authentication tokens
 * between sessions. Tokens are stored encrypted using platform-native
 * security (DPAPI on Windows, Keychain on Mac, etc.)
 */
UCLASS()
class WORKOSAUTH_API UWorkOSAuthSaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	UWorkOSAuthSaveGame();

	/** The encrypted identity token from SpacetimeDB authentication */
	UPROPERTY()
	FString EncryptedIdentityToken;

	/** The encrypted refresh token for obtaining new access tokens */
	UPROPERTY()
	FString EncryptedRefreshToken;

	/** Unix timestamp when this token expires */
	UPROPERTY()
	int64 ExpiresAtUnixTime = 0;

	/** Unix timestamp when the token was last saved (for debugging/diagnostics) */
	UPROPERTY()
	int64 LastAuthTime = 0;

	/** User display name from WorkOS profile (not in JWT, so persisted separately) */
	UPROPERTY()
	FString DisplayName;
};
