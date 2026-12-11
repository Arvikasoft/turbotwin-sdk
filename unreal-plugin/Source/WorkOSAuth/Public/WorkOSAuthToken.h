// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "UObject/NoExportTypes.h"
#include "WorkOSAuthTokenData.h"
#include "WorkOSAuthToken.generated.h"

/**
 * Blueprint-friendly wrapper for WorkOSAuth token data.
 */
UCLASS(BlueprintType)
class WORKOSAUTH_API UWorkOSAuthToken : public UObject
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "WorkOSAuth|Token", meta = (WorldContext = "WorldContextObject"))
	static UWorkOSAuthToken* CreateFromTokenData(UObject* WorldContextObject, const FWorkOSAuthTokenData& TokenData);

	UFUNCTION(BlueprintPure, Category = "WorkOSAuth|Token")
	const FWorkOSAuthTokenData& GetTokenData() const { return TokenData; }

	UFUNCTION(BlueprintPure, Category = "WorkOSAuth|Token")
	FString GetIdToken() const { return TokenData.IdToken; }

	UFUNCTION(BlueprintPure, Category = "WorkOSAuth|Token")
	FString GetUserId() const { return TokenData.UserId; }

	UFUNCTION(BlueprintPure, Category = "WorkOSAuth|Token")
	FString GetEmail() const { return TokenData.Email; }

	UFUNCTION(BlueprintPure, Category = "WorkOSAuth|Token")
	FString GetName() const { return TokenData.Name; }

	UFUNCTION(BlueprintPure, Category = "WorkOSAuth|Token")
	bool IsEmailVerified() const { return TokenData.bEmailVerified; }

	UFUNCTION(BlueprintPure, Category = "WorkOSAuth|Token")
	bool IsExpired() const { return TokenData.IsExpired(); }

	UFUNCTION(BlueprintPure, Category = "WorkOSAuth|Token")
	bool IsValid() const { return TokenData.IsValid(); }

	UFUNCTION(BlueprintPure, Category = "WorkOSAuth|Token")
	bool ShouldReAuthenticate() const { return TokenData.ShouldReAuthenticate(); }

	UFUNCTION(BlueprintPure, Category = "WorkOSAuth|Token")
	int32 GetSecondsUntilExpiration() const { return TokenData.GetSecondsUntilExpiration(); }

	UFUNCTION(BlueprintPure, Category = "WorkOSAuth|Token")
	FDateTime GetExpirationDateTime() const { return TokenData.GetExpirationDateTime(); }

	UFUNCTION(BlueprintPure, Category = "WorkOSAuth|Token")
	FDateTime GetIssuedDateTime() const { return TokenData.GetIssuedDateTime(); }

	UFUNCTION(BlueprintPure, Category = "WorkOSAuth|Token")
	FString GetLoginMethod() const { return TokenData.LoginMethod; }

	UFUNCTION(BlueprintPure, Category = "WorkOSAuth|Token")
	FString GetProjectId() const { return TokenData.ProjectId; }

	UFUNCTION(BlueprintPure, Category = "WorkOSAuth|Token")
	FString ToString() const { return TokenData.ToString(); }

	void SetTokenData(const FWorkOSAuthTokenData& NewTokenData) { TokenData = NewTokenData; }

protected:
	UPROPERTY()
	FWorkOSAuthTokenData TokenData;
};
