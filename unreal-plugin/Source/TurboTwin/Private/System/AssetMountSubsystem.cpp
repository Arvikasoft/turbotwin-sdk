// Copyright 2026 Arvikasoft.

#include "System/AssetMountSubsystem.h"
#include "TurboTwinPakLoader.h"

#include "Async/Async.h"
#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformFileManager.h"
#include "Hash/Blake3.h"
#include "GenericPlatform/GenericPlatformFile.h"
#include "Misc/PackageName.h"
#include "HAL/IConsoleManager.h"
#include "ProjectSettings/TurboTwinSettings.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Misc/EngineVersion.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "TimerManager.h"
#include "UObject/Linker.h"
#include "UObject/Package.h"
#include "UObject/UObjectHash.h"
#include "UObject/UObjectIterator.h"
#include "CookedMeshCache.h"
#include "System/TurboTwinGltf.h"
#include "System/TurboTwinPointCloud.h"
#include "System/TurboTwinTileset.h"
#include "System/TurboTwinTilesetProxy.h"
#include "USDMeshCacheTypes.h"
#if WITH_USD_SUPPORT
#include "USDMeshCache.h"
#endif

#include "Helpers/STDBHelperUtilities.h"
#include "STDBConnectionManager.h"
#include "Engine/Engine.h"

// Asset module generated bindings — see scripts/regenerate-bindings.sh `[asset]=...`.
#include "ModuleBindings/TTaSpacetimeDBClient.g.h"
#include "ModuleBindings/Tables/TTaMyAssetTable.g.h"
#include "ModuleBindings/Tables/TTaMyAssetRenditionTable.g.h"
#include "ModuleBindings/Tables/TTaMyAssetFileTable.g.h"
#include "ModuleBindings/Tables/TTaAssetMetadataTable.g.h"
#include "ModuleBindings/Tables/TTaRenditionPreferenceTable.g.h"
#include "ModuleBindings/Tables/TTaAssetSceneNodeTable.g.h"
#include "ModuleBindings/Types/TTaAssetType.g.h"
#include "ModuleBindings/Types/TTaAssetRenditionType.g.h"
#include "ModuleBindings/Types/TTaRenditionPreferenceType.g.h"
#include "ModuleBindings/Types/TTaAssetSceneNodeType.g.h"

DEFINE_LOG_CATEGORY(LogTurboTwinAssetMount);

#if WITH_EDITOR
/** Dev override: mount locally exported paks instead of downloading the published
 *  asset-module renditions. Lets a freshly cooked pak set (Assets tab -> Export) be
 *  tested in PIE BEFORE it is published via
 *  `launcher package-on-demand` — otherwise the first real test of any cooked pak
 *  is production. */
static TAutoConsoleVariable<int32> CVarTTUseLocalExports(
	TEXT("tt.AssetMount.UseLocalExports"), 0,
	TEXT("1 = before resolving an on-demand pak from the asset module, look for a locally exported pak\n")
	TEXT("whose .asset.json lineage sidecar matches the asset id (searched in the project pak directory\n")
	TEXT("and its OnDemand/ subfolder) and mount that instead of downloading. Editor-only dev aid;\n")
	TEXT("assets without a matching local pak fall back to the normal download path."),
	ECVF_Default);

namespace
{
	/** Find a locally exported pak whose `.asset.json` lineage sidecar records
	 *  this asset id. Non-recursive scan of the project pak dir + OnDemand/. */
	bool FindLocalExportedPak(int64 AssetId, FString& OutPakPath)
	{
		const UTurboTwinSettings* Settings = GetDefault<UTurboTwinSettings>();
		if (!Settings)
		{
			return false;
		}
		const FString PakDir = Settings->GetPakDirectory();
		const FString SearchDirs[] = { PakDir, PakDir / TEXT("OnDemand") };
		for (const FString& Dir : SearchDirs)
		{
			TArray<FString> Sidecars;
			IFileManager::Get().FindFiles(Sidecars, *(Dir / TEXT("*.asset.json")), /*Files=*/true, /*Directories=*/false);
			for (const FString& Leaf : Sidecars)
			{
				FString Json;
				if (!FFileHelper::LoadFileToString(Json, *(Dir / Leaf)))
				{
					continue;
				}
				TSharedPtr<FJsonObject> Obj;
				const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
				int64 SidecarAssetId = -1;
				if (!FJsonSerializer::Deserialize(Reader, Obj) || !Obj.IsValid() ||
					!Obj->TryGetNumberField(TEXT("asset_id"), SidecarAssetId) || SidecarAssetId != AssetId)
				{
					continue;
				}
				// "<Stem>.asset.json" -> "<Stem>.pak"
				const FString PakPath = Dir / (Leaf.LeftChop(11) + TEXT(".pak"));
				if (IFileManager::Get().FileExists(*PakPath))
				{
					OutPakPath = PakPath;
					return true;
				}
			}
		}
		return false;
	}
}
#endif // WITH_EDITOR

namespace
{
	/** Local launcher API base — used ONLY by the legacy chunked fallback.
	    Matches turbotwin-launcher/src/local_api.rs::LOCAL_API_PORT (19871). */
	constexpr TCHAR LauncherApiBaseUrl[] = TEXT("http://127.0.0.1:19871");

	/** Asset-module rendition format key this subsystem mounts. */
	const TCHAR* const PakFormat = TEXT("pak");

	/** Rendition format key of the packed 3D Tiles archive OpenTileset serves. */
	const TCHAR* const MountTilesetFormat = TEXT("3dtiles");

	/** The asset_rendition / asset_file / asset_metadata subscription can apply a
	    beat after the connection goes ready, so a RequestMount fired on twin
	    resolve may race ahead of the rows. Retry the resolve a bounded number of
	    times (~10s total) before declaring the asset unavailable. */
	constexpr int32 ResolveMaxAttempts = 20;
	constexpr float ResolveRetrySeconds = 0.5f;

	/** Delay before re-trying a pak transfer that died mid-flight. The resets seen
	    in practice (libcurl 56) arrive with websocket drops that last ~5-10s, so a
	    sub-second retry would land inside the same outage. */
	constexpr float TransferRetrySeconds = 10.f;

	/** Retry budget of a pak transfer: the AttemptsRemaining default of
	    DownloadPakDirect in the header. A transfer retry resumes from the .tmp,
	    so it costs a round trip, not the pak. */
	constexpr int32 DownloadMaxAttempts = 5;

	/** Retry budget of a presign: the AttemptsRemaining default of
	    PresignAndDownload in the header. */
	constexpr int32 PresignMaxAttempts = 2;

	/** The (asset_id, format) row from the caller-scoped my_asset_rendition
	    view, or unset when the connection / row cache isn't ready or no row
	    matches. Iter + predicate: C++ views expose no index accessor / PK find
	    yet. Returned by value; Iter()'s array is a temporary. */
	TOptional<FTTaAssetRenditionType> FindRendition(int64 AssetId, const FString& Format)
	{
		UTTaDbConnection* Conn = FSTDBHelperUtilities::GetAssetConnection();
		if (!Conn || !Conn->Db || !Conn->Db->MyAssetRendition)
		{
			return {};
		}
		const TArray<FTTaAssetRenditionType> Renditions = Conn->Db->MyAssetRendition->Iter();
		const FTTaAssetRenditionType* Row = Renditions.FindByPredicate(
			[AssetId, &Format](const FTTaAssetRenditionType& R)
			{
				return R.AssetId == static_cast<uint64>(AssetId)
					&& R.Format.Equals(Format, ESearchCase::IgnoreCase);
			});
		if (!Row)
		{
			return {};
		}
		return *Row;
	}

	/** A version's primary AssetFile from the my_asset_file view (explicit
	    is_primary wins, else the first file), or unset when no file rows for
	    that version are cached yet. */
	TOptional<FTTaAssetFileType> FindPrimaryFile(uint64 VersionId)
	{
		UTTaDbConnection* Conn = FSTDBHelperUtilities::GetAssetConnection();
		if (!Conn || !Conn->Db || !Conn->Db->MyAssetFile)
		{
			return {};
		}
		const TArray<FTTaAssetFileType> Files = Conn->Db->MyAssetFile->Iter().FilterByPredicate(
			[VersionId](const FTTaAssetFileType& F) { return F.VersionId == VersionId; });
		if (Files.Num() == 0)
		{
			return {};
		}
		const FTTaAssetFileType* Primary = Files.FindByPredicate(
			[](const FTTaAssetFileType& F) { return F.IsPrimary; });
		return Primary ? *Primary : Files[0];
	}

	/** Key of a per-(asset, format) map entry. */
	FString RenditionKey(int64 AssetId, const FString& Format)
	{
		return FString::Printf(TEXT("%lld|%s"), AssetId, *Format.ToLower());
	}

	/** A version's packed tileset archive from the my_asset_file view: the file whose
	    name ends ".3tz" (the primary one wins, else the first), or unset when the
	    version has no such file row cached. Picked by name, since a tileset version
	    may carry other files next to the archive. */
	TOptional<FTTaAssetFileType> FindTilesetArchiveFile(uint64 VersionId)
	{
		UTTaDbConnection* Conn = FSTDBHelperUtilities::GetAssetConnection();
		if (!Conn || !Conn->Db || !Conn->Db->MyAssetFile)
		{
			return {};
		}
		const TArray<FTTaAssetFileType> Archives = Conn->Db->MyAssetFile->Iter().FilterByPredicate(
			[VersionId](const FTTaAssetFileType& F)
			{
				return F.VersionId == VersionId && F.Filename.EndsWith(TEXT(".3tz"), ESearchCase::IgnoreCase);
			});
		if (Archives.Num() == 0)
		{
			return {};
		}
		const FTTaAssetFileType* Primary = Archives.FindByPredicate(
			[](const FTTaAssetFileType& F) { return F.IsPrimary; });
		return Primary ? *Primary : Archives[0];
	}
}

void UTurboTwinAssetMountSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	UE_LOG(LogTurboTwinAssetMount, Log, TEXT("UTurboTwinAssetMountSubsystem initialized."));

	WarnAboutLegacyInProjectCache();

	// Hook the per-org asset module connection so we subscribe to the tables the
	// pak resolver + bounds-proxy spawn read (asset, asset_rendition, asset_file,
	// asset_metadata). The pak download now happens client-side straight from
	// blob storage via AssetFile.download_url — no launcher in the loop.
	if (USTDBConnectionManager* ConnManager = GEngine ? GEngine->GetEngineSubsystem<USTDBConnectionManager>() : nullptr)
	{
		ConnManager->OnAssetModuleConnected.AddDynamic(this, &UTurboTwinAssetMountSubsystem::HandleAssetConnectionReady);
		ConnManager->OnAssetModuleDisconnected.AddDynamic(this, &UTurboTwinAssetMountSubsystem::HandleAssetConnectionLost);
		// In case the connection is already up (PIE restart etc.), subscribe immediately.
		if (ConnManager->IsAssetConnected())
		{
			bAssetModuleEverConnected = true;
			SubscribeAssetTables();
		}
	}
}

void UTurboTwinAssetMountSubsystem::WarnAboutLegacyInProjectCache()
{
	// The download caches used to live under {ProjectDir}/TurboTwin/{Paks/OnDemand,Models}/Cache.
	// Both are staged into packaged builds, and the pak one is also walked by
	// `launcher package-on-demand` (where a cached pak fails the mandatory .mount
	// check). They now live under Saved/, but leftovers from before the move are
	// still on disk and still get packaged, so name them once and let the dev delete.
	const UTurboTwinSettings* Settings = GetDefault<UTurboTwinSettings>();
	if (!Settings)
	{
		return;
	}

	const FString LegacyRoot = Settings->GetLegacyInProjectCacheDirectory();
	const FString Legacy[] = {
		LegacyRoot / TEXT("Paks") / TEXT("OnDemand") / TEXT("Cache"),
		LegacyRoot / TEXT("Models") / TEXT("Cache"),
	};

	for (const FString& Dir : Legacy)
	{
		if (!IFileManager::Get().DirectoryExists(*Dir))
		{
			continue;
		}
		UE_LOG(LogTurboTwinAssetMount, Warning,
			TEXT("Legacy in-project download cache found: %s. The cache moved to %s. "
			     "The old folder is dead weight that still gets STAGED INTO PACKAGED BUILDS "
			     "(and, for the pak one, offered to `launcher package-on-demand` without sidecars). Delete it."),
			*Dir, *Settings->GetDownloadCacheDirectory());
	}

	// Before the shared download cache, the cache sat under {ProjectSavedDir}/TurboTwin,
	// inside each launcher install folder. Not staged, just dead gigabytes. Same path
	// as the live cache for a Shipping build (Unreal already redirects Saved/), so
	// only name it when it is a different folder.
	const FString PreShared = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("TurboTwin")));
	if (!FPaths::IsSamePath(PreShared, Settings->GetDownloadCacheDirectory())
		&& (IFileManager::Get().DirectoryExists(*(PreShared / TEXT("PakCache")))
			|| IFileManager::Get().DirectoryExists(*(PreShared / TEXT("ModelCache")))))
	{
		UE_LOG(LogTurboTwinAssetMount, Warning,
			TEXT("Download cache from before the shared cache found at %s. It is no longer read (the cache is at %s); delete it."),
			*PreShared, *Settings->GetDownloadCacheDirectory());
	}
}

void UTurboTwinAssetMountSubsystem::HandleAssetConnectionReady(UTTaDbConnection* /*Connection*/, FSpacetimeDBIdentity /*Identity*/)
{
	bAssetModuleEverConnected = true;
	SubscribeAssetTables();

	// The per-file asset_scene_node subscriptions died with the old socket, and a
	// visual that already loaded never calls EnsureSceneNodesSubscribed again, so
	// re-issue every recorded file on this connection.
	const TSet<uint64> SceneNodeFileIds = MoveTemp(SceneNodeSubscribedFileIds);
	SceneNodeSubscribedFileIds.Reset();
	for (const uint64 FileId : SceneNodeFileIds)
	{
		SubscribeSceneNodeFile(FileId);
	}

	// A presign still waiting here went out on a socket that has since closed (or
	// was dropped unsent while the new one was still opening). The SDK discards a
	// closed socket's pending procedure callbacks WITHOUT calling them, so that
	// reply is never coming: HandleBlobPresignResult and its retry never run, and
	// the mount would sit in InFlight — holding the terrain gate shut — until
	// teardown. Re-send each on this connection. The old waiter is silenced so a
	// stray late reply cannot start a second download.
	// If the reconnect controller gives up (MaxRetries), these stay parked until a later connection is ready.
	TMap<int64, TObjectPtr<UTurboTwinBlobPresignWaiter>> Lost = MoveTemp(PresignWaiters);
	for (const TPair<int64, TObjectPtr<UTurboTwinBlobPresignWaiter>>& Pair : Lost)
	{
		UTurboTwinBlobPresignWaiter* Waiter = Pair.Value;
		if (!Waiter || !InFlight.Contains(Pair.Key))
		{
			continue;
		}
		Waiter->Owner.Reset();
		UE_LOG(LogTurboTwinAssetMount, Warning,
			TEXT("RequestMount(%lld): presign reply lost to an asset-module disconnect — re-sending on the new connection."),
			Pair.Key);
		PresignAndDownload(Waiter->AssetId, Waiter->BlobPath, Waiter->Filename, Waiter->ExpectedHash,
			Waiter->ExpectedSize, Waiter->MountJson, Waiter->AttemptsRemaining, Waiter->bRepresigned);
	}
	ResendFolderPresigns();
}

void UTurboTwinAssetMountSubsystem::HandleAssetConnectionLost(const FString& /*Error*/)
{
	// The row cache dies with the connection. Anything gating on readiness must
	// see false from here until the fresh subscription's OnApplied re-fires.
	bAssetTablesApplied = false;
}

void UTurboTwinAssetMountSubsystem::SubscribeAssetTables()
{
	// A new subscription has not delivered its snapshot yet. Clear before we
	// subscribe, not after — OnApplied is what flips this back on.
	bAssetTablesApplied = false;

	UTTaDbConnection* Conn = FSTDBHelperUtilities::GetAssetConnection();
	if (!Conn)
	{
		return;
	}
	if (UTTaSubscriptionBuilder* Builder = Conn->SubscriptionBuilder())
	{
		// The asset content tables are private; subscribe the caller-scoped `my_*`
		// views instead — `my_asset` (bounds proxy) plus the views the pak resolver
		// walks: (asset_id,"pak") -> my_asset_rendition -> my_asset_file ->
		// asset_metadata(key="mount"). `asset_metadata` stays public. These are
		// per-org and modest; if asset counts ever grow this could be scoped to the
		// assets referenced by currently-visible twins.
		FTTaOnSubscriptionApplied Applied;
		Applied.BindDynamic(this, &UTurboTwinAssetMountSubsystem::HandleAssetTablesApplied);
		Builder->OnApplied(Applied);
		Builder->Subscribe({
			TEXT("SELECT * FROM my_asset"),
			TEXT("SELECT * FROM my_asset_rendition"),
			TEXT("SELECT * FROM my_asset_file"),
			TEXT("SELECT * FROM asset_metadata"),
		});
		UE_LOG(LogTurboTwinAssetMount, Log,
			TEXT("Subscribed to my_asset / my_asset_rendition / my_asset_file / asset_metadata."));
	}

	// Live correction re-apply: a webclient "Alignment" save (set_rendition_transform)
	// updates the my_asset_rendition row in-place. Forward it so spawned visuals
	// re-read their correction instead of needing an app restart. IsAlreadyBound
	// (not a bool guard) so a reconnect with fresh table objects rebinds.
	if (Conn->Db && Conn->Db->MyAssetRendition &&
		!Conn->Db->MyAssetRendition->OnUpdate.IsAlreadyBound(this, &UTurboTwinAssetMountSubsystem::HandleAssetRenditionUpdated))
	{
		Conn->Db->MyAssetRendition->OnUpdate.AddDynamic(this, &UTurboTwinAssetMountSubsystem::HandleAssetRenditionUpdated);
	}

	// Newly published paks (a level pak the startup map waits for): forward as
	// OnPakAssetRowsChanged. Same IsAlreadyBound rule as above.
	if (Conn->Db && Conn->Db->MyAsset &&
		!Conn->Db->MyAsset->OnInsert.IsAlreadyBound(this, &UTurboTwinAssetMountSubsystem::HandleMyAssetInserted))
	{
		Conn->Db->MyAsset->OnInsert.AddDynamic(this, &UTurboTwinAssetMountSubsystem::HandleMyAssetInserted);
		Conn->Db->MyAsset->OnUpdate.AddDynamic(this, &UTurboTwinAssetMountSubsystem::HandleMyAssetUpdated);
	}
	if (Conn->Db && Conn->Db->AssetMetadata &&
		!Conn->Db->AssetMetadata->OnInsert.IsAlreadyBound(this, &UTurboTwinAssetMountSubsystem::HandleAssetMetadataInserted))
	{
		Conn->Db->AssetMetadata->OnInsert.AddDynamic(this, &UTurboTwinAssetMountSubsystem::HandleAssetMetadataInserted);
		Conn->Db->AssetMetadata->OnUpdate.AddDynamic(this, &UTurboTwinAssetMountSubsystem::HandleAssetMetadataUpdated);
	}

	// Deploy-skew isolation (same rule as the webclient's optionalSubscriptions):
	// `rendition_preference` is NEW — org asset modules that haven't been
	// republished yet reject the query, and a rejected query fails its WHOLE
	// subscription set. Subscribe it on its own builder so a lagging module
	// only loses the priority override (GetFormatPriority falls back to the
	// compiled default) instead of breaking pak resolve + bounds. OnApplied
	// deliberately stays on the core set above — readiness must not depend on
	// a table old servers don't have. Fold into the main set once every org
	// is reprovisioned.
	if (UTTaSubscriptionBuilder* PreferenceBuilder = Conn->SubscriptionBuilder())
	{
		PreferenceBuilder->Subscribe({
			TEXT("SELECT * FROM rendition_preference"),
		});
		UE_LOG(LogTurboTwinAssetMount, Log,
			TEXT("Subscribed to rendition_preference (isolated; optional on lagging modules)."));
	}
}

