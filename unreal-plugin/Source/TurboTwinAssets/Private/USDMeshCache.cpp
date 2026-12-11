// Copyright 2026 Arvikasoft.

#include "USDMeshCache.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Engine/GameViewportClient.h"
#include "Containers/Ticker.h"
#include "Widgets/SWeakWidget.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBackgroundBlur.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Styling/CoreStyle.h"
#include "Brushes/SlateColorBrush.h"
#include "Engine/DeveloperSettings.h"
#include "HAL/IConsoleManager.h"

#if WITH_USD_SUPPORT
#include "USDStageActor.h"
#include "USDAssetCache3.h"
#endif

// Debug console command: clear the mesh cache
static FAutoConsoleCommand CVar_ClearUSDCache(
	TEXT("tt.USD.ClearCache"),
	TEXT("Evict all cached USD meshes so they reload on next use"),
	FConsoleCommandDelegate::CreateLambda([]()
	{
		UUSDMeshCache* Cache = GEngine ? GEngine->GetEngineSubsystem<UUSDMeshCache>() : nullptr;
		if (!Cache)
		{
			UE_LOG(LogTemp, Error, TEXT("[USDMeshCache] Cannot clear cache — subsystem not available"));
			return;
		}
		const int32 Count = Cache->GetCacheCount();
		Cache->EvictAll();
		UE_LOG(LogTemp, Log, TEXT("[USDMeshCache] Cache cleared (%d entries evicted)"), Count);
	})
);

// Debug console command: toggle the loading overlay on/off
static FAutoConsoleCommand CVar_ToggleUSDOverlay(
	TEXT("tt.USD.ToggleOverlay"),
	TEXT("Toggle the USD loading overlay on/off for debugging"),
	FConsoleCommandDelegate::CreateLambda([]()
	{
		UUSDMeshCache* Cache = GEngine ? GEngine->GetEngineSubsystem<UUSDMeshCache>() : nullptr;
		if (!Cache)
		{
			UE_LOG(LogTemp, Error, TEXT("[USDMeshCache] Cannot toggle overlay — subsystem not available"));
			return;
		}

		if (Cache->bDebugOverlayVisible)
		{
			Cache->HideLoadingOverlay();
			Cache->bDebugOverlayVisible = false;
			UE_LOG(LogTemp, Log, TEXT("[USDMeshCache] Debug overlay HIDDEN"));
		}
		else
		{
			Cache->ShowLoadingOverlay(20);
			Cache->UpdateLoadingOverlay(7, 20);
			Cache->bDebugOverlayVisible = true;
			UE_LOG(LogTemp, Log, TEXT("[USDMeshCache] Debug overlay SHOWN (7/20)"));
		}
	})
);

namespace
{
	/**
	 * Collect all StaticMeshComponents from an actor AND all actors attached to it (recursively).
	 * The USD plugin spawns separate actors for prims and attaches them via AttachToActor —
	 * these are NOT UChildActorComponent children, so AActor::GetComponents(bIncludeFromChildActors)
	 * won't find them.
	 */
	void CollectMeshComponentsRecursive(AActor* Actor, TArray<UStaticMeshComponent*>& OutComponents)
	{
		if (!Actor)
		{
			return;
		}

		// Get components on this actor
		TArray<UStaticMeshComponent*> LocalComps;
		Actor->GetComponents<UStaticMeshComponent>(LocalComps);
		OutComponents.Append(LocalComps);

		// Recurse into attached actors
		TArray<AActor*> AttachedActors;
		Actor->GetAttachedActors(AttachedActors);
		for (AActor* Child : AttachedActors)
		{
			CollectMeshComponentsRecursive(Child, OutComponents);
		}
	}
}

void UUSDMeshCache::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	WorldCleanupHandle = FWorldDelegates::OnWorldCleanup.AddUObject(
		this, &UUSDMeshCache::HandleWorldCleanup);

	UE_LOG(LogTemp, Log, TEXT("[USDMeshCache] Subsystem initialized"));
}

void UUSDMeshCache::Deinitialize()
{
	FWorldDelegates::OnWorldCleanup.Remove(WorldCleanupHandle);
	HideLoadingOverlay();
	EvictAll();
	Super::Deinitialize();
}

void UUSDMeshCache::HandleWorldCleanup(UWorld* World, bool bSessionEnded, bool bCleanupResources)
{
	if (!World)
	{
		return;
	}

	const EWorldType::Type WorldType = World->WorldType;
	if (WorldType == EWorldType::PIE || WorldType == EWorldType::Game)
	{
		// Also evict when only in-flight/queued state exists (PIE ended mid-load):
		// stranded pending callbacks would otherwise keep their rooted async
		// actions alive for the rest of the editor session.
		if (Cache.Num() > 0 || InFlightActors.Num() > 0 || LoadQueue.Num() > 0
			|| ActiveLoads.Num() > 0 || PendingCallbacks.Num() > 0)
		{
			UE_LOG(LogTemp, Log, TEXT("[USDMeshCache] PIE/Game world cleanup: evicting %d cached entries, %d in flight, %d queued"),
				Cache.Num(), ActiveLoads.Num(), LoadQueue.Num());
			EvictAll();
		}
	}
}

