// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "TurboTwinImportRecord.generated.h"

struct FAssetData;

/**
 * @brief Where one imported static mesh sits relative to the USD stage root.
 *
 * The engine's USD importer puts a collapse root's own transform on the spawned ACTOR and
 * bakes only its DESCENDANTS' transforms into vertices. An asset-only import therefore has
 * nowhere to keep it, and every mesh whose source prim carried an xformOp used to land on the
 * stage origin (seen in the field: one mesh ~800 m out; 11 sibling meshes stacked on another
 * prim's pivot). StartImport now captures it off the transient actor hierarchy and stores it here so
 * BuildExportManifest can put it in the cooked manifest, where the runtime already applies it
 * (TwinAssetActor.cpp: SetRelativeTransform(Entry.RelativeTransform)).
 *
 * One entry PER PLACEMENT, not per mesh: a mesh instanced by several prims gets one each.
 */
USTRUCT()
struct FTurboTwinImportedMeshPlacement
{
	GENERATED_BODY()

	/** Full object path of the imported UStaticMesh this places (matches ImportedObjectPaths). */
	UPROPERTY()
	FString ObjectPath;

	/** Component transform relative to the import's scene-root actor, i.e. the USD stage root. */
	UPROPERTY()
	FTransform RelativeTransform = FTransform::Identity;
};

/**
 * @brief Provenance record for one asset's import, saved as a UDataAsset
 * next to the imported objects in `{DestinationRoot}/{AssetSlug}/`. The Assets tab's
 * state cell (`SAssetListWidget::BuildStateCell`) finds this asset alongside a
 * downloaded cache entry and derives Imported vs ImportFailed vs stale-needs-reimport by
 * comparing @ref ContentHash against the current rendition's live file hash.
 *
 * AssetId/VersionId are plain non-Blueprint `uint64` UPROPERTYs — `EditAnywhere` alone
 * (no `BlueprintReadOnly`/`BlueprintReadWrite`) is the supported shape for a `uint64`
 * UPROPERTY, since Blueprint has no unsigned-64-bit pin type; matches the ids' source
 * types (`FTTaAssetType::AssetId`, `FTTaAssetVersionType::VersionId` —
 * STDBAssetModuleBindings/Public/ModuleBindings/Types/TTaAssetType.g.h:19 and
 * TTaAssetVersionType.g.h:18) and the engine's own precedent for a plain uint64 property
 * (`FUint64Vector2::X`, NoExportTypes.h:1213-1214).
 */
UCLASS()
class TURBOTWINEDITOR_API UTurboTwinImportRecord : public UDataAsset
{
	GENERATED_BODY()

public:
	/** Exports ContentHash, SourceModule and ImportedObjectPaths as Asset Registry tags so the
	 *  Assets tab's per-row read (FindImportRecord) never has to LoadObject the record. */
	virtual void GetAssetRegistryTags(FAssetRegistryTagsContext Context) const override;

	/** Reads the tags GetAssetRegistryTags writes. False when the ContentHash tag is absent
	 *  (a record saved before the tags existed): the caller then loads the record instead. */
	static bool ReadRegistryTags(const FAssetData& AssetData, FString& OutContentHash, TArray<FString>* OutImportedObjectPaths, FString* OutSourceModule);

	/** asset_module `Asset.asset_id` this import came from. */
	UPROPERTY(EditAnywhere, Category = "TurboTwin Import")
	uint64 AssetId = 0;

	/** Lowercase rendition format that was imported (e.g. "glb", "usd"). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TurboTwin Import")
	FString RenditionFormat;

	/** asset_module `AssetVersion.version_id` (equivalently `CurrentVersion.current_version_id`
	 *  at import time) the imported file was sourced from. */
	UPROPERTY(EditAnywhere, Category = "TurboTwin Import")
	uint64 VersionId = 0;

	/** `AssetFile.hash` (BLAKE3) of the source rendition file at import time. Re-checked
	 *  against the live rendition's current file hash to detect a stale import that needs
	 *  re-running (Imported vs ImportFailed vs re-importable). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TurboTwin Import")
	FString ContentHash;

	/** Absolute path to the cached source file that was imported
	 *  (`Saved/TurboTwinImports/Cache/{asset_id}/{hash}.{ext}`). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TurboTwin Import")
	FString SourceCachePath;

	/** Content paths of every UObject produced by the import. Combined-single-mesh (the
	 *  only v1 mode) typically yields one entry. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TurboTwin Import")
	TArray<FString> ImportedObjectPaths;

	/** Per-placement transforms for the meshes in ImportedObjectPaths; see
	 *  FTurboTwinImportedMeshPlacement. EMPTY on records written before placement capture
	 *  existed and on the GLB path — BuildExportManifest falls back to Identity, which is what
	 *  those records always effectively had. */
	/*  EditAnywhere with no BlueprintReadOnly: FTurboTwinImportedMeshPlacement is not a
	 *  BlueprintType, and nothing needs these from Blueprint — same shape the uint64 ids above
	 *  use for the same reason. */
	UPROPERTY(EditAnywhere, Category = "TurboTwin Import")
	TArray<FTurboTwinImportedMeshPlacement> MeshPlacements;

	/** UTC timestamp the import completed. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TurboTwin Import")
	FDateTime ImportedAtUtc;

	/** asset_module `AssetRendition.rendition_id` this import's source file came from
	 *  (carried into `.asset.json`'s optional `source_rendition_id`
	 *  lineage field by UTurboTwinPakExportCommandlet). 0 = unknown/legacy record: either
	 *  written before this field existed, or the rendition id could not be resolved from the
	 *  asset-browse subscription at import time (see WriteImportRecord). */
	UPROPERTY(VisibleAnywhere, Category = "TurboTwin")
	uint64 SourceRenditionId = 0;

	/** Asset module (database) name this import came from, e.g. "{org}-assets"
	 *  (FSpacetimeConnectionParams::GetAssetModuleName() at import time). The ids above are
	 *  PER-MODULE while the Content folder is org-agnostic, so this field is what makes them
	 *  interpretable: StartImport refuses to overwrite a folder marked with another module,
	 *  UTurboTwinPakExportCommandlet refuses a record marked with a module other than the one
	 *  exporting (-Module=), and the `.asset.json` sidecar carries it so the launcher refuses a
	 *  cross-module publish (the silent-transplant guard).
	 *  EMPTY on records written before the field existed: treated as unknown, never as a
	 *  mismatch. */
	UPROPERTY(VisibleAnywhere, Category = "TurboTwin")
	FString SourceModule;

	/** my_asset.Name at import time. Name is the durable publish identity (pak stem == asset
	 *  name, unique per scope); the ids are advisory hints. Empty on legacy records. */
	UPROPERTY(VisibleAnywhere, Category = "TurboTwin")
	FString AssetName;
};
