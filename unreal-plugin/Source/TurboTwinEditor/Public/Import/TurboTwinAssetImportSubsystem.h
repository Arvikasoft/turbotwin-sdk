// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "EditorSubsystem.h"
#include "STDBConnectionManager.h"     // FSpacetimeDBIdentity + asset delegate param types
// FTTaSubscriptionEventContext / FTTaEventContext / row types below are by-value
// dynamic-delegate parameters, so the full generated client header is required
// (UHT can't forward-declare them) — same precedent as AssetMountSubsystem.h:10.
#include "ModuleBindings/TTaSpacetimeDBClient.g.h"
#include "Import/TurboTwinImportRecord.h"   // FTurboTwinImportedMeshPlacement
#include "TurboTwinAssetImportSubsystem.generated.h"

class UTTaDbConnection;
class UTurboTwinAssetImportSubsystem;
class IHttpRequest;
class UInterchangeGenericAssetsPipeline;

/**
 * @brief Per-row download state for the Assets tab list.
 *
 * Downloading/Error are driven live by UTurboTwinAssetImportSubsystem's HTTP download
 * path (Task 2); Available/NotAvailable/Downloaded fall back to a rendition-existence +
 * cache-file-presence check when no transient download is tracked.
 */
enum class EEditorAssetDownloadState : uint8
{
	/** The asset has no rendition of the currently-selected format. */
	NotAvailable,
	/** A rendition exists but hasn't been downloaded to the local cache yet. */
	Available,
	/** Download in flight — see FEditorAssetEntry::Progress / GetDownloadProgress. */
	Downloading,
	/** A cached file for the selected format already exists on disk. */
	Downloaded,
	/** Last download attempt failed — see FEditorAssetEntry::Error / GetDownloadState. */
	Error,
	/** The download->import chain is running Interchange/USD import for the
	 *  cached file — see StartImport/FinishImport. */
	Importing,
	/** A UTurboTwinImportRecord exists for this (asset, format) and its ContentHash matches
	 *  the cached file's content hash — nothing further to do. */
	Imported,
	/** The cached file downloaded fine but the subsequent import failed — see
	 *  FEditorAssetEntry::Error / GetDownloadState. Downloaded remains the state for a
	 *  download that never attempted an import (bAutoImportAfterDownload==false). */
	ImportFailed
};

/**
 * @brief One row of the Assets tab list: an asset joined with its available formats and
 *        download state for the caller's currently-selected rendition format.
 *
 * Plain data (not a USTRUCT) — populated fresh on every ListAssets() call and consumed
 * directly by Slate C++ (SAssetListWidget, Task 4); no Blueprint/reflection crossing needed.
 */
struct FEditorAssetEntry
{
	uint64 AssetId = 0;
	FString Name;
	FString Scope;
	FString Category;
	/** Lowercased rendition formats available for this asset (from my_asset_rendition). */
	TArray<FString> Formats;
	EEditorAssetDownloadState State = EEditorAssetDownloadState::NotAvailable;
	/** [0,1] while State == Downloading; 0 otherwise. Driven by the live HTTP transfer. */
	float Progress = 0.0f;
	/** Human-readable failure reason; empty unless State == Error or State == ImportFailed. */
	FString Error;
	/** Absolute path to the cached file when State >= Downloaded; empty otherwise. */
	FString CachePath;
	/** Content paths of the imported UObjects (from the asset's UTurboTwinImportRecord,
	 *  see FindImportRecord) when State == Imported; empty otherwise. Feeds the Assets tab's
	 *  "Show in Content Browser" button (SAssetListWidget::BuildStateCell). */
	TArray<FString> ImportedObjectPaths;
	/** Import-slug folder name (`ResolveDestinationPath(AssetId)`'s leaf component) when
	 *  State == Imported; empty otherwise. Populated in ListAssets() in the SAME call that
	 *  FindImportRecord/IsAlreadyImported already confirmed a record exists at that exact
	 *  path, so it can't drift from what those calls just verified (see ListAssets()'s comment).
	 *  Deliberately NOT derived from ImportedObjectPaths[0]'s containing folder (review
	 *  finding): Interchange can place a secondary asset (materials, textures) in a subfolder
	 *  under the import folder, and object 0 isn't guaranteed to be the top-level one — this
	 *  field is always the record's OWN folder, the "Export pak" button
	 *  (SAssetListWidget::HandleExportPakClicked) needs exactly that. */
	FString Slug;

	/** UTurboTwinImportRecord::SourceModule when State == Imported (empty on legacy records
	 *  and every other state). */
	FString SourceModule;
	/** True when SourceModule is set and is NOT the connected asset module: the record was
	 *  imported under another org. The Status cell says so and the export commandlet + the
	 *  launcher refuse it. */
	bool bForeignRecord = false;
	/** True when State == Imported and the rendition's current version file hash differs from
	 *  the import record's: the source (e.g. glb) was republished after this import. A plain
	 *  DownloadRendition fetches and imports it (FinishDownload's record-hash gate). */
	bool bSourceUpdateAvailable = false;

	/** Published pak version number (my_asset_version.version of the pak
	 *  rendition's current version), or -1 when the asset has no published pak
	 *  or the module predates the my_asset_version view. Drives the Assets
	 *  tab's Ver column and its new-version flash. */
	int32 PakVersion = -1;
	/** Highest PUBLISHED version number of the pak rendition, or -1 when unknown. Greater
	 *  than PakVersion means the current version is pinned behind a newer publish; the Ver
	 *  column shows it as "v<latest>(<current>)". */
	int32 LatestPakVersion = -1;

	// Pak freshness inputs, read by ClassifyPakFreshness (Import/PakFreshness.h). All UTC.

	/** Newest .uasset/.umap mtime under the import folder; MinValue unless State == Imported
	 *  and a local pak exists. The import record lives there, so a re-import counts too. */
	FDateTime ContentChangedAtUtc = FDateTime::MinValue();
	/** Local pak mtime (see FindLocalPakPath); MinValue means no pak on disk. */
	FDateTime PakExportedAtUtc = FDateTime::MinValue();
	/** Current pak version's published_at, else created_at (server clock); MinValue when
	 *  PakVersion < 0. */
	FDateTime PublishedAtUtc = FDateTime::MinValue();
	/** BLAKE3 hex of the current pak version's file, as the server stores it. */
	FString LivePakHash;
	/** BLAKE3 hex of the local pak; empty while the background hash runs. */
	FString LocalPakHash;

	// Source lineage: which source rendition file (glb, usd, ...) a pak was cooked from.

	/** Import record's ContentHash (the source file this import came from) when State ==
	 *  Imported; empty otherwise. A local export is cooked from exactly this source. */
	FString ImportedSourceHash;
	/** `source_hash` in the live pak's `mount` metadata: the source file the live pak was
	 *  cooked from. Empty when nothing is live or the pak predates source stamping. */
	FString LivePakSourceHash;
	/** True when LivePakSourceHash is known and matches no current non-pak rendition file of
	 *  the asset: a newer source was uploaded after the live pak was cooked, so the pak needs
	 *  a re-import, re-export and publish. Set for every row, imported here or not. */
	bool bLivePakSourceOutdated = false;
	/** The live pak's version and primary file ids (0 when nothing is live), for
	 *  RecordLivePakSource. */
	uint64 LivePakVersionId = 0;
	uint64 LivePakFileId = 0;

