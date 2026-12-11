// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "USDToNaniteCommandlet.generated.h"

class UStaticMesh;

/**
 * Commandlet to batch-import USD files as Nanite-enabled UStaticMesh assets,
 * optionally cooking and packaging them into per-model .pak files.
 *
 * Usage:
 *   UnrealEditor-Cmd.exe ProjectName -run=USDToNanite
 *       -SourceDir="C:/Models/USD"
 *       -DestPath="/USDToNaniteImports/Models"
 *       [-PakOutputDir="C:/Output/Paks"]
 *       [-Overwrite] [-NoNanite] [-NoPivotCenter] [-Unversioned]
 *       [-FallbackPercent=0.15] [-AllowUnresolvedRefs]
 *
 * Parameters:
 *   -SourceDir       : Directory containing USD files to import (required)
 *   -DestPath        : Content path for output uassets (default: /USDToNaniteImports/Models)
 *   -PakOutputDir    : Override the pak output directory. Defaults to UTurboTwinSettings::GetPakDirectory()
 *                      ({ProjectDir}/TurboTwin/Paks) so the runtime loader picks them up automatically.
 *   -Overwrite       : Overwrite existing assets (default: false)
 *   -NoNanite        : Skip Nanite enablement
 *   -NoPivotCenter   : Skip pivot recentering (default: pivot is centered XY, bottom Z)
 *   -Unversioned     : Cook with -Unversioned (default: versioned cook with engine metadata)
 *   -FallbackPercent : Nanite FallbackPercentTriangles for opaque meshes (default 0.15, range [0,1]).
 *                      Lower values save pak space; higher values give better legacy-rasterizer
 *                      visuals on Nanite-unsupported hardware.
 *   -AllowUnresolvedRefs : Do not fail the run when a USD reference/payload/sublayer cannot be
 *                      resolved. Off by default — an unresolved reference composes to an empty
 *                      prim, so the pak ships MISSING that geometry while everything else
 *                      succeeds. The offending paths are logged as errors either way; this flag
 *                      only governs the exit code, for batches where a broken reference is known
 *                      and accepted.
 *
 * Translucent split: meshes with mixed opaque + translucent material slots are
 * automatically split into two persistent UStaticMesh assets (`<name>_Opaque`
 * with Nanite on, `<name>_Translucent` with Nanite off). The runtime loader
 * spawns one component per half. All-translucent prims emit a single
 * Nanite-off mesh; all-opaque prims emit a single Nanite-on mesh.
 */
UCLASS()
class TURBOTWINEDITOR_API UUSDToNaniteCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UUSDToNaniteCommandlet();

	//~ Begin UCommandlet Interface
	virtual int32 Main(const FString& Params) override;
	//~ End UCommandlet Interface