bool UUSDMeshCache::IsCached(const FString& ResolvedFilePath) const
{
	return Cache.Contains(ResolvedFilePath);
}

FUSDMeshData UUSDMeshCache::GetCachedMeshData(const FString& ResolvedFilePath) const
{
	if (const FUSDMeshData* Found = Cache.Find(ResolvedFilePath))
	{
		return *Found;
	}
	return FUSDMeshData();
}

bool UUSDMeshCache::IsLoading(const FString& ResolvedFilePath) const
{
	return InFlightActors.Contains(ResolvedFilePath);
}

void UUSDMeshCache::EvictCache(const FString& ResolvedFilePath)
{
	Cache.Remove(ResolvedFilePath);

	if (AActor* Actor = SourceActors.FindRef(ResolvedFilePath))
	{
		if (IsValid(Actor))
		{
			Actor->Destroy();
		}
	}
	SourceActors.Remove(ResolvedFilePath);

	UE_LOG(LogTemp, Log, TEXT("[USDMeshCache] Evicted cache for: %s"), *ResolvedFilePath);
}

void UUSDMeshCache::EvictAll()
{
	for (auto& Pair : SourceActors)
	{
		if (IsValid(Pair.Value))
		{
			Pair.Value->Destroy();
		}
	}
	SourceActors.Empty();
	Cache.Empty();
	InFlightActors.Empty();
	InFlightContexts.Empty();
	LoadQueue.Empty();
	ActiveLoads.Empty();
	RetryCount.Empty();

	// Detach the waiters before firing them: a callback may re-enter BeginLoad
	// and must observe a clean cache, including reset batch counters.
	TMap<FString, TArray<FOnMeshCacheLoadComplete>> AbortedCallbacks = MoveTemp(PendingCallbacks);
	PendingCallbacks.Empty();

	// If a batch was in progress, hide overlay and broadcast finished
	if (TotalBatchCount > 0)
	{
		TotalBatchCount = 0;
		CompletedBatchCount = 0;
		HideLoadingOverlay();
		OnLoadQueueFinished.Broadcast();
	}

	// Fail out the aborted waiters. Without this, async actions waiting on an
	// evicted load never complete and stay rooted (pinning their world context)
	// for the rest of the editor session.
	for (const auto& PathCallbacks : AbortedCallbacks)
	{
		FUSDMeshData EmptyData;
		EmptyData.SourceFilePath = PathCallbacks.Key;
		for (const FOnMeshCacheLoadComplete& Cb : PathCallbacks.Value)
		{
			Cb.ExecuteIfBound(false, EmptyData);
		}
	}

	UE_LOG(LogTemp, Log, TEXT("[USDMeshCache] Evicted all cache entries"));
}

int32 UUSDMeshCache::GetMaxConcurrentLoads()
{
	if (!bSettingsLoaded)
	{
		bSettingsLoaded = true;

		// Read MaxConcurrentUSDLoads from UTurboTwinSettings via reflection
		// to avoid a module dependency on TurboTwin.
		UDeveloperSettings* TurboTwinSettings = nullptr;
		for (TObjectIterator<UDeveloperSettings> It; It; ++It)
		{
			if (It->GetClass()->GetFName() == FName(TEXT("TurboTwinSettings")))
			{
				TurboTwinSettings = *It;
				break;
			}
		}

		if (!TurboTwinSettings)
		{
			// Try loading via GetMutableDefault — settings CDO may not have been iterated yet
			UClass* SettingsClass = FindObject<UClass>(nullptr, TEXT("/Script/TurboTwin.TurboTwinSettings"));
			if (SettingsClass)
			{
				TurboTwinSettings = Cast<UDeveloperSettings>(SettingsClass->GetDefaultObject());
			}
		}

		if (TurboTwinSettings)
		{
			if (const FIntProperty* Prop = CastField<FIntProperty>(
				TurboTwinSettings->GetClass()->FindPropertyByName(TEXT("MaxConcurrentUSDLoads"))))
			{
				MaxConcurrentLoads = Prop->GetPropertyValue_InContainer(TurboTwinSettings);
				UE_LOG(LogTemp, Log, TEXT("[USDMeshCache] MaxConcurrentLoads set to %d from project settings"), MaxConcurrentLoads);
			}
		}
		else
		{
			UE_LOG(LogTemp, Warning, TEXT("[USDMeshCache] TurboTwinSettings not found — using default MaxConcurrentLoads=%d"), MaxConcurrentLoads);
		}
	}

	return MaxConcurrentLoads;
}

