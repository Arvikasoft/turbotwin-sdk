// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "ConfigManagementInterface.generated.h"

// This class does not need to be modified.
UINTERFACE(MinimalAPI, BlueprintType)
class UConfigManagementInterface : public UInterface
{
	GENERATED_BODY()
};

/**
 * IConfigManagementInterface
 *
 * This interface facilitates communication between the configuration
 * management widget and any Blueprints that depend on it. It provides
 * methods to propagate changes in configuration values.
 */
class TURBOTWIN_API IConfigManagementInterface
{
	GENERATED_BODY()

public:

	/**
	 * Updates the Digital Twin Backend name in the dependent systems.
	 *
	 * @param DigitalTwinBackendName - The name of the Digital Twin Backend as specified in the configuration
	 *                                 (e.g., "Spacetime" for Spacetime).
	 */
	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "Config Management Interface")
	void UpdateDigitalTwinBackendName(const FString& DigitalTwinBackendName);

	/**
	 * Updates the Version Control name in the dependent systems.
	 *
	 * @param VersionControlName - The name of the Version Control system as specified in the configuration
	 *                             (e.g., "Git" for Git-based version control).
	 */
	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "Config Management Interface")
	void UpdateVersionControlName(const FString& VersionControlName);
};
