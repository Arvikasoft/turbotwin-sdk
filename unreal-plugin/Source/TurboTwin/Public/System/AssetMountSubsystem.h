// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Templates/Function.h"  // TFunctionRef (ChooseStoreFormat)
#include "Types/Builtins.h"  // FSpacetimeDBIdentity (delegate parameter type)
// FTTaSubscriptionEventContext — by-value dynamic-delegate parameter, so the
// full generated client header is required (UHT can't forward-declare it).
#include "ModuleBindings/TTaSpacetimeDBClient.g.h"
#include "USDMeshCacheTypes.h"  // FUSDMeshData, held by value in the GltfMeshes UPROPERTY
#include "AssetMountSubsystem.generated.h"

class UTTaDbConnection;

/** Shared by AssetMountSubsystem.cpp, AssetMountRenditionFolder.cpp and AssetMountGltf.cpp. */
DECLARE_LOG_CATEGORY_EXTERN(LogTurboTwinAssetMount, Log, All);

/**
 * @brief Callback fired when a RequestMount, RequestPointCloud, RequestRenditionFile or RequestUsdMeshes call completes.
 *
 * @param bSuccess True when the pak is on disk and mounted, the point cloud
 *                 is on disk, hash-verified and decoded, or the rendition file
 *                 is on disk and hash-verified, or the USD stage holds meshes.
 *                 False on any failure (lookup miss, download error, hash
 *                 mismatch after retry, mount or decode failure).
 * @param Error    Empty on success; human-readable error string on failure.
 *                 Safe to forward to UE_LOG / UI without further formatting.
 */
DECLARE_DELEGATE_TwoParams(FOnAssetMountReady, bool /*bSuccess*/, const FString& /*Error*/);

/**
 * @brief Fires after any asset_scene_node insert/update applies to the local cache.
 *
 * Parameterless by design: OnUpdate fires per PK'd row, but every consumer of
 * this table (TryResolveMeshSectionOffset) reads it via Iter/index lookups
 * anyway, so listeners just re-resolve rather than being told which asset or
 * node changed. Lets ATwinActor::UpdateMarkerAnchorOffset react to scene-node
 * rows that land after the twin's visual model already anchored the tag on
 * mesh bounds alone.
 */
DECLARE_MULTICAST_DELEGATE(FOnAssetSceneNodesReady);

/**
 * @brief Fires when a my_asset_rendition row's correction transform changes.
 *
 * Carries the (AssetId, Format) of the changed rendition so already-spawned
 * visuals can re-read TryGetRenditionCorrection and re-apply live, mirroring
 * the bevy client's reapply_dirty_corrections. Only fires when a correction_*
 * column actually differs: rendition rows also update for version publishes
 * and bounds writes, which are noise here.
 */
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnRenditionCorrectionChanged, int64 /*AssetId*/, const FString& /*Format*/);

/**
 * @brief Fires when a my_asset_rendition row starts serving a DIFFERENT version.
 *
 * "Upload a new version" and "Make this version current" both land as one
 * `asset_rendition.current_version_id` write, so this single signal covers
 * both. Carries (AssetId, Format) so already-spawned visuals can drop what
 * they built from the old pak and re-resolve.
 *
 * Handlers MUST tear down synchronously and defer the reload by a tick: the
 * first reload's RequestMount unmounts the stale pak and evicts its packages,
 * which is only safe once every visual built from them is gone.
 */
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnAssetVersionChanged, int64 /*AssetId*/, const FString& /*Format*/);

/**
 * @brief Fires when the asset-module table subscription has applied, right
 *        after AreAssetTablesApplied() turns true.
 *
 * Lets a caller that needs my_asset rows (the startup-map level pak lookup)
 * wait for the snapshot instead of polling. Fires again after every
 * re-subscribe, so one-shot listeners remove themselves when it fires.
 */
DECLARE_MULTICAST_DELEGATE(FOnAssetTablesApplied);

/**
 * @brief Fires after my_asset or asset_metadata rows are inserted or updated,
 * or a rendition's current version moves.
 *
 * Lets a caller waiting for a pak asset to be published (the startup-map "no
 * level" screen watching for its level pak) re-run FindPakAssetIdByName
 * instead of polling. Parameterless, like FOnAssetSceneNodesReady: listeners
 * re-query. Coalesced to at most one broadcast per frame (a re-subscribe
 * re-inserts every row), and not armed at all while nothing is bound.
 */
DECLARE_MULTICAST_DELEGATE(FOnPakAssetRowsChanged);

class UTurboTwinAssetMountSubsystem;

/** bOk: TilesetUrl is a loopback URL that serves the asset's packed tileset; send RequestHeaders with every request. */
using FOnTurboTwinTilesetOpened = TFunction<void(bool bOk, const FString& TilesetUrl, const TMap<FString, FString>& RequestHeaders, const FString& Error)>;

/**
 * @brief Per-call waiter that correlates an async get_blob_download_url reply
 *        back to the asset (and download params) it was minted for.
 *
 * The generated procedure callback is a dynamic delegate carrying only
 * (Context, Result, bSuccess) — no asset id, and on a failure envelope no URL
 * to match against — so a single shared handler on the subsystem can't tell
 * which asset a reply belongs to. One lightweight waiter per in-flight presign
 * remembers that context and forwards the reply. Kept alive by the subsystem's
 * PresignWaiters map (a UPROPERTY) for the round-trip; the weak Owner makes a
 * reply that lands after the subsystem tears down a no-op.
 */
UCLASS()
class UTurboTwinBlobPresignWaiter : public UObject
{
	GENERATED_BODY()

public:
	/** asset_module Asset.asset_id this presign is for. */
	int64 AssetId = 0;
	/** AssetFile.blob_path — kept so a failed presign can be retried. */
	FString BlobPath;
	/** AssetFile.filename — supplies the cache leaf's extension. */
	FString Filename;
	/** AssetFile.hash (BLAKE3) — the cache leaf's content address. */
	FString ExpectedHash;
	/** AssetFile.size_bytes — the download integrity/progress size. */
	int64 ExpectedSize = 0;
	/** AssetMetadata(key="mount") JSON, forwarded to the mount step. */
	FString MountJson;
	/** Presign retries left after this call (see PresignAndDownload). */
	int32 AttemptsRemaining = 0;
	/** This presign re-mints after a 403 on a transfer retry (see DownloadPakDirect). */
	bool bRepresigned = false;
	/** Set for a sibling file of a RequestRenditionFolder staging: the reply goes to
	 *  HandleFolderPresignResult instead of the primary download. */
	FString FolderKey;
	/** Subsystem to forward the reply to; weak so a torn-down subsystem no-ops. */
	TWeakObjectPtr<UTurboTwinAssetMountSubsystem> Owner;
	/** Set for a read-URL mint of the tileset proxy: the reply goes here, not to the pak download chain. */
	TFunction<void(bool bOk, const FString& Url, double ExpiresInSeconds)> ReadUrlDone;

	/** Bound to FTTaOnGetBlobDownloadUrlComplete; forwards to the subsystem. */
	UFUNCTION()
	void OnComplete(const FTTaProcedureEventContext& Context, const FString& Result, bool bSuccess);
};

/**
 * @brief On-demand asset-module pak mounting for runtime + PIE.
 *
 * Twin actors with @c format="pak" / @c source=AssetModule call
 * RequestMount(asset_id) on resolve. The subsystem resolves the pak rendition
 * client-side from its own asset-module Spacetime subscription —
 * @c (asset_id, "pak") -> AssetRendition -> current AssetVersion -> primary
 * AssetFile — reads @c AssetFile.download_url (or, on deployments where it is
 * intentionally unset, mints a fresh read presign on demand via
 * @c get_blob_download_url — see PresignAndDownload) plus the
 * @c AssetMetadata(key="mount") JSON, downloads the whole-file pak straight
 * from Azure Blob Storage into
 * @c {ProjectSavedDir}/TurboTwin/PakCache/{asset_id}/, and calls
 * FTurboTwinPakLoader::MountSinglePak. The launcher is NOT required to be
 * running (UE-pak direct-download switch). Asset-module paks are stored
 * whole-file, exactly like the glb/thumbnail renditions.
 *
 * Legacy fallback: an AssetFile with no @c download_url but @c chunk_count>0
 * (a pak uploaded before the switch) is still served through the local
 * launcher's @c /asset/download endpoint, which reassembles its chunks. That
 * path DOES require the launcher to be running.
 *
 * UGameInstanceSubsystem lifetime: available in PIE and packaged builds.
 * A new GameInstance (PIE restart, packaged play session) yields a fresh
 * subsystem; mount state from the underlying FTurboTwinPakLoader persists
 * for the life of the engine, but the InFlight registry is intentionally
 * scoped to the GameInstance.
 *
 * Idempotency / dedup: concurrent RequestMount calls for the same asset_id
 * coalesce into a single launcher download. All registered callbacks fire
 * once the underlying request resolves.
 */