bool UUSDMeshCache::BeginLoad(UObject* WorldContext, const FString& ResolvedPath, const FTurboTwinUSDSettings& Settings)
{
#if WITH_USD_SUPPORT
	// Already cached — nothing to do
	if (IsCached(ResolvedPath))
	{
		return true;
	}

	// Already in-flight or queued — just wait for the existing load
	if (IsLoading(ResolvedPath))
	{
		return true;
	}

	// Check for duplicate in queue
	for (const FPendingLoadRequest& Req : LoadQueue)
	{
		if (Req.ResolvedPath == ResolvedPath)
		{
			return true;
		}
	}

	if (!WorldContext)
	{
		UE_LOG(LogTemp, Error, TEXT("[USDMeshCache] BeginLoad: WorldContext is null"));
		return false;
	}

	if (!FPaths::FileExists(ResolvedPath))
	{
		UE_LOG(LogTemp, Error, TEXT("[USDMeshCache] BeginLoad: File not found: %s"), *ResolvedPath);
		return false;
	}

	// Track batch totals
	const bool bWasIdle = (TotalBatchCount == 0) || (CompletedBatchCount == TotalBatchCount);
	if (bWasIdle)
	{
		TotalBatchCount = 1;
		CompletedBatchCount = 0;
	}
	else
	{
		TotalBatchCount++;
	}

	const int32 MaxLoads = GetMaxConcurrentLoads();

	// If unlimited (0), execute immediately with no queueing or overlay
	if (MaxLoads <= 0)
	{
		return ExecuteLoad(WorldContext, ResolvedPath, Settings);
	}

	// Throttled mode: always queue the request so ProcessQueue handles it.
	// This ensures the first load in a batch is deferred to the next tick,
	// giving Slate a frame to render the loading overlay before SetRootLayer() blocks.
	FPendingLoadRequest Request;
	Request.WorldContext = WorldContext;
	Request.ResolvedPath = ResolvedPath;
	Request.Settings = Settings;
	LoadQueue.Add(MoveTemp(Request));

	UE_LOG(LogTemp, Log, TEXT("[USDMeshCache] Queued load (%d active, %d queued): %s"),
		ActiveLoads.Num(), LoadQueue.Num(), *ResolvedPath);

	if (bWasIdle)
	{
		// First load in a new batch — show overlay, broadcast started, then defer ProcessQueue
		// so Slate can render the overlay before the first SetRootLayer() blocks.
		ShowLoadingOverlay(TotalBatchCount);
		OnLoadQueueStarted.Broadcast(TotalBatchCount, ResolvedPath);

		TWeakObjectPtr<UUSDMeshCache> WeakThis(this);
		FTSTicker::GetCoreTicker().AddTicker(
			FTickerDelegate::CreateLambda([WeakThis](float) -> bool
			{
				if (UUSDMeshCache* Self = WeakThis.Get())
				{
					Self->ProcessQueue();
				}
				return false; // one-shot
			}),
			0.033f // small delay to ensure overlay renders before first load blocks
		);
	}

	return true;
#else
	UE_LOG(LogTemp, Warning, TEXT("[USDMeshCache] BeginLoad: USD plugin is not available"));
	return false;
#endif
}

bool UUSDMeshCache::ExecuteLoad(UObject* WorldContext, const FString& ResolvedPath, const FTurboTwinUSDSettings& Settings)
{
#if WITH_USD_SUPPORT
	UWorld* World = GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::LogAndReturnNull);
	if (!World)
	{
		UE_LOG(LogTemp, Error, TEXT("[USDMeshCache] ExecuteLoad: Could not get world from context"));
		return false;
	}

	UE_LOG(LogTemp, Log, TEXT("[USDMeshCache] Beginning load for: %s"), *ResolvedPath);

	// Spawn a hidden AUsdStageActor
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	AUsdStageActor* StageActor = World->SpawnActor<AUsdStageActor>(
		AUsdStageActor::StaticClass(),
		FTransform::Identity,
		SpawnParams);

	if (!StageActor)
	{
		UE_LOG(LogTemp, Error, TEXT("[USDMeshCache] ExecuteLoad: Failed to spawn hidden UsdStageActor"));
		return false;
	}

	// Hide it and disable ticking
	StageActor->SetActorHiddenInGame(true);
	StageActor->SetActorTickEnabled(false);
#if WITH_EDITOR
	StageActor->SetIsTemporarilyHiddenInEditor(true);
