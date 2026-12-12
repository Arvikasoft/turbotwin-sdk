// Copyright 2026 Arvikasoft.

#include "Import/TurboTwinAssetImportSubsystem.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Animation/AnimSequence.h"
#include "Async/Async.h"
#include "Containers/Ticker.h"
#include "Dom/JsonObject.h"
#include "Editor.h"
#include "Engine/Engine.h"
#include "Export/PakExportLauncher.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformFileManager.h"
#include "Hash/Blake3.h"
#include "Helpers/STDBHelperUtilities.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "InterchangeGenericAssetsPipeline.h"
#include "InterchangeGenericMaterialPipeline.h"
#include "InterchangeGenericMeshPipeline.h"
#include "InterchangeGenericTexturePipeline.h"
#include "InterchangeManager.h"
#include "Import/TurboTwinGlbImportPipeline.h"
#include "Import/TurboTwinImportRecord.h"
#include "Import/TurboTwinImportSettings.h"
#include "Import/NaniteTranslucencySplit.h"
#include "Import/PointCloudImport.h"
#include "Misc/EngineVersionComparison.h"
#include "Misc/FileHelper.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstance.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "ProjectSettings/TurboTwinSettings.h"
#include "STDBConnectionManager.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "TurboTwinConfigOverrides.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

// BuildExportManifest: unconditional, unlike the USD wrapper headers
// above — GLB imports produce plain UStaticMesh too, and CookedUsdManifest is the
// (USD-plugin-independent) sidecar DataAsset the cook/pak pipeline reads.
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Blueprint.h"
#include "GameFramework/Actor.h"
#include "Payload/TwinPayloadActor.h"
#include "CookedUsdManifest.h"

#if WITH_USD_EDITOR_SUPPORT
// USD kind write + factory-free ImportFromFile. All pxr-FREE wrapper headers (see
// TurboTwinEditor.Build.cs's bHasUSD block) — no pxr includes, no bUseRTTI, matching
// USDStageImporter's own zero-pxr-headers model.
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "UnrealUSDWrapper.h"
#include "USDStageImportContext.h"
#include "USDStageImporter.h"
#include "USDStageImporterModule.h"
#include "USDStageImportOptions.h"
#include "USDValueConversion.h"
#include "UsdWrappers/SdfLayer.h"
#include "UsdWrappers/UsdPrim.h"
#include "UsdWrappers/UsdStage.h"
#include "UsdWrappers/VtValue.h"
#endif // WITH_USD_EDITOR_SUPPORT

// Asset module generated bindings — see scripts/regenerate-bindings.sh `[asset]=...`.
#include "ModuleBindings/TTaSpacetimeDBClient.g.h"
#include "ModuleBindings/Tables/TTaMyAssetTable.g.h"
#include "ModuleBindings/Tables/TTaMyAssetRenditionTable.g.h"
#include "ModuleBindings/Tables/TTaMyAssetFileTable.g.h"
#include "ModuleBindings/Tables/TTaRenditionPreferenceTable.g.h"
#include "ModuleBindings/Tables/TTaMyAssetVersionTable.g.h"
#include "ModuleBindings/Tables/TTaAssetMetadataTable.g.h"
#include "ModuleBindings/Types/TTaAssetType.g.h"
#include "ModuleBindings/Types/TTaAssetRenditionType.g.h"
#include "ModuleBindings/Types/TTaAssetFileType.g.h"
#include "ModuleBindings/Types/TTaRenditionPreferenceType.g.h"

DEFINE_LOG_CATEGORY_STATIC(LogTurboTwinAssetImport, Log, All);

namespace
{
	/** Org-wide scope literal — kept alongside the project scope in ListAssets. */
	const TCHAR* const OrgWideScope = TEXT("turbotwin");

	/** Point cloud sources. The webclient stores both extensions under "laz"; a direct launcher
	    or MCP upload can still label a rendition "las". */
	bool IsPointCloudFormat(const FString& LowercaseFormat)
	{
		return LowercaseFormat == TEXT("laz") || LowercaseFormat == TEXT("las");
	}

	/** Formats the Assets tab offers: glb/fbx (Interchange), the usd family, and point clouds,
	    which stop at the download in a project without the LiDAR plugin (see FinishDownload). */
	bool IsImportableFormat(const FString& LowercaseFormat)
	{
		return IsPointCloudFormat(LowercaseFormat)
			|| LowercaseFormat == TEXT("glb")
			|| LowercaseFormat == TEXT("fbx")
			|| LowercaseFormat == TEXT("usd")
			|| LowercaseFormat == TEXT("usda")
			|| LowercaseFormat == TEXT("usdc")
			|| LowercaseFormat == TEXT("usdz");
	}

	/** Cache-leaf extensions a rendition format can produce. A rendition's format LABEL and
	    its file's container EXTENSION are different things: the "usd" rendition's primary
	    file is typically a .usdc (binary crate) or .usda/.usdz, and the cache leaf keeps the
	    real filename's extension. Matching the label verbatim ("*.usd") silently misses the
	    cached file, which reverts a downloaded+imported row straight back to "Download". */
	void CacheExtensionsForFormat(const FString& LowerFormat, TArray<FString>& OutExts)
	{
		OutExts.Reset();
		OutExts.Add(LowerFormat); // exact match first, so a real .usd wins over family siblings
		if (LowerFormat == TEXT("usd") || LowerFormat == TEXT("usda")
			|| LowerFormat == TEXT("usdc") || LowerFormat == TEXT("usdz"))
		{
			for (const TCHAR* Ext : { TEXT("usd"), TEXT("usda"), TEXT("usdc"), TEXT("usdz") })
			{
				OutExts.AddUnique(Ext);
			}
		}
		else if (IsPointCloudFormat(LowerFormat))
		{
			// The webclient files both extensions under "laz", so the leaf can be a real .las.
			OutExts.AddUnique(TEXT("laz"));
			OutExts.AddUnique(TEXT("las"));
		}
	}

	/** The asset-browse subscription can apply a beat after the connection goes ready, so a
	    DownloadRendition fired right after connect may race ahead of the rows. Retry the
	    resolve a bounded number of times (~10s total) before declaring the download failed.
	    Mirrors AssetMountSubsystem.cpp:50-51. */
	constexpr int32 ResolveMaxAttempts = 20;
	constexpr float ResolveRetrySeconds = 0.5f;

	/** A get_blob_download_url reply that hasn't landed by now never will: the generated
	    procedure callback does NOT fire when the WebSocket dies mid-call (observed
	    once — a 1006 drop right after the call left a 34-asset SyncAll stalled on
	    entry 6 in Downloading forever). Presigns normally resolve in well under a second. */
	constexpr float PresignReplyTimeoutSeconds = 30.0f;

	/** Composite key shared by PresignWaiters and ImportPipelines — see either member's doc
	    comment (header): keyed by asset+format, not asset alone, so two different formats for
	    the same asset never stomp each other's waiter/rooted pipeline. */
	FString MakeAssetFormatKey(uint64 AssetId, const FString& Format)
	{
		return FString::Printf(TEXT("%llu:%s"), AssetId, *Format);
	}

	/**
	 * Import-vs-pak-mount collision guard. The editor pak loader mounts a DOWNLOADED
	 * published pak of an asset by registering `/Game/TurboTwinImports/<slug>/` onto its
	 * Intermediate extract dir. Its mount-time guard (FTurboTwinPakLoader::
	 * LooseContentShadowsMount) skips the mount when loose Content already exists — but
	 * when the local import folder was deleted FIRST and re-imported AFTER, the mount is
	 * already up and every package save resolves into Intermediate: the import "succeeds"
	 * while Content/ stays empty, and the export commandlet (disk-scanning, mount-free)
	 * reports "no ImportRecord found". Reclaim the root here, at import time: local
	 * import wins on an authoring machine, same policy as the mount-time guard.
	 */
	void ReclaimImportDestinationFromPakMount(const FString& DestPath)
	{
		FString RootPath = DestPath;
		if (!RootPath.EndsWith(TEXT("/")))
		{
			RootPath += TEXT("/");
		}
		if (!FPackageName::MountPointExists(RootPath))
		{
			return; // no per-asset mount registered — saves already resolve into Content
		}
		FString MountedDir;
		if (!FPackageName::TryConvertLongPackageNameToFilename(RootPath, MountedDir))
		{
			return;
		}
		const FString ContentDir = FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir());
		if (FPaths::ConvertRelativePathToFull(MountedDir).StartsWith(ContentDir))
		{
			return; // mount already points into Content — nothing shadowed
		}
		FPackageName::UnRegisterMountPoint(RootPath, MountedDir);
		UE_LOG(LogTurboTwinAssetImport, Display,
			TEXT("Unregistered pak extract mount %s -> %s before import — the local import owns this path now."),
			*RootPath, *MountedDir);
	}

	/** Unwrap the asset module's get_blob_download_url {success,data:{url}} envelope. Shared
	    by the primary presign path (HandleBlobPresignResult) and the version-file sibling
	    path. Distinct name for the unity build (see SanitizeAssetSlugName's
	    comment below). */
	FString ParseBlobPresignUrlEnvelope(const FString& Result, FString& OutError)
	{
		FString Url;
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
					(*Data)->TryGetStringField(TEXT("url"), Url);
				}
			}
			else
			{
				JsonObj->TryGetStringField(TEXT("error"), OutError);
			}
		}
		return Url;
	}

	/** Sanitize a string so it's safe as a package/asset name. Copied from
	    USDToNaniteCommandlet.cpp:324 (not included — see that file's own doc comment); used
	    here for the AssetSlug component of ResolveDestinationPath. */
	// Named distinctly from USDToNaniteCommandlet.cpp's anonymous-namespace SanitizeName:
	// unity builds merge this module's .cpps into one TU, so same-name anon-ns symbols
	// collide (masked locally by UBT's adaptive non-unity for git-modified files).
	FString SanitizeAssetSlugName(const FString& In)
	{
		FString Out = In;
		const FString Invalid = FString(INVALID_OBJECTNAME_CHARACTERS) + FString(INVALID_LONGPACKAGE_CHARACTERS) + TEXT(" .");
		for (TCHAR& C : Out)
		{
			if (Invalid.Contains(FString(1, &C))) { C = TEXT('_'); }
		}
		return Out;
	}

	/** my_asset.Name for @p AssetId from the asset-browse subscription, or empty when the row
	    is not in the cache (yet). Shared by ResolveDestinationPath (slug) and WriteImportRecord
	    (the AssetName field). Prefixed for the unity-build reason SanitizeAssetSlugName documents. */
	FString FindImportAssetRowName(uint64 AssetId)
	{
		if (UTTaDbConnection* Conn = FSTDBHelperUtilities::GetAssetConnection())
		{
			if (Conn->Db && Conn->Db->MyAsset)
			{
				const FTTaAssetType Row = Conn->Db->MyAsset->AssetId->Find(AssetId);
				if (Row.AssetId == AssetId)
				{
					return Row.Name;
				}
			}
		}
		return FString();
	}

	/** Lowercase usd-family rendition formats — routed to StartUsdImport
	    (root kind write + stock collapse importer), not the Interchange path. */
	bool IsUsdFamilyFormat(const FString& LowercaseFormat)
	{
		return LowercaseFormat == TEXT("usd")
			|| LowercaseFormat == TEXT("usda")
			|| LowercaseFormat == TEXT("usdc")
			|| LowercaseFormat == TEXT("usdz");
	}

	/**
	 * Small, deterministic enum->string map for FEditorAssetEntry::Category. Deliberately NOT
	 * UEnum::GetValueAsString: that returns the fully-qualified "ETTaAssetCategoryType::Model3D"
	 * for an enum class, which would leak the C++ type name straight into the Assets tab UI.
	 */
	FString CategoryToString(ETTaAssetCategoryType Category)
	{
		switch (Category)
		{
		case ETTaAssetCategoryType::Model3D: return TEXT("Model3D");
		case ETTaAssetCategoryType::Icon:    return TEXT("Icon");
		case ETTaAssetCategoryType::Bim:     return TEXT("Bim");
		case ETTaAssetCategoryType::Pak:     return TEXT("Pak");
		default:                             return TEXT("Unknown");
		}
	}

	/**
	 * BuildExportManifest's headless fallback: ResolveDestinationPath's
	 * live-connection `my_asset` Name lookup requires an authenticated Spacetime session, which a
	 * `-run=TurboTwinPakExport` commandlet process never establishes — connect delegates are
	 * bound lazily inside UTurboTwinEditorAuthSubsystem::LoginAndConnect(), never at
	 * Initialize() (see that function's own comment: "PIE-only sessions never pay for this").
	 * Scans @p Root on disk for the "<SanitizedName>_<AssetId>" folder interactive-editor
	 * import already wrote, so the headless export commandlet resolves the SAME destination a
	 * live session would have. Named distinctly from every other anon-namespace helper in this
	 * module (USDToNaniteCommandlet.cpp / DatasmithToNaniteCommandlet.cpp / PakCookShared.cpp /
	 * TurboTwinPakExportCommandlet.cpp) — see SanitizeAssetSlugName's comment above for why that
	 * matters under a unity build.
	 *
	 * @return The matching "{Root}/{slug}" content path, or empty when @p AssetId was never
	 *         imported (nothing on disk to fall back to).
	 */
	FString FindImportedAssetFolderOnDisk(const FString& Root, uint64 AssetId)
	{
		FString RootDisk;
		if (!FPackageName::TryConvertLongPackageNameToFilename(Root, RootDisk))
		{
			return FString();
		}

		TArray<FString> SubDirs;
		IFileManager::Get().FindFiles(SubDirs, *(RootDisk / TEXT("*")), /*Files=*/false, /*Directories=*/true);

		const FString Suffix = FString::Printf(TEXT("_%llu"), AssetId);
		for (const FString& Dir : SubDirs)
		{
			if (Dir.EndsWith(Suffix))
			{
				return Root / Dir;
			}
		}
		return FString();
	}

	/** Newest .uasset/.umap mtime (UTC) under the content folder @p PackagePath, recursive;
	 *  FDateTime::MinValue() when the folder is not on disk. Feeds ContentChangedAtUtc. */
	FDateTime NewestImportContentChangeUtc(const FString& PackagePath)
	{
		FDateTime Newest = FDateTime::MinValue();
		FString DiskDir;
		if (FPackageName::TryConvertLongPackageNameToFilename(PackagePath, DiskDir))
		{
			IFileManager::Get().IterateDirectoryStatRecursively(*DiskDir,
				[&Newest](const TCHAR* Path, const FFileStatData& Stat)
				{
					if (!Stat.bIsDirectory && Stat.ModificationTime > Newest)
					{
						const FString Ext = FPaths::GetExtension(Path);
						if (Ext == TEXT("uasset") || Ext == TEXT("umap"))
						{
							Newest = Stat.ModificationTime;
						}
					}
					return true;
				});
		}
		return Newest;
	}
}

void UTurboTwinAssetImportSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	if (USTDBConnectionManager* ConnMgr = GEngine ? GEngine->GetEngineSubsystem<USTDBConnectionManager>() : nullptr)
	{
		ConnMgr->OnAssetModuleConnected.AddDynamic(this, &UTurboTwinAssetImportSubsystem::HandleAssetConnected);
		ConnMgr->OnAssetModuleDisconnected.AddDynamic(this, &UTurboTwinAssetImportSubsystem::HandleAssetDisconnected);
		bConnDelegatesBound = true;

		// In case the connection is already up (another consumer — e.g. the editor auth tab —
		// connected first), subscribe immediately rather than waiting for a connect event that
		// already fired. Same trigger pattern as AssetMountSubsystem.cpp:54-87.
		if (ConnMgr->IsAssetConnected())
		{
			SubscribeAssetTables();
		}
	}
}

void UTurboTwinAssetImportSubsystem::Deinitialize()
{
	if (bRowDelegatesBound)
	{
		if (UTTaDbConnection* Conn = FSTDBHelperUtilities::GetAssetConnection())
		{
			if (Conn->Db && Conn->Db->MyAsset)
			{
				Conn->Db->MyAsset->OnInsert.RemoveDynamic(this, &UTurboTwinAssetImportSubsystem::HandleMyAssetInsert);
				Conn->Db->MyAsset->OnUpdate.RemoveDynamic(this, &UTurboTwinAssetImportSubsystem::HandleMyAssetUpdate);
				Conn->Db->MyAsset->OnDelete.RemoveDynamic(this, &UTurboTwinAssetImportSubsystem::HandleMyAssetDelete);
			}
			if (Conn->Db && Conn->Db->MyAssetRendition)
			{
				Conn->Db->MyAssetRendition->OnInsert.RemoveDynamic(this, &UTurboTwinAssetImportSubsystem::HandleMyAssetRenditionInsert);
				Conn->Db->MyAssetRendition->OnUpdate.RemoveDynamic(this, &UTurboTwinAssetImportSubsystem::HandleMyAssetRenditionUpdate);
				Conn->Db->MyAssetRendition->OnDelete.RemoveDynamic(this, &UTurboTwinAssetImportSubsystem::HandleMyAssetRenditionDelete);
			}
			if (Conn->Db && Conn->Db->AssetMetadata)
			{
				Conn->Db->AssetMetadata->OnInsert.RemoveDynamic(this, &UTurboTwinAssetImportSubsystem::HandleAssetMetadataInsert);
				Conn->Db->AssetMetadata->OnUpdate.RemoveDynamic(this, &UTurboTwinAssetImportSubsystem::HandleAssetMetadataUpdate);
			}
		}
		bRowDelegatesBound = false;
	}

	if (bConnDelegatesBound)
	{
		if (USTDBConnectionManager* ConnMgr = GEngine ? GEngine->GetEngineSubsystem<USTDBConnectionManager>() : nullptr)
		{
			ConnMgr->OnAssetModuleConnected.RemoveDynamic(this, &UTurboTwinAssetImportSubsystem::HandleAssetConnected);
			ConnMgr->OnAssetModuleDisconnected.RemoveDynamic(this, &UTurboTwinAssetImportSubsystem::HandleAssetDisconnected);
		}
		bConnDelegatesBound = false;
	}

	// Drain any in-flight HTTP downloads so dangling completion lambdas don't fire after
	// this subsystem tears down. Move the map out first: CancelRequest's completion
	// delegate calls FinishDownload -> InFlight.Remove, which must find an empty map
	// rather than mutate the one being iterated (same defensive pattern as
	// AssetMountSubsystem::Deinitialize, cpp:555-594).
	TMap<FString, FInFlightDownload> DrainedDownloads = MoveTemp(InFlight);
	for (TPair<FString, FInFlightDownload>& Pair : DrainedDownloads)
	{
		if (Pair.Value.HttpRequest.IsValid())
		{
			Pair.Value.HttpRequest->CancelRequest();
		}
	}
	DownloadProgress.Empty();
	DownloadStates.Empty();
	// Drop any presign waiters still holding for a get_blob_download_url reply; their weak
	// Owner already makes a late reply a no-op, this just frees them.
	PresignWaiters.Empty();
	SyncQueue.Empty();
	SyncCurrentAssetId = 0;
	bSyncActive = false;

	// Deliberately NOT ImportPipelines.Empty() here (contrast with the maps cleared above): an
	// in-flight GLB import's OnAssetsImportDoneNative lambda already guards on a
	// TWeakObjectPtr<this>, so a reply landing post-teardown safely no-ops without touching
	// this subsystem — but UInterchangeManager's async task may still be duplicating our rooted
	// pipeline (GeneratePipelineInstance) at the moment Deinitialize runs, and Interchange
	// itself isn't tied to this subsystem's lifetime (it's an engine-wide singleton, unaffected
	// by an EditorSubsystem tearing down). Clearing the map here would free the pipeline while
	// that duplication could still be reading it. Any entries left behind die naturally with
	// this UObject once GC actually collects it (normally only at editor process exit, since
	// Deinitialize itself only runs then) — an acceptable, bounded cost against a UAF.

	bTablesApplied = false;

	if (DataChangedTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(DataChangedTickerHandle);
		DataChangedTickerHandle.Reset();
	}
	bDataChangedPending = false;

	Super::Deinitialize();
}

void UTurboTwinAssetImportSubsystem::MarkDataChanged()
{
	bDataChangedPending = true;
	if (!DataChangedTickerHandle.IsValid())
	{
		// Core ticker, NOT a world timer: must fire in the editor without PIE.
		DataChangedTickerHandle = FTSTicker::GetCoreTicker().AddTicker(
			FTickerDelegate::CreateUObject(this, &UTurboTwinAssetImportSubsystem::FlushDataChanged), 0.0f);
	}
}

bool UTurboTwinAssetImportSubsystem::FlushDataChanged(float /*DeltaTime*/)
{
	DataChangedTickerHandle.Reset();
	if (bDataChangedPending)
	{
		bDataChangedPending = false;
		OnDataChangedNative.Broadcast();
	}
	return false; // one-shot
}

void UTurboTwinAssetImportSubsystem::HandleAssetConnected(UTTaDbConnection* /*Connection*/, FSpacetimeDBIdentity /*Identity*/)
{
	SubscribeAssetTables();
}

void UTurboTwinAssetImportSubsystem::HandleAssetDisconnected(const FString& /*Error*/)
{
	// The row cache dies with the connection — anything gating on IsDataReady must see false
	// until the fresh subscription's OnApplied re-fires (mirrors bAssetTablesApplied's contract
	// in AssetMountSubsystem.cpp:82-87).
	bTablesApplied = false;
	// Each ConnectAssetModule() builds a brand-new UTTaDbConnection with new table objects,
	// so the row delegates bound to the old connection die with it — clear the guard or
	// BindRowDelegates() never rebinds to the replacement and live row updates silently stop
	// after the first reconnect (token refresh is a routine one).
	bRowDelegatesBound = false;
	MarkDataChanged();
}

