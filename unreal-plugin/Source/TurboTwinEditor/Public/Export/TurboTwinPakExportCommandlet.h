// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "TurboTwinPakExportCommandlet.generated.h"

/**
 * Commandlet: export imported (Assets tab download->import) content as per-asset
 * paks + sidecars for `launcher package-on-demand` publishing.
 *
 * Per requested slug: (re)generates its `UCookedUsdManifest` from the CURRENT content of the
 * asset folder (`UTurboTwinAssetImportSubsystem::BuildExportManifest` — export-time capture,
 * so material tweaks made after the original import are included), batches every slug's
 * manifest target into ONE cook subprocess (`TurboTwinPakExport::RunBatchedCook`), then per
 * asset builds the pak file list, runs UnrealPak, and writes `.mount` / `.bounds.json` /
 * `.hierarchy.json` / `.asset.json` sidecars (`TurboTwinPakExport::BuildPakFileList` /
 * `RunUnrealPakCreate` / `WriteSidecars`) into `{ProjectDir}/TurboTwin/Paks/OnDemand/` (the
 * launcher's package-on-demand scan root).
 *
 * Runs in its OWN process — no live Spacetime connection (see
 * `UTurboTwinAssetImportSubsystem::BuildExportManifest`'s doc comment for why: connect
 * delegates are only bound lazily inside an interactive `LoginAndConnect()` call, which a
 * headless `-run=` commandlet never makes). Every per-slug `UTurboTwinImportRecord` is
 * therefore read directly off disk under `{DestinationRoot}/{Slug}/`, keyed by the slug
 * folder name the caller passed in (or discovered via `-All`) rather than round-tripping
 * through a live `my_asset` lookup.
 *
 * Mount-shape verification: each pak's
 * SINGLE-SLUG per-asset mount is
 *   ../../../TurboTwinPaks/Content/Game/TurboTwinImports/{Slug}/
 * (`AssetRelative` = `{DestinationRoot}/{Slug}` stripped of its leading slash —
 * `DestinationRoot` defaults to `/Game/TurboTwinImports`). Running
 * `FTurboTwinPakLoader::DeriveUfsRoot` (TurboTwinPakLoader.cpp:159 — everything after the
 * last `/Content/`) on that mount string yields the UFS root
 *   /Game/TurboTwinImports/{Slug}/
 * — the import folder itself — so EVERY cooked package in the pak (manifest, meshes,
 * materials) surfaces at exactly its cooked package name. That name-identity is load-bearing:
 * the manifest's mesh/material soft references record cooked names, and a packaged build has
 * no loose /Game/TurboTwinImports content to fall back on (DefaultGame.ini never-cook guard).
 * The runtime manifest lookup (`LoadCookedMeshFromMountedPak`, TwinVisualModelComponent.cpp:
 * 1353-1410 — the Format=pak/AssetModule OnDemand-mount consumer, NOT TryLoadCookedStaticMesh's
 * fixed-root CookedPak mode: `ManifestPackage = RootPath / "CookedManifest"`, RootPath being
 * the registered UFS root) resolves `<UfsRoot>CookedManifest` =
 * `/Game/TurboTwinImports/{Slug}/CookedManifest` — exactly the package
 * `UTurboTwinAssetImportSubsystem::BuildExportManifest` writes ({DestPath}/CookedManifest).
 * DELIBERATE divergence from USDToNaniteCommandlet's deep `{Stem}/{Stem}/` mount: that shape
 * is correct only there because that commandlet imports INTO doubled paths, so its cooked
 * names match its doubled mount. Editor imports are single-slug; the doubled mount shipped
 * paks whose mesh references all dangled in packaged builds (editor testing masked it — the
 * loose imported assets resolved the references instead).
 *
 * Usage:
 *   UnrealEditor-Cmd.exe TurboTwinTest.uproject -run=TurboTwinPakExport
 *       (-Slugs=Foo_123,Bar_456 | -All) [-BaseBuild="C:/Builds/Windows"]
 *       [-PakOutputDir="C:/Output/Paks"] [-Unversioned] -Unattended
 *
 *   UnrealEditor-Cmd.exe TurboTwinTest.uproject -run=TurboTwinPakExport
 *       -Map=/Game/Maps/SiteA [-BaseBuild="C:/Builds/Windows"]
 *       [-PakOutputDir="C:/Output/Paks"] -Unattended
 *
 *   UnrealEditor-Cmd.exe TurboTwinTest.uproject -run=TurboTwinPakExport -PrintNeverCook
 *       [-ini:Game:[/Script/UnrealEd.ProjectPackagingSettings]:-DirectoriesToNeverCook=(Path="/Game/TurboTwinImports")]
 *
 * Parameters:
 *   -Slugs=a,b,c  : Comma-separated import-slug folder names under
 *                   UTurboTwinImportSettings::DestinationRoot to export. Takes precedence
 *                   over -All when both are passed.
 *   -All          : Export every slug folder under DestinationRoot that has at least one
 *                   ImportRecord_* DataAsset on disk.
 *   -Map=<path>   : Level pak export of one map (long package path). Exclusive with
 *                   -Slugs / -All. See RunMapExport.
 *   -BaseBuild=<dir> : Directory searched recursively for the base build's
 *                   pakchunk*.pak files; defaults to {ProjectSavedDir}/StagedBuilds/Windows.
 *                   Their fingerprint becomes `base_build` in every `.asset.json`. -Map
 *                   requires the base (missing = error); slug mode only skips `base_build`.
 *   -PakOutputDir : Override the pak output directory. Defaults to
 *                   UTurboTwinSettings::GetPakDirectory() ({ProjectDir}/TurboTwin/Paks),
 *                   the directory the editor Publish pak action reads; -Map defaults to
 *                   its Levels/ subfolder, the one the runtime mounts for level paks.
 *   -Unversioned  : Cook with -Unversioned so the cooked paks load on any compatible engine
 *                   build (forwarded to TurboTwinPakExport::RunBatchedCook). -Map always
 *                   cooks unversioned to match a Package Project base.
 *   -PrintNeverCook : Standalone diagnostic (no -Slugs/-All needed, returns immediately after
 *                   printing) — logs GConfig's live, POST-override
 *                   ProjectPackagingSettings.DirectoriesToNeverCook array. Self-verifies the
 *                   `-ini:...:-DirectoriesToNeverCook=(...)` targeted-removal override Main()
 *                   passes to its own cook subprocess (see Main()'s doc comment near
 *                   NeverCookOverride) without needing an imported asset on disk.
 *
 * Prints "PAK CREATED" per pak and "[N/M]" progress lines, the stdout progress-parse
 * contract of FTurboTwinPakExportLauncher (Export/PakExportLauncher.h), which runs this
 * commandlet as a subprocess.
 */