#endif

	if (USceneComponent* Root = StageActor->GetRootComponent())
	{
		Root->SetMobility(EComponentMobility::Movable);
	}

	// Assign an asset cache before loading to suppress "Must have an Asset Cache" toast
	UUsdAssetCache3* AssetCache = NewObject<UUsdAssetCache3>(StageActor);
	StageActor->SetUsdAssetCache(AssetCache);

	// Configure USD settings
	StageActor->SetKindsToCollapse(Settings.KindsToCollapse);
	StageActor->SetUsePrimKindsForCollapsing(Settings.bUsePrimKindsForCollapsing);

	// Track in-flight, active, and store context for potential retries
	InFlightActors.Add(ResolvedPath, StageActor);
	ActiveLoads.Add(ResolvedPath);
	FInFlightContext Ctx;
	Ctx.WorldContext = WorldContext;
	Ctx.Settings = Settings;
	InFlightContexts.Add(ResolvedPath, MoveTemp(Ctx));

	// Bind OnStageLoaded BEFORE SetRootLayer (in case it completes synchronously).
	// OnStageLoaded is DECLARE_EVENT (zero-param non-dynamic), so capture the path via lambda.
	FString CapturedPath = ResolvedPath;
	TWeakObjectPtr<UUSDMeshCache> WeakThis(this);
	StageActor->OnStageLoaded.AddLambda([WeakThis, CapturedPath]()
	{
		if (UUSDMeshCache* Self = WeakThis.Get())
		{
			Self->OnStageLoaded(CapturedPath);
		}
	});

	// Trigger the load. SetRootLayer opens and loads the stage synchronously and broadcasts
	// OnStageLoaded before it returns; every path that does not load (a file that cannot be
	// opened, a missing asset cache) returns without it. Then nothing would ever finish this
	// load and, throttled, every later one would wait behind it, so fail it here instead.
	// The probe watches the event rather than calling UE::FUsdStage: a game target links the
	// engine's prebuilt USD modules, whose FUsdStage may be the no-SDK variant, and a call
	// from here would not link (LNK2019 on FUsdStageBase::operator bool).
	const TSharedRef<bool> bLoadedNow = MakeShared<bool>(false);
	const FDelegateHandle LoadProbe = StageActor->OnStageLoaded.AddLambda([bLoadedNow]() { *bLoadedNow = true; });
	StageActor->SetRootLayer(ResolvedPath);
	StageActor->OnStageLoaded.Remove(LoadProbe);
	if (!*bLoadedNow)
	{
		UE_LOG(LogTemp, Error, TEXT("[USDMeshCache] ExecuteLoad: could not open the USD stage: %s"), *ResolvedPath);
		InFlightActors.Remove(ResolvedPath);
		InFlightContexts.Remove(ResolvedPath);
		ActiveLoads.Remove(ResolvedPath);
		StageActor->Destroy();
		return false;
	}

	return true;
#else
	return false;
#endif
}

void UUSDMeshCache::ProcessQueue()
{
#if WITH_USD_SUPPORT
	const int32 MaxLoads = GetMaxConcurrentLoads();

	while (LoadQueue.Num() > 0 && (MaxLoads <= 0 || ActiveLoads.Num() < MaxLoads))
	{
		FPendingLoadRequest Request = LoadQueue[0];
		LoadQueue.RemoveAt(0);

		// Validate world context is still alive
		UObject* WC = Request.WorldContext.Get();
		if (!WC)
		{
			UE_LOG(LogTemp, Warning, TEXT("[USDMeshCache] Skipping queued load, WorldContext expired: %s"), *Request.ResolvedPath);
			FireFailureCallbacks(Request.ResolvedPath);
			OnSingleLoadFinished(Request.ResolvedPath);
			continue;
		}

		// Skip if it got cached while waiting in the queue
		if (IsCached(Request.ResolvedPath))
		{
			OnSingleLoadFinished(Request.ResolvedPath);
			continue;
		}

		if (!ExecuteLoad(WC, Request.ResolvedPath, Request.Settings))
		{
			UE_LOG(LogTemp, Error, TEXT("[USDMeshCache] ExecuteLoad failed for queued request: %s"), *Request.ResolvedPath);
			FireFailureCallbacks(Request.ResolvedPath);
			OnSingleLoadFinished(Request.ResolvedPath);
		}
	}
#endif
}