void UTurboTwinAssetImportSubsystem::SubscribeAssetTables()
{
	// A new subscription hasn't delivered its snapshot yet — clear before subscribing, not
	// after; HandleTablesApplied is what flips this back on.
	bTablesApplied = false;

	UTTaDbConnection* Conn = FSTDBHelperUtilities::GetAssetConnection();
	if (!Conn)
	{
		return;
	}

	if (UTTaSubscriptionBuilder* Builder = Conn->SubscriptionBuilder())
	{
		FTTaOnSubscriptionApplied Applied;
		Applied.BindDynamic(this, &UTurboTwinAssetImportSubsystem::HandleTablesApplied);
		Builder->OnApplied(Applied);
		Builder->Subscribe({
			TEXT("SELECT * FROM my_asset"),
			TEXT("SELECT * FROM my_asset_rendition"),
			TEXT("SELECT * FROM my_asset_file"),
			TEXT("SELECT * FROM asset_metadata"),
		});
		UE_LOG(LogTurboTwinAssetImport, Log,
			TEXT("Subscribed to my_asset / my_asset_rendition / my_asset_file / asset_metadata."));
	}

	// Deploy-skew isolation (same rule as AssetMountSubsystem.cpp:121-137 / the webclient's
	// optionalSubscriptions): rendition_preference is subscribed on its OWN builder so an org
	// module that hasn't been republished with it yet only loses the dropdown-priority row
	// (GetDropdownFormats falls back to the my_asset_rendition scan) instead of failing the
	// whole subscription batch.
	if (UTTaSubscriptionBuilder* PreferenceBuilder = Conn->SubscriptionBuilder())
	{
		PreferenceBuilder->Subscribe({
			TEXT("SELECT * FROM rendition_preference"),
		});
		UE_LOG(LogTurboTwinAssetImport, Log,
			TEXT("Subscribed to rendition_preference (isolated; optional on lagging modules)."));
	}

	// Same deploy-skew isolation: version numbers feed only the Assets tab's Ver
	// column, so a module lagging behind the my_asset_version view loses the
	// column (PakVersion stays -1), not the whole asset browse.
	if (UTTaSubscriptionBuilder* VersionBuilder = Conn->SubscriptionBuilder())
	{
		VersionBuilder->Subscribe({
			TEXT("SELECT * FROM my_asset_version"),
		});
		UE_LOG(LogTurboTwinAssetImport, Log,
			TEXT("Subscribed to my_asset_version (isolated; optional on lagging modules)."));
	}
}

void UTurboTwinAssetImportSubsystem::HandleTablesApplied(FTTaSubscriptionEventContext /*Context*/)
{
	bTablesApplied = true;
	BindRowDelegates();
	MarkDataChanged();
	UE_LOG(LogTurboTwinAssetImport, Log, TEXT("Asset-browse table subscription applied."));
}

void UTurboTwinAssetImportSubsystem::BindRowDelegates()
{
	if (bRowDelegatesBound)
	{
		return;
	}

	UTTaDbConnection* Conn = FSTDBHelperUtilities::GetAssetConnection();
	if (!Conn || !Conn->Db || !Conn->Db->MyAsset || !Conn->Db->MyAssetRendition)
	{
		return;
	}

	Conn->Db->MyAsset->OnInsert.AddDynamic(this, &UTurboTwinAssetImportSubsystem::HandleMyAssetInsert);
	Conn->Db->MyAsset->OnUpdate.AddDynamic(this, &UTurboTwinAssetImportSubsystem::HandleMyAssetUpdate);
	Conn->Db->MyAsset->OnDelete.AddDynamic(this, &UTurboTwinAssetImportSubsystem::HandleMyAssetDelete);
	Conn->Db->MyAssetRendition->OnInsert.AddDynamic(this, &UTurboTwinAssetImportSubsystem::HandleMyAssetRenditionInsert);
	Conn->Db->MyAssetRendition->OnUpdate.AddDynamic(this, &UTurboTwinAssetImportSubsystem::HandleMyAssetRenditionUpdate);
	Conn->Db->MyAssetRendition->OnDelete.AddDynamic(this, &UTurboTwinAssetImportSubsystem::HandleMyAssetRenditionDelete);

	// Version rows ride an ISOLATED subscription (see SubscribeAssetTables), so
	// they can apply in a separate batch after the rendition update that already
	// broadcast — without this, the Ver column would show the new version only
	// on the NEXT unrelated refresh. Null-guarded: a lagging module has no view.
	if (Conn->Db->MyAssetVersion)
	{
		Conn->Db->MyAssetVersion->OnInsert.AddDynamic(this, &UTurboTwinAssetImportSubsystem::HandleMyAssetVersionInsert);
		Conn->Db->MyAssetVersion->OnUpdate.AddDynamic(this, &UTurboTwinAssetImportSubsystem::HandleMyAssetVersionUpdate);
	}
	if (Conn->Db->AssetMetadata)
	{
		Conn->Db->AssetMetadata->OnInsert.AddDynamic(this, &UTurboTwinAssetImportSubsystem::HandleAssetMetadataInsert);
		Conn->Db->AssetMetadata->OnUpdate.AddDynamic(this, &UTurboTwinAssetImportSubsystem::HandleAssetMetadataUpdate);
	}

	bRowDelegatesBound = true;
}

void UTurboTwinAssetImportSubsystem::HandleAssetMetadataInsert(const FTTaEventContext& /*Context*/, const FTTaAssetMetadataType& NewRow)
{
	// Only `mount` feeds the list; a publish writes hierarchy/bounds rows too.
	if (NewRow.Key.Equals(TEXT("mount"), ESearchCase::IgnoreCase))
	{
		MarkDataChanged();
	}
}

void UTurboTwinAssetImportSubsystem::HandleAssetMetadataUpdate(const FTTaEventContext& /*Context*/, const FTTaAssetMetadataType& /*OldRow*/, const FTTaAssetMetadataType& NewRow)
{
	if (NewRow.Key.Equals(TEXT("mount"), ESearchCase::IgnoreCase))
	{
		MarkDataChanged();
	}
}

bool UTurboTwinAssetImportSubsystem::RecordLivePakSource(uint64 VersionId, uint64 FileId, const FString& SourceHash, FString& OutError) const
{
	UTTaDbConnection* Conn = FSTDBHelperUtilities::GetAssetConnection();
	if (!Conn || !Conn->Db || !Conn->Db->AssetMetadata || !Conn->Db->AssetMetadata->FileId || !Conn->Reducers)
	{
		OutError = TEXT("not connected to the asset module");
		return false;
	}
	if (VersionId == 0 || FileId == 0 || SourceHash.IsEmpty())
	{
		OutError = TEXT("no live pak file or no source hash");
		return false;
	}
	for (const FTTaAssetMetadataType& Meta : Conn->Db->AssetMetadata->FileId->Filter(FileId))
	{
		if (!Meta.Key.Equals(TEXT("mount"), ESearchCase::IgnoreCase))
		{
			continue;
		}
		// Merge, never replace: the row also carries mount_point, engine_version and
		// base_build, which the runtime mount needs.
		TSharedPtr<FJsonObject> Obj;
		if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Meta.Value), Obj) || !Obj.IsValid())
		{
			OutError = TEXT("the pak's mount metadata is not a JSON object");
			return false;
		}
		Obj->SetStringField(TEXT("source_hash"), SourceHash.ToLower());
		FString Merged;
		FJsonSerializer::Serialize(Obj.ToSharedRef(), TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Merged));
		// A refusal (no write rights on the scope) comes back as a reducer error in the log.
		Conn->Reducers->RegisterAssetMetadata(VersionId, FileId, Meta.Key, Merged, Meta.Category);
		return true;
	}
	OutError = TEXT("the live pak has no mount metadata row");
	return false;
}

void UTurboTwinAssetImportSubsystem::HandleMyAssetVersionInsert(const FTTaEventContext& /*Context*/, const FTTaAssetVersionType& /*NewRow*/)
{
	MarkDataChanged();
}

void UTurboTwinAssetImportSubsystem::HandleMyAssetVersionUpdate(const FTTaEventContext& /*Context*/, const FTTaAssetVersionType& /*OldRow*/, const FTTaAssetVersionType& /*NewRow*/)
{
	MarkDataChanged();
}

void UTurboTwinAssetImportSubsystem::HandleMyAssetInsert(const FTTaEventContext& /*Context*/, const FTTaAssetType& /*NewRow*/)
{
	MarkDataChanged();
}

void UTurboTwinAssetImportSubsystem::HandleMyAssetUpdate(const FTTaEventContext& /*Context*/, const FTTaAssetType& /*OldRow*/, const FTTaAssetType& /*NewRow*/)
{
	MarkDataChanged();
}

void UTurboTwinAssetImportSubsystem::HandleMyAssetDelete(const FTTaEventContext& /*Context*/, const FTTaAssetType& /*DeletedRow*/)
{
	MarkDataChanged();
}

void UTurboTwinAssetImportSubsystem::HandleMyAssetRenditionInsert(const FTTaEventContext& /*Context*/, const FTTaAssetRenditionType& /*NewRow*/)
{
	MarkDataChanged();
}

void UTurboTwinAssetImportSubsystem::HandleMyAssetRenditionUpdate(const FTTaEventContext& /*Context*/, const FTTaAssetRenditionType& /*OldRow*/, const FTTaAssetRenditionType& /*NewRow*/)
{
	MarkDataChanged();
}

void UTurboTwinAssetImportSubsystem::HandleMyAssetRenditionDelete(const FTTaEventContext& /*Context*/, const FTTaAssetRenditionType& /*DeletedRow*/)
{
	MarkDataChanged();
}

TArray<FString> UTurboTwinAssetImportSubsystem::GetDropdownFormats(TArray<bool>& OutImportable) const
{
	TArray<FString> Formats;
	OutImportable.Reset();

	UTTaDbConnection* Conn = FSTDBHelperUtilities::GetAssetConnection();
	if (!Conn || !Conn->Db)
	{
		return Formats;
	}

	// Distinct lowercased formats this project's assets actually have, in my_asset_rendition
	// row order. This is the ground truth for what the dropdown can offer — rendition_preference
	// only decides the ORDER of the ones present (and may name formats no asset here carries).
	TArray<FString> Observed;
	if (Conn->Db->MyAssetRendition)
	{
		for (const FTTaAssetRenditionType& Rendition : Conn->Db->MyAssetRendition->Iter())
		{
			Observed.AddUnique(Rendition.Format.ToLower());
		}
		// Row order is arbitrary, and the first offered format becomes the default selection and
		// "all" mode's pick among formats no preference row names. A point cloud is a heavy
		// download, so offering it must not move existing projects onto it. A preference row that
		// names it still places it wherever it says.
		Observed.StableSort([](const FString& A, const FString& B)
		{
			return !IsPointCloudFormat(A) && IsPointCloudFormat(B);
		});
	}

	if (Conn->Db->RenditionPreference)
	{
		// Real public table (not a my_* view), so the unique-index Find works in C++. Find
		// returns a default-constructed row on a miss — detect via the echoed key (idiom:
		// AssetMountSubsystem.cpp:514-544).
		const FTTaRenditionPreferenceType Row = Conn->Db->RenditionPreference->ClientType->Find(TEXT("unreal"));
		if (Row.ClientType == TEXT("unreal") && Row.Formats.Num() > 0)
		{
			// Preference order first, but ONLY for formats present here, then whatever else is
			// present that the preference row doesn't name. Taking the preference list verbatim
			// used to drop a format the project really has (e.g. glb under a usd/pak preference):
			// this row arrives on its own un-applied subscription, so it lands AFTER the widget
			// built its dropdown, and the next OnDataChangedNative — the one a Download click
			// fires — silently rebuilt the list without the selected format, reset the selection,
			// and blanked every state cell mid-download.
			for (const FString& RawFormat : Row.Formats)
			{
				const FString Lower = RawFormat.ToLower();
				if (Observed.Contains(Lower))
				{
					Formats.Add(Lower);
				}
			}
			for (const FString& Lower : Observed)
			{
				if (!Formats.Contains(Lower))
				{
					Formats.Add(Lower);
				}
			}
			// Nothing subscribed yet (Observed empty): show the preference list as-is rather
			// than an empty dropdown — the rows arrive a moment later and this re-runs.
			if (Formats.Num() == 0)
			{
				for (const FString& RawFormat : Row.Formats)
				{
					Formats.Add(RawFormat.ToLower());
				}
			}

			OutImportable.Reserve(Formats.Num());
			for (const FString& Lower : Formats)
			{
				OutImportable.Add(IsImportableFormat(Lower));
			}
			return Formats;
		}
	}

	// Fallback: the rendition_preference row is absent — either the org module
	// hasn't been republished with the table yet, or nobody has configured it. Use the
	// distinct lowercased formats actually observed in my_asset_rendition, filtered to the
	// glb/fbx/usd family (everything in that family is importable, so OutImportable is all-true here).
	for (const FString& Lower : Observed)
	{
		if (IsImportableFormat(Lower))
		{
			Formats.Add(Lower);
			OutImportable.Add(true);
		}
	}

	return Formats;
}

TArray<FEditorAssetEntry> UTurboTwinAssetImportSubsystem::ListAssets(const FString& SelectedFormat, const TArray<FString>& AllowedFormats) const
{
	TArray<FEditorAssetEntry> Result;

	UTTaDbConnection* Conn = FSTDBHelperUtilities::GetAssetConnection();
	if (!Conn || !Conn->Db || !Conn->Db->MyAsset)
	{
		return Result;
	}

	const FString ProjectName = TurboTwinConfig::GetProjectName();
	const FString LowerSelectedFormat = SelectedFormat.ToLower();
	const FString ConnectedModule = FSpacetimeConnectionParams::GetAssetModuleName();

	// Empty format = "all": no narrowing, and each row resolves its state against its OWN
	// best format instead. Preference order is the dropdown order (rendition_preference for
	// this client, else the observed importable formats), so "best" means the same thing the
	// dropdown already means.
	TArray<bool> PreferredImportable;
	const TArray<FString> PreferredOrder =
		LowerSelectedFormat.IsEmpty() ? GetDropdownFormats(PreferredImportable) : TArray<FString>();

	// AssetId -> distinct lowercased formats, gathered once so each asset row below is an
	// O(1) lookup rather than an O(n) re-scan of my_asset_rendition per asset. The same pass
	// records every rendition's current_version_id, keyed by asset AND format, for the
	// Downloaded test below: in "all" mode each row resolves against its own format, so one
	// entry per asset is not enough.
	TMap<uint64, TArray<FString>> FormatsByAsset;
	TMap<uint64, TMap<FString, uint64>> VersionByAssetFormat;
	TMap<uint64, uint64> PakVersionIdByAsset;
	TMap<uint64, uint64> PakRenditionIdByAsset;
	if (Conn->Db->MyAssetRendition)
	{
		for (const FTTaAssetRenditionType& Rendition : Conn->Db->MyAssetRendition->Iter())
		{
			FormatsByAsset.FindOrAdd(Rendition.AssetId).AddUnique(Rendition.Format.ToLower());
			if (Rendition.CurrentVersionId.bHasValue)
			{
				VersionByAssetFormat.FindOrAdd(Rendition.AssetId).Add(Rendition.Format.ToLower(), Rendition.CurrentVersionId.Value);
			}
			// The Ver column tracks the PAK rendition regardless of the selected
			// format: paks are what publish cuts versions of.
			if (Rendition.CurrentVersionId.bHasValue && Rendition.Format.Equals(TEXT("pak"), ESearchCase::IgnoreCase))
			{
				PakVersionIdByAsset.Add(Rendition.AssetId, Rendition.CurrentVersionId.Value);
				PakRenditionIdByAsset.Add(Rendition.AssetId, Rendition.RenditionId);
			}
		}
	}

	// version_id -> display version number and publish time, for the pak Ver column and
	// the freshness check. Null view = lagging module without my_asset_version; the column
	// just stays empty.
	struct FPakVersionInfo { int32 Version = -1; FDateTime PublishedAtUtc; };
	TMap<uint64, FPakVersionInfo> PakVersionById;
	// rendition_id -> highest Published version number, so a current version pinned
	// behind a newer publish shows in the Ver column. Drafts don't count: nothing to
	// switch to yet.
	TMap<uint64, int32> LatestPublishedByRendition;
	if (Conn->Db->MyAssetVersion && PakVersionIdByAsset.Num() > 0)
	{
		for (const FTTaAssetVersionType& Version : Conn->Db->MyAssetVersion->Iter())
		{
			const FSpacetimeDBTimestamp& PublishedAt = Version.PublishedAt.bHasValue ? Version.PublishedAt.Value : Version.CreatedAt;
			PakVersionById.Add(Version.VersionId, { static_cast<int32>(Version.Version), PublishedAt.ToFDateTime() });
			if (Version.Status == ETTaVersionStatusType::Published)
			{
				int32& Latest = LatestPublishedByRendition.FindOrAdd(Version.RenditionId, -1);
				Latest = FMath::Max(Latest, static_cast<int32>(Version.Version));
			}
		}
	}

	// version_id -> primary-else-first file, one pass over my_asset_file (Iter()-only view).
	// Selection mirrors ResolveDownload: an explicit is_primary row wins, otherwise the first
	// row seen; chunked rows are unusable from the editor (legacy, pre-whole-file uploads).
	struct FVersionFileInfo { FString Hash; FString Filename; bool bPrimary = false; bool bChunked = false; uint64 FileId = 0; };
	TMap<uint64, FVersionFileInfo> FileByVersion;
	if (Conn->Db->MyAssetFile && VersionByAssetFormat.Num() > 0)
	{
		for (const FTTaAssetFileType& File : Conn->Db->MyAssetFile->Iter())
		{
			const FVersionFileInfo* Existing = FileByVersion.Find(File.VersionId);
			if (!Existing || (File.IsPrimary && !Existing->bPrimary))
			{
				FileByVersion.Add(File.VersionId, { File.Hash, File.Filename, File.IsPrimary, File.ChunkCount > 0, File.FileId });
			}
		}
	}

	// `source_hash` from a pak file's `mount` metadata row (the launcher writes it from the
	// export's `.asset.json`); empty when the row or the field is absent.
	auto ReadPakSourceHash = [Conn](uint64 FileId) -> FString
	{
		if (!Conn->Db->AssetMetadata || !Conn->Db->AssetMetadata->FileId)
		{
			return FString();
		}
		for (const FTTaAssetMetadataType& Meta : Conn->Db->AssetMetadata->FileId->Filter(FileId))
		{
			if (!Meta.Key.Equals(TEXT("mount"), ESearchCase::IgnoreCase))
			{
				continue;
			}
			TSharedPtr<FJsonObject> Obj;
			FString SourceHash;
			if (FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Meta.Value), Obj) && Obj.IsValid())
			{
				Obj->TryGetStringField(TEXT("source_hash"), SourceHash);
			}
			return SourceHash;
		}
		return FString();
	};

	// The row loop's "Downloaded" test — the runtime downloaders' cache check
	// (AssetMountSubsystem::DownloadPakDirect)
	// over the two maps above: resolve the CURRENT version's expected {hash}.{ext} leaf and
	// FileExists exactly that path. Never a directory scan, so a stale sibling version's
	// leaf can't read as "Downloaded". Batched twin of FindCurrentCachedFile
	// (GetDownloadState's single-asset variant) — keep the two in sync.
	auto CurrentVersionCached =
		[this, &VersionByAssetFormat, &FileByVersion](uint64 AssetId, const FString& RowFormat, FString& OutPath) -> bool
	{
		const TMap<FString, uint64>* ByFormat = VersionByAssetFormat.Find(AssetId);
		const uint64* VersionId = ByFormat ? ByFormat->Find(RowFormat) : nullptr;
		const FVersionFileInfo* File = VersionId ? FileByVersion.Find(*VersionId) : nullptr;
		if (!File || File->bChunked)
		{
			return false;
		}
		const FString Expected = ResolveCachePath(AssetId, RowFormat, File->Hash, File->Filename, /*bQuietHashFallback=*/true);
		if (!FPaths::FileExists(Expected))
		{
			return false;
		}
		OutPath = Expected;
		return true;
	};

	for (const FTTaAssetType& Row : Conn->Db->MyAsset->Iter())
	{
		// Scope filter (presentation-only — the server already enforces grants
		// via my_*): project-scoped rows plus the org-wide scope; everything when no
		// project is configured.
		if (!ProjectName.IsEmpty() && Row.Scope != ProjectName && Row.Scope != OrgWideScope)
		{
			continue;
		}

		// Level paks (Pak, tag "level") are listed by the Levels section instead; they are
		// not importable here and would only show as a dash.
		if (Row.Category == ETTaAssetCategoryType::Pak)
		{
			TArray<FString> TagParts;
			Row.Tags.ParseIntoArray(TagParts, TEXT(","), /*InCullEmpty=*/true);
			if (TagParts.ContainsByPredicate([](const FString& Tag) { return Tag.TrimStartAndEnd().Equals(TEXT("level"), ESearchCase::IgnoreCase); }))
			{
				continue;
			}
		}
		FEditorAssetEntry Entry;
		Entry.AssetId = Row.AssetId;
		Entry.Name = Row.Name;
		Entry.Scope = Row.Scope;
		Entry.Category = CategoryToString(Row.Category);
		if (const TArray<FString>* Formats = FormatsByAsset.Find(Row.AssetId))
		{
			Entry.Formats = *Formats;
		}
		if (const uint64* PakVersionId = PakVersionIdByAsset.Find(Row.AssetId))
		{
			if (const FPakVersionInfo* PakVersionInfo = PakVersionById.Find(*PakVersionId))
			{
				Entry.PakVersion = PakVersionInfo->Version;
				Entry.PublishedAtUtc = PakVersionInfo->PublishedAtUtc;
			}
			if (const uint64* PakRenditionId = PakRenditionIdByAsset.Find(Row.AssetId))
			{
				if (const int32* Latest = LatestPublishedByRendition.Find(*PakRenditionId))
				{
					Entry.LatestPakVersion = *Latest;
				}
			}
			if (const FVersionFileInfo* PakFile = FileByVersion.Find(*PakVersionId))
			{
				Entry.LivePakHash = PakFile->Hash;
				Entry.LivePakSourceHash = ReadPakSourceHash(PakFile->FileId);
				Entry.LivePakVersionId = *PakVersionId;
				Entry.LivePakFileId = PakFile->FileId;
			}
			// Outdated = the source the live pak was cooked from is no rendition's current file
			// any more. Any non-pak format counts, so the check needs no idea which format the
			// pak came from, and works on rows nobody imported on this machine.
			if (!Entry.LivePakSourceHash.IsEmpty())
			{
				bool bSourceIsCurrent = false;
				if (const TMap<FString, uint64>* ByFormat = VersionByAssetFormat.Find(Row.AssetId))
				{
					for (const TPair<FString, uint64>& FormatVersion : *ByFormat)
					{
						const FVersionFileInfo* SourceFile = FormatVersion.Key == TEXT("pak") ? nullptr : FileByVersion.Find(FormatVersion.Value);
						if (SourceFile && SourceFile->Hash.Equals(Entry.LivePakSourceHash, ESearchCase::IgnoreCase))
						{
							bSourceIsCurrent = true;
							break;
						}
					}
				}
				Entry.bLivePakSourceOutdated = !bSourceIsCurrent;
			}
		}

		// The format this row is ABOUT. With a dropdown selection that is simply the
		// selection; in "all" mode it is the row's own most-preferred IMPORTABLE format, so
		// the state cell and the row actions still have one unambiguous target. An asset
		// carrying only non-importable renditions (pak, 3dtiles) resolves to none and reads
		// as NotAvailable, the same answer picking that format in the dropdown would give.
		// A format that was actually imported (its ImportRecord exists) beats preference: an
		// fbx import must not read as a missing glb just because glb ranks higher.
		FString RowFormat = LowerSelectedFormat;
		if (RowFormat.IsEmpty())
		{
			for (int32 Index = 0; Index < PreferredOrder.Num(); ++Index)
			{
				if (!PreferredImportable.IsValidIndex(Index) || !PreferredImportable[Index]
					|| !Entry.Formats.Contains(PreferredOrder[Index])
					|| (AllowedFormats.Num() > 0 && !AllowedFormats.Contains(PreferredOrder[Index])))
				{
					continue;
				}
				if (RowFormat.IsEmpty())
				{
					RowFormat = PreferredOrder[Index];
				}
				FString UnusedHash;
				if (FindImportRecord(Entry.AssetId, PreferredOrder[Index], UnusedHash))
				{
					RowFormat = PreferredOrder[Index];
					break;
				}
			}
		}

		const bool bHasSelectedFormat = !RowFormat.IsEmpty() && Entry.Formats.Contains(RowFormat);
		Entry.ResolvedFormat = bHasSelectedFormat ? RowFormat : FString();

		// Downloading/Error come from the live tracker and override the computed states
		// below — checked first so a download in flight (or a just-failed one) doesn't get
		// masked by a stale cache-file/rendition-existence read.
		const FEditorDownloadStateEntry* Tracked = nullptr;
		if (const TMap<FString, FEditorDownloadStateEntry>* PerAssetStates = DownloadStates.Find(Entry.AssetId))
		{
			Tracked = PerAssetStates->Find(RowFormat);
		}

		FString CachedPath;
		// One stat for the current version's leaf, shared by the record check (as its "a newer
		// version is cached here" signal) and the Downloaded branch below.
		FString CurrentLeaf;
		const bool bCurrentCached = !Tracked && bHasSelectedFormat && CurrentVersionCached(Entry.AssetId, RowFormat, CurrentLeaf);
		if (Tracked)
		{
			// Downloading/Error/Importing/ImportFailed — the four states tracked transiently.
			Entry.State = Tracked->State;
			Entry.Error = Tracked->Error;
			Entry.Progress = (Tracked->State == EEditorAssetDownloadState::Downloading)
				? GetDownloadProgress(Entry.AssetId)
				: 0.0f;
		}
		// Record check FIRST: IsAlreadyImported resolves the record's own cache leaf —
		// independent of what the server's current version is — so an imported row keeps
		// reading Imported even after the server moves to a version that isn't cached yet.
		else if (bHasSelectedFormat && IsAlreadyImported(Entry.AssetId, RowFormat, &CachedPath, bCurrentCached ? &CurrentLeaf : nullptr))
		{
			Entry.State = EEditorAssetDownloadState::Imported;
			Entry.CachePath = CachedPath;
			// Second read of the same record IsAlreadyImported just checked (cheap: a file stat
			// plus an Asset Registry tag read, no LoadObject) to also pull
			// ImportedObjectPaths for the state cell's "Show in Content Browser" button.
			FString RecordHash;
			FindImportRecord(Entry.AssetId, RowFormat, RecordHash, &Entry.ImportedObjectPaths, &Entry.SourceModule);
			Entry.bForeignRecord = !Entry.SourceModule.IsEmpty()
				&& !Entry.SourceModule.Equals(ConnectedModule, ESearchCase::IgnoreCase);
			// The record hash is its cache leaf's base filename, i.e. the imported version's
			// file hash, so a different current-version hash means the source was republished.
			const TMap<FString, uint64>* ByFormat = VersionByAssetFormat.Find(Entry.AssetId);
			const uint64* CurrentVersionId = ByFormat ? ByFormat->Find(RowFormat) : nullptr;
			const FVersionFileInfo* CurrentFile = CurrentVersionId ? FileByVersion.Find(*CurrentVersionId) : nullptr;
			Entry.bSourceUpdateAvailable = !Entry.bForeignRecord && CurrentFile && !CurrentFile->bChunked
				&& !CurrentFile->Hash.IsEmpty() && !RecordHash.IsEmpty() && CurrentFile->Hash != RecordHash;
			Entry.ImportedSourceHash = Entry.bForeignRecord ? FString() : RecordHash;
			// Pak-export increment's Slug: ResolveDestinationPath(AssetId)
			// is the SAME path IsAlreadyImported/FindImportRecord just confirmed a record
			// exists at, evaluated within this same ListAssets() call — so it can't drift
			// from what those calls just verified, and unlike ImportedObjectPaths[0]'s own
			// containing folder, it's guaranteed to be the record's OWN folder rather than a
			// subfolder Interchange may have scattered a secondary asset into.
			const FString DestPath = ResolveDestinationPath(Entry.AssetId);
			Entry.Slug = FPaths::GetCleanFilename(DestPath);

			// Freshness inputs. Skipped without a pak: NoPak wins regardless, so the folder
			// scan and the hash only run for rows that can be published. A foreign row's live
			// fields belong to another org's asset, so it stays NoPak.
			const FString PakPath = Entry.bForeignRecord ? FString() : FindLocalPakPath(Entry.Slug, Entry.AssetId);
			if (!PakPath.IsEmpty())
			{
				const FFileStatData PakStat = IFileManager::Get().GetStatData(*PakPath);
				if (PakStat.bIsValid)
				{
					Entry.PakExportedAtUtc = PakStat.ModificationTime;
					Entry.ContentChangedAtUtc = NewestImportContentChangeUtc(DestPath);
					Entry.LocalPakHash = GetOrQueuePakHash(PakPath, PakStat.FileSize, PakStat.ModificationTime);
				}
			}
		}
		else if (bCurrentCached)
		{
			Entry.CachePath = CurrentLeaf;
			Entry.State = EEditorAssetDownloadState::Downloaded;
		}
		else if (bHasSelectedFormat)
		{
			Entry.State = EEditorAssetDownloadState::Available;
		}
		else
		{
			Entry.State = EEditorAssetDownloadState::NotAvailable;
		}

		Result.Add(MoveTemp(Entry));
	}

	return Result;
}