UCLASS()
class TURBOTWIN_API UTurboTwinAssetMountSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	//~ Begin USubsystem interface
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	//~ End USubsystem interface

	/**
	 * @brief Payload trust gate: may payload actor classes from this
	 *        asset's pak be spawned?
	 *
	 * True for local dev exports (tt.AssetMount.UseLocalExports — the
	 * developer's own build) and for assets whose pak file carries the
	 * `payload` AssetMetadata marker written at publish. A manifest with
	 * payload classes but NO marker is refused: publishers cannot smuggle
	 * executable content past the audit trail by omitting the marker.
	 */
	bool IsPayloadSpawnAllowed(int64 AssetId, FString& OutDenyReason) const
	{
		if (LocalExportMounts.Contains(AssetId))
		{
			return true;
		}
		if (PayloadStampedAssets.Contains(AssetId))
		{
			return true;
		}
		OutDenyReason = TEXT("asset is not stamped AssetMetadata key=\"payload\" (unstamped executable content is refused; republish the asset so the launcher writes the marker)");
		return false;
	}

	/**
	 * @brief Ensure the pak for @p AssetId is downloaded, verified, and mounted.
	 *
	 * Idempotent and dedups concurrent callers: if a request for @p AssetId
	 * is already in flight, @p Callback is appended to the existing waiter
	 * list rather than starting a second download. If the pak is already
	 * mounted, @p Callback fires synchronously on the calling thread with
	 * bSuccess=true.
	 *
	 * On failure (any step from Spacetime lookup through final mount), @p Callback
	 * fires with bSuccess=false and a populated Error string. The subsystem
	 * does not retry — callers can re-issue RequestMount to retry.
	 *
	 * @param AssetId  asset_module Asset.asset_id of the pak to mount.
	 * @param Callback Fired exactly once when the request resolves (success or
	 *                 failure). May be unbound (treated as fire-and-forget).
	 */
	void RequestMount(int64 AssetId, FOnAssetMountReady Callback);

	/**
	 * @brief RequestMount's counterpart for a rendition that is decoded rather than
	 *        mounted: ensure the @p Format (laz, las) file of @p AssetId is downloaded,
	 *        hash-verified and decoded into a point cloud. GetLoadedPointCloud then
	 *        hands it over.
	 *
	 * Same download chain, cache and dedup as RequestMount. A rendition's cloud is
	 * decoded once per version, however many twins or surfaces show it, and stays in
	 * RAM until a new version replaces it or the GameInstance ends.
	 * Nothing evicts a cloud while the session runs (as with UCookedMeshCache's packages),
	 * so every cloud shown in a session stays in RAM until the session ends.
	 */
	void RequestPointCloud(int64 AssetId, const FString& Format, FOnAssetMountReady Callback);

	/** @brief Mesh data holding the cloud a successful RequestPointCloud decoded for
	 *  @p AssetId, for the same spawn path as a pak's. False when there is none. */
	bool GetLoadedPointCloud(int64 AssetId, FUSDMeshData& OutMeshData) const;

	/** @brief Ensure the primary file of @p AssetId's current @p Format version is in the download
	 *  cache, hash-verified (same resolve, presign, size check, resume, cache and dedup as RequestMount).
	 *  GetRenditionFilePath then hands its local path. For a loader that decodes a file itself.
	 *  A pak goes through RequestMount and a point cloud through RequestPointCloud; both are refused here. */
	void RequestRenditionFile(int64 AssetId, const FString& Format, FOnAssetMountReady Callback);

	/** @brief Local path of the file a successful RequestRenditionFile verified. False when none, or gone from disk. */
	bool GetRenditionFilePath(int64 AssetId, const FString& Format, FString& OutPath) const;

	/** @brief Download @p AssetId's current @p Format (usd family) rendition with RequestRenditionFile,
	 *  then open it through UUSDMeshCache (one stage per file, shared by every twin and surface).
	 *  GetLoadedUsdMeshes then hands the meshes. A stage that fails to open or holds no mesh is
	 *  NoteLoadFailed, so the next resolve walks on to the next format.
	 *  Opens the primary file only, so usdz and self-contained usd/usda/usdc load; a layer
	 *  that references sibling files of its version does not find them. */
	void RequestUsdMeshes(int64 AssetId, const FString& Format, FOnAssetMountReady Callback);

	/** @brief Mesh data of the stage a successful RequestUsdMeshes opened. False when there is none. */
	bool GetLoadedUsdMeshes(int64 AssetId, const FString& Format, FUSDMeshData& OutMeshData) const;

	/** @brief usd, usda, usdc or usdz (case-insensitive): an upload stores its file extension. */
	static bool IsUsdFormat(const FString& Format);

	/** @brief This build can open a USD stage: an editor build with USD support compiled in
	 *  (WITH_USD_SUPPORT) and the engine's USD SDK enabled. Always false in a packaged game:
	 *  the launcher engine's prebuilt game USD modules have the SDK disabled, so USD is not
	 *  supported there and usd renditions are skipped like any format without a loader. */
	static bool IsUsdRuntimeAvailable();

	/** @brief RequestRenditionFile for a rendition whose primary file reads sibling files
	 *  (a gltf with its .bin and textures): the primary is moved (one copy on disk, and
	 *  GetRenditionFilePath then names the moved file) under its real filename
	 *  into a per-version folder, {download cache}/PakCache/{asset_id}/{format}/v{version}/,
	 *  next to every other whole-file asset_file row of that version. A sibling that fails
	 *  or is chunked is skipped with a warning, not a failure; older v* folders of the same
	 *  asset and format are deleted. GetRenditionFolderPrimary then hands the staged primary. */
	void RequestRenditionFolder(int64 AssetId, const FString& Format, FOnAssetMountReady Callback);

	/** @brief The staged primary of a successful RequestRenditionFolder. False when none, or gone from disk. */
	bool GetRenditionFolderPrimary(int64 AssetId, const FString& Format, FString& OutPrimaryPath) const;

	/** @brief Ensure @p AssetId's current @p Format (glb, gltf) rendition is downloaded and
	 *  imported into static meshes (TurboTwinGltf::LoadFile). GetLoadedGltfMesh then hands them.
	 *  One import per asset, format and version, shared by every twin; a new version
	 *  imports again and replaces it, and the old import is released for GC once its twins let
	 *  go. An import failure is noted for that version (NoteLoadFailed), unless a gltf sibling
	 *  failed to download (then the next request retries).
	 *  @p bCombined imports every node into one mesh (surfaces); otherwise one mesh per glTF
	 *  mesh node with its node path as PrimPath (twins), up to TurboTwinGltf::MaxNodeParts. The
	 *  two are separate imports of the same file.
	 *  Nothing evicts the current version while the session runs, as with the point clouds. */
	void RequestGltfMesh(int64 AssetId, const FString& Format, FOnAssetMountReady Callback, bool bCombined = false);

	/** @brief Mesh data a successful RequestGltfMesh imported for @p AssetId's @p Format. False when there is none. */
	bool GetLoadedGltfMesh(int64 AssetId, const FString& Format, FUSDMeshData& OutMeshData, bool bCombined = false) const;

	/** @brief Can this build load a rendition of @p Format from the asset store? A pak
	 *  always; a glb or gltf always (runtime Interchange); a point cloud file with the
	 *  LiDAR plugin; a 3dtiles tileset with Cesium for Unreal; the usd family when
	 *  IsUsdRuntimeAvailable. The rest have no Unreal loader. */
	static bool CanLoadRendition(const FString& Format);

	/** @brief CanLoadRendition with the LiDAR and Cesium plugins' availability passed
	 *  in, so a test can ask about a build without them. */
	static bool CanLoadRendition(const FString& Format, bool bPointCloudAvailable, bool bTilesetAvailable);

	/**
	 * @brief The rendition format this client loads for one asset-store asset: the
	 *        first entry of @p Priority this build can load (CanLoadRendition) that
	 *        @p IsUsable reports as published. Empty when there is none, and the
	 *        caller falls back (a twin to its default mesh, a surface to nothing).
	 *
	 * The one rule behind twin bindings (UTwinVisualModelComponent) and project
	 * surfaces (UTurboTwinSurfaceSubsystem::ResolveFormat). Pure: the caller passes
	 * the priority list (GetFormatPriority), its usable-rendition lookup
	 * (HasUsableRendition) and whether the LiDAR and Cesium plugins are available.
	 * So a format with no loader in this build is never chosen, whatever the priority says.
	 *
	 * @param OutUnloadableFormat When not null, receives the first format before the
	 *        chosen one that the asset has published but this build has no loader for
	 *        (CanLoadRendition false: no loader, or its plugin is not enabled), so the
	 *        caller can say why that format was passed over. Left empty otherwise.
	 */
	static FString ChooseStoreFormat(const TArray<FString>& Priority,
		TFunctionRef<bool(const FString& Format)> IsUsable,
		bool bPointCloudAvailable,
		bool bTilesetAvailable,
		FString* OutUnloadableFormat = nullptr);

	/**
	 * @brief Has @p AssetId's rendition been made usable by this subsystem: pak mounted,
	 *        point cloud decoded or tileset archive open?
	 *
	 * Cheap query against the internal sets; does NOT touch
	 * FTurboTwinPakLoader::GetMountedPakPaths. @c false means either never
	 * loaded or already unmounted (e.g. by Unmount).
	 *
	 * @param AssetId asset_module Asset.asset_id.
	 * @return        True when the pak is mounted, the cloud is decoded or the archive is open.
	 */
	bool IsMounted(int64 AssetId) const;

	/**
	 * @brief Unmount the pak previously mounted for @p AssetId.
	 *
	 * Delegates to FTurboTwinPakLoader::UnmountSinglePak and drops the
	 * AssetId from the internal mounted set. Intended as a hook for memory
	 * pressure eviction; nothing wires a pressure signal yet. No-op if @p AssetId
	 * is not currently mounted by this subsystem.
	 *
	 * @param AssetId asset_module Asset.asset_id.
	 */
	void Unmount(int64 AssetId);

	/**
	 * @brief Read the centimeter-unit AABB for @p AssetId's @p Format rendition, falling
	 *        back to the legacy `Asset` row when the rendition has none.
	 *
	 * Used by UTwinVisualModelComponent to spawn a bounds-proxy cube immediately
	 * on twin resolve, before the actual download finishes.
	 *
	 * Source priority (the rendition's own bounds first; the asset-level
	 * `Asset.bounds_*` columns are only the fallback):
	 *  1. The `(AssetId, Format)` `my_asset_rendition` row's own `bounds_*` —
	 *     matches what the cook commandlet's `.bounds.json` actually populates
	 *     (`set_rendition_bounds`) and what the other clients key off (bevy's
	 *     `lod_select::bounding_radius` reads the rendition row by
	 *     `(asset_id, format)` the same way). A laz rendition's come from
	 *     pc_ingest in LAS axes, Y mirrored from Unreal's: unconverted, since a
	 *     recentred cloud's box is symmetric to within a metre. A 3dtiles
	 *     rendition's come from the tiler in glTF axes (Y up) and get their Y and Z
	 *     swapped here.
	 *  2. FALLBACK: the legacy `my_asset` row's `bounds_*` — kept for assets
	 *     minted before rendition bounds existed / deploy skew where the
	 *     rendition row hasn't synced yet. The upload path still populates
	 *     both, so this preserves old behavior unchanged (no regression) until
	 *     a backfill lets the legacy columns be dropped.
	 * Returns false only when NEITHER source has all six bounds columns set.
	 *
	 * The asset module stores bounds in canonical WORLD METRES on both the
	 * rendition and the legacy asset row; this converts to Unreal centimetres
	 * (×100) so callers get cm as before. See modulelib `set_rendition_bounds`
	 * for the convention.
	 *
	 * @param AssetId  asset_module Asset.asset_id.
	 * @param OutMin   Filled with (bounds_min_x, _y, _z) in cm (converted from metres).
	 * @param OutMax   Filled with (bounds_max_x, _y, _z) in cm (converted from metres).
	 * @param Format   Rendition to read; pak unless the caller resolved something else.
	 * @return         True when either source has all six bounds columns present.
	 */
	bool TryGetBounds(int64 AssetId, FVector& OutMin, FVector& OutMax, const FString& Format = TEXT("pak")) const;

	/**
	 * @brief Read the asset's rig manifest (`AssetMetadata key="rig"`,
	 * DoF name -> clip/kind/range JSON, written by the
	 * launcher's glb extractor at upload). Checks the glb rendition's current
	 * version first (where the extractor writes it), then the pak's.
	 * @return True with the raw JSON in OutRigJson when present.
	 */
	bool TryGetRigManifest(int64 AssetId, FString& OutRigJson) const;

	/**
	 * @brief Get the UFS root path of the pak this subsystem mounted for @p AssetId.
	 *
	 * Resolves the on-disk pak mounted for the asset, then returns the per-pak UFS
	 * root FTurboTwinPakLoader registered for it (e.g.
	 * @c /USDToNaniteImports/Models/<stem>/<stem>/, trailing slash). The OnDemand
	 * cooked-mesh load path uses it to build the CookedManifest object path. Returns
	 * false when @p AssetId isn't mounted by this subsystem or no UFS root exists.
	 *
	 * @param AssetId     asset_module Asset.asset_id.
	 * @param OutRootPath On success, the registered UFS root (with trailing slash).
	 * @return            True only when the asset is mounted and a UFS root is known.
	 */
	bool GetMountedPakRootPath(int64 AssetId, FString& OutRootPath) const;

	/**
	 * @brief Effective rendition/format priority order for the "unreal" client kind.
	 *
	 * Reads the asset module's PUBLIC `rendition_preference` config row.
	 * Fills @p OutFormats with the
	 * ordered, lowercase priority list (index 0 = most preferred) and returns
	 * true when a config row supplied it. Falls back to the compiled default
	 * (GetDefaultFormatPriority) and returns false when the connection,
	 * subscription, or row is absent — so callers always get a usable list.
	 * The list is an explicit allowlist: the visual-model resolver never picks
	 * a format outside it. Game-thread only.
	 *
	 * @param OutFormats Ordered format identifiers, lowercase.
	 * @return           True when the order came from the config table.
	 */
	bool GetFormatPriority(TArray<FString>& OutFormats) const;

	/** @brief The compiled default order, mirrored by CLIENT_DEFAULTS in the webclient's
	 *  RenditionPriorityDialog.tsx. webclient/src/components/Assets/renditionDefaults.test.mjs
	 *  reads this list from the .cpp and fails when the two drift. */
	static const TArray<FString>& GetDefaultFormatPriority();

	/**
	 * @brief Does @p AssetId have a USABLE rendition of @p Format?
	 *
	 * Usable = a `my_asset_rendition` row exists for (asset, format) AND it has
	 * a published current version (`current_version_id` set and non-zero — D1
	 * permits versionless rendition rows, which must never win resolution).
	 * Case-insensitive on format. Used by the Phase-2 binding-first resolve
	 * (format = client priority ∩ usable renditions). Iter-based (C++ views
	 * expose no index accessors). Also false when that format has failed to load
	 * at its current version in this session (NoteLoadFailed). Game-thread only.
	 */
	bool HasUsableRendition(int64 AssetId, const FString& Format) const;

	/** @brief A load of @p AssetId's @p Format rendition failed for good: HasUsableRendition answers false
	 *  for it until its current version changes, so the next resolve walks on to the next format in the
	 *  priority. A request this subsystem fails for good (bad pak, wrong engine, no points) is noted by
	 *  ResolveInFlight itself, at the version it tried; callers note only what fails after a successful
	 *  request (a missing cooked manifest). Transient failures (network, locked file) are never noted. */
	void NoteLoadFailed(int64 AssetId, const FString& Format);

	/** @brief NoteLoadFailed was called for @p AssetId's @p Format at its current version. Case-insensitive. */
	bool HasLoadFailed(int64 AssetId, const FString& Format) const;

	/**
	 * @brief Read the full per-rendition correction transform for
	 *        (@p AssetId, @p Format), converted to a UE relative transform.
	 *
	 * The `AssetRendition.correction_*` columns (offset metres, yaw/pitch/roll
	 * degrees, per-axis scale) are stored in the canonical frame the bevy
	 * client consumes directly: right-handed, Y-up, metres. This converts them
	 * with the subsystem's single relabel (UE.X=src.x, UE.Y=src.z, UE.Z=src.y,
	 * x100 to cm; see TryGetBounds / TryResolveMeshSectionOffset) so the result
	 * can be applied verbatim as the visual actor's relative transform.
	 * Returns false when the rendition row isn't in the subscription cache.
	 * An identity result means "no correction": callers fall back to the
	 * legacy binding scale during the transition. Game-thread only.
	 */
	bool TryGetRenditionCorrection(int64 AssetId, const FString& Format, FTransform& OutCorrection) const;

	/** See FOnRenditionCorrectionChanged. */
	FOnRenditionCorrectionChanged OnRenditionCorrectionChanged;

	/** See FOnAssetVersionChanged. */
	FOnAssetVersionChanged OnAssetVersionChanged;

	/**
	 * @brief The version id (`asset_rendition.current_version_id`) that
	 *        (@p AssetId, @p Format) serves right now, or 0 when the rendition
	 *        row isn't cached or carries no published version.
	 *
	 * Consumers fold this into their "what did I load" key so a version swap
	 * reads as stale without them diffing rendition rows themselves.
	 */
	uint64 GetCurrentVersionId(int64 AssetId, const FString& Format) const;

	/**
	 * @brief Open the packed archive of the version the asset's "3dtiles" rendition serves now,
	 *        behind this session's loopback proxy.
	 * OnOpened runs exactly once on the game thread, possibly before this returns.
	 */
	void OpenTileset(int64 AssetId, FOnTurboTwinTilesetOpened OnOpened);

	/**
	 * @brief Ensure @p AssetId's @p Format rendition's primary file's
	 *        asset_scene_node rows are subscribed.
	 *
	 * asset_scene_node is a PUBLIC table (unlike Asset/AssetRendition/AssetFile,
	 * which need caller-scoped my_* views) — subscribed here scoped to ONE
	 * file_id (`WHERE file_id = ...`) rather than the whole table, which could
	 * otherwise span every org's every asset. No-op, safe to call again later,
	 * when the rendition/version/file isn't in the local cache yet — the
	 * caller's own refresh path covers the eventual-consistency gap. Idempotent
	 * per resolved file_id.
	 *
	 * @param AssetId asset_module Asset.asset_id.
	 * @param Format  Rendition format the caller resolved (e.g. "pak").
	 */
	void EnsureSceneNodesSubscribed(int64 AssetId, const FString& Format);

	/**
	 * @brief Resolve a `turbotwin_metadata.mesh_section` value to a UE-space
	 *        offset (centimetres) from the asset's scene-node hierarchy root.
	 *
	 * Lets a twin's tag/marker anchor to a
	 * specific node of a composite asset instead of the asset's single mesh
	 * origin. Resolution order mirrors the bevy client's section resolver
	 * (bevy-client `plugins/sections/mod.rs::section_candidates`) — exact
	 * canonical-path match, then leaf-first path-segment fallback (nearest
	 * ancestor when the exact node is absent), then a bare node-name match for
	 * legacy values. The canonical-id numeric tier is NOT implemented here (it
	 * would need the asset_canonical_node subscription too, follow-up work) — a
	 * purely numeric value falls through to the bare-name tier and typically
	 * fails to match, the same degradation the bevy resolver documents for an
	 * unresolved id.
	 *
	 * Frame: asset_scene_node rows are the raw glTF extraction (see
	 * turbotwin-launcher's extractors/gltf_extractor.rs) — parent-relative,
	 * right-handed, Y-up, metres, UNCONVERTED. This walks the parent_node_id
	 * chain (capped against cycles) to compose the asset-local position in
	 * that native frame, then applies ONE conversion at the very end: the Y/Z
	 * swap verified for cooked-pak assets in GeoreferencingFunctionLib (commit
	 * 5fc964e3c — UE.X=src.x, UE.Y=src.z, UE.Z=src.y) plus the metres ->
	 * centimetres scale used throughout this subsystem (see TryGetBounds).
	 *
	 * Returns false — meaning "use current mesh-bounds behavior unchanged" —
	 * whenever mesh_section is unresolvable: not subscribed yet, the bound
	 * file was never processed by the scene-node extractor (true for every
	 * pak/USD asset today; only glTF/GLB uploads populate this table), or no
	 * node matches. Never returns true with a partial/best-guess offset.
	 *
	 * @param AssetId     asset_module Asset.asset_id the twin's visual model resolved to.
	 * @param Format      Rendition format the caller resolved (e.g. "pak").
	 * @param MeshSection The turbotwin_metadata.mesh_section value (path or bare name).
	 * @param OutOffsetCm On success, the node's position relative to the asset
	 *                    root, in UE centimetres.
	 * @return            True when a node matched and the offset was computed.
	 */
	bool TryResolveMeshSectionOffset(int64 AssetId, const FString& Format, const FString& MeshSection, FVector& OutOffsetCm) const;

	/** See FOnAssetSceneNodesReady. */
	FOnAssetSceneNodesReady OnAssetSceneNodesReady;

	/**
	 * @brief Has the asset-module table subscription fully applied?
	 *
	 * True once the initial snapshot for the subscribed tables (my_asset,
	 * my_asset_rendition, my_asset_file, asset_metadata, rendition_preference)
	 * has been delivered. The visual-model resolver gates its one-shot format
	 * pick on this (bounded wait) so a late-applying subscription can't
	 * silently lock a twin onto the compiled default order.
	 */
	bool AreAssetTablesApplied() const;

	/** See FOnAssetTablesApplied. */
	FOnAssetTablesApplied OnAssetTablesApplied;

	/** See FOnPakAssetRowsChanged. */
	FOnPakAssetRowsChanged OnPakAssetRowsChanged;

	/**
	 * @brief Is an asset-module connection expected, even if not up right now?
	 *
	 * True once we've ever seen the asset module connect. On a reconnect the
	 * manager nulls `AssetConnection` and re-broadcasts OnAssetModuleConnected
	 * ~130ms AFTER core finishes its initial sync — so a twin resolving in that
	 * window sees no asset connection at all. Callers gating on readiness must
	 * treat "expected but not yet back" as not-ready, or they resolve against an
	 * empty rendition cache. Stays false for pure-disk setups (no asset module),
	 * which must keep resolving immediately.
	 */
	bool IsAssetModuleExpected() const;

	/**
	 * @brief Whole-file download progress for an in-flight pak, in [0,1].
	 *
	 * Driven by the HTTP transfer's OnRequestProgress64 (bytesReceived /
	 * AssetFile.size_bytes). Returns 1.0 once the download completes (it persists at
	 * 1.0 through the mount/finalize tail and is reset to 0 when a new download
	 * starts), 0.0 when no download is tracked for @p AssetId, and -1.0 when the
	 * expected size is unknown (indeterminate — the caller
	 * should pulse rather than ramp). Read by UTwinVisualModelComponent to drive
	 * the download bounds-box fill. Game-thread only (HTTP delegates dispatch there).
	 *
	 * @param AssetId asset_module Asset.asset_id.
	 * @return        Progress in [0,1], or -1.0 for indeterminate.
	 */
	float GetDownloadProgress(int64 AssetId) const;

	/** my_asset display name for @p AssetId, or empty while the row isn't cached.
	 *  Game-thread only. */
	FString GetAssetName(int64 AssetId) const;

	/** Inverse of GetAssetName for pak assets: the asset_id of the my_asset row
	 *  whose name equals @p Name exactly (case-sensitive), whose category is
	 *  Pak and whose tags include "level" (package-on-demand tags every level
	 *  pak so), or -1 when no such row is cached. Level paks are named after
	 *  their map stem. Game-thread only. */
	int64 FindPakAssetIdByName(const FString& Name) const;

	/** Raw `AssetMetadata key="level"` JSON on the asset's current pak file
	 *  (map package path, base build), or empty when absent or not cached.
	 *  Located the same way as the `mount` row. Game-thread only. */
	FString GetLevelMetadataJson(int64 AssetId) const;

	/**
	 * @brief The level pak's map as a long package path (/Game/Maps/SiteA).
	 *
	 * Reads "map" from the level metadata JSON (GetLevelMetadataJson), else the
	 * my_asset description, which package-on-demand sets to the same path. A value
	 * that is not a valid long package path is ignored. Game-thread only.
	 *
	 * @param AssetId    asset_module Asset.asset_id of a level pak.
	 * @param OutMapPath The map's long package path; untouched on failure.
	 * @return           true when a valid long package path was found.
	 */
	bool GetLevelMapPath(int64 AssetId, FString& OutMapPath) const;

	/**
	 * @brief Changes whenever the asset tables apply or a pak asset row changes
	 *        (every row change NotePakAssetRowsChanged sees, listened to or not).
	 *
	 * Lets a caller cache a lookup in the asset tables (the bare startup-map
	 * level name) until the rows change. Game-thread only.
	 */
	int32 GetPakAssetRowsGeneration() const { return PakAssetRowsGeneration; }

	/** Size in bytes of the asset's current pak file, or 0 when unknown. The load
	 *  bar sizes its segments by this (never displayed). Game-thread only. */
	int64 GetPakSizeBytes(int64 AssetId) const;

	/** Is the asset's current pak file already in the download cache, so that
	 *  RequestMount will not download it? Checks the content-addressed cache leaf
	 *  of the current version (an older version's file does not count). False when
	 *  the rows are not cached or the file row has no hash. Touches the disk, so
	 *  call it on a change, not every frame. Game-thread only. */
	bool IsPakCached(int64 AssetId) const;

