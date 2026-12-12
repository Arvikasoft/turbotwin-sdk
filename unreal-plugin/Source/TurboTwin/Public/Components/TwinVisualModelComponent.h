// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/EngineTypes.h"  // FTimerHandle (ResolveGateTimerHandle)
#include "USDMeshCacheTypes.h"
#include "ModuleBindings/Types/TTcVisualAssetSourceType.g.h"
#include "TwinVisualModelComponent.generated.h"

class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class UTextRenderComponent;

/** Delegate broadcast when a visual model has been loaded and attached. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnVisualModelLoaded);

/** Delegate broadcast when a visual model fails to load. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnVisualModelLoadFailed);

class UTurboTwinAssetMountSubsystem;

namespace TurboTwinTileset { class FLoad; }

/**
 * @brief Info about a resolved visual asset from Spacetime.
 */
USTRUCT(BlueprintType)
struct FVisualAssetInfo
{
	GENERATED_BODY()

	/** Relative asset path (e.g., "vehicles/truck") */
	UPROPERTY(BlueprintReadOnly, Category = "Visual Model")
	FString AssetPath;

	/** File format extension (e.g., "usd", "usdc") */
	UPROPERTY(BlueprintReadOnly, Category = "Visual Model")
	FString Format;

	/** Where the asset is sourced from (Disk vs AssetModule). */
	UPROPERTY(BlueprintReadOnly, Category = "Visual Model")
	ETTcVisualAssetSourceType AssetSource = ETTcVisualAssetSourceType::Disk;

	/**
	 * Asset module asset_id when @c AssetSource == AssetModule. -1 means unset
	 * (mirrors the Spacetime `Option<u64>` row column). Meaningful for every
	 * AssetModule row (pak, laz / las, 3dtiles).
	 */
	UPROPERTY(BlueprintReadOnly, Category = "Visual Model")
	int64 AssetModuleAssetId = -1;

	bool IsValid() const { return !AssetPath.IsEmpty(); }
};

/**
 * @brief Component that handles visual model loading for a twin actor.
 *
 * Dynamically added at runtime only when a twin has a visual asset association
 * in Spacetime. Handles Spacetime lookup, file resolution, USD cache interaction,
 * and mesh instancing.
 *
 * Reads TwinId and ConnectionName from the owning ATwinActor.
 */
