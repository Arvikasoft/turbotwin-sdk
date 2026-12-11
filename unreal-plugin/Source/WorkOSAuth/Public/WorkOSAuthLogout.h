// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintAsyncActionBase.h"
#include "WorkOSAuthLogout.generated.h"

/**
 * Delegate for logout completion.
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(
	FOnLogoutComplete,
	bool, bSuccess
);

/**
 * Async action for logging out from WorkOSAuth.
 *
 * Clears the authentication token from the subsystem.
 * Note: WorkOSAuth doesn't have a server-side logout endpoint,
 * so we just clear the local token.
 */
UCLASS()
class WORKOSAUTH_API UWorkOSAuthLogout : public UBlueprintAsyncActionBase
{
	GENERATED_BODY()

public:
	/**
	 * Logout from WorkOSAuth (clears local token).
	 *
	 * @return Async action object
	 */
	UFUNCTION(BlueprintCallable, Category = "WorkOSAuth", meta = (BlueprintInternalUseOnly = "true"))
	static UWorkOSAuthLogout* Logout();

	virtual void Activate() override;

	/** Called when logout completes */
	UPROPERTY(BlueprintAssignable, Category = "WorkOSAuth")
	FOnLogoutComplete OnComplete;
};
