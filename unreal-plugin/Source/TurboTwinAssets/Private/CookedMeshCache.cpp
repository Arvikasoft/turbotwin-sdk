// Copyright 2026 Arvikasoft.

#include "CookedMeshCache.h"
#include "CookedManifestMeshData.h"
#include "CookedUsdManifest.h"

#include "AssetRegistry/IAssetRegistry.h"
#include "Engine/AssetManager.h"
#include "Materials/MaterialInterface.h"
#include "UObject/SoftObjectPath.h"

DEFINE_LOG_CATEGORY_STATIC(LogCookedMeshCache, Log, All);

void UCookedMeshCache::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
}

void UCookedMeshCache::Deinitialize()
{
	EvictAll();
	Super::Deinitialize();
}

bool UCookedMeshCache::IsManifestCached(const FString& ManifestObjPath) const
{
	return ManifestCache.Contains(ManifestObjPath);
}

FUSDMeshData UCookedMeshCache::GetCachedManifestData(const FString& ManifestObjPath) const
{
	if (const FUSDMeshData* Data = ManifestCache.Find(ManifestObjPath))
	{
		return *Data;
	}
	return FUSDMeshData{};
}

void UCookedMeshCache::EvictAll()
{
	ManifestCache.Empty();
	ManifestKeepalive.Empty();
	ManifestInFlight.Empty();
	Queue.Empty();
	ActiveCount = 0;
	TotalBatchCount = 0;
	CompletedBatchCount = 0;
}

int32 UCookedMeshCache::EvictUnderRoot(const FString& UfsRoot)
{
	if (UfsRoot.IsEmpty())
	{
		return 0;
	}

	TArray<FString> Doomed;
	for (const TPair<FString, FUSDMeshData>& Entry : ManifestCache)
	{
		if (Entry.Key.StartsWith(UfsRoot, ESearchCase::IgnoreCase))
		{
			Doomed.Add(Entry.Key);
		}
	}
	for (const FString& Path : Doomed)
	{
		ManifestCache.Remove(Path);
		ManifestKeepalive.Remove(Path);
	}
	if (Doomed.Num() > 0)
	{
		UE_LOG(LogCookedMeshCache, Log, TEXT("EvictUnderRoot('%s'): dropped %d cached manifest(s)."),
			*UfsRoot, Doomed.Num());
	}
	return Doomed.Num();
}

// ----- Manifest path -----

void UCookedMeshCache::BeginLoadManifest(const FString& ManifestObjPath, FOnCookedManifestLoaded Callback)
{
	// Cache hit — fire immediately.
	if (FUSDMeshData* Data = ManifestCache.Find(ManifestObjPath))
	{
		Callback.ExecuteIfBound(true, *Data);
		return;
	}

#if WITH_EDITOR
	// Pre-flight (editor only): a manifest cooked by an incompatible engine
	// version is unreadable here, and handing it to the async loader wedges the
	// loading thread — the editor hard-freezes with a LogLinker serialization
	// error as the last log line (observed with 5.6-cooked paks in a 5.8
	// editor). The mount flow scans each pak's extracted root into
	// the AssetRegistry BEFORE consumers are told the mount is ready, and that
	// scan rejects unreadable packages — so "absent from the registry" is the
	// already-computed verdict. Log once and fail the load instead of freezing.
	if (GIsEditor)
	{
		IAssetRegistry* AssetRegistry = IAssetRegistry::Get();
		if (AssetRegistry &&
			!AssetRegistry->GetAssetByObjectPath(FSoftObjectPath(ManifestObjPath), /*bIncludeOnlyOnDiskAssets=*/true).IsValid())
		{
			UE_LOG(LogCookedMeshCache, Error,
				TEXT("BeginLoadManifest: %s is not in the AssetRegistry — the pak's content is unreadable by this editor (typically cooked by a different engine version). Skipping load."),
				*ManifestObjPath);
			Callback.ExecuteIfBound(false, FUSDMeshData{});
			return;
		}
	}
#endif

	// Coalesce — append to existing in-flight slot.
	if (FManifestInFlight* InFlight = ManifestInFlight.Find(ManifestObjPath))
	{
		InFlight->Callbacks.Add(MoveTemp(Callback));
		return;
	}

	FManifestInFlight& Slot = ManifestInFlight.Add(ManifestObjPath);
	Slot.Callbacks.Add(MoveTemp(Callback));

	if (MaxConcurrentLoads > 0 && ActiveCount >= MaxConcurrentLoads)
	{
		Queue.Add(ManifestObjPath);
		return;
	}

	StartManifestLoad(ManifestObjPath);
}

