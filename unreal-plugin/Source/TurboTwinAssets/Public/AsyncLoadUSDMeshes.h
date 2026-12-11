// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintAsyncActionBase.h"
#include "USDMeshCacheTypes.h"
#include "USDStageFunctionLibrary.h"
#include "AsyncLoadUSDMeshes.generated.h"

/**
 * @brief Async Blueprint action that loads USD meshes via the shared cache.
 *
 * If the file is already cached, fires OnSuccess on the next tick.
 * If a load is in-flight, coalesces with the existing request.
 * Otherwise, initiates a new load through UUSDMeshCache.
 *
 * Usage in Blueprint: "Load USD Meshes" node with OnSuccess/OnFailure pins.
 */
UCLASS()
class TURBOTWINASSETS_API UAsyncLoadUSDMeshes : public UBlueprintAsyncActionBase
{
	GENERATED_BODY()

public:
	/**
	 * Load USD meshes asynchronously via the shared mesh cache.
	 * @param WorldContext  Context object (automatic in Blueprint)
	 * @param FilePath      Path to .usd/.usda/.usdc/.usdz file (absolute or relative to project)
	 * @param Settings      Configuration struct for import behavior
	 * @return The async action node
	 */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|USD",
		meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContext"))
	static UAsyncLoadUSDMeshes* LoadUSDMeshes(
		UObject* WorldContext,
		const FString& FilePath,
		const FTurboTwinUSDSettings& Settings);

	/** Fires when meshes are loaded successfully. */
	UPROPERTY(BlueprintAssignable, Category = "TurboTwin|USD")
	FOnUSDMeshesLoaded OnSuccess;

	/** Fires if loading fails. */
	UPROPERTY(BlueprintAssignable, Category = "TurboTwin|USD")
	FOnUSDMeshesLoaded OnFailure;

	virtual void Activate() override;

private:
	void OnLoadComplete(bool bSuccess, const FUSDMeshData& MeshData);

	/** Weak: this action is rooted while a load is in flight, so a strong
	 *  reference would pin the (possibly dying PIE) world until completion. */
	TWeakObjectPtr<UObject> WorldContext;

	FString FilePath;
	FTurboTwinUSDSettings Settings;

	/** A failed BeginLoad completes this action directly while its registered
	 *  cache callback may still fire later (e.g. from EvictAll): complete once. */
	bool bCompleted = false;
};
