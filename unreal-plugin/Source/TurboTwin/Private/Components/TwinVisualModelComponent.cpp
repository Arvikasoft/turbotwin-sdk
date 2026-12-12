// Copyright 2026 Arvikasoft.

#include "Components/TwinVisualModelComponent.h"
#include "TwinActor.h"
#include "Components/TwinDofDriver.h"
#include "Helpers/STDBHelperUtilities.h"
#include "ProjectSettings/TurboTwinSettings.h"
#include "HAL/FileManager.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "TimerManager.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "UI/Helpers/ModelColor.h"
#include "UObject/Package.h"
#include "UObject/SoftObjectPath.h"
#include "Misc/PackageName.h"
#include "CollisionQueryParams.h"
#include "ModuleBindings/Tables/TTcModelAssetBindingTable.g.h"
#include "ModuleBindings/Tables/TTcTwinAssetBindingTable.g.h"
#include "ModuleBindings/Tables/TTcDigitalTwinTable.g.h"
#include "ModuleBindings/Tables/TTcModelUeClassTable.g.h"
#include "ModuleBindings/Tables/TTcTwinUeClassTable.g.h"
#include "ModuleBindings/Types/TTcModelUeClassType.g.h"
#include "ModuleBindings/Types/TTcTwinUeClassType.g.h"

#include "CookedMeshCache.h"
#include "CookedUsdManifest.h"
#include "System/AssetMountSubsystem.h"
#include "System/TurboTwinPointCloud.h"
#include "System/TurboTwinTileset.h"
#include "System/TurboTwinGltf.h"
#include "System/TurboTwinVisualLoadQueueSubsystem.h"
#include "Components/DownloadBoundsBoxComponent.h"
#include "TurboTwinPakRuntime.h"
#include "Payload/TwinPayloadActor.h"
#include "TwinAssetActor.h"
#include "Engine/Engine.h"

#if WITH_USD_SUPPORT
#include "USDStageFunctionLibrary.h"
#include "USDMeshCache.h"
#include "TwinAssetActor.h"
#endif

UTwinVisualModelComponent::UTwinVisualModelComponent()
{
	// No tick: the download bounds box (UDownloadBoundsBoxComponent) ticks itself.
	PrimaryComponentTick.bCanEverTick = false;
}

void UTwinVisualModelComponent::OnRegister()
{
	Super::OnRegister();

	// Bind the owning twin's marker re-anchor here rather than at the call site
	// that kicks off loading. The component can be created and loaded by different
	// paths (ATwinActor::LoadVisualModel, or a consumer subsystem such as a
	// manifest loader); binding on registration is the one hook common to all of
	// them, so the marker re-anchors no matter who loads the model.
	if (ATwinActor* Twin = Cast<ATwinActor>(GetOwner()))
	{
		Twin->BindVisualModelComponent(this);
	}
}

void UTwinVisualModelComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ReloadTimerHandle);
	}

	if (RenditionCorrectionChangedHandle.IsValid() || AssetVersionChangedHandle.IsValid())
	{
		if (UTurboTwinAssetMountSubsystem* MountSubsystem = GetMountSubsystem())
		{
			MountSubsystem->OnRenditionCorrectionChanged.Remove(RenditionCorrectionChangedHandle);
			MountSubsystem->OnAssetVersionChanged.Remove(AssetVersionChangedHandle);
		}
		RenditionCorrectionChangedHandle.Reset();
		AssetVersionChangedHandle.Reset();
	}

	TeardownVisual();

	ResolvedAssetModuleAssetId = -1;
	ResolvedAssetModuleFormat.Reset();

	Super::EndPlay(EndPlayReason);
}

void UTwinVisualModelComponent::TeardownVisual()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ResolveGateTimerHandle);

		// Leave the visual-load queue (also unbinds its completion handlers from
		// our delegates); if we were the active dispatch, the next entry runs.
		if (UTurboTwinVisualLoadQueueSubsystem* Queue = World->GetSubsystem<UTurboTwinVisualLoadQueueSubsystem>())
		{
			Queue->Remove(this);
		}
	}

	DestroyPakProxyActor();

	// The DoF driver unregisters before the instance actor dies below (its
	// weak instance pointer would go stale mid-callback otherwise).
	if (DofDriver)
	{
		DofDriver->Shutdown();
		DofDriver = nullptr;
	}

	// Payloads die BEFORE the pak refcount releases below — destroying them
	// after would unmount a pak whose Blueprint class is still live (locked
	// lifecycle ordering).
	for (AActor* Payload : SpawnedPayloadActors)
	{
		if (Payload && IsValid(Payload))
		{
			Payload->Destroy();
		}
	}
	SpawnedPayloadActors.Reset();

	// A tileset load that is still waiting for its first view: its callback
	// never runs after this (so no broadcast: the queue slot was left above),
	// and the tileset it spawned is destroyed with it.
	TurboTwinTileset::Cancel(TilesetLoad);

	if (VisualModelActor && IsValid(VisualModelActor))
	{
		VisualModelActor->Destroy();
		VisualModelActor = nullptr;
	}

	if (!AcquiredPakStem.IsEmpty())
	{
		if (UTurboTwinPakRuntime* PakRuntime = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinPakRuntime>() : nullptr)
		{
			PakRuntime->ReleasePakForStem(AcquiredPakStem);
		}
		AcquiredPakStem.Reset();
	}

	QueuedAssetInfo = FVisualAssetInfo();
	LoadedVisualKey.Reset();
	bAsyncCookedLoadInFlight = false;
	PendingPakAssetId = -1;
	ResolveGateAttemptsRemaining = 20;
}

FString UTwinVisualModelComponent::ComputeVisualKey(const FVisualAssetInfo& AssetInfo) const
{
	if (!AssetInfo.IsValid())
	{
		return FString();
	}

	// Disk assets have no version to track — path + format is their whole identity.
	uint64 VersionId = 0;
	if (AssetInfo.AssetSource == ETTcVisualAssetSourceType::AssetModule && AssetInfo.AssetModuleAssetId >= 0)
	{
		if (UTurboTwinAssetMountSubsystem* MountSubsystem = GetMountSubsystem())
		{
			VersionId = MountSubsystem->GetCurrentVersionId(AssetInfo.AssetModuleAssetId, AssetInfo.Format);
		}
	}

	return FString::Printf(TEXT("%d|%lld|%s|%s|v%llu"),
		static_cast<int32>(AssetInfo.AssetSource),
		(long long)AssetInfo.AssetModuleAssetId,
		*AssetInfo.Format.ToLower(),
		*AssetInfo.AssetPath,
		VersionId);
}

void UTwinVisualModelComponent::RefreshVisualIfStale()
{
	// Never re-resolve against a half-synced cache. On a reconnect the asset
	// tables come back empty for a beat, and a resolve in that window returns
	// "no visual" for every twin — acting on it would blank the whole scene.
	// The events that call this fire again once the tables land.
	UTurboTwinAssetMountSubsystem* MountSubsystem = GetMountSubsystem();
	if (MountSubsystem
		&& (FSTDBHelperUtilities::GetAssetConnection() != nullptr || MountSubsystem->IsAssetModuleExpected())
		&& !MountSubsystem->AreAssetTablesApplied())
	{
		return;
	}

	const FVisualAssetInfo AssetInfo = ResolveVisualAsset();
	const FString NewKey = ComputeVisualKey(AssetInfo);
	if (NewKey == LoadedVisualKey)
	{
		return; // same asset, same format, same version — nothing to swap
	}

	UE_LOG(LogTemp, Log, TEXT("[TwinVisualModel %s] Visual changed ('%s' -> '%s') — swapping live."),
		*GetOwnerTwinId(), *LoadedVisualKey, *NewKey);

	TeardownVisual();

	if (NewKey.IsEmpty())
	{
		// Unlinked: no asset-module identity left to match version events against.
		ResolvedAssetModuleAssetId = -1;
		ResolvedAssetModuleFormat.Reset();
		bLoadSettled = true; // nothing to load, as in LoadVisualModel
	}
	else
	{
		LoadVisualModel();
	}

	// Linked or unlinked: the marker's hollow pin follows HasNoVisualAsset.
	if (ATwinActor* Owner = Cast<ATwinActor>(GetOwner()))
	{
		Owner->RefreshMarkerThumbnail();
	}
}

void UTwinVisualModelComponent::HandleAssetVersionChanged(int64 AssetId, const FString& Format)
{
	if (AssetId != ResolvedAssetModuleAssetId)
	{
		return;
	}
	if (!Format.Equals(ResolvedAssetModuleFormat, ESearchCase::IgnoreCase))
	{
		// Another rendition of this asset got a version (a pak published after the glb). Re-resolve:
		// that reloads only when it now wins the format order, and leaves the visual alone otherwise.
		// Next tick, like the reload below, so the version caches have the new row.
		if (UWorld* World = GetWorld())
		{
			ReloadTimerHandle = World->GetTimerManager().SetTimerForNextTick(
				this, &UTwinVisualModelComponent::RefreshVisualIfStale);
		}
		return;
	}

	// Tear down NOW, while the broadcast is still walking its listeners, so every
	// twin sharing this asset has released the pak's content before any of them
	// reloads. The reload waits a tick: it runs RequestMount, which unmounts the
	// stale pak and retires its packages — unsafe until the last visual is gone.
	TeardownVisual();

	if (UWorld* World = GetWorld())
	{
		ReloadTimerHandle = World->GetTimerManager().SetTimerForNextTick(
			this, &UTwinVisualModelComponent::RefreshVisualIfStale);
	}
	else
	{
		RefreshVisualIfStale();
	}
}

FString UTwinVisualModelComponent::GetOwnerTwinId() const
{
	if (const ATwinActor* Owner = Cast<ATwinActor>(GetOwner()))
	{
		return Owner->GetTwinId();
	}
	return FString();
}