void UUSDMeshCache::OnSingleLoadFinished(const FString& ResolvedPath)
{
	ActiveLoads.Remove(ResolvedPath);
	CompletedBatchCount++;

	// Determine the next file name for progress display
	FString NextFile;
	if (LoadQueue.Num() > 0)
	{
		NextFile = FPaths::GetCleanFilename(LoadQueue[0].ResolvedPath);
	}

	UE_LOG(LogTemp, Log, TEXT("[USDMeshCache] Load finished (%d/%d): %s"),
		CompletedBatchCount, TotalBatchCount, *ResolvedPath);

	UpdateLoadingOverlay(CompletedBatchCount, TotalBatchCount);
	OnLoadQueueProgress.Broadcast(CompletedBatchCount, TotalBatchCount, NextFile);

	// Check if all done
	if (LoadQueue.Num() == 0 && ActiveLoads.Num() == 0)
	{
		UE_LOG(LogTemp, Log, TEXT("[USDMeshCache] All %d loads complete"), TotalBatchCount);
		TotalBatchCount = 0;
		CompletedBatchCount = 0;
		HideLoadingOverlay();
		OnLoadQueueFinished.Broadcast();
		return;
	}

	// Defer ProcessQueue to the NEXT frame so Slate can render between loads.
	// A delay of 0.0 fires within the same FTSTicker::Tick() loop, so we use
	// a small delay to guarantee it fires on a subsequent frame.
	TWeakObjectPtr<UUSDMeshCache> WeakThis(this);
	FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateLambda([WeakThis](float) -> bool
		{
			if (UUSDMeshCache* Self = WeakThis.Get())
			{
				Self->ProcessQueue();
			}
			return false; // one-shot
		}),
		0.033f // ~2 frames at 30fps — ensures at least one render frame between loads
	);
}

void UUSDMeshCache::RegisterLoadCallback(const FString& ResolvedPath, const FOnMeshCacheLoadComplete& Callback)
{
	// If already cached, fire immediately on next tick
	if (IsCached(ResolvedPath))
	{
		const FUSDMeshData& Data = Cache[ResolvedPath];
		// Defer to next tick to keep calling code's flow consistent
		FTSTicker::GetCoreTicker().AddTicker(
			FTickerDelegate::CreateLambda([Callback, Data](float) -> bool
			{
				Callback.ExecuteIfBound(Data.bIsValid, Data);
				return false; // one-shot
			})
		);
		return;
	}

	PendingCallbacks.FindOrAdd(ResolvedPath).Add(Callback);
}

void UUSDMeshCache::OnStageLoaded(const FString& ResolvedPath)
{
#if WITH_USD_SUPPORT
	UE_LOG(LogTemp, Log, TEXT("[USDMeshCache] Stage loaded for: %s — deferring mesh extraction to allow component generation"),
		*ResolvedPath);

	// Don't remove from InFlightActors yet — DeferredExtract will do that.
	// Start polling for mesh components. The USD plugin generates StaticMeshComponents
	// on child actors over subsequent frames after OnStageLoaded fires.
	FString CapturedPath = ResolvedPath;
	TWeakObjectPtr<UUSDMeshCache> WeakThis(this);
	double StartTime = FPlatformTime::Seconds(); // Capture real start time

	FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateLambda([WeakThis, CapturedPath, StartTime](float) mutable -> bool
		{
			UUSDMeshCache* Self = WeakThis.Get();
			if (!Self)
			{
				return false; // stop ticking
			}

			TWeakObjectPtr<AActor>* WeakActorPtr = Self->InFlightActors.Find(CapturedPath);
			if (!WeakActorPtr)
			{
				// Already processed or evicted
				return false;
			}

			AActor* StageActor = WeakActorPtr->Get();
			if (!StageActor)
			{
				UE_LOG(LogTemp, Error, TEXT("[USDMeshCache] Stage actor destroyed while waiting for components: %s"), *CapturedPath);
				Self->InFlightActors.Remove(CapturedPath);
				Self->RetryCount.Remove(CapturedPath);
				Self->InFlightContexts.Remove(CapturedPath);
				Self->FireFailureCallbacks(CapturedPath);
				return false;
			}

			// Check if mesh components are available on the stage actor or its attached actor hierarchy
			TArray<UStaticMeshComponent*> MeshComponents;
			CollectMeshComponentsRecursive(StageActor, MeshComponents);

			// Filter to only components with valid meshes
			int32 ValidMeshCount = 0;
			for (const UStaticMeshComponent* Comp : MeshComponents)
			{
				if (Comp->GetStaticMesh())
				{
					ValidMeshCount++;
				}
			}

			if (ValidMeshCount > 0)
			{
				UE_LOG(LogTemp, Log, TEXT("[USDMeshCache] Found %d mesh components after %.3fs for: %s"),
					ValidMeshCount, (FPlatformTime::Seconds() - StartTime), *CapturedPath);
				Self->RetryCount.Remove(CapturedPath);
				Self->InFlightContexts.Remove(CapturedPath);
				Self->FinalizeExtraction(CapturedPath);
				return false; // stop ticking
			}

			if ((FPlatformTime::Seconds() - StartTime) >= MeshPollTimeoutSeconds)
			{
				const int32 Attempt = Self->RetryCount.FindRef(CapturedPath);
				if (Attempt < MaxRetries)
				{
					UE_LOG(LogTemp, Warning, TEXT("[USDMeshCache] No mesh components after %.0fs, retrying (%d/%d): %s"),
						MeshPollTimeoutSeconds, Attempt + 1, MaxRetries, *CapturedPath);
					Self->RetryLoad(CapturedPath);
				}
				else
				{
					UE_LOG(LogTemp, Error, TEXT("[USDMeshCache] No mesh components after %d retries for: %s. "
						"The USD file may contain no geometry, or the USD plugin failed to generate meshes."),
						MaxRetries, *CapturedPath);
					Self->AddFailedFileToOverlay(FPaths::GetCleanFilename(CapturedPath));
					Self->RetryCount.Remove(CapturedPath);
					Self->InFlightContexts.Remove(CapturedPath);
					Self->FinalizeExtraction(CapturedPath); // finalize with empty data after all retries exhausted
				}
				return false; // stop ticking
			}

			return true; // keep ticking
		})
	);