private:
	/** Import a single USD file via UAssetImportTask. Returns number of meshes saved.
	 *  Stem is the USD's filename without extension; cook paths derive from it
	 *  alone (no source-dir-relative subdir), so two source files sharing a stem
	 *  are rejected by Main's pre-check before reaching this function. */
	int32 ImportUSDFile(UWorld* World, const FString& USDFilePath, const FString& Stem, UClass* FactoryClass);

	/** Recenter the mesh pivot to (XY center, Z bottom) of its local bounds.
	 *  Commits the mesh description only; the caller is responsible for issuing
	 *  a batched Build() across all modified meshes. Returns the world-space
	 *  offset that was applied (i.e., the negative of where the mesh center was)
	 *  so the caller can record each mesh's original position for the manifest. */
	FVector RecenterMeshPivot(UStaticMesh* Mesh);

	/** Write a UCookedUsdManifest next to the imported meshes so the runtime
	 *  loader can spawn one component per mesh via ATwinAssetActor.
	 *  PerMeshPivots (aligned with PersistentMeshes) is the world-space offset
	 *  each mesh was recentered by — stored on the entry as RelativeTransform
	 *  translation so the group keeps its original layout after recentering. */
	void SaveCookedManifest(const FString& ManifestPackageDir,
		const FString& SourceUsdPath,
		const TArray<UStaticMesh*>& PersistentMeshes,
		const TArray<FVector>& PerMeshPivots);

	/** Cook a single asset package and create a .pak in PakOutputDir. Returns true on success. */
	bool CookAndPakAsset(const FString& AssetPackagePath, const FString& PakName);

	/** Delete all content files under a package directory. */
	void DeleteImportedContent(const FString& PackageDir);

	/** Tick the engine to allow async USD loading to complete. */
	void TickEngine(int32 NumTicks = 1);

	/** Log one line of the unresolved-reference report at the severity implied by
	 *  -AllowUnresolvedRefs (Warning when set, Error otherwise).
	 *
	 *  The severity MUST be a runtime choice, not a fixed `UE_LOG(..., Error, ...)`:
	 *  UnrealEditor-Cmd exits non-zero whenever any Error-severity line was logged,
	 *  independently of Main's return value, so reporting at Error would make
	 *  -AllowUnresolvedRefs a no-op at the process boundary — which is exactly what
	 *  callers use to decide whether the batch succeeded. */
	void EmitUnresolvedLine(const FString& Line) const;

	/** Find all USD files recursively in a directory. Honors bSkipComponentLayers. */
	TArray<FString> FindUSDFiles(const FString& Directory);

	/** Content path for output assets */
	FString DestContentPath;

	/** Output directory for .pak files (empty = no paking) */
	FString PakOutputDir;

	/** Optional override for the `.dtmi.json` sidecar content. When empty,
	 *  no `.dtmi.json` is written. */
	FString OverrideDtmi;

	/** Optional override for the format identifier in `.dtmi.json`.
	 *  Defaults to `"pak"` when empty and OverrideDtmi is set. */
	FString OverrideFormat;

	/** Skip a component-builder export's internal USD sublayers (`geo`/`mtl`/`payload`
	 *  sitting beside an entry-point stub) instead of importing them as standalone
	 *  assets. Off by default: flat exports (one self-contained USD per model) must
	 *  keep seeing every file. See FindUSDFiles for the full rationale. */
	bool bSkipComponentLayers = false;

	/** Filename stems (case-insensitive, no extension) to drop from the cook set
	 *  (`-ExcludeStems=`). For layout/aggregate USDs, empty material libraries, and
	 *  oversized scratch meshes that would crash the run. See FindUSDFiles. */
	TSet<FString> ExcludeStems;

	/** USD purposes composed into the stage — an EUsdPurpose bitmask (`-Purposes=`).
	 *  Typed as int32, matching AUsdStageActor::PurposesToLoad: EUsdPurpose lives in
	 *  UnrealUSDWrapper, a PRIVATE and optional dependency of this module, so it must not
	 *  surface in a public header (the no-USD build sets WITH_USD_EDITOR_SUPPORT=0).
	 *  Defaults to EUsdPurpose::Render (2) — the real geometry — because the stage actor's
	 *  own default is Proxy-only, which imports a DCC's low-poly stand-in instead of the
	 *  model. Prims with no authored purpose (EUsdPurpose::Default == 0) pass any mask, so
	 *  flat exports are unaffected. Set in Main(); see ImportUSDFile for the rationale. */
	int32 PurposesToLoad = 2;

	/** When true, unresolved USD composition dependencies (a reference / payload /
	 *  sublayer whose target does not resolve) do not fail the run. Off by default:
	 *  such a dependency composes to an empty prim, so the asset imports, cooks and
	 *  paks perfectly while silently missing whatever that reference pointed at —
	 *  the failure reaches a customer as absent geometry, not as a build error.
	 *  Set via -AllowUnresolvedRefs. The paths are logged either way. */
	bool bAllowUnresolvedRefs = false;

	/** Whether to overwrite existing assets */
	bool bOverwrite = false;

	/** Whether to enable Nanite */
	bool bEnableNanite = true;

	/** Align the group's minimum-Z to the actor origin (pivot at mesh bottom). */
	bool bCenterPivotZ = true;

	/** Center the group's XY bounds at the actor origin. */
	bool bCenterPivotXY = true;

	/** When true, the Phase 2 cook subprocess is launched with -Unversioned so the
	 *  cooked assets carry no engine-version metadata (paks load on any compatible
	 *  engine build). Default false: cook keeps the engine version marker. */
	bool bNonVersionedCook = false;

	/** Nanite FallbackPercentTriangles applied to every Nanite-enabled mesh
	 *  (the opaque half of split prims, plus all-opaque non-split meshes). Set
	 *  explicitly here so customer CI is reproducible regardless of editor
	 *  project defaults. The fallback path is hit on Nanite-unsupported
	 *  hardware and some shadow paths only, so a low value keeps paks small
	 *  with minimal visual impact. Override via -FallbackPercent=<f>. */
	float FallbackPercentTriangles = 0.15f;

	/** Counters */
	int32 TotalFilesProcessed = 0;
	int32 TotalMeshesSaved = 0;
	int32 TotalMeshesSplit = 0;
	int32 TotalPaksCreated = 0;
	int32 TotalErrors = 0;

	/** Count of USD composition dependencies that failed to resolve across the batch.
	 *  Separate from TotalErrors: those assets DID produce a pak, it is just an
	 *  incomplete one, and the summary has to keep "produced nothing" distinguishable
	 *  from "produced something with geometry missing". Fails the run unless
	 *  -AllowUnresolvedRefs. */
	int32 TotalUnresolvedRefs = 0;
};