FString UTwinVisualModelComponent::GetOwnerConnectionName() const
{
	if (ATwinActor* Owner = Cast<ATwinActor>(GetOwner()))
	{
		return Owner->GetConnectionName();
	}
	return FString();
}

void UTwinVisualModelComponent::LoadVisualModel()
{
	bLoadRequested = true;
	OnVisualModelLoaded.AddUniqueDynamic(this, &UTwinVisualModelComponent::HandleOwnLoadSettled);
	OnVisualModelLoadFailed.AddUniqueDynamic(this, &UTwinVisualModelComponent::HandleOwnLoadSettled);

	// Skip if already loaded
	if (VisualModelActor)
	{
		return;
	}

	const FString OwnerTwinId = GetOwnerTwinId();

	// Resolve gate: the format pick
	// below consults the asset module's rendition_preference row, and this
	// resolve runs exactly ONCE per twin — nothing re-resolves when rows land
	// later. So while the asset module's table subscription hasn't applied,
	// defer with a bounded retry (~10 s) instead of silently locking in the
	// compiled default order (and racing the pak rendition rows).
	//
	// "Asset module in play" is NOT just "a connection exists right now". On a
	// reconnect the manager nulls AssetConnection and re-broadcasts
	// OnAssetModuleConnected ~130 ms AFTER core finishes its initial sync — but
	// twins respawn off core's sync and resolve straight into that gap. Gating
	// on the live pointer alone let every twin sail through with an empty
	// rendition cache and lock in scale 1.0
	// for the rest of the session (skid_steer 667x too big). So also wait when a
	// module is merely *expected* back. Pure-disk setups (no asset module ever)
	// still resolve immediately; a wedged subscription degrades on timeout.
	UTurboTwinAssetMountSubsystem* MountSubsystem = GetMountSubsystem();
	const bool bWaitingOnAssetTables = MountSubsystem
		&& (FSTDBHelperUtilities::GetAssetConnection() != nullptr || MountSubsystem->IsAssetModuleExpected())
		&& !MountSubsystem->AreAssetTablesApplied();

	if (bWaitingOnAssetTables && ResolveGateAttemptsRemaining > 0)
	{
		--ResolveGateAttemptsRemaining;
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().SetTimer(ResolveGateTimerHandle,
				FTimerDelegate::CreateUObject(this, &UTwinVisualModelComponent::LoadVisualModel),
				0.5f, /*bLoop=*/false);
			return;
		}
	}
	else if (bWaitingOnAssetTables)
	{
		// Gate expired. Everything below silently degrades (no rendition cache,
		// default format order), so say so — a wrong-scale twin is otherwise mute.
		UE_LOG(LogTemp, Warning,
			TEXT("[TwinVisualModel %s] Asset tables never applied; resolving on defaults — scale/format may be wrong."),
			*OwnerTwinId);
	}

	// Resolve asset from Spacetime
	FVisualAssetInfo AssetInfo = ResolveVisualAsset();
	if (!AssetInfo.IsValid())
	{
		bLoadSettled = true; // nothing to load: the twin counts as ready
		if (ATwinActor* Owner = Cast<ATwinActor>(GetOwner()))
		{
			Owner->RefreshMarkerThumbnail(); // shows the hollow pin
		}
		// Bound to an asset UE cannot load: never queued, so tell the queue
		// directly or the load bar would never mention it.
		if (UnloadableAssetId >= 0)
		{
			UWorld* World = GetWorld();
			if (UTurboTwinVisualLoadQueueSubsystem* Queue =
				World ? World->GetSubsystem<UTurboTwinVisualLoadQueueSubsystem>() : nullptr)
			{
				Queue->NoteUnloadable(this, UnloadableAssetId);
			}
		}
		return;
	}

	// Remember WHAT we are about to load (asset + format + version) so a later
	// binding/version event can tell a real change from an echo. Set here, at
	// dispatch, not at completion: events that land mid-load must not kick off a
	// second load of the same thing.
	LoadedVisualKey = ComputeVisualKey(AssetInfo);

	// Cache the resolved asset-module identity (for tag anchoring):
	// ATwinActor::UpdateMarkerAnchorOffset needs (asset_id, format) to look up
	// this twin's AssetSceneNode hierarchy for its mesh_section binding.
	// Disk-sourced assets have no asset-module row to look up, so they're left
	// at the -1 default. Also kick the (idempotent) scene-node subscription now
	// rather than waiting on the marker-anchor call site — the rows may take a
	// beat to sync either way, and OnAssetSceneNodesReady covers the gap.
	if (AssetInfo.AssetSource == ETTcVisualAssetSourceType::AssetModule && AssetInfo.AssetModuleAssetId >= 0)
	{
		ResolvedAssetModuleAssetId = AssetInfo.AssetModuleAssetId;
		ResolvedAssetModuleFormat = AssetInfo.Format;
		if (MountSubsystem)
		{
			MountSubsystem->EnsureSceneNodesSubscribed(ResolvedAssetModuleAssetId, ResolvedAssetModuleFormat);
			// Hot-reload hook: re-apply this rendition's correction transform to
			// the live visual when it changes (webclient Alignment save).
			if (!RenditionCorrectionChangedHandle.IsValid())
			{
				RenditionCorrectionChangedHandle = MountSubsystem->OnRenditionCorrectionChanged.AddUObject(
					this, &UTwinVisualModelComponent::HandleRenditionCorrectionChanged);
			}
			// Same idea, heavier swap: a new published version (or a revert to an
			// older one) replaces the pak this visual is built from.
			if (!AssetVersionChangedHandle.IsValid())
			{
				AssetVersionChangedHandle = MountSubsystem->OnAssetVersionChanged.AddUObject(
					this, &UTwinVisualModelComponent::HandleAssetVersionChanged);
			}
		}
	}

	// Ordered dispatch: hand the resolved asset to the world's visual-load queue
	// (terrain first, biggest bounds first, one at a time). The pak download box
	// appears NOW, greyed, so every waiting model is visible as a placeholder
	// before its download starts. Direct load remains the fallback when the
	// queue is disabled (tt.VisualLoadQueue 0) or absent (non-game worlds).
	if (UTurboTwinVisualLoadQueueSubsystem::IsQueueEnabled())
	{
		UWorld* World = GetWorld();
		UTurboTwinVisualLoadQueueSubsystem* Queue =
			World ? World->GetSubsystem<UTurboTwinVisualLoadQueueSubsystem>() : nullptr;
		if (Queue)
		{
			QueuedAssetInfo = AssetInfo;
			if (UTurboTwinAssetMountSubsystem::CanLoadRendition(AssetInfo.Format) &&
				AssetInfo.AssetSource == ETTcVisualAssetSourceType::AssetModule &&
				AssetInfo.AssetModuleAssetId >= 0)
			{
				ShowDownloadBoundsBox(AssetInfo);
				if (DownloadBox)
				{
					DownloadBox->SetWaiting(true); // dispatch re-Shows it, which clears this
				}
			}
			Queue->Enqueue(this);
			return;
		}
	}

	// Dispatch based on format
	if (!LoadVisualAsset(AssetInfo))
	{
		UE_LOG(LogTemp, Warning, TEXT("[TwinVisualModel %s] Failed to initiate load for: %s.%s"),
			*OwnerTwinId, *AssetInfo.AssetPath, *AssetInfo.Format);
		OnVisualModelLoadFailed.Broadcast();
	}
}

void UTwinVisualModelComponent::StartQueuedLoad()
{
	if (VisualModelActor)
	{
		// Loaded some other way while queued — nothing to do but let the queue advance.
		OnVisualModelLoaded.Broadcast();
		return;
	}

	if (!LoadVisualAsset(QueuedAssetInfo))
	{
		UE_LOG(LogTemp, Warning, TEXT("[TwinVisualModel %s] Failed to initiate queued load for: %s.%s"),
			*GetOwnerTwinId(), *QueuedAssetInfo.AssetPath, *QueuedAssetInfo.Format);
		OnVisualModelLoadFailed.Broadcast();
	}
}

double UTwinVisualModelComponent::GetQueuedBoundsVolume() const
{
	if (QueuedAssetInfo.AssetSource != ETTcVisualAssetSourceType::AssetModule ||
		QueuedAssetInfo.AssetModuleAssetId < 0)
	{
		return 0.0;
	}
	UTurboTwinAssetMountSubsystem* MountSubsystem = GetMountSubsystem();
	FVector BoundsMin, BoundsMax;
	if (!MountSubsystem || !MountSubsystem->TryGetBounds(QueuedAssetInfo.AssetModuleAssetId, BoundsMin, BoundsMax, QueuedAssetInfo.Format))
	{
		return 0.0;
	}
	const FVector Size = (BoundsMax - BoundsMin) * ResolveEffectiveCorrection(QueuedAssetInfo).GetScale3D();
	return FMath::Abs(Size.X * Size.Y * Size.Z);
}

