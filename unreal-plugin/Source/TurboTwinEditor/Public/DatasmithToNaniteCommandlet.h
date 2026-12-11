// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "DatasmithToNaniteCommandlet.generated.h"

class UStaticMesh;

/**
 * Commandlet to batch-process Datasmith-imported UStaticMesh assets:
 *   - Optionally enable Nanite (per-mesh BuildSettings + NaniteSettings).
 *   - Optionally recenter pivot (XY mid + Z-bottom).
 *   - Cook each mesh and pak it as a standalone per-mesh .pak with the
 *     four cook→launcher sidecars (.mount, .bounds.json, .hierarchy.json,
 *     and optional .dtmi.json) — same shape USDToNaniteCommandlet produces.
 *   - Optionally cook the supplied map into its own pak alongside the meshes.
 *
 * Designed as a sibling of USDToNaniteCommandlet for content sources that
 * are already inside the project as cooked-able UStaticMesh uassets
 * (Datasmith-imported, manually authored, etc.). USD input goes through
 * USDToNaniteCommandlet; everything else can land here.
 *
 * Usage:
 *   UnrealEditor-Cmd.exe ProjectName -run=DatasmithToNanite
 *       -ContentPath="/SnowdonDemo/DatasmithSamples/Foo/Geometries"
 *       [-MapPath="/SnowdonDemo/Maps/SnowdonTowers"]
 *       [-PakOutputDir="C:/Output/Paks"]
 *       [-NoNanite] [-NoPivotCenterZ] [-NoPivotCenterXY]
 *       [-Unversioned] [-Recursive]
 *       [-FallbackPercent=0.15]
 *       [-Dtmi="dtmi:tt:Foo;1"] [-Format=pak]
 *
 * Parameters:
 *   -ContentPath     : Engine virtual path to scan for UStaticMesh assets (required).
 *                      e.g. "/SnowdonDemo/DatasmithSamples/Foo/Geometries".
 *   -MapPath         : Engine virtual path to a .umap to cook+pak alongside meshes.
 *                      Optional. Map gets no Nanite/pivot processing.
 *                      By default the map is packed into its own
 *                      <PakOutputDir>/Levels/<MapName>.pak (same mount point as
 *                      the content pak). Pass -BundleMap to instead fold the map
 *                      into the single content pak (legacy single-bundle).
 *   -BundleMap       : Bundle the map into the content pak instead of emitting a
 *                      separate Levels/<MapName>.pak. Default: separate map pak.
 *   -PakOutputDir    : Override pak output directory.
 *                      Defaults to UTurboTwinSettings::GetPakDirectory()
 *                      ({ProjectDir}/TurboTwin/Paks).
 *   -NoNanite        : Skip Nanite enablement (Nanite ON by default).
 *   -NoPivotCenterZ  : Skip pivot Z-bottom recentering (recentering ON by default).
 *   -NoPivotCenterXY : Skip pivot XY center recentering (recentering ON by default).
 *   -Recursive       : Scan ContentPath recursively (default: top-level only).
 *   -Unversioned     : Cook with -Unversioned. Default: versioned cook.
 *   -FallbackPercent : Nanite FallbackPercentTriangles (default 0.15, range [0,1]).
 *   -Dtmi            : DTMI string for the optional .dtmi.json sidecar.
 *   -Format          : Format string for .dtmi.json sidecar (default "pak").
 *
 * Output per mesh: <MeshName>.pak + <MeshName>.mount + <MeshName>.bounds.json
 *                  (+ <MeshName>.hierarchy.json stub + .dtmi.json when -Dtmi set).
 *
 * The pak's mount header is set to a portable synthetic path:
 *   ../../../TurboTwinPaks/Content/<AssetRelative>/<MeshName>/
 * The runtime sidecar parser derives the engine-virtual root from
 * "everything past /Content/" — namespace-agnostic, so paks cooked from
 * any virtual root mount cleanly via FTurboTwinPakLoader.
 */
UCLASS()
class TURBOTWINEDITOR_API UDatasmithToNaniteCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UDatasmithToNaniteCommandlet();

	//~ Begin UCommandlet Interface
	virtual int32 Main(const FString& Params) override;
	//~ End UCommandlet Interface

private:
	/** Toggle Nanite + FallbackPercentTriangles on a single mesh, rebuild, save.
	 *  Returns true on success. */
	bool ApplyNaniteAndPivot(UStaticMesh* Mesh);

	/** Cook every supplied package in chunked editor subprocesses (-cookincremental
	 *  reuses output across batches; BatchSize=50 keeps cmd line under 32 KB AND
	 *  avoids the cook-subprocess deadlock at scale). Returns true on success. */
	bool CookManyAssets(const TArray<FString>& AssetPackagePaths);

	/** Bundle every cooked file from `AssetPackagePaths` into a SINGLE .pak with
	 *  sidecars (.mount, .bounds.json, .hierarchy.json). The pak's MOUNT POINT
	 *  derives from the leading segment of the first asset's package path
	 *  (e.g. "/SnowdonDemo/..." -> mounted at
	 *  ../../../TurboTwinPaks/Content/SnowdonDemo/), so all paks for one plugin
	 *  share that virtual root regardless of output filename.
	 *
	 *  @param PakOutputDirOverride  When non-empty, write the pak + sidecars here
	 *         instead of `PakOutputDir` (e.g. the `Levels/` subfolder for maps).
	 *  @param PakStemOverride       When non-empty, name the pak + sidecars
	 *         "<stem>.pak" instead of "<PluginName>.pak" (e.g. the map name).
	 *         The mount point is unaffected — only the on-disk filename changes.
	 *  Returns true on success. */
	bool PakAllAssets(const TArray<FString>& AssetPackagePaths,
		const FString& PakOutputDirOverride = FString(),
		const FString& PakStemOverride = FString());

	/** Engine virtual content path to scan (e.g. "/SnowdonDemo/.../Geometries"). */
	FString ContentPath;

	/** Optional map package path to also cook+pak (e.g. "/SnowdonDemo/Maps/SnowdonTowers"). */
	FString MapPath;

	/** When true (default) and -MapPath is set, the map is packed into its own
	 *  "<MapName>.pak" under <PakOutputDir>/Levels/ (same mount point as the
	 *  content pak). When false (-BundleMap), the map is bundled into the single
	 *  content pak alongside the meshes (legacy behavior). */
	bool bSeparateMapPak = true;

	/** Output directory for .pak files. */
	FString PakOutputDir;

	/** Optional sidecar overrides. */
	FString OverrideDtmi;
	FString OverrideFormat;

	bool bEnableNanite = true;
	bool bCenterPivotZ = true;
	bool bCenterPivotXY = true;
	bool bRecursive = false;
	bool bNonVersionedCook = false;

	float FallbackPercentTriangles = 0.15f;

	/** Limit the number of static meshes processed. 0 = no limit. Useful for
	 *  smoke-testing the pipeline before running against a full dataset. */
	int32 MaxCount = 0;

	/** Counters */
	int32 TotalMeshesProcessed = 0;
	int32 TotalPaksCreated = 0;
	int32 TotalErrors = 0;
};