FString UTurboTwinAssetImportSubsystem::FindLocalPakPath(const FString& Slug, uint64 AssetId)
{
	const UTurboTwinSettings* TTSettings = GetDefault<UTurboTwinSettings>();
	if (Slug.IsEmpty() || !TTSettings)
	{
		return FString();
	}
	FString PakStem = Slug;
	const FString IdSuffix = FString::Printf(TEXT("_%llu"), AssetId);
	if (PakStem.EndsWith(IdSuffix))
	{
		PakStem.LeftChopInline(IdSuffix.Len());
	}
	const FString PakDir = TTSettings->GetPakDirectory();
	const FString ExportedPak = PakDir / PakStem + TEXT(".pak");
	if (FPaths::FileExists(ExportedPak))
	{
		return ExportedPak;
	}
	const FString StagedPak = PakDir / TEXT("OnDemand") / PakStem + TEXT(".pak");
	return FPaths::FileExists(StagedPak) ? StagedPak : FString();
}

FString UTurboTwinAssetImportSubsystem::GetOrQueuePakHash(const FString& PakPath, int64 Size, const FDateTime& MTime) const
{
	if (const FPakHashCacheEntry* Cached = PakHashCache.Find(PakPath))
	{
		if (Cached->Size == Size && Cached->MTime == MTime)
		{
			return Cached->Hex;
		}
	}
	bool bAlreadyQueued = false;
	PakHashesInFlight.Add(PakPath, &bAlreadyQueued);
	if (bAlreadyQueued)
	{
		return FString();
	}

	// The cache entry carries the stat taken BEFORE hashing: if the exporter rewrites the
	// pak mid-hash, the new stat no longer matches and the next ListAssets re-queues.
	TWeakObjectPtr<UTurboTwinAssetImportSubsystem> WeakThis(const_cast<UTurboTwinAssetImportSubsystem*>(this));
	Async(EAsyncExecution::ThreadPool, [WeakThis, PakPath, Size, MTime]()
	{
		// Share write and delete so the exporter can replace the pak mid-hash (the pre-hash
		// stat in the cache entry catches that). Physical, because only the Windows layer
		// takes AllowDelete; elsewhere retry without it (POSIX deletes open files anyway).
		IPlatformFile& PlatformFile = FPlatformFileManager::Get().GetPlatformPhysical();
		using EReadFlags = IPlatformFile::EOpenReadFlags;
		FFileOpenResult Open = PlatformFile.OpenRead(*PakPath, EReadFlags::AllowWrite | EReadFlags::AllowDelete);
		if (Open.HasError())
		{
			Open = PlatformFile.OpenRead(*PakPath, EReadFlags::AllowWrite);
		}
		FString Hex;
		if (Open.HasValue() && Open.GetValue())
		{
			IFileHandle& Handle = *Open.GetValue();
			FBlake3 Hasher;
			TArray<uint8> Chunk;
			Chunk.SetNumUninitialized(1024 * 1024);
			bool bReadOk = true;
			for (int64 Remaining = Handle.Size(); Remaining > 0 && bReadOk;)
			{
				const int64 Len = FMath::Min<int64>(Remaining, Chunk.Num());
				bReadOk = Handle.Read(Chunk.GetData(), Len);
				Hasher.Update(Chunk.GetData(), Len);
				Remaining -= Len;
			}
			if (bReadOk)
			{
				Hex = LexToString(Hasher.Finalize());
			}
		}

		AsyncTask(ENamedThreads::GameThread, [WeakThis, PakPath, Size, MTime, Hex = MoveTemp(Hex)]()
		{
			UTurboTwinAssetImportSubsystem* This = WeakThis.Get();
			if (!This)
			{
				return;
			}
			This->PakHashesInFlight.Remove(PakPath);
			if (Hex.IsEmpty())
			{
				// Cached empty, so the refresh below cannot loop: the row stays "checking"
				// until the pak's size or mtime changes (the next export) re-queues it.
				UE_LOG(LogTurboTwinAssetImport, Warning, TEXT("Could not read pak for hashing: %s"), *PakPath);
			}
			This->PakHashCache.Add(PakPath, { Size, MTime, Hex });
			// One refresh per batch, not per pak: each refresh re-runs ListAssets.
			if (This->PakHashesInFlight.IsEmpty())
			{
				This->MarkDataChanged();
			}
		});
	});
	return FString();
}

FString UTurboTwinAssetImportSubsystem::GetAssetCacheDir(uint64 AssetId) const
{
	FString Dir = FPaths::Combine(
		FPaths::ProjectSavedDir(),
		TEXT("TurboTwinImports"),
		TEXT("Cache"),
		FString::Printf(TEXT("%llu"), AssetId));
	Dir = FPaths::ConvertRelativePathToFull(Dir);
	Dir.ReplaceInline(TEXT("\\"), TEXT("/"));
	return Dir;
}

bool UTurboTwinAssetImportSubsystem::FindCurrentCachedFile(uint64 AssetId, const FString& Format, FString& OutPath) const
{
	// Ready and NeedsPresign both carry the resolved Hash/Filename — for a cache test the
	// download URL's availability is irrelevant. NotLoadedYet/PermanentError resolve no file.
	FString Url, Filename, Hash, BlobPath, Error;
	int64 Size = 0;
	const EResolve Resolved = ResolveDownload(AssetId, Format, Url, Filename, Hash, Size, BlobPath, Error);
	if (Resolved != EResolve::Ready && Resolved != EResolve::NeedsPresign)
	{
		return false;
	}
	const FString Expected = ResolveCachePath(AssetId, Format, Hash, Filename, /*bQuietHashFallback=*/true);
	if (!FPaths::FileExists(Expected))
	{
		return false;
	}
	OutPath = Expected;
	return true;
}

// ─────────────────────────────────────────────────────────────────────────
// Task 2: rendition download path — resolve, presign waiter, HTTP cache.
// ─────────────────────────────────────────────────────────────────────────

void UTurboTwinEditorPresignWaiter::OnComplete(const FTTaProcedureEventContext& /*Context*/, const FString& Result, bool bSuccess)
{
	if (UTurboTwinAssetImportSubsystem* S = Owner.Get())
	{
		if (!VersionFileKey.IsEmpty())
		{
			S->HandleVersionFilePresignResult(VersionFileKey, Filename, ExpectedSize, Result, bSuccess);
		}
		else
		{
			S->HandleBlobPresignResult(AssetId, Format, Filename, Hash, ExpectedSize, Result, bSuccess);
		}
	}
}

void UTurboTwinAssetImportSubsystem::DownloadRendition(uint64 AssetId, const FString& Format, bool bForceImport)
{
	const FString LowerFormat = Format.ToLower();

	const EEditorAssetDownloadState CurrentState = GetDownloadState(AssetId, LowerFormat);
	if (CurrentState == EEditorAssetDownloadState::Downloading || CurrentState == EEditorAssetDownloadState::Importing)
	{
		// Fire-and-observe, not queued — a second click while one is already in flight is a
		// no-op; the original request's FinishDownload/FinishImport still resolves this pair's
		// state. Importing is included: a fresh download here would cache-hit-resolve almost
		// synchronously and kick off a SECOND concurrent StartImport for the
		// same (AssetId, Format) — which would stomp ImportPipelines' rooted reference to the
		// first import's still-running pipeline out from under it.
		return;
	}

	FEditorDownloadStateEntry& Entry = DownloadStates.FindOrAdd(AssetId).FindOrAdd(LowerFormat);
	Entry.State = EEditorAssetDownloadState::Downloading;
	Entry.Error.Empty();
	DownloadProgress.Add(AssetId, 0.0f);
	if (bForceImport)
	{
		ForceImportKeys.Add(MakeAssetFormatKey(AssetId, LowerFormat));
	}
	MarkDataChanged();

	UE_LOG(LogTurboTwinAssetImport, Log, TEXT("DownloadRendition(%llu, %s): resolving rendition from Spacetime."), AssetId, *LowerFormat);
	TryResolveAndDownload(AssetId, LowerFormat, ResolveMaxAttempts);
}

void UTurboTwinAssetImportSubsystem::SyncAll(const FString& Format, const TArray<FString>& AllowedFormats, const TSet<uint64>& OnlyAssetIds)
{
	const FString LowerFormat = Format.IsEmpty() ? FString(TEXT("all")) : Format.ToLower();
	if (bSyncActive)
	{
		// Re-invocation while a sync is already running is ignored, not queued/merged: the
		// old head's download is still in flight, and replacing SyncQueue here would let a
		// second head start concurrently via StartNextSyncDownload, violating the "one at a
		// time" contract this function promises.
		UE_LOG(LogTurboTwinAssetImport, Verbose, TEXT("SyncAll(%s): a sync is already running (format=%s) — ignored."), *LowerFormat, *SyncFormat);
		return;
	}

	// SyncAll operates at the download level: Downloaded/Imported/Downloading/Importing are all
	// "nothing for this pass to do" (Downloaded still counts as done here even with
	// bAutoImportAfterDownload on — whether a download's success re-triggers an import is
	// FinishDownload's concern, not the queue-building filter's). ImportFailed IS re-queued: a
	// re-download of an already-cached file resolves via the fast path in StartHttpDownload and
	// calls FinishDownload as usual, which re-checks the record against the downloaded content
	// hash and retries the import.
	// Each entry carries its row's ResolvedFormat: with no single format selected, ListAssets
	// picks every row's own best format, so the queue holds one format per asset.
	TArray<TPair<uint64, FString>> Queue;
	for (const FEditorAssetEntry& Entry : ListAssets(Format, AllowedFormats))
	{
		if (OnlyAssetIds.Num() > 0 && !OnlyAssetIds.Contains(Entry.AssetId))
		{
			continue;
		}
		if (!Entry.ResolvedFormat.IsEmpty()
			&& Entry.State != EEditorAssetDownloadState::Downloaded
			&& Entry.State != EEditorAssetDownloadState::Downloading
			&& Entry.State != EEditorAssetDownloadState::Imported
			&& Entry.State != EEditorAssetDownloadState::Importing)
		{
			Queue.Emplace(Entry.AssetId, Entry.ResolvedFormat);
		}
	}

	if (Queue.Num() == 0)
	{
		UE_LOG(LogTurboTwinAssetImport, Log, TEXT("SyncAll(%s): nothing to do — every%s listed asset is already downloaded/downloading (Reimport All re-runs the import)."),
			*LowerFormat, OnlyAssetIds.Num() > 0 ? TEXT(" selected") : TEXT(""));
		return;
	}

	UE_LOG(LogTurboTwinAssetImport, Log, TEXT("SyncAll(%s): queuing %d asset(s)."), *LowerFormat, Queue.Num());
	SyncQueue = MoveTemp(Queue);
	bSyncForceImport = false;
	bSyncActive = true;
	StartNextSyncDownload();
}

void UTurboTwinAssetImportSubsystem::ImportAllCached(const FString& Format, const TArray<FString>& AllowedFormats, const TSet<uint64>& OnlyAssetIds, bool bReimport)
{
	const FString LowerFormat = Format.IsEmpty() ? FString(TEXT("all")) : Format.ToLower();
	if (bSyncActive)
	{
		// Same contract as SyncAll: both share SyncQueue/SyncFormat/bSyncActive, so a second run
		// of either kind while one is in flight is ignored, never merged.
		UE_LOG(LogTurboTwinAssetImport, Verbose, TEXT("ImportAllCached(%s): a sync is already running (format=%s) — ignored."), *LowerFormat, *SyncFormat);
		return;
	}

	// Routed through DownloadRendition's cache-hit fast path (exactly what the per-row Import
	// button does), and FinishDownload gates the import on this setting — so with it off every
	// queued asset would resolve straight back to Downloaded and import nothing. Say so instead
	// of presenting a button that appears to no-op.
	const UTurboTwinImportSettings* Settings = GetDefault<UTurboTwinImportSettings>();
	if (Settings && !Settings->bAutoImportAfterDownload)
	{
		UE_LOG(LogTurboTwinAssetImport, Warning,
			TEXT("ImportAllCached(%s): \"Auto Import After Download\" is off, so the cache-hit chain stops at Downloaded ")
			TEXT("and nothing would be imported. Enable it in Project Settings -> TurboTwin Import and run this again."),
			*LowerFormat);
		return;
	}

	// The complement of SyncAll's filter — precisely the rows it skips. A reimport pass also
	// takes Imported rows, forced past FinishDownload's record-hash gate.
	TArray<TPair<uint64, FString>> Queue;
	for (const FEditorAssetEntry& Entry : ListAssets(Format, AllowedFormats))
	{
		if (OnlyAssetIds.Num() > 0 && !OnlyAssetIds.Contains(Entry.AssetId))
		{
			continue;
		}
		if (!Entry.ResolvedFormat.IsEmpty()
			&& (Entry.State == EEditorAssetDownloadState::Downloaded
				|| Entry.State == EEditorAssetDownloadState::ImportFailed
				|| (bReimport && Entry.State == EEditorAssetDownloadState::Imported)))
		{
			Queue.Emplace(Entry.AssetId, Entry.ResolvedFormat);
		}
	}

	if (Queue.Num() == 0)
	{
		UE_LOG(LogTurboTwinAssetImport, Log, TEXT("ImportAllCached(%s): nothing to do — no%s cached%s asset."),
			*LowerFormat, OnlyAssetIds.Num() > 0 ? TEXT(" selected") : TEXT(""),
			bReimport ? TEXT("") : TEXT("-but-unimported (Reimport All re-runs imported ones)"));
		return;
	}

	UE_LOG(LogTurboTwinAssetImport, Log, TEXT("ImportAllCached(%s): queuing %d cached asset(s)%s."),
		*LowerFormat, Queue.Num(), bReimport ? TEXT(" for reimport") : TEXT(""));
	SyncQueue = MoveTemp(Queue);
	bSyncForceImport = bReimport;
	bSyncActive = true;
	StartNextSyncDownload();
}

void UTurboTwinAssetImportSubsystem::StartNextSyncDownload()
{
	if (SyncQueue.Num() == 0)
	{
		bSyncActive = false;
		SyncCurrentAssetId = 0;
		SyncFormat.Empty();
		return;
	}

	SyncCurrentAssetId = SyncQueue[0].Key;
	SyncFormat = SyncQueue[0].Value;
	SyncQueue.RemoveAt(0);
	DownloadRendition(SyncCurrentAssetId, SyncFormat, bSyncForceImport);
}

void UTurboTwinAssetImportSubsystem::DeferStartNextSyncDownload()
{
	// One-shot, zero-delay core ticker: 0.0f still means "fire on the next
	// Tick() of the core ticker", NOT "call synchronously right now" — the core ticker only
	// runs from the editor's main loop, never mid-call-stack, so this reliably unwinds the
	// current stack frame before the next queued item starts. Without this, a synchronous
	// completion (a cache-hit FinishDownload, or the entire USD ImportFromFile branch/any of
	// its failure paths) calling StartNextSyncDownload() directly chains FinishDownload ->
	// StartImport -> FinishImport -> StartNextSyncDownload -> DownloadRendition -> ... one full
	// nested cycle PER QUEUED ITEM inside a single stack — unbounded recursion on a Sync All
	// over already-cached USD assets. TWeakObjectPtr guard mirrors TryResolveAndDownload's
	// retry ticker (teardown between scheduling and firing is a no-op, not a UAF).
	TWeakObjectPtr<UTurboTwinAssetImportSubsystem> Self(this);
	FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateLambda(
			[Self](float /*DeltaTime*/) -> bool
			{
				if (Self.IsValid())
				{
					Self->StartNextSyncDownload();
				}
				return false; // one-shot — never re-fire this ticker
			}),
		0.0f);
}

float UTurboTwinAssetImportSubsystem::GetDownloadProgress(uint64 AssetId) const
{
	if (const float* P = DownloadProgress.Find(AssetId))
	{
		return *P;
	}
	return 0.0f;
}

EEditorAssetDownloadState UTurboTwinAssetImportSubsystem::GetDownloadState(uint64 AssetId, const FString& Format) const
{
	const FString LowerFormat = Format.ToLower();

	if (const TMap<FString, FEditorDownloadStateEntry>* PerAssetStates = DownloadStates.Find(AssetId))
	{
		if (const FEditorDownloadStateEntry* Entry = PerAssetStates->Find(LowerFormat))
		{
			return Entry->State; // Downloading/Error/Importing/ImportFailed — tracked transiently.
		}
	}

	// Record check first, mirroring ListAssets: IsAlreadyImported resolves the record's own
	// cache leaf — independent of the server's current version — so an imported row keeps
	// reading Imported even after the server moves to a version that isn't cached yet.
	FString CachedPath;
	const bool bCurrentCached = FindCurrentCachedFile(AssetId, LowerFormat, CachedPath);
	if (IsAlreadyImported(AssetId, LowerFormat, nullptr, bCurrentCached ? &CachedPath : nullptr))
	{
		return EEditorAssetDownloadState::Imported;
	}
	if (bCurrentCached)
	{
		return EEditorAssetDownloadState::Downloaded;
	}

	UTTaDbConnection* Conn = FSTDBHelperUtilities::GetAssetConnection();
	if (Conn && Conn->Db && Conn->Db->MyAssetRendition)
	{
		const bool bHasRendition = Conn->Db->MyAssetRendition->Iter().ContainsByPredicate(
			[AssetId, &LowerFormat](const FTTaAssetRenditionType& R)
			{
				return R.AssetId == AssetId && R.Format.Equals(LowerFormat, ESearchCase::IgnoreCase);
			});
		if (bHasRendition)
		{
			return EEditorAssetDownloadState::Available;
		}
	}

	return EEditorAssetDownloadState::NotAvailable;
}