FVisualAssetInfo UTwinVisualModelComponent::ResolveVisualAsset() const
{
	const FString OwnerTwinId = GetOwnerTwinId();
	const FString OwnerConnectionName = GetOwnerConnectionName();

	UTTcDbConnection* CoreConn = FSTDBHelperUtilities::GetCoreConnection(OwnerConnectionName);
	if (!CoreConn)
	{
		UE_LOG(LogTemp, Warning, TEXT("[TwinVisualModel %s] No core connection for '%s' — visual model lookup skipped"),
			*OwnerTwinId, *OwnerConnectionName);
		return FVisualAssetInfo();
	}
	if (!CoreConn->Db)
	{
		UE_LOG(LogTemp, Warning, TEXT("[TwinVisualModel %s] Core connection '%s' has no Db handle — subscriptions may not be ready yet"),
			*OwnerTwinId, *OwnerConnectionName);
		return FVisualAssetInfo();
	}

	FVisualAssetInfo Result;
	UnloadableAssetId = -1;

	// Visual-asset format dispatch:
	//  - "usd" / "usda" / "usdc" / "usdz": disk-loaded USD path (legacy, ResolveDiskBinding),
	//                                      or asset-module download + USDMeshCache
	//  - "pak":                            asset-module on-demand mount path
	//  - "laz" / "las":                    asset-module download + decode path
	//  - "3dtiles":                        asset-module tileset, streamed (needs Cesium for Unreal)
	// (the asset-module formats are chosen by UTurboTwinAssetMountSubsystem::ChooseStoreFormat)

	// Format order comes from the asset module's rendition_preference config
	// row for client_type="unreal",
	// falling back to the compiled order when no row / no asset
	// connection exists. The list is an explicit allowlist: a binding row
	// whose format isn't in it is never picked.
	TArray<FString> FormatPriority;
	{
		UTurboTwinAssetMountSubsystem* MountSubsystem = GetMountSubsystem();
		if (MountSubsystem)
		{
			MountSubsystem->GetFormatPriority(FormatPriority);
		}
		else
		{
			// No subsystem (tests / teardown): GetFormatPriority's fallback.
			FormatPriority = UTurboTwinAssetMountSubsystem::GetDefaultFormatPriority();
		}
	}

	// ── Binding-only resolution (the per-format legacy rows are no longer read
	// here) ────────────────────────────────────────────────────────
	// The format-free binding rows (twin_asset_binding / model_asset_binding)
	// name the ASSET only. AssetModule bindings pick the format from the
	// asset's USABLE renditions × the client priority list, and scale from the
	// rendition's correction transform (see ResolveEffectiveCorrection). Disk
	// bindings load the binding's own asset_path from disk (usd family).
	// Resolution order matches the webclient/bevy resolvers: twin binding
	// beats model binding.
	UTurboTwinAssetMountSubsystem* MountSubsystem = GetMountSubsystem();

	auto ResolveFromBinding = [&](const FString& BindingPath, ETTcVisualAssetSourceType BindingSource,
		const FStdbCoreModuleBindingsOptionalUInt64& BindingAssetId, const TCHAR* BindingLevel) -> bool
	{
		if (BindingSource == ETTcVisualAssetSourceType::AssetModule)
		{
			if (!BindingAssetId.bHasValue || !MountSubsystem)
			{
				return false;
			}
			const int64 BoundAssetId = static_cast<int64>(BindingAssetId.Value);
			// The shared asset-store rule (also used by project surfaces): the first
			// priority entry this build can load that the asset has published.
			FString UnloadableFormat;
			const FString WantedFormat = UTurboTwinAssetMountSubsystem::ChooseStoreFormat(FormatPriority,
				[MountSubsystem, BoundAssetId](const FString& Format) { return MountSubsystem->HasUsableRendition(BoundAssetId, Format); },
				TurboTwinPointCloud::IsAvailable(), TurboTwinTileset::IsAvailable(), &UnloadableFormat);
			if (!UnloadableFormat.IsEmpty())
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[TwinVisualModel %s] asset_id=%lld has a '%s' rendition, but this build cannot load that format (no loader, or its plugin is not enabled in the project)."),
					*OwnerTwinId, (long long)BoundAssetId, *UnloadableFormat);
			}
			if (WantedFormat.IsEmpty())
			{
				UnloadableAssetId = BoundAssetId; // bound, but no rendition UE can load
				return false;
			}
			Result.AssetPath = BindingPath;
			Result.Format = WantedFormat;
			Result.AssetSource = ETTcVisualAssetSourceType::AssetModule;
			Result.AssetModuleAssetId = BoundAssetId;
			UE_LOG(LogTemp, Log,
				TEXT("[TwinVisualModel %s] Resolved via %s binding: asset_id=%lld format '%s' ('%s')"),
				*OwnerTwinId, BindingLevel, (long long)BoundAssetId, *WantedFormat, *BindingPath);
			return true;
		}

		FString DiskLoadPath;
		FString DiskFormat;
		if (!ResolveDiskBinding(BindingPath, FormatPriority, DiskLoadPath, DiskFormat))
		{
			return false; // not a usd-family path, or the priority allowlist excludes it
		}
		Result.AssetPath = DiskLoadPath;
		Result.Format = DiskFormat;
		Result.AssetSource = ETTcVisualAssetSourceType::Disk;
		UE_LOG(LogTemp, Log,
			TEXT("[TwinVisualModel %s] Resolved via %s binding (disk): '%s' format '%s'"),
			*OwnerTwinId, BindingLevel, *BindingPath, *Result.Format);
		return true;
	};

	// Priority 1: twin binding
	bool bHadTwinBinding = false;
	if (CoreConn->Db->TwinAssetBinding)
	{
		const FTTcTwinAssetBindingType Binding = CoreConn->Db->TwinAssetBinding->TwinId->Find(OwnerTwinId);
		if (Binding.TwinId == OwnerTwinId)
		{
			bHadTwinBinding = true;
			if (ResolveFromBinding(Binding.AssetPath, Binding.AssetSource, Binding.AssetModuleAssetId, TEXT("twin")))
			{
				return Result;
			}
		}
	}
	else
	{
		UE_LOG(LogTemp, Verbose, TEXT("[TwinVisualModel %s] twin_asset_binding table not available in subscription"), *OwnerTwinId);
	}

	// DTMI lookup for the model-level binding.
	FString Dtmi;
	if (CoreConn->Db->DigitalTwin)
	{
		const FTTcDigitalTwinType TwinData = CoreConn->Db->DigitalTwin->TwinId->Find(OwnerTwinId);
		if (!TwinData.TwinId.IsEmpty())
		{
			Dtmi = TwinData.Dtmi;
		}
		else
		{
			UE_LOG(LogTemp, Warning, TEXT("[TwinVisualModel %s] Twin not found in digital_twin table — cannot look up model-level asset"), *OwnerTwinId);
		}
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("[TwinVisualModel %s] digital_twin table not available in subscription — cannot resolve DTMI for model-level asset lookup"), *OwnerTwinId);
	}

	// Priority 2: model binding (only if no twin-specific binding resolved)
	bool bHadModelBinding = false;
	if (!Dtmi.IsEmpty() && CoreConn->Db->ModelAssetBinding)
	{
		const FTTcModelAssetBindingType Binding = CoreConn->Db->ModelAssetBinding->Dtmi->Find(Dtmi);
		if (Binding.Dtmi == Dtmi)
		{
			bHadModelBinding = true;
			if (ResolveFromBinding(Binding.AssetPath, Binding.AssetSource, Binding.AssetModuleAssetId, TEXT("model")))
			{
				return Result;
			}
		}
	}

	// Nothing resolved.
	if (bHadTwinBinding || bHadModelBinding)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("[TwinVisualModel %s] Binding exists (%s) but nothing loadable: no usable rendition / disk usd in priority [%s]. Twin will use default mesh"),
			*OwnerTwinId,
			bHadTwinBinding ? TEXT("twin") : TEXT("model"),
			*FString::Join(FormatPriority, TEXT(", ")));
	}
	else
	{
		UE_LOG(LogTemp, Verbose, TEXT("[TwinVisualModel %s] No twin/model asset binding for DTMI '%s' — twin will use default mesh"),
			*OwnerTwinId, *Dtmi);
	}

	return Result;
}

bool UTwinVisualModelComponent::LoadVisualAsset(const FVisualAssetInfo& AssetInfo)
{
	const FString& Fmt = AssetInfo.Format;

	// Asset-module on-demand path: highest priority because the on-disk
	// USD/cooked-mesh paths cannot resolve a file that lives in the per-org
	// asset module. Source=AssetModule rows route through the
	// UTurboTwinAssetMountSubsystem instead.
	if (UTurboTwinAssetMountSubsystem::CanLoadRendition(Fmt) &&
		AssetInfo.AssetSource == ETTcVisualAssetSourceType::AssetModule)
	{
		return LoadStoreRendition(AssetInfo);
	}

	// In CookedPak mode, try loading a pre-cooked UStaticMesh from a mounted
	// pak. Succeeds → done. Fails → treat as an error in this mode (do not
	// fall through to raw-USD parsing, which isn't what the operator asked for).
	const UTurboTwinSettings* Settings = UTurboTwinSettings::Get();
	if (Settings && Settings->VisualModelLoadingMode == ETwinVisualModelLoadingMode::CookedPak)
	{
		return TryLoadCookedStaticMesh(AssetInfo);
	}

	if (UTurboTwinAssetMountSubsystem::IsUsdFormat(Fmt))
	{
		return LoadUSDAsset(AssetInfo);
	}

	UE_LOG(LogTemp, Warning, TEXT("[TwinVisualModel %s] Unsupported visual asset format: '%s'. Supported: usd, usda, usdc, usdz (Disk) | pak, laz, las, 3dtiles, usd, usda, usdc, usdz (AssetModule)"),
		*GetOwnerTwinId(), *Fmt);
	return false;
}

bool UTwinVisualModelComponent::ResolveDiskBinding(const FString& BindingPath, const TArray<FString>& FormatPriority,
	FString& OutLoadPath, FString& OutFormat)
{
	// Disk binding: the binding row's own asset_path is the on-disk USD
	// (formerly the legacy per-format row's job). Convention matches the
	// legacy rows the backfill collapsed: asset_path carries no extension
	// and format was almost always "usd" — an embedded usd-family
	// extension wins when present.
	// Extension-less paths assume "usd", the format the legacy rows used; a
	// disk library with usda/usdc/usdz files names the extension in the path.
	const FString Extension = FPaths::GetExtension(BindingPath);
	const FString DiskFormat = Extension.IsEmpty() ? FString(TEXT("usd")) : Extension;
	if (!UTurboTwinAssetMountSubsystem::IsUsdFormat(DiskFormat))
	{
		return false; // no UE loader for this disk format
	}
	if (!FormatPriority.ContainsByPredicate(
		[&DiskFormat](const FString& F) { return F.Equals(DiskFormat, ESearchCase::IgnoreCase); }))
	{
		return false; // priority allowlist excludes it
	}
	// LoadUSDAsset appends "." + Format, so an embedded extension must come
	// off the path (matching the legacy rows' path-sans-extension shape).
	OutLoadPath = Extension.IsEmpty() ? BindingPath : BindingPath.LeftChop(DiskFormat.Len() + 1);
	OutFormat = DiskFormat.ToLower();
	return true;
}

