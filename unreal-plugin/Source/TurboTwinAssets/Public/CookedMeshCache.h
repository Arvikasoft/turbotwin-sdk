// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/EngineSubsystem.h"
#include "USDMeshCacheTypes.h"
#include "Engine/StreamableManager.h"
#include "CookedMeshCache.generated.h"

class UCookedUsdManifest;

/** Fired when a manifest async-load (manifest + content) completes. */
DECLARE_DELEGATE_TwoParams(FOnCookedManifestLoaded, bool /*bSuccess*/, const FUSDMeshData& /*MeshData*/);

DECLARE_MULTICAST_DELEGATE_TwoParams(FOnCookedLoadQueueStarted, int32 /*Total*/, const FString& /*FirstPath*/);
DECLARE_MULTICAST_DELEGATE_ThreeParams(FOnCookedLoadQueueProgress, int32 /*Completed*/, int32 /*Total*/, const FString& /*CurrentPath*/);
DECLARE_MULTICAST_DELEGATE(FOnCookedLoadQueueFinished);

/**
 * Async loader/cache for cooked UCookedUsdManifest assets and the meshes/materials
 * each manifest references. Coalesces concurrent requests for the same path,
 * throttles in-flight loads, and holds FStreamableHandles to keep resolved assets
 * alive until eviction. Cache hits return synchronously.
 */
UCLASS()
class TURBOTWINASSETS_API UCookedMeshCache : public UEngineSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	// --- Public query API ---

	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Cooked|Cache")
	bool IsManifestCached(const FString& ManifestObjPath) const;

	FUSDMeshData GetCachedManifestData(const FString& ManifestObjPath) const;

	/** Drop all cached entries + handles. Live in-flight loads are abandoned (callbacks won't fire). */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Cooked|Cache")
	void EvictAll();

	/**
	 * Drop the cached entries (and their keepalive handles) whose manifest object
	 * path sits under @p UfsRoot, e.g. "/USDToNaniteImports/Models/foo/foo/".
	 * Used when the pak behind that root is replaced by a newer version: the
	 * cached FUSDMeshData still points at the old version's UStaticMesh objects,
	 * and a cache hit would serve them straight back. In-flight loads for that
	 * root are left alone — they resolve against whatever is mounted when they
	 * land, and the caller is tearing their consumers down anyway.
	 * @return number of cached entries dropped.
	 */
	int32 EvictUnderRoot(const FString& UfsRoot);

	int32 GetCacheCount() const { return ManifestCache.Num(); }
	int32 GetInFlightCount() const { return ManifestInFlight.Num(); }

	// --- Async load API ---

	/**
	 * Begin async load of a cooked manifest + every mesh/material it references.
	 * Coalesces concurrent requests for the same ManifestObjPath. Callback fires
	 * on the game thread when both stages complete (or fail).
	 */
	void BeginLoadManifest(const FString& ManifestObjPath, FOnCookedManifestLoaded Callback);

	/** Throttle. 0 = unlimited. Lazily read from project settings on first request. */
	int32 MaxConcurrentLoads = 8;

	// --- Progress delegates ---

	FOnCookedLoadQueueStarted OnLoadQueueStarted;
	FOnCookedLoadQueueProgress OnLoadQueueProgress;
	FOnCookedLoadQueueFinished OnLoadQueueFinished;

private:
	struct FManifestInFlight
	{
		TSharedPtr<FStreamableHandle> ManifestHandle;
		TSharedPtr<FStreamableHandle> ContentHandle;
		TArray<FOnCookedManifestLoaded> Callbacks;
	};

	UPROPERTY()
	TMap<FString, FUSDMeshData> ManifestCache;

	/** Hold strong stream handles so loaded packages don't GC until eviction. */
	TMap<FString, TSharedPtr<FStreamableHandle>> ManifestKeepalive;

	TMap<FString, FManifestInFlight> ManifestInFlight;

	TArray<FString> Queue;
	int32 ActiveCount = 0;
	int32 TotalBatchCount = 0;
	int32 CompletedBatchCount = 0;

	void StartManifestLoad(const FString& ManifestObjPath);
	void OnManifestStreamLoaded(FString ManifestObjPath);
	void OnManifestContentStreamLoaded(FString ManifestObjPath);
	void FireManifestCallbacks(const FString& ManifestObjPath, bool bOk, const FUSDMeshData& MeshData);

	void FinishLoad(const FString& Path);
	void ProcessQueue();
};