UCLASS(ClassGroup=(TurboTwin), meta=(BlueprintSpawnableComponent))
class TURBOTWIN_API UTwinVisualModelComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTwinVisualModelComponent();

	/**
	 * Orchestrates visual model loading: settings check -> Spacetime resolve -> format dispatch.
	 * Safe to call multiple times — skips if a model is already loaded.
	 *
	 * When UTurboTwinVisualLoadQueueSubsystem is present and enabled, this stops
	 * after the resolve: the resolved asset is captured, the download bounds box
	 * appears for pak assets, and the component enqueues. The queue calls
	 * StartQueuedLoad() when its turn arrives (terrain first, biggest bounds
	 * first, one at a time).
	 */
	UFUNCTION(BlueprintCallable, Category = "Visual Model")
	void LoadVisualModel();

	/** Nothing left to wait for: never asked to load, no asset to load, or the
	 *  first load reached a terminal outcome (loaded, failed, unloadable). The
	 *  load bar's "twins ready" count reads this via ATwinActor::IsReady. */
	bool IsVisualSettled() const { return !bLoadRequested || bLoadSettled; }

	/** The resolve settled on no binding for the twin or its model, so the marker shows
	 *  the hollow pin (the Bevy viewer's `tt-noasset`). False until the first resolve has
	 *  run, so a twin never flashes hollow then filled. A binding to an asset this build
	 *  cannot load still counts as an asset. */
	bool HasNoVisualAsset() const
	{
		return bLoadSettled && LoadedVisualKey.IsEmpty() && UnloadableAssetId < 0 && !VisualModelActor;
	}

	/**
	 * Re-resolve this twin's visual asset and, if it no longer matches what is
	 * loaded, swap it live: tear the current visual down and load the new one.
	 *
	 * A no-op when the resolve lands on the same asset, format and version — so
	 * it is safe to call from row-event storms (a reconnect re-inserts every
	 * binding row) and safe to call speculatively on twins that were not the
	 * ones edited.
	 *
	 * Covers the webclient edits that used to need an app restart: changing a
	 * twin's or model's Visual Asset, clearing it, and publishing / reverting the
	 * bound asset's current version.
	 */
	UFUNCTION(BlueprintCallable, Category = "Visual Model")
	void RefreshVisualIfStale();

	/**
	 * Begin the actual load of the asset captured at enqueue time. Called ONLY by
	 * UTurboTwinVisualLoadQueueSubsystem when this component is dispatched: runs
	 * the normal LoadVisualAsset dispatch. Every terminal outcome broadcasts
	 * OnVisualModelLoaded / OnVisualModelLoadFailed — that broadcast is what
	 * advances the queue.
	 */
	void StartQueuedLoad();

	/**
	 * Queue priority: volume (cm³) of the queued asset's Spacetime AABB scaled by its
	 * effective correction. 0 when unknowable — disk assets, or bounds rows that
	 * haven't synced yet (the queue re-reads at every pop, so late bounds still
	 * sort right).
	 */
	double GetQueuedBoundsVolume() const;

	/** Get the spawned visual model actor (may be null if not yet loaded). */
	UFUNCTION(BlueprintPure, Category = "Visual Model")
	AActor* GetVisualModelActor() const { return VisualModelActor; }

	/** asset_module Asset.asset_id this twin's visual model resolved to, or -1 if
	 *  unresolved / the resolved asset is disk-sourced (no asset-module row).
	 *  Used by ATwinActor::UpdateMarkerAnchorOffset to look up the bound
	 *  mesh_section's AssetSceneNode entry, to anchor the marker on that node. */
	UFUNCTION(BlueprintPure, Category = "Visual Model")
	int64 GetResolvedAssetModuleAssetId() const { return ResolvedAssetModuleAssetId; }

	/** Rendition format resolved alongside GetResolvedAssetModuleAssetId() (e.g. "pak"). */
	UFUNCTION(BlueprintPure, Category = "Visual Model")
	FString GetResolvedAssetModuleFormat() const { return ResolvedAssetModuleFormat; }

	/** Resolve the model's map-icon color (FModelColor::Generate(dtmi).Bg), as used
	 *  by the download box and the load bar. Returns true + the real color when the
	 *  twin's DTMI is resolvable; false + a neutral fallback when it isn't cached yet. */
	bool ResolveOwnerModelColor(FLinearColor& OutColor) const;

	/**
	 * Whether this component performs its own terrain snapping after the model loads.
	 * When true, ATwinActor skips binding its built-in post-load ClampToTerrain so the
	 * two snap passes do not fight. Consumer subclasses that do their own placement
	 * (e.g. a manifest-driven snap) override this to return true.
	 */
	virtual bool ManagesOwnTerrainSnap() const { return false; }

	/** Fires when a visual model has been successfully loaded and attached. */
	UPROPERTY(BlueprintAssignable, Category = "Visual Model")
	FOnVisualModelLoaded OnVisualModelLoaded;

	/** Fires when a visual model fails to load. */
	UPROPERTY(BlueprintAssignable, Category = "Visual Model")
	FOnVisualModelLoadFailed OnVisualModelLoadFailed;

	/**
	 * Load path and format for a Disk binding's asset_path (the legacy on-disk USD).
	 * An extension-less path is "usd"; an embedded usd-family extension wins and comes
	 * off the path (LoadUSDAsset appends "." + Format). False for a non-usd path or a
	 * format @p FormatPriority doesn't allow. Pure, so the rule can be tested directly.
	 */
	static bool ResolveDiskBinding(const FString& BindingPath, const TArray<FString>& FormatPriority,
		FString& OutLoadPath, FString& OutFormat);