bool UTwinVisualModelComponent::TryLoadCookedStaticMesh(const FVisualAssetInfo& AssetInfo)
{
	const FString OwnerTwinId = GetOwnerTwinId();

	const UTurboTwinSettings* Settings = UTurboTwinSettings::Get();
	if (!Settings || Settings->CookedMeshPackageRoot.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("[TwinVisualModel %s] CookedPak mode selected but CookedMeshPackageRoot is empty — check TurboTwin project settings"), *OwnerTwinId);
		return false;
	}

	FString Root = Settings->CookedMeshPackageRoot;
	Root.TrimStartAndEndInline();
	while (Root.RemoveFromEnd(TEXT("/"))) {}

	// AssetPath is a bare stem (e.g. "grader_v1_hi") — the asset record stores
	// just the USD's filename without extension or directory. Older rows (and
	// binding rows backfilled from them) may still carry the full relative path
	// (e.g. "mobile/grader_v1_hi.usd"); accept those with a one-time deprecation
	// warning and reduce to the bare stem, pending the Spacetime schema migration
	// that rewrites asset_path everywhere.
	FString Stem = AssetInfo.AssetPath;
	Stem.TrimStartAndEndInline();
	if (Stem.IsEmpty())
	{
		return false;
	}
	if (Stem.Contains(TEXT("/")) || Stem.Contains(TEXT("\\")) || Stem.Contains(TEXT(".")))
	{
		const FString OriginalAssetPath = Stem;
		Stem.ReplaceInline(TEXT("\\"), TEXT("/"));
		int32 LastSlash;
		if (Stem.FindLastChar(TEXT('/'), LastSlash))
		{
			Stem.RightChopInline(LastSlash + 1);
		}
		int32 FirstDot;
		if (Stem.FindChar(TEXT('.'), FirstDot))
		{
			Stem.LeftInline(FirstDot);
		}
		if (Stem.IsEmpty())
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[TwinVisualModel %s] Cooked path: cannot extract stem from legacy asset_path '%s'"),
				*OwnerTwinId, *OriginalAssetPath);
			return false;
		}
		UE_LOG(LogTemp, Warning,
			TEXT("[TwinVisualModel %s] Legacy asset_path '%s' — reduced to bare stem '%s'. Migrate the twin/model asset binding to store the USD filename without directory or extension."),
			*OwnerTwinId, *OriginalAssetPath, *Stem);
	}

	// USD import convention duplicates the leaf: importing <stem>.usd to
	// /Root/<stem> produces /Root/<stem>/<stem>/CookedManifest.
	const FString ManifestPackage = Root / Stem / Stem / TEXT("CookedManifest");
	const FString ManifestObjPath = ManifestPackage + TEXT(".CookedManifest");

	UCookedMeshCache* Cache = GEngine ? GEngine->GetEngineSubsystem<UCookedMeshCache>() : nullptr;
	if (!Cache)
	{
		UE_LOG(LogTemp, Error, TEXT("[TwinVisualModel %s] CookedMeshCache subsystem unavailable"), *OwnerTwinId);
		return false;
	}

	UTurboTwinPakRuntime* PakRuntime = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinPakRuntime>() : nullptr;
	if (!PakRuntime)
	{
		UE_LOG(LogTemp, Error, TEXT("[TwinVisualModel %s] TurboTwinPakRuntime subsystem unavailable"), *OwnerTwinId);
		return false;
	}

	if (bAsyncCookedLoadInFlight)
	{
		// Re-entry while a previous load is still resolving — let the in-flight
		// callback finish; nothing to do here.
		return true;
	}

	// If we previously acquired a different stem (model swap), release it
	// before grabbing the new one. Today the standard flow doesn't re-call
	// this function with a different stem, but the safety check is cheap.
	if (!AcquiredPakStem.IsEmpty() && AcquiredPakStem != Stem)
	{
		PakRuntime->ReleasePakForStem(AcquiredPakStem);
		AcquiredPakStem.Reset();
	}

	bAsyncCookedLoadInFlight = true;

	UE_LOG(LogTemp, Log, TEXT("[TwinVisualModel %s] Begin cooked load: stem=%s manifest=%s"),
		*OwnerTwinId, *Stem, *ManifestObjPath);

	// Pak mount is synchronous in UE 5.6 — FOnPakReady fires on the calling
	// thread before AcquirePakForStem returns. If mount ever becomes async,
	// the BeginLoadManifest kick below moves into the callback body and the
	// captured-by-reference bMounted pattern goes away.
	bool bMounted = false;
	PakRuntime->AcquirePakForStem(Stem,
		FOnPakReady::CreateLambda([&bMounted](bool bOk) { bMounted = bOk; }));

	if (!bMounted)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("[TwinVisualModel %s] Cooked load failed: could not mount pak for stem '%s' (file missing under %s/?)"),
			*OwnerTwinId, *Stem, *Settings->CookedMeshPackageRoot);
		bAsyncCookedLoadInFlight = false;
		OnVisualModelLoadFailed.Broadcast();
		return false;
	}

	AcquiredPakStem = Stem;

	// We deliberately don't probe via FPackageName::DoesPackageExist here:
	// editor-mounted paks expose content under a baked mount point that the
	// package-name registry doesn't know about (only the asset registry +
	// LoadObject/StreamableManager do). Probing would false-negative and
	// short-circuit the load. The callback fails the load if the manifest
	// is missing (any pak post-39628028e1 ships one).
	TWeakObjectPtr<UTwinVisualModelComponent> WeakThis(this);
	const FVisualAssetInfo CapturedInfo = AssetInfo;
	const FString CapturedStem = Stem;

	Cache->BeginLoadManifest(ManifestObjPath,
		FOnCookedManifestLoaded::CreateLambda([WeakThis, CapturedInfo, CapturedStem](bool bOk, const FUSDMeshData& MeshData)
		{
			UTwinVisualModelComponent* Inner = WeakThis.Get();
			if (!Inner)
			{
				// Component went away. EndPlay already released the pak we
				// acquired, so don't double-release here.
				return;
			}
			Inner->bAsyncCookedLoadInFlight = false;
			if (bOk && MeshData.bIsValid)
			{
				Inner->AttachFromCookedManifestData(CapturedInfo, MeshData);
				return;
			}

			UE_LOG(LogTemp, Warning,
				TEXT("[TwinVisualModel %s] Cooked manifest async load failed — pak mounted but missing UCookedUsdManifest sidecar (re-cook required)"),
				*Inner->GetOwnerTwinId());

			// Manifest is unusable; release the pak we just mounted so its
			// refcount can drop to 0 if no other twin needs it.
			if (UTurboTwinPakRuntime* Runtime = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinPakRuntime>() : nullptr)
			{
				Runtime->ReleasePakForStem(CapturedStem);
			}
			if (Inner->AcquiredPakStem == CapturedStem)
			{
				Inner->AcquiredPakStem.Reset();
			}
			Inner->OnVisualModelLoadFailed.Broadcast();
		}));

	return true;
}

bool UTwinVisualModelComponent::LoadUSDAsset(const FVisualAssetInfo& AssetInfo)
{
	const FString OwnerTwinId = GetOwnerTwinId();

#if WITH_USD_SUPPORT
	const UTurboTwinSettings* Settings = UTurboTwinSettings::Get();
	if (!Settings)
	{
		UE_LOG(LogTemp, Error, TEXT("[TwinVisualModel %s] TurboTwinSettings not available — cannot resolve model path"), *OwnerTwinId);
		return false;
	}

	// Resolve full path: {ProjectDir}/TurboTwin/{ModelsRootPath}/{asset_path}.{format}
	const FString ModelsDir = FPaths::Combine(FPaths::ProjectDir(), TEXT("TurboTwin"), Settings->ModelsRootPath);
	IFileManager::Get().MakeDirectory(*ModelsDir, true);
	const FString FullPath = FPaths::Combine(ModelsDir, AssetInfo.AssetPath + TEXT(".") + AssetInfo.Format);

	// Convert to absolute path before checking existence — FPaths::ProjectDir() may return
	// a relative path (e.g. "../../../Project/") and passing that to ResolveFilePath would
	// double-apply the project directory prefix, producing a broken path.
	const FString ResolvedPath = FPaths::ConvertRelativePathToFull(FullPath);

	if (!FPaths::FileExists(ResolvedPath))
	{
		UE_LOG(LogTemp, Warning, TEXT("[TwinVisualModel %s] Visual model file not found: %s. Ensure the file exists at {ProjectDir}/TurboTwin/%s/%s.%s"),
			*OwnerTwinId, *ResolvedPath, *Settings->ModelsRootPath, *AssetInfo.AssetPath, *AssetInfo.Format);
		return false;
	}

	// Use the mesh cache for shared instancing
	UUSDMeshCache* MeshCache = GEngine->GetEngineSubsystem<UUSDMeshCache>();
	if (!MeshCache)
	{
		UE_LOG(LogTemp, Error, TEXT("[TwinVisualModel %s] USDMeshCache subsystem not available — cannot load visual model"), *OwnerTwinId);
		return false;
	}

	// If already cached, create instance immediately
	if (MeshCache->IsCached(ResolvedPath))
	{
		UE_LOG(LogTemp, Log, TEXT("[TwinVisualModel %s] Using cached mesh data for: %s"), *OwnerTwinId, *ResolvedPath);
		FUSDMeshData MeshData = MeshCache->GetCachedMeshData(ResolvedPath);
		OnUSDMeshReady(MeshData);
		return true;
	}

	// Begin load (no-ops if already in-flight for this path — coalesces requests)
	FTurboTwinUSDSettings USDSettings;
	if (!MeshCache->BeginLoad(this, ResolvedPath, USDSettings))
	{
		UE_LOG(LogTemp, Error, TEXT("[TwinVisualModel %s] Failed to begin cached USD load for: %s. Check Output Log for [USDMeshCache] errors."),
			*OwnerTwinId, *ResolvedPath);
		return false;
	}

	UE_LOG(LogTemp, Log, TEXT("[TwinVisualModel %s] Queued cached USD load for: %s"), *OwnerTwinId, *ResolvedPath);

	// Register callback — fires when this path's load completes
	TWeakObjectPtr<UTwinVisualModelComponent> WeakThis(this);
	MeshCache->RegisterLoadCallback(ResolvedPath,
		FOnMeshCacheLoadComplete::CreateLambda([WeakThis](bool bSuccess, const FUSDMeshData& MeshData)
		{
			if (UTwinVisualModelComponent* Self = WeakThis.Get())
			{
				if (bSuccess)
				{
					Self->OnUSDMeshReady(MeshData);
				}
				else
				{
					UE_LOG(LogTemp, Error, TEXT("[TwinVisualModel %s] Cached USD load failed for: %s"),
						*Self->GetOwnerTwinId(), *MeshData.SourceFilePath);
					Self->OnVisualModelLoadFailed.Broadcast();
				}
			}
		}));

	return true;
#else
	UE_LOG(LogTemp, Error, TEXT("[TwinVisualModel %s] USD support not compiled in (WITH_USD_SUPPORT=0) — cannot load visual model '%s.%s'. Ensure the USDImporter plugin is enabled in your .uproject file."),
		*OwnerTwinId, *AssetInfo.AssetPath, *AssetInfo.Format);
	return false;
#endif
}