UTurboTwinAssetImportSubsystem::EResolve UTurboTwinAssetImportSubsystem::ResolveDownload(
	uint64 AssetId,
	const FString& Format,
	FString& OutUrl,
	FString& OutFilename,
	FString& OutHash,
	int64& OutSize,
	FString& OutBlobPath,
	FString& OutError) const
{
	UTTaDbConnection* Conn = FSTDBHelperUtilities::GetAssetConnection();
	if (!Conn || !Conn->Db || !Conn->Db->MyAssetRendition || !Conn->Db->MyAssetFile)
	{
		return EResolve::NotLoadedYet; // connection / table cache not ready yet
	}

	// (asset_id, format) -> rendition -> current_version_id. The content tables are private;
	// read the caller-scoped `my_*` views (Iter + predicate — C++ views have no index
	// accessor / PK find yet).
	const TArray<FTTaAssetRenditionType> Renditions = Conn->Db->MyAssetRendition->Iter();
	const FTTaAssetRenditionType* Rendition = Renditions.FindByPredicate(
		[AssetId, &Format](const FTTaAssetRenditionType& R)
		{
			return R.AssetId == AssetId && R.Format.Equals(Format, ESearchCase::IgnoreCase);
		});
	if (!Rendition)
	{
		return EResolve::NotLoadedYet; // rendition row not cached yet (or none exists)
	}
	if (!Rendition->CurrentVersionId.bHasValue)
	{
		return EResolve::NotLoadedYet; // rendition exists but has no published version yet
	}
	const uint64 VersionId = Rendition->CurrentVersionId.Value;

	// version -> primary AssetFile (filter the scope-filtered view by version)
	const TArray<FTTaAssetFileType> Files = Conn->Db->MyAssetFile->Iter().FilterByPredicate(
		[VersionId](const FTTaAssetFileType& F) { return F.VersionId == VersionId; });
	if (Files.Num() == 0)
	{
		return EResolve::NotLoadedYet; // file rows not cached yet
	}
	const FTTaAssetFileType* Primary = Files.FindByPredicate(
		[](const FTTaAssetFileType& F) { return F.IsPrimary; });
	if (!Primary)
	{
		Primary = &Files[0]; // no explicit primary — fall back to the first file
	}

	if (Primary->ChunkCount > 0)
	{
		// No launcher fallback in the editor (unlike the runtime pak path) — a pre-whole-
		// file-switch rendition simply can't be downloaded from here.
		OutError = TEXT("legacy chunked rendition, re-publish required");
		return EResolve::PermanentError;
	}

	OutFilename = Primary->Filename;
	OutHash = Primary->Hash;
	OutSize = static_cast<int64>(Primary->SizeBytes);
	OutBlobPath = Primary->BlobPath;

	if (Primary->DownloadUrl.bHasValue && !Primary->DownloadUrl.Value.IsEmpty())
	{
		OutUrl = Primary->DownloadUrl.Value; // whole-file: direct download
		return EResolve::Ready;
	}

	// Whole-file (chunk_count==0) with no persisted download_url: a broker upload.
	// The broker only mints a short-lived write SAS at upload time, so no durable read URL
	// is stored — the reader mints a fresh read presign on demand via
	// get_blob_download_url(blob_path). OutBlobPath carries the blob to presign.
	OutUrl.Empty();
	return EResolve::NeedsPresign;
}

void UTurboTwinAssetImportSubsystem::TryResolveAndDownload(uint64 AssetId, const FString& Format, int32 AttemptsRemaining)
{
	// The download may have already resolved (or the subsystem may be tearing down)
	// between scheduling this attempt and it firing.
	if (GetDownloadState(AssetId, Format) != EEditorAssetDownloadState::Downloading)
	{
		return;
	}

	FString Url, Filename, Hash, BlobPath, Error;
	int64 Size = 0;
	const EResolve Resolved = ResolveDownload(AssetId, Format, Url, Filename, Hash, Size, BlobPath, Error);

	switch (Resolved)
	{
	case EResolve::Ready:
		StartHttpDownload(AssetId, Format, Url, Filename, Hash, Size);
		return;

	case EResolve::NeedsPresign:
		PresignAndDownload(AssetId, Format, BlobPath, Filename, Hash, Size);
		return;

	case EResolve::NotLoadedYet:
		if (AttemptsRemaining > 0)
		{
			// One-shot FTSTicker re-poll, NOT a world/GameInstance timer — UEditorSubsystem
			// has neither. Mirrors AssetMountSubsystem's retry cadence (~10s total).
			TWeakObjectPtr<UTurboTwinAssetImportSubsystem> Self(this);
			const uint64 AssetIdCopy = AssetId;
			const FString FormatCopy = Format;
			const int32 Next = AttemptsRemaining - 1;
			FTSTicker::GetCoreTicker().AddTicker(
				FTickerDelegate::CreateLambda(
					[Self, AssetIdCopy, FormatCopy, Next](float /*DeltaTime*/) -> bool
					{
						if (Self.IsValid())
						{
							Self->TryResolveAndDownload(AssetIdCopy, FormatCopy, Next);
						}
						return false; // one-shot — never re-fire this ticker
					}),
				ResolveRetrySeconds);
			return;
		}
		FinishDownload(AssetId, Format, FString(), false, FString::Printf(
			TEXT("asset %llu: no '%s' rendition / current version / file found after waiting for the asset-module subscription. Is it published with that rendition?"),
			AssetId, *Format));
		return;

	case EResolve::PermanentError:
	default:
		FinishDownload(AssetId, Format, FString(), false, Error);
		return;
	}
}

void UTurboTwinAssetImportSubsystem::StartHttpDownload(
	uint64 AssetId,
	const FString& Format,
	const FString& DownloadUrl,
	const FString& Filename,
	const FString& Hash,
	int64 ExpectedSize)
{
	const FString CachePath = ResolveCachePath(AssetId, Format, Hash, Filename);

	// Dedup: a download for this exact content is already in flight (e.g. a second click
	// on the same row before the first request finished). Different (AssetId, Format)
	// pairs can never collide here — the cache dir is per-AssetId and the leaf extension is
	// per-Format, so only a literal repeat of this same pair resolves to this same path.
	if (InFlight.Contains(CachePath))
	{
		UE_LOG(LogTurboTwinAssetImport, Verbose, TEXT("DownloadRendition(%llu, %s): already in flight for %s, not starting a duplicate."), AssetId, *Format, *CachePath);
		return;
	}

	// Cache-hit fast path. The leaf IS the content address and the write below is atomic
	// (.tmp -> size check -> rename), so existence is the whole test.
	if (FPaths::FileExists(CachePath))
	{
		UE_LOG(LogTurboTwinAssetImport, Log, TEXT("DownloadRendition(%llu, %s): cache hit -> %s"), AssetId, *Format, *CachePath);
		DownloadProgress.Add(AssetId, 1.0f);
		PruneCacheSiblings(AssetId, Format, CachePath);
		FinishDownload(AssetId, Format, CachePath, true, FString());
		return;
	}

	IFileManager::Get().MakeDirectory(*FPaths::GetPath(CachePath), /*Tree=*/true);

	// Fresh download: start the fill at 0 so a re-download (after cache eviction or a size
	// mismatch) ramps from empty rather than showing a stale value from a prior run.
	DownloadProgress.Add(AssetId, 0.0f);

	FHttpModule& Http = FHttpModule::Get();
	const TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Req = Http.CreateRequest();
	Req->SetVerb(TEXT("GET"));
	Req->SetURL(DownloadUrl);
	// Renditions can be sizable (Nanite-cooked glb/usd exports) — give the transfer real
	// headroom, same as the runtime pak path.
	Req->SetTimeout(600.0f);

	TWeakObjectPtr<UTurboTwinAssetImportSubsystem> Self(this);
	const uint64 AssetIdCopy = AssetId;
	const FString FormatCopy = Format;
	const FString CachePathCopy = CachePath;
	const int64 ExpectedSizeCopy = ExpectedSize;
	// Blob URL minus its SAS query: names the blob in errors without logging the signature.
	int32 QueryStart = INDEX_NONE;
	const FString BlobUrlCopy = DownloadUrl.FindChar(TEXT('?'), QueryStart) ? DownloadUrl.Left(QueryStart) : DownloadUrl;

	// Drive the row's progress bar: bytesReceived / ExpectedSize, clamped. With the default
	// HTTP backend these delegates dispatch on the game thread, so writing DownloadProgress
	// here is safe against GetDownloadProgress (read from Slate).
	Req->OnRequestProgress64().BindLambda(
		[Self, AssetIdCopy, ExpectedSizeCopy](FHttpRequestPtr, uint64 /*BytesSent*/, uint64 BytesReceived)
		{
			if (UTurboTwinAssetImportSubsystem* S = Self.Get())
			{
				const float P = (ExpectedSizeCopy > 0)
					? FMath::Clamp(static_cast<float>(static_cast<double>(BytesReceived) / static_cast<double>(ExpectedSizeCopy)), 0.f, 1.f)
					: -1.f; // unknown size -> indeterminate (UI should pulse)
				S->DownloadProgress.Add(AssetIdCopy, P);
			}
		});

	Req->OnProcessRequestComplete().BindLambda(
		[Self, AssetIdCopy, FormatCopy, CachePathCopy, ExpectedSizeCopy, BlobUrlCopy](FHttpRequestPtr, FHttpResponsePtr Response, bool bSuccess)
		{
			if (!Self.IsValid())
			{
				return; // subsystem torn down; nothing to resolve
			}
			UTurboTwinAssetImportSubsystem* SelfPtr = Self.Get();
			if (!bSuccess || !Response.IsValid())
			{
				SelfPtr->FinishDownload(AssetIdCopy, FormatCopy, CachePathCopy, false, FString::Printf(
					TEXT("asset %llu: rendition download HTTP request failed (network / blob unreachable)."), AssetIdCopy));
				return;
			}
			const int32 Code = Response->GetResponseCode();
			if (Code < 200 || Code >= 300)
			{
				// The SAS is minted right before the GET, so 404 is a genuinely missing blob, not expiry.
				const TCHAR* Hint = Code == 404 ? TEXT("blob missing from storage")
					: Code == 403 ? TEXT("SAS rejected or expired")
					: TEXT("unexpected response");
				SelfPtr->FinishDownload(AssetIdCopy, FormatCopy, CachePathCopy, false, FString::Printf(
					TEXT("asset %llu: rendition download returned HTTP %d for %s (%s)."), AssetIdCopy, Code, *BlobUrlCopy, Hint));
				return;
			}
			const TArray<uint8>& Body = Response->GetContent();
			if (ExpectedSizeCopy > 0 && Body.Num() != ExpectedSizeCopy)
			{
				SelfPtr->FinishDownload(AssetIdCopy, FormatCopy, CachePathCopy, false, FString::Printf(
					TEXT("asset %llu: downloaded %d bytes, expected %lld (truncated transfer)."), AssetIdCopy, Body.Num(), ExpectedSizeCopy));
				return;
			}
			// Atomic write: stage to a temp file, then rename over the final content-
			// addressed path. Together with the size check above this is what lets the
			// cache-hit path treat mere existence as proof — a present leaf can never be a
			// truncated partial, so a killed download leaves only a .tmp behind.
			const FString TmpPath = CachePathCopy + TEXT(".tmp");
			if (!FFileHelper::SaveArrayToFile(Body, *TmpPath))
			{
				SelfPtr->FinishDownload(AssetIdCopy, FormatCopy, CachePathCopy, false, FString::Printf(
					TEXT("asset %llu: failed to write rendition to %s."), AssetIdCopy, *TmpPath));
				return;
			}
			if (!IFileManager::Get().Move(*CachePathCopy, *TmpPath, /*Replace=*/true))
			{
				IFileManager::Get().Delete(*TmpPath, /*RequireExists=*/false);
				SelfPtr->FinishDownload(AssetIdCopy, FormatCopy, CachePathCopy, false, FString::Printf(
					TEXT("asset %llu: failed to rename %s -> %s."), AssetIdCopy, *TmpPath, *CachePathCopy));
				return;
			}
			SelfPtr->DownloadProgress.Add(AssetIdCopy, 1.0f);
			SelfPtr->PruneCacheSiblings(AssetIdCopy, FormatCopy, CachePathCopy);
			SelfPtr->FinishDownload(AssetIdCopy, FormatCopy, CachePathCopy, true, FString());
		});

	FInFlightDownload& Slot = InFlight.FindOrAdd(CachePath);
	Slot.AssetId = AssetId;
	Slot.Format = Format;
	Slot.HttpRequest = Req;

	UE_LOG(LogTurboTwinAssetImport, Log, TEXT("DownloadRendition(%llu, %s): downloading directly from blob storage -> %s"), AssetId, *Format, *CachePath);
	Req->ProcessRequest();
}

void UTurboTwinAssetImportSubsystem::PresignAndDownload(
	uint64 AssetId,
	const FString& Format,
	const FString& BlobPath,
	const FString& Filename,
	const FString& Hash,
	int64 ExpectedSize)
{
	UTTaDbConnection* Conn = FSTDBHelperUtilities::GetAssetConnection();
	if (!Conn || !Conn->Procedures)
	{
		FinishDownload(AssetId, Format, FString(), false, FString::Printf(
			TEXT("asset %llu: no asset-module connection to mint a blob download presign."), AssetId));
		return;
	}
	if (BlobPath.IsEmpty())
	{
		FinishDownload(AssetId, Format, FString(), false, FString::Printf(
			TEXT("asset %llu: rendition file has no blob_path — cannot mint a presign."), AssetId));
		return;
	}

	// The generated get_blob_download_url callback is a dynamic delegate carrying only
	// (Context, Result, bSuccess): no asset id/format, and a failure envelope has no URL to
	// correlate against. So bind a per-call waiter that remembers which download this
	// presign is for. PresignWaiters (a UPROPERTY) keeps it alive across the round-trip —
	// the bound delegate is only a weak ref.
	UTurboTwinEditorPresignWaiter* Waiter = NewObject<UTurboTwinEditorPresignWaiter>(this);
	Waiter->AssetId = AssetId;
	Waiter->Format = Format;
	Waiter->Filename = Filename;
	Waiter->Hash = Hash;
	Waiter->ExpectedSize = ExpectedSize;
	Waiter->Owner = this;
	// Keyed by asset+format (see the PresignWaiters member doc) — a same-asset,
	// different-format presign already in flight must not overwrite/orphan this one.
	PresignWaiters.Add(MakeAssetFormatKey(AssetId, Format), Waiter);

	FTTaOnGetBlobDownloadUrlComplete Callback;
	Callback.BindDynamic(Waiter, &UTurboTwinEditorPresignWaiter::OnComplete);

	UE_LOG(LogTurboTwinAssetImport, Log,
		TEXT("DownloadRendition(%llu, %s): download_url unset (broker upload) — minting on-demand read presign via get_blob_download_url(%s)."),
		AssetId, *Format, *BlobPath);
	Conn->Procedures->GetBlobDownloadUrl(BlobPath, Callback);

	// Reply timeout (see PresignReplyTimeoutSeconds): fail the download if the callback
	// never fires, so the row shows an Error instead of eternal Downloading and an active
	// SyncAll chain advances past this asset. A reply landing AFTER the timeout no-ops in
	// HandleBlobPresignResult (state is no longer Downloading).
	{
		TWeakObjectPtr<UTurboTwinAssetImportSubsystem> Self(this);
		TWeakObjectPtr<UTurboTwinEditorPresignWaiter> WaiterWeak(Waiter);
		const FString WaiterKey = MakeAssetFormatKey(AssetId, Format);
		const uint64 AssetIdCopy = AssetId;
		const FString FormatCopy = Format;
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda(
			[Self, WaiterWeak, WaiterKey, AssetIdCopy, FormatCopy](float) -> bool
			{
				UTurboTwinAssetImportSubsystem* S = Self.Get();
				if (S && WaiterWeak.IsValid() && S->PresignWaiters.FindRef(WaiterKey) == WaiterWeak.Get())
				{
					S->PresignWaiters.Remove(WaiterKey);
					S->FinishDownload(AssetIdCopy, FormatCopy, FString(), false, FString::Printf(
						TEXT("asset %llu: get_blob_download_url reply never arrived within %.0fs (connection dropped mid-call?). Retry the download."),
						AssetIdCopy, PresignReplyTimeoutSeconds));
				}
				return false; // one-shot
			}), PresignReplyTimeoutSeconds);
	}
}

void UTurboTwinAssetImportSubsystem::HandleBlobPresignResult(
	uint64 AssetId,
	const FString& Format,
	const FString& Filename,
	const FString& Hash,
	int64 ExpectedSize,
	const FString& Result,
	bool bSuccess)
{
	// Release the per-call waiter — the round-trip is over. Composite key (see the
	// PresignWaiters member doc): keyed by asset+format, not asset alone.
	PresignWaiters.Remove(MakeAssetFormatKey(AssetId, Format));

	// Post-teardown / already-resolved guard — same idiom as TryResolveAndDownload's ticker
	// retry. AssetMountSubsystem's equivalent checks InFlight.Contains(AssetId); this
	// subsystem's InFlight is keyed by CachePath (unresolved at this point in the flow), so
	// check the tracked download state instead. Deinitialize's DownloadStates.Empty() flips
	// this to non-Downloading, so a reply landing after teardown becomes a no-op here
	// instead of calling StartHttpDownload for a request the teardown cancel loop never saw.
	if (GetDownloadState(AssetId, Format) != EEditorAssetDownloadState::Downloading)
	{
		return;
	}

	if (!bSuccess)
	{
		FinishDownload(AssetId, Format, FString(), false, FString::Printf(
			TEXT("asset %llu: get_blob_download_url procedure call failed (no reply)."), AssetId));
		return;
	}

	// Unwrap the module's {success, data:{url}} envelope — the same shape bevy's
	// presign::parse_envelope and the launcher's presign_blob_url decode. The envelope is
	// NOT the URL; handing the raw string to the HTTP GET would fetch a bogus path.
	FString EnvelopeError;
	const FString Url = ParseBlobPresignUrlEnvelope(Result, EnvelopeError);

	if (Url.IsEmpty())
	{
		FinishDownload(AssetId, Format, FString(), false, FString::Printf(
			TEXT("asset %llu: get_blob_download_url returned no URL%s%s."),
			AssetId,
			EnvelopeError.IsEmpty() ? TEXT("") : TEXT(": "),
			*EnvelopeError));
		return;
	}

	UE_LOG(LogTurboTwinAssetImport, Log, TEXT("DownloadRendition(%llu, %s): on-demand presign resolved — downloading from blob storage."), AssetId, *Format);
	// The presigned SAS is short-lived (~15 min) but used immediately; StartHttpDownload
	// reports a 403 as "SAS rejected or expired" if it ever raced the expiry.
	StartHttpDownload(AssetId, Format, Url, Filename, Hash, ExpectedSize);
}

FString UTurboTwinAssetImportSubsystem::ResolveCachePath(uint64 AssetId, const FString& Format, const FString& Hash, const FString& Filename, bool bQuietHashFallback) const
{
	// Content-addressed by BLAKE3 hash (SAS-rotation-proof, and a new version can never
	// alias an old download). Extension taken from the source filename, defaulting to the
	// rendition format itself (generalized from AssetMountSubsystem::ResolveCachePath's
	// hardcoded "pak" default).
	FString Ext = FPaths::GetExtension(Filename); // no leading dot
	if (Ext.IsEmpty())
	{
		Ext = Format;
	}

	FString Leaf;
	if (Hash.IsEmpty())
	{
		// No hash on the AssetFile row (pre-hash upload): fall back to the filename leaf.
		// The existence check no longer verifies anything in this case — say so loudly
		// rather than silently serving stale bytes (quiet for per-row state checks, which
		// would repeat the warning on every UI refresh).
		if (!bQuietHashFallback)
		{
			UE_LOG(LogTurboTwinAssetImport, Warning,
				TEXT("asset %llu: rendition file's hash is empty — falling back to a filename-keyed cache leaf. "
				     "A re-published version with this same filename will NOT be re-downloaded."),
				AssetId);
		}
		Leaf = Filename;
	}
	else
	{
		Leaf = FString::Printf(TEXT("%s.%s"), *Hash, *Ext);
	}

	FString Full = FPaths::Combine(GetAssetCacheDir(AssetId), Leaf);
	Full.ReplaceInline(TEXT("\\"), TEXT("/"));
	return Full;
}

void UTurboTwinAssetImportSubsystem::PruneCacheSiblings(uint64 AssetId, const FString& Format, const FString& KeepPath) const
{
	const FString Dir = FPaths::GetPath(KeepPath);
	const FString Keep = FPaths::GetCleanFilename(KeepPath);

	// Scoped to the KEPT file's real extension — the format label ("usd") often differs from
	// the container extension (.usdc), so filtering by the label never matched the actual
	// stale leaves. Keying on KeepPath's own extension evicts true siblings of the same
	// rendition without ever touching another rendition's differently-typed cache leaf.
	const FString KeepExt = FPaths::GetExtension(Keep);
	TArray<FString> Found;
	IFileManager::Get().FindFiles(Found, *Dir, *KeepExt);

	for (const FString& Leaf : Found)
	{
		if (Leaf.Equals(Keep, ESearchCase::IgnoreCase))
		{
			continue;
		}
		const FString Victim = Dir / Leaf;
		if (IFileManager::Get().Delete(*Victim, /*RequireExists=*/false, /*EvenReadOnly=*/false, /*Quiet=*/true))
		{
			UE_LOG(LogTurboTwinAssetImport, Log, TEXT("asset %llu: evicted superseded cache entry %s."), AssetId, *Leaf);
		}
		else
		{
			UE_LOG(LogTurboTwinAssetImport, Verbose, TEXT("asset %llu: could not evict %s (still open?) — leaving it."), AssetId, *Leaf);
		}
	}
}