bool UTurboTwinAssetMountSubsystem::TryGetBounds(int64 AssetId, FVector& OutMin, FVector& OutMax, const FString& Format) const
{
	UTTaDbConnection* Conn = FSTDBHelperUtilities::GetAssetConnection();
	if (!Conn || !Conn->Db)
	{
		return false;
	}

	// UNIT CONVENTION: the asset module stores `bounds_*` in canonical WORLD
	// METRES on both the rendition and the legacy asset row (so the glb/pak
	// renditions agree and the Bevy LOD selector reads them directly). Unreal
	// works in centimetres, so scale up by 100 here — this is the single m → cm
	// conversion point; all C++ callers downstream (SpawnPakProxyActor,
	// TwinActor pivot math) keep treating OutMin/OutMax as cm. See modulelib
	// `set_rendition_bounds` for the full convention.
	constexpr double MetresToCm = 100.0;

	// PREFERRED: the
	// rendition's own bounds. Mirrors HasUsableRendition /
	// TryGetRenditionCorrection's (AssetId, Format) lookup and matches what the
	// bevy client keys its rendition-AABB LOD bounds off
	// (`lod_select::bounding_radius`, per-format rendition row).
	// `asset_rendition` is private; FindRendition reads the caller-scoped
	// `my_asset_rendition` view.
	if (const TOptional<FTTaAssetRenditionType> RenditionRow = FindRendition(AssetId, Format))
	{
		// The optional struct wrapper is named `FStdbAssetModuleBindingsOptionalDouble`.
		// `bHasValue` + `Value` mirror the standard Spacetime optional shape.
		const bool bRenditionHasAll =
			RenditionRow->BoundsMinX.bHasValue && RenditionRow->BoundsMinY.bHasValue && RenditionRow->BoundsMinZ.bHasValue &&
			RenditionRow->BoundsMaxX.bHasValue && RenditionRow->BoundsMaxY.bHasValue && RenditionRow->BoundsMaxZ.bHasValue;
		if (bRenditionHasAll)
		{
			OutMin = FVector(RenditionRow->BoundsMinX.Value, RenditionRow->BoundsMinY.Value, RenditionRow->BoundsMinZ.Value) * MetresToCm;
			OutMax = FVector(RenditionRow->BoundsMaxX.Value, RenditionRow->BoundsMaxY.Value, RenditionRow->BoundsMaxZ.Value) * MetresToCm;
			// A tileset's bounds come from the tiler in glTF axes (Y up); Unreal's up is Z.
			if (TurboTwinTileset::IsFormat(Format))
			{
				Swap(OutMin.Y, OutMin.Z);
				Swap(OutMax.Y, OutMax.Z);
			}
			return true;
		}
	}

	// FALLBACK: the legacy `Asset.bounds_*` columns. Kept ONLY for assets
	// minted before rendition bounds existed / deploy skew where the rendition
	// row hasn't synced yet — the upload path still populates both, so this
	// preserves old behavior unchanged (no regression) until the destructive
	// `Asset.bounds_*` drop (blocked on backfill/verification).
	if (!Conn->Db->MyAsset)
	{
		return false;
	}
	// `asset` is private; bounds come off the caller-scoped `my_asset` view
	// (Iter + predicate — C++ views expose no index accessor / PK find yet).
	const TArray<FTTaAssetType> Assets = Conn->Db->MyAsset->Iter();
	const FTTaAssetType* Row = Assets.FindByPredicate(
		[AssetId](const FTTaAssetType& A) { return A.AssetId == static_cast<uint64>(AssetId); });
	if (!Row)
	{
		return false;
	}
	const bool bHasAll =
		Row->BoundsMinX.bHasValue && Row->BoundsMinY.bHasValue && Row->BoundsMinZ.bHasValue &&
		Row->BoundsMaxX.bHasValue && Row->BoundsMaxY.bHasValue && Row->BoundsMaxZ.bHasValue;
	if (!bHasAll)
	{
		return false;
	}
	OutMin = FVector(Row->BoundsMinX.Value, Row->BoundsMinY.Value, Row->BoundsMinZ.Value) * MetresToCm;
	OutMax = FVector(Row->BoundsMaxX.Value, Row->BoundsMaxY.Value, Row->BoundsMaxZ.Value) * MetresToCm;
	return true;
}

bool UTurboTwinAssetMountSubsystem::TryGetRigManifest(int64 AssetId, FString& OutRigJson) const
{
	UTTaDbConnection* Conn = FSTDBHelperUtilities::GetAssetConnection();
	if (!Conn || !Conn->Db || !Conn->Db->AssetMetadata || !Conn->Db->AssetMetadata->FileId)
	{
		return false;
	}

	// The launcher's glb extractor writes the rig manifest against the GLB
	// rendition's file at upload; check that first, then the
	// pak rendition in case a future exporter mirrors it there.
	for (const TCHAR* Format : { TEXT("glb"), TEXT("pak") })
	{
		const TOptional<FTTaAssetRenditionType> Rendition = FindRendition(AssetId, Format);
		if (!Rendition || !Rendition->CurrentVersionId.bHasValue)
		{
			continue;
		}
		const TOptional<FTTaAssetFileType> Primary = FindPrimaryFile(Rendition->CurrentVersionId.Value);
		if (!Primary)
		{
			continue;
		}
		const TArray<FTTaAssetMetadataType> Meta = Conn->Db->AssetMetadata->FileId->Filter(Primary->FileId);
		if (const FTTaAssetMetadataType* Rig = Meta.FindByPredicate(
			[](const FTTaAssetMetadataType& M) { return M.Key.Equals(TEXT("rig"), ESearchCase::IgnoreCase); }))
		{
			OutRigJson = Rig->Value;
			return true;
		}
	}
	return false;
}

bool UTurboTwinAssetMountSubsystem::HasUsableRendition(int64 AssetId, const FString& Format) const
{
	// First, before the local-export override: a local pak that fails to load
	// would otherwise resolve to pak forever.
	if (HasLoadFailed(AssetId, Format))
	{
		return false;
	}

#if WITH_EDITOR
	// Dev override (tt.AssetMount.UseLocalExports): a locally exported pak counts as a
	// usable pak rendition even when the asset module has none published yet. This gate
	// runs BEFORE RequestMount (where the override mounts the local file), so without
	// this branch a brand-new local export could never be format-resolved at all: the
	// resolver would log 'no usable pak rendition' and fall through to the default mesh.
	if (GIsEditor && Format.Equals(TEXT("pak"), ESearchCase::IgnoreCase)
		&& CVarTTUseLocalExports.GetValueOnGameThread() != 0)
	{
		FString LocalPakPath;
		if (FindLocalExportedPak(AssetId, LocalPakPath))
		{
			return true;
		}
	}
#endif

	// Usability gate: the rendition must have a PUBLISHED current version —
	// D1 permits versionless rows (minted by the transform legacy path) and
	// those must never win format resolution.
	const TOptional<FTTaAssetRenditionType> Row = FindRendition(AssetId, Format);
	return Row && Row->CurrentVersionId.bHasValue && Row->CurrentVersionId.Value != 0;
}

namespace
{
	/**
	 * Convert a rendition's correction columns into a UE relative transform.
	 *
	 * The columns are stored in the canonical frame the bevy client consumes
	 * directly: right-handed, Y-up, metres, rotation composed yaw*pitch*roll
	 * (glam EulerRot::YXZ; see bevy rendition_index.rs correction_transform).
	 * ONE conversion to UE's left-handed Z-up cm frame, the same Y/Z relabel
	 * used across this subsystem (UE.X=src.x, UE.Y=src.z, UE.Z=src.y): swap
	 * the Y/Z components of offset and scale, and conjugate the quaternion
	 * through that basis change, which is (x,y,z,w) -> (-x,-z,-y,w).
	 * An all-zero scale (legacy row minted before the columns defaulted to 1)
	 * counts as unscaled.
	 */
	FTransform RenditionCorrectionToUe(const FTTaAssetRenditionType& R)
	{
		constexpr double MetresToCm = 100.0;
		const FQuat SrcRot =
			FQuat(FVector::YAxisVector, FMath::DegreesToRadians(R.CorrectionYawDeg)) *
			FQuat(FVector::XAxisVector, FMath::DegreesToRadians(R.CorrectionPitchDeg)) *
			FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(R.CorrectionRollDeg));
		const FQuat UeRot(-SrcRot.X, -SrcRot.Z, -SrcRot.Y, SrcRot.W);
		FVector Scale(R.CorrectionScaleX, R.CorrectionScaleZ, R.CorrectionScaleY);
		if (Scale.IsNearlyZero())
		{
			Scale = FVector::OneVector;
		}
		return FTransform(
			UeRot,
			FVector(R.CorrectionOffsetX, R.CorrectionOffsetZ, R.CorrectionOffsetY) * MetresToCm,
			Scale);
	}
}

bool UTurboTwinAssetMountSubsystem::TryGetRenditionCorrection(int64 AssetId, const FString& Format, FTransform& OutCorrection) const
{
	const TOptional<FTTaAssetRenditionType> Row = FindRendition(AssetId, Format);
	if (!Row)
	{
		return false;
	}
	OutCorrection = RenditionCorrectionToUe(*Row);
	return true;
}

void UTurboTwinAssetMountSubsystem::HandleAssetRenditionUpdated(const FTTaEventContext& /*Context*/, const FTTaAssetRenditionType& OldRow, const FTTaAssetRenditionType& NewRow)
{
	// Rendition rows update for lots of reasons (version publishes, bounds
	// writes); only a changed correction warrants re-transforming live visuals.
	const bool bCorrectionChanged =
		OldRow.CorrectionOffsetX != NewRow.CorrectionOffsetX ||
		OldRow.CorrectionOffsetY != NewRow.CorrectionOffsetY ||
		OldRow.CorrectionOffsetZ != NewRow.CorrectionOffsetZ ||
		OldRow.CorrectionYawDeg != NewRow.CorrectionYawDeg ||
		OldRow.CorrectionPitchDeg != NewRow.CorrectionPitchDeg ||
		OldRow.CorrectionRollDeg != NewRow.CorrectionRollDeg ||
		OldRow.CorrectionScaleX != NewRow.CorrectionScaleX ||
		OldRow.CorrectionScaleY != NewRow.CorrectionScaleY ||
		OldRow.CorrectionScaleZ != NewRow.CorrectionScaleZ;
	if (bCorrectionChanged)
	{
		OnRenditionCorrectionChanged.Broadcast(static_cast<int64>(NewRow.AssetId), NewRow.Format);
	}

	// A moved current_version_id is the webclient's "new version published" and
	// "make this version current" — the same write either way. Everything this
	// process mounted for the asset is stale from here on.
	const uint64 OldVersion = OldRow.CurrentVersionId.bHasValue ? OldRow.CurrentVersionId.Value : 0;
	const uint64 NewVersion = NewRow.CurrentVersionId.bHasValue ? NewRow.CurrentVersionId.Value : 0;
	if (OldVersion != NewVersion)
	{
		UE_LOG(LogTurboTwinAssetMount, Log,
			TEXT("Asset %llu rendition '%s' now serves version %llu (was %llu) — notifying live visuals."),
			NewRow.AssetId, *NewRow.Format, NewVersion, OldVersion);
		OnAssetVersionChanged.Broadcast(static_cast<int64>(NewRow.AssetId), NewRow.Format);
		NotePakAssetRowsChanged(); // a freshly uploaded level pak becomes downloadable here
	}
}

void UTurboTwinAssetMountSubsystem::HandleMyAssetInserted(const FTTaEventContext& /*Context*/, const FTTaAssetType& /*NewRow*/)
{
	NotePakAssetRowsChanged();
}

void UTurboTwinAssetMountSubsystem::HandleMyAssetUpdated(const FTTaEventContext& /*Context*/, const FTTaAssetType& /*OldRow*/, const FTTaAssetType& /*NewRow*/)
{
	NotePakAssetRowsChanged();
}

void UTurboTwinAssetMountSubsystem::HandleAssetMetadataInserted(const FTTaEventContext& /*Context*/, const FTTaAssetMetadataType& /*NewRow*/)
{
	NotePakAssetRowsChanged();
}

void UTurboTwinAssetMountSubsystem::HandleAssetMetadataUpdated(const FTTaEventContext& /*Context*/, const FTTaAssetMetadataType& /*OldRow*/, const FTTaAssetMetadataType& /*NewRow*/)
{
	NotePakAssetRowsChanged();
}

void UTurboTwinAssetMountSubsystem::NotePakAssetRowsChanged()
{
	++PakAssetRowsGeneration;
	// Nothing listens during a normal session, including every initial apply.
	if (bPakAssetRowsChangedPending || !OnPakAssetRowsChanged.IsBound())
	{
		return;
	}
	UGameInstance* GI = GetGameInstance();
	if (!GI)
	{
		return;
	}
	// One broadcast per frame: a re-subscribe re-inserts every row, and listeners
	// re-scan my_asset on each broadcast.
	bPakAssetRowsChangedPending = true;
	GI->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		bPakAssetRowsChangedPending = false;
		OnPakAssetRowsChanged.Broadcast();
	}));
}

uint64 UTurboTwinAssetMountSubsystem::GetCurrentVersionId(int64 AssetId, const FString& Format) const
{
	const TOptional<FTTaAssetRenditionType> Row = FindRendition(AssetId, Format);
	return (Row && Row->CurrentVersionId.bHasValue) ? Row->CurrentVersionId.Value : 0;
}

void UTurboTwinAssetMountSubsystem::EvictAssetPackages(int64 AssetId)
{
	FString UfsRoot;
	if (!GetMountedPakRootPath(AssetId, UfsRoot))
	{
		return; // nothing was ever loaded through a registered root for this asset
	}
	if (!UfsRoot.EndsWith(TEXT("/")))
	{
		UfsRoot += TEXT("/");
	}

	// The cooked-mesh path caches the resolved manifest by object path; drop that
	// first so it can't hand a consumer the old version's UStaticMesh pointers.
	if (UCookedMeshCache* Cache = GEngine ? GEngine->GetEngineSubsystem<UCookedMeshCache>() : nullptr)
	{
		Cache->EvictUnderRoot(UfsRoot);
	}

	TArray<UPackage*> Doomed;
	for (TObjectIterator<UPackage> It; It; ++It)
	{
		if (It->GetName().StartsWith(UfsRoot, ESearchCase::IgnoreCase))
		{
			Doomed.Add(*It);
		}
	}
	if (Doomed.Num() == 0)
	{
		return;
	}

	for (UPackage* Package : Doomed)
	{
		// Close the linker before the pak goes away underneath it.
		ResetLoaders(Package);

		ForEachObjectWithPackage(Package, [](UObject* Object)
		{
			Object->ClearFlags(RF_Public | RF_Standalone);
			Object->MarkAsGarbage();
			return true;
		});

		Package->ClearFlags(RF_Public | RF_Standalone);
		// Renaming is the load-bearing half: it frees the package NAME immediately,
		// so the next LoadPackage of the same path builds a fresh package out of the
		// newly mounted pak even though the old one hasn't been collected yet.
		const FName TrashName = MakeUniqueObjectName(
			nullptr, UPackage::StaticClass(), *(Package->GetName() + TEXT("_STALE")));
		Package->Rename(*TrashName.ToString(), nullptr,
			REN_DontCreateRedirectors | REN_NonTransactional | REN_DoNotDirty | REN_AllowPackageLinkerMismatch);
		Package->MarkAsGarbage();
	}

	UE_LOG(LogTurboTwinAssetMount, Log,
		TEXT("EvictAssetPackages(%lld): retired %d package(s) under %s."), AssetId, Doomed.Num(), *UfsRoot);
}

bool UTurboTwinAssetMountSubsystem::ResolvePrimarySceneFileId(int64 AssetId, const FString& Format, uint64& OutFileId) const
{
	// (asset_id, format) -> rendition -> current_version_id -> primary AssetFile.
	// Same walk as ResolvePakDownload, generalized to any rendition format.
	const TOptional<FTTaAssetRenditionType> Rendition = FindRendition(AssetId, Format);
	if (!Rendition || !Rendition->CurrentVersionId.bHasValue)
	{
		return false;
	}
	const TOptional<FTTaAssetFileType> Primary = FindPrimaryFile(Rendition->CurrentVersionId.Value);
	if (!Primary)
	{
		return false;
	}
	OutFileId = Primary->FileId;
	return true;
}

void UTurboTwinAssetMountSubsystem::EnsureSceneNodesSubscribed(int64 AssetId, const FString& Format)
{
	uint64 FileId = 0;
	if (!ResolvePrimarySceneFileId(AssetId, Format, FileId))
	{
		return; // rendition/version/file not cached yet — caller re-runs via its own refresh path
	}

	if (SceneNodeSubscribedFileIds.Contains(FileId))
	{
		return; // already requested for this file
	}
	if (SubscribeSceneNodeFile(FileId))
	{
		UE_LOG(LogTurboTwinAssetMount, Verbose,
			TEXT("Subscribed asset_scene_node for file_id=%llu (asset_id=%lld format='%s')."),
			FileId, AssetId, *Format);
	}
}