FTransform UTwinVisualModelComponent::ResolveEffectiveCorrection(const FVisualAssetInfo& AssetInfo) const
{
	if (AssetInfo.AssetSource == ETTcVisualAssetSourceType::AssetModule && AssetInfo.AssetModuleAssetId >= 0)
	{
		UTurboTwinAssetMountSubsystem* MountSubsystem = GetMountSubsystem();
		FTransform Correction;
		if (MountSubsystem &&
			MountSubsystem->TryGetRenditionCorrection(AssetInfo.AssetModuleAssetId, AssetInfo.Format, Correction))
		{
			// A non-identity correction is the authored source of truth
			// (asset-level, set in the webclient's Alignment form / folded by
			// the backfill). Identity means "unset" — and there is no other
			// scale source: binding rows carry none.
			const bool bIdentity =
				Correction.GetTranslation().IsNearlyZero() &&
				Correction.GetRotation().IsIdentity(UE_KINDA_SMALL_NUMBER) &&
				Correction.GetScale3D().Equals(FVector::OneVector, UE_KINDA_SMALL_NUMBER);
			if (!bIdentity)
			{
				return Correction;
			}
		}
	}
	return FTransform::Identity;
}

void UTwinVisualModelComponent::HandleRenditionCorrectionChanged(int64 AssetId, const FString& Format)
{
	if (AssetId != ResolvedAssetModuleAssetId ||
		!Format.Equals(ResolvedAssetModuleFormat, ESearchCase::IgnoreCase))
	{
		return;
	}
	UTurboTwinAssetMountSubsystem* MountSubsystem = GetMountSubsystem();
	FTransform Correction;
	if (!MountSubsystem ||
		!MountSubsystem->TryGetRenditionCorrection(AssetId, Format, Correction))
	{
		return;
	}
	if (VisualModelActor && IsValid(VisualModelActor))
	{
		VisualModelActor->SetActorRelativeTransform(Correction);
		UE_LOG(LogTemp, Log,
			TEXT("[TwinVisualModel %s] Rendition correction changed (asset_id=%lld '%s'), re-applied live (scale=%s)"),
			*GetOwnerTwinId(), (long long)AssetId, *Format, *Correction.GetScale3D().ToString());
	}
	// Keep the download proxy box's re-read scale in sync while it's still up.
	PendingPakScale = Correction.GetScale3D();
}

bool UTwinVisualModelComponent::AttachFromCookedManifestData(const FVisualAssetInfo& AssetInfo, const FUSDMeshData& MeshData)
{
#if WITH_USD_SUPPORT
	// Rendition correction (offset/rotation/scale) when set, else identity;
	// see ResolveEffectiveCorrection.
	const FTransform AssetCorrection = ResolveEffectiveCorrection(AssetInfo);
	return SpawnCookedVisualInstance(MeshData, AssetCorrection,
		FString::Printf(TEXT("manifest %s"), *MeshData.SourceFilePath), &AssetInfo);
#else
	(void)AssetInfo; (void)MeshData;
	return false;
#endif
}

bool UTwinVisualModelComponent::SpawnCookedVisualInstance(const FUSDMeshData& MeshData, const FTransform& Correction, const FString& LogContext, const FVisualAssetInfo* AssetInfo)
{
#if WITH_USD_SUPPORT
	const FString OwnerTwinId = GetOwnerTwinId();

	AActor* Owner = GetOwner();
	if (!Owner)
	{
		OnVisualModelLoadFailed.Broadcast();
		return false;
	}
	if (VisualModelActor || SpawnedPayloadActors.Num() > 0)
	{
		return true; // already attached (payload-only twins have no VisualModelActor)
	}


	if (!MeshData.bIsValid || (MeshData.MeshEntries.Num() == 0 && MeshData.SkeletalMeshEntries.Num() == 0 && MeshData.PointClouds.Num() == 0))
	{
		// Payload-only pak: no meshes to instance, but
		// payload classes to spawn. The payload IS the visual (sprite/particle
		// marker cases), so hide the proxy mesh exactly as a mesh spawn would
		// and report success. Truly empty data still fails below.
		if (MeshData.bIsValid && MeshData.PayloadActorClasses.Num() > 0)
		{
			UE_LOG(LogTemp, Log, TEXT("[TwinVisualModel %s] Payload-only pak (%s): %d payload class(es), no mesh instance"),
				*OwnerTwinId, *LogContext, MeshData.PayloadActorClasses.Num());
			SpawnPayloadActors(MeshData, /*InstanceActor=*/nullptr, AssetInfo);
			OnVisualModelLoaded.Broadcast();
			return true;
		}
		UE_LOG(LogTemp, Warning, TEXT("[TwinVisualModel %s] Cooked mesh data empty (%s)"),
			*OwnerTwinId, *LogContext);
		OnVisualModelLoadFailed.Broadcast();
		return false;
	}
	ATwinAssetActor* InstanceActor = ATwinAssetActor::SpawnInstance(Owner, MeshData, FTransform::Identity);
	if (!InstanceActor)
	{
		UE_LOG(LogTemp, Error, TEXT("[TwinVisualModel %s] SpawnInstance failed (%s)"),
			*OwnerTwinId, *LogContext);
		OnVisualModelLoadFailed.Broadcast();
		return false;
	}
	TurboTwinPointCloud::AddComponents(*InstanceActor, MeshData);

	InstanceActor->AttachToActor(Owner, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	InstanceActor->SetActorRelativeTransform(Correction);
	if (Owner->IsHidden())
	{
		InstanceActor->SetActorHiddenInGame(true);
	}
	VisualModelActor = InstanceActor;

	UE_LOG(LogTemp, Log, TEXT("[TwinVisualModel %s] Spawned cooked visual instance (%s, %d static + %d skeletal entries + %d point clouds, scale=%s)"),
		*OwnerTwinId, *LogContext, MeshData.MeshEntries.Num(), MeshData.SkeletalMeshEntries.Num(), MeshData.PointClouds.Num(), *Correction.GetScale3D().ToString());

	SpawnPayloadActors(MeshData, InstanceActor, AssetInfo);

	// Declarative animation: when the instance
	// spawned DoF clips, a driver maps this twin's twin_dof_link rows onto
	// them. Data, not executable content: no payload gates apply.
	if (InstanceActor->GetDofNames().Num() > 0)
	{
		DofDriver = NewObject<UTwinDofDriver>(this);
		DofDriver->Init(GetOwnerTwinId(), InstanceActor,
			AssetInfo ? AssetInfo->AssetModuleAssetId : -1);
	}

	OnVisualModelLoaded.Broadcast();
	return true;
#else
	(void)MeshData; (void)Correction; (void)LogContext;
	return false;
#endif
}

UTurboTwinAssetMountSubsystem* UTwinVisualModelComponent::GetMountSubsystem() const
{
	const UWorld* World = GetWorld();
	UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	return GameInstance ? GameInstance->GetSubsystem<UTurboTwinAssetMountSubsystem>() : nullptr;
}

void UTwinVisualModelComponent::SpawnPayloadActors(const FUSDMeshData& MeshData, AActor* InstanceActor, const FVisualAssetInfo* AssetInfo)
{
	if (MeshData.PayloadActorClasses.Num() == 0)
	{
		return;
	}

	const FString OwnerTwinId = GetOwnerTwinId();
	AActor* Owner = GetOwner();
	ATwinActor* TwinOwner = Cast<ATwinActor>(Owner);
	if (!Owner || !TwinOwner)
	{
		return;
	}

	// Gate 1: client project setting — the local kill switch.
	const UTurboTwinSettings* Settings = UTurboTwinSettings::Get();
	if (!Settings || !Settings->bAllowPakPayloadActors)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("[TwinVisualModel %s] Pak carries %d payload actor(s) but bAllowPakPayloadActors is disabled — not spawning."),
			*OwnerTwinId, MeshData.PayloadActorClasses.Num());
		return;
	}

	// Gate 2: enforced `payload` asset-metadata marker (or local dev export).
	// A manifest with payload classes on an unstamped asset is refused so
	// publishers cannot smuggle executable content past the audit trail.
	const int64 AssetId = AssetInfo ? AssetInfo->AssetModuleAssetId : -1;
	UTurboTwinAssetMountSubsystem* MountSubsystem = GetMountSubsystem();
	FString DenyReason;
	if (AssetId < 0 || !MountSubsystem || !MountSubsystem->IsPayloadSpawnAllowed(AssetId, DenyReason))
	{
		UE_LOG(LogTemp, Error,
			TEXT("[TwinVisualModel %s] REFUSING %d payload actor(s) for asset %lld: %s"),
			*OwnerTwinId, MeshData.PayloadActorClasses.Num(), AssetId,
			DenyReason.IsEmpty() ? TEXT("asset identity unresolved") : *DenyReason);
		return;
	}

	for (const TSoftClassPtr<AActor>& SoftClass : MeshData.PayloadActorClasses)
	{
		// Stage-2 of the manifest load already streamed the class packages,
		// so this is an in-memory fetch on the happy path.
		UClass* PayloadClass = SoftClass.LoadSynchronous();
		if (!PayloadClass)
		{
			UE_LOG(LogTemp, Warning, TEXT("[TwinVisualModel %s] Payload class failed to load: %s"),
				*OwnerTwinId, *SoftClass.ToString());
			continue;
		}

		// Gate 3: not a security boundary, but rejects accidents and gives
		// future checks a home (locked decision: trust model).
		if (!PayloadClass->IsChildOf(ATwinPayloadActor::StaticClass()))
		{
			UE_LOG(LogTemp, Error,
				TEXT("[TwinVisualModel %s] REFUSING payload class %s — not derived from ATwinPayloadActor."),
				*OwnerTwinId, *PayloadClass->GetPathName());
			continue;
		}

		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		SpawnParams.Owner = Owner;
		ATwinPayloadActor* Payload = GetWorld()->SpawnActor<ATwinPayloadActor>(
			PayloadClass, Owner->GetActorTransform(), SpawnParams);
		if (!Payload)
		{
			UE_LOG(LogTemp, Warning, TEXT("[TwinVisualModel %s] Payload spawn failed: %s"),
				*OwnerTwinId, *PayloadClass->GetPathName());
			continue;
		}

		// v1 is AlongsideMesh only; a future ReplacesMesh pak on this client
		// degrades predictably instead of double-rendering (enum stub).
		if (Payload->VisualHandling == ETwinPayloadVisualHandling::ReplacesMesh)
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[TwinVisualModel %s] Payload %s requests ReplacesMesh — not implemented, falling back to AlongsideMesh."),
				*OwnerTwinId, *PayloadClass->GetPathName());
		}

		Payload->AttachToActor(Owner, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		Payload->AttachToTwin(TwinOwner, InstanceActor);
		SpawnedPayloadActors.Add(Payload);

		UE_LOG(LogTemp, Log, TEXT("[TwinVisualModel %s] Spawned payload actor %s (%s)"),
			*OwnerTwinId, *Payload->GetName(), *PayloadClass->GetPathName());
	}
}