	/**
	 * The format this row's State, CachePath and actions actually refer to.
	 *
	 * With a format selected in the dropdown it is that format, and empty when
	 * the asset has no such rendition (State == NotAvailable, and the Assets
	 * tab filters the row out). In "all" mode ListAssets picks each asset's own
	 * best format instead, so every row still reports a real state and its
	 * Download / Import / Export actions have an unambiguous target.
	 */
	FString ResolvedFormat;
};

/** Native multicast — no params (UI pulls; no per-row payload). See OnDataChangedNative. */
DECLARE_MULTICAST_DELEGATE(FOnEditorAssetDataChanged);

/** Fired once an import completes successfully (v1 hook), for BOTH the GLB path
 *  and the USD path — NOT fired on import failure (see
 *  EEditorAssetDownloadState::ImportFailed / OnDataChangedNative for that). */
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnAssetImportedNative, uint64 /*AssetId*/, const TArray<UObject*>& /*ImportedObjects*/);

/**
 * @brief Per-call waiter that correlates an async get_blob_download_url reply back to the
 *        (asset, format) it was minted for.
 *
 * The generated procedure callback is a dynamic delegate carrying only (Context, Result,
 * bSuccess) — no asset id or format, and on a failure envelope no URL to match against —
 * so a single shared handler on the subsystem can't tell which request a reply belongs to.
 * One lightweight waiter per in-flight presign remembers that context and forwards the
 * reply. Kept alive by the subsystem's PresignWaiters map (a UPROPERTY) for the round-trip;
 * the weak Owner makes a reply that lands after the subsystem tears down a no-op. Mirrors
 * UTurboTwinBlobPresignWaiter (AssetMountSubsystem.h:40-74), generalized with a Format field
 * since this subsystem downloads more than one rendition kind.
 */
UCLASS()
class UTurboTwinEditorPresignWaiter : public UObject
{
	GENERATED_BODY()

public:
	/** asset_module Asset.asset_id this presign is for. */
	uint64 AssetId = 0;
	/** Lowercase rendition format this presign's download is for. */
	FString Format;
	/** AssetFile.filename — supplies the cache leaf's extension fallback. */
	FString Filename;
	/** AssetFile.hash (BLAKE3) — the cache leaf's content address. */
	FString Hash;
	/** AssetFile.size_bytes — the download integrity/progress size. */
	int64 ExpectedSize = 0;
	/** Subsystem to forward the reply to; weak so a torn-down subsystem no-ops. */
	TWeakObjectPtr<UTurboTwinAssetImportSubsystem> Owner;

	/** Non-empty = this presign is for a non-primary version file (texture sibling) of the
	 *  staging keyed by this string — the reply routes to HandleVersionFilePresignResult
	 *  instead of the primary-download path. Empty = primary rendition presign (default). */
	FString VersionFileKey;

	/** Bound to FTTaOnGetBlobDownloadUrlComplete; forwards to the subsystem. */
	UFUNCTION()
	void OnComplete(const FTTaProcedureEventContext& Context, const FString& Result, bool bSuccess);
};

/**
 * @brief Editor-time data layer for the Assets tab: subscribes the asset module's browse
 *        tables and answers dropdown-format / asset-list queries.
 *
 * Mirrors UTurboTwinAssetMountSubsystem's subscription pattern (`my_asset` /
 * `my_asset_rendition` / `my_asset_file` / `asset_metadata` on one builder;
 * `rendition_preference` isolated on its own builder for deploy-skew safety — see
 * AssetMountSubsystem.cpp:89-138) but is editor-scoped (UEditorSubsystem, no PIE
 * dependency needed) and format-generic rather than pak-only.
 *
 * Pure data layer for this task: no download/import logic lives here yet. Task 2 extends
 * these same two files with the download path (State transitions through Downloading,
 * real Progress, Error); import into UAssets is a later increment entirely. UI consumers
 * (Task 4's SAssetListWidget) pull via ListAssets()/GetDropdownFormats() and refresh on
 * OnDataChangedNative — the row-change handlers below deliberately do not cache per-row
 * deltas, they just tell the UI "re-pull".
 */