bool UTurboTwinAssetMountSubsystem::SubscribeSceneNodeFile(uint64 FileId)
{
	UTTaDbConnection* Conn = FSTDBHelperUtilities::GetAssetConnection();
	if (!Conn || !Conn->Db)
	{
		return false;
	}

	// Bind the row-event forwarders once per connection: asset_scene_node isn't
	// part of SubscribeAssetTables (it's requested per-file, on demand).
	// IsAlreadyBound (not a bool member) so a reconnect's fresh table objects
	// rebind instead of being skipped by a stale flag.
	if (Conn->Db->AssetSceneNode &&
		!Conn->Db->AssetSceneNode->OnInsert.IsAlreadyBound(this, &UTurboTwinAssetMountSubsystem::HandleAssetSceneNodeInserted))
	{
		Conn->Db->AssetSceneNode->OnInsert.AddDynamic(this, &UTurboTwinAssetMountSubsystem::HandleAssetSceneNodeInserted);
		Conn->Db->AssetSceneNode->OnUpdate.AddDynamic(this, &UTurboTwinAssetMountSubsystem::HandleAssetSceneNodeUpdated);
	}

	UTTaSubscriptionBuilder* Builder = Conn->SubscriptionBuilder();
	if (!Builder)
	{
		return false;
	}
	Builder->Subscribe({ FString::Printf(TEXT("SELECT * FROM asset_scene_node WHERE file_id = %llu"), FileId) });
	SceneNodeSubscribedFileIds.Add(FileId);
	return true;
}

void UTurboTwinAssetMountSubsystem::HandleAssetSceneNodeInserted(const FTTaEventContext& /*Context*/, const FTTaAssetSceneNodeType& /*NewRow*/)
{
	OnAssetSceneNodesReady.Broadcast();
}

void UTurboTwinAssetMountSubsystem::HandleAssetSceneNodeUpdated(const FTTaEventContext& /*Context*/, const FTTaAssetSceneNodeType& /*OldRow*/, const FTTaAssetSceneNodeType& /*NewRow*/)
{
	OnAssetSceneNodesReady.Broadcast();
}

namespace
{
	/** Depth cap for AssetSceneNode's parent_node_id chain-walk — guards against
	 *  a corrupt/cyclic hierarchy. Mirrors bevy's MAX_ANCESTOR_DEPTH (sections/mod.rs). */
	constexpr int32 MaxSceneNodeChainDepth = 64;

	const FTTaAssetSceneNodeType* FindSceneNodeById(const TArray<FTTaAssetSceneNodeType>& Nodes, uint64 NodeId)
	{
		return Nodes.FindByPredicate([NodeId](const FTTaAssetSceneNodeType& N) { return N.NodeId == NodeId; });
	}

	/** Match by Name, preferring the DEEPEST NodePath on a duplicate-name conflict
	 *  (the same leaf name can legitimately recur at several hierarchy depths). */
	const FTTaAssetSceneNodeType* FindDeepestSceneNodeByName(const TArray<FTTaAssetSceneNodeType>& Nodes, const FString& Name)
	{
		const FTTaAssetSceneNodeType* Best = nullptr;
		int32 BestDepth = -1;
		for (const FTTaAssetSceneNodeType& Node : Nodes)
		{
			if (!Node.Name.Equals(Name, ESearchCase::CaseSensitive))
			{
				continue;
			}
			int32 Depth = 0;
			for (TCHAR Ch : Node.NodePath)
			{
				if (Ch == TEXT('/')) { ++Depth; }
			}
			if (Depth > BestDepth)
			{
				BestDepth = Depth;
				Best = &Node;
			}
		}
		return Best;
	}

	/** Resolve a mesh_section value to its scene node. Mirrors the bevy resolver's
	 *  matching order (bevy-client `plugins/sections/mod.rs::section_candidates`):
	 *  exact canonical path -> leaf-first path-segment fallback (nearest ancestor
	 *  when the exact node is absent) -> bare node name. The canonical-id numeric
	 *  tier is a follow-up (would need the asset_canonical_node subscription) — a
	 *  purely numeric value degrades to the bare-name tier here. */
	const FTTaAssetSceneNodeType* ResolveMeshSectionNode(const TArray<FTTaAssetSceneNodeType>& Nodes, const FString& MeshSection)
	{
		if (!MeshSection.Contains(TEXT("/")))
		{
			return FindDeepestSceneNodeByName(Nodes, MeshSection);
		}

		if (const FTTaAssetSceneNodeType* Exact = Nodes.FindByPredicate(
			[&MeshSection](const FTTaAssetSceneNodeType& N) { return N.NodePath == MeshSection; }))
		{
			return Exact;
		}

		FString Trimmed = MeshSection;
		Trimmed.RemoveFromStart(TEXT("/"));
		TArray<FString> Segments;
		Trimmed.ParseIntoArray(Segments, TEXT("/"), /*InCullEmpty=*/true);
		for (int32 Index = Segments.Num() - 1; Index >= 0; --Index)
		{
			if (const FTTaAssetSceneNodeType* ByName = FindDeepestSceneNodeByName(Nodes, Segments[Index]))
			{
				return ByName;
			}
		}
		return nullptr;
	}

	/** Compose @p Leaf's asset-local position by walking parent_node_id up to the
	 *  hierarchy root, then apply the ONE frame conversion (see
	 *  TryResolveMeshSectionOffset's doc comment for the evidence). */
	FVector ComputeSceneNodeOffsetCm(const TArray<FTTaAssetSceneNodeType>& Nodes, const FTTaAssetSceneNodeType& Leaf)
	{
		auto NodeLocalTransform = [](const FTTaAssetSceneNodeType& N)
		{
			return FTransform(
				FQuat(N.RotateX, N.RotateY, N.RotateZ, N.RotateW).GetNormalized(),
				FVector(N.TranslateX, N.TranslateY, N.TranslateZ),
				FVector(N.ScaleX, N.ScaleY, N.ScaleZ));
		};

		FTransform Accum = NodeLocalTransform(Leaf);
		const FTTaAssetSceneNodeType* Current = &Leaf;
		for (int32 Depth = 0; Current->ParentNodeId.bHasValue && Depth < MaxSceneNodeChainDepth; ++Depth)
		{
			const FTTaAssetSceneNodeType* Parent = FindSceneNodeById(Nodes, Current->ParentNodeId.Value);
			if (!Parent)
			{
				break; // truncated hierarchy — use what accumulated so far
			}
			Accum = Accum * NodeLocalTransform(*Parent);
			Current = Parent;
		}

		// ONE conversion point (mirrors TryGetBounds's MetresToCm rule): the
		// extractor stores raw glTF numbers — right-handed, Y-up, metres,
		// parent-relative, never axis-converted (gltf_extractor.rs calls
		// node.transform().decomposed() straight into the reducer). Swap Y/Z to
		// land in UE's left-handed Z-up frame — the same authored-Y-up -> UE
		// relabeling verified for cooked pak assets in GeoreferencingFunctionLib
		// (commit 5fc964e3c: UE.X=src.x, UE.Y=src.z, UE.Z=src.y) — then scale to
		// centimetres.
		constexpr double MetresToCm = 100.0;
		const FVector SourceLocal = Accum.GetLocation();
		return FVector(SourceLocal.X, SourceLocal.Z, SourceLocal.Y) * MetresToCm;
	}
}

bool UTurboTwinAssetMountSubsystem::TryResolveMeshSectionOffset(int64 AssetId, const FString& Format, const FString& MeshSection, FVector& OutOffsetCm) const
{
	if (MeshSection.IsEmpty())
	{
		return false;
	}

	uint64 FileId = 0;
	if (!ResolvePrimarySceneFileId(AssetId, Format, FileId))
	{
		return false;
	}

	UTTaDbConnection* Conn = FSTDBHelperUtilities::GetAssetConnection();
	if (!Conn || !Conn->Db || !Conn->Db->AssetSceneNode || !Conn->Db->AssetSceneNode->FileId)
	{
		return false;
	}

	const TArray<FTTaAssetSceneNodeType> Nodes = Conn->Db->AssetSceneNode->FileId->Filter(FileId);
	if (Nodes.Num() == 0)
	{
		// Not subscribed yet, or this file was never processed by the scene-node
		// extractor — true for every pak/USD asset today (only glTF/GLB uploads
		// populate asset_scene_node; see turbotwin-launcher's extractors/mod.rs
		// get_extractor). Current behavior (mesh-bounds anchor) stands.
		return false;
	}

	const FTTaAssetSceneNodeType* Matched = ResolveMeshSectionNode(Nodes, MeshSection);
	if (!Matched)
	{
		return false;
	}

	OutOffsetCm = ComputeSceneNodeOffsetCm(Nodes, *Matched);
	return true;
}

void UTurboTwinAssetMountSubsystem::HandleAssetTablesApplied(FTTaSubscriptionEventContext /*Context*/)
{
	bAssetTablesApplied = true;
	++PakAssetRowsGeneration;
	UE_LOG(LogTurboTwinAssetMount, Log, TEXT("Asset-module table subscription applied."));
	OnAssetTablesApplied.Broadcast();
}

bool UTurboTwinAssetMountSubsystem::AreAssetTablesApplied() const
{
	return bAssetTablesApplied;
}

bool UTurboTwinAssetMountSubsystem::IsAssetModuleExpected() const
{
	return bAssetModuleEverConnected;
}

const TArray<FString>& UTurboTwinAssetMountSubsystem::GetDefaultFormatPriority()
{
	// Compiled default order for the "unreal" client kind — used until (or
	// unless) a rendition_preference config row overrides it. The usd aliases
	// keep legacy usda/usdc/usdz rows resolvable.
	static const TArray<FString> DefaultPriority = {
		TEXT("pak"), TEXT("3dtiles"), TEXT("glb"), TEXT("gltf"), TEXT("laz"), TEXT("usd"), TEXT("usda"), TEXT("usdc"), TEXT("usdz")
	};
	return DefaultPriority;
}

bool UTurboTwinAssetMountSubsystem::CanLoadRendition(const FString& Format)
{
	return CanLoadRendition(Format, TurboTwinPointCloud::IsAvailable(), TurboTwinTileset::IsAvailable());
}

bool UTurboTwinAssetMountSubsystem::CanLoadRendition(const FString& Format, bool bPointCloudAvailable, bool bTilesetAvailable)
{
	return Format.Equals(PakFormat, ESearchCase::IgnoreCase)
		|| TurboTwinGltf::IsFormat(Format)
		|| (bPointCloudAvailable && TurboTwinPointCloud::IsFileFormat(Format))
		|| (bTilesetAvailable && TurboTwinTileset::IsFormat(Format))
		|| (IsUsdRuntimeAvailable() && IsUsdFormat(Format));
}

bool UTurboTwinAssetMountSubsystem::IsUsdRuntimeAvailable()
{
	// Editor builds only. A packaged game links the engine's prebuilt game USD modules, and
	// the launcher-installed UE 5.8 builds those with the SDK force-disabled (no ANSI
	// allocator in the stock game target), whatever this project's target sets: every stage
	// fails to open ("The USD SDK is disabled ..."). USD is not supported
	// in packaged apps, so a game build skips usd instead of downloading files it cannot open.
	// A game built on a source engine with an ANSI-allocator target could open USD, but this
	// check skips it there too; a runtime probe of the wrapper would allow it.
	// USE_USD_SDK is 0 when the engine's USD wrapper force-disables the SDK for the target.
#if WITH_USD_SUPPORT && WITH_EDITOR
	return USE_USD_SDK != 0;
#else
	return false;
#endif
}

bool UTurboTwinAssetMountSubsystem::IsUsdFormat(const FString& Format)
{
	return Format.Equals(TEXT("usd"), ESearchCase::IgnoreCase)
		|| Format.Equals(TEXT("usda"), ESearchCase::IgnoreCase)
		|| Format.Equals(TEXT("usdc"), ESearchCase::IgnoreCase)
		|| Format.Equals(TEXT("usdz"), ESearchCase::IgnoreCase);
}

FString UTurboTwinAssetMountSubsystem::ChooseStoreFormat(const TArray<FString>& Priority,
	TFunctionRef<bool(const FString& Format)> IsUsable,
	bool bPointCloudAvailable,
	bool bTilesetAvailable,
	FString* OutUnloadableFormat)
{
	if (OutUnloadableFormat)
	{
		OutUnloadableFormat->Reset();
	}
	for (const FString& Format : Priority)
	{
		if (!CanLoadRendition(Format, bPointCloudAvailable, bTilesetAvailable))
		{
			// Not loadable by this build: skip to the next priority entry. A format
			// the asset does have is worth naming (the fix may be enabling a plugin).
			if (OutUnloadableFormat && OutUnloadableFormat->IsEmpty() && IsUsable(Format))
			{
				*OutUnloadableFormat = Format;
			}
			continue;
		}
		if (IsUsable(Format))
		{
			return Format;
		}
	}
	return FString();
}

bool UTurboTwinAssetMountSubsystem::GetFormatPriority(TArray<FString>& OutFormats) const
{
	UTTaDbConnection* Conn = FSTDBHelperUtilities::GetAssetConnection();
	if (Conn && Conn->Db && Conn->Db->RenditionPreference)
	{
		// Real public table (not a my_* view), so the unique-index Find works
		// in C++. Find returns a default-constructed row on a miss — detect
		// via the echoed key.
		const FTTaRenditionPreferenceType Row = Conn->Db->RenditionPreference->ClientType->Find(TEXT("unreal"));
		if (Row.ClientType == TEXT("unreal") && Row.Formats.Num() > 0)
		{
			OutFormats.Reset(Row.Formats.Num());
			for (const FString& F : Row.Formats)
			{
				OutFormats.Add(F.ToLower());
			}
			return true;
		}
	}

	OutFormats = GetDefaultFormatPriority();
	return false;
}

float UTurboTwinAssetMountSubsystem::GetDownloadProgress(int64 AssetId) const
{
	if (const float* P = DownloadProgress.Find(AssetId))
	{
		return *P;
	}
	return 0.f;
}

FString UTurboTwinAssetMountSubsystem::GetAssetName(int64 AssetId) const
{
	UTTaDbConnection* Conn = FSTDBHelperUtilities::GetAssetConnection();
	if (!Conn || !Conn->Db || !Conn->Db->MyAsset)
	{
		return FString();
	}
	// Iter + predicate: C++ views expose no PK find yet (same as TryGetBounds).
	const TArray<FTTaAssetType> Assets = Conn->Db->MyAsset->Iter();
	const FTTaAssetType* Row = Assets.FindByPredicate(
		[AssetId](const FTTaAssetType& A) { return A.AssetId == static_cast<uint64>(AssetId); });
	return Row ? Row->Name : FString();
}

int64 UTurboTwinAssetMountSubsystem::FindPakAssetIdByName(const FString& Name) const
{
	UTTaDbConnection* Conn = FSTDBHelperUtilities::GetAssetConnection();
	if (!Conn || !Conn->Db || !Conn->Db->MyAsset)
	{
		return -1;
	}
	// Inverse of GetAssetName. package-on-demand tags a level pak `level`
	// (comma-separated tags column) with the map path as its description, so a
	// model pak sharing the stem is never picked; the category check stays as a
	// guard. Names are org-unique by rule on top of that.
	const TArray<FTTaAssetType> Assets = Conn->Db->MyAsset->Iter();
	const FTTaAssetType* Row = Assets.FindByPredicate(
		[&Name](const FTTaAssetType& A)
		{
			if (A.Category != ETTaAssetCategoryType::Pak || !A.Name.Equals(Name, ESearchCase::CaseSensitive))
			{
				return false;
			}
			TArray<FString> Tags;
			A.Tags.ParseIntoArray(Tags, TEXT(","), /*InCullEmpty=*/true);
			return Tags.ContainsByPredicate([](const FString& Tag) { return Tag.TrimStartAndEnd().Equals(TEXT("level"), ESearchCase::IgnoreCase); });
		});
	return Row ? static_cast<int64>(Row->AssetId) : -1;
}

FString UTurboTwinAssetMountSubsystem::GetLevelMetadataJson(int64 AssetId) const
{
	UTTaDbConnection* Conn = FSTDBHelperUtilities::GetAssetConnection();
	if (!Conn || !Conn->Db || !Conn->Db->AssetMetadata || !Conn->Db->AssetMetadata->FileId)
	{
		return FString();
	}
	// Same walk as ResolvePakDownload's `mount` row: (asset_id, "pak") ->
	// rendition -> current_version_id -> primary file -> AssetMetadata.
	const TOptional<FTTaAssetRenditionType> PakRendition = FindRendition(AssetId, PakFormat);
	if (!PakRendition || !PakRendition->CurrentVersionId.bHasValue)
	{
		return FString();
	}
	const TOptional<FTTaAssetFileType> Primary = FindPrimaryFile(PakRendition->CurrentVersionId.Value);
	if (!Primary)
	{
		return FString();
	}
	const TArray<FTTaAssetMetadataType> Meta = Conn->Db->AssetMetadata->FileId->Filter(Primary->FileId);
	const FTTaAssetMetadataType* Level = Meta.FindByPredicate(
		[](const FTTaAssetMetadataType& M) { return M.Key.Equals(TEXT("level"), ESearchCase::IgnoreCase); });
	return Level ? Level->Value : FString();
}

bool UTurboTwinAssetMountSubsystem::GetLevelMapPath(int64 AssetId, FString& OutMapPath) const
{
	FString MapPath;
	const FString LevelJson = GetLevelMetadataJson(AssetId);
	TSharedPtr<FJsonObject> Level;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(LevelJson);
	if (!LevelJson.IsEmpty() && FJsonSerializer::Deserialize(Reader, Level) && Level.IsValid())
	{
		Level->TryGetStringField(TEXT("map"), MapPath);
	}
	MapPath.TrimStartAndEndInline();

	// package-on-demand writes the map path as the description too, which syncs with
	// the my_asset row (the metadata needs the pak's current version first).
	if (!FPackageName::IsValidLongPackageName(MapPath))
	{
		UTTaDbConnection* Conn = FSTDBHelperUtilities::GetAssetConnection();
		if (!Conn || !Conn->Db || !Conn->Db->MyAsset)
		{
			return false;
		}
		const TArray<FTTaAssetType> Assets = Conn->Db->MyAsset->Iter();
		const FTTaAssetType* Row = Assets.FindByPredicate(
			[AssetId](const FTTaAssetType& A) { return A.AssetId == static_cast<uint64>(AssetId); });
		MapPath = Row ? Row->Description.TrimStartAndEnd() : FString();
		if (!FPackageName::IsValidLongPackageName(MapPath))
		{
			return false;
		}
	}
	OutMapPath = MapPath;
	return true;
}

int64 UTurboTwinAssetMountSubsystem::GetPakSizeBytes(int64 AssetId) const
{
	const TOptional<FTTaAssetRenditionType> Rendition = FindRendition(AssetId, PakFormat);
	if (!Rendition || !Rendition->CurrentVersionId.bHasValue)
	{
		return 0;
	}
	const TOptional<FTTaAssetFileType> File = FindPrimaryFile(Rendition->CurrentVersionId.Value);
	return File ? static_cast<int64>(File->SizeBytes) : 0;
}

