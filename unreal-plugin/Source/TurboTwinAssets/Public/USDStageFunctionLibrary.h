// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "USDStageFunctionLibrary.generated.h"

/**
 * Settings for loading a USD stage at runtime via TurboTwin.
 */
USTRUCT(BlueprintType)
struct TURBOTWINASSETS_API FTurboTwinUSDSettings
{
	GENERATED_BODY()

	/** Collision type for generated meshes. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "USD")
	TEnumAsByte<ECollisionTraceFlag> CollisionType = ECollisionTraceFlag::CTF_UseDefault;

	/** Which USD prim kinds to collapse (bitmask). Default: Component (2) | Subcomponent (16) = 18. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "USD")
	int32 KindsToCollapse = 18;

	/** Whether to use prim kinds for mesh collapsing. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "USD")
	bool bUsePrimKindsForCollapsing = true;

	/** Whether to use the asset cache for imported meshes/materials. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "USD")
	bool bUseAssetCache = true;

	/** Initial time code for animation (0 = default pose). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "USD")
	float InitialTimeCode = 0.0f;
};

/**
 * @brief Static utility for loading USD stages at runtime.
 *
 * Spawns a UsdStageActor and configures it to load a USD/USDA/USDC/USDZ file.
 * This provides a simple C++/Blueprint API for runtime USD loading within the
 * TurboTwin ecosystem.
 *
 * Requires the USDImporter plugin to be installed. If USD support is not
 * available, LoadUSDStage returns nullptr and logs a warning.
 */
UCLASS()
class TURBOTWINASSETS_API UUSDStageFunctionLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Spawn a USD Stage Actor and load a USD file at runtime.
	 * @param WorldContext  Context object (automatic in Blueprint)
	 * @param FilePath      Path to .usd/.usda/.usdc/.usdz file (absolute or relative to project)
	 * @param Settings      Configuration struct for import behavior
	 * @param Transform     World transform for the spawned actor
	 * @return The spawned AUsdStageActor, or nullptr on failure (or if USD plugin is unavailable)
	 */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|USD", meta = (WorldContext = "WorldContext"))
	static AActor* LoadUSDStage(
		UObject* WorldContext,
		const FString& FilePath,
		const FTurboTwinUSDSettings& Settings,
		const FTransform& Transform);

	/** Resolve a file path to an absolute path, supporting project-relative and content paths. */
	static FString ResolveFilePath(const FString& FilePath);
};