void UCookedMeshCache::StartManifestLoad(const FString& ManifestObjPath)
{
	++ActiveCount;
	if (TotalBatchCount == 0)
	{
		OnLoadQueueStarted.Broadcast(1, ManifestObjPath);
	}
	++TotalBatchCount;

	FStreamableManager& Mgr = UAssetManager::GetStreamableManager();
	TSharedPtr<FStreamableHandle> Handle = Mgr.RequestAsyncLoad(
		FSoftObjectPath(ManifestObjPath),
		FStreamableDelegate::CreateUObject(this, &UCookedMeshCache::OnManifestStreamLoaded, ManifestObjPath),
		FStreamableManager::DefaultAsyncLoadPriority);

	if (FManifestInFlight* InFlight = ManifestInFlight.Find(ManifestObjPath))
	{
		InFlight->ManifestHandle = Handle;
	}

	if (!Handle.IsValid())
	{
		// Couldn't even start — synthesize a failure.
		OnManifestStreamLoaded(ManifestObjPath);
	}
}

void UCookedMeshCache::OnManifestStreamLoaded(FString ManifestObjPath)
{
	FManifestInFlight* InFlight = ManifestInFlight.Find(ManifestObjPath);
	if (!InFlight)
	{
		return;
	}

	UCookedUsdManifest* Manifest = nullptr;
	if (InFlight->ManifestHandle.IsValid())
	{
		Manifest = Cast<UCookedUsdManifest>(InFlight->ManifestHandle->GetLoadedAsset());
	}
	// Payload-only and cloud-only manifests are valid: no meshes, but something
	// else to stream. Only ALL-empty manifests fail.

	if (!Manifest || (Manifest->PrimEntries.Num() == 0 && Manifest->SkeletalPrimEntries.Num() == 0
		&& Manifest->PayloadActorClasses.Num() == 0 && Manifest->PointClouds.Num() == 0))
	{
		FireManifestCallbacks(ManifestObjPath, false, FUSDMeshData{});
		return;
	}

	// Stage 2: async-load every mesh + material the manifest references so
	// TurboTwinCookedManifest::ToMeshData's LoadSynchronous calls become in-memory pointer fetches.
	TArray<FSoftObjectPath> ContentPaths;
	ContentPaths.Reserve((Manifest->PrimEntries.Num() + Manifest->SkeletalPrimEntries.Num()) * 2);
	for (const FCookedUsdPrimEntry& Entry : Manifest->PrimEntries)
	{
		if (!Entry.Mesh.IsNull())
		{
			ContentPaths.Add(Entry.Mesh.ToSoftObjectPath());
		}
		for (const TSoftObjectPtr<UMaterialInterface>& Mat : Entry.Materials)
		{
			if (!Mat.IsNull())
			{
				ContentPaths.Add(Mat.ToSoftObjectPath());
			}
		}
	}
	for (const TSoftClassPtr<AActor>& PayloadClass : Manifest->PayloadActorClasses)
	{
		if (!PayloadClass.IsNull())
		{
			ContentPaths.Add(PayloadClass.ToSoftObjectPath());
		}
	}
	for (const TSoftObjectPtr<UObject>& Cloud : Manifest->PointClouds)
	{
		if (Cloud.IsNull())
		{
			continue;
		}
		if (TurboTwinCookedManifest::CanLoadPath(Cloud.ToSoftObjectPath()))
		{
			ContentPaths.Add(Cloud.ToSoftObjectPath());
		}
		else
		{
			UE_LOG(LogCookedMeshCache, Warning,
				TEXT("%s: skipped cooked point cloud %s: editor sessions only load loose clouds (it draws in packaged builds)."),
				*ManifestObjPath, *Cloud.ToString());
		}
	}

	// Skeletal preload only where cooked skeletal meshes are loadable — in the
	// editor the async preload itself would hit the extract-path bulk-offset
	// failure (see TurboTwinCookedManifest::CanLoadCookedSkeletalMeshes).
	if (TurboTwinCookedManifest::CanLoadCookedSkeletalMeshes())
	{
		for (const FCookedSkeletalPrimEntry& Entry : Manifest->SkeletalPrimEntries)
		{
			if (!Entry.Mesh.IsNull())
			{
				ContentPaths.Add(Entry.Mesh.ToSoftObjectPath());
			}
			for (const TSoftObjectPtr<UMaterialInterface>& Mat : Entry.Materials)
			{
				if (!Mat.IsNull())
				{
					ContentPaths.Add(Mat.ToSoftObjectPath());
				}
			}
		}

		// Animation clips share the skeletal gate (cooked sequences hit the same
		// extract-path failure in editor; ToMeshData still resolves LOOSE ones
		// there synchronously, which is cheap).
		for (const FCookedDofEntry& Clip : Manifest->DofSequences)
		{
			if (!Clip.Sequence.IsNull())
			{
				ContentPaths.Add(Clip.Sequence.ToSoftObjectPath());
			}
		}
	}

	if (ContentPaths.Num() == 0)
	{
		// Nothing to preload. An editor session skips cooked skeletal meshes and clips
		// above, so a skeletal-only pak lands here with work left: ToMeshData resolves
		// the loose copies on the authoring machine (and logs the cooked ones it has
		// to skip). Only a manifest with nothing at all fails here.
		if (Manifest->SkeletalPrimEntries.Num() > 0 || Manifest->DofSequences.Num() > 0)
		{
			OnManifestContentStreamLoaded(ManifestObjPath);
			return;
		}
		UE_LOG(LogCookedMeshCache, Warning, TEXT("%s: the manifest references no loadable content."), *ManifestObjPath);
		FireManifestCallbacks(ManifestObjPath, false, FUSDMeshData{});
		return;
	}

	FStreamableManager& Mgr = UAssetManager::GetStreamableManager();
	TSharedPtr<FStreamableHandle> ContentHandle = Mgr.RequestAsyncLoad(
		ContentPaths,
		FStreamableDelegate::CreateUObject(this, &UCookedMeshCache::OnManifestContentStreamLoaded, ManifestObjPath),
		FStreamableManager::DefaultAsyncLoadPriority);

	InFlight->ContentHandle = ContentHandle;

	if (!ContentHandle.IsValid())
	{
		OnManifestContentStreamLoaded(ManifestObjPath);
	}
}