protected:
	/** Hooked into USTDBConnectionManager::OnAssetModuleConnected. Subscribes to `asset`,
	 *  and re-sends any presign whose reply died with the previous socket. */
	UFUNCTION()
	void HandleAssetConnectionReady(UTTaDbConnection* Connection, FSpacetimeDBIdentity Identity);

	/** Bound to the asset-table subscription's OnApplied: flips bAssetTablesApplied,
	 *  then broadcasts OnAssetTablesApplied. */
	UFUNCTION()
	void HandleAssetTablesApplied(FTTaSubscriptionEventContext Context);

	/** Hooked into USTDBConnectionManager::OnAssetModuleDisconnected — clears bAssetTablesApplied. */
	UFUNCTION()
	void HandleAssetConnectionLost(const FString& Error);

private:
	/** Per-asset state captured for the duration of an in-flight RequestMount,
	 *  RequestPointCloud or RequestRenditionFile. One per asset: a request for
	 *  another rendition waits for this one to settle (see JoinInFlight). */
	struct FInFlightRequest
	{
		/** Callbacks waiting on this request — all fire on resolve. */
		TArray<FOnAssetMountReady> Waiters;

		/** The rendition this request downloads; empty for a RequestMount of the pak. */
		FString Format;

		/** The version current when the request started: what a permanent failure is noted against. */
		uint64 VersionId = 0;

		/**
		 * The active HTTP transfer (direct blob download or launcher POST), held
		 * so Deinitialize can CancelRequest(). Without cancellation the engine's
		 * shutdown HTTP flush blocks until every pak download completes (minutes
		 * for hi-res model paks), which reads as a hang on quit.
		 */
		TSharedPtr<class IHttpRequest, ESPMode::ThreadSafe> HttpRequest;
	};

	/** Outcome of resolving a pak's download info from the Spacetime subscription. */
	enum class EPakResolve : uint8
	{
		/** Found a pak rendition + primary file; download info is populated. */
		Ready,
		/** Required rows aren't in the cache yet — the subscription may still be
		    applying. Caller should retry shortly before giving up. */
		NotLoadedYet,
		/** Rows are present and the pak is whole-file, but download_url is unset
		    (a broker upload leaves it null by design). The caller must mint
		    a fresh read presign on demand via get_blob_download_url(blob_path)
		    before it can download — @p OutBlobPath carries the blob to presign. */
		NeedsPresign,
		/** Rows are present but unusable (e.g. no rendition/version at all).
		    Caller should fail immediately — retrying won't help. */
		PermanentError,
	};

	/**
	 * @brief Resolve the on-disk cache path for an asset+filename pair.
	 *
	 * @c {ProjectSavedDir}/TurboTwin/PakCache/{AssetId}/{Filename}
	 *
	 * @param AssetId  asset_module Asset.asset_id.
	 * @param Filename AssetFile.filename (NOT relative_path — keep it flat).
	 * @return         Absolute, forward-slash-normalized path. Never empty.
	 *
	 * CONTENT-ADDRESSED by @p Hash (BLAKE3). A new AssetVersion therefore
	 * resolves to a leaf that has never existed on disk, so there is no cache
	 * entry for it to falsely hit — which is what makes the caller's bare
	 * FPaths::FileExists check a sufficient freshness test. Keying on
	 * @p Filename alone (the earlier shape) collided every version of an
	 * asset onto one slot and fell back to comparing byte SIZE, which silently
	 * mounted stale content whenever a re-cook produced different bytes at the
	 * same size — the common case for Nanite pak cooks, and seen on a real
	 * pak of 131,238,368 B with two different BLAKE3s.
	 */
	FString ResolveCachePath(int64 AssetId, const FString& Hash, const FString& Filename) const;

	/**
	 * @brief Log a one-shot warning for each pre-move download cache still sitting
	 *        under {ProjectDir}/TurboTwin/.
	 *
	 * The caches moved to Saved/ (UTurboTwinSettings::GetDownloadCacheDirectory)
	 * because {ProjectDir}/TurboTwin is staged into packaged builds and its Paks/
	 * subtree is the tree `launcher package-on-demand` walks. Leftovers from before
	 * the move still get packaged and still get offered to the publisher, so name
	 * them at startup instead of letting them ride along silently.
	 */
	void WarnAboutLegacyInProjectCache();

	/**
	 * @brief Best-effort delete of every file in @p AssetId's cache directory
	 *        except @p KeepPath.
	 *
	 * Content-addressed leaves never overwrite each other, so without this the
	 * cache would keep one full copy per version ever downloaded (paks are
	 * ~100 MB+; the glb path tolerates the growth, this one must not). Called
	 * immediately BEFORE mounting — at that instant nothing in the directory is
	 * open, whereas after MountSinglePak the target is held by the pak loader.
	 * Failures are logged and ignored: a sibling can legitimately still be
	 * mounted from an earlier GameInstance in the same editor process, since
	 * FTurboTwinPakLoader mount state outlives this subsystem.
	 */
	void PruneCacheSiblings(int64 AssetId, const FString& KeepPath) const;

	/**
	 * @brief Hash @p AbsoluteFilePath with BLAKE3 and compare to @p ExpectedHexHash.
	 *
	 * Hex comparison is case-insensitive (the asset module stores lowercase
	 * hex; nothing should be writing uppercase, but defend against it).
	 *
	 * @param AbsoluteFilePath Absolute path to the file on disk.
	 * @param ExpectedHexHash  BLAKE3 hash from AssetFile.hash.
	 * @return                 True only when the file exists, hashes
	 *                         successfully, and matches @p ExpectedHexHash.
	 */
	bool VerifyBlake3(const FString& AbsoluteFilePath, const FString& ExpectedHexHash) const;

	/**
	 * @brief Fire and clear all queued callbacks for @p AssetId.
	 *
	 * Removes the entry from the InFlight map. Safe to call when no entry
	 * exists (no-op).
	 *
	 * @param AssetId  asset_module Asset.asset_id.
	 * @param bSuccess Forwarded to every queued FOnAssetMountReady.
	 * @param Error    Forwarded to every queued FOnAssetMountReady.
	 * @param bPermanent A failure that a retry of the same version would repeat:
	 *                 noted in FailedLoads (see NoteLoadFailed) before the waiters run.
	 */
	void ResolveInFlight(int64 AssetId, bool bSuccess, const FString& Error, bool bPermanent = false);

	/**
	 * @brief Resolve a pak's download info from the asset-module subscription.
	 *
	 * Resolves @c (AssetId, "pak") -> AssetRendition -> current_version_id ->
	 * primary AssetFile, then reads its @c download_url / @c hash / @c size_bytes /
	 * @c chunk_count and the @c AssetMetadata(key="mount") JSON. Pure read against
	 * the local client cache; does not touch the network.
	 *
	 * @return EPakResolve::Ready with all OutX populated; ::NotLoadedYet when the
	 *         needed rows aren't cached yet (retryable); ::NeedsPresign when the
	 *         file is whole but @p OutDownloadUrl is unset (a broker upload — the
	 *         caller mints an on-demand presign for @p OutBlobPath); or
	 *         ::PermanentError with @p OutError set otherwise. When Ready,
	 *         @p OutDownloadUrl is empty for a legacy chunked file
	 *         (@p OutChunkCount>0) — the caller routes those to the launcher.
	 */
	EPakResolve ResolvePakDownload(
		int64 AssetId,
		FString& OutDownloadUrl,
		FString& OutFilename,
		FString& OutExpectedHash,
		int64& OutExpectedSize,
		int32& OutChunkCount,
		FString& OutMountJson,
		FString& OutBlobPath,
		FString& OutError) const;

	/**
	 * @brief Resolve + start the download for @p AssetId, retrying the resolve a
	 *        bounded number of times while the subscription is still applying.
	 *
	 * Routes a resolved whole-file pak to DownloadPakDirect and a legacy chunked
	 * pak to IssueLauncherDownload. On a NotLoadedYet miss it reschedules itself
	 * via the GameInstance timer (@p AttemptsRemaining), then fails the request
	 * if the rows never arrive. @p bRepresigned is forwarded to DownloadPakDirect.
	 */
	void TryResolveAndDownload(int64 AssetId, int32 AttemptsRemaining, bool bRepresigned = false);

	/**
	 * @brief Download a whole-file pak directly from its read-SAS @p DownloadUrl
	 *        into the on-disk cache, then mount it.
	 *
	 * Cache-hit fast path: the content-addressed leaf simply EXISTING is proof
	 * enough — it is named after @p ExpectedHash and written atomically (staged
	 * to .tmp, size-checked, then renamed), so a present file is both current
	 * and complete. Otherwise issues an HTTP GET straight to Azure Blob (no
	 * launcher), streams the body into ResolveCachePath + ".tmp" (resuming from
	 * its length with a Range header), renames it, and calls
	 * MountAfterDownload. Async; resolves the in-flight waiters on completion.
	 *
	 * @param AttemptsRemaining Bounded retry budget for a transfer that dies
	 *        mid-flight (connection reset / error / 30 s stall, NOT an HTTP
	 *        status): re-issues the GET with the same URL after
	 *        TransferRetrySeconds, resuming from the .tmp, instead of failing
	 *        the mount for the session.
	 * @param bRepresigned True once a 403 on a retry has re-minted the presign;
	 *        a second 403 then fails instead of re-minting again.
	 */
	void DownloadPakDirect(
		int64 AssetId,
		const FString& DownloadUrl,
		const FString& Filename,
		const FString& ExpectedHash,
		int64 ExpectedSize,
		const FString& MountJson,
		int32 AttemptsRemaining = 5,
		bool bRepresigned = false);

	/**
	 * @brief Legacy fallback: POST to the local launcher's /asset/download for a
	 *        pak that predates the whole-file switch (chunk_count>0, no
	 *        download_url). The launcher reassembles the chunks and returns
	 *        `{path, mount_json}`. REQUIRES the launcher to be running.
	 */
	void IssueLauncherDownload(int64 AssetId);

	/**
	 * @brief Mint an on-demand read presign for @p BlobPath, then download the pak.
	 *
	 * The broker path: a whole-file pak whose AssetFile.download_url is unset
	 * by design (broker uploads persist no long-lived read SAS). Calls the asset
	 * module's get_blob_download_url(blob_path) procedure — the same read contract
	 * bevy and the launcher use — and on a successful reply feeds the fresh URL
	 * into DownloadPakDirect. Async; correlation rides a per-call
	 * UTurboTwinBlobPresignWaiter (the dynamic callback carries no asset id).
	 *
	 * @param AttemptsRemaining Bounded retry budget: a failed presign (the
	 *        procedure erroring, or an error envelope — observed as a transient
	 *        server-side connection reset) reschedules this call after a short
	 *        delay instead of failing the mount outright, until the budget is
	 *        spent. One transient blip must not cost a model for the session.
	 */
	void PresignAndDownload(
		int64 AssetId,
		const FString& BlobPath,
		const FString& Filename,
		const FString& ExpectedHash,
		int64 ExpectedSize,
		const FString& MountJson,
		int32 AttemptsRemaining = 2,
		bool bRepresigned = false);

	/**
	 * @brief Handle a get_blob_download_url reply forwarded by a presign waiter.
	 *
	 * Drops the waiter, unwraps the module's {success,data:{url}} envelope, and
	 * either starts DownloadPakDirect with the fresh URL, retries the presign
	 * (@p AttemptsRemaining budget, short delay), or fails the in-flight request
	 * once the budget is spent. Called from the game thread by
	 * UTurboTwinBlobPresignWaiter::OnComplete.
	 */
	void HandleBlobPresignResult(
		int64 AssetId,
		const FString& BlobPath,
		const FString& Filename,
		const FString& ExpectedHash,
		int64 ExpectedSize,
		const FString& MountJson,
		int32 AttemptsRemaining,
		const FString& Result,
		bool bSuccess,
		bool bRepresigned = false);

	/**
	 * @brief Mount the pak after the launcher download completes.
	 *
	 * Calls FTurboTwinPakLoader::MountSinglePak with the cache path + mount
	 * JSON read from Spacetime, then resolves the queued waiters. Failure cases:
	 * MountSinglePak returns false (e.g. corrupted pak, mount-point clash).
	 * Any other rendition goes to VerifyRenditionFile instead.
	 */
	void MountAfterDownload(int64 AssetId, const FString& CachePath, const FString& MountJson);

	/** The rendition @p AssetId's in-flight request wants: pak unless RequestPointCloud
	 *  or RequestRenditionFile asked for another. */
	FString GetInFlightFormat(int64 AssetId) const;

	/** Add @p Callback to @p AssetId's in-flight request, if there is one. A request for
	 *  another rendition restarts once that one settles, since the download chain holds one
	 *  slot per asset. @p Format is empty for the pak. False when none is in flight. */
	bool JoinInFlight(int64 AssetId, const FString& Format, FOnAssetMountReady& Callback);

	/** Join @p AssetId's in-flight request, or start one for @p Format (not the pak). */
	void BeginRenditionRequest(int64 AssetId, const FString& Format, FOnAssetMountReady Callback);

	/** Download of a rendition other than the pak finished: hash the file, then decode a
	 *  point cloud or hand the file over. Hashed first because the plugin's LAZ workers
	 *  ignore read errors, so a rotted cache file would not fail cleanly. */
	void VerifyRenditionFile(int64 AssetId, const FString& CachePath);

	/** Decode a verified file. Its completion resolves the in-flight waiters. */
	void StartPointCloudDecode(int64 AssetId, const FString& CachePath);

	/** RequestRenditionFolder's primary is verified: move it into the version folder and queue its siblings. */
	void StageRenditionFolder(const FString& Key);

	/** Fetch the next queued sibling of staging @p Key, or finish it when none is left. */
	void FetchNextFolderFile(const FString& Key);

	/** Mint a read presign for a sibling with no download_url (same procedure as PresignAndDownload). */
	void PresignFolderFile(const FString& Key, const FString& Filename, const FString& BlobPath, int64 ExpectedSize);

	/** A sibling's get_blob_download_url reply, forwarded by its waiter. */
	void HandleFolderPresignResult(const UTurboTwinBlobPresignWaiter& Waiter, const FString& Result, bool bSuccess);

	/** GET one sibling into the version folder (.tmp, then rename), then FetchNextFolderFile. */
	void DownloadFolderFile(const FString& Key, const FString& Filename, const FString& Url, int64 ExpectedSize);

	/** Remove staging @p Key and fire its waiters. */
	void FinishFolderStaging(const FString& Key, bool bSuccess, const FString& Error);

	/** The glb file or the gltf folder is on disk: import it. */
	void StartGltfDecode(int64 AssetId, const FString& Format, bool bCombined);

	/** Remove decode @p Key and fire its waiters. @p bPermanent notes the failure for the version decoded. */
	void FinishGltfDecode(const FString& Key, bool bSuccess, const FString& Error, bool bPermanent);

	/** HandleAssetConnectionReady: re-send the sibling presigns a disconnect lost. */
	void ResendFolderPresigns();

	/** Deinitialize: fail the stagings left after the InFlight drain and drop the staged folders. */
	void TeardownRenditionFolders();

	/** Deinitialize: fail the imports still running and release every import for GC. */
	void TeardownGltfMeshes();

	/** What is known about a cached pak's bytes after a mount refused them? */
	enum class ECachedPakIntegrity : uint8
	{
		/** BLAKE3 of the bytes on disk equals the leaf's hash — the file IS what
		    the store serves, so re-downloading it would change nothing. */
		Intact,
		/** The hash differs: these are not the bytes this leaf promises, so a
		    fresh copy is worth fetching. */
		Corrupt,
		/** Nothing to compare against: a legacy AssetFile with no hash gets a
		    filename-keyed leaf (see ResolveCachePath). Handled like Corrupt —
		    unverifiable is not a reason to give up on the asset. */
		Unverifiable,
		/** The file could not be opened, or a read came up short, so NOTHING is
		    known about its bytes. Deliberately distinct from Corrupt: a scanner
		    holding the file or a transient I/O error must never cost a
		    byte-perfect pak its cache entry. */
		Unreadable,
	};

	/**
	 * @brief A cached pak would not mount. Decide whether re-downloading can help.
	 *
	 * Rules out every cause that needs no file read first — not our file, already
	 * adjudicated, unusable mount metadata — then hashes the bytes on a pool thread
	 * (a pak runs to hundreds of MB; hashing one on the game thread hitches) and
	 * hands the verdict to FinishUnmountablePak. Leaves the in-flight request OPEN
	 * across the hash, so the waiters keep waiting rather than seeing a failure
	 * that is about to be retried.
	 */
	void HandleUnmountablePak(int64 AssetId, const FString& CachePath, const FString& MountJson);

	/** Hash a cached file on a pool thread against the content address in its name and
	 *  hand the verdict to @p OnVerdict on the game thread, if the subsystem and the
	 *  in-flight request are both still there. */
	void VerifyCachedFile(int64 AssetId, const FString& CachePath, TFunction<void(ECachedPakIntegrity)> OnVerdict);

	/** Game-thread half of HandleUnmountablePak: re-download a Corrupt/Unverifiable
	 *  pak once, leave an Unreadable one alone, or fail an Intact one immediately —
	 *  each with a reason that matches what was actually determined. */
	void FinishUnmountablePak(int64 AssetId, const FString& CachePath, ECachedPakIntegrity Integrity);

	/** Resolve an unmountable pak as a hard failure, naming @p Why in the error the
	 *  waiters receive. Every caller has a different reason, and none of them may be
	 *  described as a corrupt download unless the hash actually said so. */
	void FailMountForGood(int64 AssetId, const FString& CachePath, const FString& Why, bool bPermanent = true);

	/**
	 * Subscribe to the asset-module tables this subsystem reads: `asset` (bounds),
	 * `asset_rendition` + `asset_file` + `asset_metadata` (pak resolution). Safe
	 * to call repeatedly.
	 */
	void SubscribeAssetTables();

	/**
	 * @brief Resolve (@p AssetId, @p Format)'s current version's primary AssetFile id.
	 *
	 * Shared by EnsureSceneNodesSubscribed and TryResolveMeshSectionOffset — same
	 * rendition -> version -> primary-file walk as ResolvePakDownload, generalized
	 * to any rendition format (not just PakFormat) since mesh_section values are
	 * authored against whichever rendition the webclient's click-to-place viewer
	 * showed, not necessarily the one this twin's mesh actually loaded.
	 */
	bool ResolvePrimarySceneFileId(int64 AssetId, const FString& Format, uint64& OutFileId) const;

	/** Bound once (see EnsureSceneNodesSubscribed) to asset_scene_node's OnInsert;
	 *  forwards to OnAssetSceneNodesReady. */
	UFUNCTION()
	void HandleAssetSceneNodeInserted(const FTTaEventContext& Context, const FTTaAssetSceneNodeType& NewRow);

	/** Bound once (see EnsureSceneNodesSubscribed) to asset_scene_node's OnUpdate;
	 *  forwards to OnAssetSceneNodesReady. */
	UFUNCTION()
	void HandleAssetSceneNodeUpdated(const FTTaEventContext& Context, const FTTaAssetSceneNodeType& OldRow, const FTTaAssetSceneNodeType& NewRow);

	/** Bound to my_asset_rendition's OnUpdate (SubscribeAssetTables); broadcasts
	 *  OnRenditionCorrectionChanged when the row's correction_* columns changed,
	 *  and OnAssetVersionChanged when current_version_id moved. */
	UFUNCTION()
	void HandleAssetRenditionUpdated(const FTTaEventContext& Context, const FTTaAssetRenditionType& OldRow, const FTTaAssetRenditionType& NewRow);

	/** Bound to my_asset's OnInsert (SubscribeAssetTables); see NotePakAssetRowsChanged. */
	UFUNCTION()
	void HandleMyAssetInserted(const FTTaEventContext& Context, const FTTaAssetType& NewRow);

	/** Bound to my_asset's OnUpdate (SubscribeAssetTables); see NotePakAssetRowsChanged. */
	UFUNCTION()
	void HandleMyAssetUpdated(const FTTaEventContext& Context, const FTTaAssetType& OldRow, const FTTaAssetType& NewRow);

	/** Bound to asset_metadata's OnInsert (SubscribeAssetTables); see NotePakAssetRowsChanged. */
	UFUNCTION()
	void HandleAssetMetadataInserted(const FTTaEventContext& Context, const FTTaAssetMetadataType& NewRow);

	/** Bound to asset_metadata's OnUpdate (SubscribeAssetTables); see NotePakAssetRowsChanged. */
	UFUNCTION()
	void HandleAssetMetadataUpdated(const FTTaEventContext& Context, const FTTaAssetMetadataType& OldRow, const FTTaAssetMetadataType& NewRow);

	/** Schedule one OnPakAssetRowsChanged broadcast for the next tick, unless one is
	 *  already scheduled or nothing listens. */
	void NotePakAssetRowsChanged();

	/** A next-tick OnPakAssetRowsChanged broadcast is scheduled. */
	bool bPakAssetRowsChangedPending = false;

	/** See GetPakAssetRowsGeneration. */
	int32 PakAssetRowsGeneration = 0;

	/**
	 * @brief Drop everything this process loaded out of @p AssetId's mounted pak,
	 *        so a re-mount of a NEWER version is actually read from disk.
	 *
	 * Two versions of one asset cook to the SAME package paths (the pak's mount
	 * point is baked from the asset's store path, not its version), so after a
	 * plain unmount/remount every LoadPackage would still resolve to the v(N-1)
	 * UPackage sitting in memory — the reason a version swap used to need an app
	 * restart. This closes the linkers, renames those packages out of the way so
	 * the names are free again, and marks them garbage for the next collection.
	 *
	 * Only safe once every actor built from that pak is destroyed; RequestMount
	 * calls it right before the stale unmount, and the version-changed signal is
	 * what makes consumers tear down first.
	 *
	 * A name-scoped sweep with no forced CollectGarbage: the dead packages
	 * stay in memory until the next regular GC. A forced collect here would
	 * add a hitch to every version swap only to free that memory sooner.
	 */
	void EvictAssetPackages(int64 AssetId);

	/**
	 * Version id each mounted pak was downloaded for (asset_id ->
	 * asset_rendition.current_version_id at mount time). RequestMount compares it
	 * against the live row so an asset whose current version moved while mounted
	 * re-downloads instead of serving the cached pak forever.
	 */
	TMap<int64, uint64> MountedVersionIds;

	/** Bind the asset_scene_node row forwarders on the current asset connection and
	 *  subscribe @p FileId's rows there; records it in SceneNodeSubscribedFileIds. */
	bool SubscribeSceneNodeFile(uint64 FileId);

	/** file_id values subscribed via EnsureSceneNodesSubscribed (dedup); re-issued
	 *  on every new asset connection by HandleAssetConnectionReady. */
	TSet<uint64> SceneNodeSubscribedFileIds;

	/** Waiters forward get_blob_download_url replies back into private handlers. */
	friend class UTurboTwinBlobPresignWaiter;

	/** Active dedup registry: asset_id -> waiters. */
	TMap<int64, FInFlightRequest> InFlight;

	/** True while Deinitialize drains InFlight: a waiter that would restart a request must not. */
	bool bDraining = false;

	/** Clouds from RequestPointCloud, asset_id -> ULidarPointCloud (UObject: the plugin is opt-in).
	 *  Holds a cloud from the start of its decode, since collecting one mid-decode blocks. */
	UPROPERTY()
	TMap<int64, TObjectPtr<UObject>> PointClouds;

	/** Version each FINISHED decode in PointClouds was made from (asset_id ->
	 *  asset_rendition.current_version_id), and what makes it usable. Same job as MountedVersionIds. */
	TMap<int64, uint64> PointCloudVersionIds;

	/** Files from RequestRenditionFile, RenditionKey ("asset_id|format") -> verified cache path
	 *  and the version it holds. */
	struct FRenditionFile
	{
		FString Path;
		uint64 VersionId = 0;
	};
	TMap<FString, FRenditionFile> RenditionFiles;

	/** Staged folders from RequestRenditionFolder, RenditionKey -> staged primary and its version. */
	TMap<FString, FRenditionFile> RenditionFolders;

	/** One sibling file RequestRenditionFolder still has to fetch. */
	struct FPendingFolderFile
	{
		FString Filename;
		FString DownloadUrl;
		FString BlobPath;
		int64 SizeBytes = 0;
	};

	/** An in-flight RequestRenditionFolder, RenditionKey -> its state. */
	struct FFolderStaging
	{
		int64 AssetId = 0;
		FString Format;
		uint64 VersionId = 0;
		FString StageDir;
		FString PrimaryPath;
		TArray<FPendingFolderFile> Pending;
		TArray<FOnAssetMountReady> Waiters;
		/** The sibling GET in progress, held so Deinitialize can cancel it. */
		TSharedPtr<class IHttpRequest, ESPMode::ThreadSafe> HttpRequest;
		/** A sibling failed in a way a retry can fix (presign, HTTP, disk): see IncompleteFolders. */
		bool bSiblingFailed = false;
	};
	TMap<FString, FFolderStaging> FolderStagings;

	/** Staged folders missing a sibling that a retry may fetch: the next request stages again
	 *  (files on disk are kept) and an import failure on one is not noted as permanent. */
	TSet<FString> IncompleteFolders;

	/** Sibling presign waiters, staging key -> waiter (siblings go one at a time). Kept apart
	 *  from PresignWaiters, which is keyed by asset and belongs to the primary download. */
	UPROPERTY()
	TMap<FString, TObjectPtr<UTurboTwinBlobPresignWaiter>> FolderPresignWaiters;

	/** Imports from RequestGltfMesh, decode key (RenditionKey, plus "|combined" for a combined
	 *  import) -> the meshes. A UPROPERTY so GC keeps them. GltfMeshVersionIds, GltfContentPaths
	 *  and GltfDecodes share that key; downloads and FailedLoads keep the RenditionKey. */
	UPROPERTY()
	TMap<FString, FUSDMeshData> GltfMeshes;

	/** Version each import in GltfMeshes was made from, and what makes it usable. */
	TMap<FString, uint64> GltfMeshVersionIds;

	/** /Temp content path each import in GltfMeshes went into, released when it is replaced. */
	TMap<FString, FString> GltfContentPaths;

	/** Makes every import's content path unique in the process (see StartGltfDecode). */
	int32 GltfImportSerial = 0;

	/** An in-flight RequestGltfMesh, RenditionKey -> its waiters and the version it imports. */
	struct FGltfDecode
	{
		uint64 VersionId = 0;
		TArray<FOnAssetMountReady> Waiters;
	};
	TMap<FString, FGltfDecode> GltfDecodes;

	/** Loads that failed, RenditionKey -> the version that failed. See NoteLoadFailed. */
	TMap<FString, uint64> FailedLoads;

	/**
	 * In-flight on-demand presign waiters, asset_id -> waiter. Holds the per-call
	 * UObject alive (its bound dynamic delegate is only a weak ref) for the
	 * get_blob_download_url round-trip; the entry is removed when the reply lands
	 * (HandleBlobPresignResult) and the whole map is cleared on teardown. Entries
	 * still here when the asset module reconnects lost their reply to the dead
	 * socket (the SDK drops those callbacks uncalled) and are re-sent by
	 * HandleAssetConnectionReady.
	 */
	UPROPERTY()
	TMap<int64, TObjectPtr<UTurboTwinBlobPresignWaiter>> PresignWaiters;

	/** Mint a read URL for a blob path (get_blob_download_url). Done runs once, or never when the reply is lost. */
	void RequestBlobReadUrl(const FString& BlobPath, TFunction<void(bool bOk, const FString& Url, double ExpiresInSeconds)> Done);

	/** Reply of a read-URL mint (see UTurboTwinBlobPresignWaiter::ReadUrlDone). */
	void HandleReadUrlResult(UTurboTwinBlobPresignWaiter* Waiter, const FString& Result, bool bSuccess);

	/** This session's tileset proxy; made by the first OpenTileset, stopped in Deinitialize. */
	TSharedPtr<class FTurboTwinTilesetProxy> TilesetProxy;

	/** Assets whose tileset archive is open; IsMounted answers true for them. */
	TSet<int64> TilesetAssetIds;

	/** Waiters of read-URL mints in flight (their bound delegate is only a weak reference). */
	UPROPERTY()
	TArray<TObjectPtr<UTurboTwinBlobPresignWaiter>> ReadUrlWaiters;

	/**
	 * Currently-mounted assets (mirrors FTurboTwinPakLoader for the subset
	 * managed by this subsystem). Keeps Unmount O(1) without scanning the
	 * loader's flat path set, and lets IsMounted answer without doing a
	 * path lookup. asset_id -> absolute pak path on disk.
	 */
	TMap<int64, FString> Mounted;

	/**
	 * Per-asset UFS root for the mounted pak (e.g.
	 * /USDToNaniteImports/Models/<stem>/<stem>/), derived from the pak's baked
	 * mount point at mount time. The cooked-mesh load path reads this to build the
	 * CookedManifest object path; populated for editor + packaged alike.
	 */
	TMap<int64, FString> MountedRootPaths;

	/** Assets whose primary pak file carries the `payload` AssetMetadata
	 *  marker (recorded during ResolvePakDownload — the enforced audit trail
	 *  of the payload trust model). mutable: populated as a side effect
	 *  of the const resolve, which is where the file's metadata is in hand. */
	mutable TSet<int64> PayloadStampedAssets;

	/** Assets mounted from a local export via tt.AssetMount.UseLocalExports —
	 *  the developer's own build, trusted without the asset-module marker. */
	TSet<int64> LocalExportMounts;

	/**
	 * Cached paks already adjudicated by HandleUnmountablePak this GameInstance,
	 * and what was decided about each. Two jobs in one map:
	 *  - a Corrupt/Unverifiable entry stops the re-download looping, since the
	 *    fresh copy lands at this same content-addressed path;
	 *  - an Intact entry stops a sibling twin paying another whole-file hash for
	 *    an answer that cannot change.
	 * Keyed by normalized cache PATH, not asset id: the leaf is the content
	 * address, so a version swap mid-session gets its own fair attempt instead of
	 * inheriting the previous version's verdict. Unreadable is deliberately never
	 * recorded — it is transient, and the next request deserves a clean try.
	 */
	TMap<FString, ECachedPakIntegrity> AdjudicatedPaks;

	/**
	 * Per-asset whole-file download progress in [0,1] (-1 = indeterminate size),
	 * updated from the HTTP OnRequestProgress64 callback in DownloadPakDirect and
	 * read by the twin component's download bounds-box fill. Set to 1.0 on
	 * completion / cache hit, reset to 0 at the start of each download; cleared en
	 * masse on teardown (Deinitialize), not removed per-asset at mount. Game-thread only.
	 */
	TMap<int64, float> DownloadProgress;

	/** True once the CURRENT asset-table subscription's OnApplied fired (see
	    AreAssetTablesApplied). Cleared on disconnect and on every re-subscribe:
	    it must describe the live subscription, not "applied at least once ever".
	    Left latched, it reads true through a reconnect while the row cache is
	    empty, and every twin resolving in that window silently degrades to the
	    legacy scale of 1.0. */
	bool bAssetTablesApplied = false;

	/** True once the asset module has connected at least once (see
	    IsAssetModuleExpected). Deliberately never reset — it distinguishes "the
	    asset connection is mid-reconnect" from "this app has no asset module". */
	bool bAssetModuleEverConnected = false;
};