bool UTurboTwinAssetMountSubsystem::IsPakCached(int64 AssetId) const
{
	// The cache hit test DownloadPakDirect uses: the content-addressed leaf exists.
	// No hash means a filename-keyed leaf that proves nothing about the version.
	const TOptional<FTTaAssetRenditionType> Rendition = FindRendition(AssetId, PakFormat);
	if (!Rendition || !Rendition->CurrentVersionId.bHasValue)
	{
		return false;
	}
	const TOptional<FTTaAssetFileType> File = FindPrimaryFile(Rendition->CurrentVersionId.Value);
	return File && !File->Hash.IsEmpty()
		&& IFileManager::Get().FileExists(*ResolveCachePath(AssetId, File->Hash, File->Filename));
}

void UTurboTwinAssetMountSubsystem::Deinitialize()
{
	// Drain any in-flight requests so dangling callbacks don't fire after the
	// GameInstance tears down. Downloads are async and may complete (or a retry
	// timer may fire) after the subsystem dies; the HTTP completion lambda and
	// the retry lambda both capture a weak ref to this and no-op on resolve.
	// Move the map out first: CancelRequest's completion delegate calls
	// ResolveInFlight, which must find an empty map rather than mutate the one
	// being iterated.
	bDraining = true;
	TMap<int64, FInFlightRequest> Drained = MoveTemp(InFlight);
	for (TPair<int64, FInFlightRequest>& Pair : Drained)
	{
		// Abort the transfer itself, not just the waiters: the engine's shutdown
		// HTTP flush blocks until every outstanding request finishes, so leaving
		// pak downloads running turns quit into a minutes-long hang.
		if (Pair.Value.HttpRequest.IsValid())
		{
			Pair.Value.HttpRequest->CancelRequest();
		}
		for (FOnAssetMountReady& Waiter : Pair.Value.Waiters)
		{
			Waiter.ExecuteIfBound(false, TEXT("Subsystem deinitialized while request was in flight."));
		}
	}

	// Note: we intentionally do NOT unmount everything in Mounted here. Pak
	// mounts are engine-global state owned by FTurboTwinPakLoader; a PIE
	// stop should not invalidate paks the engine still has loaded asset
	// references into. Engine shutdown does the final cleanup via
	// FTurboTwinPakLoader::UnmountAllPaks (driven from TurboTwinEditorPakLoader
	// in editor, or natural process exit in packaged builds).
	Mounted.Empty();
	MountedRootPaths.Empty();
	DownloadProgress.Empty();
	PointClouds.Empty();
	PointCloudVersionIds.Empty();
	TeardownRenditionFolders();
	TeardownGltfMeshes();
	// Drop any presign waiters still holding for a get_blob_download_url reply;
	// their weak Owner already makes a late reply a no-op, this just frees them.
	PresignWaiters.Empty();

	// The proxy is stopped and destroyed here, on the game thread: its threads are
	// joined in Stop(), which blocks for a moment (normally under half a second), and
	// every open still waiting gets its failure callback from inside that call.
	if (TilesetProxy.IsValid())
	{
		TilesetProxy->Stop();
		TilesetProxy.Reset();
	}
	TilesetAssetIds.Empty();
	ReadUrlWaiters.Empty();

	Super::Deinitialize();
}

void UTurboTwinAssetMountSubsystem::RequestMount(int64 AssetId, FOnAssetMountReady Callback)
{
	// Fast path: already mounted AND still the version the store serves. A
	// version swap (publish / "make this version current") makes the cached pak
	// stale, and the cache is content-addressed by hash, so the new version is a
	// different file — drop the old mount and fall through to a fresh download.
	// The pak's package paths are baked per-ASSET, not per-version, so the
	// unmount has to take this process's loaded packages with it (see
	// EvictAssetPackages) or LoadPackage keeps answering with the old content.
	if (Mounted.Contains(AssetId))
	{
		const uint64 MountedVersion = MountedVersionIds.FindRef(AssetId);
		const uint64 CurrentVersion = GetCurrentVersionId(AssetId, TEXT("pak"));
		if (MountedVersion == 0 || CurrentVersion == 0 || MountedVersion == CurrentVersion)
		{
			UE_LOG(LogTurboTwinAssetMount, Verbose, TEXT("RequestMount(%lld): already mounted, firing callback synchronously."), AssetId);
			Callback.ExecuteIfBound(true, FString());
			return;
		}

		UE_LOG(LogTurboTwinAssetMount, Log,
			TEXT("RequestMount(%lld): mounted pak is version %llu but the store now serves %llu — remounting."),
			AssetId, MountedVersion, CurrentVersion);
		EvictAssetPackages(AssetId);
		Unmount(AssetId);
	}

	// Dedup: piggyback on an existing in-flight request for the same asset.
	if (JoinInFlight(AssetId, FString(), Callback))
	{
		UE_LOG(LogTurboTwinAssetMount, Verbose, TEXT("RequestMount(%lld): request already in flight, appending waiter."), AssetId);
		return;
	}

	FInFlightRequest& Slot = InFlight.Add(AssetId);
	Slot.Waiters.Add(MoveTemp(Callback));
	Slot.VersionId = GetCurrentVersionId(AssetId, PakFormat);
	// Hash the app's pak chunks while the pak downloads, so the base_build check at mount
	// usually finds the fingerprint ready. That check runs on a pool thread either way
	// (WarnOnPakBaseMismatch), so a cache-hit mount never waits for the hash. Idempotent,
	// and a no-op once resolved.
	FTurboTwinPakLoader::StartBaseFingerprintAsync();

#if WITH_EDITOR
	// Dev override (tt.AssetMount.UseLocalExports): mount a locally exported pak
	// instead of downloading the published rendition. Empty MountJson makes
	// MountAfterDownload read the pak's on-disk .mount sidecar.
	if (GIsEditor && CVarTTUseLocalExports.GetValueOnGameThread() != 0)
	{
		FString LocalPakPath;
		if (FindLocalExportedPak(AssetId, LocalPakPath))
		{
			UE_LOG(LogTurboTwinAssetMount, Display,
				TEXT("RequestMount(%lld): tt.AssetMount.UseLocalExports — mounting locally built pak %s (asset-module download skipped)."),
				AssetId, *LocalPakPath);
			// Local exports are the developer's own build — payload classes
			// from them are trusted without the asset-module marker (the
			// pre-publish testing loop for payload actors).
			LocalExportMounts.Add(AssetId);
			MountAfterDownload(AssetId, LocalPakPath, FString());
			return;
		}
		UE_LOG(LogTurboTwinAssetMount, Log,
			TEXT("RequestMount(%lld): tt.AssetMount.UseLocalExports set but no local pak with this asset_id — falling back to asset-module download."),
			AssetId);
	}
#endif

	UE_LOG(LogTurboTwinAssetMount, Log, TEXT("RequestMount(%lld): resolving pak rendition from Spacetime."), AssetId);
	TryResolveAndDownload(AssetId, ResolveMaxAttempts);
}

void UTurboTwinAssetMountSubsystem::RequestPointCloud(int64 AssetId, const FString& Format, FOnAssetMountReady Callback)
{
	if (!CanLoadRendition(Format) || !TurboTwinPointCloud::IsFileFormat(Format))
	{
		Callback.ExecuteIfBound(false, FString::Printf(TEXT("this build cannot load a '%s' point cloud."), *Format));
		return;
	}

	// Fast path: decoded, and still the version the store serves (0 = the rows are mid-reconnect).
	const uint64* DecodedVersion = PointCloudVersionIds.Find(AssetId);
	const uint64 CurrentVersion = GetCurrentVersionId(AssetId, Format);
	if (DecodedVersion && (CurrentVersion == 0 || *DecodedVersion == CurrentVersion))
	{
		Callback.ExecuteIfBound(true, FString());
		return;
	}

	BeginRenditionRequest(AssetId, Format, MoveTemp(Callback));
}

void UTurboTwinAssetMountSubsystem::RequestRenditionFile(int64 AssetId, const FString& Format, FOnAssetMountReady Callback)
{
	if (Format.IsEmpty() || Format.Equals(PakFormat, ESearchCase::IgnoreCase) || TurboTwinPointCloud::IsFileFormat(Format))
	{
		Callback.ExecuteIfBound(false, FString::Printf(TEXT("'%s' goes through RequestMount or RequestPointCloud, not RequestRenditionFile."), *Format));
		return;
	}

	// Fast path: verified, still the version the store serves (0 = the rows are mid-reconnect), still on disk.
	const FRenditionFile* File = RenditionFiles.Find(RenditionKey(AssetId, Format));
	const uint64 CurrentVersion = GetCurrentVersionId(AssetId, Format);
	if (File && (CurrentVersion == 0 || File->VersionId == CurrentVersion) && FPaths::FileExists(File->Path))
	{
		Callback.ExecuteIfBound(true, FString());
		return;
	}

	BeginRenditionRequest(AssetId, Format, MoveTemp(Callback));
}

bool UTurboTwinAssetMountSubsystem::GetRenditionFilePath(int64 AssetId, const FString& Format, FString& OutPath) const
{
	const FRenditionFile* File = RenditionFiles.Find(RenditionKey(AssetId, Format));
	if (!File || !FPaths::FileExists(File->Path))
	{
		return false;
	}
	OutPath = File->Path;
	return true;
}

void UTurboTwinAssetMountSubsystem::RequestUsdMeshes(int64 AssetId, const FString& Format, FOnAssetMountReady Callback)
{
#if WITH_USD_SUPPORT
	if (!IsUsdFormat(Format) || !IsUsdRuntimeAvailable())
	{
		Callback.ExecuteIfBound(false, FString::Printf(TEXT("this build cannot open a '%s' stage."), *Format));
		return;
	}
	RequestRenditionFile(AssetId, Format, FOnAssetMountReady::CreateWeakLambda(this,
		[this, AssetId, Format, Callback](bool bDownloaded, const FString& Error)
		{
			FString Path;
			if (!bDownloaded || !GetRenditionFilePath(AssetId, Format, Path))
			{
				Callback.ExecuteIfBound(false, bDownloaded ? FString(TEXT("the downloaded file is gone from the cache.")) : Error);
				return;
			}
			UUSDMeshCache* MeshCache = GEngine ? GEngine->GetEngineSubsystem<UUSDMeshCache>() : nullptr;
			if (!MeshCache)
			{
				Callback.ExecuteIfBound(false, TEXT("USDMeshCache subsystem unavailable."));
				return;
			}

			// A stage that does not open or holds no mesh (the cache reports both as a failure)
			// fails the same way next time: permanent, so the next format gets its turn. The
			// cache also drops in-flight loads when their world is torn down (level travel, PIE
			// stop); that says nothing about the file, so it is not noted.
			const TWeakObjectPtr<UWorld> LoadWorld = GetWorld();
			auto Finish = [this, AssetId, Format, Path, Callback, LoadWorld](bool bLoaded, const FUSDMeshData& MeshData)
			{
				if (bLoaded && MeshData.bIsValid)
				{
					Callback.ExecuteIfBound(true, FString());
					return;
				}
				const UWorld* World = LoadWorld.Get();
				if (!World || World->bIsTearingDown)
				{
					Callback.ExecuteIfBound(false, FString::Printf(TEXT("USD stage %s: load dropped while its world was torn down."), *Path));
					return;
				}
				NoteLoadFailed(AssetId, Format);
				Callback.ExecuteIfBound(false, FString::Printf(
					TEXT("USD stage %s did not open or holds no mesh (see [USDMeshCache] lines)."), *Path));
			};
			if (MeshCache->IsCached(Path))
			{
				Finish(true, MeshCache->GetCachedMeshData(Path));
				return;
			}
			UE_LOG(LogTurboTwinAssetMount, Log, TEXT("Rendition request (%lld): opening %s stage %s."), AssetId, *Format, *Path);
			if (!MeshCache->BeginLoad(this, Path, FTurboTwinUSDSettings()))
			{
				Finish(false, FUSDMeshData());
				return;
			}
			MeshCache->RegisterLoadCallback(Path, FOnMeshCacheLoadComplete::CreateWeakLambda(this, MoveTemp(Finish)));
		}));
#else
	Callback.ExecuteIfBound(false, TEXT("this build has no USD support (WITH_USD_SUPPORT=0)."));
#endif
}

bool UTurboTwinAssetMountSubsystem::GetLoadedUsdMeshes(int64 AssetId, const FString& Format, FUSDMeshData& OutMeshData) const
{
#if WITH_USD_SUPPORT
	FString Path;
	const UUSDMeshCache* MeshCache = GEngine ? GEngine->GetEngineSubsystem<UUSDMeshCache>() : nullptr;
	if (!MeshCache || !GetRenditionFilePath(AssetId, Format, Path) || !MeshCache->IsCached(Path))
	{
		return false;
	}
	OutMeshData = MeshCache->GetCachedMeshData(Path);
	return OutMeshData.bIsValid;
#else
	return false;
#endif
}

void UTurboTwinAssetMountSubsystem::BeginRenditionRequest(int64 AssetId, const FString& Format, FOnAssetMountReady Callback)
{
	if (JoinInFlight(AssetId, Format, Callback))
	{
		return;
	}

	FInFlightRequest& Slot = InFlight.Add(AssetId);
	Slot.Format = Format;
	Slot.VersionId = GetCurrentVersionId(AssetId, Format);
	Slot.Waiters.Add(MoveTemp(Callback));

	UE_LOG(LogTurboTwinAssetMount, Log, TEXT("Rendition request (%lld): resolving %s rendition from Spacetime."), AssetId, *Format);
	TryResolveAndDownload(AssetId, ResolveMaxAttempts);
}

bool UTurboTwinAssetMountSubsystem::GetLoadedPointCloud(int64 AssetId, FUSDMeshData& OutMeshData) const
{
	const TObjectPtr<UObject>* Cloud = PointClouds.Find(AssetId);
	if (!Cloud || !*Cloud || !PointCloudVersionIds.Contains(AssetId))
	{
		return false;
	}
	OutMeshData.SourceFilePath = (*Cloud)->GetName();
	OutMeshData.PointClouds.Add(*Cloud);
	OutMeshData.bIsValid = true;
	return true;
}

FString UTurboTwinAssetMountSubsystem::GetInFlightFormat(int64 AssetId) const
{
	const FInFlightRequest* Slot = InFlight.Find(AssetId);
	return Slot && !Slot->Format.IsEmpty() ? Slot->Format : FString(PakFormat);
}

bool UTurboTwinAssetMountSubsystem::JoinInFlight(int64 AssetId, const FString& Format, FOnAssetMountReady& Callback)
{
	FInFlightRequest* Existing = InFlight.Find(AssetId);
	if (!Existing)
	{
		return false;
	}
	if (Existing->Format.Equals(Format, ESearchCase::IgnoreCase))
	{
		Existing->Waiters.Add(MoveTemp(Callback));
		return true;
	}

	// The other rendition's outcome says nothing about this one, so it starts afresh either way.
	Existing->Waiters.Add(FOnAssetMountReady::CreateWeakLambda(this,
		[this, AssetId, Format, Callback = MoveTemp(Callback)](bool, const FString& Error)
		{
			if (bDraining)
			{
				Callback.ExecuteIfBound(false, Error);
			}
			else if (Format.IsEmpty())
			{
				RequestMount(AssetId, Callback);
			}
			else if (TurboTwinPointCloud::IsFileFormat(Format))
			{
				RequestPointCloud(AssetId, Format, Callback);
			}
			else
			{
				RequestRenditionFile(AssetId, Format, Callback);
			}
		}));
	return true;
}

namespace
{
	/** The unit cooked content is compatible across: engine major.minor. */
	FString CurrentEngineCompatVersion()
	{
		const FEngineVersion& EV = FEngineVersion::Current();
		return FString::Printf(TEXT("%u.%u"), EV.GetMajor(), EV.GetMinor());
	}

	/** Engine-version pre-flight: true when the mount metadata
	 *  carries no engine version (legacy upload — tolerated, the editor extract
	 *  quarantine stays their backstop) or a version matching this build.
	 *  A recorded version that does not match means the cooked content misparses (garbage-length
	 *  allocations, editor out-of-memory crashes) or crashes on Blueprint bytecode,
	 *  so it must be refused BEFORE download. */
	bool IsPakEngineVersionCompatible(const FString& MountJson, FString& OutStampedVersion)
	{
		TSharedPtr<FJsonObject> Obj;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(MountJson);
		if (!FJsonSerializer::Deserialize(Reader, Obj) || !Obj.IsValid())
		{
			return true; // unparseable metadata fails downstream with its own error
		}
		if (!Obj->TryGetStringField(TEXT("engine_version"), OutStampedVersion) || OutStampedVersion.IsEmpty())
		{
			return true; // unstamped legacy pak
		}
		return OutStampedVersion == CurrentEngineCompatVersion();
	}

	/** A model pak's `base_build` (in its mount metadata) against this app's own pak chunk
	 *  fingerprint. Informational only: a model pak carries its shaders inline, so a mismatch
	 *  warns and the mount goes ahead. Either side empty (unstamped pak, editor, no chunks)
	 *  skips the check. Level paks carry base_build in their `level` row, checked by
	 *  UTurboTwinSubsystem, never in `mount`. */
	void WarnOnPakBaseMismatch(int64 AssetId, const FString& MountJson)
	{
		TSharedPtr<FJsonObject> Obj;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(MountJson);
		FString PakBase;
		if (MountJson.IsEmpty() || !FJsonSerializer::Deserialize(Reader, Obj) || !Obj.IsValid()
			|| !Obj->TryGetStringField(TEXT("base_build"), PakBase) || PakBase.IsEmpty())
		{
			return;
		}
		// Compare on a pool thread: a cache hit mounts in the same call as RequestMount's
		// warm-up, and GetBaseFingerprint blocks while the chunks hash (seconds per 350 MB on
		// the first session after an install or update). The check only logs, so it may land
		// after the mount.
		Async(EAsyncExecution::ThreadPool, [AssetId, PakBase]()
		{
			const FString RunningBase = FTurboTwinPakLoader::GetBaseFingerprint();
			if (RunningBase.IsEmpty())
			{
				UE_LOG(LogTurboTwinAssetMount, Log, TEXT("RequestMount(%lld): no base fingerprint for this app, skipping the base_build check."), AssetId);
				return;
			}
			if (!PakBase.Equals(RunningBase, ESearchCase::IgnoreCase))
			{
				UE_LOG(LogTurboTwinAssetMount, Warning,
					TEXT("RequestMount(%lld): pak was exported against base %s but this app's pak chunks hash to %s. Re-export and republish the asset, trying anyway."),
					AssetId, *PakBase, *RunningBase);
			}
		});
	}
}