void UCookedMeshCache::OnManifestContentStreamLoaded(FString ManifestObjPath)
{
	FManifestInFlight* InFlight = ManifestInFlight.Find(ManifestObjPath);
	if (!InFlight)
	{
		return;
	}

	UCookedUsdManifest* Manifest = nullptr;
	if (InFlight->ManifestHandle.IsValid())
	{
		Manifest = Cast<UCookedUsdManifest>(InFlight->ManifestHandle->GetLoadedAsset());
	}
	if (!Manifest)
	{
		FireManifestCallbacks(ManifestObjPath, false, FUSDMeshData{});
		return;
	}

	// Soft pointers should resolve from memory now (assets streamed in stage 2).
	FUSDMeshData MeshData = TurboTwinCookedManifest::ToMeshData(*Manifest);
	if (!MeshData.bIsValid)
	{
		FireManifestCallbacks(ManifestObjPath, false, MeshData);
		return;
	}

	ManifestCache.Add(ManifestObjPath, MeshData);
	if (InFlight->ContentHandle.IsValid())
	{
		ManifestKeepalive.Add(ManifestObjPath, InFlight->ContentHandle);
	}

	FireManifestCallbacks(ManifestObjPath, true, MeshData);
}

void UCookedMeshCache::FireManifestCallbacks(const FString& ManifestObjPath, bool bOk, const FUSDMeshData& MeshData)
{
	FManifestInFlight Slot;
	if (FManifestInFlight* Found = ManifestInFlight.Find(ManifestObjPath))
	{
		Slot = MoveTemp(*Found);
		ManifestInFlight.Remove(ManifestObjPath);
	}

	for (FOnCookedManifestLoaded& Cb : Slot.Callbacks)
	{
		Cb.ExecuteIfBound(bOk, MeshData);
	}

	FinishLoad(ManifestObjPath);
}

// ----- Queue / progress -----

void UCookedMeshCache::FinishLoad(const FString& Path)
{
	--ActiveCount;
	++CompletedBatchCount;
	OnLoadQueueProgress.Broadcast(CompletedBatchCount, TotalBatchCount, Path);

	if (ActiveCount <= 0 && Queue.Num() == 0)
	{
		OnLoadQueueFinished.Broadcast();
		TotalBatchCount = 0;
		CompletedBatchCount = 0;
	}

	ProcessQueue();
}

void UCookedMeshCache::ProcessQueue()
{
	while (Queue.Num() > 0 && (MaxConcurrentLoads <= 0 || ActiveCount < MaxConcurrentLoads))
	{
		const FString Path = Queue[0];
		Queue.RemoveAt(0);
		StartManifestLoad(Path);
	}
}
