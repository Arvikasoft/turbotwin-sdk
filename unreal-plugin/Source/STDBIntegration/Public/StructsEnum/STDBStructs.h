// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Misc/DateTime.h"
#include "STDBStructs.generated.h"

/**
 * Structure representing Spacetime connection configuration.
 * Contains information needed to connect to a Spacetime instance.
 */
USTRUCT(BlueprintType)
struct FSTDBAuthInfo
{
	GENERATED_BODY()

public:

	/**
	 * The host (endpoint) for the Spacetime server.
	 * Used to build the WebSocket connection URL.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default", meta = (ToolTip = "The Spacetime server host URL."))
	FString Host;

	/**
	 * The Spacetime module (database) name.
	 * Identifies which module to connect to on the server.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default", meta = (ToolTip = "The Spacetime module name to connect to."))
	FString ModuleName;

};
