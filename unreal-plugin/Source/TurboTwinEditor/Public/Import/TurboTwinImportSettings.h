// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "TurboTwinImportSettings.generated.h"

/**
 * @brief Team-shared editor config for the Import tab: the
 * single settings object the Import tab renders as a details view (SImportConfigPanel,
 * Task 3) alongside an explicit Save button that calls `TryUpdateDefaultConfigFile()`.
 * Also self-registers under Project Settings -> Plugins -> TurboTwin Import as a bonus
 * surface, for free, via the same UDeveloperSettings mechanism as UTurboTwinSettings
 * (TurboTwinSettings.h:116-131) — but `config=Editor` (not `config=Game`), so it writes
 * `{Project}/Config/DefaultEditor.ini` on save, shared across the team via source control,
 * rather than the per-project `DefaultGame.ini`. Saving is USER-initiated only: nothing
 * in this increment writes the ini implicitly (the CDO's in-code defaults below are used
 * until someone explicitly clicks Save).
 */
UCLASS(config=Editor, defaultconfig, meta=(DisplayName="TurboTwin Import"))
class TURBOTWINEDITOR_API UTurboTwinImportSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	//~ Begin UDeveloperSettings Interface
	virtual FName GetCategoryName() const override { return FName("Plugins"); }
	//~ End UDeveloperSettings Interface

	/** Get the settings instance (the CDO — the same object the Import tab's details
	 *  view and Project Settings > Plugins > TurboTwin Import both edit). */
	static UTurboTwinImportSettings* Get();

	//~ Begin General Settings

	/**
	 * Download/Sync All become download -> import automatically. No per-row
	 * Import button exists in v1. When false, a downloaded rendition stops at the
	 * Downloaded row state; a cache-hit download still auto-imports if provenance says
	 * not-yet-imported (missing UTurboTwinImportRecord, or its ContentHash doesn't match
	 * the cached file's hash).
	 */
	UPROPERTY(config, EditAnywhere, Category = "General")
	bool bAutoImportAfterDownload = true;

	/**
	 * Root content path imported assets are placed under. Final per-asset destination is
	 * `{DestinationRoot}/{AssetSlug}/`; the folder is added to
	 * `.gitignore` (`unreal-project/Content/TurboTwinImports/`).
	 */
	UPROPERTY(config, EditAnywhere, Category = "General")
	FString DestinationRoot = TEXT("/Game/TurboTwinImports");

	/**
	 * Skip the payload confirmation dialog and ship every detected payload
	 * actor checked. The commandlet still logs each payload it records into a
	 * manifest, so the audit trail survives; this only removes the per-export
	 * prompt (useful for bulk Export All over a payload-heavy library).
	 */
	UPROPERTY(config, EditAnywhere, Category = "Export")
	bool bAutoAcceptPayloadActors = false;

	/**
	 * Installed TurboTwin launcher executable, used by the Assets tab's
	 * "Publish pak" button (spawns `package-on-demand` on a staged single-pak
	 * folder; the launcher holds the upload credentials, the editor never
	 * does). Empty = the standard install location,
	 * {UserDocuments}/TurboTwin/turbotwin-launcher.exe.
	 */
	UPROPERTY(config, EditAnywhere, Category = "Publish")
	FString LauncherExePath;

	/**
	 * Launcher profile (signed-in email or profile key) forwarded as
	 * `--profile`. One-shot launcher commands default to the most recently
	 * used profile, and a wrong-org token fails as an opaque connect timeout.
	 * Empty = the launcher profile signed in to this editor's WorkOS org
	 * (from the launcher's profile store), else the launcher default. Set it
	 * only to override that pick.
	 */
	UPROPERTY(config, EditAnywhere, Category = "Publish")
	FString LauncherProfile;

	/**
	 * Asset scope forwarded to package-on-demand as `--scope`. Only consulted
	 * when a pak has no `.asset.json` lineage and the launcher must MINT a new
	 * asset (a republish of an existing asset updates it regardless of scope).
	 * Usually the project slug; `turbotwin` means org-global.
	 */
	UPROPERTY(config, EditAnywhere, Category = "Publish")
	FString PublishScope = TEXT("turbotwin");

	//~ End General Settings

	//~ Begin GLB / Interchange Settings

	/**
	 * Combine every mesh in a GLB into a single static mesh — the only v1 import mode
	 * (per-part import is a follow-up). Maps to
	 * `UInterchangeGenericMeshPipeline::MeshPipeline->bCombineStaticMeshes`
	 * (InterchangeGenericMeshPipeline.h:56).
	 */
	UPROPERTY(config, EditAnywhere, Category = "GLB")
	bool bGlbCombineStaticMeshes = true;

	/**
	 * Build a Nanite representation for the combined GLB mesh. Maps to
	 * `UInterchangeGenericMeshPipeline::MeshPipeline->bBuildNanite`
	 * (InterchangeGenericMeshPipeline.h:107). That knob is static-mesh only, so imported
	 * skeletal meshes get Nanite enabled by a post-import pass instead (EnableSkeletalNanite).
	 */
	UPROPERTY(config, EditAnywhere, Category = "GLB")
	bool bGlbBuildNanite = true;

	/**
	 * Import materials referenced by the GLB. Maps to
	 * `UInterchangeGenericMeshPipeline::MaterialPipeline->bImportMaterials`
	 * (InterchangeGenericMaterialPipeline.h:76).
	 */
	UPROPERTY(config, EditAnywhere, Category = "GLB")
	bool bGlbImportMaterials = true;

	/**
	 * User-authored Interchange pipeline hooks, appended AFTER our configured
	 * default pipeline in every GLB import's `FImportAssetParameters::OverridePipelines`.
	 * Authored via Content Browser -> Interchange Pipeline (stock factories,
	 * InterchangePipelineFactories.h:123-138) — zero code required from us. Shape copied
	 * verbatim from Epic's `FInterchangePipelineStack::Pipelines`
	 * (InterchangeProjectSettings.h:34-35): `FSoftObjectPath`, NOT `TSoftObjectPtr`,
	 * because `AllowedClasses` spans three unrelated pipeline base classes.
	 */
	UPROPERTY(config, EditAnywhere, Category = "GLB",
		meta = (AllowedClasses = "/Script/InterchangeCore.InterchangePipelineBase, /Script/InterchangeEngine.InterchangeBlueprintPipelineBase, /Script/InterchangeEngine.InterchangePythonPipelineAsset"))
	TArray<FSoftObjectPath> GlbUserPipelines;

	//~ End GLB / Interchange Settings

	//~ Begin USD Settings

	/**
	 * Combine a USD import into fewer meshes by stamping `kind=component` on the staged
	 * copy's root prim and enabling the engine's kind-collapsing. Files that author their
	 * own kinds below the root still collapse per-kind (each becomes one mesh), and subtrees
	 * above `USD.MaxNumVerticesCollapsedMesh` (default 5,000,000) import per-part — an
	 * engine budget, not a bug; the import logs a warning either way.
	 *
	 * OFF = true per-part import: kind-collapsing is disabled ENTIRELY (not just the kind we
	 * write on the root: source files often author `kind=component` on their root themselves, which
	 * would otherwise collapse exactly as if this were on). Matches USDToNaniteCommandlet's
	 * behavior; a 500-part model imports as ~500 static meshes.
	 */
	UPROPERTY(config, EditAnywhere, Category = "USD")
	bool bUsdCombineViaKindStamp = true;

	/**
	 * Import only Render-purpose prims, skipping proxy geometry (the `_0`-duplicate
	 * source). Maps to `UUsdStageImportOptions::PurposesToImport = (int32)EUsdPurpose::Render`.
	 */
	UPROPERTY(config, EditAnywhere, Category = "USD")
	bool bUsdRenderPurposeOnly = true;

	/**
	 * Build a Nanite representation for the imported USD mesh. Maps to
	 * `UUsdStageImportOptions::NaniteTriangleThreshold` (1 when enabled; the option's
	 * default of INT32_MAX means off). Static meshes only; skeletal meshes are handled by
	 * the post-import EnableSkeletalNanite pass.
	 */
	UPROPERTY(config, EditAnywhere, Category = "USD")
	bool bUsdEnableNanite = true;

	/**
	 * Generate per-part convex-hull simple collision for imported USD meshes. Maps to
	 * `UUsdStageImportOptions::FallbackCollisionType` (ConvexHull when enabled, None when
	 * off). REQUIRED for runtime click selection of the twin's visual model: the selection
	 * line trace is simple-collision-only, and the importer's own default (None) both strips
	 * simple collision and sets bNeverNeedsCookedCollisionData — producing meshes no trace
	 * can ever hit, in the imported asset AND every pak exported from it. ConvexHull matches
	 * what USDToNanite-cooked paks always shipped with (AUsdStageActor's constructor
	 * default: one auto-fitted hull per mesh part). Only affects NEW imports — already
	 * imported assets keep their baked collision until re-imported.
	 */
	UPROPERTY(config, EditAnywhere, Category = "USD")
	bool bUsdGenerateCollision = true;

	//~ End USD Settings
};