UCLASS()
class TURBOTWINEDITOR_API UTurboTwinAssetImportSubsystem : public UEditorSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** True once the initial snapshot for the asset-browse table subscription has applied. */
	bool IsDataReady() const { return bTablesApplied; }

	/**
	 * Request an OnDataChangedNative broadcast, coalesced to one per core-ticker tick. A
	 * subscription snapshot fires OnInsert once per row, and each of those used to rerun the
	 * Assets tab full ListAssets (import-record loads, file probes) synchronously in the same
	 * frame, freezing the editor on sign-in. Public so a local change the subsystem does not
	 * observe itself (a pak export landing on disk) can rebuild the lists the same way.
	 */
	void MarkDataChanged();

	/**
	 * @brief Effective dropdown format list for the "unreal" client kind.
	 *
	 * The set is what `my_asset_rendition` actually carries in this project; the
	 * `rendition_preference` row for `client_type = "unreal"` only ORDERS it (preferred
	 * formats first, in row order, then anything else present that the row doesn't name).
	 * Formats the preference row names but no asset here has are dropped — listing them
	 * would offer a dropdown entry whose every row reads "not available". On a miss (org
	 * module not yet republished with the table, or nobody has configured it) the list is
	 * the observed formats filtered to the glb/usd family.
	 *
	 * @param OutImportable Parallel array: true when the editor can actually import that
	 *                       format (glb, fbx, usd, usda, usdc, usdz). A "pak" (or any other)
	 *                       entry is still listed but flagged false so the UI can grey it
	 *                       out with a "Not importable in the editor" tooltip.
	 * @return Ordered, lowercase format identifiers.
	 */
	TArray<FString> GetDropdownFormats(TArray<bool>& OutImportable) const;

	/**
	 * @brief Assets visible under the current scope filter, joined with their available
	 *        formats and download state for @p SelectedFormat.
	 *
	 * Scope filter (presentation-only — the server already enforces grants via
	 * the `my_*` views): when `TurboTwinConfig::GetProjectName()` is non-empty, keeps rows
	 * scoped to that project or the org-wide "turbotwin" scope; when empty, keeps every row
	 * the subscription delivered.
	 *
	 * @param SelectedFormat Rendition format the dropdown currently has selected
	 *                       (case-insensitive). Empty = "all": each row resolves against
	 *                       its own best importable format.
	 * @param AllowedFormats Only with an empty @p SelectedFormat: limits that per-row
	 *                       best-format pick to these (lowercase) formats, so a row carrying
	 *                       none of them gets an empty ResolvedFormat. Empty = no limit.
	 * @return One entry per visible asset; State/CachePath reflect @p SelectedFormat
	 *         specifically (a different format selection changes these, not Formats).
	 */
	TArray<FEditorAssetEntry> ListAssets(const FString& SelectedFormat, const TArray<FString>& AllowedFormats = TArray<FString>()) const;

	/**
	 * @brief Write @p SourceHash as `source_hash` into a live pak file's `mount` metadata,
	 *        keeping every other field, without publishing a new version.
	 *
	 * For paks published before source stamping. The caller vouches that the pak was cooked
	 * from @p SourceHash. Calls `register_asset_metadata` (upsert on file + key; needs write
	 * rights on the asset's scope); the row update refreshes the list.
	 * @return False with @p OutError when not connected or the file has no `mount` row.
	 */
	bool RecordLivePakSource(uint64 VersionId, uint64 FileId, const FString& SourceHash, FString& OutError) const;

	/**
	 * @brief The locally exported pak for an import slug, or empty when none is on disk.
	 *
	 * The exporter writes {Stem}.pak where Stem is @p Slug minus its trailing _{AssetId}
	 * uniquifier. The PakDir copy wins over the OnDemand/ publish staging copy, whose mtime
	 * is the copy time rather than the export time.
	 */
	static FString FindLocalPakPath(const FString& Slug, uint64 AssetId);

	/**
	 * @brief Download @p AssetId's @p Format rendition into the local cache (*        per-row manual Download button).
	 *
	 * Fire-and-observe: does not take a callback. Progress is polled via
	 * GetDownloadProgress()/GetDownloadState() (also reflected in ListAssets()), and
	 * OnDataChangedNative fires on every state transition so a bound widget can just
	 * re-pull. No-op if @p AssetId/@p Format is already Downloading. A cache hit resolves
	 * (almost) synchronously to Downloaded without an HTTP request.
	 *
	 * @param AssetId asset_module Asset.asset_id to download.
	 * @param Format  Rendition format to download (case-insensitive).
	 * @param bForceImport Import even when the import record says this exact content was
	 *        imported already (the row's Reimport action); otherwise such a download stops
	 *        at Downloaded/Imported.
	 */
	void DownloadRendition(uint64 AssetId, const FString& Format, bool bForceImport = false);

	/**
	 * @brief Queue a Download for every listed asset that has @p Format and isn't already
	 *        cached (toolbar Sync All).
	 *
	 * Sequential, one at a time — the next queued asset starts from FinishDownload once the
	 * current one resolves (success or failure; one bad asset doesn't stall the rest of the
	 * batch). Re-invoking while a sync is already running is IGNORED (logged, no-op) — it
	 * does not replace the in-flight queue, since the old head's download is still running
	 * and starting a second one concurrently would violate the sequential contract.
	 *
	 * @param Format Rendition format to sync (case-insensitive). Empty = each asset's own
	 *        best format, as ListAssets resolves it.
	 * @param AllowedFormats Only with an empty @p Format: ListAssets' per-row format limit.
	 * @param OnlyAssetIds When non-empty, restrict the pass to these asset ids
	 *        (the Assets tab's row checkboxes — "Sync Selected"). Empty = all.
	 */
	void SyncAll(const FString& Format, const TArray<FString>& AllowedFormats, const TSet<uint64>& OnlyAssetIds = TSet<uint64>());

	/**
	 * @brief Import every listed asset of @p Format that is already in the local cache but not
	 *        yet imported (toolbar Import All).
	 *
	 * The exact complement of SyncAll: that one is a DOWNLOAD pass and skips anything already
	 * cached, so once a project is fully synced it has nothing to do and the only way to import
	 * is the per-row Import button, one asset at a time. This queues those rows instead, reusing
	 * the same sequential SyncQueue machinery (one at a time, a failure advances rather than
	 * stalls) — so the two can never run concurrently, and re-invoking during either is ignored.
	 *
	 * Queues Downloaded (cached, never imported) and ImportFailed (cached, import needs another
	 * go). Imported rows are left alone unless @p bReimport (toolbar Reimport All), which also
	 * queues them and forces each import like the per-row Reimport action: same cached file,
	 * current import code and settings.
	 *
	 * Like the per-row Import button this drives the import through DownloadRendition's cache-hit
	 * fast path, so it obeys UTurboTwinImportSettings::bAutoImportAfterDownload; with that off it
	 * would re-verify hashes and import nothing, and logs a Warning saying so rather than
	 * silently doing nothing.
	 *
	 * @param Format Rendition format to import (case-insensitive). Empty = each asset's own
	 *        best format, as ListAssets resolves it.
	 * @param AllowedFormats Only with an empty @p Format: ListAssets' per-row format limit.
	 * @param OnlyAssetIds When non-empty, restrict the pass to these asset ids
	 *        (the Assets tab's row checkboxes — "Import Selected"). Empty = all.
	 * @param bReimport Also re-import Imported rows, forced.
	 */
	void ImportAllCached(const FString& Format, const TArray<FString>& AllowedFormats, const TSet<uint64>& OnlyAssetIds = TSet<uint64>(), bool bReimport = false);

	/**
	 * @brief Import @p CachedFilePath (a rendition already downloaded into the local cache)
	 *        for @p AssetId into the content browser (the download->import chain).
	 *
	 * GLB: builds a transient UInterchangeGenericAssetsPipeline from UTurboTwinImportSettings
	 * (combine/Nanite/materials), roots it for the duration of the async import, and hands it
	 * plus the user's GlbUserPipelines to UInterchangeManager::ImportAssetAsync —
	 * FinishImport is the completion callback (success or failure) that writes provenance,
	 * broadcasts OnAssetImportedNative, and unblocks a waiting SyncAll chain. USD formats are
	 * routed through the USD branch (the root kind + collapse path); any other format fails immediately. Sets State=Importing synchronously
	 * before returning (see EEditorAssetDownloadState).
	 *
	 * Callers (FinishDownload's success path, both the fresh-download and cache-hit routes)
	 * are expected to have already confirmed @p CachedFilePath exists on disk.
	 *
	 * Re-entrancy guard up front (DownloadRendition's Downloading/Importing check is the
	 * primary gate against a second call for the same pair — this is defense-in-depth for the
	 * paths that reach StartImport directly, e.g. FinishDownload's auto-import hop).
	 *
	 * Resolves ResolveDestinationPath(AssetId) exactly once and threads it through to
	 * FinishImport (both the GLB async completion capture and the USD synchronous call site)
	 * rather than letting FinishImport re-derive it later — see FinishImport's @p DestPath doc.
	 *
	 * @param AssetId        asset_module Asset.asset_id being imported.
	 * @param Format         Rendition format (case-insensitive; lowercased internally).
	 * @param CachedFilePath Absolute path to the already-downloaded source file (see
	 *                       ResolveCachePath).
	 */
	void StartImport(uint64 AssetId, const FString& Format, const FString& CachedFilePath);

	/**
	 * @brief Whole-file download progress for @p AssetId's in-flight download, in [0,1].
	 *
	 * Tracked per-asset (not per-format — only one format's download is ever in flight for
	 * a given asset at a time in this UI). Returns 0 when nothing is tracked for @p AssetId
	 * (never started, or already resolved) and -1 when the expected size is unknown
	 * (indeterminate — callers should pulse rather than ramp).
	 */
	float GetDownloadProgress(uint64 AssetId) const;

	/**
	 * @brief Download state for @p AssetId's @p Format rendition specifically.
	 *
	 * Same computation ListAssets() uses per-row, exposed standalone for callers (Task 4's
	 * per-row Download button) that have an (AssetId, Format) pair without a full
	 * FEditorAssetEntry on hand. Downloading/Error come from the live download tracker;
	 * Downloaded/Available/NotAvailable fall back to a cache-file + rendition-existence
	 * check when no transient download is tracked.
	 */
	EEditorAssetDownloadState GetDownloadState(uint64 AssetId, const FString& Format) const;

	/**
	 * @brief (Re)generate the export-time `UCookedUsdManifest` for (@p AssetId, @p Format)
	 *        from the CURRENT content of its imported asset folder — captures material tweaks made after the original import, unlike a
	 *        manifest baked once at import time.
	 *
	 * Single-entry-per-static-mesh: reads @p AssetId/@p Format's `UTurboTwinImportRecord`
	 * (FindImportRecord's `ImportedObjectPaths`), loads each as a `UStaticMesh`, and emits one
	 * `FCookedUsdPrimEntry` per resolved mesh with `PrimPath` = the mesh's name,
	 * `RelativeTransform` = Identity (combined imports already bake world transforms into
	 * vertex data), and `Materials` = the mesh's CURRENT static-material slots in slot order.
	 * A translucent split's halves are separate recorded meshes, so `TranslucentMesh` stays null.
	 * A recorded point cloud goes into the manifest's `PointClouds` instead. Saved via the
	 * CreatePackage -> NewObject<UCookedUsdManifest> -> UPackage::Save -> AssetCreated idiom
	 * (USDToNaniteCommandlet.cpp:2214-2245), overwriting any manifest already at that path.
	 *
	 * Destination folder is `ResolveDestinationPath(AssetId)`'s live-connection resolution
	 * when available, falling back to a direct on-disk scan for an existing
	 * `"<slug>_<AssetId>"` folder under `UTurboTwinImportSettings::DestinationRoot` — the
	 * fallback is what actually fires for this task's only caller,
	 * `UTurboTwinPakExportCommandlet`: it runs in its own process with no live Spacetime
	 * connection (see that class's doc comment), so `ResolveDestinationPath`'s Name lookup
	 * always misses and would otherwise resolve the wrong ("Asset_{id}") folder.
	 *
	 * The manifest itself is written one level deeper than @p AssetId's import folder, at
	 * `{DestPath}/{Slug}/CookedManifest` (i.e. `{DestinationRoot}/{Slug}/{Slug}/CookedManifest`
	 * — the "duplicated-leaf" shape USDToNaniteCommandlet's own cook targets already use, see
	 * PakCookShared.h's `RunBatchedCook` doc example), matching the runtime
	 * `Root/Stem/Stem/CookedManifest` manifest-object contract
	 * (`LoadCookedMeshFromMountedPak`, TwinVisualModelComponent.cpp:1353-1410 — the
	 * Format=pak/AssetModule OnDemand-mount consumer; NOT TryLoadCookedStaticMesh's
	 * fixed-root CookedPak mode) once the pak's deep per-asset mount is resolved via
	 * `FTurboTwinPakLoader::DeriveUfsRoot` (TurboTwinPakLoader.cpp:159) — see
	 * `UTurboTwinPakExportCommandlet.cpp`'s mount-shape verification comment for the full
	 * worked-out string.
	 *
	 * @param OutManifestPackagePath Content path of the saved manifest package (WITHOUT the
	 *        `.CookedManifest` object suffix), e.g. `/Game/TurboTwinImports/Foo_123/Foo_123/CookedManifest`.
	 *        Empty on failure.
	 * @param OutBoundsCm Union AABB (centimeters) of every resolved mesh or point cloud,
	 *        Identity-transformed ("combined imports have baked transforms" — no per-entry
	 *        transform to apply). Untouched/zero on failure.
	 * @return false (logged) when no import record / no imported objects / no resolvable mesh
	 *         or point cloud is found, or the manifest package fails to create/save.
	 */
	bool BuildExportManifest(uint64 AssetId, const FString& Format, FString& OutManifestPackagePath, FBox& OutBoundsCm, bool* OutHasPayloadActors = nullptr, const TSet<FString>* ExcludedPayloadClasses = nullptr);

	/**
	 * @brief Scan one import folder for Blueprints deriving from ATwinPayloadActor.
	 * @return Generated-class object paths, name-sorted (deterministic spawn order).
	 *         The export dialog lists these with checkboxes; BuildExportManifest
	 *         runs the same scan minus whatever the author unchecked.
	 */
	static TArray<FString> FindPayloadClassPaths(const FString& ImportFolderPath);

	/** Fired after any table-applied / row-change event that could affect the two queries above. */
	FOnEditorAssetDataChanged OnDataChangedNative;

	/** Fired once per successful import — see FOnAssetImportedNative's doc comment. */
	FOnAssetImportedNative OnAssetImportedNative;

	//~ Begin USTDBConnectionManager delegate handlers (AddDynamic requires UFUNCTION; kept
	//~ public rather than protected to match UTurboTwinEditorAuthSubsystem's precedent).
	UFUNCTION()
	void HandleAssetConnected(UTTaDbConnection* Connection, FSpacetimeDBIdentity Identity);

	UFUNCTION()
	void HandleAssetDisconnected(const FString& Error);

	/** Bound to the asset-browse subscription's OnApplied. */
	UFUNCTION()
	void HandleTablesApplied(FTTaSubscriptionEventContext Context);
	//~ End connection-manager delegate handlers

	//~ Begin row-change handlers — each just broadcasts OnDataChangedNative; the UI re-pulls
	//~ via ListAssets()/GetDropdownFormats() rather than these caching per-row deltas.
	UFUNCTION()
	void HandleMyAssetInsert(const FTTaEventContext& Context, const FTTaAssetType& NewRow);

	UFUNCTION()
	void HandleMyAssetUpdate(const FTTaEventContext& Context, const FTTaAssetType& OldRow, const FTTaAssetType& NewRow);

	UFUNCTION()
	void HandleMyAssetDelete(const FTTaEventContext& Context, const FTTaAssetType& DeletedRow);

	UFUNCTION()
	void HandleMyAssetRenditionInsert(const FTTaEventContext& Context, const FTTaAssetRenditionType& NewRow);

	UFUNCTION()
	void HandleMyAssetRenditionUpdate(const FTTaEventContext& Context, const FTTaAssetRenditionType& OldRow, const FTTaAssetRenditionType& NewRow);

	UFUNCTION()
	void HandleMyAssetRenditionDelete(const FTTaEventContext& Context, const FTTaAssetRenditionType& DeletedRow);

	UFUNCTION()
	void HandleMyAssetVersionInsert(const FTTaEventContext& Context, const FTTaAssetVersionType& NewRow);

	UFUNCTION()
	void HandleMyAssetVersionUpdate(const FTTaEventContext& Context, const FTTaAssetVersionType& OldRow, const FTTaAssetVersionType& NewRow);

	/** asset_metadata rows carry a live pak's `source_hash` (RecordLivePakSource, a publish). */
	UFUNCTION()
	void HandleAssetMetadataInsert(const FTTaEventContext& Context, const FTTaAssetMetadataType& NewRow);

	UFUNCTION()
	void HandleAssetMetadataUpdate(const FTTaEventContext& Context, const FTTaAssetMetadataType& OldRow, const FTTaAssetMetadataType& NewRow);
	//~ End row-change handlers