void UTurboTwinAssetImportSubsystem::FinishDownload(uint64 AssetId, const FString& Format, const FString& CachePath, bool bOk, const FString& Error)
{
	if (!CachePath.IsEmpty())
	{
		InFlight.Remove(CachePath);
	}

	// Set when this call is about to hand off to StartImport — gates the SyncAll advance below
	// (design note: the chain must wait for the import to finish, not just the download; see
	// FinishImport, which is what actually calls StartNextSyncDownload in that case).
	bool bWillImport = false;
	// Consumed on every outcome: a failed forced download must not force the next plain one.
	const bool bForceImport = ForceImportKeys.Remove(MakeAssetFormatKey(AssetId, Format.ToLower())) > 0;

	TMap<FString, FEditorDownloadStateEntry>& PerAssetStates = DownloadStates.FindOrAdd(AssetId);
	if (bOk)
	{
		// Drop the tracked entry so subsequent State reads fall through to the cache-file-
		// presence check (Downloaded/Imported) — no separate "Downloaded" bookkeeping to go stale.
		PerAssetStates.Remove(Format);
		DownloadProgress.Add(AssetId, 1.0f);
		UE_LOG(LogTurboTwinAssetImport, Log, TEXT("DownloadRendition(%llu, %s): complete -> %s"), AssetId, *Format, *CachePath);

		// Decision 1: download -> import automatically. Also covers the cache-hit path (this
		// function is FinishDownload's single completion point for both routes) and the
		// "cache-hit downloads also import if provenance says not-yet-imported" case, since
		// the record is re-read on every call rather than trusting a prior run.
		//
		// Deliberately NOT IsAlreadyImported (which answers "is the record's own leaf still
		// cached", for state display): the gate here must ask whether THIS exact downloaded
		// content was imported — @p CachePath is ResolveCachePath's authoritative {hash}.{ext}
		// for the version just fetched — so a new version still re-imports even if the record's
		// previous leaf survived pruning (e.g. locked by an open USD stage). The row's
		// Reimport action (bForceImport) imports regardless: same content, new import code
		// or settings.
		const UTurboTwinImportSettings* Settings = UTurboTwinImportSettings::Get();
		FString RecordHash;
		const bool bThisContentImported = FindImportRecord(AssetId, Format, RecordHash)
			&& !RecordHash.IsEmpty()
			&& RecordHash == FPaths::GetBaseFilename(CachePath);
		// A project without the LiDAR plugin has no point cloud importer: the file stops at
		// Downloaded, and the row's Import button lands here and only logs this.
		if (IsPointCloudFormat(Format.ToLower()) && !TurboTwinPointCloudImport::IsAvailable())
		{
			UE_LOG(LogTurboTwinAssetImport, Warning,
				TEXT("DownloadRendition(%llu, %s): keeping the file at %s. Enable the LidarPointCloud plugin in this project to import it."),
				AssetId, *Format, *CachePath);
		}
		else if (Settings && Settings->bAutoImportAfterDownload && (!bThisContentImported || bForceImport))
		{
			bWillImport = true;
			// Multi-file versions: stage the version's full file set (real filenames, texture
			// siblings) first — this always ends in StartImport, so the SyncAll chain
			// advance still lands in FinishImport.
			EnsureVersionFilesThenImport(AssetId, Format, CachePath);
		}
		else if (bThisContentImported)
		{
			UE_LOG(LogTurboTwinAssetImport, Log,
				TEXT("DownloadRendition(%llu, %s): this content is already imported — not importing again (the row's Reimport action forces it)."),
				AssetId, *Format);
		}
	}
	else
	{
		FEditorDownloadStateEntry& Entry = PerAssetStates.FindOrAdd(Format);
		Entry.State = EEditorAssetDownloadState::Error;
		Entry.Error = Error;
		UE_LOG(LogTurboTwinAssetImport, Warning, TEXT("DownloadRendition(%llu, %s): failed — %s"), AssetId, *Format, *Error);
	}

	MarkDataChanged();

	// SyncAll chaining: if this (AssetId, Format) was the head of an active sync queue,
	// start the next one regardless of outcome — one bad asset shouldn't stall the batch. NOT
	// when an import was just kicked off: FinishImport owns advancing the chain in that case.
	// Deferred rather than a direct StartNextSyncDownload() call: a cache-hit
	// download resolves synchronously right here, so a direct call would recurse the whole
	// download (->import) cycle inline once per queued item on an all-cached Sync All; see
	// DeferStartNextSyncDownload's doc.
	if (!bWillImport && bSyncActive && AssetId == SyncCurrentAssetId && Format == SyncFormat)
	{
		DeferStartNextSyncDownload();
	}
}

// ─────────────────────────────────────────────────────────────────────────
// version-file staging: real-filename siblings for import.
// ─────────────────────────────────────────────────────────────────────────

FString UTurboTwinAssetImportSubsystem::PrimaryFilenameForVersion(uint64 VersionId) const
{
	UTTaDbConnection* Conn = FSTDBHelperUtilities::GetAssetConnection();
	if (VersionId == 0 || !Conn || !Conn->Db || !Conn->Db->MyAssetFile)
	{
		return FString();
	}
	for (const FTTaAssetFileType& File : Conn->Db->MyAssetFile->Iter())
	{
		if (File.VersionId == VersionId && File.IsPrimary)
		{
			return File.Filename;
		}
	}
	return FString();
}

void UTurboTwinAssetImportSubsystem::EnsureVersionFilesThenImport(uint64 AssetId, const FString& Format, const FString& CachePath)
{
	// A point cloud version's other files are coarser copies of the same points, not sidecars the
	// importer reads, and the primary alone may be large. Nothing to stage.
	if (IsPointCloudFormat(Format.ToLower()))
	{
		StartImport(AssetId, Format, CachePath);
		return;
	}

	const FString Key = MakeAssetFormatKey(AssetId, Format);
	if (VersionStagings.Contains(Key))
	{
		// A staging for this pair is already running; it calls StartImport when it drains.
		return;
	}

	uint64 VersionId = 0;
	ResolveCurrentVersionId(AssetId, Format, VersionId);
	UTTaDbConnection* Conn = FSTDBHelperUtilities::GetAssetConnection();
	if (VersionId == 0 || !Conn || !Conn->Db || !Conn->Db->MyAssetFile)
	{
		StartImport(AssetId, Format, CachePath); // rows unavailable — old single-file behavior
		return;
	}

	const FString CacheDir = GetAssetCacheDir(AssetId);
	const FString StageDir = FPaths::Combine(CacheDir, FString::Printf(TEXT("v%llu"), VersionId));

	// Evict older versions' staging dirs. The primary leaf is content-addressed but the
	// real-filename siblings are not — the per-version dir IS the staleness guard, so a
	// republished version with a same-named, different-content texture never serves stale.
	{
		TArray<FString> Dirs;
		IFileManager::Get().FindFiles(Dirs, *(CacheDir / TEXT("v*")), /*Files=*/false, /*Directories=*/true);
		for (const FString& D : Dirs)
		{
			const FString Full = CacheDir / D;
			if (!Full.Equals(StageDir, ESearchCase::IgnoreCase))
			{
				IFileManager::Get().DeleteDirectory(*Full, /*RequireExists=*/false, /*Tree=*/true);
			}
		}
	}

	FString PrimaryFilename;
	FVersionFileStaging Staging;
	Staging.AssetId = AssetId;
	Staging.Format = Format;
	Staging.PrimaryCachePath = CachePath;
	Staging.StageDir = StageDir;
	for (const FTTaAssetFileType& File : Conn->Db->MyAssetFile->Iter())
	{
		if (File.VersionId != VersionId)
		{
			continue;
		}
		if (File.IsPrimary)
		{
			PrimaryFilename = File.Filename;
			continue;
		}
		if (File.ChunkCount > 0)
		{
			UE_LOG(LogTurboTwinAssetImport, Warning,
				TEXT("asset %llu: version %llu file %s is chunked — version-file staging only handles whole-file siblings, skipped."),
				AssetId, VersionId, *File.Filename);
			continue;
		}
		if (FPaths::FileExists(StageDir / File.Filename))
		{
			continue; // already staged (per-version dir, so existence is enough)
		}
		FPendingVersionFile Pending;
		Pending.Filename = File.Filename;
		Pending.DownloadUrl = File.DownloadUrl.bHasValue ? File.DownloadUrl.Value : FString();
		Pending.BlobPath = File.BlobPath;
		Pending.SizeBytes = static_cast<int64>(File.SizeBytes);
		Staging.Pending.Add(MoveTemp(Pending));
	}

	if (PrimaryFilename.IsEmpty())
	{
		StartImport(AssetId, Format, CachePath); // no primary flag on the rows — nothing to stage
		return;
	}

	// Stage the primary under its real filename: relative texture refs resolve against the
	// source file's directory, and Interchange names the imported assets after the file —
	// so the mesh gets the human name instead of the content-address hash.
	IFileManager::Get().MakeDirectory(*StageDir, /*Tree=*/true);
	const FString StagedPrimary = StageDir / PrimaryFilename;
	if (IFileManager::Get().Copy(*StagedPrimary, *CachePath, /*Replace=*/true) != COPY_OK)
	{
		UE_LOG(LogTurboTwinAssetImport, Warning,
			TEXT("asset %llu: could not stage primary %s -> %s — importing the content-addressed leaf directly."),
			AssetId, *CachePath, *StagedPrimary);
		StartImport(AssetId, Format, CachePath);
		return;
	}

	if (Staging.Pending.Num() == 0)
	{
		StartImport(AssetId, Format, CachePath);
		return;
	}

	UE_LOG(LogTurboTwinAssetImport, Log,
		TEXT("asset %llu: staging %d version file(s) alongside %s before import."),
		AssetId, Staging.Pending.Num(), *PrimaryFilename);
	VersionStagings.Add(Key, MoveTemp(Staging));
	FetchNextVersionFile(Key);
}

void UTurboTwinAssetImportSubsystem::FetchNextVersionFile(const FString& Key)
{
	FVersionFileStaging* Staging = VersionStagings.Find(Key);
	if (!Staging)
	{
		return; // torn down / superseded
	}
	if (Staging->Pending.Num() == 0)
	{
		const uint64 AssetId = Staging->AssetId;
		const FString Format = Staging->Format;
		const FString Primary = Staging->PrimaryCachePath;
		VersionStagings.Remove(Key);
		StartImport(AssetId, Format, Primary);
		return;
	}

	const FPendingVersionFile Next = Staging->Pending.Pop();
	if (!Next.DownloadUrl.IsEmpty())
	{
		DownloadVersionFile(Key, Next.Filename, Next.DownloadUrl, Next.SizeBytes);
		return;
	}
	if (Next.BlobPath.IsEmpty())
	{
		UE_LOG(LogTurboTwinAssetImport, Warning,
			TEXT("version-file staging: %s has neither download_url nor blob_path — skipped."), *Next.Filename);
		FetchNextVersionFile(Key);
		return;
	}

	// Broker upload (no stored URL): mint an on-demand read presign, same as the primary path.
	UTTaDbConnection* Conn = FSTDBHelperUtilities::GetAssetConnection();
	if (!Conn || !Conn->Procedures)
	{
		UE_LOG(LogTurboTwinAssetImport, Warning,
			TEXT("version-file staging: no asset-module connection to presign %s — skipped."), *Next.Filename);
		FetchNextVersionFile(Key);
		return;
	}
	UTurboTwinEditorPresignWaiter* Waiter = NewObject<UTurboTwinEditorPresignWaiter>(this);
	Waiter->Owner = this;
	Waiter->VersionFileKey = Key;
	Waiter->Filename = Next.Filename;
	Waiter->ExpectedSize = Next.SizeBytes;
	// Keyed by staging key + filename: never collides with a primary presign ("{asset}:{format}")
	// and sibling presigns are sequential, so one waiter per staging at a time.
	const FString WaiterKey = Key + TEXT("|") + Next.Filename;
	PresignWaiters.Add(WaiterKey, Waiter);
	FTTaOnGetBlobDownloadUrlComplete Callback;
	Callback.BindDynamic(Waiter, &UTurboTwinEditorPresignWaiter::OnComplete);
	Conn->Procedures->GetBlobDownloadUrl(Next.BlobPath, Callback);

	// Reply timeout, mirroring PresignAndDownload's: a socket drop mid-call eats the
	// callback, which would otherwise stall the staging chain (and the whole SyncAll
	// behind it) forever. Timeout = skip this sibling, keep the chain moving; a late
	// reply no-ops via the Remove-count guard in HandleVersionFilePresignResult.
	{
		TWeakObjectPtr<UTurboTwinAssetImportSubsystem> Self(this);
		TWeakObjectPtr<UTurboTwinEditorPresignWaiter> WaiterWeak(Waiter);
		const FString KeyCopy = Key;
		const FString FilenameCopy = Next.Filename;
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda(
			[Self, WaiterWeak, WaiterKey, KeyCopy, FilenameCopy](float) -> bool
			{
				UTurboTwinAssetImportSubsystem* S = Self.Get();
				if (S && WaiterWeak.IsValid() && S->PresignWaiters.FindRef(WaiterKey) == WaiterWeak.Get())
				{
					S->PresignWaiters.Remove(WaiterKey);
					UE_LOG(LogTurboTwinAssetImport, Warning,
						TEXT("version-file staging: presign for %s never replied within %.0fs — skipped."),
						*FilenameCopy, PresignReplyTimeoutSeconds);
					S->FetchNextVersionFile(KeyCopy);
				}
				return false; // one-shot
			}), PresignReplyTimeoutSeconds);
	}
}

void UTurboTwinAssetImportSubsystem::HandleVersionFilePresignResult(const FString& Key, const FString& Filename, int64 ExpectedSize, const FString& Result, bool bSuccess)
{
	// Remove-count guard: 0 removed means the reply-timeout already gave up on this waiter
	// and advanced the chain — acting on the late reply too would double-advance it.
	if (PresignWaiters.Remove(Key + TEXT("|") + Filename) == 0)
	{
		return;
	}
	if (!VersionStagings.Contains(Key))
	{
		return; // torn down / superseded
	}
	FString EnvelopeError;
	const FString Url = bSuccess ? ParseBlobPresignUrlEnvelope(Result, EnvelopeError) : FString();
	if (Url.IsEmpty())
	{
		UE_LOG(LogTurboTwinAssetImport, Warning,
			TEXT("version-file staging: presign for %s failed (%s) — skipped."),
			*Filename, EnvelopeError.IsEmpty() ? TEXT("no reply / no URL") : *EnvelopeError);
		FetchNextVersionFile(Key);
		return;
	}
	DownloadVersionFile(Key, Filename, Url, ExpectedSize);
}

void UTurboTwinAssetImportSubsystem::DownloadVersionFile(const FString& Key, const FString& Filename, const FString& Url, int64 ExpectedSize)
{
	FHttpModule& Http = FHttpModule::Get();
	const TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Req = Http.CreateRequest();
	Req->SetVerb(TEXT("GET"));
	Req->SetURL(Url);
	Req->SetTimeout(600.0f); // 16K textures are primary-sized — same headroom

	TWeakObjectPtr<UTurboTwinAssetImportSubsystem> Self(this);
	Req->OnProcessRequestComplete().BindLambda(
		[Self, Key, Filename, ExpectedSize](FHttpRequestPtr, FHttpResponsePtr Response, bool bSuccess)
		{
			if (!Self.IsValid())
			{
				return;
			}
			UTurboTwinAssetImportSubsystem* SelfPtr = Self.Get();
			const FVersionFileStaging* Staging = SelfPtr->VersionStagings.Find(Key);
			if (!Staging)
			{
				return; // torn down / superseded
			}
			bool bOk = bSuccess && Response.IsValid()
				&& Response->GetResponseCode() >= 200 && Response->GetResponseCode() < 300
				&& (ExpectedSize <= 0 || Response->GetContent().Num() == ExpectedSize);
			if (bOk)
			{
				// Same atomic .tmp -> rename idiom as the primary path: a present staged
				// file can never be a truncated partial.
				const FString Target = Staging->StageDir / Filename;
				const FString TmpPath = Target + TEXT(".tmp");
				bOk = FFileHelper::SaveArrayToFile(Response->GetContent(), *TmpPath)
					&& IFileManager::Get().Move(*Target, *TmpPath, /*Replace=*/true);
				if (!bOk)
				{
					IFileManager::Get().Delete(*TmpPath, /*RequireExists=*/false);
				}
			}
			if (!bOk)
			{
				// Warn-and-continue: the mesh still imports (matching the old zero-sibling
				// behavior); a missing texture degrades the material, not the import.
				UE_LOG(LogTurboTwinAssetImport, Warning,
					TEXT("version-file staging: download of %s failed (HTTP %d) — skipped."),
					*Filename, Response.IsValid() ? Response->GetResponseCode() : -1);
			}
			SelfPtr->FetchNextVersionFile(Key);
		});
	UE_LOG(LogTurboTwinAssetImport, Log, TEXT("version-file staging: downloading %s."), *Filename);
	Req->ProcessRequest();
}

// ─────────────────────────────────────────────────────────────────────────
// import engine (GLB/FBX via Interchange) + download->import chain + provenance.
// ─────────────────────────────────────────────────────────────────────────

void UTurboTwinAssetImportSubsystem::StartImport(uint64 AssetId, const FString& Format, const FString& CachedFilePath)
{
	const FString LowerFormat = Format.ToLower();

	// Re-entrancy guard: DownloadRendition's Downloading/Importing
	// check is the PRIMARY gate against a second concurrent import for the same pair — this is
	// defense-in-depth for callers that reach StartImport directly (FinishDownload's
	// auto-import hop) without going through that check.
	if (ImportPipelines.Contains(MakeAssetFormatKey(AssetId, LowerFormat))
		|| GetDownloadState(AssetId, LowerFormat) == EEditorAssetDownloadState::Importing)
	{
		UE_LOG(LogTurboTwinAssetImport, Verbose, TEXT("StartImport(%llu, %s): already importing — ignored."), AssetId, *LowerFormat);
		return;
	}

	FEditorDownloadStateEntry& Entry = DownloadStates.FindOrAdd(AssetId).FindOrAdd(LowerFormat);
	Entry.State = EEditorAssetDownloadState::Importing;
	Entry.Error.Empty();
	MarkDataChanged();

	uint64 VersionId = 0;
	uint64 RenditionId = 0;
	ResolveCurrentVersionId(AssetId, LowerFormat, VersionId, &RenditionId); // best-effort; 0 (unresolved) is still a usable provenance value for either

	// Resolved ONCE here and threaded through to every FinishImport call below (GLB's captured
	// lambda / USD's synchronous call site) rather than re-derived there: a
	// my_asset.Name change between here and import completion must not let the provenance
	// record land under a different slug folder than the one the objects actually imported into.
	const FString DestPath = ResolveDestinationPath(AssetId);
	// Identity guard: the slug carries a PER-MODULE id
	// while the Content folder is org-agnostic, so a same-named asset from another org can
	// resolve to this exact folder. Interchange would overwrite that org's meshes and the
	// record (hand-tuned materials included). Refuse; delete-and-reimport is the exit.
	{
		FString OwnerModule, OwnerName;
		if (FindForeignImportRecord(DestPath, OwnerModule, OwnerName))
		{
			FinishImport(AssetId, LowerFormat, CachedFilePath, DestPath, VersionId, RenditionId, false,
				FString::Printf(TEXT("import folder %s belongs to asset module '%s' (imported there as '%s'); refusing to overwrite it while connected to '%s'. Delete that folder to import here."),
					*DestPath, *OwnerModule, *OwnerName, *FSpacetimeConnectionParams::GetAssetModuleName()),
				TArray<UObject*>());
			return;
		}
	}
	// A mounted published pak of this same asset must not swallow the import's saves —
	// see ReclaimImportDestinationFromPakMount's doc for the failure this closes.
	ReclaimImportDestinationFromPakMount(DestPath);

	// Multi-file versions: prefer the real-filename staged copy when EnsureVersionFilesThenImport
	// put one next to the version's texture siblings — relative refs resolve against the
	// source file's directory, and Interchange names the imported assets after the file.
	// Provenance (FinishImport / the record) keeps the content-addressed CachedFilePath.
	FString ImportSourcePath = CachedFilePath;
	if (VersionId != 0)
	{
		const FString PrimaryFilename = PrimaryFilenameForVersion(VersionId);
		const FString StagedPrimary = FPaths::Combine(GetAssetCacheDir(AssetId), FString::Printf(TEXT("v%llu"), VersionId), PrimaryFilename);
		if (!PrimaryFilename.IsEmpty() && FPaths::FileExists(StagedPrimary))
		{
			ImportSourcePath = StagedPrimary;
		}
	}

	if (IsUsdFamilyFormat(LowerFormat))
	{
		// kind=component on the root prim + stock collapse importer
		// section. Synchronous (unlike the GLB branch below) — StartUsdImport calls FinishImport
		// itself (success or failure) before returning.
		StartUsdImport(AssetId, LowerFormat, CachedFilePath, DestPath, VersionId, RenditionId);
		return;
	}

	if (IsPointCloudFormat(LowerFormat))
	{
		// Synchronous, like the USD branch. Reads the content-addressed leaf rather than a staged
		// copy: the plugin hands LAZ paths to LASzip as ANSI, and the hash name is always ASCII.
		FString ImportError;
		UObject* Cloud = TurboTwinPointCloudImport::ImportFile(CachedFilePath, DestPath, ImportError);
		TArray<UObject*> Objects;
		if (Cloud)
		{
			Objects.Add(Cloud);
		}
		FinishImport(AssetId, LowerFormat, CachedFilePath, DestPath, VersionId, RenditionId, Cloud != nullptr,
			FString::Printf(TEXT("asset %llu: %s"), AssetId, *ImportError), Objects);
		return;
	}

	// glb and fbx both go through Interchange below — ImportAssetAsync dispatches to the
	// right translator by file extension (the FBX translator ships in the engine's
	// default-enabled Interchange plugin).
	if (LowerFormat != TEXT("glb") && LowerFormat != TEXT("fbx"))
	{
		FinishImport(AssetId, LowerFormat, CachedFilePath, DestPath, VersionId, RenditionId, false,
			FString::Printf(TEXT("asset %llu: import not supported for rendition format '%s'."), AssetId, *LowerFormat),
			TArray<UObject*>());
		return;
	}

	UTurboTwinImportSettings* Settings = UTurboTwinImportSettings::Get();
	if (!Settings)
	{
		FinishImport(AssetId, LowerFormat, CachedFilePath, DestPath, VersionId, RenditionId, false,
			TEXT("UTurboTwinImportSettings::Get() returned null (CDO unavailable)."), TArray<UObject*>());
		return;
	}

	// The generic pipeline, keeping the glTF clip names (UTurboTwinGlbImportPipeline). Its
	// constructor already creates MeshPipeline/MaterialPipeline as instanced subobjects
	// (InterchangeGenericAssetsPipeline.cpp:71-82) — just dial the three settings-driven
	// knobs on top of the defaults.
	UInterchangeGenericAssetsPipeline* Pipeline = NewObject<UTurboTwinGlbImportPipeline>(GetTransientPackage(), NAME_None, RF_Transient);
	if (!Pipeline || !Pipeline->MeshPipeline || !Pipeline->MaterialPipeline)
	{
		FinishImport(AssetId, LowerFormat, CachedFilePath, DestPath, VersionId, RenditionId, false,
			TEXT("failed to construct the Interchange generic-assets pipeline (engine misconfigured?)."), TArray<UObject*>());
		return;
	}
#if UE_VERSION_OLDER_THAN(5, 8, 0)
	Pipeline->MeshPipeline->bCombineStaticMeshes = Settings->bGlbCombineStaticMeshes;
#else
	// 5.8 replaced the bool with EInterchangeCombineStaticMeshesBehavior
	Pipeline->MeshPipeline->CombineStaticMeshesBehavior = Settings->bGlbCombineStaticMeshes
		? EInterchangeCombineStaticMeshesBehavior::All
		: EInterchangeCombineStaticMeshesBehavior::DoNotCombine;
#endif
	Pipeline->MeshPipeline->bBuildNanite = Settings->bGlbBuildNanite;
	Pipeline->MaterialPipeline->bImportMaterials = Settings->bGlbImportMaterials;
	// Force full UMaterials, never MaterialInstanceConstants. An instance parented outside
	// the import folder is FATAL to pak export: BuildPakFileList packs only the slug folder,
	// so the parent is dropped, and it is absent from the packaged app too (nothing else
	// references it) — the instance then has no shader map to fall back on and renders as
	// the default grey. A generated full material is self-contained by comparison; the
	// engine MaterialFunctions it references are compile-time and inline into its baked
	// shader map. A real case: a terrain fbx imported here produced its road/pit materials
	// as instances of /InterchangeAssets/Materials/FBXLegacyPhongSurfaceMaterial and shipped
	// grey in the packaged app, while the SAME fbx drag-dropped through the project's default
	// pipeline stack produced full materials — the same "overridden stack diverges from the
	// editor's own" class of bug as the NPOT note below.
	Pipeline->MaterialPipeline->MaterialImport = EInterchangeMaterialImportOption::ImportAsMaterials;
	// The CDO defaults this to false, and the drop is SILENT in automated mode: an NPOT
	// texture (e.g. a 16971x16971 terrain bake) lands as an empty no-source texture
	// ("contains no miplevels") while power-of-two siblings from the same file import fine.
	// Interactive drag-drop imports allow NPOT via the project's default pipeline stack, so
	// mirror that here rather than quietly diverging from what the editor itself does.
	if (Pipeline->MaterialPipeline->TexturePipeline)
	{
		Pipeline->MaterialPipeline->TexturePipeline->bAllowNonPowerOfTwo = true;
	}

	// Root the pipeline for the duration of the async import (design note in the header):
	// ImportAssetAsync resolves OverridePipelines via UE::Interchange::GeneratePipelineInstance,
	// which DUPLICATES each soft path's referenced object — including a transient one,
	// addressed as "/Engine/Transient.<name>" — from wherever it currently lives in memory.
	// Holding it here via the UPROPERTY map (mirroring PresignWaiters) keeps it reachable
	// across that resolve, which can happen on a later frame/task than this call.
	const FString Key = MakeAssetFormatKey(AssetId, LowerFormat);
	ImportPipelines.Add(Key, Pipeline);

	UInterchangeSourceData* SourceData = UInterchangeManager::CreateSourceData(ImportSourcePath);
	if (!SourceData)
	{
		ImportPipelines.Remove(Key);
		FinishImport(AssetId, LowerFormat, CachedFilePath, DestPath, VersionId, RenditionId, false,
			FString::Printf(TEXT("asset %llu: failed to create Interchange source data for %s."), AssetId, *ImportSourcePath),
			TArray<UObject*>());
		return;
	}

	FImportAssetParameters Params;
	Params.bIsAutomated = true;
	Params.OverridePipelines.Add(FSoftObjectPath(Pipeline));
	for (const FSoftObjectPath& UserPipeline : Settings->GlbUserPipelines)
	{
		// User-authored hooks are appended AFTER our configured default pipeline.
		if (!UserPipeline.IsNull())
		{
			Params.OverridePipelines.Add(UserPipeline);
		}
	}

	TWeakObjectPtr<UTurboTwinAssetImportSubsystem> Self(this);
	const uint64 AssetIdCopy = AssetId;
	const FString FormatCopy = LowerFormat;
	const FString CachePathCopy = CachedFilePath;
	const FString DestPathCopy = DestPath;
	const uint64 VersionIdCopy = VersionId;
	const uint64 RenditionIdCopy = RenditionId;

	Params.OnAssetsImportDoneNative.BindLambda(
		[Self, AssetIdCopy, FormatCopy, CachePathCopy, DestPathCopy, VersionIdCopy, RenditionIdCopy](const TArray<UObject*>& ImportedObjects)
		{
			if (!Self.IsValid())
			{
				return; // subsystem torn down — see Deinitialize's ImportPipelines comment
			}
			UTurboTwinAssetImportSubsystem* SelfPtr = Self.Get();
			if (ImportedObjects.Num() == 0)
			{
				SelfPtr->FinishImport(AssetIdCopy, FormatCopy, CachePathCopy, DestPathCopy, VersionIdCopy, RenditionIdCopy, false,
					FString::Printf(TEXT("asset %llu: Interchange import produced no assets."), AssetIdCopy),
					ImportedObjects);
				return;
			}
			SelfPtr->FinishImport(AssetIdCopy, FormatCopy, CachePathCopy, DestPathCopy, VersionIdCopy, RenditionIdCopy, true, FString(), ImportedObjects);
		});

	UE_LOG(LogTurboTwinAssetImport, Log, TEXT("asset %llu: starting Interchange import (%s) -> %s"), AssetId, *LowerFormat, *DestPath);
	// Discarding the returned FAssetImportResultRef is the documented pattern —
	// UInterchangeManager::ScriptedImportAssetAsync does the same (InterchangeManager.cpp:1727-
	// 1731): the manager's own task graph keeps the import alive independent of this ref, and
	// OnAssetsImportDoneNative above is the completion signal this function relies on.
	UInterchangeManager::GetInterchangeManager().ImportAssetAsync(DestPath, SourceData, Params);
}