void UTurboTwinAssetMountSubsystem::TryResolveAndDownload(int64 AssetId, int32 AttemptsRemaining, bool bRepresigned)
{
	// The request may have resolved (or the subsystem may be tearing down)
	// between scheduling this attempt and it firing.
	if (!InFlight.Contains(AssetId))
	{
		return;
	}

	FString DownloadUrl, Filename, ExpectedHash, MountJson, BlobPath, Error;
	int64 ExpectedSize = 0;
	int32 ChunkCount = 0;
	const EPakResolve Result = ResolvePakDownload(
		AssetId, DownloadUrl, Filename, ExpectedHash, ExpectedSize, ChunkCount, MountJson, BlobPath, Error);

	// Engine-version pre-flight, before any bytes move.
	if ((Result == EPakResolve::Ready || Result == EPakResolve::NeedsPresign) && !MountJson.IsEmpty())
	{
		FString StampedVersion;
		if (!IsPakEngineVersionCompatible(MountJson, StampedVersion))
		{
			const FString VersionError = FString::Printf(
				TEXT("pak was cooked by engine %s but this build runs %s — refusing to download/mount; re-export the asset on the current engine"),
				*StampedVersion, *CurrentEngineCompatVersion());
			UE_LOG(LogTurboTwinAssetMount, Error, TEXT("RequestMount(%lld): %s"), AssetId, *VersionError);
			ResolveInFlight(AssetId, false, VersionError, /*bPermanent=*/true);
			return;
		}
	}

	switch (Result)
	{
	case EPakResolve::Ready:
		if (!DownloadUrl.IsEmpty())
		{
			DownloadPakDirect(AssetId, DownloadUrl, Filename, ExpectedHash, ExpectedSize, MountJson, DownloadMaxAttempts, bRepresigned);
		}
		else
		{
			// Legacy chunked pak (uploaded before the whole-file switch): the
			// launcher reassembles its chunks. This path requires the launcher.
			UE_LOG(LogTurboTwinAssetMount, Warning,
				TEXT("RequestMount(%lld): pak has no download_url (chunk_count=%d) — falling back to the launcher (must be running)."),
				AssetId, ChunkCount);
			IssueLauncherDownload(AssetId);
		}
		return;

	case EPakResolve::NeedsPresign:
	{
		// Broker upload: no persisted download_url. A warm disk cache needs no
		// URL at all — the content-addressed leaf existing is the whole test
		// (same fast path as DownloadPakDirect) — so check it BEFORE minting:
		// the presign is a cloud round-trip (module -> broker -> identity), and
		// a transient failure there was observed failing a mount whose bytes
		// were already sitting on disk from the previous session.
		const FString CachePath = ResolveCachePath(AssetId, ExpectedHash, Filename);
		if (FPaths::FileExists(CachePath))
		{
			UE_LOG(LogTurboTwinAssetMount, Log,
				TEXT("RequestMount(%lld): cache hit (%s) — mounting without minting a presign."), AssetId, *CachePath);
			DownloadProgress.Add(AssetId, 1.0f);
			PruneCacheSiblings(AssetId, CachePath);
			MountAfterDownload(AssetId, CachePath, MountJson);
			return;
		}

		// Cold cache: mint a fresh read presign on demand, then download.
		// Async — resolves the in-flight waiters via HandleBlobPresignResult
		// -> DownloadPakDirect.
		PresignAndDownload(AssetId, BlobPath, Filename, ExpectedHash, ExpectedSize, MountJson, PresignMaxAttempts, bRepresigned);
		return;
	}

	case EPakResolve::NotLoadedYet:
		if (AttemptsRemaining > 0)
		{
			if (UGameInstance* GI = GetGameInstance())
			{
				TWeakObjectPtr<UTurboTwinAssetMountSubsystem> Self(this);
				const int64 AssetIdCopy = AssetId;
				const int32 Next = AttemptsRemaining - 1;
				FTimerHandle Handle;
				GI->GetTimerManager().SetTimer(
					Handle,
					[Self, AssetIdCopy, Next, bRepresigned]()
					{
						if (Self.IsValid())
						{
							Self->TryResolveAndDownload(AssetIdCopy, Next, bRepresigned);
						}
					},
					ResolveRetrySeconds,
					/*bLoop=*/false);
				return;
			}
		}
		ResolveInFlight(AssetId, false, FString::Printf(
			TEXT("asset %lld: no %s rendition / current version / file / mount metadata after waiting for the asset-module subscription. Is it published with that rendition?"),
			AssetId, *GetInFlightFormat(AssetId)));
		return;

	case EPakResolve::PermanentError:
	default:
		ResolveInFlight(AssetId, false, Error, /*bPermanent=*/true);
		return;
	}
}

UTurboTwinAssetMountSubsystem::EPakResolve UTurboTwinAssetMountSubsystem::ResolvePakDownload(
	int64 AssetId,
	FString& OutDownloadUrl,
	FString& OutFilename,
	FString& OutExpectedHash,
	int64& OutExpectedSize,
	int32& OutChunkCount,
	FString& OutMountJson,
	FString& OutBlobPath,
	FString& OutError) const
{
	UTTaDbConnection* Conn = FSTDBHelperUtilities::GetAssetConnection();
	if (!Conn || !Conn->Db
		|| !Conn->Db->MyAssetRendition
		|| !Conn->Db->MyAssetFile
		|| !Conn->Db->AssetMetadata || !Conn->Db->AssetMetadata->FileId)
	{
		return EPakResolve::NotLoadedYet; // connection / table cache not ready yet
	}

	// (asset_id, format) -> rendition -> current_version_id -> primary AssetFile,
	// via the caller-scoped `my_*` view helpers. A missing rendition, an
	// unpublished version, and uncached file rows are all transient misses.
	const FString Format = GetInFlightFormat(AssetId);
	const TOptional<FTTaAssetRenditionType> Rendition = FindRendition(AssetId, Format);
	if (!Rendition || !Rendition->CurrentVersionId.bHasValue)
	{
		return EPakResolve::NotLoadedYet;
	}
	const TOptional<FTTaAssetFileType> Primary = FindPrimaryFile(Rendition->CurrentVersionId.Value);
	if (!Primary)
	{
		return EPakResolve::NotLoadedYet;
	}

	if (Format.Equals(PakFormat, ESearchCase::IgnoreCase))
	{
		// primary file -> AssetMetadata(key="mount"). The mount point is mandatory
		// for OnDemand paks; if it hasn't synced yet, treat it as a transient miss.
		const TArray<FTTaAssetMetadataType> Meta = Conn->Db->AssetMetadata->FileId->Filter(Primary->FileId);
		const FTTaAssetMetadataType* Mount = Meta.FindByPredicate(
			[](const FTTaAssetMetadataType& M) { return M.Key.Equals(TEXT("mount"), ESearchCase::IgnoreCase); });
		if (!Mount)
		{
			return EPakResolve::NotLoadedYet;
		}
		OutMountJson = Mount->Value;

		// The `payload` marker (written by launcher package-on-demand) is the
		// enforced audit trail of the payload trust model: the spawner
		// refuses payload classes from an unstamped asset. Remember it here —
		// this is the one place the file's metadata is in hand.
		if (Meta.ContainsByPredicate(
			[](const FTTaAssetMetadataType& M) { return M.Key.Equals(TEXT("payload"), ESearchCase::IgnoreCase); }))
		{
			PayloadStampedAssets.Add(AssetId);
		}
	}

	OutFilename = Primary->Filename;
	OutExpectedHash = Primary->Hash;
	OutExpectedSize = static_cast<int64>(Primary->SizeBytes);
	OutChunkCount = static_cast<int32>(Primary->ChunkCount);
	OutBlobPath = Primary->BlobPath;

	// Before any download starts, and for a cached copy too: the risk is decoding it into RAM.
	if (TurboTwinPointCloud::IsFileFormat(Format) && !TurboTwinPointCloud::IsFileSizeAllowed(OutExpectedSize))
	{
		OutError = FString::Printf(TEXT("asset %lld: its %s file is %lld MB, too large to decode into memory at runtime. Publish a reduced rendition or a cooked pak instead."),
			AssetId, *Format, OutExpectedSize / (1024 * 1024));
		return EPakResolve::PermanentError;
	}
	if (TurboTwinGltf::IsFormat(Format) && !TurboTwinGltf::IsFileSizeAllowed(OutExpectedSize))
	{
		OutError = FString::Printf(TEXT("asset %lld: its %s file is %lld MB, over the 512 MB cap for a runtime glTF import. Publish a cooked pak or a smaller %s rendition instead."),
			AssetId, *Format, OutExpectedSize / (1024 * 1024), *Format);
		UE_LOG(LogTurboTwinAssetMount, Error, TEXT("Rendition request (%lld): %s"), AssetId, *OutError);
		return EPakResolve::PermanentError;
	}

	if (Primary->DownloadUrl.bHasValue && !Primary->DownloadUrl.Value.IsEmpty())
	{
		OutDownloadUrl = Primary->DownloadUrl.Value;   // whole-file: direct download
		return EPakResolve::Ready;
	}
	if (Primary->ChunkCount > 0)
	{
		// The launcher's reassembly asks for the pak rendition by name, and only old paks are chunked.
		if (!Format.Equals(PakFormat, ESearchCase::IgnoreCase))
		{
			OutError = FString::Printf(TEXT("asset %lld: its %s file is chunked, and only a whole file can be loaded."), AssetId, *Format);
			return EPakResolve::PermanentError;
		}
		OutDownloadUrl.Empty();                        // legacy chunked: launcher fallback
		return EPakResolve::Ready;
	}

	// Whole-file pak (chunk_count==0) with no persisted download_url: a broker
	// upload. The broker only mints a short-lived write SAS at upload
	// time, so no durable read URL is stored — the reader mints a fresh read
	// presign on demand via get_blob_download_url(blob_path). BlobPath carries
	// the blob to presign; the caller routes this to PresignAndDownload.
	OutDownloadUrl.Empty();
	return EPakResolve::NeedsPresign;
}

void UTurboTwinAssetMountSubsystem::DownloadPakDirect(
	int64 AssetId,
	const FString& DownloadUrl,
	const FString& Filename,
	const FString& ExpectedHash,
	int64 ExpectedSize,
	const FString& MountJson,
	int32 AttemptsRemaining,
	bool bRepresigned)
{
	const FString CachePath = ResolveCachePath(AssetId, ExpectedHash, Filename);

	// Cache-hit fast path. The leaf IS the content address and the write below is
	// atomic (.tmp -> size check -> rename), so existence is the whole test: a
	// present file is both the right content and a complete one. There is
	// deliberately no size/hash comparison here — a new AssetVersion resolves to a
	// different leaf, so it cannot alias an older download.
	if (FPaths::FileExists(CachePath))
	{
		UE_LOG(LogTurboTwinAssetMount, Log, TEXT("RequestMount(%lld): cache hit (%s), mounting."), AssetId, *CachePath);
		DownloadProgress.Add(AssetId, 1.0f); // nothing to transfer — show the box full immediately
		PruneCacheSiblings(AssetId, CachePath);
		MountAfterDownload(AssetId, CachePath, MountJson);
		return;
	}

	// Ensure the per-asset cache directory exists before the write.
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(CachePath), /*Tree=*/true);

	// The body streams into this .tmp and it survives a failed, cancelled or killed
	// attempt: its length is the resume offset. The leaf is the content address of
	// an immutable blob, so a partial can never belong to different bytes.
	const FString TmpPath = CachePath + TEXT(".tmp");
	int64 ResumeOffset = IFileManager::Get().FileSize(*TmpPath); // -1 when absent
	if (ExpectedSize > 0 && ResumeOffset == ExpectedSize)
	{
		// A completed download whose rename was interrupted.
		if (!IFileManager::Get().Move(*CachePath, *TmpPath, /*Replace=*/true))
		{
			IFileManager::Get().Delete(*TmpPath, /*RequireExists=*/false);
			ResolveInFlight(AssetId, false, FString::Printf(
				TEXT("asset %lld: failed to rename %s -> %s."), AssetId, *TmpPath, *CachePath));
			return;
		}
		UE_LOG(LogTurboTwinAssetMount, Log, TEXT("RequestMount(%lld): complete .tmp found, renamed to %s, mounting."), AssetId, *CachePath);
		DownloadProgress.Add(AssetId, 1.0f);
		PruneCacheSiblings(AssetId, CachePath);
		MountAfterDownload(AssetId, CachePath, MountJson);
		return;
	}
	if (ResumeOffset >= 0 && (ExpectedSize <= 0 || ResumeOffset > ExpectedSize))
	{
		// Oversized, or no size to resume against: start fresh.
		IFileManager::Get().Delete(*TmpPath, /*RequireExists=*/false);
		ResumeOffset = 0;
	}
	ResumeOffset = FMath::Max<int64>(ResumeOffset, 0);

	// Start the fill where the .tmp already is, so a resume does not flash empty.
	DownloadProgress.Add(AssetId, ExpectedSize > 0
		? static_cast<float>(static_cast<double>(ResumeOffset) / static_cast<double>(ExpectedSize)) : 0.f);

	FArchive* Writer = IFileManager::Get().CreateFileWriter(*TmpPath, ResumeOffset > 0 ? FILEWRITE_Append : 0);
	if (!Writer)
	{
		ResolveInFlight(AssetId, false, FString::Printf(
			TEXT("asset %lld: failed to open %s for writing."), AssetId, *TmpPath));
		return;
	}
	// The engine writes into this from the HTTP thread and keeps its own reference
	// until cancel or shutdown, not on completion: the completion lambda closes it.
	const TSharedRef<FArchive> Archive = MakeShareable(Writer);

	FHttpModule& Http = FHttpModule::Get();
	const TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Req = Http.CreateRequest();
	Req->SetVerb(TEXT("GET"));
	Req->SetURL(DownloadUrl);
	if (ResumeOffset > 0)
	{
		Req->SetHeader(TEXT("Range"), FString::Printf(TEXT("bytes=%lld-"), ResumeOffset));
	}
	Req->SetResponseBodyReceiveStream(Archive);
	// No total timeout: a big pak on a slow link legitimately takes longer than any
	// fixed cap. Only a stall fails the attempt (the engine reports it as
	// ConnectionError, which retries and resumes). Set per request rather than
	// inherited, since host projects override HttpActivityTimeout in their ini.
	Req->SetActivityTimeout(30.f);

	// The status line as it arrived. On the curl backend the response object only
	// learns its code when curl reports completion, so an aborted request (activity
	// timeout, cancel) completes with code 0 there; this delegate saw the headers
	// long before. Dispatched on the game thread like the other delegates.
	const TSharedRef<int32, ESPMode::ThreadSafe> SeenStatus = MakeShared<int32, ESPMode::ThreadSafe>(0);
	Req->OnStatusCodeReceived().BindLambda([SeenStatus](FHttpRequestPtr, int32 StatusCode) { *SeenStatus = StatusCode; });

	TWeakObjectPtr<UTurboTwinAssetMountSubsystem> Self(this);
	const int64 AssetIdCopy = AssetId;
	const FString CachePathCopy = CachePath;
	const FString MountJsonCopy = MountJson;
	const int64 ExpectedSizeCopy = ExpectedSize;
	// Blob URL minus its SAS query: names the blob in errors without logging the signature.
	int32 QueryStart = INDEX_NONE;
	const FString BlobUrlCopy = DownloadUrl.FindChar(TEXT('?'), QueryStart) ? DownloadUrl.Left(QueryStart) : DownloadUrl;

	// Drive the download bounds-box fill: (ResumeOffset + bytesReceived) / ExpectedSize, clamped.
	// With the default HTTP backend these delegates dispatch on the game thread, so
	// writing DownloadProgress here is safe against GetDownloadProgress (read from the
	// component Tick). If the EventLoop HTTP backend is ever enabled, this would need
	// to marshal to the game thread (or DownloadProgress made atomic).
	Req->OnRequestProgress64().BindLambda(
		[Self, AssetIdCopy, ExpectedSizeCopy, ResumeOffset](FHttpRequestPtr, uint64 /*BytesSent*/, uint64 BytesReceived)
		{
			if (UTurboTwinAssetMountSubsystem* S = Self.Get())
			{
				const float P = (ExpectedSizeCopy > 0)
					? FMath::Clamp(static_cast<float>(static_cast<double>(ResumeOffset + static_cast<int64>(BytesReceived)) / static_cast<double>(ExpectedSizeCopy)), 0.f, 1.f)
					: -1.f; // unknown size → indeterminate (component pulses)
				S->DownloadProgress.Add(AssetIdCopy, P);
			}
		});

	Req->OnProcessRequestComplete().BindLambda(
		[Self, AssetIdCopy, CachePathCopy, MountJsonCopy, ExpectedSizeCopy, BlobUrlCopy, Archive, TmpPath, ResumeOffset, SeenStatus,
		 DownloadUrlCopy = DownloadUrl, FilenameCopy = Filename, ExpectedHashCopy = ExpectedHash, AttemptsRemaining, bRepresigned]
		(FHttpRequestPtr Request, FHttpResponsePtr Response, bool bSuccess)
		{
			// Close first, even on teardown: the engine's own reference does not close
			// the file, and the rename below fails on Windows while the handle is open.
			const bool bClosed = Archive->Close();
			const int32 ResponseCode = Response.IsValid() ? Response->GetResponseCode() : 0;
			const int32 Code = ResponseCode != 0 ? ResponseCode : *SeenStatus; // 0: no status line ever arrived, so nothing was appended
			// The appended bytes are pak bytes only for a 206, or a 200 on a fresh start.
			const bool bBodyIsOurs = Code == 206 || (Code == 200 && ResumeOffset == 0);
			// Drops whatever this attempt appended (an error body, or a whole blob sent
			// in answer to the Range), keeping the bytes earlier attempts verified. A 200
			// on a resume means the server ignores Range: drop the partial too, so the
			// next attempt sends no Range instead of repeating the same ignored request.
			auto TruncateTmp = [&TmpPath, ResumeOffset, Code]()
			{
				if (Code == 200 && ResumeOffset > 0)
				{
					IFileManager::Get().Delete(*TmpPath, /*RequireExists=*/false);
					return;
				}
				TUniquePtr<IFileHandle> Handle(FPlatformFileManager::Get().GetPlatformFile().OpenWrite(*TmpPath, /*bAppend=*/true));
				if (!Handle || !Handle->Truncate(ResumeOffset))
				{
					UE_LOG(LogTurboTwinAssetMount, Warning, TEXT("could not truncate %s to %lld bytes."), *TmpPath, ResumeOffset);
				}
			};
			// Repair the .tmp before the teardown return as well: the next launch
			// resumes from whatever length is left here. A failed flush means the
			// length lies, so that attempt's bytes go too.
			if (!bClosed || (Code != 0 && !bBodyIsOurs))
			{
				TruncateTmp();
			}
			const int64 TmpLength = IFileManager::Get().FileSize(*TmpPath);
			UE_LOG(LogTurboTwinAssetMount, Log, TEXT("RequestMount(%lld): pak GET finished, HTTP %d, .tmp now %lld bytes."),
				AssetIdCopy, Code, TmpLength);
			if (!Self.IsValid())
			{
				return; // subsystem torn down; nothing to resolve
			}
			UTurboTwinAssetMountSubsystem* SelfPtr = Self.Get();
			if (!bClosed)
			{
				SelfPtr->ResolveInFlight(AssetIdCopy, false, FString::Printf(
					TEXT("asset %lld: failed to flush pak to %s."), AssetIdCopy, *TmpPath));
				return;
			}
			if (!bSuccess || !Response.IsValid())
			{
				// A connection reset mid-transfer is transient, and without a retry
				// one blip costs the pak for the whole session — for a ground surface
				// that also opens the terrain gate without it. libcurl 56 (reset by
				// peer) surfaces as Other, not ConnectionError, so both retry, and an
				// activity timeout (a stall) is reported as ConnectionError too.
				// Appends are sequential, so the .tmp (repaired above) is valid up to
				// its length and the retry resumes from there. TimedOut only ever meant
				// the total timeout, which this request no longer sets; Cancelled is
				// teardown (the InFlight check covers it). Same URL: a 403 from an
				// expired SAS is re-presigned below.
				const EHttpFailureReason Why = Request.IsValid() ? Request->GetFailureReason() : EHttpFailureReason::None;
				UGameInstance* GI = SelfPtr->GetGameInstance();
				if (AttemptsRemaining > 0 && GI && SelfPtr->InFlight.Contains(AssetIdCopy)
					&& (Why == EHttpFailureReason::ConnectionError || Why == EHttpFailureReason::Other))
				{
					UE_LOG(LogTurboTwinAssetMount, Warning,
						TEXT("RequestMount(%lld): pak download failed (%s) — retrying in %.0fs (%d attempt(s) left)."),
						AssetIdCopy, LexToString(Why), TransferRetrySeconds, AttemptsRemaining);
					const int32 Next = AttemptsRemaining - 1;
					FTimerHandle Handle;
					GI->GetTimerManager().SetTimer(
						Handle,
						[Self, AssetIdCopy, DownloadUrlCopy, FilenameCopy, ExpectedHashCopy, ExpectedSizeCopy, MountJsonCopy, Next, bRepresigned]()
						{
							if (Self.IsValid() && Self->InFlight.Contains(AssetIdCopy))
							{
								Self->DownloadPakDirect(AssetIdCopy, DownloadUrlCopy, FilenameCopy, ExpectedHashCopy, ExpectedSizeCopy, MountJsonCopy, Next, bRepresigned);
							}
						},
						TransferRetrySeconds, /*bLoop=*/false);
					return;
				}
				SelfPtr->ResolveInFlight(AssetIdCopy, false, FString::Printf(
					TEXT("asset %lld: pak download HTTP request failed (%s)."), AssetIdCopy, LexToString(Why)));
				return;
			}
			if (!bBodyIsOurs)
			{
				// The body was an error page or a whole blob, dropped above.
				// An expired SAS on a retry: re-mint once instead of failing the mount
				// for the session. A 403 on the first attempt, or after a re-presign, fails.
				if (Code == 403 && AttemptsRemaining < DownloadMaxAttempts && !bRepresigned)
				{
					UE_LOG(LogTurboTwinAssetMount, Warning,
						TEXT("RequestMount(%lld): pak download got HTTP 403 on a retry, re-minting the presign."), AssetIdCopy);
					SelfPtr->TryResolveAndDownload(AssetIdCopy, ResolveMaxAttempts, /*bRepresigned=*/true);
					return;
				}
				// A presigned SAS is minted right before the GET, so 404 is a genuinely missing blob.
				const TCHAR* Hint = Code == 404 ? TEXT("blob missing from storage")
					: Code == 403 ? TEXT("SAS rejected or expired")
					: Code == 200 ? TEXT("server ignored the Range header")
					: TEXT("unexpected response");
				SelfPtr->ResolveInFlight(AssetIdCopy, false, FString::Printf(
					TEXT("asset %lld: pak download returned HTTP %d for %s (%s)."), AssetIdCopy, Code, *BlobUrlCopy, Hint));
				return;
			}
			if (ExpectedSizeCopy > 0 && TmpLength != ExpectedSizeCopy)
			{
				SelfPtr->ResolveInFlight(AssetIdCopy, false, FString::Printf(
					TEXT("asset %lld: downloaded %lld bytes, expected %lld (truncated transfer)."), AssetIdCopy, TmpLength, ExpectedSizeCopy));
				return;
			}
			// Atomic write: stage to a temp file, then rename over the final
			// content-addressed path. Together with the size check above this is
			// what lets the cache-hit path treat mere existence as proof — a
			// present leaf can never be a truncated partial, so a killed download
			// leaves only a .tmp behind and resumes next launch.
			if (!IFileManager::Get().Move(*CachePathCopy, *TmpPath, /*Replace=*/true))
			{
				IFileManager::Get().Delete(*TmpPath, /*RequireExists=*/false);
				SelfPtr->ResolveInFlight(AssetIdCopy, false, FString::Printf(
					TEXT("asset %lld: failed to rename %s -> %s."), AssetIdCopy, *TmpPath, *CachePathCopy));
				return;
			}
			// Network transfer done — pin the fill to full for the (in-editor)
			// extract/mount tail; left at 1.0 until overwritten or torn down.
			SelfPtr->DownloadProgress.Add(AssetIdCopy, 1.0f);
			SelfPtr->PruneCacheSiblings(AssetIdCopy, CachePathCopy);
			SelfPtr->MountAfterDownload(AssetIdCopy, CachePathCopy, MountJsonCopy);
		});

	// Keep the handle so Deinitialize can cancel the transfer on teardown.
	if (FInFlightRequest* Slot = InFlight.Find(AssetId))
	{
		Slot->HttpRequest = Req;
	}

	if (ResumeOffset > 0)
	{
		UE_LOG(LogTurboTwinAssetMount, Log, TEXT("RequestMount(%lld): downloading pak directly from blob storage -> %s, resuming from %lld bytes."), AssetId, *CachePath, ResumeOffset);
	}
	else
	{
		UE_LOG(LogTurboTwinAssetMount, Log, TEXT("RequestMount(%lld): downloading pak directly from blob storage -> %s, fresh."), AssetId, *CachePath);
	}
	Req->ProcessRequest();
}