void UTwinVisualModelComponent::OnUSDMeshReady(const FUSDMeshData& MeshData)
{
#if WITH_USD_SUPPORT
	// Disk USD path: no rendition correction exists (a rendition is an
	// asset-module row), so the visual sits at the twin's own transform.
	// Spawn/attach/hide/broadcast is the shared cooked-path logic.
	SpawnCookedVisualInstance(MeshData, FTransform::Identity,
		FString::Printf(TEXT("usd cache %s"), *MeshData.SourceFilePath));
#else
	(void)MeshData;
#endif
}

bool UTwinVisualModelComponent::LoadStoreRendition(const FVisualAssetInfo& AssetInfo)
{
	const FString OwnerTwinId = GetOwnerTwinId();

	if (AssetInfo.AssetModuleAssetId < 0)
	{
		// Legacy / mis-provisioned row: format=pak + source=AssetModule but no
		// asset_module_asset_id. Without an id we cannot mount via the asset
		// module, so log and bail. The plan calls out that the launcher is
		// responsible for writing both rows in close sequence; if we hit this,
		// the row was minted from the webclient or a partial-launcher run.
		UE_LOG(LogTemp, Warning,
			TEXT("[TwinVisualModel %s] pak/AssetModule row has no asset_module_asset_id — cannot mount. Path='%s'."),
			*OwnerTwinId, *AssetInfo.AssetPath);
		OnVisualModelLoadFailed.Broadcast();
		return false;
	}

	UTurboTwinAssetMountSubsystem* MountSubsystem = GetMountSubsystem();
	if (!MountSubsystem)
	{
		UE_LOG(LogTemp, Error,
			TEXT("[TwinVisualModel %s] UTurboTwinAssetMountSubsystem unavailable — pak load aborted (asset_id=%lld)"),
			*OwnerTwinId, AssetInfo.AssetModuleAssetId);
		OnVisualModelLoadFailed.Broadcast();
		return false;
	}

	// Show (or refresh) the download bounds box. When the load queue is active
	// this already happened at enqueue time (greyed); the repeat call just
	// re-reads possibly-fresher bounds onto the existing box.
	ShowDownloadBoundsBox(AssetInfo);

	PendingPakAssetId = AssetInfo.AssetModuleAssetId;

	UE_LOG(LogTemp, Log,
		TEXT("[TwinVisualModel %s] Requesting %s rendition (asset_id=%lld, path='%s')"),
		*OwnerTwinId, *AssetInfo.Format, AssetInfo.AssetModuleAssetId, *AssetInfo.AssetPath);

	TWeakObjectPtr<UTwinVisualModelComponent> WeakThis(this);
	const FVisualAssetInfo CapturedInfo = AssetInfo;
	const FString DispatchKey = LoadedVisualKey;

	// A tileset rendition is streamed, not downloaded and mounted: the tileset
	// actor is spawned under the twin and handed over when its first view has
	// loaded. Every answer broadcasts exactly once, because the load queue
	// frees this twin's slot on the broadcast.
	// One tileset actor per twin, each with its own tile cache, and a
	// hidden twin's tileset keeps streaming. Fine for tens of tiled twins; for
	// thousands, set SuspendUpdate on the tileset of a far or hidden twin, or
	// share one tileset between the twins of an asset.
	if (TurboTwinTileset::IsFormat(AssetInfo.Format))
	{
		TurboTwinTileset::FRequest Request;
		Request.AssetId = AssetInfo.AssetModuleAssetId;
		Request.AttachParent = GetOwner();
		Request.RelativeTransform = ResolveEffectiveCorrection(AssetInfo);
		Request.bGround = false; // a twin's model is a click target, never ground

		// Load can answer before it returns. It then returns null, which is
		// what the callback left in TilesetLoad.
		TilesetLoad = TurboTwinTileset::Load(Request,
			[WeakThis, CapturedInfo](AActor* Tileset, const FString& Error)
			{
				UTwinVisualModelComponent* Self = WeakThis.Get();
				if (!Self)
				{
					// The component is gone, so nobody takes the tileset that
					// was handed over.
					if (Tileset)
					{
						Tileset->Destroy();
					}
					return;
				}

				// The load is over: empty the member first, so a broadcast
				// handler that tears this visual down finds no load to cancel.
				// Dropping the handle inside the callback is allowed.
				Self->TilesetLoad.Reset();
				Self->PendingPakAssetId = -1;

				if (!Tileset)
				{
					// A permanent failure was noted on the way (OpenTileset, or a root that
					// failed twice), so this walks on to the next format; a transient one keeps the proxy.
					Self->HandleStoreLoadFailed(CapturedInfo, Error);
					return;
				}

				Self->DestroyPakProxyActor(/*bLoaded=*/true);
				Self->VisualModelActor = Tileset;

				// Read the correction again: HandleRenditionCorrectionChanged
				// only moves VisualModelActor, so an edit made during the wait
				// would be lost otherwise.
				const FTransform Correction = Self->ResolveEffectiveCorrection(CapturedInfo);
				Tileset->SetActorRelativeTransform(Correction);

				UE_LOG(LogTemp, Log,
					TEXT("[TwinVisualModel %s] Attached streamed tileset (asset_id=%lld, scale=%s)"),
					*Self->GetOwnerTwinId(), (long long)CapturedInfo.AssetModuleAssetId, *Correction.GetScale3D().ToString());

				Self->OnVisualModelLoaded.Broadcast();
			});
		return true;
	}

	FOnAssetMountReady OnReady =
		FOnAssetMountReady::CreateLambda([WeakThis, CapturedInfo, DispatchKey](bool bSuccess, const FString& Error)
		{
			UTwinVisualModelComponent* Self = WeakThis.Get();
			if (!Self)
			{
				// Component went away while the mount was in flight. The
				// subsystem retains the mount; another consumer (or the next
				// spawn of this twin) can pick it up.
				return;
			}

			if (!bSuccess)
			{
				// A load torn down since (version event) is not this twin's failure any more.
				if (Self->LoadedVisualKey == DispatchKey)
				{
					Self->HandleStoreLoadFailed(CapturedInfo, Error);
				}
				return;
			}

			// A decoded point cloud file or an opened USD stage goes straight to the shared spawn path.
			const bool bPointCloud = TurboTwinPointCloud::IsFileFormat(CapturedInfo.Format);
			if (bPointCloud || UTurboTwinAssetMountSubsystem::IsUsdFormat(CapturedInfo.Format))
			{
				Self->PendingPakAssetId = -1;
				UTurboTwinAssetMountSubsystem* Mount = Self->GetMountSubsystem();
				FUSDMeshData MeshData;
				const int64 Id = CapturedInfo.AssetModuleAssetId;
				if (Mount && (bPointCloud ? Mount->GetLoadedPointCloud(Id, MeshData) : Mount->GetLoadedUsdMeshes(Id, CapturedInfo.Format, MeshData)))
				{
					Self->DestroyPakProxyActor(/*bLoaded=*/true);
					Self->AttachFromCookedManifestData(CapturedInfo, MeshData);
				}
				else
				{
					Self->OnVisualModelLoadFailed.Broadcast();
				}
				return;
			}

			// An imported glb/gltf: the same spawn path, which applies the rendition correction.
			if (TurboTwinGltf::IsFormat(CapturedInfo.Format))
			{
				Self->PendingPakAssetId = -1;
				UTurboTwinAssetMountSubsystem* Mount = Self->GetMountSubsystem();
				FUSDMeshData MeshData;
				if (Mount && Mount->GetLoadedGltfMesh(CapturedInfo.AssetModuleAssetId, CapturedInfo.Format, MeshData))
				{
					Self->DestroyPakProxyActor(/*bLoaded=*/true);
					Self->AttachFromCookedManifestData(CapturedInfo, MeshData);
				}
				else
				{
					Self->OnVisualModelLoadFailed.Broadcast();
				}
				return;
			}

			// Pak is mounted. Asset-module paks come in two flavors:
			//  • actor-class pak (Cesium tileset / Niagara / Blueprint): an explicit
			//    twin_ue_class/model_ue_class names the AActor to spawn from the pak.
			//  • cooked-mesh pak (USDToNanite output): no actor class — load its
			//    CookedManifest through UCookedMeshCache, exactly like the local
			//    CookedPak path. This is the default when no UeClass row is set.
			FString PakActorClass, PakDtmi;
			if (Self->ResolvePakActorClass(PakActorClass, PakDtmi))
			{
				Self->DestroyPakProxyActor(/*bLoaded=*/true);
				Self->SpawnPakRealActor(CapturedInfo);
			}
			else
			{
				// Async: keep the bounds proxy up until the manifest resolves.
				Self->LoadCookedMeshFromMountedPak(CapturedInfo);
			}
			Self->PendingPakAssetId = -1;
		});

	if (TurboTwinPointCloud::IsFileFormat(AssetInfo.Format))
	{
		MountSubsystem->RequestPointCloud(AssetInfo.AssetModuleAssetId, AssetInfo.Format, MoveTemp(OnReady));
	}
	else if (UTurboTwinAssetMountSubsystem::IsUsdFormat(AssetInfo.Format))
	{
		MountSubsystem->RequestUsdMeshes(AssetInfo.AssetModuleAssetId, AssetInfo.Format, MoveTemp(OnReady));
	}
	else if (TurboTwinGltf::IsFormat(AssetInfo.Format))
	{
		MountSubsystem->RequestGltfMesh(AssetInfo.AssetModuleAssetId, AssetInfo.Format, MoveTemp(OnReady));
	}
	else
	{
		MountSubsystem->RequestMount(AssetInfo.AssetModuleAssetId, MoveTemp(OnReady));
	}

	return true;
}