// ─────────────────────────────────────────────────────────────────────────
// import engine (USD via a kind=component root prim + stock collapse importer).
// ─────────────────────────────────────────────────────────────────────────

void UTurboTwinAssetImportSubsystem::StartUsdImport(uint64 AssetId, const FString& Format, const FString& CachedFilePath, const FString& DestPath, uint64 VersionId, uint64 RenditionId)
{
#if WITH_USD_EDITOR_SUPPORT
	UTurboTwinImportSettings* Settings = UTurboTwinImportSettings::Get();
	if (!Settings)
	{
		FinishImport(AssetId, Format, CachedFilePath, DestPath, VersionId, RenditionId, false,
			TEXT("UTurboTwinImportSettings::Get() returned null (CDO unavailable)."), TArray<UObject*>());
		return;
	}

	// Cache integrity: never write the kind into the content-addressed cache file in
	// place. Copy it to a Staging/{hash}.{ext} sibling first and edit/save/import THAT.
	const FString StagingDir = FPaths::Combine(FPaths::GetPath(CachedFilePath), TEXT("Staging"));
	const FString StagedPath = FPaths::Combine(StagingDir, FPaths::GetCleanFilename(CachedFilePath));
	IFileManager::Get().MakeDirectory(*StagingDir, /*Tree=*/true);
	if (IFileManager::Get().Copy(*StagedPath, *CachedFilePath, /*Replace=*/true) != COPY_OK)
	{
		FinishImport(AssetId, Format, CachedFilePath, DestPath, VersionId, RenditionId, false,
			FString::Printf(TEXT("asset %llu: failed to copy %s to staging path %s."), AssetId, *CachedFilePath, *StagedPath),
			TArray<UObject*>());
		return;
	}

	// Open the staged copy directly (never the cache file), outside the stage cache and
	// force-reloaded from disk — a stale in-memory layer from an earlier attempt at this same
	// staged path can never leak into this run.
	UE::FUsdStage Stage = UnrealUSDWrapper::OpenStage(
		*StagedPath, EUsdInitialLoadSet::LoadAll, /*bUseStageCache*/false, /*bForceReloadLayersFromDisk*/true);
	if (!Stage)
	{
		FinishImport(AssetId, Format, CachedFilePath, DestPath, VersionId, RenditionId, false,
			FString::Printf(TEXT("asset %llu: UnrealUSDWrapper::OpenStage failed for %s."), AssetId, *StagedPath),
			TArray<UObject*>());
		return;
	}

	if (Settings->bUsdCombineViaKindStamp)
	{
		// Root prim: GetDefaultPrim() when authored, else the first child of the pseudo-root
		//. Unkinded descendants collapse under a kinded parent automatically
		// via the USD.CollapsePrimsWithoutKind cvar (default true), so stamping only the root
		// prim is sufficient — no subtree walk needed.
		UE::FUsdPrim TargetPrim = Stage.GetDefaultPrim();
		if (!TargetPrim)
		{
			const TArray<UE::FUsdPrim> RootChildren = Stage.GetPseudoRoot().GetChildren();
			if (RootChildren.Num() > 0)
			{
				TargetPrim = RootChildren[0];
			}
		}

		if (!TargetPrim)
		{
			FinishImport(AssetId, Format, CachedFilePath, DestPath, VersionId, RenditionId, false,
				FString::Printf(TEXT("asset %llu: staged USD stage %s has no default prim or root child to set kind=component on."), AssetId, *StagedPath),
				TArray<UObject*>());
			return;
		}

		// pxr-FREE kind write — build a Token-typed FConvertedVtValue holding
		// "component" and convert it into a wrapper FVtValue via UnrealToUsd::ConvertValue, then
		// FUsdPrim::SetMetadata writes it directly. No bUseRTTI, no pxr headers — same recipe
		// USDValueConversion.cpp itself uses for a single (non-array) token value.
		UsdUtils::FConvertedVtValue ConvertedKind;
		ConvertedKind.SourceType = UsdUtils::EUsdBasicDataTypes::Token;
		ConvertedKind.Entries = {{UsdUtils::FConvertedVtValueComponent(TInPlaceType<FString>(), TEXT("component"))}};

		UE::FVtValue KindValue;
		if (!UnrealToUsd::ConvertValue(ConvertedKind, KindValue) || !TargetPrim.SetMetadata(TEXT("kind"), KindValue))
		{
			FinishImport(AssetId, Format, CachedFilePath, DestPath, VersionId, RenditionId, false,
				FString::Printf(TEXT("asset %llu: failed to set kind=component on the root prim of %s."), AssetId, *StagedPath),
				TArray<UObject*>());
			return;
		}
	}

	// Persist the kind to the staged copy's OWN root layer. Export() would write a flattened
	// COPY somewhere else and leave the staged file untouched, so it must not be used here
	// — GetRootLayer().Save() is the only correct call.
	if (!Stage.GetRootLayer().Save())
	{
		FinishImport(AssetId, Format, CachedFilePath, DestPath, VersionId, RenditionId, false,
			FString::Printf(TEXT("asset %llu: failed to save the staged USD layer %s."), AssetId, *StagedPath),
			TArray<UObject*>());
		return;
	}

	UUsdStageImportOptions* Options = NewObject<UUsdStageImportOptions>();
	if (!Options)
	{
		FinishImport(AssetId, Format, CachedFilePath, DestPath, VersionId, RenditionId, false,
			TEXT("failed to construct UUsdStageImportOptions (engine misconfigured?)."), TArray<UObject*>());
		return;
	}
	// Import the actors exactly as File->Import USD does. They are NOT the deliverable — they are
	// deleted immediately after StartImport reads the placements off them — but they are the only
	// place the engine puts a collapse root's own transform (descendant transforms get baked into
	// vertices; the root's does not). Importing asset-only dropped it, which is why any mesh whose
	// source prim carried an xformOp landed on the stage origin.
	Options->bImportActors = true;
	if (Settings->bUsdRenderPurposeOnly)
	{
		Options->PurposesToImport = static_cast<int32>(EUsdPurpose::Render); // skip the _0-duplicate proxy source
	}
	// else: leave the constructed default (Default|Proxy|Render|Guide) — imports proxies too.
	Options->NaniteTriangleThreshold = Settings->bUsdEnableNanite ? 1 : INT32_MAX;
	// bUsePrimKindsForCollapsing / KindsToCollapse / bMergeIdenticalMaterialSlots are the
	// engine's own CONSTRUCTOR defaults, but UUsdStageImportOptions is UCLASS(config=
	// EditorPerProjectUserSettings) and its PostEditChangeProperty calls SaveConfig() — so
	// NewObject<UUsdStageImportOptions>() actually inherits whatever a human last set in the
	// interactive File->Import USD dialog on this machine, not necessarily the constructor
	// values. Pin the three the combined-mesh contract depends on explicitly.
	// Collapsing must follow the combine setting, not just the root kind we write: source files that
	// AUTHOR a kind on their own root (some USD exporters write kind=component)
	// would otherwise collapse exactly as if combining were on, making the toggle a no-op.
	// Off therefore disables kind-collapsing entirely — the per-part behavior
	// USDToNaniteCommandlet ships (SetUsePrimKindsForCollapsing(false)), proven complete on
	// the same assets. Pinned explicitly either way: this options object is config-persisted
	// from the interactive File->Import USD dialog (see the comment above).
	Options->bUsePrimKindsForCollapsing = Settings->bUsdCombineViaKindStamp;
	// Group/Assembly belong in this set because the root kind alone is NOT sufficient on a
	// source that authors its own model hierarchy. A real-world source authored kind=group on
	// its /<root>/geo prim; with group outside the set the engine stops collapsing THERE, so
	// the root's stamped kind=component never gets to absorb the subtree — 12 static meshes
	// instead of 1. Worse, the one authored-kind child (a kind=component mesh under /geo) then
	// became its OWN collapse root, so its xformOp was consumed as that
	// root's transform and promptly discarded by bImportActors=false above: that mesh imported
	// ~800 m away from the rest of the area. Collapsing every container kind is what the
	// combined-single-mesh contract means, so the set is EVERY kind (31) — the same value the
	// stock File->Import dialog persists in EditorPerProjectUserSettings.ini, which is exactly
	// why importing this file by hand produced one correct mesh while this path produced 12.
	Options->KindsToCollapse = Settings->bUsdCombineViaKindStamp
		? static_cast<int32>(EUsdDefaultKind::Model | EUsdDefaultKind::Component
			| EUsdDefaultKind::Group | EUsdDefaultKind::Assembly | EUsdDefaultKind::Subcomponent)
		: 0;
	Options->bMergeIdenticalMaterialSlots = true;
	// Pinned for the same config-drift reason, and because the zero-init default (None) is
	// actively destructive: it makes the importer STRIP simple collision and set
	// bNeverNeedsCookedCollisionData on every mesh, so the runtime click-selection trace
	// (simple-collision-only) can never hit them — in the imported asset and in every pak
	// exported from it. ConvexHull mirrors AUsdStageActor's constructor default, i.e. what
	// USDToNanite-cooked paks always shipped with (one auto-fitted hull per mesh part).
	Options->FallbackCollisionType = Settings->bUsdGenerateCollision
		? EUsdCollisionType::ConvexHull
		: EUsdCollisionType::None;

	// DestPath is the caller's (StartImport's) already-resolved value, NOT re-derived here;
	// Slug is just its trailing path component (DestPath == Root/Slug, see
	// ResolveDestinationPath).
	const FString Slug = FPaths::GetCleanFilename(DestPath);

	FUsdStageImportContext Ctx;
	// Never reuse a stale/already-open stage for an on-disk file import — same precedent as
	// USDStageImportFactory.cpp / USDStageAssetImportFactory.cpp ("When importing from file we
	// don't want to use any opened stage"). Init() only opens a fresh stage from FilePath when
	// Ctx.Stage isn't already set, which holds here since Ctx just default-constructed.
	Ctx.bReadFromStageCache = false;
	if (!Ctx.Init(Slug, StagedPath, DestPath, RF_Public | RF_Standalone, /*bInIsAutomated*/true, /*bIsReimport*/false, /*bAllowActorImport*/true))
	{
		FinishImport(AssetId, Format, CachedFilePath, DestPath, VersionId, RenditionId, false,
			FString::Printf(TEXT("asset %llu: FUsdStageImportContext::Init failed for %s."), AssetId, *StagedPath),
			TArray<UObject*>());
		return;
	}
	Ctx.ImportOptions = Options;

	UE_LOG(LogTurboTwinAssetImport, Log, TEXT("asset %llu: starting USD import (%s, kind-stamped=%s) -> %s"),
		AssetId, *Format, Settings->bUsdCombineViaKindStamp ? TEXT("true") : TEXT("false"), *DestPath);

	// Factory-free import — synchronous, unlike the GLB branch's
	// ImportAssetAsync, so the result is harvested and FinishImport called directly below
	// rather than from a completion delegate.
	IUsdStageImporterModule::Get().GetImporter()->ImportFromFile(Ctx);

	// Harvest placements off the spawned hierarchy, then remove it so the output stays asset-only.
	// One entry per COMPONENT, not per mesh, so a mesh instanced by several prims keeps every
	// placement. With this recorded, an import splitting into N meshes is no longer destructive —
	// which is what made USD.MaxNumVerticesCollapsedMesh look load-bearing when it never was.
	PendingMeshPlacements.Reset();
	if (AActor* SceneActor = Ctx.SceneActor.Get())
	{
		const FTransform StageWorld = SceneActor->GetActorTransform();

		TArray<AActor*> HierarchyActors;
		SceneActor->GetAttachedActors(HierarchyActors, /*bResetArray*/true, /*bRecursivelyIncludeAttachedActors*/true);
		HierarchyActors.Add(SceneActor);

		for (AActor* Actor : HierarchyActors)
		{
			if (!Actor)
			{
				continue;
			}
			TArray<UStaticMeshComponent*> MeshComps;
			Actor->GetComponents(MeshComps);
			for (const UStaticMeshComponent* Comp : MeshComps)
			{
				UStaticMesh* CompMesh = Comp ? Comp->GetStaticMesh() : nullptr;
				if (!CompMesh)
				{
					continue;
				}
				FTurboTwinImportedMeshPlacement Placement;
				Placement.ObjectPath = CompMesh->GetPathName();
				Placement.RelativeTransform = Comp->GetComponentTransform().GetRelativeTransform(StageWorld);
				PendingMeshPlacements.Add(MoveTemp(Placement));
			}
		}

		UE_LOG(LogTurboTwinAssetImport, Log,
			TEXT("asset %llu: captured %d mesh placement(s) from %d imported actor(s); removing the hierarchy (asset-only output)."),
			AssetId, PendingMeshPlacements.Num(), HierarchyActors.Num());

		for (AActor* Actor : HierarchyActors)
		{
			if (Actor)
			{
				Actor->Destroy();
			}
		}
	}

	TArray<UObject*> ImportedObjects;
	ImportedObjects.Reserve(Ctx.ImportedAssets.Num());
	int32 StaticMeshCount = 0;
	for (const TObjectPtr<UObject>& Obj : Ctx.ImportedAssets)
	{
		if (!Obj)
		{
			continue;
		}
		ImportedObjects.Add(Obj.Get());
		if (Obj->IsA<UStaticMesh>())
		{
			++StaticMeshCount;
		}
	}

	if (ImportedObjects.Num() == 0)
	{
		FinishImport(AssetId, Format, CachedFilePath, DestPath, VersionId, RenditionId, false,
			FString::Printf(TEXT("asset %llu: USD stage import produced no assets."), AssetId),
			TArray<UObject*>());
		return;
	}

	// Warn, don't fail: known causes are authored kinds below the root (each collapses into
	// its own mesh), and a subtree above USD.MaxNumVerticesCollapsedMesh (default 5,000,000
	// verts — an engine budget, not a bug) importing per-part.
	if (Settings->bUsdCombineViaKindStamp && StaticMeshCount > 1)
	{
		UE_LOG(LogTurboTwinAssetImport, Warning,
			TEXT("asset %llu: USD combine-via-kind was requested but the import produced %d static meshes instead of 1 — ")
			TEXT("the file likely authors its own kinds below the root (each collapses separately), or a subtree exceeded the ")
			TEXT("USD.MaxNumVerticesCollapsedMesh budget (default 5,000,000 verts) and imported per-part."),
			AssetId, StaticMeshCount);
	}
	// The inverse failure is worse and SILENT in-engine: when a collapse root contains a mesh
	// prim the engine cannot convert (e.g. an authored EMPTY mesh — zero points), the engine's
	// RecursivelyCollapseChildMeshes aborts at that child and the combined mesh keeps only the
	// prims appended before it (AG_Mill: 53 of 542, with no log line anywhere). Until staging
	// scrubs such prims, a suspiciously-single-digit-object combine of a large file is the
	// symptom to look for.

	FinishImport(AssetId, Format, CachedFilePath, DestPath, VersionId, RenditionId, true, FString(), ImportedObjects);

#else // !WITH_USD_EDITOR_SUPPORT
	FinishImport(AssetId, Format, CachedFilePath, DestPath, VersionId, RenditionId, false,
		TEXT("editor built without USD support"), TArray<UObject*>());
#endif // WITH_USD_EDITOR_SUPPORT
}

namespace
{
	/** Cooked builds bake material USAGE flags: a material feeding a Nanite mesh without
	 *  bUsedWithNaniteMeshes fails the in-game Nanite material audit — the engine swaps in
	 *  the default material and the mesh renders its coarse FALLBACK geometry. Packaged
	 *  builds only: the editor compiles usage on demand, so everything looks right there,
	 *  which is exactly what makes this invisible until a packaged build. A real
	 *  case: an imported Nanite mesh rendered as its ~13% fallback in a packaged build
	 *  ("Material ... missing usage flag Nanite!" in its log). Set the flag on the root
	 *  UMaterial of every slot of every imported Nanite mesh BEFORE the prompt-free save
	 *  below bakes the packages the pak cook will read. Skeletal meshes need the same for
	 *  bUsedWithSkeletalMesh (and bUsedWithMorphTargets): without it every render-state
	 *  rebuild spams "Material with missing usage flag was applied to skeletal mesh" and a
	 *  cooked build draws the default material. */
	/** @param OutDirtied Receives a material instance this call changed, so the save pass
	 *  persists it even when the importer did not list it among the imported objects. */
	void EnsureMaterialUsage(UMaterialInterface* Interface, EMaterialUsage Usage, const UObject* Mesh, TArray<UObject*>& OutDirtied)
	{
		UMaterial* Mat = Interface ? Interface->GetMaterial() : nullptr;
		if (!Mat)
		{
			return;
		}
		// An instance whose root lives outside the project (engine or plugin content, such as
		// the USD importer's DisplayColor parent): the root flag only ever changes in memory,
		// since that package is never saved, and the cook subprocess starts without it. Set
		// the usage override on the instance instead; it is saved with the import and carries
		// its own shader map, so the pak no longer depends on the base's copy of the root.
		// Without it, every MI_DisplayColor from the USD path rendered the
		// default material in PIE and packaged builds although the root fix above ran.
		UMaterialInstance* Instance = Cast<UMaterialInstance>(Interface);
		if (Instance && !Mat->GetPathName().StartsWith(TEXT("/Game/")))
		{
			if (!Instance->GetUsageByFlag(Usage) && Instance->SetMaterialUsage(Usage))
			{
				OutDirtied.AddUnique(Instance);
				UE_LOG(LogTurboTwinAssetImport, Log,
					TEXT("EnsureMaterialUsage: set usage flag %d (EMaterialUsage) on instance %s (root %s is engine or plugin content; feeds mesh %s)."),
					static_cast<int32>(Usage), *Instance->GetName(), *Mat->GetPathName(), *Mesh->GetName());
			}
			return;
		}
		if (!Mat->GetUsageByFlag(Usage))
		{
			// Auto-sets the flag (bAutomaticallySetUsageInEditor) and dirties the
			// package, which the save pass below then persists.
			Mat->CheckMaterialUsage(Usage);
			UE_LOG(LogTurboTwinAssetImport, Log,
				TEXT("EnsureMaterialUsage: set usage flag %d (EMaterialUsage) on %s (feeds mesh %s)."),
				static_cast<int32>(Usage), *Mat->GetName(), *Mesh->GetName());
		}
	}