void UTurboTwinAssetMountSubsystem::IssueLauncherDownload(int64 AssetId)
{
	FHttpModule& Http = FHttpModule::Get();
	const TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Req = Http.CreateRequest();

	Req->SetVerb(TEXT("POST"));
	Req->SetURL(FString::Printf(TEXT("%s/asset/download"), LauncherApiBaseUrl));
	Req->SetHeader(TEXT("Content-Type"), TEXT("application/json"));

	// Legacy fallback ONLY (chunk_count>0, no download_url): the launcher owns
	// the chunk-reassembly + BLAKE3 verify and returns the on-disk path + mount
	// JSON. `format:"pak"` resolves the pak rendition of the asset. `cache_root`
	// is this subsystem's own PakCache, so the reassembled pak lands in the
	// cache that survives app updates instead of a launcher-relative folder.
	FString CacheRoot = FPaths::Combine(GetDefault<UTurboTwinSettings>()->GetDownloadCacheDirectory(), TEXT("PakCache"));
	CacheRoot.ReplaceInline(TEXT("\\"), TEXT("/"));
	CacheRoot.ReplaceInline(TEXT("\""), TEXT("\\\""));
	const FString Body = FString::Printf(TEXT("{\"asset_id\":%lld,\"format\":\"pak\",\"cache_root\":\"%s\"}"), AssetId, *CacheRoot);
	Req->SetContentAsString(Body);

	TWeakObjectPtr<UTurboTwinAssetMountSubsystem> Self(this);
	const int64 AssetIdCopy = AssetId;

	Req->OnProcessRequestComplete().BindLambda(
		[Self, AssetIdCopy](FHttpRequestPtr, FHttpResponsePtr Response, bool bSuccess)
		{
			if (!Self.IsValid())
			{
				return; // subsystem torn down; nothing to resolve
			}
			UTurboTwinAssetMountSubsystem* SelfPtr = Self.Get();
			if (!bSuccess || !Response.IsValid())
			{
				const FString Err = TEXT("Launcher /asset/download HTTP request failed (is the launcher running on port 19871?)");
				UE_LOG(LogTurboTwinAssetMount, Warning, TEXT("RequestMount(%lld): %s"), AssetIdCopy, *Err);
				SelfPtr->ResolveInFlight(AssetIdCopy, false, Err);
				return;
			}
			const int32 Code = Response->GetResponseCode();
			if (Code < 200 || Code >= 300)
			{
				const FString Err = FString::Printf(TEXT("Launcher /asset/download returned HTTP %d: %s"), Code, *Response->GetContentAsString());
				UE_LOG(LogTurboTwinAssetMount, Warning, TEXT("RequestMount(%lld): %s"), AssetIdCopy, *Err);
				SelfPtr->ResolveInFlight(AssetIdCopy, false, Err);
				return;
			}

			// The launcher returns `{"path": "<absolute>", "mount_json": "<json>"}`.
			TSharedPtr<FJsonObject> JsonObj;
			const TSharedRef<TJsonReader<>> JsonReader = TJsonReaderFactory<>::Create(Response->GetContentAsString());
			if (!FJsonSerializer::Deserialize(JsonReader, JsonObj) || !JsonObj.IsValid())
			{
				const FString Err = FString::Printf(TEXT("Launcher /asset/download returned malformed JSON: %s"), *Response->GetContentAsString());
				UE_LOG(LogTurboTwinAssetMount, Warning, TEXT("RequestMount(%lld): %s"), AssetIdCopy, *Err);
				SelfPtr->ResolveInFlight(AssetIdCopy, false, Err);
				return;
			}

			FString ResolvedPath;
			FString MountJson;
			JsonObj->TryGetStringField(TEXT("path"), ResolvedPath);
			JsonObj->TryGetStringField(TEXT("mount_json"), MountJson);
			if (ResolvedPath.IsEmpty())
			{
				const FString Err = TEXT("Launcher /asset/download response missing `path` field");
				UE_LOG(LogTurboTwinAssetMount, Warning, TEXT("RequestMount(%lld): %s"), AssetIdCopy, *Err);
				SelfPtr->ResolveInFlight(AssetIdCopy, false, Err);
				return;
			}
			if (!FPaths::FileExists(ResolvedPath))
			{
				const FString Err = FString::Printf(TEXT("Launcher reported success but file does not exist at %s"), *ResolvedPath);
				UE_LOG(LogTurboTwinAssetMount, Warning, TEXT("RequestMount(%lld): %s"), AssetIdCopy, *Err);
				SelfPtr->ResolveInFlight(AssetIdCopy, false, Err);
				return;
			}

			// Legacy path can't report byte progress — mark the fill full at completion.
			SelfPtr->DownloadProgress.Add(AssetIdCopy, 1.0f);
			SelfPtr->MountAfterDownload(AssetIdCopy, ResolvedPath, MountJson);
		});

	// Keep the handle so Deinitialize can cancel the transfer on teardown.
	if (FInFlightRequest* Slot = InFlight.Find(AssetId))
	{
		Slot->HttpRequest = Req;
	}

	// Legacy launcher path gives no byte-level progress — show an indeterminate pulse
	// (the component pulses on -1) until completion flips the fill to full.
	DownloadProgress.Add(AssetId, -1.0f);
	Req->ProcessRequest();
}

namespace
{
	/** Unwrap the asset module's {success, data:{url, expires_in}} reply of
	 *  get_blob_download_url, the same shape the other clients decode.
	 *  @param OutExpiresIn Lifetime of the URL in seconds; 0 when the reply carries none.
	 *  @param OutError     The envelope's own error text, when it reported a failure.
	 *  @return             True when the reply carries a URL. */
	bool ParseBlobUrlEnvelope(const FString& Result, FString& OutUrl, double& OutExpiresIn, FString& OutError)
	{
		OutUrl.Reset();
		OutExpiresIn = 0.0;
		OutError.Reset();
		TSharedPtr<FJsonObject> JsonObj;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Result);
		if (FJsonSerializer::Deserialize(Reader, JsonObj) && JsonObj.IsValid())
		{
			bool bEnvelopeOk = false;
			if (JsonObj->TryGetBoolField(TEXT("success"), bEnvelopeOk) && bEnvelopeOk)
			{
				const TSharedPtr<FJsonObject>* Data = nullptr;
				if (JsonObj->TryGetObjectField(TEXT("data"), Data) && Data && Data->IsValid())
				{
					(*Data)->TryGetStringField(TEXT("url"), OutUrl);
					(*Data)->TryGetNumberField(TEXT("expires_in"), OutExpiresIn);
				}
			}
			else
			{
				JsonObj->TryGetStringField(TEXT("error"), OutError);
			}
		}
		return !OutUrl.IsEmpty();
	}
}

void UTurboTwinBlobPresignWaiter::OnComplete(const FTTaProcedureEventContext& /*Context*/, const FString& Result, bool bSuccess)
{
	if (UTurboTwinAssetMountSubsystem* S = Owner.Get())
	{
		if (!FolderKey.IsEmpty())
		{
			S->HandleFolderPresignResult(*this, Result, bSuccess);
			return;
		}
		if (ReadUrlDone)
		{
			S->HandleReadUrlResult(this, Result, bSuccess);
			return;
		}
		S->HandleBlobPresignResult(AssetId, BlobPath, Filename, ExpectedHash, ExpectedSize, MountJson, AttemptsRemaining, Result, bSuccess, bRepresigned);
	}
}

void UTurboTwinAssetMountSubsystem::PresignAndDownload(
	int64 AssetId,
	const FString& BlobPath,
	const FString& Filename,
	const FString& ExpectedHash,
	int64 ExpectedSize,
	const FString& MountJson,
	int32 AttemptsRemaining,
	bool bRepresigned)
{
	UTTaDbConnection* Conn = FSTDBHelperUtilities::GetAssetConnection();
	if (!Conn || !Conn->Procedures)
	{
		ResolveInFlight(AssetId, false, FString::Printf(
			TEXT("asset %lld: no asset-module connection to mint a blob download presign."), AssetId));
		return;
	}
	if (BlobPath.IsEmpty())
	{
		ResolveInFlight(AssetId, false, FString::Printf(
			TEXT("asset %lld: pak AssetFile has no blob_path — cannot mint a presign."), AssetId));
		return;
	}

	// The generated get_blob_download_url callback is a dynamic delegate carrying
	// only (Context, Result, bSuccess): no asset id, and a failure envelope has no
	// URL to correlate against. So bind a per-call waiter that remembers which
	// asset + download params this presign is for. PresignWaiters (a UPROPERTY)
	// keeps it alive across the round-trip — the bound delegate is only a weak ref.
	UTurboTwinBlobPresignWaiter* Waiter = NewObject<UTurboTwinBlobPresignWaiter>(this);
	Waiter->AssetId = AssetId;
	Waiter->BlobPath = BlobPath;
	Waiter->Filename = Filename;
	Waiter->ExpectedHash = ExpectedHash;
	Waiter->ExpectedSize = ExpectedSize;
	Waiter->MountJson = MountJson;
	Waiter->AttemptsRemaining = AttemptsRemaining;
	Waiter->bRepresigned = bRepresigned;
	Waiter->Owner = this;
	PresignWaiters.Add(AssetId, Waiter);

	FTTaOnGetBlobDownloadUrlComplete Callback;
	Callback.BindDynamic(Waiter, &UTurboTwinBlobPresignWaiter::OnComplete);

	UE_LOG(LogTurboTwinAssetMount, Log,
		TEXT("RequestMount(%lld): pak download_url unset (broker upload) — minting on-demand read presign via get_blob_download_url(%s)."),
		AssetId, *BlobPath);
	Conn->Procedures->GetBlobDownloadUrl(BlobPath, Callback);
}

void UTurboTwinAssetMountSubsystem::HandleBlobPresignResult(
	int64 AssetId,
	const FString& BlobPath,
	const FString& Filename,
	const FString& ExpectedHash,
	int64 ExpectedSize,
	const FString& MountJson,
	int32 AttemptsRemaining,
	const FString& Result,
	bool bSuccess,
	bool bRepresigned)
{
	// Release the per-call waiter — the round-trip is over.
	PresignWaiters.Remove(AssetId);

	// The request may have been drained (Deinitialize) between call and reply.
	if (!InFlight.Contains(AssetId))
	{
		return;
	}

	// Bounded retry for a failed presign: the mint is a cloud round-trip
	// (module -> broker -> identity) that can transiently die server-side, and
	// without a retry one blip costs the model for the whole session. Covers
	// both failure SHAPES of a reply — a failed procedure result, and an error
	// envelope (no URL). A reply that never arrives (socket closed mid-call) is
	// not seen here at all: HandleAssetConnectionReady re-sends those.
	auto RetryPresign = [this, AssetId, BlobPath, Filename, ExpectedHash, ExpectedSize, MountJson, AttemptsRemaining, bRepresigned](const FString& Why) -> bool
	{
		if (AttemptsRemaining <= 0)
		{
			return false;
		}
		UGameInstance* GI = GetGameInstance();
		if (!GI)
		{
			return false;
		}
		UE_LOG(LogTurboTwinAssetMount, Warning,
			TEXT("RequestMount(%lld): presign failed (%s) — retrying in 2s (%d attempt(s) left)."),
			AssetId, *Why, AttemptsRemaining);
		TWeakObjectPtr<UTurboTwinAssetMountSubsystem> Self(this);
		const int32 Next = AttemptsRemaining - 1;
		FTimerHandle Handle;
		GI->GetTimerManager().SetTimer(
			Handle,
			[Self, AssetId, BlobPath, Filename, ExpectedHash, ExpectedSize, MountJson, Next, bRepresigned]()
			{
				if (Self.IsValid() && Self->InFlight.Contains(AssetId))
				{
					Self->PresignAndDownload(AssetId, BlobPath, Filename, ExpectedHash, ExpectedSize, MountJson, Next, bRepresigned);
				}
			},
			2.0f, /*bLoop=*/false);
		return true;
	};

	if (!bSuccess)
	{
		if (RetryPresign(TEXT("procedure call failed, no reply")))
		{
			return;
		}
		ResolveInFlight(AssetId, false, FString::Printf(
			TEXT("asset %lld: get_blob_download_url procedure call failed (no reply)."), AssetId));
		return;
	}

	// The envelope is NOT the URL; handing the raw string to the HTTP GET would fetch
	// a bogus path.
	FString Url;
	FString EnvelopeError;
	double ExpiresInSeconds = 0.0; // unused here: the URL is used at once
	if (!ParseBlobUrlEnvelope(Result, Url, ExpiresInSeconds, EnvelopeError))
	{
		if (RetryPresign(EnvelopeError.IsEmpty() ? TEXT("empty envelope") : *EnvelopeError))
		{
			return;
		}
		ResolveInFlight(AssetId, false, FString::Printf(
			TEXT("asset %lld: get_blob_download_url returned no URL%s%s."),
			AssetId,
			EnvelopeError.IsEmpty() ? TEXT("") : TEXT(": "),
			*EnvelopeError));
		return;
	}

	UE_LOG(LogTurboTwinAssetMount, Log,
		TEXT("RequestMount(%lld): on-demand presign resolved — downloading pak from blob storage."), AssetId);
	// The presigned SAS is short-lived (~15 min) but used immediately; the
	// existing DownloadPakDirect reports a 403 as "SAS rejected or expired" if
	// it ever raced the expiry.
	DownloadPakDirect(AssetId, Url, Filename, ExpectedHash, ExpectedSize, MountJson, DownloadMaxAttempts, bRepresigned);
}