#endif
}

bool UUSDMeshCache::RetryLoad(const FString& ResolvedPath)
{
#if WITH_USD_SUPPORT
	// Increment retry counter
	int32& Count = RetryCount.FindOrAdd(ResolvedPath, 0);
	Count++;

	// Destroy the failed stage actor
	TWeakObjectPtr<AActor> WeakActor;
	InFlightActors.RemoveAndCopyValue(ResolvedPath, WeakActor);
	if (AActor* Actor = WeakActor.Get())
	{
		Actor->Destroy();
	}
	ActiveLoads.Remove(ResolvedPath);

	// Retrieve stored context for the retry
	FInFlightContext* Ctx = InFlightContexts.Find(ResolvedPath);
	if (!Ctx)
	{
		UE_LOG(LogTemp, Error, TEXT("[USDMeshCache] Cannot retry — no stored context for: %s"), *ResolvedPath);
		RetryCount.Remove(ResolvedPath);
		FireFailureCallbacks(ResolvedPath);
		return false;
	}

	UObject* WC = Ctx->WorldContext.Get();
	if (!WC)
	{
		UE_LOG(LogTemp, Error, TEXT("[USDMeshCache] Cannot retry — WorldContext expired for: %s"), *ResolvedPath);
		RetryCount.Remove(ResolvedPath);
		InFlightContexts.Remove(ResolvedPath);
		FireFailureCallbacks(ResolvedPath);
		return false;
	}

	// Defer the retry to the next frame so the destroyed stage actor is fully cleaned up
	// before we spawn a new one. This prevents two stage actors for the same file
	// coexisting and competing for USD plugin resources.
	FTurboTwinUSDSettings RetrySettings = Ctx->Settings;
	TWeakObjectPtr<UObject> RetryWC = Ctx->WorldContext;
	FString RetryPath = ResolvedPath;
	TWeakObjectPtr<UUSDMeshCache> WeakThis(this);

	FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateLambda([WeakThis, RetryWC, RetryPath, RetrySettings](float) -> bool
		{
			UUSDMeshCache* Self = WeakThis.Get();
			if (!Self)
			{
				return false;
			}

			UObject* WC = RetryWC.Get();
			if (!WC)
			{
				UE_LOG(LogTemp, Error, TEXT("[USDMeshCache] Retry aborted — WorldContext expired for: %s"), *RetryPath);
				Self->RetryCount.Remove(RetryPath);
				Self->InFlightContexts.Remove(RetryPath);
				Self->FireFailureCallbacks(RetryPath);
				return false;
			}

			if (!Self->ExecuteLoad(WC, RetryPath, RetrySettings))
			{
				UE_LOG(LogTemp, Error, TEXT("[USDMeshCache] Retry ExecuteLoad failed for: %s"), *RetryPath);
				Self->RetryCount.Remove(RetryPath);
				Self->InFlightContexts.Remove(RetryPath);
				Self->FireFailureCallbacks(RetryPath);
			}

			return false; // one-shot
		}),
		0.1f // 100ms delay — gives engine time to fully clean up the destroyed actor
	);

	return true;
#else
	return false;
#endif
}