	/** Neither import path can turn Nanite on for skeletal meshes: Interchange's bBuildNanite
	 *  and USD's NaniteTriangleThreshold are static-mesh only in 5.8. So when the format's
	 *  Nanite setting is on, enable it here; the property-change notify rebuilds the render
	 *  data (Nanite included) before the save below. Runs before the material pass so the
	 *  Nanite usage flag also lands on skeletal materials. */
	void EnableSkeletalNanite(const TArray<UObject*>& Objects)
	{
		for (UObject* Obj : Objects)
		{
			USkeletalMesh* SkelMesh = Cast<USkeletalMesh>(Obj);
			if (!SkelMesh || SkelMesh->IsNaniteEnabled())
			{
				continue;
			}
			FMeshNaniteSettings NaniteSettings = SkelMesh->GetNaniteSettings();
			NaniteSettings.bEnabled = true;
			SkelMesh->PreEditChange(nullptr);
			SkelMesh->SetNaniteSettings(NaniteSettings);
			SkelMesh->NotifyNaniteSettingsChanged();
			SkelMesh->MarkPackageDirty();
			UE_LOG(LogTurboTwinAssetImport, Log, TEXT("EnableSkeletalNanite: enabled Nanite on skeletal mesh %s."), *SkelMesh->GetName());
		}
	}

	/** @param Objects The imported objects; material instances this pass changes are appended
	 *  so the save pass that follows persists them. */
	void EnsureImportedMaterialUsage(TArray<UObject*>& Objects)
	{
		TArray<UObject*> Dirtied;
		for (UObject* Obj : Objects)
		{
			if (UStaticMesh* Mesh = Cast<UStaticMesh>(Obj))
			{
				if (Mesh->GetNaniteSettings().bEnabled)
				{
					for (const FStaticMaterial& Slot : Mesh->GetStaticMaterials())
					{
						EnsureMaterialUsage(Slot.MaterialInterface, MATUSAGE_Nanite, Mesh, Dirtied);
					}
				}
			}
			else if (USkeletalMesh* SkelMesh = Cast<USkeletalMesh>(Obj))
			{
				const bool bHasMorphs = SkelMesh->GetMorphTargets().Num() > 0;
				const bool bNanite = SkelMesh->IsNaniteEnabled();
				for (const FSkeletalMaterial& Slot : SkelMesh->GetMaterials())
				{
					EnsureMaterialUsage(Slot.MaterialInterface, MATUSAGE_SkeletalMesh, SkelMesh, Dirtied);
					if (bHasMorphs)
					{
						EnsureMaterialUsage(Slot.MaterialInterface, MATUSAGE_MorphTargets, SkelMesh, Dirtied);
					}
					if (bNanite)
					{
						EnsureMaterialUsage(Slot.MaterialInterface, MATUSAGE_Nanite, SkelMesh, Dirtied);
					}
				}
			}
		}
		for (UObject* Obj : Dirtied)
		{
			Objects.AddUnique(Obj);
		}
	}

	/** Git LFS 'lockable' working trees (a project that commits its import folders for
	 *  collaboration) mark checked-in .uassets READ-ONLY unless the LFS lock is held — and a headless
	 *  UPackage::Save dies on the bit ("Cannot remove ... as it is read only!" appError,
	 *  which once killed a terrain re-export and silently left the older pak
	 *  to be re-published as "identical"). Every file this subsystem saves is its OWN
	 *  generated/imported output, so clearing the bit is always correct here. */
	void ClearReadOnlyForOwnSave(const FString& Filename)
	{
		IPlatformFile& PlatformFile = FPlatformFileManager::Get().GetPlatformFile();
		if (PlatformFile.FileExists(*Filename) && PlatformFile.IsReadOnly(*Filename))
		{
			PlatformFile.SetReadOnly(*Filename, false);
			UE_LOG(LogTurboTwinAssetImport, Log,
				TEXT("Cleared read-only (LFS lockable?) on %s before overwriting it."), *Filename);
		}
	}

	/** Save every imported object's package straight to disk, prompt-free. The pak-export
	 *  commandlet runs in its OWN process and reads packages off disk, so an unsaved import
	 *  exports as "none of the N imported object(s) resolved to a UStaticMesh" — a forgotten
	 *  Save All was the #1 operator failure mode of the export flow. */
	int32 SaveImportedObjectPackages(const TArray<UObject*>& Objects)
	{
		TSet<UPackage*> Packages;
		for (UObject* Obj : Objects)
		{
			if (!Obj)
			{
				continue;
			}
			UPackage* Package = Obj->GetOutermost();
			if (Package && Package != GetTransientPackage())
			{
				Packages.Add(Package);
			}
		}

		int32 Saved = 0;
		for (UPackage* Package : Packages)
		{
			const FString PackageName = Package->GetName();
			FString Filename;
			if (!FPackageName::TryConvertLongPackageNameToFilename(PackageName, Filename, FPackageName::GetAssetPackageExtension()))
			{
				UE_LOG(LogTurboTwinAssetImport, Warning,
					TEXT("SaveImportedObjectPackages: cannot resolve a filename for %s — left unsaved."), *PackageName);
				continue;
			}
			IFileManager::Get().MakeDirectory(*FPaths::GetPath(Filename), /*Tree=*/true);
			ClearReadOnlyForOwnSave(Filename);
			FSavePackageArgs SaveArgs;
			SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
			SaveArgs.Error = GError;
			if (UPackage::Save(Package, nullptr, *Filename, SaveArgs).Result == ESavePackageResult::Success)
			{
				++Saved;
			}
			else
			{
				UE_LOG(LogTurboTwinAssetImport, Warning,
					TEXT("SaveImportedObjectPackages: saving %s failed — run File -> Save All before exporting."), *PackageName);
			}
		}
		return Saved;
	}
}

void UTurboTwinAssetImportSubsystem::FinishImport(
	uint64 AssetId,
	const FString& Format,
	const FString& CachedFilePath,
	const FString& DestPath,
	uint64 VersionId,
	uint64 RenditionId,
	bool bOk,
	const FString& Error,
	const TArray<UObject*>& ImportedObjects)
{
	// Release the rooted pipeline (if any) — a no-op Remove when StartImport bailed before
	// adding one (USD stub / unsupported format / pipeline construction failure).
	ImportPipelines.Remove(MakeAssetFormatKey(AssetId, Format));

	TMap<FString, FEditorDownloadStateEntry>& PerAssetStates = DownloadStates.FindOrAdd(AssetId);
	if (bOk)
	{
		// @p DestPath is the caller's (StartImport's) already-resolved value — NOT re-derived
		// here: a my_asset.Name change between StartImport and this completion
		// must not point the provenance record at a different slug folder than the one
		// ImportAssetAsync/ImportFromFile actually imported the objects into.
		//
		// Matches ResolveCachePath's {hash}.{ext} leaf naming (and its filename-keyed fallback
		// when the AssetFile row has no hash) — see IsAlreadyImported for the read side of this
		// same convention.
		const FString ContentHash = FPaths::GetBaseFilename(CachedFilePath);
		// Glass gets its own non-Nanite mesh, as in USDToNaniteCommandlet, so everything below
		// (record, usage pass, save, broadcast) lists the split halves instead of the source.
		TArray<UObject*> Objects = ImportedObjects;
		TurboTwinNaniteSplit::SplitTranslucentNaniteMeshes(Objects, PendingMeshPlacements);
		if (!WriteImportRecord(AssetId, Format, VersionId, RenditionId, ContentHash, CachedFilePath, DestPath, Objects))
		{
			UE_LOG(LogTurboTwinAssetImport, Warning,
				TEXT("asset %llu: import into %s produced %d object(s) but writing the provenance record failed — state will read as Downloaded, not Imported, until a re-import."),
				AssetId, *DestPath, Objects.Num());
		}
		// Drop the tracked entry so subsequent State reads fall through to the cache-file +
		// import-record match (Imported) — no separate "Imported" bookkeeping to go stale.
		PerAssetStates.Remove(Format);
		if (const UTurboTwinImportSettings* Settings = UTurboTwinImportSettings::Get())
		{
			if (IsUsdFamilyFormat(Format.ToLower()) ? Settings->bUsdEnableNanite : Settings->bGlbBuildNanite)
			{
				EnableSkeletalNanite(Objects);
			}
		}
		// Copy: the usage pass may append material instances it had to override, and those
		// must reach the save pass without changing what the import broadcast reports.
		TArray<UObject*> ObjectsToSave = Objects;
		EnsureImportedMaterialUsage(ObjectsToSave);
		const int32 SavedCount = SaveImportedObjectPackages(ObjectsToSave);
		UE_LOG(LogTurboTwinAssetImport, Log, TEXT("asset %llu: import (%s) complete -> %d object(s) at %s (%d package(s) saved to disk)."), AssetId, *Format, Objects.Num(), *DestPath, SavedCount);
		OnAssetImportedNative.Broadcast(AssetId, Objects);
	}
	else
	{
		FEditorDownloadStateEntry& StateEntry = PerAssetStates.FindOrAdd(Format);
		StateEntry.State = EEditorAssetDownloadState::ImportFailed;
		StateEntry.Error = Error;
		UE_LOG(LogTurboTwinAssetImport, Warning, TEXT("asset %llu: import (%s) failed — %s"), AssetId, *Format, *Error);
	}

	MarkDataChanged();

	// SyncAll chaining (design note): the queue only advances here, once the import for the
	// head item has actually resolved (success or failure) — never from FinishDownload alone
	// when an import was kicked off (see FinishDownload's bWillImport gate). Deferred (review
	// finding) rather than a direct StartNextSyncDownload() call — see DeferStartNextSyncDownload's
	// doc: the entire USD branch above is synchronous, so a direct call here would recurse the
	// whole download->import cycle inline once per queued item on an all-cached Sync All.
	if (bSyncActive && AssetId == SyncCurrentAssetId && Format == SyncFormat)
	{
		DeferStartNextSyncDownload();
	}
}

FString UTurboTwinAssetImportSubsystem::ResolveDestinationPath(uint64 AssetId) const
{
	const UTurboTwinImportSettings* Settings = UTurboTwinImportSettings::Get();
	const FString Root = (Settings && !Settings->DestinationRoot.IsEmpty())
		? Settings->DestinationRoot
		: TEXT("/Game/TurboTwinImports");

	// AssetSlug: sanitized my_asset Name + AssetId for uniqueness (two assets can
	// share a Name across scopes), falling back to "Asset_{AssetId}" alone when the row isn't
	// in the subscription cache yet.
	FString Slug = FString::Printf(TEXT("Asset_%llu"), AssetId);
	const FString RowName = FindImportAssetRowName(AssetId);
	if (!RowName.IsEmpty())
	{
		Slug = FString::Printf(TEXT("%s_%llu"), *SanitizeAssetSlugName(RowName), AssetId);
	}

	return Root / Slug;
}

/**
 * Existence check for an ImportRecord package that agrees with what LoadObject will open.
 * FPackageName::DoesPackageExist answers from the Asset Registry in editor, but the load
 * resolves through the CURRENT mount points. A PIE pak extract registers a more specific
 * mount (/Game/TurboTwinImports/<name>/ -> Intermediate/...) that shadows Content/, so the
 * registry says "exists" while the mounted folder has no record. With
 * GAllowCookedDataInEditorBuilds on, that load asserts in FLinkerLoad::CreateLoader
 * (check(!Loader->IsError())) instead of failing cleanly.
 */
static bool ImportRecordFileExists(const FString& PackagePath)
{
	FString Filename;
	return FPackageName::TryConvertLongPackageNameToFilename(PackagePath, Filename, FPackageName::GetAssetPackageExtension())
		&& FPaths::FileExists(Filename);
}

FString UTurboTwinAssetImportSubsystem::GetImportRecordPackagePath(uint64 AssetId, const FString& Format) const
{
	return ResolveDestinationPath(AssetId) / FString::Printf(TEXT("ImportRecord_%s"), *Format.ToLower());
}

bool UTurboTwinAssetImportSubsystem::IsAlreadyImported(uint64 AssetId, const FString& Format, FString* OutCachedPath, const FString* CurrentVersionLeaf) const
{
	FString RecordHash;
	if (!FindImportRecord(AssetId, Format, RecordHash) || RecordHash.IsEmpty())
	{
		return false;
	}
	// Decision 1's "record hash != cache hash or record missing" test, record-driven: look for
	// the record's OWN {hash}.{ext} leaf across the format's extension family instead of
	// comparing against a caller-supplied path — the cache dir can hold several versions'
	// leaves (the pruner was broken until recently), and an arbitrary directory-scan pick is
	// not necessarily the leaf this record imported. A present leaf IS its verified content
	// (atomic {hash}.{ext} writes) — see WriteImportRecord/FinishImport for the write side of
	// the same convention.
	const FString Dir = GetAssetCacheDir(AssetId);
	TArray<FString> Exts;
	CacheExtensionsForFormat(Format.ToLower(), Exts);
	for (const FString& Ext : Exts)
	{
		const FString Candidate = FPaths::Combine(Dir, FString::Printf(TEXT("%s.%s"), *RecordHash, *Ext));
		if (FPaths::FileExists(Candidate))
		{
			if (OutCachedPath)
			{
				*OutCachedPath = Candidate;
			}
			return true;
		}
	}
	// No leaf for the record's hash. Saved/ is never in source control, so an import folder
	// committed from another machine arrives with its record but an empty cache, and the record
	// alone proves the import. Only the CURRENT version's leaf, cached here with a different
	// hash (a newer version downloaded here, whose PruneCacheSiblings evicted the record's
	// leaf), means the import is behind the cache; that row falls through to Downloaded. The
	// caller hands that leaf in already stat'd, so this never lists the cache directory. The
	// record hash is the leaf's base filename (FinishImport), hence the comparison.
	return !CurrentVersionLeaf || FPaths::GetBaseFilename(*CurrentVersionLeaf) == RecordHash;
}

bool UTurboTwinAssetImportSubsystem::FindForeignImportRecord(const FString& DestPath, FString& OutOwnerModule, FString& OutOwnerAssetName) const
{
	FString DiskDir;
	if (!FPackageName::TryConvertLongPackageNameToFilename(DestPath, DiskDir))
	{
		return false;
	}
	TArray<FString> RecordFiles;
	IFileManager::Get().FindFiles(RecordFiles, *(DiskDir / TEXT("ImportRecord_*.uasset")), /*Files=*/true, /*Directories=*/false);
	if (RecordFiles.Num() == 0)
	{
		return false;
	}

	const FString ConnectedModule = FSpacetimeConnectionParams::GetAssetModuleName();
	for (const FString& File : RecordFiles)
	{
		const FString ShortName = FPaths::GetBaseFilename(File);
		const UTurboTwinImportRecord* Record = LoadObject<UTurboTwinImportRecord>(
			nullptr, *FString::Printf(TEXT("%s/%s.%s"), *DestPath, *ShortName, *ShortName));
		if (Record && !Record->SourceModule.IsEmpty()
			&& !Record->SourceModule.Equals(ConnectedModule, ESearchCase::IgnoreCase))
		{
			OutOwnerModule = Record->SourceModule;
			OutOwnerAssetName = Record->AssetName;
			return true;
		}
	}
	return false;
}

bool UTurboTwinAssetImportSubsystem::FindImportRecord(uint64 AssetId, const FString& Format, FString& OutContentHash, TArray<FString>* OutImportedObjectPaths, FString* OutSourceModule) const
{
	const FString PackagePath = GetImportRecordPackagePath(AssetId, Format);
	if (!ImportRecordFileExists(PackagePath))
	{
		return false; // cheap existence check before ever touching LoadObject — this runs on every row read
	}

	// Registry read first: this runs per row on every Assets tab refresh, and a LoadObject per
	// row froze the editor on sign-in. The record exports its fields as tags
	// (UTurboTwinImportRecord::GetAssetRegistryTags), and WriteImportRecord calls
	// FAssetRegistryModule::AssetCreated after saving, so a fresh record is readable here at once.
	const FString ShortName = FPackageName::GetShortName(PackagePath);
	const FString ObjectPath = FString::Printf(TEXT("%s.%s"), *PackagePath, *ShortName);
	if (const IAssetRegistry* Registry = IAssetRegistry::Get())
	{
		if (UTurboTwinImportRecord::ReadRegistryTags(Registry->GetAssetByObjectPath(FSoftObjectPath(ObjectPath)),
			OutContentHash, OutImportedObjectPaths, OutSourceModule))
		{
			return true;
		}
	}

	// No tags: a record saved before they existed, or the registry has not gathered it yet.
	const UTurboTwinImportRecord* Record = LoadObject<UTurboTwinImportRecord>(nullptr, *ObjectPath);
	if (!Record)
	{
		return false;
	}

	OutContentHash = Record->ContentHash;
	if (OutImportedObjectPaths)
	{
		*OutImportedObjectPaths = Record->ImportedObjectPaths;
	}
	if (OutSourceModule)
	{
		*OutSourceModule = Record->SourceModule;
	}
	return true;
}

bool UTurboTwinAssetImportSubsystem::WriteImportRecord(
	uint64 AssetId,
	const FString& Format,
	uint64 VersionId,
	uint64 RenditionId,
	const FString& ContentHash,
	const FString& SourceCachePath,
	const FString& DestPath,
	const TArray<UObject*>& ImportedObjects)
{
	// Mirrors USDToNaniteCommandlet::SaveCookedManifest (cpp:2334-2375): CreatePackage,
	// NewObject the DataAsset, MarkPackageDirty, UPackage::Save via FSavePackageArgs, then
	// FAssetRegistryModule::AssetCreated on success.
	//
	// Built from @p DestPath directly (NOT GetImportRecordPackagePath(AssetId, Format), which
	// would re-derive it via ResolveDestinationPath) — the caller (FinishImport) already
	// resolved it once for this exact call, and re-deriving would risk a mismatch if the
	// underlying my_asset row's Name changed between the two calls.
	const FString PackagePath = DestPath / FString::Printf(TEXT("ImportRecord_%s"), *Format.ToLower());
	const FString ShortName = FPackageName::GetShortName(PackagePath);

	UPackage* Package = CreatePackage(*PackagePath);
	if (!Package)
	{
		UE_LOG(LogTurboTwinAssetImport, Warning, TEXT("asset %llu: WriteImportRecord: failed to create package %s."), AssetId, *PackagePath);
		return false;
	}
	Package->FullyLoad();

	UTurboTwinImportRecord* Record = NewObject<UTurboTwinImportRecord>(Package, *ShortName, RF_Public | RF_Standalone);
	if (!Record)
	{
		UE_LOG(LogTurboTwinAssetImport, Warning, TEXT("asset %llu: WriteImportRecord: NewObject failed for %s."), AssetId, *PackagePath);
		return false;
	}

	Record->AssetId = AssetId;
	Record->RenditionFormat = Format;
	Record->VersionId = VersionId;
	// Pak-export increment lineage: 0 (RenditionId's own "unresolved" value from
	// ResolveCurrentVersionId) round-trips straight into SourceRenditionId's documented
	// unknown/legacy sentinel — no extra bool needed to distinguish the two.
	Record->SourceRenditionId = RenditionId;
	Record->ContentHash = ContentHash;
	Record->SourceCachePath = SourceCachePath;
	// Identity fields: the module the per-module ids
	// above belong to, and the name that is the durable publish identity.
	Record->SourceModule = FSpacetimeConnectionParams::GetAssetModuleName();
	Record->AssetName = FindImportAssetRowName(AssetId);
	Record->ImportedAtUtc = FDateTime::UtcNow();
	Record->ImportedObjectPaths.Reset();
	for (const UObject* Obj : ImportedObjects)
	{
		if (Obj)
		{
			Record->ImportedObjectPaths.Add(Obj->GetPathName());
		}
	}
	// Moved, not copied: leaves PendingMeshPlacements empty so the next record (a GLB import, or
	// one following a USD import that failed before this point) cannot inherit stale placements.
	Record->MeshPlacements = MoveTemp(PendingMeshPlacements);

	FString PkgFilename;
	if (!FPackageName::TryConvertLongPackageNameToFilename(PackagePath, PkgFilename, FPackageName::GetAssetPackageExtension()))
	{
		UE_LOG(LogTurboTwinAssetImport, Warning, TEXT("asset %llu: WriteImportRecord: cannot resolve filename for %s."), AssetId, *PackagePath);
		return false;
	}
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(PkgFilename), /*Tree=*/true);
	ClearReadOnlyForOwnSave(PkgFilename);
	Package->MarkPackageDirty();

	FSavePackageArgs SaveArgs;
	SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
	SaveArgs.Error = GError;
	const FSavePackageResultStruct Result = UPackage::Save(Package, Record, *PkgFilename, SaveArgs);
	if (Result.Result != ESavePackageResult::Success)
	{
		UE_LOG(LogTurboTwinAssetImport, Warning, TEXT("asset %llu: WriteImportRecord: save failed (result=%d) for %s."),
			AssetId, static_cast<int32>(Result.Result), *PackagePath);
		return false;
	}

	FAssetRegistryModule::AssetCreated(Record);
	return true;
}