void UTurboTwinAssetMountSubsystem::OpenTileset(int64 AssetId, FOnTurboTwinTilesetOpened OnOpened)
{
	if (!OnOpened)
	{
		return;
	}
	const auto Fail = [&OnOpened](const FString& Why)
	{
		OnOpened(false, FString(), TMap<FString, FString>(), Why);
	};
	// The version's file rows cannot be streamed, and they never change: noted before the
	// answer, so the caller's resolve walks on to the next format (as ResolveInFlight does).
	const auto FailForGood = [this, AssetId, &Fail](const FString& Why)
	{
		NoteLoadFailed(AssetId, MountTilesetFormat);
		Fail(Why);
	};

	// A proxy made after Deinitialize would never be stopped on the game thread.
	if (bDraining)
	{
		Fail(FString::Printf(TEXT("asset %lld: the session is ending."), AssetId));
		return;
	}

	// (asset_id, "3dtiles") -> rendition -> current_version_id -> the version's .3tz file.
	// The blob path of that file pins the version: a new version is a new blob.
	const TOptional<FTTaAssetRenditionType> Rendition = FindRendition(AssetId, MountTilesetFormat);
	if (!Rendition || !Rendition->CurrentVersionId.bHasValue || Rendition->CurrentVersionId.Value == 0)
	{
		Fail(FString::Printf(TEXT("asset %lld: no %s rendition with a current version in the asset tables."), AssetId, MountTilesetFormat));
		return;
	}
	const uint64 VersionId = Rendition->CurrentVersionId.Value;
	const TOptional<FTTaAssetFileType> Archive = FindTilesetArchiveFile(VersionId);
	if (!Archive)
	{
		FailForGood(FString::Printf(TEXT("asset %lld: version %llu of its %s rendition has no .3tz file in the asset tables."), AssetId, VersionId, MountTilesetFormat));
		return;
	}
	if (Archive->BlobPath.IsEmpty())
	{
		FailForGood(FString::Printf(TEXT("asset %lld: its tileset archive %s has no blob_path."), AssetId, *Archive->Filename));
		return;
	}
	if (Archive->ChunkCount > 0)
	{
		FailForGood(FString::Printf(TEXT("asset %lld: its tileset archive %s is chunked, and only a whole file can be streamed."), AssetId, *Archive->Filename));
		return;
	}
	if (Archive->SizeBytes == 0)
	{
		FailForGood(FString::Printf(TEXT("asset %lld: its tileset archive %s has no size."), AssetId, *Archive->Filename));
		return;
	}

	const TWeakObjectPtr<UTurboTwinAssetMountSubsystem> WeakThis(this);
	if (!TilesetProxy.IsValid())
	{
		// The proxy asks for a read URL from a frame tick, never from inside Open, and it
		// has its own timeout for an answer that does not come.
		TilesetProxy = MakeShared<FTurboTwinTilesetProxy>(
			[WeakThis](const FString& MintBlobPath, FTurboTwinTilesetProxy::FOnUrl MintDone)
			{
				if (UTurboTwinAssetMountSubsystem* Self = WeakThis.Get())
				{
					Self->RequestBlobReadUrl(MintBlobPath, MoveTemp(MintDone));
				}
				else
				{
					MintDone(false, FString(), 0.0);
				}
			});
	}

	UE_LOG(LogTurboTwinAssetMount, Verbose, TEXT("OpenTileset(%lld): opening %s (version %llu, %llu bytes)."),
		AssetId, *Archive->BlobPath, VersionId, Archive->SizeBytes);

	// The answer comes inside this call for an archive that is open with a read URL that
	// lasts (see FTurboTwinTilesetProxy::Open), and for an open that fails at once; else in
	// a later frame, or from Stop().
	TilesetProxy->Open(Archive->BlobPath, static_cast<int64>(Archive->SizeBytes),
		[WeakThis, AssetId, OnOpened = MoveTemp(OnOpened)](bool bOk, const FString& TilesetUrl, const FString& Error)
		{
			UTurboTwinAssetMountSubsystem* Self = WeakThis.Get();
			if (!bOk || !Self || !Self->TilesetProxy.IsValid())
			{
				OnOpened(false, FString(), TMap<FString, FString>(), FString::Printf(TEXT("asset %lld: %s."), AssetId,
					bOk ? TEXT("the session is ending") : *Error));
				return;
			}
			// The id stays in the set until Deinitialize, like its archive in the
			// proxy. If the asset later loads another rendition (a pak published in this
			// session), IsMounted is still true and the layers panel shows no download
			// percentage for it. Upgrade: IsMounted counts the id only while the asset
			// has no usable pak.
			Self->TilesetAssetIds.Add(AssetId);
			TMap<FString, FString> RequestHeaders;
			RequestHeaders.Add(FString(FTurboTwinTilesetProxy::GetSecretHeaderName()), Self->TilesetProxy->GetSecret());
			OnOpened(true, TilesetUrl, RequestHeaders, FString());
		});
}

void UTurboTwinAssetMountSubsystem::RequestBlobReadUrl(const FString& BlobPath, TFunction<void(bool bOk, const FString& Url, double ExpiresInSeconds)> Done)
{
	if (!Done)
	{
		return;
	}
	UTTaDbConnection* Conn = FSTDBHelperUtilities::GetAssetConnection();
	if (bDraining || !Conn || !Conn->Procedures)
	{
		Done(false, FString(), 0.0);
		return;
	}

	// Same per-call waiter as PresignAndDownload: the generated callback carries no
	// context, and its bound delegate is only a weak reference.
	// A waiter whose reply is lost with a closed socket stays in ReadUrlWaiters
	// until Deinitialize (the SDK drops such callbacks without calling them), and the
	// proxy's own mint timeout does the recovery. Each is a small object, one per
	// lost reply.
	UTurboTwinBlobPresignWaiter* Waiter = NewObject<UTurboTwinBlobPresignWaiter>(this);
	Waiter->BlobPath = BlobPath;
	Waiter->ReadUrlDone = MoveTemp(Done);
	Waiter->Owner = this;
	ReadUrlWaiters.Add(Waiter);

	FTTaOnGetBlobDownloadUrlComplete Callback;
	Callback.BindDynamic(Waiter, &UTurboTwinBlobPresignWaiter::OnComplete);
	Conn->Procedures->GetBlobDownloadUrl(BlobPath, Callback);
}

void UTurboTwinAssetMountSubsystem::HandleReadUrlResult(UTurboTwinBlobPresignWaiter* Waiter, const FString& Result, bool bSuccess)
{
	if (!Waiter || !Waiter->ReadUrlDone)
	{
		return;
	}
	ReadUrlWaiters.Remove(Waiter);

	// ReadUrlDone stays set on the waiter, so a second reply would come here again and
	// never reach the pak download chain. The logs name the blob path, never the URL.
	if (!bSuccess)
	{
		UE_LOG(LogTurboTwinAssetMount, Warning,
			TEXT("Read URL for %s: the get_blob_download_url procedure call failed (no reply)."), *Waiter->BlobPath);
		Waiter->ReadUrlDone(false, FString(), 0.0);
		return;
	}

	FString Url;
	FString EnvelopeError;
	double ExpiresInSeconds = 0.0;
	if (!ParseBlobUrlEnvelope(Result, Url, ExpiresInSeconds, EnvelopeError))
	{
		UE_LOG(LogTurboTwinAssetMount, Warning,
			TEXT("Read URL for %s: get_blob_download_url returned no URL%s%s."),
			*Waiter->BlobPath, EnvelopeError.IsEmpty() ? TEXT("") : TEXT(": "), *EnvelopeError);
	}
	Waiter->ReadUrlDone(!Url.IsEmpty(), Url, ExpiresInSeconds);
}

namespace
{
	/** Is @p Hex a BLAKE3 hex digest — i.e. is this cache leaf content-addressed at
	 *  all? A legacy AssetFile with no hash gets a filename-keyed leaf instead (see
	 *  ResolveCachePath), which promises nothing and so cannot be verified. The
	 *  length test mirrors PakFreshness.h. */
	bool IsBlake3Hex(const FString& Hex)
	{
		if (Hex.Len() != 2 * static_cast<int32>(sizeof(FBlake3Hash::ByteArray)))
		{
			return false;
		}
		for (const TCHAR Ch : Hex)
		{
			if (!FChar::IsHexDigit(Ch))
			{
				return false;
			}
		}
		return true;
	}

	/** Does @p MountInfoJson carry a usable mount point? FTurboTwinPakLoader::
	 *  MountSinglePak refuses an unparseable payload or an empty mount_point BEFORE
	 *  it opens the pak, so this is a failure the bytes are innocent of — and the
	 *  one an OnDemand upload actually gets wrong. Same two checks as the loader. */
	bool HasUsableMountPoint(const FString& MountInfoJson)
	{
		TSharedPtr<FJsonObject> MountInfo;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(MountInfoJson);
		if (!FJsonSerializer::Deserialize(Reader, MountInfo) || !MountInfo.IsValid())
		{
			return false;
		}
		FString MountPoint;
		return MountInfo->TryGetStringField(TEXT("mount_point"), MountPoint) && !MountPoint.IsEmpty();
	}

	/** BLAKE3 of a whole file, a megabyte at a time. BLOCKING — pool thread only.
	 *  Same hasher the editor import subsystem uses, so the hex compares directly
	 *  against AssetFile.hash (which the launcher writes with the blake3 crate).
	 *  Returns false when the file cannot be opened or a read comes up short; the
	 *  caller must NOT read that as a hash mismatch. */
	bool HashFileBlake3(const FString& AbsolutePath, FString& OutHex)
	{
		IPlatformFile& PlatformFile = FPlatformFileManager::Get().GetPlatformPhysical();
		TUniquePtr<IFileHandle> Handle(PlatformFile.OpenRead(*AbsolutePath));
		if (!Handle)
		{
			return false;
		}
		FBlake3 Hasher;
		TArray<uint8> Chunk;
		Chunk.SetNumUninitialized(1024 * 1024);
		for (int64 Remaining = Handle->Size(); Remaining > 0;)
		{
			const int64 Len = FMath::Min<int64>(Remaining, Chunk.Num());
			if (!Handle->Read(Chunk.GetData(), Len))
			{
				return false;
			}
			Hasher.Update(Chunk.GetData(), Len);
			Remaining -= Len;
		}
		OutHex = LexToString(Hasher.Finalize());
		return true;
	}

	/** Cache paths are compared and memoized in one spelling. */
	FString NormalizeCachePath(const FString& Path)
	{
		FString Normalized = FPaths::ConvertRelativePathToFull(Path);
		Normalized.ReplaceInline(TEXT("\\"), TEXT("/"));
		return Normalized;
	}
}

void UTurboTwinAssetMountSubsystem::FailMountForGood(int64 AssetId, const FString& CachePath, const FString& Why, bool bPermanent)
{
	const FString MountError = FString::Printf(
		TEXT("FTurboTwinPakLoader::MountSinglePak failed for %s — %s"), *CachePath, *Why);
	UE_LOG(LogTurboTwinAssetMount, Error, TEXT("RequestMount(%lld): %s"), AssetId, *MountError);
	ResolveInFlight(AssetId, false, MountError, bPermanent);
}

void UTurboTwinAssetMountSubsystem::HandleUnmountablePak(int64 AssetId, const FString& CachePath, const FString& MountJson)
{
	// A late HTTP completion can reach MountAfterDownload after Deinitialize drained
	// the request. Check before starting anything: the verdict would be discarded,
	// and on the hashing path that discard costs a whole-file read.
	if (!InFlight.Contains(AssetId))
	{
		return;
	}

	// Never delete a file this subsystem did not download. A local dev export
	// (tt.AssetMount.UseLocalExports) and the legacy launcher path both reach
	// MountAfterDownload with paths outside the download cache, and throwing away a
	// developer's own build or the launcher's store would be a real loss.
	const FString CacheRoot = NormalizeCachePath(FPaths::Combine(
		GetDefault<UTurboTwinSettings>()->GetDownloadCacheDirectory(), TEXT("PakCache")));
	const FString NormalizedPath = NormalizeCachePath(CachePath);

	if (!NormalizedPath.StartsWith(CacheRoot, ESearchCase::IgnoreCase))
	{
		FailMountForGood(AssetId, CachePath,
			TEXT("this pak was not downloaded by the asset module (local export or launcher path), so it is not ours to replace"));
		return;
	}

	// Already decided about this exact FILE — see AdjudicatedPaks.
	if (const ECachedPakIntegrity* Prior = AdjudicatedPaks.Find(NormalizedPath))
	{
		FailMountForGood(AssetId, CachePath, *Prior == ECachedPakIntegrity::Intact
			? TEXT("already verified this session: the bytes match their content hash and the pak still will not mount — re-export and republish the asset")
			: TEXT("a freshly downloaded copy of this same file already failed to mount this session — re-export and republish the asset"));
		return;
	}

	// A cause the bytes are innocent of, and detectable without reading one.
	// MountSinglePak refuses a bad mount payload before it opens the pak, and an
	// OnDemand upload that omits or empties AssetMetadata key="mount" is the common
	// way to land here — for which the repair is republishing the metadata, not
	// re-exporting the asset. Not memoized: re-deciding is a small JSON parse.
	if (!MountJson.IsEmpty() && !HasUsableMountPoint(MountJson))
	{
		FailMountForGood(AssetId, CachePath,
			TEXT("its mount metadata carries no usable mount_point, so the pak was refused before its bytes were read. ")
			TEXT("That is an upload problem, not a download one: republish the asset's AssetMetadata key=\"mount\" row"));
		return;
	}

	UE_LOG(LogTurboTwinAssetMount, Log,
		TEXT("RequestMount(%lld): mount failed — hashing the cached pak to tell a corrupt file from an unmountable one."),
		AssetId);

	VerifyCachedFile(AssetId, CachePath, [this, AssetId, CachePath](ECachedPakIntegrity Integrity)
	{
		FinishUnmountablePak(AssetId, CachePath, Integrity);
	});
}

void UTurboTwinAssetMountSubsystem::VerifyCachedFile(int64 AssetId, const FString& CachePath, TFunction<void(ECachedPakIntegrity)> OnVerdict)
{
	// The leaf name IS the expected BLAKE3 (ResolveCachePath builds it from
	// AssetFile.hash), so the comparison needs no Spacetime read — which matters, because
	// the rows can be gone by the time a mount fails.
	const FString ExpectedHash = FPaths::GetBaseFilename(CachePath);
	if (!IsBlake3Hex(ExpectedHash))
	{
		OnVerdict(ECachedPakIntegrity::Unverifiable);
		return;
	}

	// EAsyncExecution::ThreadPool, not the task graph: this blocks for a whole-file
	// read (seconds per few hundred MB, minutes on a GB pak) and the named background
	// threads are a small shared pool. Same choice, for the same reason, as the
	// base_build fingerprint compare in RequestMount.
	TWeakObjectPtr<UTurboTwinAssetMountSubsystem> Self(this);
	Async(EAsyncExecution::ThreadPool, [Self, AssetId, CachePath, ExpectedHash, OnVerdict = MoveTemp(OnVerdict)]()
	{
		FString ActualHash;
		const bool bHashed = HashFileBlake3(CachePath, ActualHash);
		// "Could not read it" is NOT "wrong bytes" — keep them apart, or a lock or
		// an I/O blip costs a byte-perfect pak its cache entry.
		UTurboTwinAssetMountSubsystem::ECachedPakIntegrity Integrity =
			UTurboTwinAssetMountSubsystem::ECachedPakIntegrity::Unreadable;
		if (bHashed)
		{
			Integrity = ActualHash.Equals(ExpectedHash, ESearchCase::IgnoreCase)
				? UTurboTwinAssetMountSubsystem::ECachedPakIntegrity::Intact
				: UTurboTwinAssetMountSubsystem::ECachedPakIntegrity::Corrupt;
		}

		AsyncTask(ENamedThreads::GameThread, [Self, AssetId, Integrity, OnVerdict]()
		{
			// The request may have been drained (Deinitialize) or resolved by another
			// path while the hash ran.
			if (const UTurboTwinAssetMountSubsystem* Subsystem = Self.Get(); Subsystem && Subsystem->InFlight.Contains(AssetId))
			{
				OnVerdict(Integrity);
			}
		});
	});
}

void UTurboTwinAssetMountSubsystem::FinishUnmountablePak(int64 AssetId, const FString& CachePath, ECachedPakIntegrity Integrity)
{
	if (Integrity == ECachedPakIntegrity::Unreadable)
	{
		// Transient by nature, so the file is left in place and NOTHING is memoized:
		// the next request gets a clean attempt once the lock or the fault clears.
		FailMountForGood(AssetId, CachePath,
			TEXT("the cached file could not be read to verify it (locked by another process, or an I/O error) — left in place untouched"),
			/*bPermanent=*/false);
		return;
	}

	const FString NormalizedPath = NormalizeCachePath(CachePath);

	if (Integrity == ECachedPakIntegrity::Intact)
	{
		// The bytes on disk are exactly what the store serves, so the transfer was
		// never the problem: a mount-point clash, or content cooked by a different
		// engine. A re-download would fetch identical bytes and fail identically.
		AdjudicatedPaks.Add(NormalizedPath, ECachedPakIntegrity::Intact);
		FailMountForGood(AssetId, CachePath,
			TEXT("the cached file MATCHES its content hash, so this is not a corrupt download: the pak itself is unmountable ")
			TEXT("(mount-point clash, or content cooked by a different engine). Re-export and republish the asset"));
		return;
	}

	// Corrupt or Unverifiable: the bytes cannot be trusted, so a fresh copy is worth
	// fetching. One verdict string, so the hard-fail below cannot contradict the log.
	const TCHAR* Verdict = (Integrity == ECachedPakIntegrity::Corrupt)
		? TEXT("does NOT match its content hash (corrupt on disk)")
		: TEXT("carries no hash to verify against");

	if (!IFileManager::Get().Delete(*CachePath, /*RequireExists=*/false, /*EvenReadOnly=*/true, /*Quiet=*/true))
	{
		FailMountForGood(AssetId, CachePath, FString::Printf(
			TEXT("the cached file %s, but it could not be deleted to force a re-download (still open?)"), Verdict),
			/*bPermanent=*/false);
		return;
	}

	// Recorded BEFORE the re-download, so the fresh copy — which lands at this same
	// content-addressed path — is refused rather than looping.
	AdjudicatedPaks.Add(NormalizedPath, Integrity);
	UE_LOG(LogTurboTwinAssetMount, Warning,
		TEXT("RequestMount(%lld): cached pak %s — deleted %s and re-downloading once."),
		AssetId, Verdict, *CachePath);

	// Ramp the download box from empty again rather than leaving the stale 1.0 the
	// cache hit just wrote.
	DownloadProgress.Add(AssetId, 0.f);
	// The InFlight entry (and its waiters) is still live — ResolveInFlight has not
	// run — so the re-resolve serves exactly the same callers.
	TryResolveAndDownload(AssetId, ResolveMaxAttempts);
}