void UUSDMeshCache::FinalizeExtraction(const FString& ResolvedPath)
{
#if WITH_USD_SUPPORT
	TWeakObjectPtr<AActor> WeakActor;
	InFlightActors.RemoveAndCopyValue(ResolvedPath, WeakActor);

	AActor* StageActor = WeakActor.Get();
	if (!StageActor)
	{
		UE_LOG(LogTemp, Error, TEXT("[USDMeshCache] Stage actor was destroyed before extraction: %s"), *ResolvedPath);
		FireFailureCallbacks(ResolvedPath);
		return;
	}

	// Extract mesh data from the stage actor
	FUSDMeshData MeshData = ExtractMeshData(StageActor, ResolvedPath);

	// Store in cache
	Cache.Add(ResolvedPath, MeshData);
	SourceActors.Add(ResolvedPath, StageActor);

	UE_LOG(LogTemp, Log, TEXT("[USDMeshCache] Cached %d mesh entries for: %s"),
		MeshData.MeshEntries.Num(), *ResolvedPath);

	// Fire all pending callbacks
	if (TArray<FOnMeshCacheLoadComplete>* Callbacks = PendingCallbacks.Find(ResolvedPath))
	{
		for (const FOnMeshCacheLoadComplete& Cb : *Callbacks)
		{
			Cb.ExecuteIfBound(MeshData.bIsValid, MeshData);
		}
		PendingCallbacks.Remove(ResolvedPath);
	}

	// Advance the load queue
	OnSingleLoadFinished(ResolvedPath);
#endif
}

void UUSDMeshCache::FireFailureCallbacks(const FString& ResolvedPath)
{
	if (TArray<FOnMeshCacheLoadComplete>* Callbacks = PendingCallbacks.Find(ResolvedPath))
	{
		FUSDMeshData EmptyData;
		EmptyData.SourceFilePath = ResolvedPath;
		for (const FOnMeshCacheLoadComplete& Cb : *Callbacks)
		{
			Cb.ExecuteIfBound(false, EmptyData);
		}
		PendingCallbacks.Remove(ResolvedPath);
	}

	// Advance the load queue (only if this path was actively loading, not just a callback failure)
	if (ActiveLoads.Contains(ResolvedPath))
	{
		OnSingleLoadFinished(ResolvedPath);
	}
}

FUSDMeshData UUSDMeshCache::ExtractMeshData(AActor* StageActor, const FString& ResolvedPath)
{
	FUSDMeshData MeshData;
	MeshData.SourceFilePath = ResolvedPath;

#if WITH_USD_SUPPORT
	AUsdStageActor* UsdActor = Cast<AUsdStageActor>(StageActor);
	if (!UsdActor)
	{
		UE_LOG(LogTemp, Error, TEXT("[USDMeshCache] ExtractMeshData: Actor is not a UsdStageActor"));
		return MeshData;
	}

	const FTransform StageWorldTransform = UsdActor->GetActorTransform();

	// Walk all StaticMeshComponents on the stage actor and its attached actor hierarchy.
	// The USD plugin spawns separate actors for prims and attaches them — they are NOT
	// UChildActorComponent children, so we must walk the attachment tree manually.
	TArray<UStaticMeshComponent*> MeshComponents;
	CollectMeshComponentsRecursive(UsdActor, MeshComponents);

	for (UStaticMeshComponent* MeshComp : MeshComponents)
	{
		UStaticMesh* Mesh = MeshComp->GetStaticMesh();
		if (!Mesh)
		{
			continue;
		}

		FUSDMeshEntry Entry;
		Entry.StaticMesh = Mesh;

		// Compute transform relative to the stage root
		Entry.RelativeTransform = MeshComp->GetComponentTransform().GetRelativeTransform(StageWorldTransform);

		// Get prim path from the stage actor
		Entry.PrimPath = UsdActor->GetSourcePrimPath(MeshComp);
		if (Entry.PrimPath.IsEmpty())
		{
			// Fall back to component name
			Entry.PrimPath = MeshComp->GetName();
		}

		// Capture original materials
		for (int32 i = 0; i < MeshComp->GetNumMaterials(); ++i)
		{
			Entry.Materials.Add(MeshComp->GetMaterial(i));
		}

		MeshData.MeshEntries.Add(MoveTemp(Entry));
	}

	MeshData.bIsValid = MeshData.MeshEntries.Num() > 0;

	// Hide the source actor and all child actors spawned by the USD plugin
	UsdActor->SetActorHiddenInGame(true);
	UsdActor->SetActorEnableCollision(false);
	for (UStaticMeshComponent* MeshComp : MeshComponents)
	{
		MeshComp->SetVisibility(false);
		MeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}

	TArray<AActor*> AttachedActors;
	UsdActor->GetAttachedActors(AttachedActors);
	for (AActor* Child : AttachedActors)
	{
		Child->SetActorHiddenInGame(true);
		Child->SetActorEnableCollision(false);
	}
#endif

	return MeshData;
}

// --- Loading overlay ---