private:
	/**
	 * Subscribe `my_asset` / `my_asset_rendition` / `my_asset_file` / `asset_metadata` on one
	 * builder (OnApplied -> HandleTablesApplied), plus `rendition_preference` on its OWN
	 * builder — deploy-skew isolation, see AssetMountSubsystem.cpp:121-137. Safe to call
	 * repeatedly (e.g. on reconnect).
	 */
	void SubscribeAssetTables();

	/** Bind the six MyAsset/MyAssetRendition row-change handlers above, once per connection. */
	void BindRowDelegates();

	/** One-shot ticker callback armed by MarkDataChanged: broadcasts once, returns false. */
	bool FlushDataChanged(float DeltaTime);

	/** `{ProjectSavedDir()}/TurboTwinImports/Cache/{AssetId}/`. */
	FString GetAssetCacheDir(uint64 AssetId) const;

	/**
	 * @brief Best-effort: is the CURRENT version's file for (@p AssetId, @p Format) already
	 *        cached on disk?
	 *
	 * The runtime downloader's cache test (UTurboTwinAssetMountSubsystem::DownloadPakDirect)
	 * applied to state display: resolve the
	 * current version's expected `{hash}.{ext}` leaf from the subscription (ResolveDownload)
	 * and FileExists exactly that path — never a directory scan, so a stale sibling version's
	 * leaf can neither read as "Downloaded" nor shadow the real one. False while the
	 * subscription rows are still applying (self-heals on the next data-changed refresh) and
	 * for legacy chunked renditions (not downloadable from the editor). ListAssets inlines a
	 * batched twin of this over pre-gathered maps — keep the two in sync.
	 *
	 * @param Format  Lowercase rendition format (e.g. "glb").
	 * @param OutPath Set to the expected cache leaf's full path on a true return.
	 */
	bool FindCurrentCachedFile(uint64 AssetId, const FString& Format, FString& OutPath) const;

	/** Outcome of resolving a rendition's download info from the Spacetime subscription. */
	enum class EResolve : uint8
	{
		/** Found a usable rendition + primary file with a persisted download_url. */
		Ready,
		/** Rows are present but the primary file has no download_url — the caller must
		    mint a fresh read presign via get_blob_download_url(BlobPath) first. */
		NeedsPresign,
		/** Required rows aren't in the subscription cache yet — retryable. */
		NotLoadedYet,
		/** Rows are present but unusable (e.g. legacy chunked rendition). Caller should
		    fail immediately — retrying won't help. */
		PermanentError,
	};

	/**
	 * @brief Resolve (@p AssetId, @p Format)'s download info from the asset-browse
	 *        subscription. Pure read against the local client cache; no network.
	 *
	 * Generalized from UTurboTwinAssetMountSubsystem::ResolvePakDownload
	 * (AssetMountSubsystem.cpp:696-785): matches any format (not just "pak") and DROPS the
	 * AssetMetadata(key="mount") step entirely — this download path has nothing to mount.
	 * A primary file with @c ChunkCount>0 (a pre-whole-file-switch upload) is
	 * ::PermanentError here — unlike the runtime pak path, the editor has no launcher
	 * fallback to reassemble chunks.
	 *
	 * @return ::Ready with OutUrl/OutFilename/OutHash/OutSize populated; ::NeedsPresign
	 *         with OutBlobPath populated (OutUrl empty) when the file is whole but unsigned;
	 *         ::NotLoadedYet when the needed rows aren't cached yet (retryable); or
	 *         ::PermanentError with @p OutError set.
	 */
	EResolve ResolveDownload(
		uint64 AssetId,
		const FString& Format,
		FString& OutUrl,
		FString& OutFilename,
		FString& OutHash,
		int64& OutSize,
		FString& OutBlobPath,
		FString& OutError) const;

	/**
	 * @brief Resolve + start the download for (@p AssetId, @p Format), retrying the resolve
	 *        a bounded number of times while the subscription is still applying.
	 *
	 * Mirrors UTurboTwinAssetMountSubsystem::TryResolveAndDownload, but the retry is a
	 * one-shot FTSTicker (0.5s, max 20 attempts — ResolveMaxAttempts/ResolveRetrySeconds in
	 * the .cpp), NOT a world/GameInstance timer: UEditorSubsystem has neither.
	 */
	void TryResolveAndDownload(uint64 AssetId, const FString& Format, int32 AttemptsRemaining);

	/**
	 * @brief Download @p Format's resolved file directly from @p DownloadUrl into the local
	 *        cache. Mirrors UTurboTwinAssetMountSubsystem::DownloadPakDirect
	 *        (AssetMountSubsystem.cpp:787-913) minus the mount call — completion goes to
	 *        FinishDownload instead of MountAfterDownload.
	 *
	 * Cache-hit fast path: the content-addressed leaf simply EXISTING is proof enough (named
	 * after @p Hash, written atomically). Otherwise issues an HTTP GET straight to blob
	 * storage and writes the bytes via a .tmp-then-rename atomic swap.
	 */
	void StartHttpDownload(
		uint64 AssetId,
		const FString& Format,
		const FString& DownloadUrl,
		const FString& Filename,
		const FString& Hash,
		int64 ExpectedSize);

	/**
	 * @brief Mint an on-demand read presign for @p BlobPath, then download the rendition.
	 *
	 * The broker path: a whole-file rendition whose AssetFile.download_url is unset by
	 * design (broker uploads persist no long-lived read SAS). Calls the asset module's
	 * get_blob_download_url(blob_path) procedure and, on a successful reply, feeds the fresh
	 * URL into StartHttpDownload. Async; correlation rides a per-call
	 * UTurboTwinEditorPresignWaiter (the dynamic callback carries no asset id/format).
	 */
	void PresignAndDownload(
		uint64 AssetId,
		const FString& Format,
		const FString& BlobPath,
		const FString& Filename,
		const FString& Hash,
		int64 ExpectedSize);

	/**
	 * @brief Handle a get_blob_download_url reply forwarded by a presign waiter.
	 *
	 * Drops the waiter, unwraps the module's {success,data:{url}} envelope, and either
	 * starts StartHttpDownload with the fresh URL or fails the download (bad envelope / call
	 * failure). Called from the game thread by UTurboTwinEditorPresignWaiter::OnComplete.
	 */
	void HandleBlobPresignResult(
		uint64 AssetId,
		const FString& Format,
		const FString& Filename,
		const FString& Hash,
		int64 ExpectedSize,
		const FString& Result,
		bool bSuccess);

	/**
	 * @brief Resolve the on-disk cache path for (@p AssetId, @p Format)'s primary file.
	 *
	 * `{GetAssetCacheDir(AssetId)}/{Hash}.{ext}` — content-addressed by BLAKE3 hash, so a
	 * republished version can never alias an older download. Extension is taken from
	 * @p Filename, defaulting to @p Format when @p Filename has none. Mirrors
	 * UTurboTwinAssetMountSubsystem::ResolveCachePath (AssetMountSubsystem.cpp:1193-1229).
	 *
	 * @param bQuietHashFallback Suppress the loud empty-hash-fallback warning — pass true
	 *        from per-row state checks (ListAssets / FindCurrentCachedFile), which would
	 *        otherwise repeat it on every UI refresh; download starts keep it loud.
	 */
	FString ResolveCachePath(uint64 AssetId, const FString& Format, const FString& Hash, const FString& Filename, bool bQuietHashFallback = false) const;

	/**
	 * @brief Best-effort: delete every OTHER @p Format cache leaf in @p AssetId's cache
	 *        directory once @p KeepPath is confirmed on disk.
	 *
	 * Unlike UTurboTwinAssetMountSubsystem::PruneCacheSiblings (which owns a pak-only cache
	 * dir and can safely sweep everything), this subsystem's per-asset cache directory can
	 * hold multiple renditions side by side (e.g. a cached .glb next to a cached .usd for
	 * the same asset) — pruning is scoped to @p Format's own extension so a sibling format's
	 * cached file is never touched.
	 */
	void PruneCacheSiblings(uint64 AssetId, const FString& Format, const FString& KeepPath) const;

	/**
	 * @brief Record (@p AssetId, @p Format)'s download outcome, broadcast the change, and —
	 *        if this was the head of an active SyncAll queue — start the next one.
	 *
	 * On success, clears the transient Downloading/Error entry so subsequent State reads
	 * fall through to the cache-file-presence check (Downloaded). On failure, leaves an
	 * Error entry with @p Error until the next DownloadRendition() attempt for the same pair.
	 * @p CachePath is the content-addressed path when known (used to release the InFlight
	 * dedup slot) — empty when the failure happened before a path was resolved.
	 */
	void FinishDownload(uint64 AssetId, const FString& Format, const FString& CachePath, bool bOk, const FString& Error);

	/**
	 * @brief Stage the downloaded version's WHOLE file set under real filenames, then import.
	 *
	 * Multi-file rendition versions: an fbx/obj primary can reference sibling
	 * texture files by relative path, so importing the lone content-addressed `{hash}.{ext}`
	 * leaf loses every external texture. This copies the primary into
	 * `{GetAssetCacheDir}/v{VersionId}/{real filename}`, downloads each missing non-primary
	 * AssetFile of the same version next to it (direct `download_url` GET, else a
	 * get_blob_download_url presign, since broker uploads persist no URL), evicts stale
	 * `v*` staging dirs of older versions, and finally calls StartImport. Interchange then
	 * resolves texture refs from the staging dir, and the imported assets get the real
	 * filename instead of a BLAKE3 hash.
	 *
	 * Sibling failures are warn-and-continue — the mesh still imports (matching the old
	 * zero-sibling behavior); only the primary is load-bearing. Every path through here
	 * eventually calls StartImport (the SyncAll chain advance relies on it).
	 */
	void EnsureVersionFilesThenImport(uint64 AssetId, const FString& Format, const FString& CachePath);

	/** Pop and fetch the next pending version file of the staging at @p Key; StartImport when
	 *  the queue drains. See EnsureVersionFilesThenImport. */
	void FetchNextVersionFile(const FString& Key);

	/** HTTP GET one version-file sibling into the staging dir (atomic .tmp write, size check),
	 *  then FetchNextVersionFile — success or warn-and-skip alike. */
	void DownloadVersionFile(const FString& Key, const FString& Filename, const FString& Url, int64 ExpectedSize);

	/** get_blob_download_url reply for a version-file sibling (waiter had VersionFileKey set):
	 *  GET the fresh URL into the staging dir, then FetchNextVersionFile. */
	void HandleVersionFilePresignResult(const FString& Key, const FString& Filename, int64 ExpectedSize, const FString& Result, bool bSuccess);

	/** The current primary AssetFile's filename for @p VersionId, or empty when the rows
	 *  aren't cached (no connection / subscription not applied). Used to locate the
	 *  real-filename staged primary at import time. */
	FString PrimaryFilenameForVersion(uint64 VersionId) const;

	/** Pop the next queued asset (if any) and start its download; clears sync state when the
	 *  queue drains. See SyncAll. */
	void StartNextSyncDownload();

	/**
	 * @brief Defer a SyncAll queue advance to a fresh stack frame via a one-shot, zero-delay
	 *        FTSTicker, instead of calling StartNextSyncDownload() inline.
	 *
	 * Review finding: a cache-hit download resolves synchronously (StartHttpDownload ->
	 * FinishDownload), and a synchronous import completion (the whole USD ImportFromFile
	 * branch, plus any failure path in either branch) calls FinishImport inline too. Calling
	 * StartNextSyncDownload() directly from either completion handler therefore chains
	 * FinishDownload -> StartImport -> FinishImport -> StartNextSyncDownload ->
	 * DownloadRendition -> ... one full nested cycle PER QUEUED ITEM inside a single call
	 * stack — a Sync All over already-cached USD assets recurses without bound. Routing the
	 * advance through the core ticker (0.0f delay = next tick, not "now") unwinds the stack
	 * between items; the TWeakObjectPtr guard mirrors TryResolveAndDownload's retry ticker.
	 * Both FinishDownload's non-import advance and FinishImport's advance use this — SyncAll's
	 * own initial kickoff does not (it's the top of the chain, not a recursive continuation).
	 */
	void DeferStartNextSyncDownload();

	// ─────────────────────────────────────────────────────────────────────────
	// import engine (GLB via Interchange) + download->import chain + provenance.
	// ─────────────────────────────────────────────────────────────────────────

	/**
	 * @brief Completion for StartImport (success or failure) — the import-side counterpart to
	 *        FinishDownload.
	 *
	 * Releases the rooted transient pipeline (ImportPipelines), writes provenance on success
	 * (WriteImportRecord) or records ImportFailed with @p Error on failure, broadcasts
	 * OnDataChangedNative always and OnAssetImportedNative on success, and — mirroring
	 * FinishDownload — advances a waiting SyncAll queue regardless of outcome (one failed
	 * import shouldn't stall the batch, same rationale as a failed download), via
	 * DeferStartNextSyncDownload (NOT a direct StartNextSyncDownload call — see that method's
	 * doc for why: a synchronous import completion, e.g. the entire USD branch, would otherwise
	 * recurse the whole download->import cycle inline per queued item). This is the ONLY place
	 * permitted to advance the chain for an import-triggered head; see the design note in
	 * FinishDownload about deferring the advance while an import is pending.
	 *
	 * @param DestPath        Caller's already-resolved ResolveDestinationPath(AssetId) (see
	 *                        StartImport), threaded through rather than re-derived here — a
	 *                        my_asset.Name change between StartImport and this completion must
	 *                        not point the provenance record (WriteImportRecord) at a different
	 *                        slug folder than the one the objects actually landed in.
	 * @param VersionId       asset_module AssetVersion.version_id the import was sourced from
	 *                        (ResolveCurrentVersionId at StartImport time) — 0 if unresolved.
	 * @param RenditionId     asset_module AssetRendition.rendition_id the import was sourced from
	 *                        (ResolveCurrentVersionId's RenditionId out-param at StartImport time,
	 *                        resolved alongside VersionId for the same reason — see WriteImportRecord's
	 *                        pak-export lineage note) — 0 if unresolved (*                        UTurboTwinImportRecord::SourceRenditionId).
	 * @param ImportedObjects Objects Interchange produced; empty on failure.
	 */
	void FinishImport(
		uint64 AssetId,
		const FString& Format,
		const FString& CachedFilePath,
		const FString& DestPath,
		uint64 VersionId,
		uint64 RenditionId,
		bool bOk,
		const FString& Error,
		const TArray<UObject*>& ImportedObjects);

	/**
	 * @brief `{DestinationRoot}/{AssetSlug}/`.
	 *
	 * AssetSlug is the sanitized `my_asset` Name (SanitizeName idiom, copied from
	 * USDToNaniteCommandlet.cpp:324 — not included, this is its own small helper) plus
	 * @p AssetId for uniqueness, falling back to `Asset_{AssetId}` alone when the row isn't in
	 * the asset-browse subscription cache yet.
	 */
	FString ResolveDestinationPath(uint64 AssetId) const;

	/** Content package path of (@p AssetId, @p Format)'s provenance record, under
	 *  ResolveDestinationPath(AssetId) — see UTurboTwinImportRecord / WriteImportRecord. */
	FString GetImportRecordPackagePath(uint64 AssetId, const FString& Format) const;

	/**
	 * @brief Best-effort: does an on-disk UTurboTwinImportRecord already exist for
	 *        (@p AssetId, @p Format), not superseded by a different cached version?
	 *
	 * The record is the proof of import — it travels with the import folder through source
	 * control, while the Saved/ cache never does. True when the record's `{ContentHash}.{ext}`
	 * leaf is cached, or when the record's leaf is missing and @p CurrentVersionLeaf is null
	 * (imported on another machine). False only when @p CurrentVersionLeaf names a leaf with a
	 * different hash (a newer version was downloaded here and pruned the record's leaf), so
	 * that row reads Downloaded.
	 *
	 * @param OutCachedPath Optional (default null) — set to the record's cache leaf when it is
	 *        present (ListAssets' Entry.CachePath source for Imported rows); untouched otherwise.
	 * @param CurrentVersionLeaf Optional (default null): the current version's cache leaf,
	 *        passed only when the caller already confirmed it exists on disk. Null means the
	 *        record alone proves the import; no directory is ever scanned.
	 */
	bool IsAlreadyImported(uint64 AssetId, const FString& Format, FString* OutCachedPath = nullptr, const FString* CurrentVersionLeaf = nullptr) const;

	/**
	 * @brief Read (@p AssetId, @p Format)'s provenance record's ContentHash, if one exists on
	 *        disk. Pure read (on-disk file check + Asset Registry tags, LoadObject only for a
	 *        record saved before those tags existed); false on a miss.
	 *
	 * @param OutImportedObjectPaths Optional (default null) — when non-null, also populated
	 *        with the record's ImportedObjectPaths (Task 4's Assets-tab "Show in Content
	 *        Browser" button; IsAlreadyImported's call site leaves this null since it only
	 *        needs the hash).
	 * @param OutSourceModule Optional (default null): the record's SourceModule field
	 *        (empty on legacy records).
	 */
	bool FindImportRecord(uint64 AssetId, const FString& Format, FString& OutContentHash, TArray<FString>* OutImportedObjectPaths = nullptr, FString* OutSourceModule = nullptr) const;

	/**
	 * @brief Does @p DestPath already hold an ImportRecord_* (any format) stamped with an asset
	 *        module OTHER than the connected one? Disk scan + LoadObject, same shape as
	 *        UTurboTwinPakExportCommandlet::LoadRecordForSlug. Legacy records (empty SourceModule)
	 *        never count as foreign.
	 *
	 * The import-folder slug is `{name}_{assetId}` with a PER-MODULE id, so an asset with the
	 * same name and (by coincidence, low ids are common) the same id in another org resolves to
	 * the same folder; importing into it would overwrite that org's work. StartImport refuses
	 * when this returns true.
	 */
	bool FindForeignImportRecord(const FString& DestPath, FString& OutOwnerModule, FString& OutOwnerAssetName) const;

	/**
	 * @brief Create/overwrite (@p AssetId, @p Format)'s provenance DataAsset under
	 *        @p DestPath and save it to disk.
	 *
	 * Mirrors USDToNaniteCommandlet's SaveCookedManifest (cpp:2334-2375): CreatePackage,
	 * NewObject the DataAsset, MarkPackageDirty, UPackage::Save via FSavePackageArgs, then
	 * FAssetRegistryModule::AssetCreated on success.
	 *
	 * @param RenditionId asset_module AssetRendition.rendition_id the import was sourced from
	 *        (FinishImport's already-resolved value — see its @p RenditionId doc) — stamped onto
	 *        Record->SourceRenditionId (0 = unknown/legacy, matching
	 *        UTurboTwinImportRecord::SourceRenditionId's own doc). Consumed by
	 *        UTurboTwinPakExportCommandlet to populate `.asset.json`'s optional
	 *        `source_rendition_id` lineage field.
	 * @return false (logged) on any package/save failure — the import itself is NOT rolled
	 *         back, it just reads back as Downloaded rather than Imported until a re-import.
	 */
	bool WriteImportRecord(
		uint64 AssetId,
		const FString& Format,
		uint64 VersionId,
		uint64 RenditionId,
		const FString& ContentHash,
		const FString& SourceCachePath,
		const FString& DestPath,
		const TArray<UObject*>& ImportedObjects);

	/** Look up (@p AssetId, @p Format)'s `asset_rendition.current_version_id` (and, via the
	 *  optional @p OutRenditionId, its `rendition_id` — lineage, additive
	 *  over Task 2's original two-out-param form) from the asset-browse subscription (same
	 *  lookup ResolveDownload does internally, exposed standalone since StartImport needs it
	 *  independent of a download resolve). Pure read; false when the row isn't cached yet or has
	 *  no published version — @p OutRenditionId is left untouched on a false return. */
	bool ResolveCurrentVersionId(uint64 AssetId, const FString& Format, uint64& OutVersionId, uint64* OutRenditionId = nullptr) const;

	// ─────────────────────────────────────────────────────────────────────────
	// import engine (USD via a kind=component root prim + stock collapse importer).
	// ─────────────────────────────────────────────────────────────────────────

	/**
	 * @brief USD/usda/usdc/usdz branch of StartImport, split out because it's a
	 *        synchronous flow (unlike the GLB branch's ImportAssetAsync) with its own multi-step
	 *        failure surface: copies @p CachedFilePath to a `Staging/{hash}.{ext}` sibling
	 *        (never edits the content-addressed cache file in place), writes `kind=component`
	 *        on the staged copy's root prim when UTurboTwinImportSettings::bUsdCombineViaKindStamp
	 *        is set (pxr-free `UE::FUsdPrim::SetMetadata` + `UnrealToUsd::ConvertValue` token
	 *        recipe — no bUseRTTI needed), saves the staged copy's root layer, then hands off to
	 *        `IUsdStageImporterModule`'s factory-free `ImportFromFile` with automated, actor-free
	 *        options (render-purpose-only / Nanite threshold driven by settings; kind-collapse
	 *        options are already the engine's own defaults). Calls FinishImport directly (success
	 *        or failure) before returning — there is no async completion delegate here.
	 *
	 * `#if WITH_USD_EDITOR_SUPPORT`; the `#else` arm fails immediately via FinishImport with
	 * "editor built without USD support" so a USD-less editor build never hangs the auto-import
	 * chain / SyncAll on this format.
	 *
	 * @param DestPath  Caller's already-resolved ResolveDestinationPath(AssetId) (see
	 *                  StartImport) — used both as the import's InInitialPackagePath and
	 *                  threaded straight through to every FinishImport call below, rather than
	 *                  re-resolving it (see FinishImport's @p DestPath doc for why that matters).
	 * @param VersionId Already-resolved asset_module AssetVersion.version_id (see StartImport) —
	 *                  threaded straight through to FinishImport.
	 * @param RenditionId Already-resolved asset_module AssetRendition.rendition_id (see
	 *                  StartImport's @p RenditionId, resolved alongside VersionId) — threaded
	 *                  straight through to FinishImport (lineage).
	 */
	void StartUsdImport(uint64 AssetId, const FString& Format, const FString& CachedFilePath, const FString& DestPath, uint64 VersionId, uint64 RenditionId);

	/** Per (AssetId, Format) transient download/import state — only Downloading/Error/
	 *  Importing/ImportFailed live here; Downloaded/Imported/Available/NotAvailable are
	 *  computed on read (see GetDownloadState). */
	struct FEditorDownloadStateEntry
	{
		EEditorAssetDownloadState State = EEditorAssetDownloadState::NotAvailable;
		FString Error;
	};

	/** Active HTTP download, keyed by content-addressed CachePath (not AssetId): a
	 *  current_version flip mid-flight resolves to a different leaf and must start its own
	 *  download rather than coalescing with a stale one, since the two leaves hold
	 *  different content. */
	struct FInFlightDownload
	{
		uint64 AssetId = 0;
		FString Format;
		/** Held so Deinitialize can CancelRequest() — pattern: AssetMountSubsystem.cpp:564-578. */
		TSharedPtr<IHttpRequest, ESPMode::ThreadSafe> HttpRequest;
	};

	/** Waiters forward get_blob_download_url replies back into HandleBlobPresignResult. */
	friend class UTurboTwinEditorPresignWaiter;

	/** True once the CURRENT asset-browse subscription's OnApplied has fired. See IsDataReady. */
	bool bTablesApplied = false;
	/** True once BindRowDelegates has bound the six row-change handlers for the live connection. */
	bool bRowDelegatesBound = false;
	/** True once Initialize has bound USTDBConnectionManager's connect/disconnect delegates. */
	bool bConnDelegatesBound = false;

	/** Set by MarkDataChanged, cleared when FlushDataChanged broadcasts. */
	bool bDataChangedPending = false;
	/** Pending FlushDataChanged ticker; valid while a broadcast is armed. */
	FTSTicker::FDelegateHandle DataChangedTickerHandle;

	/** Dedup registry for in-flight HTTP downloads, keyed by content-addressed cache path. */
	TMap<FString, FInFlightDownload> InFlight;

	/**
	 * @brief BLAKE3 hex of the pak at @p PakPath when the cache entry still matches
	 *        @p Size and @p MTime; otherwise queues one thread-pool hash (deduped by path)
	 *        and returns empty. Results land on the game thread; the last one in flight
	 *        fires OnDataChangedNative. Const because ListAssets is; the state below is mutable.
	 */
	FString GetOrQueuePakHash(const FString& PakPath, int64 Size, const FDateTime& MTime) const;

	/** Local pak hash, keyed by pak path. Paks only change through the exporter, so a
	 *  size + mtime match is exact in practice. */
	struct FPakHashCacheEntry
	{
		int64 Size = -1;
		FDateTime MTime;
		FString Hex;
	};
	mutable TMap<FString, FPakHashCacheEntry> PakHashCache;
	/** Pak paths with a hash job on the thread pool. */
	mutable TSet<FString> PakHashesInFlight;

	/** Transient Downloading/Error state, AssetId -> lowercase format -> entry. */
	TMap<uint64, TMap<FString, FEditorDownloadStateEntry>> DownloadStates;

	/** Per-asset whole-file download progress in [0,1] (-1 = indeterminate size). See
	 *  GetDownloadProgress. */
	TMap<uint64, float> DownloadProgress;

	/** `"{AssetId}:{Format}"` keys of downloads that must import even when the record says
	 *  the content was imported already (DownloadRendition's bForceImport); FinishDownload
	 *  consumes them. */
	TSet<FString> ForceImportKeys;

	/**
	 * In-flight on-demand presign waiters, keyed by `"{AssetId}:{Format}"` (NOT AssetId
	 * alone — two different formats of the same asset can each have a presign in flight
	 * concurrently, e.g. a manual Download click while SyncAll is mid-run on another
	 * format; keying by AssetId alone would let the second Add() overwrite/orphan the
	 * first waiter's only UPROPERTY ref, letting it get GC'd before its reply and leaving
	 * that (asset, format) stuck in Downloading forever). Holds the per-call UObject alive
	 * (its bound dynamic delegate is only a weak ref) for the get_blob_download_url
	 * round-trip; removed when the reply lands (HandleBlobPresignResult) and cleared en
	 * masse on teardown.
	 */
	UPROPERTY()
	TMap<FString, TObjectPtr<UTurboTwinEditorPresignWaiter>> PresignWaiters;

	/** One pending non-primary file of a version being staged for import. */
	struct FPendingVersionFile
	{
		FString Filename;
		/** Whole-file read URL when the upload persisted one; empty → presign via BlobPath. */
		FString DownloadUrl;
		FString BlobPath;
		int64 SizeBytes = 0;
	};

	/** An in-progress version-file staging (see EnsureVersionFilesThenImport), keyed by
	 *  MakeAssetFormatKey in VersionStagings. */
	struct FVersionFileStaging
	{
		uint64 AssetId = 0;
		FString Format;
		/** Content-addressed primary leaf — what StartImport receives when staging completes. */
		FString PrimaryCachePath;
		/** `{GetAssetCacheDir}/v{VersionId}` — real-filename home the import reads from. */
		FString StageDir;
		TArray<FPendingVersionFile> Pending;
	};
	TMap<FString, FVersionFileStaging> VersionStagings;

	/** Remaining SyncAll queue of (AssetId, lowercase format), head = next to start; see
	 *  StartNextSyncDownload. */
	TArray<TPair<uint64, FString>> SyncQueue;
	/** Format of the asset SyncAll is currently waiting on. Only meaningful while bSyncActive. */
	FString SyncFormat;
	/** AssetId SyncAll is currently waiting on FinishDownload/FinishImport for. 0 when none. */
	uint64 SyncCurrentAssetId = 0;
	/** True while a SyncAll queue is running (empty queue with bSyncActive==false == idle). */
	bool bSyncActive = false;
	/** Every queued download forces its import (ImportAllCached with bReimport). */
	bool bSyncForceImport = false;

	/** Placements captured from the actor hierarchy of the USD import currently in flight, moved
	 *  onto the record by WriteImportRecord. A plain member rather than a FinishImport parameter
	 *  because the USD branch is SYNCHRONOUS (ImportFromFile -> FinishImport -> WriteImportRecord
	 *  with nothing interleaved); StartImport resets it and WriteImportRecord moves it out, so a
	 *  failed USD import cannot leak placements into a later record. Empty on the GLB path. */
	TArray<FTurboTwinImportedMeshPlacement> PendingMeshPlacements;

	/**
	 * Transient Interchange pipelines rooted for the duration of their async GLB import (see
	 * StartImport/FinishImport). Keyed by `"{AssetId}:{Format}"` (MakeAssetFormatKey — same
	 * composite-key rationale as PresignWaiters, generalized to also cover this map).
	 *
	 * Deliberately NOT cleared in Deinitialize: an in-flight ImportAssetAsync call may still be
	 * duplicating this pipeline (UE::Interchange::GeneratePipelineInstance) on a background
	 * task when the subsystem tears down, and dropping this reference then would free the
	 * pipeline out from under it. UInterchangeManager is an engine-lifetime singleton
	 * independent of this subsystem, so the import keeps running either way — see
	 * Deinitialize's comment for the full rationale.
	 */
	UPROPERTY()
	TMap<FString, TObjectPtr<UInterchangeGenericAssetsPipeline>> ImportPipelines;
};