void UTwinVisualModelComponent::HandleStoreLoadFailed(const FVisualAssetInfo& AssetInfo, const FString& Error)
{
	PendingPakAssetId = -1;

	// A permanent failure was noted already (ResolveInFlight, or the cooked-manifest
	// callback), so a resolve now names the next format. A transient one was not, and
	// resolves to the same key: the proxy stays until the asset's version changes.
	// A twin that fell back (say pak to laz) moves back up when the failed pak gets a
	// new version: the failure is noted per version, and HandleAssetVersionChanged
	// re-resolves on a version event of any format of the bound asset.
	const FVisualAssetInfo Next = ResolveVisualAsset();
	const bool bFallback = Next.IsValid() && ComputeVisualKey(Next) != LoadedVisualKey;

	const FString Tail = bFallback
		? FString::Printf(TEXT("Trying '%s' next."), *Next.Format)
		: FString(TEXT("No other format to try, proxy actor kept in place."));
	UE_LOG(LogTemp, Warning,
		TEXT("[TwinVisualModel %s] %s load failed (asset_id=%lld): %s. %s"),
		*GetOwnerTwinId(), *AssetInfo.Format, AssetInfo.AssetModuleAssetId, *Error, *Tail);

	// Frees the load-queue slot and marks the bounds box failed.
	OnVisualModelLoadFailed.Broadcast();

	// Next tick, as HandleAssetVersionChanged does: this can run inside the load
	// queue's dispatch. RefreshVisualIfStale sees the new key, tears down and reloads.
	if (bFallback)
	{
		if (UWorld* World = GetWorld())
		{
			ReloadTimerHandle = World->GetTimerManager().SetTimerForNextTick(
				this, &UTwinVisualModelComponent::RefreshVisualIfStale);
		}
	}
	else
	{
		// Nothing left: record the empty resolve, so a later sweep matches it and keeps
		// the proxy. ResolvedAssetModuleAssetId/Format stay, so a new version of the
		// failed format still reaches HandleAssetVersionChanged and retries it.
		LoadedVisualKey = ComputeVisualKey(Next);
	}
}

bool UTwinVisualModelComponent::ResolveOwnerModelColor(FLinearColor& OutColor) const
{
	// Neutral fallback used until the twin's DTMI (core DigitalTwin row) is cached.
	OutColor = FLinearColor(0.2f, 0.8f, 1.0f, 1.0f);
	if (UTTcDbConnection* CoreConn = FSTDBHelperUtilities::GetCoreConnection(GetOwnerConnectionName()))
	{
		if (CoreConn->Db && CoreConn->Db->DigitalTwin)
		{
			const FTTcDigitalTwinType TwinData = CoreConn->Db->DigitalTwin->TwinId->Find(GetOwnerTwinId());
			if (!TwinData.Dtmi.IsEmpty())
			{
				// Same per-model color the map icons use (webclient generateColorForModel parity).
				OutColor = FModelColor::Generate(
					TwinData.Dtmi, FModelColor::ResolveParentDtmi(TwinData.Dtmi), /*bDark=*/ true).Bg;
				return true;
			}
		}
	}
	return false;
}

void UTwinVisualModelComponent::ShowDownloadBoundsBox(const FVisualAssetInfo& AssetInfo)
{
	const FString OwnerTwinId = GetOwnerTwinId();
	UTurboTwinAssetMountSubsystem* MountSubsystem = GetMountSubsystem();

	// Read the real centimeter-unit AABB from the asset module's Asset row
	// (bounds_min_{x,y,z} / bounds_max_{x,y,z}, populated by `set_asset_bounds`
	// at cook time).
	// If the asset module subscription hasn't applied yet or the asset was
	// minted before the v2 pak pipeline (NULL bounds), fall back to a 1×1×1 m
	// placeholder cube so the user still sees an affordance.
	FVector BoundsMin, BoundsMax;
	// Proxy box only needs the scale component; the full correction (offset/
	// rotation) is applied to the real actor when it spawns.
	const FVector EffectiveScale = ResolveEffectiveCorrection(AssetInfo).GetScale3D();
	bool bPlaceholderBounds = false;
	if (MountSubsystem && MountSubsystem->TryGetBounds(AssetInfo.AssetModuleAssetId, BoundsMin, BoundsMax, AssetInfo.Format))
	{
		// Scale the native (cm) AABB by the asset's effective scale (the
		// rendition correction) so the preview box matches the scaled mesh
		// that replaces it.
		const FVector RawMin = BoundsMin, RawMax = BoundsMax;
		BoundsMin *= EffectiveScale;
		BoundsMax *= EffectiveScale;
		UE_LOG(LogTemp, Warning,
			TEXT("[TwinVisualModel %s] BOUNDS-DIAG read asset_id=%lld: Spacetime(cm) dims=%.1fx%.1fx%.1f; scale=%s -> proxy-box dims=%.1fx%.1fx%.1f cm"),
			*OwnerTwinId, (long long)AssetInfo.AssetModuleAssetId,
			RawMax.X - RawMin.X, RawMax.Y - RawMin.Y, RawMax.Z - RawMin.Z,
			*EffectiveScale.ToString(),
			BoundsMax.X - BoundsMin.X, BoundsMax.Y - BoundsMin.Y, BoundsMax.Z - BoundsMin.Z);
	}
	else
	{
		// No bounds in Spacetime (asset has no .bounds.json, or the subscription hasn't
		// applied yet) — show a 1m placeholder cube, left UNSCALED: we don't know
		// the real size, so scaling it would just produce a misleading giant cube.
		const FVector PlaceholderHalfExtent(50.0, 50.0, 50.0);
		BoundsMin = -PlaceholderHalfExtent;
		BoundsMax =  PlaceholderHalfExtent;
		UE_LOG(LogTemp, Verbose,
			TEXT("[TwinVisualModel %s] Asset.bounds_* not available for asset_id=%lld — using 1m placeholder cube (upload a .bounds.json for a real bounds preview)."),
			*OwnerTwinId, AssetInfo.AssetModuleAssetId);
		bPlaceholderBounds = true;
	}
	PendingPakScale = EffectiveScale;

	// One box implementation for twins and surfaces (UDownloadBoundsBoxComponent).
	// A repeat call (enqueue, then dispatch) re-specs the same box with possibly
	// fresher bounds, and Show() clears the waiting look.
	AActor* Owner = GetOwner();
	if (!Owner)
	{
		return;
	}
	if (!DownloadBox)
	{
		DownloadBox = NewObject<UDownloadBoundsBoxComponent>(Owner);
		DownloadBox->RegisterComponent();
		// Any load failure while the box is up leaves it in the "not loaded" look.
		OnVisualModelLoadFailed.AddUniqueDynamic(this, &UTwinVisualModelComponent::HandleOwnLoadFailed);
	}
	FLinearColor BoxColor;
	const bool bColorResolved = ResolveOwnerModelColor(BoxColor);
	DownloadBox->Show(BoundsMin, BoundsMax, AssetInfo.AssetModuleAssetId, BoxColor);
	if (bPlaceholderBounds)
	{
		DownloadBox->SetPlaceholderBounds(EffectiveScale);
	}
	if (!bColorResolved)
	{
		// The twin's DTMI row can land after the box spawns; retint once it does.
		TWeakObjectPtr<UTwinVisualModelComponent> WeakThis(this);
		DownloadBox->SetColorResolver([WeakThis](FLinearColor& OutColor)
		{
			const UTwinVisualModelComponent* Self = WeakThis.Get();
			return Self && Self->ResolveOwnerModelColor(OutColor);
		});
	}
}