void UUSDMeshCache::ShowLoadingOverlay(int32 Total)
{
	if (OverlaySlot.IsValid())
	{
		return; // Already showing
	}

	if (!GEngine || !GEngine->GameViewport)
	{
		UE_LOG(LogTemp, Warning, TEXT("[USDMeshCache] Cannot show loading overlay — no GameViewport"));
		return;
	}

	// Custom progress bar style: the engine's default `ProgressBar` style ships with a
	// pre-tinted fill brush (greenish), so `.FillColorAndOpacity(Orange)` just *modulates*
	// that tint and yields a muddy color. Provide an explicit style with plain white
	// background/fill/marquee brushes so our tint color is what actually renders.
	// Note: FSlateColorBrush has ImageSize(0,0), so the parent SBox must set an explicit
	// HeightOverride — otherwise SProgressBar collapses to zero height.
	static const FSlateColorBrush OverlayBackgroundBrush(FLinearColor(0.05f, 0.05f, 0.05f, 0.9f));
	static const FSlateColorBrush OverlayFillBrush(FLinearColor::White);
	static const FProgressBarStyle OverlayProgressStyle = FProgressBarStyle()
		.SetBackgroundImage(OverlayBackgroundBrush)
		.SetFillImage(OverlayFillBrush)
		.SetMarqueeImage(OverlayFillBrush);

	// Build the overlay widget inline (no dependency on TurboTwin Slate widgets).
	// Anchored to the middle-bottom of the screen, no blurred backdrop, does not block input.
	TSharedRef<SWidget> Overlay =
		SNew(SBox)
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Bottom)
		.Padding(FMargin(0.0f, 0.0f, 0.0f, 48.0f))
		.Visibility(EVisibility::SelfHitTestInvisible)
		[
			SNew(SBox)
			.WidthOverride(400.0f)
			[
				SNew(SVerticalBox)

				+ SVerticalBox::Slot()
				.AutoHeight()
				.HAlign(HAlign_Center)
				.Padding(0, 0, 0, 12)
				[
					SAssignNew(OverlayProgressText, STextBlock)
					.Text(FText::FromString(FString::Printf(TEXT("Loading models 0 / %d"), Total)))
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 16))
					.ColorAndOpacity(FSlateColor(FLinearColor::White))
				]

				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					// Thin black border frames the bar so the bright orange doesn't feel
					// like it's floating on top of the scene.
					SNew(SBorder)
					.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
					.BorderBackgroundColor(FLinearColor(0.0f, 0.0f, 0.0f, 1.0f))
					.Padding(FMargin(2.0f))
					[
						// Explicit height: custom style uses FSlateColorBrush(ImageSize=0,0),
						// which would collapse the bar to zero height without an override.
						SNew(SBox)
						.HeightOverride(12.0f)
						[
							SAssignNew(OverlayProgressBar, SProgressBar)
							.Style(&OverlayProgressStyle)
							.Percent(0.0f)
							.FillColorAndOpacity(FLinearColor(1.0f, 0.5f, 0.05f, 1.0f))
							.BorderPadding(FVector2D::ZeroVector)
						]
					]
				]

				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0, 12, 0, 0)
				[
					SAssignNew(OverlayFailedList, SVerticalBox)
				]
			]
		];

	OverlayWidget = Overlay;
	OverlaySlot = SNew(SWeakWidget).PossiblyNullContent(OverlayWidget);
	GEngine->GameViewport->AddViewportWidgetContent(OverlaySlot.ToSharedRef(), 200);

	UE_LOG(LogTemp, Log, TEXT("[USDMeshCache] Loading overlay shown (%d models)"), Total);
}

void UUSDMeshCache::UpdateLoadingOverlay(int32 Completed, int32 Total)
{
	if (OverlayProgressText.IsValid())
	{
		OverlayProgressText->SetText(FText::FromString(
			FString::Printf(TEXT("Loading models %d / %d"), Completed, Total)));
	}

	if (OverlayProgressBar.IsValid() && Total > 0)
	{
		OverlayProgressBar->SetPercent(static_cast<float>(Completed) / static_cast<float>(Total));
	}
}

void UUSDMeshCache::HideLoadingOverlay()
{
	if (!OverlaySlot.IsValid())
	{
		return;
	}

	if (GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(OverlaySlot.ToSharedRef());
	}

	OverlayWidget.Reset();
	OverlaySlot.Reset();
	OverlayProgressText.Reset();
	OverlayProgressBar.Reset();
	OverlayFailedList.Reset();

	UE_LOG(LogTemp, Log, TEXT("[USDMeshCache] Loading overlay hidden"));
}

void UUSDMeshCache::AddFailedFileToOverlay(const FString& FileName)
{
	if (!OverlayFailedList.IsValid())
	{
		return;
	}

	OverlayFailedList->AddSlot()
		.AutoHeight()
		.HAlign(HAlign_Center)
		.Padding(0, 2, 0, 0)
		[
			SNew(STextBlock)
			.Text(FText::FromString(FString::Printf(TEXT("Failed: %s"), *FileName)))
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", 11))
			.ColorAndOpacity(FSlateColor(FLinearColor(1.0f, 0.3f, 0.3f, 1.0f)))
		];
}
