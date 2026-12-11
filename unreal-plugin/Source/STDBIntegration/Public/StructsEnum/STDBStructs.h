// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Misc/DateTime.h"
#include "STDBStructs.generated.h"

/**
 * Structure representing SpacetimeDB connection configuration.
 * Contains information needed to connect to a SpacetimeDB instance.
 */
USTRUCT(BlueprintType)
struct FSTDBAuthInfo
{
	GENERATED_BODY()

public:

	/**
	 * The host (endpoint) for the SpacetimeDB server.
	 * Used to build the WebSocket connection URL.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default", meta = (ToolTip = "The SpacetimeDB server host URL."))
	FString Host;

	/**
	 * The SpacetimeDB module (database) name.
	 * Identifies which module to connect to on the server.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default", meta = (ToolTip = "The SpacetimeDB module name to connect to."))
	FString ModuleName;

};