protected:
	virtual void OnRegister() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/**
	 * Resolve visual asset info from the Spacetime binding tables.
	 * Priority: twin_asset_binding (by TwinId) -> model_asset_binding (by DTMI) -> empty.
	 */
	virtual FVisualAssetInfo ResolveVisualAsset() const;

	/**
	 * Dispatch loading based on asset format. Override to add new format support.
	 * @return true if loading was initiated
	 */
	virtual bool LoadVisualAsset(const FVisualAssetInfo& AssetInfo);

	/**
	 * Load a USD-format visual asset via UUSDMeshCache.
	 * @return true if loading was initiated or completed from cache
	 */
	bool LoadUSDAsset(const FVisualAssetInfo& AssetInfo);

	/**
	 * @brief Load a rendition from the asset store via the asset-module mount subsystem.
	 *
	 * Spawns a placeholder bounds-proxy actor immediately and asks the
	 * UTurboTwinAssetMountSubsystem to ensure the file is downloaded and made
	 * usable: a pak mounted, a laz/las decoded. On the subsystem callback the
	 * proxy is destroyed and the real visual spawned: a pak's actor class via
	 * twin_ue_class / model_ue_class or its cooked manifest, or the decoded cloud.
	 *
	 * A 3dtiles rendition is not downloaded: TurboTwinTileset::Load streams it
	 * as a tileset actor under the twin, and that actor becomes the visual when
	 * its first view has loaded.
	 *
	 * Only valid when @c AssetInfo.AssetSource == AssetModule and
	 * @c AssetInfo.AssetModuleAssetId is set.
	 *
	 * @param AssetInfo Resolved visual-asset info with store source data.
	 * @return true when the request was dispatched (or the proxy was
	 *         spawned awaiting subscription data), false on a hard failure
	 *         (missing GameInstance / subsystem).
	 */
	bool LoadStoreRendition(const FVisualAssetInfo& AssetInfo);

	/**
	 * Try to resolve AssetInfo.AssetPath as a pre-cooked UStaticMesh under the
	 * configured CookedMeshPackageRoot. On success, spawns and attaches the
	 * visual instance and returns true. Returns false
	 * (without logging as an error) when the feature is disabled or the package
	 * cannot be resolved, letting the USD fallback run.
	 */
	bool TryLoadCookedStaticMesh(const FVisualAssetInfo& AssetInfo);

	/**
	 * Manifest branch of the CookedPak path. Spawns ATwinAssetActor from
	 * per-prim entries that were async-resolved into FUSDMeshData by
	 * UCookedMeshCache. Same code shape downstream as the USD runtime path.
	 */
	bool AttachFromCookedManifestData(const FVisualAssetInfo& AssetInfo, const FUSDMeshData& MeshData);

	/** Called when USD mesh cache has finished loading mesh data. */
	void OnUSDMeshReady(const FUSDMeshData& MeshData);