void UTwinVisualModelComponent::DestroyPakProxyActor(bool bLoaded)
{
	if (DownloadBox)
	{
		if (bLoaded)
		{
			DownloadBox->FinishLoaded(); // dissolves over the real model, then hides
		}
		else
		{
			DownloadBox->Hide();
		}
	}

	// Legacy: tear down the old solid-cube proxy actor if one was ever spawned.
	if (PakProxyActor && IsValid(PakProxyActor))
	{
		PakProxyActor->Destroy();
	}
	PakProxyActor = nullptr;
}

void UTwinVisualModelComponent::HandleOwnLoadFailed()
{
	if (DownloadBox && DownloadBox->IsShowing())
	{
		DownloadBox->MarkFailed();
	}
}

void UTwinVisualModelComponent::HandleOwnLoadSettled()
{
	bLoadSettled = true;
}

bool UTwinVisualModelComponent::ResolvePakActorClass(FString& OutClassPath, FString& OutDtmi) const
{
	const FString OwnerTwinId = GetOwnerTwinId();
	UTTcDbConnection* CoreConn = FSTDBHelperUtilities::GetCoreConnection(GetOwnerConnectionName());
	if (!CoreConn || !CoreConn->Db)
	{
		return false;
	}

	FString ClassPath;
	FString Dtmi;

	// Priority: per-twin twin_ue_class, then per-model model_ue_class (via DTMI) —
	// the same order UTurboTwinSubsystem::ResolveTwinActorClass uses for the twin
	// container class, but here the result is a generic AActor loaded from the pak.
	if (CoreConn->Db->TwinUeClass && !OwnerTwinId.IsEmpty())
	{
		FTTcTwinUeClassType TwinRow = CoreConn->Db->TwinUeClass->TwinId->Find(OwnerTwinId);
		if (!TwinRow.TwinId.IsEmpty())
		{
			ClassPath = TwinRow.ClassPath;
		}
	}

	if (CoreConn->Db->DigitalTwin && !OwnerTwinId.IsEmpty())
	{
		FTTcDigitalTwinType TwinData = CoreConn->Db->DigitalTwin->TwinId->Find(OwnerTwinId);
		if (!TwinData.TwinId.IsEmpty())
		{
			Dtmi = TwinData.Dtmi;
		}
	}

	if (ClassPath.IsEmpty() && CoreConn->Db->ModelUeClass && !Dtmi.IsEmpty())
	{
		FTTcModelUeClassType ModelRow = CoreConn->Db->ModelUeClass->Dtmi->Find(Dtmi);
		if (!ModelRow.Dtmi.IsEmpty())
		{
			ClassPath = ModelRow.ClassPath;
		}
	}

	OutDtmi = Dtmi;
	if (ClassPath.IsEmpty())
	{
		return false;
	}
	OutClassPath = ClassPath;
	return true;
}

void UTwinVisualModelComponent::LoadCookedMeshFromMountedPak(const FVisualAssetInfo& AssetInfo)
{
	const FString OwnerTwinId = GetOwnerTwinId();

	UTurboTwinAssetMountSubsystem* MountSubsystem = GetMountSubsystem();

	FString RootPath;
	if (!MountSubsystem || !MountSubsystem->GetMountedPakRootPath(AssetInfo.AssetModuleAssetId, RootPath))
	{
		UE_LOG(LogTemp, Warning,
			TEXT("[TwinVisualModel %s] Pak mounted but its UFS root is unknown (asset_id=%lld) — cannot load cooked mesh. Proxy left in place."),
			*OwnerTwinId, AssetInfo.AssetModuleAssetId);
		OnVisualModelLoadFailed.Broadcast();
		return;
	}

	UCookedMeshCache* Cache = GEngine ? GEngine->GetEngineSubsystem<UCookedMeshCache>() : nullptr;
	if (!Cache)
	{
		UE_LOG(LogTemp, Error,
			TEXT("[TwinVisualModel %s] CookedMeshCache subsystem unavailable — cannot load OnDemand cooked mesh (asset_id=%lld)."),
			*OwnerTwinId, AssetInfo.AssetModuleAssetId);
		OnVisualModelLoadFailed.Broadcast();
		return;
	}

	// The registered UFS root already points at <Models>/<stem>/<stem>/ (trailing
	// slash); the CookedManifest sits directly under it — same object naming the
	// local CookedPak path builds in TryLoadCookedStaticMesh.
	const FString ManifestPackage = RootPath / TEXT("CookedManifest");
	const FString ManifestObjPath = ManifestPackage + TEXT(".CookedManifest");

	UE_LOG(LogTemp, Log,
		TEXT("[TwinVisualModel %s] OnDemand pak mounted — loading cooked manifest %s (asset_id=%lld)"),
		*OwnerTwinId, *ManifestObjPath, AssetInfo.AssetModuleAssetId);

	TWeakObjectPtr<UTwinVisualModelComponent> WeakThis(this);
	const FVisualAssetInfo CapturedInfo = AssetInfo;
	const FString DispatchKey = LoadedVisualKey;
	Cache->BeginLoadManifest(ManifestObjPath,
		FOnCookedManifestLoaded::CreateLambda([WeakThis, CapturedInfo, DispatchKey](bool bOk, const FUSDMeshData& MeshData)
		{
			UTwinVisualModelComponent* Inner = WeakThis.Get();
			if (!Inner)
			{
				return;
			}
			if (bOk && MeshData.bIsValid)
			{
				Inner->DestroyPakProxyActor(/*bLoaded=*/true);
				Inner->AttachFromCookedManifestData(CapturedInfo, MeshData);
				return;
			}
			if (Inner->LoadedVisualKey != DispatchKey)
			{
				return; // torn down since: a version event already reloads this twin
			}
			if (UTurboTwinAssetMountSubsystem* Mount = Inner->GetMountSubsystem())
			{
				Mount->NoteLoadFailed(CapturedInfo.AssetModuleAssetId, CapturedInfo.Format);
			}
			Inner->HandleStoreLoadFailed(CapturedInfo,
				TEXT("pak mounted but its cooked manifest did not load (if this pak ships a spawnable actor, set its UE Actor Class)"));
		}));
}

void UTwinVisualModelComponent::SpawnPakRealActor(const FVisualAssetInfo& AssetInfo)
{
	const FString OwnerTwinId = GetOwnerTwinId();

	if (VisualModelActor)
	{
		// Another path beat us to it (e.g. re-entry). Nothing to do.
		return;
	}

	UWorld* World = GetWorld();
	AActor* Owner = GetOwner();
	if (!World || !Owner)
	{
		OnVisualModelLoadFailed.Broadcast();
		return;
	}

	// Resolve the actor class via twin_ue_class -> model_ue_class. The pak-spawned
	// class is a generic AActor (e.g. a Cesium tileset proxy, a Niagara FX, etc.)
	// loaded from the now-mounted pak; cooked-mesh paks (no UeClass row) take the
	// LoadCookedMeshFromMountedPak path instead and never reach here.
	FString ClassPath;
	FString Dtmi;
	if (!ResolvePakActorClass(ClassPath, Dtmi))
	{
		UE_LOG(LogTemp, Warning,
			TEXT("[TwinVisualModel %s] Pak mount succeeded but no twin_ue_class/model_ue_class row resolves the actor class (dtmi='%s', asset_id=%lld) — proxy left in place."),
			*OwnerTwinId, *Dtmi, AssetInfo.AssetModuleAssetId);
		OnVisualModelLoadFailed.Broadcast();
		return;
	}

	FSoftClassPath SoftClass(ClassPath);
	UClass* LoadedClass = SoftClass.TryLoadClass<AActor>();
	if (!LoadedClass)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("[TwinVisualModel %s] Pak mount succeeded but failed to load class '%s' from the mounted pak (asset_id=%lld)"),
			*OwnerTwinId, *ClassPath, AssetInfo.AssetModuleAssetId);
		OnVisualModelLoadFailed.Broadcast();
		return;
	}

	FActorSpawnParameters Params;
	Params.Owner = Owner;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	AActor* Spawned = World->SpawnActor<AActor>(LoadedClass, FTransform::Identity, Params);
	if (!Spawned)
	{
		UE_LOG(LogTemp, Error,
			TEXT("[TwinVisualModel %s] SpawnActor failed for class '%s' (asset_id=%lld)"),
			*OwnerTwinId, *ClassPath, AssetInfo.AssetModuleAssetId);
		OnVisualModelLoadFailed.Broadcast();
		return;
	}

	Spawned->AttachToActor(Owner, FAttachmentTransformRules::SnapToTargetNotIncludingScale);

	// Rendition correction (offset/rotation/scale) when set, else identity;
	// see ResolveEffectiveCorrection.
	const FTransform Correction = ResolveEffectiveCorrection(AssetInfo);
	Spawned->SetActorRelativeTransform(Correction);

	if (Owner->IsHidden())
	{
		Spawned->SetActorHiddenInGame(true);
	}


	VisualModelActor = Spawned;

	UE_LOG(LogTemp, Log,
		TEXT("[TwinVisualModel %s] Spawned pak-backed actor (class='%s', asset_id=%lld, scale=%s)"),
		*OwnerTwinId, *ClassPath, AssetInfo.AssetModuleAssetId, *Correction.GetScale3D().ToString());

	OnVisualModelLoaded.Broadcast();
}