void UTurboTwinAssetMountSubsystem::VerifyRenditionFile(int64 AssetId, const FString& CachePath)
{
	VerifyCachedFile(AssetId, CachePath, [this, AssetId, CachePath](ECachedPakIntegrity Integrity)
	{
		const FString NormalizedPath = NormalizeCachePath(CachePath);
		if (Integrity == ECachedPakIntegrity::Intact || Integrity == ECachedPakIntegrity::Unverifiable)
		{
			const FString Format = GetInFlightFormat(AssetId);
			if (TurboTwinPointCloud::IsFileFormat(Format))
			{
				StartPointCloudDecode(AssetId, CachePath);
				return;
			}
			RenditionFiles.Add(RenditionKey(AssetId, Format), FRenditionFile{ CachePath, GetCurrentVersionId(AssetId, Format) });
			ResolveInFlight(AssetId, true, FString());
		}
		else if (Integrity == ECachedPakIntegrity::Corrupt && !AdjudicatedPaks.Contains(NormalizedPath))
		{
			FinishUnmountablePak(AssetId, CachePath, Integrity); // deletes it and downloads once more
		}
		else
		{
			ResolveInFlight(AssetId, false, FString::Printf(
				TEXT("asset %lld: %s %s."), AssetId, *CachePath, Integrity == ECachedPakIntegrity::Corrupt
					? TEXT("still does not match its content hash after a fresh download, so the store's copy is wrong")
					: TEXT("could not be read to verify it (locked by another process, or an I/O error)")),
				/*bPermanent=*/Integrity == ECachedPakIntegrity::Corrupt);
		}
	});
}

void UTurboTwinAssetMountSubsystem::StartPointCloudDecode(int64 AssetId, const FString& CachePath)
{
	const FString Format = GetInFlightFormat(AssetId);
	const uint64 VersionId = GetCurrentVersionId(AssetId, Format);
	PointCloudVersionIds.Remove(AssetId);

	UE_LOG(LogTurboTwinAssetMount, Log, TEXT("RequestPointCloud(%lld): decoding %s (version %llu)."), AssetId, *CachePath, VersionId);

	FString Error;
	const double StartSeconds = FPlatformTime::Seconds();
	TWeakObjectPtr<UTurboTwinAssetMountSubsystem> Self(this);
	UObject* Cloud = TurboTwinPointCloud::LoadFile(CachePath, [Self, AssetId, CachePath, VersionId, StartSeconds](bool bSuccess)
	{
		UTurboTwinAssetMountSubsystem* Subsystem = Self.Get();
		if (!Subsystem)
		{
			return;
		}
		const TObjectPtr<UObject>* Decoded = Subsystem->PointClouds.Find(AssetId);
		if (!bSuccess || !Decoded || !TurboTwinPointCloud::HasPoints(*Decoded))
		{
			Subsystem->PointClouds.Remove(AssetId);
			Subsystem->ResolveInFlight(AssetId, false, FString::Printf(TEXT("asset %lld: the LiDAR plugin read no points from %s."), AssetId, *CachePath), /*bPermanent=*/true);
			return;
		}
		Subsystem->PointCloudVersionIds.Add(AssetId, VersionId);
		UE_LOG(LogTurboTwinAssetMount, Log, TEXT("RequestPointCloud(%lld): decoded in %.1f s."), AssetId, FPlatformTime::Seconds() - StartSeconds);
		Subsystem->ResolveInFlight(AssetId, true, FString());
	}, Error);

	if (!Cloud)
	{
		ResolveInFlight(AssetId, false, FString::Printf(TEXT("asset %lld: %s"), AssetId, *Error), /*bPermanent=*/true);
		return;
	}
	// Replaces an older version's cloud, whose twins tore down on the version event.
	PointClouds.Add(AssetId, Cloud);
}

void UTurboTwinAssetMountSubsystem::MountAfterDownload(int64 AssetId, const FString& CachePath, const FString& MountJson)
{
	// Any other rendition is verified and decoded or handed over, not mounted.
	if (const FInFlightRequest* Slot = InFlight.Find(AssetId); Slot && !Slot->Format.IsEmpty())
	{
		VerifyRenditionFile(AssetId, CachePath);
		return;
	}

	// ─── parse mount JSON + mount via FTurboTwinPakLoader ────────────────────
	// In the editor we deliberately do NOT register the per-pak UFS overlay root:
	// the editor's package loader can't read cooked uassets out of a pak overlay
	// (asserts / "package does not exist"), and a per-pak root would shadow the
	// broader /USDToNaniteImports/ mount that points at the on-disk extract below.
	// Packaged builds register it and read straight from the pak. Mirrors the
	// FTurboTwinEditorPakLoader bundled flow.
	// Empty MountJson = local-pak dev override (tt.AssetMount.UseLocalExports):
	// the sidecar-reading overload picks up the .mount file next to the pak.
	FString AbsoluteMount;
	const bool bMountOk = MountJson.IsEmpty()
		? FTurboTwinPakLoader::MountSinglePak(CachePath, &AbsoluteMount, /*bRegisterUFSRoot=*/!GIsEditor, FTurboTwinPakLoader::OnDemandPakOrder)
		: FTurboTwinPakLoader::MountSinglePak(CachePath, MountJson, &AbsoluteMount, /*bRegisterUFSRoot=*/!GIsEditor, FTurboTwinPakLoader::OnDemandPakOrder);
	if (!bMountOk)
	{
		// A cached pak that mounted fine on an earlier launch can be unreadable
		// now. The rename commits the file's LENGTH, so a tail still sitting in
		// the OS write-back cache when the machine loses power leaves a file of
		// exactly the right size whose last megabytes read back as zeros — and
		// the pak's footer and index live in that tail. The cache-hit paths
		// above treat existence as proof of content (the leaf is a content
		// address, the write is atomic), which is sound for a truncated
		// download and blind to rot-at-rest.
		//
		// Left unhandled, such a pak is permanent poison: every launch takes the
		// cache hit, fails the mount, and gives up, so the surface or twin never
		// appears again until someone deletes the file by hand. Observed on a
		// 250 MB terrain pak whose last 34 MB were zeroed after a power cut; it
		// had mounted and rendered normally three days earlier.
		//
		// MountSinglePak returns a bare bool, so this is also where a mount-point
		// clash, an engine-version mismatch and a bad cook land — and for all of
		// those the bytes are perfect and a re-download is pure waste. Hence the
		// hash: it is the one thing that separates "wrong bytes" from "right
		// bytes, different problem". HandleUnmountablePak owns that decision.
		HandleUnmountablePak(AssetId, CachePath, MountJson);
		return;
	}

	// Pre-scan gate: a pak whose packages are UNVERSIONED (cooked by an older
	// engine, before the engine_version metadata existed) is fatal here.
	// The editor quarantines such packages during its extract; a PACKAGED
	// build has no extract — it reads straight out of the mount, so the
	// AssetRegistry scan garbage-allocs and the async loader dies on a
	// BufferReader over-read assert (a crash seen in a packaged build
	// with such a pak). Probe the pak's own manifest header by bytes and refuse the
	// mount if it is unversioned; the twin keeps its proxy and every other
	// asset still loads. Correctly-exported paks carry versions and pass.
	// Re-export + republish is the fix for the asset itself.
	{
		FString UfsRoot = FTurboTwinPakLoader::DeriveUfsRoot(AbsoluteMount);
		while (UfsRoot.EndsWith(TEXT("/"))) { UfsRoot.LeftChopInline(1); }
		FString ManifestFilename;
		if (!UfsRoot.IsEmpty() && FPackageName::TryConvertLongPackageNameToFilename(
				UfsRoot / TEXT("CookedManifest"), ManifestFilename, FPackageName::GetAssetPackageExtension())
			&& IFileManager::Get().FileExists(*ManifestFilename))
		{
			FString Reason;
			if (!FTurboTwinPakLoader::IsReadablePackageFile(ManifestFilename, Reason))
			{
				const FString VersionError = FString::Printf(
					TEXT("pak content is unreadable by this build (%s) — refusing the mount; re-export and republish the asset on the current engine"),
					*Reason);
				UE_LOG(LogTurboTwinAssetMount, Error, TEXT("RequestMount(%lld): %s"), AssetId, *VersionError);
				FTurboTwinPakLoader::UnmountSinglePak(CachePath);
				ResolveInFlight(AssetId, false, VersionError, /*bPermanent=*/true);
				return;
			}
		}
	}

#if WITH_EDITOR
	// Editor-only: extract the cooked uassets to disk (Intermediate/) so the editor
	// can LoadPackage them. Packaged builds read straight from the mounted pak.
	// The extract runs on a background thread — a synchronous UnrealPak run here
	// froze the game thread for the whole extract (minutes for large paks, times
	// every pak a PIE session downloads) and starved HTTP ticking, timing out all
	// other in-flight downloads. The mount bookkeeping + in-flight resolve move
	// into the completion so consumers only LoadPackage once the files exist.
	if (GIsEditor)
	{
		FTurboTwinPakLoader::ExtractPakForEditorAsync(CachePath, AbsoluteMount,
			[WeakThis = TWeakObjectPtr<UTurboTwinAssetMountSubsystem>(this), AssetId, CachePath, AbsoluteMount](bool bExtractOk)
			{
				UTurboTwinAssetMountSubsystem* Self = WeakThis.Get();
				if (!Self)
				{
					return; // PIE/world torn down while the extract ran
				}
				if (!bExtractOk)
				{
					const FString ExtractError = FString::Printf(
						TEXT("editor extract failed for %s"), *CachePath);
					UE_LOG(LogTurboTwinAssetMount, Error, TEXT("RequestMount(%lld): %s"), AssetId, *ExtractError);
					Self->ResolveInFlight(AssetId, false, ExtractError, /*bPermanent=*/true);
					return;
				}
				// No RescanAssetRegistry() here: the extract completion already ran a
				// targeted scan of this pak's own root. The broad forced rescan of
				// /USDToNaniteImports/Models re-parsed the ENTIRE extract tree once per
				// mounted pak — quadratic, and 13-55s game-thread stalls per pak when
				// the tree holds engine-version-mismatched (unparseable) content.
				FTurboTwinPakLoader::LoadShaderLibraries();
				Self->Mounted.Add(AssetId, CachePath);
				Self->MountedRootPaths.Add(AssetId, FTurboTwinPakLoader::DeriveUfsRoot(AbsoluteMount));
				Self->MountedVersionIds.Add(AssetId, Self->GetCurrentVersionId(AssetId, TEXT("pak")));
				UE_LOG(LogTurboTwinAssetMount, Log, TEXT("RequestMount(%lld): mounted %s -> %s"), AssetId, *CachePath, *AbsoluteMount);
				Self->ResolveInFlight(AssetId, true, FString());
			});
		return;
	}
#endif

	// AssetRegistry rescan + shader libs: same pattern as UTurboTwinPakRuntime
	// (cheap when nothing changed, mandatory on the first acquire of a stem).
	FTurboTwinPakLoader::RescanAssetRegistry();
	FTurboTwinPakLoader::LoadShaderLibraries();
	WarnOnPakBaseMismatch(AssetId, MountJson);

	Mounted.Add(AssetId, CachePath);
	MountedRootPaths.Add(AssetId, FTurboTwinPakLoader::DeriveUfsRoot(AbsoluteMount));
	MountedVersionIds.Add(AssetId, GetCurrentVersionId(AssetId, TEXT("pak")));
	UE_LOG(LogTurboTwinAssetMount, Log, TEXT("RequestMount(%lld): mounted %s -> %s"), AssetId, *CachePath, *AbsoluteMount);
	ResolveInFlight(AssetId, true, FString());
}

bool UTurboTwinAssetMountSubsystem::IsMounted(int64 AssetId) const
{
	return Mounted.Contains(AssetId) || PointCloudVersionIds.Contains(AssetId) || TilesetAssetIds.Contains(AssetId);
}

bool UTurboTwinAssetMountSubsystem::GetMountedPakRootPath(int64 AssetId, FString& OutRootPath) const
{
	if (const FString* Root = MountedRootPaths.Find(AssetId))
	{
		OutRootPath = *Root;
		return !OutRootPath.IsEmpty();
	}
	return false;
}

void UTurboTwinAssetMountSubsystem::Unmount(int64 AssetId)
{
	FString PakPath;
	if (!Mounted.RemoveAndCopyValue(AssetId, PakPath))
	{
		UE_LOG(LogTurboTwinAssetMount, Verbose, TEXT("Unmount(%lld): not mounted by this subsystem, ignoring."), AssetId);
		return;
	}

	FTurboTwinPakLoader::UnmountSinglePak(PakPath);
	MountedRootPaths.Remove(AssetId);
	MountedVersionIds.Remove(AssetId);
	UE_LOG(LogTurboTwinAssetMount, Log, TEXT("Unmount(%lld): %s"), AssetId, *PakPath);
}

FString UTurboTwinAssetMountSubsystem::ResolveCachePath(int64 AssetId, const FString& Hash, const FString& Filename) const
{
	// Content-addressed by BLAKE3 hash (SAS-rotation-proof, and a new version can
	// never alias an old download). Extension taken from the source filename,
	// defaulting to pak.
	FString Ext = FPaths::GetExtension(Filename); // no leading dot
	if (Ext.IsEmpty())
	{
		Ext = TEXT("pak");
	}
	// No hash on the AssetFile row (pre-hash upload): fall back to the filename
	// leaf. That restores the old aliasing behaviour for those rows specifically,
	// which is the best available — but since the existence check no longer
	// verifies anything, say so loudly rather than silently serving stale bytes.
	if (Hash.IsEmpty())
	{
		UE_LOG(LogTurboTwinAssetMount, Warning,
			TEXT("asset %lld: AssetFile.hash is empty — falling back to a filename-keyed cache leaf. "
			     "A new version with this same filename will NOT be re-downloaded; re-upload it via `package-on-demand` to get a hash."),
			AssetId);
	}
	const FString Leaf = Hash.IsEmpty()
		? Filename
		: FString::Printf(TEXT("%s.%s"), *Hash, *Ext);

	// Cache root is GetDownloadCacheDirectory (shared by every app version), NOT under
	// {ProjectDir}/TurboTwin/Paks/OnDemand/. That folder is staged into packaged
	// builds and is exactly the tree `launcher package-on-demand` walks, so caching
	// downloads there shipped gigabytes of other people's paks in every build and
	// offered them back to the publisher without sidecars.
	const FString Base = FPaths::Combine(
		GetDefault<UTurboTwinSettings>()->GetDownloadCacheDirectory(),
		TEXT("PakCache"),
		FString::Printf(TEXT("%lld"), AssetId));

	FString Full = FPaths::ConvertRelativePathToFull(Base / Leaf);
	Full.ReplaceInline(TEXT("\\"), TEXT("/"));
	return Full;
}

void UTurboTwinAssetMountSubsystem::PruneCacheSiblings(int64 AssetId, const FString& KeepPath) const
{
	const FString Dir = FPaths::GetPath(KeepPath);
	const FString Keep = FPaths::GetCleanFilename(KeepPath);

	TArray<FString> Found;
	IFileManager::Get().FindFiles(Found, *(Dir / TEXT("*")), /*Files=*/true, /*Directories=*/false);

	for (const FString& Leaf : Found)
	{
		if (Leaf.Equals(Keep, ESearchCase::IgnoreCase))
		{
			continue;
		}
		const FString Victim = Dir / Leaf;
		if (IFileManager::Get().Delete(*Victim, /*RequireExists=*/false, /*EvenReadOnly=*/false, /*Quiet=*/true))
		{
			UE_LOG(LogTurboTwinAssetMount, Log,
				TEXT("RequestMount(%lld): evicted superseded cache entry %s."), AssetId, *Leaf);
		}
		else
		{
			// Expected when a previous version is still mounted by
			// FTurboTwinPakLoader from an earlier GameInstance in this process.
			UE_LOG(LogTurboTwinAssetMount, Verbose,
				TEXT("RequestMount(%lld): could not evict %s (still open?) — leaving it."), AssetId, *Leaf);
		}
	}
}

bool UTurboTwinAssetMountSubsystem::VerifyBlake3(const FString& AbsoluteFilePath, const FString& ExpectedHexHash) const
{
	// Defense-in-depth slot. UNUSED — nothing calls this.
	// The direct-download path verifies the byte count against AssetFile.size_bytes,
	// which catches a truncated transfer but NOT corruption that preserves length
	// (see the rot-at-rest case in MountAfterDownload). A real content check needs
	// no third-party code: the engine ships FBlake3 / FBlake3Hash in
	// "Hash/Blake3.h", already used by TurboTwinEditor's import subsystem and
	// PakFreshness. The open question is not how but when — hashing on every cache
	// hit re-reads every cached pak on every launch to learn what the mount failure
	// now reports for free, so the value left here is catching rot DEEPER in a pak
	// whose index still parses.
	if (ExpectedHexHash.IsEmpty())
	{
		UE_LOG(LogTurboTwinAssetMount, Verbose, TEXT("VerifyBlake3: empty expected hash for %s — skipping in-UE verify."), *AbsoluteFilePath);
	}
	return FPaths::FileExists(AbsoluteFilePath);
}

void UTurboTwinAssetMountSubsystem::ResolveInFlight(int64 AssetId, bool bSuccess, const FString& Error, bool bPermanent)
{
	FInFlightRequest Resolved;
	if (!InFlight.RemoveAndCopyValue(AssetId, Resolved))
	{
		return;
	}

	// Before the waiters run, so their re-resolve already skips this format. Against the
	// version this request tried, not the current one: a waiter that joined after a newer
	// version was published must not mark that version failed.
	if (!bSuccess && bPermanent)
	{
		FailedLoads.Add(RenditionKey(AssetId, Resolved.Format.IsEmpty() ? FString(PakFormat) : Resolved.Format), Resolved.VersionId);
	}

	for (FOnAssetMountReady& Waiter : Resolved.Waiters)
	{
		Waiter.ExecuteIfBound(bSuccess, Error);
	}
}

void UTurboTwinAssetMountSubsystem::NoteLoadFailed(int64 AssetId, const FString& Format)
{
	FailedLoads.Add(RenditionKey(AssetId, Format), GetCurrentVersionId(AssetId, Format));
}

bool UTurboTwinAssetMountSubsystem::HasLoadFailed(int64 AssetId, const FString& Format) const
{
	// Find, not FindRef: a miss must not match version 0 (an unpublished local export).
	const uint64* FailedVersion = FailedLoads.Find(RenditionKey(AssetId, Format));
	return FailedVersion && *FailedVersion == GetCurrentVersionId(AssetId, Format);
}