private:
	/**
	 * Shared spawn-and-attach logic for the cooked path. Spawns an
	 * ATwinAssetActor from manifest-derived FUSDMeshData, attaches it
	 * to the owning twin, and broadcasts
	 * OnVisualModelLoaded. Snap tooling relies on the visual being a
	 * separate child actor, so this is the only supported attach path.
	 */
	bool SpawnCookedVisualInstance(const FUSDMeshData& MeshData, const FTransform& Correction, const FString& LogContext, const FVisualAssetInfo* AssetInfo = nullptr);

	/**
	 * Spawn the manifest's payload actor classes attached
	 * to the owning twin, next to the mesh instance actor. Runs the full gate
	 * chain first — project setting, asset `payload` marker (or local export),
	 * IsChildOf(ATwinPayloadActor) — and logs every refusal. Spawned payloads
	 * are destroyed in EndPlay BEFORE the pak refcount releases.
	 */
	void SpawnPayloadActors(const FUSDMeshData& MeshData, AActor* InstanceActor, const FVisualAssetInfo* AssetInfo);

	/** Payload actors spawned for this twin (destroyed before pak release). */
	UPROPERTY(Transient)
	TArray<TObjectPtr<AActor>> SpawnedPayloadActors;

	/** Declarative DoF driver for this twin's animated instance:
	 *  maps twin_dof_link rows onto the spawned clips.
	 *  Created only when the instance reports DoF clips; shut down in EndPlay
	 *  before the instance actor dies. */
	UPROPERTY(Transient)
	TObjectPtr<class UTwinDofDriver> DofDriver;

	/** The game instance's asset mount subsystem, or null before world/game
	 *  instance exist. The single copy of a lookup this file needs a lot. */
	UTurboTwinAssetMountSubsystem* GetMountSubsystem() const;

	/**
	 * Effective correction transform for a resolved asset, applied as the
	 * visual actor's relative transform: the rendition's full correction
	 * (offset/rotation/scale, converted to UE frame by
	 * UTurboTwinAssetMountSubsystem::TryGetRenditionCorrection) when the
	 * AssetModule rendition carries a non-identity one, else identity — the
	 * binding rows carry no scale of their own.
	 */
	FTransform ResolveEffectiveCorrection(const FVisualAssetInfo& AssetInfo) const;

	/**
	 * Destroy everything this component built for the currently-loaded asset —
	 * visual actor, DoF driver, payload actors, download proxy, queue slot, pak
	 * refcount — and clear LoadedVisualKey so LoadVisualModel will run again.
	 *
	 * Shared by EndPlay and the live-swap path. Deliberately does NOT clear
	 * ResolvedAssetModuleAssetId / ResolvedAssetModuleFormat: the version-changed
	 * handler still needs them to recognise its own asset after teardown, and the
	 * next load overwrites them.
	 */
	void TeardownVisual();

	/**
	 * Identity of a resolved visual: asset, format, path and — for asset-module
	 * assets — the rendition's current version id. Two resolves that produce the
	 * same key would spawn the same thing, so RefreshVisualIfStale can compare
	 * keys instead of re-loading blindly.
	 */
	FString ComputeVisualKey(const FVisualAssetInfo& AssetInfo) const;

	/** Key of the asset LoadVisualModel last dispatched (empty when nothing is
	 *  loaded or in flight). Set at dispatch, not at completion, so a resolve
	 *  that arrives mid-load doesn't start a second one. */
	FString LoadedVisualKey;

	/** Bound to UTurboTwinAssetMountSubsystem::OnAssetVersionChanged once the
	 *  asset-module identity resolves; tears down immediately and reloads next
	 *  tick (the mount subsystem unmounts the stale pak on that reload, which is
	 *  only safe after every sibling twin has torn down too). Another format of
	 *  the same asset only schedules RefreshVisualIfStale, which swaps when that
	 *  rendition now wins the format order. */
	void HandleAssetVersionChanged(int64 AssetId, const FString& Format);

	/** Handle for the OnAssetVersionChanged binding above. */
	FDelegateHandle AssetVersionChangedHandle;

	/** Next-tick timer that runs the deferred half of a live swap. */
	FTimerHandle ReloadTimerHandle;

	/** Re-applies a changed rendition correction to the live visual (bound to
	 *  UTurboTwinAssetMountSubsystem::OnRenditionCorrectionChanged once the
	 *  asset-module identity resolves; unbound in EndPlay). The UE side of the
	 *  bevy client's reapply_dirty_corrections hot-reload. */
	void HandleRenditionCorrectionChanged(int64 AssetId, const FString& Format);

	/** Handle for the OnRenditionCorrectionChanged binding above. */
	FDelegateHandle RenditionCorrectionChangedHandle;

	/** Helper: get TwinId from owning ATwinActor. */
	FString GetOwnerTwinId() const;

	/** Helper: get ConnectionName from owning ATwinActor. */
	FString GetOwnerConnectionName() const;

	/** The spawned visual model actor (attached to owning twin actor). */
	UPROPERTY(VisibleAnywhere, Category = "Visual Model")
	TObjectPtr<AActor> VisualModelActor;

	/** Cached resolve of the asset-module identity behind VisualModelActor, if any
	 *  (see GetResolvedAssetModuleAssetId). -1 when unresolved or disk-sourced. */
	int64 ResolvedAssetModuleAssetId = -1;

	/** Format string paired with ResolvedAssetModuleAssetId (e.g. "pak"). */
	FString ResolvedAssetModuleFormat;

	/** Set while a cooked async load is outstanding so re-entry into LoadVisualModel
	 *  doesn't kick off a second load on top. */
	bool bAsyncCookedLoadInFlight = false;

	/** Stem we acquired from UTurboTwinPakRuntime, or empty if we don't currently
	 *  hold a pak refcount. Set on successful AcquirePakForStem; cleared on
	 *  release (either from a manifest-load failure or from EndPlay). */
	FString AcquiredPakStem;

	/**
	 * @brief Resolve and spawn the real pak-backed actor after mount succeeds.
	 *
	 * Resolves the actor class via twin_ue_class -> model_ue_class lookup, then
	 * spawns it attached to the owning twin and stores it as VisualModelActor.
	 * Falls back to logging + a Broadcast on OnVisualModelLoadFailed when no
	 * class can be resolved (e.g. the now-mounted pak doesn't contain the
	 * Blueprint, or no UeClass row exists).
	 *
	 * @param AssetInfo Visual-asset info used for the original LoadStoreRendition call.
	 */
	void SpawnPakRealActor(const FVisualAssetInfo& AssetInfo);

	/** The load of a 3dtiles rendition, from LoadStoreRendition until its tileset
	 *  becomes VisualModelActor or the load fails; null otherwise. TeardownVisual
	 *  cancels it, which also destroys a tileset that was not handed over yet. */
	TSharedPtr<TurboTwinTileset::FLoad> TilesetLoad;

	/**
	 * @brief Resolve the pak-backed actor class from twin_ue_class -> model_ue_class.
	 *
	 * Shared by SpawnPakRealActor and the OnDemand mount callback, which uses it to
	 * decide between the actor-class pak path and the cooked-mesh pak path.
	 *
	 * @param OutClassPath On success, the resolved actor class soft path.
	 * @param OutDtmi      Filled with the twin's DTMI (for diagnostics) when resolved.
	 * @return             True when an explicit UeClass row names an actor class.
	 */
	bool ResolvePakActorClass(FString& OutClassPath, FString& OutDtmi) const;

	/**
	 * @brief Load a cooked-mesh pak that was downloaded + mounted via the asset module.
	 *
	 * The OnDemand counterpart of TryLoadCookedStaticMesh's manifest branch: the pak
	 * is already mounted by UTurboTwinAssetMountSubsystem, so this builds the
	 * CookedManifest object path from the pak's registered UFS root, streams it
	 * through UCookedMeshCache, and attaches via AttachFromCookedManifestData. Used
	 * when a pak/AssetModule asset has no configured UE actor class (i.e. it's a
	 * USDToNanite cooked-mesh pak, not an actor pak).
	 *
	 * @param AssetInfo Visual-asset info from the original LoadStoreRendition call.
	 */
	void LoadCookedMeshFromMountedPak(const FVisualAssetInfo& AssetInfo);

	/**
	 * @brief Retire the download bounds box (dissolving it when bLoaded) and any legacy proxy actor.
	 *
	 * Safe to call when @c PakProxyActor is null.
	 */
	void DestroyPakProxyActor(bool bLoaded = false);

	/** Bound to OnVisualModelLoadFailed: a failure while the download box is up
	 *  leaves it in the "not loaded" look. */
	UFUNCTION()
	void HandleOwnLoadFailed();

	/** Bound to both completion delegates: latches bLoadSettled for IsVisualSettled. */
	UFUNCTION()
	void HandleOwnLoadSettled();

	/** LoadVisualModel has been called at least once. */
	bool bLoadRequested = false;

	/** The first load reached a terminal outcome, or there was nothing to load. */
	bool bLoadSettled = false;

	/** Asset id we requested mount for in LoadStoreRendition, or -1 if none in flight. */
	int64 PendingPakAssetId = -1;

	/** A store rendition failed to load: broadcast the failure and, when a permanent failure
	 *  was noted (NoteLoadFailed) and another format is loadable, resolve again next tick. */
	void HandleStoreLoadFailed(const FVisualAssetInfo& AssetInfo, const FString& Error);

	/** Placeholder proxy actor spawned while the pak download is pending. */
	UPROPERTY(Transient)
	TObjectPtr<AActor> PakProxyActor;

	/** Download bounds box, shared with surfaces (UDownloadBoundsBoxComponent).
	 *  Created by the first ShowDownloadBoundsBox; retired by DestroyPakProxyActor. */
	UPROPERTY(Transient)
	TObjectPtr<class UDownloadBoundsBoxComponent> DownloadBox;

	/** Effective (possibly per-axis) scale of the pending pak asset: scales the
	 *  download box, including its late bounds re-read (the one-shot TryGetBounds
	 *  races the asset-module subscription). Sourced from
	 *  ResolveEffectiveCorrection (rendition correction, legacy fallback). */
	FVector PendingPakScale = FVector::OneVector;

	/** Bounded-wait budget for the resolve gate:
	 *  LoadVisualModel defers its one-shot ResolveVisualAsset while an
	 *  asset connection exists but its table subscription (which carries the
	 *  rendition_preference priority row + pak rendition rows) hasn't applied
	 *  yet. 20 × 0.5 s ≈ 10 s, mirroring the mount subsystem's resolve retry;
	 *  on exhaustion the resolve proceeds with the compiled default order. */
	int32 ResolveGateAttemptsRemaining = 20;

	/** Timer driving the resolve-gate retry. UObject-bound (auto-invalidated on
	 *  destroy); also cleared in EndPlay. */
	FTimerHandle ResolveGateTimerHandle;

	/** Resolved asset captured by LoadVisualModel for the queued dispatch
	 *  (StartQueuedLoad / GetQueuedBoundsVolume). Only meaningful while queued. */
	FVisualAssetInfo QueuedAssetInfo;

	/**
	 * Read the asset's scaled AABB from Spacetime (1m placeholder when not synced yet)
	 * and show the download bounds box for it. Extracted from LoadStoreRendition so the
	 * box can appear at ENQUEUE time, before any download starts. Safe to call
	 * again at dispatch: the box spawn is guarded, and a fresher bounds read just
	 * resizes it.
	 */
	void ShowDownloadBoundsBox(const FVisualAssetInfo& AssetInfo);

	/** Set by ResolveVisualAsset when a binding names an asset that has no rendition
	 *  UE can load (-1 otherwise), so LoadVisualModel can tell the load bar. */
	mutable int64 UnloadableAssetId = -1;
};