TArray<FString> UTurboTwinAssetImportSubsystem::FindPayloadClassPaths(const FString& ImportFolderPath)
{
	FAssetRegistryModule& ARM = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry"));
	ARM.Get().ScanPathsSynchronous({ ImportFolderPath }, /*bForceRescanExistingAssets=*/false);
	TArray<FAssetData> FolderAssets;
	ARM.Get().GetAssetsByPath(FName(*ImportFolderPath), FolderAssets, /*bRecursive=*/true);

	TArray<FString> ClassPaths;
	for (const FAssetData& AD : FolderAssets)
	{
		if (AD.AssetClassPath != UBlueprint::StaticClass()->GetClassPathName())
		{
			continue;
		}
		const UBlueprint* BP = Cast<UBlueprint>(AD.GetAsset());
		if (BP && BP->GeneratedClass && BP->GeneratedClass->IsChildOf(ATwinPayloadActor::StaticClass()))
		{
			ClassPaths.Add(BP->GeneratedClass->GetPathName());
		}
	}
	// Name-sorted for deterministic spawn order (locked decision 4).
	ClassPaths.Sort();
	return ClassPaths;
}
bool UTurboTwinAssetImportSubsystem::BuildExportManifest(
	uint64 AssetId,
	const FString& Format,
	FString& OutManifestPackagePath,
	FBox& OutBoundsCm,
	bool* OutHasPayloadActors,
	const TSet<FString>* ExcludedPayloadClasses)
{
	OutManifestPackagePath.Reset();
	OutBoundsCm = FBox(ForceInit);
	if (OutHasPayloadActors)
	{
		*OutHasPayloadActors = false;
	}

	const FString LowerFormat = Format.ToLower();

	// Try the live-connection resolution first (correct AND idiomatic — see
	// ResolveDestinationPath — for a future in-editor "Export pak" call site that DOES have a
	// connection); fall back to a direct on-disk scan for this task's only caller,
	// UTurboTwinPakExportCommandlet, which never has one (see FindImportedAssetFolderOnDisk).
	FString DestPath = ResolveDestinationPath(AssetId);
	FString RecordPackagePath = DestPath / FString::Printf(TEXT("ImportRecord_%s"), *LowerFormat);

	if (!ImportRecordFileExists(RecordPackagePath))
	{
		const UTurboTwinImportSettings* Settings = UTurboTwinImportSettings::Get();
		const FString Root = (Settings && !Settings->DestinationRoot.IsEmpty())
			? Settings->DestinationRoot
			: TEXT("/Game/TurboTwinImports");
		const FString DiskDestPath = FindImportedAssetFolderOnDisk(Root, AssetId);
		if (!DiskDestPath.IsEmpty())
		{
			DestPath = DiskDestPath;
			RecordPackagePath = DestPath / FString::Printf(TEXT("ImportRecord_%s"), *LowerFormat);
		}
	}

	if (!ImportRecordFileExists(RecordPackagePath))
	{
		UE_LOG(LogTurboTwinAssetImport, Error,
			TEXT("BuildExportManifest: asset %llu (%s): no import record found (looked under %s)."),
			AssetId, *Format, *DestPath);
		return false;
	}

	const FString RecordShortName = FPackageName::GetShortName(RecordPackagePath);
	const UTurboTwinImportRecord* Record = LoadObject<UTurboTwinImportRecord>(
		nullptr, *FString::Printf(TEXT("%s.%s"), *RecordPackagePath, *RecordShortName));
	if (!Record || Record->ImportedObjectPaths.Num() == 0)
	{
		UE_LOG(LogTurboTwinAssetImport, Error,
			TEXT("BuildExportManifest: asset %llu (%s): import record at %s has no imported objects."),
			AssetId, *Format, *RecordPackagePath);
		return false;
	}

	// PrimPath = mesh name, Materials = the mesh's CURRENT static-material slots in slot order
	// (captures post-import tweaks). RelativeTransform comes from the record's captured
	// placements — one manifest entry PER PLACEMENT, so an instanced mesh gets one each.
	//
	// This replaces Decision 3's flat Identity, whose premise ("combined imports already bake
	// world transforms into vertex data") only held while an import produced exactly ONE mesh
	// rooted at the stage root. The moment collapsing yields N meshes, each collapse root's own
	// transform lives on the actor and Identity silently teleported it to the origin. Records
	// written before capture existed have no placements and still get Identity — which is
	// precisely what they always had.
	// A translucent split happened at import (SplitTranslucentNaniteMeshes): its halves are
	// separate recorded meshes, so each gets its own entry and TranslucentMesh stays null.
	// Skeletal meshes get their own entry array (spawn-only, reference pose).
	// Skeleton + physics asset ride the cook's
	// dependency closure; animation sequences are deliberately NOT referenced,
	// so they stay out of the pak until the animation follow-up lands.
	TArray<FCookedUsdPrimEntry> Entries;
	TArray<FCookedSkeletalPrimEntry> SkeletalEntries;
	TArray<TSoftObjectPtr<UObject>> PointClouds;
	Entries.Reserve(Record->ImportedObjectPaths.Num());
	FBox UnionBoundsCm(ForceInit);
	for (const FString& ObjectPath : Record->ImportedObjectPaths)
	{
		UObject* Obj = LoadObject<UObject>(nullptr, *ObjectPath);
		if (!Obj)
		{
			UE_LOG(LogTurboTwinAssetImport, Warning,
				TEXT("BuildExportManifest: asset %llu (%s): could not load imported object %s — skipped."),
				AssetId, *Format, *ObjectPath);
			continue;
		}

		if (UStaticMesh* Mesh = Cast<UStaticMesh>(Obj))
		{
			TArray<TSoftObjectPtr<UMaterialInterface>> SlotMaterials;
			for (const FStaticMaterial& Slot : Mesh->GetStaticMaterials())
			{
				SlotMaterials.Add(TSoftObjectPtr<UMaterialInterface>(Slot.MaterialInterface));
			}

			int32 EmittedForMesh = 0;
			for (const FTurboTwinImportedMeshPlacement& Placement : Record->MeshPlacements)
			{
				if (Placement.ObjectPath != ObjectPath)
				{
					continue;
				}
				FCookedUsdPrimEntry Entry;
				Entry.PrimPath = Mesh->GetName();
				Entry.Mesh = TSoftObjectPtr<UStaticMesh>(Mesh);
				Entry.RelativeTransform = Placement.RelativeTransform;
				Entry.Materials = SlotMaterials;
				// Bounds must follow the placement too — a union of untransformed boxes describes a
				// model that does not exist, and the runtime sizes its download proxy from this.
				UnionBoundsCm += Mesh->GetBoundingBox().TransformBy(Placement.RelativeTransform);
				Entries.Add(MoveTemp(Entry));
				++EmittedForMesh;
			}

			if (EmittedForMesh == 0)
			{
				FCookedUsdPrimEntry Entry;
				Entry.PrimPath = Mesh->GetName();
				Entry.Mesh = TSoftObjectPtr<UStaticMesh>(Mesh);
				Entry.RelativeTransform = FTransform::Identity;
				Entry.Materials = MoveTemp(SlotMaterials);
				UnionBoundsCm += Mesh->GetBoundingBox();
				Entries.Add(MoveTemp(Entry));
			}
		}
		else if (USkeletalMesh* SkelMesh = Cast<USkeletalMesh>(Obj))
		{
			// Skeletal entries stay single-placement Identity: MeshPlacements
			// captures static collapse roots; skeletal parts spawn in
			// reference pose at the twin origin.
			FCookedSkeletalPrimEntry Entry;
			Entry.PrimPath = SkelMesh->GetName();
			Entry.Mesh = TSoftObjectPtr<USkeletalMesh>(SkelMesh);
			Entry.RelativeTransform = FTransform::Identity;
			for (const FSkeletalMaterial& Slot : SkelMesh->GetMaterials())
			{
				Entry.Materials.Add(TSoftObjectPtr<UMaterialInterface>(Slot.MaterialInterface));
			}
			UnionBoundsCm += SkelMesh->GetBounds().GetBox();
			SkeletalEntries.Add(MoveTemp(Entry));
		}
		else if (FBox CloudBoundsCm(ForceInit); TurboTwinPointCloudImport::TryGetBounds(Obj, CloudBoundsCm))
		{
			PointClouds.Add(TSoftObjectPtr<UObject>(Obj));
			UnionBoundsCm += CloudBoundsCm;
		}
		// Other imported objects (skeletons, physics assets, animation
		// sequences, materials, textures) are expected here: the mesh entries'
		// dependency closure cooks what the pak needs, and sequences stay out
		// by design. No log — a skeletal vehicle import records dozens of them.
	}


	// Payload detection: any Blueprint in the import
	// folder deriving from ATwinPayloadActor is executable pak content. The
	// folder convention alone would fail silently, so every detection is
	// logged and the export dialog lists them with checkboxes; a class the
	// author unchecked arrives here via ExcludedPayloadClasses and is dropped
	// (logged) before it reaches the manifest. The cook's soft-class
	// references pull each included Blueprint + its dependency closure.
	TArray<TSoftClassPtr<AActor>> PayloadClasses;
	{
		TArray<FString> ClassPaths = FindPayloadClassPaths(DestPath);
		if (ExcludedPayloadClasses)
		{
			ClassPaths.RemoveAll([&](const FString& ClassPath)
			{
				const bool bExcluded = ExcludedPayloadClasses->Contains(ClassPath);
				if (bExcluded)
				{
					UE_LOG(LogTurboTwinAssetImport, Display,
						TEXT("BuildExportManifest: asset %llu: payload EXCLUDED by export dialog -> %s"), AssetId, *ClassPath);
				}
				return bExcluded;
			});
		}
		PayloadClasses.Reserve(ClassPaths.Num());
		for (const FString& ClassPath : ClassPaths)
		{
			PayloadClasses.Add(TSoftClassPtr<AActor>(FSoftObjectPath(ClassPath)));
			UE_LOG(LogTurboTwinAssetImport, Display,
				TEXT("BuildExportManifest: asset %llu: payload actor detected -> %s"), AssetId, *ClassPath);
		}
	}

	// Empty-export gate, AFTER payload detection: a payload-only pak
	// has zero mesh entries by design. Only an export with nothing at all is
	// an error.
	if (Entries.Num() == 0 && SkeletalEntries.Num() == 0 && PointClouds.Num() == 0 && PayloadClasses.Num() == 0)
	{
		UE_LOG(LogTurboTwinAssetImport, Error,
			TEXT("BuildExportManifest: asset %llu (%s): none of the %d imported object(s) resolved to a static mesh, skeletal mesh or point cloud, and no payload Blueprints found."),
			AssetId, *Format, Record->ImportedObjectPaths.Num());
		return false;
	}
	if (OutHasPayloadActors)
	{
		*OutHasPayloadActors = PayloadClasses.Num() > 0;
	}

	// Manifest lives at the import folder's own root: {DestPath}/CookedManifest. The pak
	// mounts at this SAME single-slug root (TurboTwinPakExportCommandlet's mount string), so
	// every cooked package inside — this manifest AND the meshes/materials it soft-references
	// — appears in the UFS at exactly its cooked package name. That is the only way those
	// references can resolve in a PACKAGED build, where no loose /Game/TurboTwinImports
	// content exists (DefaultGame.ini's never-cook guard). The previous duplicated-leaf shape
	// ({DestPath}/{Slug}/CookedManifest + doubled mount, copied from USDToNaniteCommandlet)
	// is correct only when assets are IMPORTED into doubled paths as that commandlet does:
	// here mesh cooked names are single-slug, so the doubled mount exposed them one level
	// away from the names this manifest referenced — the manifest itself loaded, every mesh
	// reference dangled (packaged log: LoadPackage SkipPackage per mesh), and the twin kept
	// its proxy box forever. Editor tests hid it: the loose imported assets satisfied the
	// references instead. Runtime consumer unchanged: LoadCookedMeshFromMountedPak's
	// `RootPath / "CookedManifest"` with the derived UFS root /Game/TurboTwinImports/{Slug}/
	// resolves precisely here.
	const FString ManifestPackagePath = DestPath / TEXT("CookedManifest");

	UPackage* Pkg = CreatePackage(*ManifestPackagePath);
	if (!Pkg)
	{
		UE_LOG(LogTurboTwinAssetImport, Error,
			TEXT("BuildExportManifest: asset %llu: failed to create package %s."), AssetId, *ManifestPackagePath);
		return false;
	}
	Pkg->FullyLoad();

	UCookedUsdManifest* Manifest = NewObject<UCookedUsdManifest>(
		Pkg, TEXT("CookedManifest"), RF_Public | RF_Standalone);
	if (!Manifest)
	{
		UE_LOG(LogTurboTwinAssetImport, Error,
			TEXT("BuildExportManifest: asset %llu: NewObject failed for %s."), AssetId, *ManifestPackagePath);
		return false;
	}
	Manifest->SourceUsdPath = FPaths::GetCleanFilename(Record->SourceCachePath);
	Manifest->PrimEntries = MoveTemp(Entries);
	Manifest->SkeletalPrimEntries = MoveTemp(SkeletalEntries);
	Manifest->PointClouds = MoveTemp(PointClouds);
	Manifest->PayloadActorClasses = MoveTemp(PayloadClasses);

	// Animation discovery: every AnimSequence in the
	// import folder is a driveable clip, NO naming convention required (locked
	// decision: marketplace assets arrive with arbitrary clip names). DofName
	// is the SUPPLIER'S name verbatim: UTurboTwinGlbImportPipeline keeps the
	// glTF animation name at import. The cache-stem strip below covers folders
	// imported before it, when Interchange prepended the hash-named cache file
	// ("{contenthash}dof_fill" -> "dof_fill"). Human-friendly labels are a
	// separate portal-authored catalog layer, never derived here. Name-sorted
	// for a deterministic manifest.
	{
		FAssetRegistryModule& ARM = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry"));
		TArray<FAssetData> FolderAssets;
		ARM.Get().GetAssetsByPath(FName(*DestPath), FolderAssets, /*bRecursive=*/true);
		const FString CacheStem = FPaths::GetBaseFilename(Record->SourceCachePath);
		TArray<FCookedDofEntry> DofEntries;
		for (const FAssetData& AD : FolderAssets)
		{
			if (AD.AssetClassPath != UAnimSequence::StaticClass()->GetClassPathName())
			{
				continue;
			}
			FCookedDofEntry Clip;
			const FString RawName = AD.AssetName.ToString();
			FString CleanName = RawName;
			if (!CacheStem.IsEmpty() && CleanName.StartsWith(CacheStem) && CleanName.Len() > CacheStem.Len())
			{
				CleanName.RightChopInline(CacheStem.Len());
			}
			Clip.DofName = CleanName;
			Clip.Sequence = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(AD.GetSoftObjectPath()));
			DofEntries.Add(MoveTemp(Clip));
		}
		DofEntries.Sort([](const FCookedDofEntry& A, const FCookedDofEntry& B) { return A.DofName < B.DofName; });
		for (const FCookedDofEntry& Clip : DofEntries)
		{
			UE_LOG(LogTurboTwinAssetImport, Display,
				TEXT("BuildExportManifest: asset %llu: animation clip detected -> %s (%s)"),
				AssetId, *Clip.DofName, *Clip.Sequence.ToString());
		}
		Manifest->DofSequences = MoveTemp(DofEntries);
	}

	FString PkgFilename;
	if (!FPackageName::TryConvertLongPackageNameToFilename(ManifestPackagePath, PkgFilename, FPackageName::GetAssetPackageExtension()))
	{
		UE_LOG(LogTurboTwinAssetImport, Error,
			TEXT("BuildExportManifest: asset %llu: cannot resolve filename for %s."), AssetId, *ManifestPackagePath);
		return false;
	}
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(PkgFilename), /*Tree=*/true);
	ClearReadOnlyForOwnSave(PkgFilename);
	Pkg->MarkPackageDirty();

	FSavePackageArgs SaveArgs;
	SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
	SaveArgs.Error = GError;
	const FSavePackageResultStruct Result = UPackage::Save(Pkg, Manifest, *PkgFilename, SaveArgs);
	if (Result.Result != ESavePackageResult::Success)
	{
		UE_LOG(LogTurboTwinAssetImport, Error,
			TEXT("BuildExportManifest: asset %llu: save failed (result=%d) for %s."),
			AssetId, static_cast<int32>(Result.Result), *ManifestPackagePath);
		return false;
	}

	FAssetRegistryModule::AssetCreated(Manifest);
	UE_LOG(LogTurboTwinAssetImport, Log,
		TEXT("BuildExportManifest: asset %llu (%s): manifest saved -> %s (%d static + %d skeletal entries, %d point cloud(s), %d payload actor(s))."),
		AssetId, *Format, *ManifestPackagePath, Manifest->PrimEntries.Num(), Manifest->SkeletalPrimEntries.Num(),
		Manifest->PointClouds.Num(), Manifest->PayloadActorClasses.Num());


	// Payload-only export: no meshes to measure, so the
	// .bounds.json sidecar comes from each payload class CDO's authored Bounds
	// (centimeters, see ATwinPayloadActor::Bounds). Ignored whenever a mesh
	// produced real bounds above.
	if (!UnionBoundsCm.IsValid && Manifest->PayloadActorClasses.Num() > 0)
	{
		for (const TSoftClassPtr<AActor>& SoftClass : Manifest->PayloadActorClasses)
		{
			const UClass* PayloadClass = SoftClass.LoadSynchronous();
			const ATwinPayloadActor* CDO = PayloadClass ? Cast<ATwinPayloadActor>(PayloadClass->GetDefaultObject()) : nullptr;
			if (CDO && CDO->Bounds.IsValid)
			{
				UnionBoundsCm += CDO->Bounds;
			}
		}
		if (UnionBoundsCm.IsValid)
		{
			UE_LOG(LogTurboTwinAssetImport, Display,
				TEXT("BuildExportManifest: asset %llu: payload-only bounds from CDO(s): %s"),
				AssetId, *UnionBoundsCm.ToString());
		}
	}
	OutManifestPackagePath = ManifestPackagePath;
	OutBoundsCm = UnionBoundsCm;
	return true;
}

bool UTurboTwinAssetImportSubsystem::ResolveCurrentVersionId(uint64 AssetId, const FString& Format, uint64& OutVersionId, uint64* OutRenditionId) const
{
	UTTaDbConnection* Conn = FSTDBHelperUtilities::GetAssetConnection();
	if (!Conn || !Conn->Db || !Conn->Db->MyAssetRendition)
	{
		return false;
	}

	// Same lookup ResolveDownload does internally (cpp:598-611) — duplicated rather than shared
	// because ResolveDownload's signature is download-shaped (URL/filename/hash/blobpath) and
	// doesn't carry VersionId back to its caller.
	const TArray<FTTaAssetRenditionType> Renditions = Conn->Db->MyAssetRendition->Iter();
	const FTTaAssetRenditionType* Rendition = Renditions.FindByPredicate(
		[AssetId, &Format](const FTTaAssetRenditionType& R)
		{
			return R.AssetId == AssetId && R.Format.Equals(Format, ESearchCase::IgnoreCase);
		});
	if (!Rendition || !Rendition->CurrentVersionId.bHasValue)
	{
		return false;
	}

	OutVersionId = Rendition->CurrentVersionId.Value;
	// Pak-export increment: the same Rendition row already resolved above carries its own
	// RenditionId — capture it for the caller's provenance record (WriteImportRecord's
	// SourceRenditionId) when asked, rather than a second FindByPredicate scan.
	if (OutRenditionId)
	{
		*OutRenditionId = Rendition->RenditionId;
	}
	return true;
}

// ─────────────────────────────────────────────────────────────────────────
// Console access to the Assets tab's Sync Selected / Export Selected, so batches can be
// scripted (editor console, MCP). Tokens are asset ids or import slugs ("name_id").
// ─────────────────────────────────────────────────────────────────────────

namespace
{
	/** Assets tab rows for @p Tokens; empty (logged) when the asset list isn't loaded, misses logged. */
	TArray<FEditorAssetEntry> FindRows(UTurboTwinAssetImportSubsystem* Subsystem, const TArray<FString>& Tokens, const TCHAR* Command)
	{
		TArray<FEditorAssetEntry> Found;
		if (!Subsystem || !Subsystem->IsDataReady())
		{
			UE_LOG(LogTurboTwinAssetImport, Warning, TEXT("%s: asset list not loaded yet. Sign in from the TurboTwin panel."), Command);
			return Found;
		}
		const TArray<FEditorAssetEntry> Rows = Subsystem->ListAssets(FString());
		for (const FString& Token : Tokens)
		{
			const FEditorAssetEntry* Row = Rows.FindByPredicate([&Token](const FEditorAssetEntry& Entry)
			{
				const FString Id = LexToString(Entry.AssetId);
				return Token == Id || Token == Entry.Slug || Token.Equals(Entry.Name + TEXT("_") + Id, ESearchCase::IgnoreCase);
			});
			if (Row)
			{
				Found.Add(*Row);
			}
			else
			{
				UE_LOG(LogTurboTwinAssetImport, Warning, TEXT("%s: '%s' matches no Assets tab row."), Command, *Token);
			}
		}
		return Found;
	}
}

static FAutoConsoleCommand GTurboTwinSyncAssetsCmd(
	TEXT("TurboTwin.SyncAssets"),
	TEXT("Download + import Assets tab rows one at a time, like Sync Selected. Usage: TurboTwin.SyncAssets <id|slug>..."),
	FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
	{
		UTurboTwinAssetImportSubsystem* Subsystem = GEditor ? GEditor->GetEditorSubsystem<UTurboTwinAssetImportSubsystem>() : nullptr;
		TSet<uint64> AssetIds;
		for (const FEditorAssetEntry& Entry : FindRows(Subsystem, Args, TEXT("SyncAssets")))
		{
			AssetIds.Add(Entry.AssetId);
		}
		// An empty set means "every row" to SyncAll.
		if (AssetIds.Num() > 0)
		{
			Subsystem->SyncAll(FString(), TArray<FString>(), AssetIds);
		}
	}));

static FAutoConsoleCommand GTurboTwinExportAssetsCmd(
	TEXT("TurboTwin.ExportAssets"),
	TEXT("Cook imported Assets tab rows into paks, like Export Selected with Re-export existing on. Usage: TurboTwin.ExportAssets <id|slug>..."),
	FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
	{
		const UTurboTwinImportSettings* Settings = UTurboTwinImportSettings::Get();
		const FString Root = (Settings && !Settings->DestinationRoot.IsEmpty()) ? Settings->DestinationRoot : TEXT("/Game/TurboTwinImports");
		TArray<FString> SlugTokens;
		for (const FEditorAssetEntry& Entry : FindRows(GEditor ? GEditor->GetEditorSubsystem<UTurboTwinAssetImportSubsystem>() : nullptr, Args, TEXT("ExportAssets")))
		{
			if (Entry.State != EEditorAssetDownloadState::Imported)
			{
				UE_LOG(LogTurboTwinAssetImport, Warning, TEXT("ExportAssets: skipping %s, not imported."), *Entry.Name);
			}
			// Payload Blueprints ship executable content; the tab asks before including them.
			else if (!(Settings && Settings->bAutoAcceptPayloadActors)
				&& UTurboTwinAssetImportSubsystem::FindPayloadClassPaths(Root / Entry.Slug).Num() > 0)
			{
				UE_LOG(LogTurboTwinAssetImport, Warning, TEXT("ExportAssets: skipping %s, it has payload actors. Export it from the Assets tab to confirm them."), *Entry.Name);
			}
			else
			{
				// Same "slug@format" token as the tab, so the commandlet cooks this row's record.
				SlugTokens.Add(Entry.Slug + TEXT("@") + Entry.ResolvedFormat);
			}
		}
		if (SlugTokens.Num() > 0)
		{
			FTurboTwinPakExportLauncher::LaunchForSlugs(SlugTokens);
		}
	}));
