// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/EngineSubsystem.h"
#include "USDMeshCacheTypes.h"
#include "USDStageFunctionLibrary.h"
#include "USDMeshCache.generated.h"

class SWidget;
class STextBlock;
class SProgressBar;

/** Callback type for internal load completion notifications. */
DECLARE_DELEGATE_TwoParams(FOnMeshCacheLoadComplete, bool /*bSuccess*/, const FUSDMeshData& /*MeshData*/);

/** Broadcast when the load queue starts processing (idle -> active). */
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnUSDLoadQueueStarted, int32 /*Total*/, const FString& /*FirstFile*/);

/** Broadcast after each file completes. Use for progress UI. */
DECLARE_MULTICAST_DELEGATE_ThreeParams(FOnUSDLoadQueueProgress, int32 /*Completed*/, int32 /*Total*/, const FString& /*CurrentFile*/);

/** Broadcast when all queued loads have finished. */
DECLARE_MULTICAST_DELEGATE(FOnUSDLoadQueueFinished);

/**
 * @brief Engine subsystem that caches USD mesh data for shared instancing.
 *
 * Loads a USD file once via a hidden AUsdStageActor, extracts all static meshes,
 * and serves them to multiple ATwinAssetActors. Coalesces in-flight requests
 * so that 100 actors requesting the same file only trigger 1 actual load.
 *
 * When MaxConcurrentLoads > 0, loads are queued and a progress overlay is shown
 * automatically. The overlay is managed directly by this subsystem.
 *
 * The hidden source AUsdStageActor is kept alive because it owns the transient
 * UStaticMesh/UMaterial assets via its UUsdAssetCache3.
 */
UCLASS()
class TURBOTWINASSETS_API UUSDMeshCache : public UEngineSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	// --- Public query API ---

	/** Check if meshes for a resolved file path are already cached. */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|USD|Cache")
	bool IsCached(const FString& ResolvedFilePath) const;

	/** Get cached mesh data for a resolved file path. Returns invalid data if not cached. */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|USD|Cache")
	FUSDMeshData GetCachedMeshData(const FString& ResolvedFilePath) const;

	/** Check if a load is currently in-flight for this path. */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|USD|Cache")
	bool IsLoading(const FString& ResolvedFilePath) const;

	/** Evict a single cache entry and destroy its hidden source actor. */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|USD|Cache")
	void EvictCache(const FString& ResolvedFilePath);

	/** Evict all cache entries and destroy all hidden source actors. */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|USD|Cache")
	void EvictAll();

	/** Get the number of cached entries. */
	int32 GetCacheCount() const { return Cache.Num(); }

	/**
	 * Maximum number of USD files to load concurrently.
	 * 0 = unlimited (all load simultaneously, no overlay).
	 * Read lazily from UTurboTwinSettings::MaxConcurrentUSDLoads on first BeginLoad().
	 */
	int32 MaxConcurrentLoads = 1;

	// --- Internal API (called by AsyncLoadUSDMeshes) ---

	/**
	 * Begin loading a USD file. If the concurrency limit allows, spawns a hidden
	 * AUsdStageActor immediately; otherwise queues the request.
	 * @return true if load was initiated/queued (or was already in-flight/cached), false on immediate failure
	 */
	bool BeginLoad(UObject* WorldContext, const FString& ResolvedPath, const FTurboTwinUSDSettings& Settings);

	/** Register a callback for when a load completes. Safe to call even if already cached. */
	void RegisterLoadCallback(const FString& ResolvedPath, const FOnMeshCacheLoadComplete& Callback);

	// --- Progress delegates (subscribe from UI layer if needed) ---

	/** Broadcast when the load queue starts processing (idle -> active). */
	FOnUSDLoadQueueStarted OnLoadQueueStarted;

	/** Broadcast after each file completes. Use for progress UI. */
	FOnUSDLoadQueueProgress OnLoadQueueProgress;

	/** Broadcast when all queued loads have finished. */
	FOnUSDLoadQueueFinished OnLoadQueueFinished;

	// --- Loading overlay (managed directly by this subsystem) ---
	void ShowLoadingOverlay(int32 Total);
	void UpdateLoadingOverlay(int32 Completed, int32 Total);
	void HideLoadingOverlay();
	bool bDebugOverlayVisible = false;