UCLASS()
class TURBOTWINEDITOR_API UTurboTwinPakExportCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UTurboTwinPakExportCommandlet();

	//~ Begin UCommandlet Interface
	virtual int32 Main(const FString& Params) override;
	//~ End UCommandlet Interface

private:
	/** One resolved slug's export inputs, gathered by LoadRecordForSlug before any cooking
	 *  starts — so a bad slug fails loudly up front ("error loudly if the
	 *  ImportRecord can't provide asset_id") rather than mid-batch. */
	struct FExportCandidate
	{
		FString Slug;
		FString DestPath;
		/** The slug's folder in the shared cook tree (Saved/Cooked/Windows/<Project>/<path of
		 *  DestPath relative to the project>). Walked for the pak, never deleted (see the pak loop). */
		FString CookedRoot;
		uint64 AssetId = 0;
		FString Format;
		FString ManifestPackagePath;
		FBox BoundsCm = FBox(ForceInit);
		/** UTurboTwinImportRecord::SourceRenditionId (0 = unknown/legacy record) — carried into
		 *  the pak's `.asset.json` lineage sidecar's optional `source_rendition_id` field. */
		uint64 SourceRenditionId = 0;
		/** UTurboTwinImportRecord::AssetName / SourceModule (empty on legacy records) — carried
		 *  into `.asset.json` as `asset_name` / `source_module` so the launcher converges on the
		 *  REAL name (the pak stem is the sanitized slug name) and refuses a cross-module publish. */
		FString AssetName;
		FString SourceModule;
		/** UTurboTwinImportRecord::ContentHash: the source rendition file this import came
		 *  from. Carried into `.asset.json` as `source_hash`. */
		FString SourceHash;
		/** True when the manifest carries payload actor classes — carried into
		 *  the `.asset.json` sidecar's `payload` flag so the launcher writes
		 *  `AssetMetadata key="payload"` (trust-model audit + client policy). */
		bool bHasPayloadActors = false;
	};

	/** -Slugs=a,b,c when present (comma-separated, trimmed, empties dropped); else -All
	 *  (every @p Root subfolder with an ImportRecord_* DataAsset on disk, per
	 *  FPackageName-resolved disk scan); else empty (caller logs usage and fails). */
	TArray<FString> ResolveRequestedSlugs(const TMap<FString, FString>& ParamMap, const TArray<FString>& Switches, const FString& Root) const;

	/** {Root}/{Slug}/'s ImportRecord_* DataAsset, read directly off disk (own process, no
	 *  live Spacetime — see class doc comment). When a slug has more than one format imported:
	 *  a non-empty @p PreferredFormat selects ImportRecord_{PreferredFormat} and ERRORS if
	 *  that record is absent (an explicit request must never silently cook another format —
	 *  the alphabetical tie-break exported a glb import when the usd one was meant, shifting
	 *  every placement); with no preference, picks the alphabetically-first
	 *  record (logged) as before.
	 *  Fills @p OutCandidate's AssetId / Format / SourceRenditionId (verbatim, 0 = legacy — NOT
	 *  re-derived from a live lookup, this commandlet has no Spacetime connection) / AssetName /
	 *  SourceModule.
	 *  @param ExportingModule The connected asset module the editor passed as -Module= (empty
	 *         when absent). A record stamped with a DIFFERENT module is refused: its ids belong
	 *         to another org and publishing it would transplant that org's content onto a
	 *         same-named asset here. Legacy records
	 *         (empty SourceModule) pass. */
	bool LoadRecordForSlug(const FString& Root, const FString& Slug, const FString& PreferredFormat, const FString& ExportingModule, FExportCandidate& OutCandidate) const;

	/** UTurboTwinImportSettings::DestinationRoot, or its documented default
	 *  ("/Game/TurboTwinImports") when the settings object or the property is empty. */
	FString ResolveDestinationRoot() const;

	/** -Map= mode: level pak export. Lists the base build's paks
	 *  (@p BaseBuildDir, empty = {ProjectSavedDir}/StagedBuilds/Windows), cooks @p MapPackage
	 *  (a .umap) unversioned into its own isolated tree {ProjectSavedDir}/LevelPaks/{MapStem}/,
	 *  keeps every cooked Content file (project, Engine and plugin Content alike, in the
	 *  chunk layout of the engine's own pakchunk*.pak with mount point "../../../") that the
	 *  base does not already ship (path plus SHA1, decompressed for compressed base entries)
	 *  and that is not under the import root or a plugin that on-demand import paks mount,
	 *  then writes {MapStem}.pak / .mount / .asset.json into @p PakOutputDir. Returns the
	 *  commandlet exit code. */
	int32 RunMapExport(const FString& MapPackage, const FString& BaseBuildDir, const FString& PakOutputDir) const;
};
