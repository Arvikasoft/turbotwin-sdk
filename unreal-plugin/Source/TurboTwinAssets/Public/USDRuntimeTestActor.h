// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "USDMeshCacheTypes.h"
#include "USDRuntimeTestActor.generated.h"

class ATwinAssetActor;

/**
 * @brief Test actor that loads a USD file at runtime.
 *
 * Supports two modes:
 * - **Direct mode** (default): Spawns a single AUsdStageActor per instance.
 * - **Shared mesh mode**: Uses USDMeshCache to load once and spawn lightweight
 *   ATwinAssetActors that share mesh data.
 *
 * Place in level and set the USDFilePath to test USD loading.
 */
UCLASS(BlueprintType)
class TURBOTWINASSETS_API AUSDRuntimeTestActor : public AActor
{
	GENERATED_BODY()

public:
	AUSDRuntimeTestActor();

	/** Path to the USD file to load (absolute path) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "USD")
	FString USDFilePath;

	/** Scale to apply to the loaded USD stage */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "USD")
	float Scale = 1.0f;

	/** Load the USD file immediately on BeginPlay */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "USD")
	bool bLoadOnBeginPlay = true;

	// --- Shared Mesh Instancing ---

	/** Use async loading with shared mesh cache instead of direct stage loading */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "USD|Shared Mesh")
	bool bUseSharedMeshInstancing = false;

	/** Number of instances to spawn when using shared mesh mode */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "USD|Shared Mesh", meta = (ClampMin = "1", EditCondition = "bUseSharedMeshInstancing"))
	int32 NumInstances = 5;

	/** Spacing between instances (in Unreal units) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "USD|Shared Mesh", meta = (EditCondition = "bUseSharedMeshInstancing"))
	float InstanceSpacing = 500.0f;

	// --- Results ---

	/** The spawned USD stage actor (set after direct loading) */
	UPROPERTY(BlueprintReadOnly, Category = "USD")
	AActor* LoadedStageActor = nullptr;

	/** Spawned instance actors (set after shared mesh loading) */
	UPROPERTY(BlueprintReadOnly, Category = "USD|Shared Mesh")
	TArray<ATwinAssetActor*> SpawnedInstances;

	/** Load the USD file now (direct mode) */
	UFUNCTION(BlueprintCallable, Category = "USD")
	AActor* LoadUSD();

protected:
	virtual void BeginPlay() override;

private:
	/** Callback when async mesh loading completes */
	UFUNCTION()
	void OnMeshesLoaded(bool bSuccess, const FUSDMeshData& MeshData);
};