private:
	/** A queued load request waiting for a concurrency slot. */
	struct FPendingLoadRequest
	{
		TWeakObjectPtr<UObject> WorldContext;
		FString ResolvedPath;
		FTurboTwinUSDSettings Settings;
	};

	/** Actually spawn the hidden AUsdStageActor and call SetRootLayer. */
	bool ExecuteLoad(UObject* WorldContext, const FString& ResolvedPath, const FTurboTwinUSDSettings& Settings);

	/** Dequeue and start the next load(s) if under the concurrency limit. */
	void ProcessQueue();

	/** Called when a single load finishes (success or fail). Advances the queue. */
	void OnSingleLoadFinished(const FString& ResolvedPath);

	/** Get MaxConcurrentLoads value. Lazily reads from project settings on first call. */
	int32 GetMaxConcurrentLoads();

	/** Extract mesh data from a loaded AUsdStageActor's component hierarchy. */
	FUSDMeshData ExtractMeshData(AActor* StageActor, const FString& ResolvedPath);

	/** Called when a stage actor finishes parsing. Starts polling for mesh components. */
	void OnStageLoaded(const FString& ResolvedPath);

	/** Called when mesh components are available (or timeout). Extracts, caches, and fires callbacks. */
	void FinalizeExtraction(const FString& ResolvedPath);

	/** Fire failure callbacks for a path and clean up pending state. */
	void FireFailureCallbacks(const FString& ResolvedPath);

	TSharedPtr<SWidget> OverlayWidget;
	TSharedPtr<SWidget> OverlaySlot;
	TSharedPtr<STextBlock> OverlayProgressText;
	TSharedPtr<SProgressBar> OverlayProgressBar;
	TSharedPtr<SVerticalBox> OverlayFailedList;

	/** Add a failed filename to the loading overlay in red. */
	void AddFailedFileToOverlay(const FString& FileName);

	/** Completed cache entries: ResolvedPath -> MeshData */
	UPROPERTY()
	TMap<FString, FUSDMeshData> Cache;

	/** Hidden source actors kept alive for GC (they own the mesh/material assets).
	 *  ResolvedPath -> SourceActor */
	UPROPERTY()
	TMap<FString, TObjectPtr<AActor>> SourceActors;

	/** In-flight load tracking: ResolvedPath -> weak ptr to stage actor being loaded */
	TMap<FString, TWeakObjectPtr<AActor>> InFlightActors;

	/** Queued callbacks for in-flight loads */
	TMap<FString, TArray<FOnMeshCacheLoadComplete>> PendingCallbacks;

	/** Requests waiting for a concurrency slot. */
	TArray<FPendingLoadRequest> LoadQueue;

	/** Paths currently being loaded (between ExecuteLoad and FinalizeExtraction/failure). */
	TSet<FString> ActiveLoads;

	/** Per-path retry count for mesh component generation failures. */
	TMap<FString, int32> RetryCount;

	/** Maximum number of retries when mesh components fail to generate. */
	static constexpr int32 MaxRetries = 3;

	/** Seconds to wait for mesh components before retrying. Successful loads complete in <2s. */
	static constexpr double MeshPollTimeoutSeconds = 3.0;

	/** Per-path context stored for retries (WorldContext + Settings needed to re-execute). */
	struct FInFlightContext
	{
		TWeakObjectPtr<UObject> WorldContext;
		FTurboTwinUSDSettings Settings;
	};
	TMap<FString, FInFlightContext> InFlightContexts;

	/** Attempt to retry a failed load. Returns true if a retry was queued, false if retries exhausted. */
	bool RetryLoad(const FString& ResolvedPath);

	/** Called when any world is torn down. Evicts cache for PIE/Game worlds so
	 *  stale mesh pointers don't persist into the next PIE session. */
	void HandleWorldCleanup(UWorld* World, bool bSessionEnded, bool bCleanupResources);
	FDelegateHandle WorldCleanupHandle;

	/** Total loads in the current batch (for progress denominator). Resets when queue drains. */
	int32 TotalBatchCount = 0;

	/** Completed loads in the current batch. */
	int32 CompletedBatchCount = 0;

	/** Whether MaxConcurrentLoads has been read from project settings yet. */
	bool bSettingsLoaded = false;
};
