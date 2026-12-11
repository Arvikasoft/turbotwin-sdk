// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Misc/DateTime.h"

#include "BaseClasses/DigitalTwinBackendSubsystem.h"

#include "AuthenticationStructs.generated.h"


/**	Digital twin backend type in use, identifying the platform or service hosting digital twin data. */
UENUM(BlueprintType)
enum class EDigitalTwinBackendType : uint8
{
	/** No digital twin backend is selected. */
	None	UMETA(DisplayName = "None"),
	/** SpacetimeDB is being used as the digital twin backend. */
	STDB   UMETA(DisplayName = "SpacetimeDB")
};


/**
 * Full configuration struct holding digital twin backend configuration.
 * This aggregates all relevant configurations into one place for loading, saving, and selecting active configs.
 */
USTRUCT(BlueprintType)
struct FFullConfig
{
	GENERATED_BODY()

	/** A unique name identifying this configuration. Corresponds to a config file name. */
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "TurboTwin|Config")
	FString Name;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "TurboTwin|Config")
	EDigitalTwinBackendType DigitalTwinBackendType = EDigitalTwinBackendType::None;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "TurboTwin|Config")
	TMap<FString, FString> DigitalTwinBackendParams;

	/** Whether this configuration is currently active. Only one config should be active at a time. */
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "TurboTwin|Config")
	bool Active = false;

};
