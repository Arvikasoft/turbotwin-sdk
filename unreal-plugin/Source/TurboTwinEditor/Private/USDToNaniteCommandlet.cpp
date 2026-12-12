// Copyright 2026 Arvikasoft.

#include "USDToNaniteCommandlet.h"
#include "Misc/EngineVersionComparison.h"

#include "ProjectSettings/TurboTwinSettings.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/StaticMesh.h"
#include "StaticMeshResources.h"
#include "Rendering/PositionVertexBuffer.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "UObject/SavePackage.h"
#include "UObject/Package.h"

#include "StaticMeshCompiler.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"
#include "Import/NaniteTranslucencySplit.h"

#include "AssetImportTask.h"
#include "IAssetTools.h"
#include "AssetToolsModule.h"
#include "EditorAssetLibrary.h"
#include "GenericPlatform/GenericPlatformProcess.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "PakFileUtilities.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"

#include "CookedUsdManifest.h"

namespace
{
	/** Return the host's Engine/Binaries/<subdir>/ path (e.g. "…/Binaries/Win64/").
	 *  Lets the cook commandlet run inside containers of different OSes without
	 *  baking "Win64" into the source. */
	static FString GetEngineBinariesHostDir()
	{
		// FPlatformProcess::GetBinariesSubdirectory() returns "Win64" / "Linux" / "Mac".
		return FPaths::Combine(FPaths::EngineDir(), TEXT("Binaries"), FPlatformProcess::GetBinariesSubdirectory());
	}

	/** Append the host's executable suffix (".exe" on Windows, "" elsewhere). */
	static FString HostExeName(const FString& StemNoSuffix)
	{
#if PLATFORM_WINDOWS
		return StemNoSuffix + TEXT(".exe");
#else
		return StemNoSuffix;
#endif
	}

	/** Post-pivot group AABB (cm, UE units) captured per asset stem during
	 *  ImportUSDFile. WritePakSidecars reads this for an accurate .bounds.json:
	 *  ComputeAssetUnionAABB (registry-only) can't see per-prim RelativeTransforms,
	 *  and USD bakes a ~0.001 scale into them, so the naive union over-reports the
	 *  model size by ~1000x. */
	static TMap<FString, FBox> GCookedGroupBoundsByStem;

	/** Compute the union axis-aligned bounding box (in cm, UE world units) of every
	 *  UStaticMesh persistent asset under `PackagePath`. FALLBACK only for the
	 *  cook→launcher bounds sidecar when import-phase group bounds weren't captured.
	 *  NOTE: ignores per-prim RelativeTransforms, so it over-reports any model whose
	 *  prims bake a scale into their transform — prefer GCookedGroupBoundsByStem. */
	static FBox ComputeAssetUnionAABB(const FString& PackagePath)
	{
		FBox Union(ForceInit);
		IAssetRegistry& Registry =
			FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();

		TArray<FAssetData> Assets;
		Registry.GetAssetsByPath(FName(*PackagePath), Assets, /*bRecursive=*/true);
		for (const FAssetData& Data : Assets)
		{
			if (UStaticMesh* Mesh = Cast<UStaticMesh>(Data.GetAsset()))
			{
				Union += Mesh->GetBoundingBox();
			}
		}
		return Union;
	}

	/** Emit the three cook→launcher sidecars (`.bounds.json`, `.hierarchy.json`,
	 *  `.dtmi.json`) alongside the produced pak.
	 *  - .bounds.json: union AABB of the cooked content (centimeters).
	 *  - .hierarchy.json: USD scene tree (currently a stub — the C++ extraction over
	 *    UE's USD plugin is a follow-up; the launcher treats it as optional).
	 *  - .dtmi.json: only emitted when the caller passed `-Dtmi=…` on the cmdline.
	 *
	 *  Failures here are non-fatal: the pak itself ships either way; consumers of
	 *  the sidecars (launcher's package-unreal flow) treat them as best-effort. */
	static void WritePakSidecars(
		const FString& PakOutputDir,
		const FString& Stem,
		const FString& PackagePath,
		const FString& OverrideDtmi,
		const FString& OverrideFormat)
	{
		// --- bounds.json (always emitted) ---
		{
			// Prefer the accurate post-pivot group AABB captured during import (it
			// honours per-prim RelativeTransforms / the USD ~0.001 scale). Fall back
			// to the registry union only when import-phase bounds weren't captured
			// (e.g. a non-USD path), which over-reports — log when used.
			FBox Box(ForceInit);
			if (const FBox* Captured = GCookedGroupBoundsByStem.Find(Stem))
			{
				Box = *Captured;
			}
			else
			{
				Box = ComputeAssetUnionAABB(PackagePath);
				UE_LOG(LogTemp, Warning, TEXT("  bounds for '%s': no import-phase group bounds captured — falling back to registry union (may over-report)"), *Stem);
			}
			const FVector Mn = Box.IsValid ? Box.Min : FVector::ZeroVector;
			const FVector Mx = Box.IsValid ? Box.Max : FVector::ZeroVector;
			const FString BoundsJson = FString::Printf(
				TEXT("{\n  \"min\": [%.6f, %.6f, %.6f],\n  \"max\": [%.6f, %.6f, %.6f],\n  \"units\": \"centimeters\"\n}\n"),
				Mn.X, Mn.Y, Mn.Z, Mx.X, Mx.Y, Mx.Z);
			const FString OutPath = FPaths::Combine(PakOutputDir, FString::Printf(TEXT("%s.bounds.json"), *Stem));
			if (!FFileHelper::SaveStringToFile(BoundsJson, *OutPath))
			{
				UE_LOG(LogTemp, Warning, TEXT("  bounds sidecar write failed: %s"), *OutPath);
			}
			else if (!Box.IsValid)
			{
				UE_LOG(LogTemp, Warning, TEXT("  bounds for '%s' empty (no mesh bounds captured)"), *Stem);
			}
		}

		// --- hierarchy.json ---
		// ImportUSDFile already writes the real per-asset hierarchy directly
		// from the in-memory `Entries` list (one node per cooked mesh prim
		// with path / parent_path / transform / triangle_count). Only fall
		// back to the empty-nodes stub if that import-phase write was skipped
		// or failed — keeps the launcher metadata channel populated even
		// when there's no usable hierarchy data.
		{
			const FString OutPath = FPaths::Combine(PakOutputDir, FString::Printf(TEXT("%s.hierarchy.json"), *Stem));
			if (!IFileManager::Get().FileExists(*OutPath))
			{
				const FString HierarchyJson =
					TEXT("{\n  \"nodes\": [],\n  \"units\": \"centimeters\"\n}\n");
				if (!FFileHelper::SaveStringToFile(HierarchyJson, *OutPath))
				{
					UE_LOG(LogTemp, Warning, TEXT("  hierarchy sidecar write failed: %s"), *OutPath);
				}
			}
		}

		// --- dtmi.json (only when -Dtmi was passed) ---
		if (!OverrideDtmi.IsEmpty())
		{
			const FString Format = OverrideFormat.IsEmpty() ? TEXT("pak") : OverrideFormat;
			const FString DtmiJson = FString::Printf(
				TEXT("{\n  \"dtmi\": \"%s\",\n  \"format\": \"%s\"\n}\n"),
				*OverrideDtmi, *Format);
			const FString OutPath = FPaths::Combine(PakOutputDir, FString::Printf(TEXT("%s.dtmi.json"), *Stem));
			if (!FFileHelper::SaveStringToFile(DtmiJson, *OutPath))
			{
				UE_LOG(LogTemp, Warning, TEXT("  dtmi sidecar write failed: %s"), *OutPath);
			}
		}
	}
} // anonymous namespace
#include "UObject/SoftObjectPath.h"
#include "Serialization/ArchiveReplaceObjectRef.h"
#include "Materials/MaterialInterface.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstance.h"
#include "Materials/MaterialExpressionTextureBase.h"
#include "Engine/Texture.h"
#include "Components/StaticMeshComponent.h"
#include "SceneTypes.h"
#include "Engine/StaticMeshSourceData.h"

#if WITH_USD_EDITOR_SUPPORT
#include "USDStageImportOptions.h"
#include "USDStageActor.h"
#include "USDAssetCache3.h"
#include "UsdWrappers/SdfLayer.h"
#include "UsdWrappers/UsdStage.h"
#endif

#if WITH_USD_EDITOR_SUPPORT
namespace
{
	/** Collect every composition dependency (sublayer / reference / payload) that the
	 *  composed stage FAILED to resolve, formatted one per entry for logging.
	 *
	 *  Why this exists: a USD reference whose target file is missing composes to an
	 *  empty prim. The stage still loads, every resolvable mesh still imports, and the
	 *  cook still produces a pak — just one silently missing a whole sub-assembly. USD
	 *  reports the failure only as a `LogUsd: Warning: TF_DIAGNOSTIC_WARNING_TYPE:` line
	 *  buried in thousands of lines of engine startup spam, so the run self-reports
	 *  "Errors: 0" and "Success".
	 *
	 *  Real case: a site export whose `<asset>/geo.usdc` references
	 *  `../../../../<Sub>/usd/assets/<Sub>/<Sub>.usd`, authored for a layout where every
	 *  model folder sits under `<export-root>/Models/`. The delivery left `<Sub>` at the
	 *  export root, so the reference resolved to a non-existent `Models/<Sub>/...`. That
	 *  sub-assembly — the single largest object in the asset — vanished from the pak
	 *  while the commandlet reported success on 11 of 12 meshes. This is the
	 *  same failure MODE as the `PurposesToLoad = Proxy` bug documented in ImportUSDFile
	 *  (96.5% of a model dropped, no warning): USD hands us less than the file promises,
	 *  and nothing checks.
	 *
	 *  Detection: for each layer that composed, ask USD for its authored composition
	 *  dependencies and prove each one landed somewhere real. A dependency is considered
	 *  RESOLVED if either (a) it names a layer that is itself in the stage's used-layer
	 *  set — the authoritative signal, and the one that stays correct under non-filesystem
	 *  asset resolvers and anonymous/in-memory layers — or (b) its computed absolute path
	 *  exists on disk, which covers a payload deliberately left unloaded. Only a
	 *  dependency failing BOTH is reported, so the check is conservative by construction:
	 *  it fires when geometry is genuinely absent, not merely when it is unloaded.
	 *
	 *  Returns the number of unresolved dependencies appended to OutUnresolved. */
	int32 CollectUnresolvedCompositionDeps(const UE::FUsdStage& Stage, TArray<FString>& OutUnresolved)
	{
		if (!Stage)
		{
			return 0;
		}

		// A layer identifier may be package-relative ("foo.usdz[bar/baz.usd]"). The
		// on-disk probe has to test the outer package file, not the inner path.
		auto OuterFileOf = [](const FString& Path) -> FString
		{
			int32 Bracket = INDEX_NONE;
			return Path.FindChar(TEXT('['), Bracket) ? Path.Left(Bracket) : Path;
		};

		auto NormalizeKey = [&OuterFileOf](const FString& Path) -> FString
		{
			// Case-fold: USD echoes back whatever casing the author wrote, but these are
			// compared against paths the resolver produced. Windows would otherwise miss.
			return FPaths::ConvertRelativePathToFull(OuterFileOf(Path)).ToLower();
		};

		const TArray<UE::FSdfLayer> UsedLayers = Stage.GetUsedLayers();

		TSet<FString> ResolvedLayerKeys;
		ResolvedLayerKeys.Reserve(UsedLayers.Num() * 2);
		for (const UE::FSdfLayer& Layer : UsedLayers)
		{
			const FString RealPath = Layer.GetRealPath();
			if (!RealPath.IsEmpty())
			{
				ResolvedLayerKeys.Add(NormalizeKey(RealPath));
			}
			const FString Identifier = Layer.GetIdentifier();
			if (!Identifier.IsEmpty())
			{
				ResolvedLayerKeys.Add(NormalizeKey(Identifier));
			}
		}

		TSet<FString> AlreadyReported;
		for (const UE::FSdfLayer& Layer : UsedLayers)
		{
			for (const FString& Dep : Layer.GetCompositionAssetDependencies())
			{
				if (Dep.IsEmpty())
				{
					continue;
				}

				const FString AbsPath = Layer.ComputeAbsolutePath(Dep);
				const FString Probe = AbsPath.IsEmpty() ? Dep : AbsPath;

				if (ResolvedLayerKeys.Contains(NormalizeKey(Probe)))
				{
					continue;	 // (a) it composed into the stage
				}
				if (!AbsPath.IsEmpty() && FPaths::FileExists(OuterFileOf(AbsPath)))
				{
					continue;	 // (b) on disk but not composed — e.g. an unloaded payload
				}

				// Report the authored path alongside the resolved one: the authored form
				// is what has to be fixed, the resolved form is what makes the breakage
				// obvious (it usually points at a folder that was moved or never shipped).
				const FString Entry = FString::Printf(
					TEXT("%s\n        authored as : %s\n        required by : %s"),
					AbsPath.IsEmpty() ? TEXT("<unresolvable>") : *AbsPath,
					*Dep,
					*Layer.GetIdentifier());

				bool bDuplicate = false;
				AlreadyReported.Add(Entry, &bDuplicate);
				if (!bDuplicate)
				{
					OutUnresolved.Add(Entry);
				}
			}
		}

		OutUnresolved.Sort();
		return OutUnresolved.Num();
	}

	/** Recursively collect all UStaticMeshComponents attached to an actor or
	 *  any of its child actors. The USD stage actor spawns per-prim child
	 *  actors via attachment, not UChildActorComponent, so we walk by hand. */
	void CollectMeshComponentsRecursive(AActor* Actor, TArray<UStaticMeshComponent*>& Out)
	{
		if (!Actor) return;
		TArray<UStaticMeshComponent*> Local;
		Actor->GetComponents<UStaticMeshComponent>(Local);
		Out.Append(Local);
		TArray<AActor*> Attached;
		Actor->GetAttachedActors(Attached);
		for (AActor* Child : Attached)
		{
			CollectMeshComponentsRecursive(Child, Out);
		}
	}

	/** Sanitize a string so it's safe as a package/asset name. */
	FString SanitizeName(const FString& In)
	{
		FString Out = In;
		const FString Invalid = FString(INVALID_OBJECTNAME_CHARACTERS) + FString(INVALID_LONGPACKAGE_CHARACTERS) + TEXT(" .");
		for (TCHAR& C : Out)
		{
			if (Invalid.Contains(FString(1, &C))) { C = TEXT('_'); }
		}
		return Out;
	}

	/** Duplicate a transient object into a new persistent package.
	 *  Returns the persisted duplicate (or null on failure). */
	template<typename T>
	T* DuplicateToPackage(T* Source, const FString& PackagePath, const FString& AssetName)
	{
		if (!Source)
		{
			return nullptr;
		}
		UPackage* Pkg = CreatePackage(*PackagePath);
		if (!Pkg)
		{
			UE_LOG(LogTemp, Warning, TEXT("    DuplicateToPackage: CreatePackage failed for %s"), *PackagePath);
			return nullptr;
		}
		Pkg->FullyLoad();

		T* Dup = DuplicateObject<T>(Source, Pkg, *AssetName);
		if (!Dup)
		{
			UE_LOG(LogTemp, Warning, TEXT("    DuplicateToPackage: DuplicateObject returned null for %s (%s → %s)"),
				*Source->GetName(), *Source->GetClass()->GetName(), *PackagePath);
			return nullptr;
		}
		// Clear RF_Transient — DuplicateObject copies all source flags, and
		// source assets come from the transient stage actor. Save would cancel
		// otherwise because transient objects aren't persistable.
		Dup->ClearFlags(RF_Transient);
		Dup->SetFlags(RF_Public | RF_Standalone);
		// Same cleanup for all subobjects the duplicate owns (mesh source
		// data, material expressions, etc. — any of them with RF_Transient
		// would still trip the save cancellation).
		ForEachObjectWithOuter(Dup, [](UObject* Sub)
		{
			Sub->ClearFlags(RF_Transient);
		}); // nested objects included by default on every engine version
		return Dup;
	}

	/** Save a package to disk. Skips the asset-registry round-trip that
	 *  UEditorAssetLibrary::SaveAsset requires. Returns true on success. */
	bool SavePackageToDisk(UPackage* Pkg)
	{
		if (!Pkg)
		{
			return false;
		}
		const FString PkgName = Pkg->GetName();
		FString Filename;
		if (!FPackageName::TryConvertLongPackageNameToFilename(PkgName, Filename, FPackageName::GetAssetPackageExtension()))
		{
			UE_LOG(LogTemp, Warning, TEXT("    SavePackageToDisk: cannot resolve filename for %s"), *PkgName);
			return false;
		}
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Filename), true);
		Pkg->MarkPackageDirty();
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.Error = GError;
		const FSavePackageResultStruct Result = UPackage::Save(Pkg, nullptr, *Filename, Args);
		if (Result.Result != ESavePackageResult::Success)
		{
			UE_LOG(LogTemp, Warning, TEXT("    SavePackageToDisk: UPackage::Save failed (result=%d) for %s"),
				static_cast<int32>(Result.Result), *PkgName);
			return false;
		}
		return true;
	}
}
#endif

UUSDToNaniteCommandlet::UUSDToNaniteCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UUSDToNaniteCommandlet::Main(const FString& Params)
{
#if !WITH_USD_EDITOR_SUPPORT
	UE_LOG(LogTemp, Error, TEXT("USDToNanite: USD plugin not available. Cannot import."));
	return 1;
#else

	// Parse parameters
	TArray<FString> Tokens;
	TArray<FString> Switches;
	TMap<FString, FString> ParamMap;
	ParseCommandLine(*Params, Tokens, Switches, ParamMap);

	FString SourceDir;
	if (!ParamMap.Contains(TEXT("SourceDir")))
	{
		UE_LOG(LogTemp, Error, TEXT("USDToNanite: -SourceDir is required."));
		UE_LOG(LogTemp, Display, TEXT("Usage: -run=USDToNanite -SourceDir=\"C:/Path/To/USD\" [-DestPath=\"/USDToNaniteImports/Models\"] [-PakOutputDir=\"C:/Paks\"] [-Overwrite] [-NoNanite] [-NoPivotCenterZ] [-NoPivotCenterXY] [-Unversioned] [-PerAssetCook] [-SkipComponentLayers] [-ExcludeStems=a,b,c] [-Purposes=render|proxy|guide] [-FallbackPercent=0.15]"));
		return 1;
	}
	SourceDir = ParamMap[TEXT("SourceDir")];
	FPaths::NormalizeDirectoryName(SourceDir);

	if (!FPaths::DirectoryExists(SourceDir))
	{
		UE_LOG(LogTemp, Error, TEXT("USDToNanite: SourceDir does not exist: %s"), *SourceDir);
		return 1;
	}

	DestContentPath = ParamMap.Contains(TEXT("DestPath"))
		? ParamMap[TEXT("DestPath")]
		: TEXT("/USDToNaniteImports/Models");

	while (DestContentPath.EndsWith(TEXT("/")))
	{
		DestContentPath.LeftChopInline(1);
	}

	// Default the pak output directory to the runtime loader's read path so a
	// CLI run with -PakOutputDir omitted still produces consumable paks
	// (the runtime loader scans UTurboTwinSettings::GetPakDirectory()). Pass
	// -PakOutputDir explicitly to override.
	PakOutputDir = ParamMap.Contains(TEXT("PakOutputDir"))
		? ParamMap[TEXT("PakOutputDir")]
		: GetDefault<UTurboTwinSettings>()->GetPakDirectory();

	// Optional sidecar hints (web-ingest flow). The cooker is normally invoked
	// per-asset against a single source USD, so it makes sense to thread a
	// single DTMI through. For batched cook of N USDs without DTMI plumbing,
	// leave -Dtmi unset and no .dtmi.json sidecars are written.
	OverrideDtmi   = ParamMap.Contains(TEXT("Dtmi"))   ? ParamMap[TEXT("Dtmi")]   : FString();
	OverrideFormat = ParamMap.Contains(TEXT("Format")) ? ParamMap[TEXT("Format")] : FString();

	bOverwrite = Switches.Contains(TEXT("Overwrite"));
	bEnableNanite = !Switches.Contains(TEXT("NoNanite"));
	bCenterPivotZ = !Switches.Contains(TEXT("NoPivotCenterZ"));
	bCenterPivotXY = !Switches.Contains(TEXT("NoPivotCenterXY"));
	bNonVersionedCook = Switches.Contains(TEXT("Unversioned"));
	bSkipComponentLayers = Switches.Contains(TEXT("SkipComponentLayers"));
	bAllowUnresolvedRefs = Switches.Contains(TEXT("AllowUnresolvedRefs"));

	// `-ExcludeStems=a,b,c` — drop specific assets by filename stem (case-insensitive).
	// For non-asset files a batch would otherwise cook: layout/aggregate USDs (one pak
	// duplicating every referenced asset), material-only libraries (empty paks), and
	// oversized scratch meshes. A single mesh above ~134M verts overflows int32 in UE's
	// mesh serialization and HARD-CRASHES the whole run — which, in a batched cook,
	// takes down every asset after it. Exclude such files here.
	ExcludeStems.Reset();
	if (ParamMap.Contains(TEXT("ExcludeStems")))
	{
		TArray<FString> ExTokens;
		ParamMap[TEXT("ExcludeStems")].ParseIntoArray(ExTokens, TEXT(","), true);
		for (FString Token : ExTokens)
		{
			Token.TrimStartAndEndInline();
			if (!Token.IsEmpty())
			{
				ExcludeStems.Add(Token);
			}
		}
	}

	// `-Purposes=render|proxy|guide` (pipe/comma separated). Defaults to Render alone —
	// see ImportUSDFile for why the engine's Proxy-only stage-actor default is wrong here.
	// `default`-purpose prims load regardless of this mask (EUsdPurpose::Default == 0).
	PurposesToLoad = (int32)EUsdPurpose::Render;
	if (ParamMap.Contains(TEXT("Purposes")))
	{
		TArray<FString> PurposeTokens;
		ParamMap[TEXT("Purposes")].ParseIntoArray(PurposeTokens, TEXT("|"), true);
		if (PurposeTokens.Num() == 1)
		{
			PurposeTokens.Reset();
			ParamMap[TEXT("Purposes")].ParseIntoArray(PurposeTokens, TEXT(","), true);
		}

		int32 Mask = 0;
		bool bBadToken = false;
		for (FString Token : PurposeTokens)
		{
			Token.TrimStartAndEndInline();
			if (Token.Equals(TEXT("render"), ESearchCase::IgnoreCase))     { Mask |= (int32)EUsdPurpose::Render; }
			else if (Token.Equals(TEXT("proxy"), ESearchCase::IgnoreCase)) { Mask |= (int32)EUsdPurpose::Proxy; }
			else if (Token.Equals(TEXT("guide"), ESearchCase::IgnoreCase)) { Mask |= (int32)EUsdPurpose::Guide; }
			else
			{
				UE_LOG(LogTemp, Error, TEXT("USDToNanite: -Purposes: unknown purpose '%s' (expected render|proxy|guide)"), *Token);
				bBadToken = true;
			}
		}
		if (bBadToken || Mask == 0)
		{
			UE_LOG(LogTemp, Error, TEXT("USDToNanite: -Purposes=\"%s\" is not usable; aborting rather than silently cooking the wrong geometry."),
				*ParamMap[TEXT("Purposes")]);
			return 1;
		}
		PurposesToLoad = Mask;
	}

	// Override the Nanite FallbackPercentTriangles applied to every Nanite-on
	// mesh (default 0.15). Range [0, 1]. The fallback path is hit on
	// Nanite-unsupported hardware and some shadow paths only, so the default
	// keeps paks small with minimal visual impact. Bump higher if customer
	// targets hit the fallback often.
	if (ParamMap.Contains(TEXT("FallbackPercent")))
	{
		const float Parsed = FCString::Atof(*ParamMap[TEXT("FallbackPercent")]);
		if (Parsed >= 0.0f && Parsed <= 1.0f)
		{
			FallbackPercentTriangles = Parsed;
		}
		else
		{
			UE_LOG(LogTemp, Warning, TEXT("USDToNanite: -FallbackPercent=%f out of range [0,1]; using default %f"),
				Parsed, FallbackPercentTriangles);
		}
	}
	// Default cook strategy is "batched": one cook covers every asset's
	// CookedManifest with N -Package= args, then the per-asset loop only
	// has to run UnrealPak per asset. Faster wall-clock in dev when
	// batch-importing many USDs (one cook startup vs N).
	// -PerAssetCook opts into the strict-isolation form: one cook per
	// asset (one -Package= each), so each asset's cook is fully scoped
	// to its own packages. Useful if the IoStore step is ever flipped on
	// (cook-scope == container-scope is required there) or if the
	// operator wants to re-cook a single asset surgically without
	// touching others.
	const bool bPerAssetCook = Switches.Contains(TEXT("PerAssetCook"));

	UE_LOG(LogTemp, Display, TEXT("============================================"));
	UE_LOG(LogTemp, Display, TEXT("USD to Nanite Batch Importer"));
	UE_LOG(LogTemp, Display, TEXT("============================================"));
	UE_LOG(LogTemp, Display, TEXT("  SourceDir    : %s"), *SourceDir);
	UE_LOG(LogTemp, Display, TEXT("  DestPath     : %s"), *DestContentPath);
	UE_LOG(LogTemp, Display, TEXT("  PakOutputDir : %s"), PakOutputDir.IsEmpty() ? TEXT("(disabled)") : *PakOutputDir);
	UE_LOG(LogTemp, Display, TEXT("  Overwrite    : %s"), bOverwrite ? TEXT("Yes") : TEXT("No"));
	UE_LOG(LogTemp, Display, TEXT("  Nanite       : %s"), bEnableNanite ? TEXT("Enabled") : TEXT("Disabled"));
	UE_LOG(LogTemp, Display, TEXT("  Pivot Center : XY=%s, Z-bottom=%s"),
		bCenterPivotXY ? TEXT("on") : TEXT("off"),
		bCenterPivotZ ? TEXT("on") : TEXT("off"));
	UE_LOG(LogTemp, Display, TEXT("  Versioned    : %s"), bNonVersionedCook ? TEXT("No (-Unversioned)") : TEXT("Yes (engine version baked into cooked assets)"));
	UE_LOG(LogTemp, Display, TEXT("  Sublayers    : %s"), bSkipComponentLayers
		? TEXT("Skipping component-builder geo/mtl/payload layers (-SkipComponentLayers)")
		: TEXT("Importing every USD found (default)"));
	UE_LOG(LogTemp, Display, TEXT("  Broken refs  : %s"), bAllowUnresolvedRefs
		? TEXT("WARN only — unresolved USD references will NOT fail the run (-AllowUnresolvedRefs)")
		: TEXT("FAIL the run (an unresolved reference means missing geometry in the pak)"));
	if (ExcludeStems.Num() > 0)
	{
		UE_LOG(LogTemp, Display, TEXT("  ExcludeStems : %s"), *FString::Join(ExcludeStems.Array(), TEXT(", ")));
	}
	{
		// Always log the mask: a wrong purpose silently swaps the model for its low-poly
		// stand-in, which is invisible until someone weighs the pak.
		TArray<FString> PurposeNames;
		if (PurposesToLoad & (int32)EUsdPurpose::Render) { PurposeNames.Add(TEXT("render")); }
		if (PurposesToLoad & (int32)EUsdPurpose::Proxy)  { PurposeNames.Add(TEXT("proxy")); }
		if (PurposesToLoad & (int32)EUsdPurpose::Guide)  { PurposeNames.Add(TEXT("guide")); }
		UE_LOG(LogTemp, Display, TEXT("  Purposes     : %s (+ always: purpose-less prims)"),
			*FString::Join(PurposeNames, TEXT("|")));
	}
	UE_LOG(LogTemp, Display, TEXT("  Cook strategy: %s"), bPerAssetCook ? TEXT("Per-asset (one cook per asset)") : TEXT("Batched (one cook for all assets, default)"));
	UE_LOG(LogTemp, Display, TEXT("  Fallback %%   : %.3f (Nanite FallbackPercentTriangles for opaque meshes)"), FallbackPercentTriangles);
	UE_LOG(LogTemp, Display, TEXT("============================================"));

	// Find all USD files
	TArray<FString> USDFiles = FindUSDFiles(SourceDir);
	if (USDFiles.Num() == 0)
	{
		UE_LOG(LogTemp, Warning, TEXT("USDToNanite: No USD files found in %s"), *SourceDir);
		return 0;
	}

	UE_LOG(LogTemp, Display, TEXT("Found %d USD file(s)."), USDFiles.Num());

	// Stem-uniqueness pre-check. Cook paths derive from the USD's filename
	// alone (no source-dir-relative subdir), so two source files sharing a
	// stem would race for the same <DestPath>/<stem>/ output and the asset
	// record's stem-keyed lookup couldn't distinguish them. Hard-fail here
	// rather than silently overwrite.
	{
		TMap<FString, FString> StemToFirstPath;
		bool bDuplicateFound = false;
		for (const FString& File : USDFiles)
		{
			const FString Stem = FPaths::GetBaseFilename(File);
			if (const FString* First = StemToFirstPath.Find(Stem))
			{
				UE_LOG(LogTemp, Error, TEXT("USDToNanite: duplicate stem '%s' under -SourceDir:"), *Stem);
				UE_LOG(LogTemp, Error, TEXT("  %s"), **First);
				UE_LOG(LogTemp, Error, TEXT("  %s"), *File);
				bDuplicateFound = true;
			}
			else
			{
				StemToFirstPath.Add(Stem, File);
			}
		}
		if (bDuplicateFound)
		{
			UE_LOG(LogTemp, Error, TEXT("USDToNanite: aborting — stems must be unique across the source tree (cook paths are stem-keyed). Rename the duplicates or split the run."));
			return 1;
		}
	}

	// Resolve the UsdStageImportFactory class once
	UClass* FactoryClass = LoadClass<UFactory>(
		nullptr, TEXT("/Script/USDStageImporter.UsdStageImportFactory"));
	if (!FactoryClass)
	{
		UE_LOG(LogTemp, Error, TEXT("USDToNanite: Failed to load UsdStageImportFactory class. Is USDImporter plugin enabled?"));
		return 1;
	}

	// Ensure PakOutputDir exists
	if (!PakOutputDir.IsEmpty())
	{
		IFileManager::Get().MakeDirectory(*PakOutputDir, true);
	}

	// Shared transient world for AUsdStageActor spawns. Cheaper than creating
	// one per USD file; gets torn down after Phase 1.
	UWorld* WalkWorld = UWorld::CreateWorld(EWorldType::EditorPreview, /*bInformEngine=*/false, TEXT("USDPrimWalkWorld"));

	// Phase 1: Import all USD files (import + pivot + nanite)
	struct FImportedAsset
	{
		FString PackagePath;
		FString Stem;
	};
	TArray<FImportedAsset> ImportedAssets;

	for (int32 i = 0; i < USDFiles.Num(); ++i)
	{
		const FString& FilePath = USDFiles[i];
		const FString Stem = FPaths::GetBaseFilename(FilePath);

		UE_LOG(LogTemp, Display, TEXT("[%d/%d] Processing: %s"), i + 1, USDFiles.Num(), *FPaths::GetCleanFilename(FilePath));

		int32 MeshesSaved = ImportUSDFile(WalkWorld, FilePath, Stem, FactoryClass);
		TotalFilesProcessed++;

		if (MeshesSaved >= 0)
		{
			TotalMeshesSaved += MeshesSaved;
			UE_LOG(LogTemp, Display, TEXT("  -> Saved %d mesh(es)"), MeshesSaved);

			const FString Pkg = FString::Printf(TEXT("%s/%s"), *DestContentPath, *Stem);
			ImportedAssets.Add({ Pkg, Stem });
		}
		else
		{
			TotalErrors++;
			UE_LOG(LogTemp, Error, TEXT("  -> FAILED"));
		}
	}

	if (WalkWorld)
	{
		WalkWorld->DestroyWorld(/*bBroadcastWorldDestroyedEvent=*/false);
		WalkWorld = nullptr;
	}

	// Phase 2: Cook + pak each asset.
	//
	// Two cook strategies, controlled by -PerAssetCook (default off, i.e.
	// batched):
	//
	//   Batched (default): one outer cook with N -Package= args produces
	//     loose files for every asset's packages (plus every shared
	//     dependency) under <Saved>/Cooked/<Platform>/<Project>/. The
	//     per-asset loop then only runs UnrealPak -Create per asset.
	//     Faster wall-clock for many-asset dev runs; identical to the
	//     pre-d792ef2df2 behaviour. Plain pak doesn't care about cook
	//     scope vs pak scope.
	//
	//   Per-asset (-PerAssetCook): one cook per asset, scoped to that
	//     asset's CookedManifest, then UnrealPak -Create. Each cook's
	//     manifest is fully self-contained, which is the precondition
	//     the IoStore writer needs (cook scope == container scope). Use
	//     when the IoStore step is flipped on or for surgical re-cooks
	//     of a single asset. Costs N fresh editor cook startups
	//     (~15-45s each) instead of one.
	//
	// The IoStore step (gated below by bExperimentalIoStore) only works
	// in the per-asset form. See iostore-investigation.md for the full
	// post-mortem. Today bExperimentalIoStore is false, so the cook
	// strategy choice is purely a dev-speed knob.
	if (!PakOutputDir.IsEmpty() && ImportedAssets.Num() > 0)
	{
		UE_LOG(LogTemp, Display, TEXT("============================================"));
		UE_LOG(LogTemp, Display, TEXT("Phase 2: Cook + Pak (%d asset(s), %s)"),
			ImportedAssets.Num(),
			bPerAssetCook ? TEXT("per-asset cook") : TEXT("batched cook"));
		UE_LOG(LogTemp, Display, TEXT("============================================"));

		// Batched cook (default): one outer cook covering every asset.
		// In per-asset mode this is skipped and each iteration does its
		// own cook below.
		if (!bPerAssetCook)
		{
			FString PackageArgs;
			for (const FImportedAsset& Asset : ImportedAssets)
			{
				PackageArgs += FString::Printf(
					TEXT(" -Package=%s/%s/CookedManifest"),
					*Asset.PackagePath, *Asset.Stem);
			}

			const FString BatchEditorCmd = FPaths::Combine(GetEngineBinariesHostDir(), HostExeName(TEXT("UnrealEditor-Cmd")));
			const TCHAR* BatchUnversionedFlag = bNonVersionedCook ? TEXT(" -Unversioned") : TEXT("");
			// -NullRHI: no GPU available inside the container; safe everywhere
			//          since a cook commandlet doesn't need an RHI.
			const FString BatchCookArgs = FString::Printf(
				TEXT("\"%s\" -run=Cook -TargetPlatform=Windows%s -NoIoStore%s -Unattended -NullRHI"),
				*FPaths::GetProjectFilePath(), *PackageArgs, BatchUnversionedFlag);

			UE_LOG(LogTemp, Display, TEXT("Batched cook of %d assets in single pass..."), ImportedAssets.Num());
			int32 BatchCookRet = -1;
			FPlatformProcess::ExecProcess(*BatchEditorCmd, *BatchCookArgs, &BatchCookRet, nullptr, nullptr);
			UE_LOG(LogTemp, Display, TEXT("Batched cook complete (exit %d)"), BatchCookRet);

			if (BatchCookRet != 0)
			{
				UE_LOG(LogTemp, Error, TEXT("Batched cook failed - skipping pak creation for all assets"));
				TotalErrors += ImportedAssets.Num();
				return TotalErrors > 0 ? 1 : 0;
			}
		}

		{
			// Pak each model from its own scoped cook output
			const FString ProjectName = FApp::GetProjectName();
			const FString UnrealPak = FPaths::Combine(GetEngineBinariesHostDir(), HostExeName(TEXT("UnrealPak")));
			const FString EditorCmd = FPaths::Combine(GetEngineBinariesHostDir(), HostExeName(TEXT("UnrealEditor-Cmd")));
			// -Unversioned strips engine-version metadata so paks load on any
			// compatible engine build; only forward it when bNonVersionedCook is set.
			const TCHAR* UnversionedFlag = bNonVersionedCook ? TEXT(" -Unversioned") : TEXT("");

			// IoStore (.utoc/.ucas) sibling-output is gated off. The full
			// implementation is intact below: per-asset cook (-Package=)
			// produces a correctly-scoped manifest, the in-process
			// ExecuteUnrealPak call with FCommandLine swap dispatches
			// -CreateGlobalContainer with all the args we figured out, and
			// the engine's runtime sibling-detection in
			// FPakPlatformFile::Mount would auto-mount the .utoc if we
			// produced one. Every variant (subprocess vs in-process,
			// multi-asset vs per-asset cook, with or without the .uexp
			// filter, with or without mount registration) hits the same
			// null deref at IoStoreWriter::WriteEntry:2028 in UE 5.6.
			// Diagnosing further requires a debugger or an upstream patch.
			constexpr bool bExperimentalIoStore = false;

			// Cook output roots + package store metadata. Both shared across
			// all per-asset IoStore invocations below:
			//   PlatformCookRoot = <Saved>/Cooked/<Platform>/        (passed as -CookedDirectory)
			//   ProjectCookRoot  = <PlatformCookRoot>/<Project>/      (where manifest + scriptobjects live)
			// The distinction matters: packagestore.manifest stores
			// filename entries with the project name as a path SEGMENT
			// (e.g. "<Project>/Intermediate/USDToNaniteImports/..."),
			// and FCookedPackageStore builds its lookup keys as
			// <CookedDir>/<RelativeFilename>. So -CookedDirectory must
			// be the platform root, NOT the project root, otherwise the
			// project name appears twice and no key ever matches the
			// actual on-disk file paths.
			//
			// The manifest is written by FLooseCookedPackageWriter (the
			// loose-file path that -NoIoStore selects in CookCommandlet)
			// and lists every cooked package's chunk id + dependency set.
			// UnrealPak -CreateGlobalContainer requires it to construct
			// the IoStore container.
			const FString PlatformCookRoot = FPaths::Combine(
				FPaths::ProjectSavedDir(), TEXT("Cooked/Windows"));
			const FString ProjectCookRoot = FPaths::Combine(
				PlatformCookRoot, ProjectName);
			const FString PackageStoreManifestPath = FPaths::Combine(
				ProjectCookRoot, TEXT("Metadata"), TEXT("packagestore.manifest"));
			const FString ScriptObjectsPath = FPaths::Combine(
				ProjectCookRoot, TEXT("Metadata"), TEXT("scriptobjects.bin"));
			// bHasIoStoreInputs is recomputed per iteration; a per-asset cook
			// rewrites the manifest each time, and a failed cook would leave
			// the previous iteration's manifest behind, which we must not
			// silently consume.

			// Bake every pak with a portable mount whose normalized path lives
			// under a synthetic "TurboTwinPaks/Content/" tree. The folder does
			// not have to exist on disk in any consumer; it only has to be
			// stable + project-name-agnostic so the runtime loader can register
			// the same path as a UFS root and FPackageName lookups resolve into
			// the pak's overlay. Each pak gets its own deep per-asset mount
			// (<prefix><DestContentPath stripped of leading slash>/<assetRel>/<stem>/)
			// so the runtime can pair one virtual sub-mount per pak via the
			// .mount sidecar (root derived from everything past /Content/).
			const FString PortablePakPrefix = TEXT("../../../TurboTwinPaks/Content/");

			// Project-rooted absolute path used to derive cook-output locations.
			const FString ProjectDirFull = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir());

			for (int32 i = 0; i < ImportedAssets.Num(); ++i)
			{
				const FImportedAsset& Asset = ImportedAssets[i];
				UE_LOG(LogTemp, Display, TEXT("[%d/%d] %s: %s"),
					i + 1, ImportedAssets.Num(),
					bPerAssetCook ? TEXT("Cooking + paking") : TEXT("Paking"),
					*Asset.Stem);

				// --- Per-asset cook (only when -PerAssetCook is set) ---
				// Scopes the cook to one asset + its hard dependencies, so the
				// resulting packagestore.manifest catalogues only this asset's
				// ~5-30 packages. That makes cook scope == container scope,
				// which is what the IoStore writer's invariants require.
				// In batched mode this is skipped; the outer cook above
				// already produced loose files for every asset.
				if (bPerAssetCook)
				{
					const FString CookPackageArg = FString::Printf(
						TEXT(" -Package=%s/%s/CookedManifest"),
						*Asset.PackagePath, *Asset.Stem);
					const FString CookArgs = FString::Printf(
						TEXT("\"%s\" -run=Cook -TargetPlatform=Windows%s -NoIoStore%s -Unattended"),
						*FPaths::GetProjectFilePath(), *CookPackageArg, UnversionedFlag);

					int32 CookRet = -1;
					FPlatformProcess::ExecProcess(*EditorCmd, *CookArgs, &CookRet, nullptr, nullptr);
					if (CookRet != 0)
					{
						UE_LOG(LogTemp, Error, TEXT("  Cook failed for %s (exit %d) - skipping pak/iostore"), *Asset.Stem, CookRet);
						TotalErrors++;
						continue;
					}
				}

				// IoStore inputs are produced by the cook (per-asset rewrites
				// the manifest each iteration; batched produced them once
				// upfront). Recheck either way in case a future change
				// removes them.
				const bool bHasIoStoreInputs =
					FPaths::FileExists(PackageStoreManifestPath) &&
					FPaths::FileExists(ScriptObjectsPath);
				if (!bHasIoStoreInputs)
				{
					UE_LOG(LogTemp, Warning,
						TEXT("  Missing IoStore inputs after cook for %s (packagestore.manifest or scriptobjects.bin under %s/Metadata) - IoStore container creation will be skipped for this asset. Pak will still mount but without IoStore acceleration."),
						*Asset.Stem, *ProjectCookRoot);
				}

				// Asset.PackagePath looks like "/<Root>/<Stem>" (e.g.
				// "/USDToNaniteImports/Models/aircraft_v1_hi" or, for legacy
				// callers, "/Game/TurboTwin/Models/aircraft_v1_hi"). Strip
				// only the leading slash so the namespace travels through into
				// the pak's baked mount path. The runtime sidecar parser
				// derives the registered virtual root from "everything past
				// /Content/", so keeping the namespace here keeps the
				// round-trip honest.
				FString AssetRelative = Asset.PackagePath;
				AssetRelative.RemoveFromStart(TEXT("/"));

				// Cook output mirrors the source's project-relative location
				// under <Saved>/Cooked/<Platform>/<Project>/. Resolve the
				// source parent dir via FPackageName so we work for /Game/,
				// plugin mounts, and runtime-registered virtual mounts alike.
				// The resulting CookedRoot is the single-leaf parent of the
				// duplicated-leaf folder; the StemPrefix strip below collapses
				// the inner <stem>/ when building filelist entries.
				FString SourceParentDir;
				if (!FPackageName::TryConvertLongPackageNameToFilename(
						Asset.PackagePath, SourceParentDir))
				{
					UE_LOG(LogTemp, Error, TEXT("  Could not resolve source disk path for %s"), *Asset.PackagePath);
					TotalErrors++;
					continue;
				}
				SourceParentDir = FPaths::ConvertRelativePathToFull(SourceParentDir);
				FString RelToProject = SourceParentDir;
				FPaths::MakePathRelativeTo(RelToProject, *(ProjectDirFull / TEXT("")));

				const FString CookedRoot = FPaths::Combine(
					FPaths::ProjectSavedDir(), TEXT("Cooked/Windows"), ProjectName, RelToProject);

				if (!FPaths::DirectoryExists(CookedRoot))
				{
					UE_LOG(LogTemp, Error, TEXT("  Cooked output not found: %s"), *CookedRoot);
					TotalErrors++;
					continue;
				}

				TArray<FString> CookedFiles;
				IFileManager::Get().FindFilesRecursive(CookedFiles, *CookedRoot, TEXT("*"), true, false);

				if (CookedFiles.Num() == 0)
				{
					UE_LOG(LogTemp, Error, TEXT("  No cooked files under: %s"), *CookedRoot);
					TotalErrors++;
					continue;
				}

				// Per-pak deep mount: <prefix><AssetRelative>/<stem>/, where
				// AssetRelative is the cook content path past the leading
				// virtual root (e.g. "USDToNaniteImports/Models/<stem>").
				// Cook output lives under <CookedRoot>/<stem>/ (the duplicated-
				// leaf folder produced by USD import). Filelist entries are
				// keyed leaf-relative to that deep mount so that
				// UnrealPak -MountPoint=<deep> bakes <deep> as the pak's mount
				// and stores entries like "CookedManifest.uasset",
				// "Materials/...", "StaticMeshes/...".
				const FString DeepPerAssetMount = FString::Printf(TEXT("%s%s/%s/"),
					*PortablePakPrefix, *AssetRelative, *Asset.Stem);
				const FString StemPrefix = Asset.Stem + TEXT("/");

				// Build response files. Two flavours, because the legacy pak
				// step and the IoStore step have different expectations:
				//
				//   ResponseFile (pak): every cooked file, listed individually.
				//     UnrealPak -Create packages each file at its mount path.
				//
				//   IoStoreResponseFile: only PackageHeader (.uasset) entries
				//     (and .ubulk, which IS a separate IoStore chunk type).
				//     The .uexp segment of a package is part of the same
				//     ExportBundleData chunk as its .uasset and gets pulled
				//     in implicitly via the .uasset path. Listing .uexp
				//     separately makes the IoStore writer queue an entry
				//     with no manifest mapping (warning "Failed to obtain
				//     package name") and then crash in WriteEntry during
				//     Flush when it derefs the missing linkage.
				const FString ResponseFile = FPaths::Combine(
					FPaths::ProjectIntermediateDir(), FString::Printf(TEXT("%s_filelist.txt"), *Asset.Stem));
				const FString IoStoreResponseFile = FPaths::Combine(
					FPaths::ProjectIntermediateDir(), FString::Printf(TEXT("%s_iostore_filelist.txt"), *Asset.Stem));

				TArray<FString> Lines;
				TArray<FString> IoStoreLines;
				for (const FString& File : CookedFiles)
				{
					FString Rel = File.Mid(CookedRoot.Len());
					while (Rel.StartsWith(TEXT("/")) || Rel.StartsWith(TEXT("\\"))) { Rel.RemoveAt(0); }
					Rel.ReplaceInline(TEXT("\\"), TEXT("/"));

					// Strip the duplicated-leaf "<stem>/" prefix so the entry's
					// path inside the pak is just the leaf-relative portion.
					if (Rel.StartsWith(StemPrefix, ESearchCase::IgnoreCase))
					{
						Rel.RightChopInline(StemPrefix.Len());
					}

					const FString MountPath = DeepPerAssetMount + Rel;

					FString Src = File;
					Src.ReplaceInline(TEXT("\\"), TEXT("/"));
					const FString Entry = FString::Printf(TEXT("\"%s\" \"%s\""), *Src, *MountPath);
					Lines.Add(Entry);

					if (Src.EndsWith(TEXT(".uasset"), ESearchCase::IgnoreCase) ||
						Src.EndsWith(TEXT(".ubulk"), ESearchCase::IgnoreCase))
					{
						IoStoreLines.Add(Entry);
					}
				}

				FFileHelper::SaveStringArrayToFile(Lines, *ResponseFile);
				FFileHelper::SaveStringArrayToFile(IoStoreLines, *IoStoreResponseFile);

				const FString PakOut = FPaths::Combine(PakOutputDir, FString::Printf(TEXT("%s.pak"), *Asset.Stem));
				if (FPaths::FileExists(PakOut)) { IFileManager::Get().Delete(*PakOut); }

				FString PakArgs = FString::Printf(
					TEXT("\"%s\" -Create=\"%s\" -MountPoint=\"%s\""),
					*PakOut, *ResponseFile, *DeepPerAssetMount);
				int32 PakRet = -1;
				FPlatformProcess::ExecProcess(*UnrealPak, *PakArgs, &PakRet, nullptr, nullptr);

				if (PakRet == 0 && FPaths::FileExists(PakOut))
				{
					const int64 PakSize = IFileManager::Get().FileSize(*PakOut);
					UE_LOG(LogTemp, Display, TEXT("  PAK CREATED: %s (%.1f KB, %d files)"),
						*PakOut, PakSize / 1024.0, CookedFiles.Num());
					TotalPaksCreated++;

					// IoStore container: UnrealPak -CreateGlobalContainer reads
					// the same per-asset response file and writes <stem>.utoc +
					// <stem>.ucas as siblings of the .pak. At runtime,
					// FPakPlatformFile::Mount auto-detects a sibling .utoc when
					// FCoreDelegates::MountPak fires and routes the container
					// through FIoDispatcher, so Nanite cluster streaming uses
					// the dispatcher path (lock-free chunk-based async I/O)
					// instead of FPakPlatformFile's per-file IBulkDataIORequest
					// path. No runtime code change required.
					//
					// Failure here is non-fatal: the engine's sibling check is
					// FileExists(*UtocPath) and gracefully skips IoStore mount
					// if the .utoc isn't there. So the pak still mounts and
					// loads, just without the dispatcher acceleration.
					//
					// bExperimentalIoStore is currently false; see the comment
					// at its declaration in Phase 2 setup above for why.
					if (bExperimentalIoStore && bHasIoStoreInputs)
					{
						// Strip the .pak extension to derive the IoStore base.
						// -CreateGlobalContainer writes <base>.utoc + <base>.ucas.
						FString IoStoreBase = PakOut;
						IoStoreBase.RemoveFromEnd(TEXT(".pak"));

						// Commands file format (verified against engine source
						// at IoStoreUtilities.cpp:9492-9550 and AutomationTool's
						// GetIoStoreCommandArguments): one container per LINE,
						// all key=value pairs on the same line with leading
						// dashes.
						const FString IoStoreCommands = FPaths::Combine(
							FPaths::ProjectIntermediateDir(),
							FString::Printf(TEXT("%s_iostore.txt"), *Asset.Stem));

						const FString IoCmdLine = FString::Printf(
							TEXT("-Output=\"%s.utoc\" -ContainerName=%s -ResponseFile=\"%s\""),
							*IoStoreBase, *Asset.Stem, *IoStoreResponseFile);
						FFileHelper::SaveStringToFile(IoCmdLine, *IoStoreCommands);

						// -CookedDirectory must point at the PROJECT cook root
						// (where Metadata/packagestore.manifest's package paths
						// resolve from), not the per-asset deep subdir. The
						// manifest catalogs every package; UnrealPak only
						// containerizes the subset listed in our response file.
						// We deliberately call ExecuteUnrealPak in-process instead
						// of spawning UnrealPak.exe. This editor commandlet has
						// the TurboTwinEditor module loaded, which means
						// /USDToNaniteImports/ is registered as a UFS mount and
						// FPackageName resolution works for our virtual paths.
						// UnrealPak.exe is a standalone tool that doesn't load
						// editor plugins, so it never had that context.
						//
						// IMPORTANT: ExecuteUnrealPak takes a CmdLine parameter
						// but CreateIoStoreContainerFiles (the inner call it
						// dispatches to for -CreateGlobalContainer) ignores
						// that parameter and parses FCommandLine::Get() (the
						// global). UnrealPak.exe sets the global via wmain;
						// in-process we have to temporarily swap it ourselves,
						// then restore it so the rest of the editor doesn't
						// see our IoStore args.
						const FString ProjectPath = FPaths::ConvertRelativePathToFull(
							FPaths::GetProjectFilePath());
						const FString IoStoreArgs = FString::Printf(
							TEXT("\"%s\" -CreateGlobalContainer=\"%s\" -CookedDirectory=\"%s\" -PackageStoreManifest=\"%s\" -ScriptObjects=\"%s\" -Commands=\"%s\""),
							*ProjectPath, *IoStoreBase, *PlatformCookRoot, *PackageStoreManifestPath, *ScriptObjectsPath, *IoStoreCommands);
						UE_LOG(LogTemp, Display, TEXT("  IoStore args: %s"), *IoStoreArgs);

						const FString SavedGlobalCmdLine = FCommandLine::Get();
						FCommandLine::Set(*IoStoreArgs);
						const bool bIoStoreOk = ExecuteUnrealPak(*IoStoreArgs);
						FCommandLine::Set(*SavedGlobalCmdLine);

						const int32 IoStoreRet = bIoStoreOk ? 0 : 1;
						const FString IoStoreStdOut; // captured via UE log instead

						const FString UtocPath = IoStoreBase + TEXT(".utoc");
						const FString UcasPath = IoStoreBase + TEXT(".ucas");
						if (IoStoreRet == 0 && FPaths::FileExists(UtocPath) && FPaths::FileExists(UcasPath))
						{
							const int64 UtocSize = IFileManager::Get().FileSize(*UtocPath);
							const int64 UcasSize = IFileManager::Get().FileSize(*UcasPath);
							UE_LOG(LogTemp, Display,
								TEXT("  IOSTORE CREATED: %s.utoc (%.1f KB) + %s.ucas (%.1f KB)"),
								*Asset.Stem, UtocSize / 1024.0, *Asset.Stem, UcasSize / 1024.0);
						}
						else
						{
							UE_LOG(LogTemp, Warning,
								TEXT("  IoStore creation failed for %s (UnrealPak exit %d). Pak will mount without IoStore acceleration."),
								*Asset.Stem, IoStoreRet);
							UE_LOG(LogTemp, Warning, TEXT("    Args: %s"), *IoStoreArgs);
							if (!IoStoreStdOut.IsEmpty())
							{
								UE_LOG(LogTemp, Warning, TEXT("    UnrealPak output:\n%s"), *IoStoreStdOut);
							}
						}
					}

					// Write a sidecar .mount file next to the .pak so the runtime
					// pak loader can register the matching UFS mount BEFORE
					// calling MountPak (the pak file system snapshots the
					// mount-validity decision at mount time).
					const FString MountSidecarPath = FPaths::Combine(PakOutputDir, FString::Printf(TEXT("%s.mount"), *Asset.Stem));
					FFileHelper::SaveStringToFile(DeepPerAssetMount, *MountSidecarPath);

					// Cook→launcher sidecars: bounds AABB (for runtime proxy cube
					// pre-mount), USD scene hierarchy, and the optional DTMI
					// pointer for the web-ingest flow. These are consumed by the
					// launcher's package-unreal flow and never ship at runtime
					// for OnDemand paks (mount info is uploaded to Spacetime).
					WritePakSidecars(PakOutputDir, Asset.Stem, Asset.PackagePath, OverrideDtmi, OverrideFormat);

					DeleteImportedContent(Asset.PackagePath);
				}
				else
				{
					UE_LOG(LogTemp, Error, TEXT("  UnrealPak failed (exit %d)"), PakRet);
					TotalErrors++;
				}
			}
		}
	}

	// Summary
	UE_LOG(LogTemp, Display, TEXT("============================================"));
	UE_LOG(LogTemp, Display, TEXT("Import Complete"));
	UE_LOG(LogTemp, Display, TEXT("  Files processed : %d"), TotalFilesProcessed);
	UE_LOG(LogTemp, Display, TEXT("  Meshes saved    : %d"), TotalMeshesSaved);
	UE_LOG(LogTemp, Display, TEXT("  Meshes split    : %d (mixed translucent + opaque source meshes split into Nanite halves)"), TotalMeshesSplit);
	UE_LOG(LogTemp, Display, TEXT("  Paks created    : %d"), TotalPaksCreated);
	UE_LOG(LogTemp, Display, TEXT("  Errors          : %d"), TotalErrors);

	// Kept as its own counter rather than folded into TotalErrors: these assets DID
	// import, cook and pak — they are just incomplete. A reader scanning the summary
	// needs to tell "nothing was produced" apart from "something was produced and it
	// is missing geometry", because only the second one silently reaches customers.
	if (TotalUnresolvedRefs > 0)
	{
		EmitUnresolvedLine(FString::Printf(
			TEXT("  Unresolved refs : %d  <-- PAKS ARE INCOMPLETE (missing referenced geometry)%s"),
			TotalUnresolvedRefs,
			bAllowUnresolvedRefs ? TEXT(" [not failing the run: -AllowUnresolvedRefs]") : TEXT("")));
	}
	else
	{
		UE_LOG(LogTemp, Display, TEXT("  Unresolved refs : 0"));
	}
	UE_LOG(LogTemp, Display, TEXT("============================================"));

	const bool bFailForUnresolved = TotalUnresolvedRefs > 0 && !bAllowUnresolvedRefs;
	return (TotalErrors > 0 || bFailForUnresolved) ? 1 : 0;

#endif // WITH_USD_EDITOR_SUPPORT
}

// Deliberately outside WITH_USD_EDITOR_SUPPORT: plain logging, no USD types, and the
// declaration in the header is unconditional.
void UUSDToNaniteCommandlet::EmitUnresolvedLine(const FString& Line) const
{
	if (bAllowUnresolvedRefs)
	{
		UE_LOG(LogTemp, Warning, TEXT("%s"), *Line);
	}
	else
	{
		UE_LOG(LogTemp, Error, TEXT("%s"), *Line);
	}
}

#if WITH_USD_EDITOR_SUPPORT

int32 UUSDToNaniteCommandlet::ImportUSDFile(UWorld* World, const FString& USDFilePath, const FString& Stem, UClass* FactoryClass)
{
	(void)FactoryClass; // No longer used — AUsdStageActor replaces UsdStageImportFactory.

	const FString DestPackage = FString::Printf(TEXT("%s/%s"), *DestContentPath, *Stem);
	const FString AssetBaseDir = DestPackage / Stem;
	const FString MeshDir = AssetBaseDir / TEXT("StaticMeshes");
	const FString MaterialDir = AssetBaseDir / TEXT("Materials");
	const FString TextureDir = AssetBaseDir / TEXT("Textures");

	if (!bOverwrite && UEditorAssetLibrary::DoesDirectoryExist(AssetBaseDir))
	{
		UE_LOG(LogTemp, Display, TEXT("    Skipping (already exists): %s"), *AssetBaseDir);
		return 0;
	}

	if (!World)
	{
		UE_LOG(LogTemp, Error, TEXT("  ImportUSDFile: no world context — cannot spawn AUsdStageActor"));
		return -1;
	}

	// --- Parse the USD via AUsdStageActor (same path the runtime USD loader uses) ---
	// Transient meshes stay in local space with transforms on components. We then
	// DuplicateObject each transient asset into a persistent package and fix up
	// cross-references, so the manifest can reference real /Game/... assets.
	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Spawn.ObjectFlags = RF_Transient;
	AUsdStageActor* StageActor = World->SpawnActor<AUsdStageActor>(Spawn);
	if (!StageActor)
	{
		UE_LOG(LogTemp, Error, TEXT("  Failed to spawn AUsdStageActor for %s"), *USDFilePath);
		return -1;
	}

	UUsdAssetCache3* AssetCache = NewObject<UUsdAssetCache3>(GetTransientPackage());
	StageActor->SetUsdAssetCache(AssetCache);

	// Disable prim-kind-based subtree collapsing BEFORE loading the stage, so
	// each prim produces its own UStaticMeshComponent. Default is true and
	// would collapse the whole stage into a single SM_root.
	StageActor->SetUsePrimKindsForCollapsing(false);

	// Pick the USD purposes to load BEFORE SetRootLayer — this decides which prims are
	// composed at all, not merely which are kept afterwards.
	//
	// AUsdStageActor's constructor defaults PurposesToLoad to EUsdPurpose::Proxy ALONE
	// (Engine USDStageActor.cpp). That is the wrong end of the pipe for a cook: `proxy` is
	// the cheap stand-in a DCC publishes for viewport scrubbing; `render` is the real
	// geometry. The engine is inconsistent here — FUsdMeshConversionOptions defaults to
	// Render, and UUsdStageImportOptions to all four purposes — so the stage actor's
	// Proxy-only default is the outlier, and it is the one this commandlet inherits.
	//
	// The filter is `EnumHasAllFlags(PurposesToLoad, GetPurpose(Prim))`, i.e.
	// `(Mask & Purpose) == Purpose`, and EUsdPurpose::Default is 0 — so a prim with no
	// authored purpose passes ANY mask. That is why this went unnoticed: flat exports
	// (dozens of per-model USDs) author no purpose at all, so nothing was ever filtered.
	// The first component-builder publish exposed it — a site's plant USD carries
	// `proxy` (1 mesh, 322k tris) and `render` (15 meshes, 8.97M tris), and the Proxy-only
	// default silently imported the 322k-tri stand-in: 96.5% of the model dropped, no
	// warning, an 848 MB source producing an 11 MB pak.
	//
	// Render-only, not Render|Proxy: a component-builder asset authors BOTH, so including
	// Proxy would import the stand-in *and* the render meshes into one pak (duplicate
	// overlapping geometry). Purpose-less prims still load either way.
	StageActor->SetPurposesToLoad(PurposesToLoad);

	StageActor->SetRootLayer(USDFilePath);

	// USD parse + child-actor spawn is async. Wait until the component count
	// stabilizes (same count for 4 consecutive ticks) — better than breaking on
	// "first mesh seen", which races with later prims still being spawned.
	int32 LastCount = -1;
	int32 StableFor = 0;
	for (int32 Attempt = 0; Attempt < 40; ++Attempt)
	{
		TickEngine(1);
		TArray<UStaticMeshComponent*> Probe;
		CollectMeshComponentsRecursive(StageActor, Probe);
		int32 ValidCount = 0;
		for (UStaticMeshComponent* C : Probe) { if (C && C->GetStaticMesh()) { ++ValidCount; } }
		if (ValidCount > 0 && ValidCount == LastCount) { if (++StableFor >= 4) { break; } }
		else { StableFor = 0; }
		LastCount = ValidCount;
	}

	// Prove the stage composed everything it claims to need BEFORE we spend a cook on
	// it. A missing reference target yields an empty prim, not an error: without this
	// check the run imports whatever survived, paks it, and reports success — see
	// CollectUnresolvedCompositionDeps for the case that motivated it.
	{
		TArray<FString> Unresolved;
		const int32 NumUnresolved = CollectUnresolvedCompositionDeps(StageActor->GetUsdStage(), Unresolved);
		if (NumUnresolved > 0)
		{
			TotalUnresolvedRefs += NumUnresolved;

			// Severity has to be chosen at runtime, and it is load-bearing:
			// UnrealEditor-Cmd exits non-zero whenever ANY Error-severity line was
			// logged, whatever Main returns. Logging these as errors under
			// -AllowUnresolvedRefs would therefore defeat the flag entirely (verified:
			// the run still ended "Failure - 4 error(s)" with Main returning 0). Under
			// the flag the operator has accepted the condition, so Warning is also the
			// honest severity; without it, Error.
			EmitUnresolvedLine(FString::Printf(
				TEXT("  %d unresolved USD composition dependenc%s in '%s' — the pak WILL be missing geometry:"),
				NumUnresolved, NumUnresolved == 1 ? TEXT("y") : TEXT("ies"), *Stem));
			for (const FString& Entry : Unresolved)
			{
				EmitUnresolvedLine(FString::Printf(TEXT("      %s"), *Entry));
			}
			EmitUnresolvedLine(
				TEXT("      (a relative reference resolves against the layer that authored it — "
					 "check the referenced asset folder sits where the export laid it out)"));
		}
	}

	TArray<UStaticMeshComponent*> MeshComps;
	CollectMeshComponentsRecursive(StageActor, MeshComps);
	const FTransform StageWorld = StageActor->GetActorTransform();

	struct FCapturedEntry
	{
		FString PrimPath;
		UStaticMesh* PersistentMesh = nullptr;
		FTransform RelativeTransform;
		TArray<UMaterialInterface*> PersistentMaterials;
	};

	TMap<UStaticMesh*, UStaticMesh*> MeshMap;
	TMap<UMaterialInterface*, UMaterialInterface*> MaterialMap;
	TMap<UTexture*, UTexture*> TextureMap;
	TArray<FCapturedEntry> Entries;
	TArray<UStaticMesh*> PersistentMeshes;
	TArray<FString> PersistentMeshPackagePaths;
	TArray<UObject*> DuplicatedAssetsForFixup;

	auto PersistTexture = [&](UTexture* Src) -> UTexture*
	{
		if (!Src) return nullptr;
		if (UTexture** Cached = TextureMap.Find(Src)) return *Cached;
		const FString Name = FString::Printf(TEXT("T_%s_%d"), *SanitizeName(Src->GetName()), TextureMap.Num());
		const FString PkgPath = TextureDir / Name;
		UTexture* P = DuplicateToPackage<UTexture>(Src, PkgPath, Name);
		TextureMap.Add(Src, P);
		return P;
	};

	// Collect every texture referenced by a material — param overrides on
	// instances, base-material expressions, and compiled-shader textures. Any
	// one source alone misses cases (e.g. GetUsedTextures is empty for
	// uncompiled materials; param-bound textures on MI don't appear as
	// expressions; expressions on base material don't show parameter
	// overrides). Union all three sources so the replacement map is complete
	// before fix-up rewrites the duplicated material's refs.
	auto CollectAllTextures = [](UMaterialInterface* Src, TArray<UTexture*>& Out)
	{
		if (!Src) return;

		// 1. UMaterialInstance parameter overrides — where the USD plugin
		//    actually binds UsdPreviewSurface texture inputs.
		if (UMaterialInstance* MI = Cast<UMaterialInstance>(Src))
		{
			for (const FTextureParameterValue& P : MI->TextureParameterValues)
			{
				if (P.ParameterValue) { Out.AddUnique(P.ParameterValue); }
			}
		}

		// 2. Base UMaterial expression graph — catches textures wired directly
		//    into the graph that aren't exposed as parameters.
		if (UMaterial* Mat = Src->GetMaterial())
		{
			for (UMaterialExpression* Expr : Mat->GetExpressions())
			{
				if (UMaterialExpressionTextureBase* TexExpr = Cast<UMaterialExpressionTextureBase>(Expr))
				{
					if (TexExpr->Texture) { Out.AddUnique(TexExpr->Texture); }
				}
			}
		}

		// 3. GetUsedTextures — compiled-shader texture set. Usually a subset
		//    of (1)+(2) but can surface dependencies we missed.
		TArray<UTexture*> UsedTextures;
#if UE_VERSION_OLDER_THAN(5, 7, 0)
		Src->GetUsedTextures(UsedTextures, EMaterialQualityLevel::High, true, ERHIFeatureLevel::SM5, true);
#else
		// Unset optionals = all quality levels and shader platforms, matching the old bAll* = true call
		Src->GetUsedTextures(UsedTextures);
#endif
		for (UTexture* Tex : UsedTextures)
		{
			if (Tex) { Out.AddUnique(Tex); }
		}
	};

	auto PersistMaterial = [&](UMaterialInterface* Src) -> UMaterialInterface*
	{
		if (!Src) return nullptr;
		if (UMaterialInterface** Cached = MaterialMap.Find(Src)) return *Cached;
		const FString Name = FString::Printf(TEXT("MI_%s_%d"), *SanitizeName(Src->GetName()), MaterialMap.Num());
		const FString PkgPath = MaterialDir / Name;
		UMaterialInterface* P = DuplicateToPackage<UMaterialInterface>(Src, PkgPath, Name);
		MaterialMap.Add(Src, P);
		if (P)
		{
			DuplicatedAssetsForFixup.Add(P);
			TArray<UTexture*> AllTextures;
			CollectAllTextures(Src, AllTextures);
			for (UTexture* Tex : AllTextures) { PersistTexture(Tex); }
			UE_LOG(LogTemp, Verbose, TEXT("    Material '%s' → persisted %d texture(s)"),
				*Src->GetName(), AllTextures.Num());
		}
		return P;
	};

	for (UStaticMeshComponent* Comp : MeshComps)
	{
		if (!Comp || !Comp->GetStaticMesh()) continue;
		UStaticMesh* TransientMesh = Comp->GetStaticMesh();

		// Dedup: same mesh may be referenced by multiple prim components.
		UStaticMesh* PMesh = nullptr;
		if (UStaticMesh** Cached = MeshMap.Find(TransientMesh))
		{
			PMesh = *Cached;
		}
		else
		{
			const FString Name = FString::Printf(TEXT("SM_%s_%d"), *SanitizeName(TransientMesh->GetName()), MeshMap.Num());
			const FString PkgPath = MeshDir / Name;
			PMesh = DuplicateToPackage<UStaticMesh>(TransientMesh, PkgPath, Name);
			if (PMesh)
			{
				MeshMap.Add(TransientMesh, PMesh);
				PersistentMeshes.Add(PMesh);
				PersistentMeshPackagePaths.Add(PkgPath);
				DuplicatedAssetsForFixup.Add(PMesh);
			}
		}
		if (!PMesh) continue;

		TArray<UMaterialInterface*> CompMaterials;
		const int32 NumMats = Comp->GetNumMaterials();
		CompMaterials.Reserve(NumMats);
		for (int32 i = 0; i < NumMats; ++i)
		{
			CompMaterials.Add(PersistMaterial(Comp->GetMaterial(i)));
		}

		FCapturedEntry Entry;
		Entry.PrimPath = StageActor->GetSourcePrimPath(Comp);
		if (Entry.PrimPath.IsEmpty()) Entry.PrimPath = Comp->GetName();
		Entry.PersistentMesh = PMesh;
		Entry.RelativeTransform = Comp->GetComponentTransform().GetRelativeTransform(StageWorld);
		Entry.PersistentMaterials = MoveTemp(CompMaterials);
		Entries.Add(MoveTemp(Entry));
	}

	StageActor->Destroy();

	if (PersistentMeshes.Num() == 0)
	{
		UE_LOG(LogTemp, Warning, TEXT("  No meshes captured from %s"), *USDFilePath);
		return 0;
	}

	// --- hierarchy.json --------------------------------------------------------
	// Walk Entries (one per cooked mesh prim) and emit one node entry per
	// prim. `path` = USD prim path captured via AUsdStageActor::GetSourcePrimPath;
	// `parent_path` derived from `path` (drop the last `/...` segment);
	// transform = the recorded RelativeTransform (vs the stage root); triangle
	// count = the mesh's source LOD0 triangle count. Custom USD attributes
	// (`properties`) are deferred until a UE 5.6 USD API audit confirms the
	// surface — empty for v1, which still beats the previous `{ "nodes": [] }`
	// stub and unblocks the launcher's `AssetMetadata key="hierarchy"` channel.
	if (!PakOutputDir.IsEmpty() && Entries.Num() > 0)
	{
		auto PrimParent = [](const FString& Path) -> FString
		{
			if (Path.IsEmpty() || Path == TEXT("/")) return FString();
			int32 LastSlash = INDEX_NONE;
			if (Path.FindLastChar('/', LastSlash) && LastSlash > 0)
			{
				return Path.Left(LastSlash);
			}
			return FString();
		};
		auto PrimName = [](const FString& Path) -> FString
		{
			if (Path.IsEmpty()) return FString();
			int32 LastSlash = INDEX_NONE;
			if (Path.FindLastChar('/', LastSlash) && LastSlash + 1 < Path.Len())
			{
				return Path.Mid(LastSlash + 1);
			}
			return Path;
		};
		auto MeshTriangleCount = [](UStaticMesh* M) -> int32
		{
			if (!M) return 0;
			if (const FMeshDescription* Desc = M->GetMeshDescription(0))
			{
				return Desc->Triangles().Num();
			}
			return 0;
		};

		FString Json;
		Json.Reserve(Entries.Num() * 256 + 64);
		Json += TEXT("{\n  \"nodes\": [\n");
		for (int32 EntryIdx = 0; EntryIdx < Entries.Num(); ++EntryIdx)
		{
			const FCapturedEntry& E = Entries[EntryIdx];
			const FString Path  = E.PrimPath;
			const FString Name  = PrimName(Path);
			const FString Parent = PrimParent(Path);
			const FVector  T = E.RelativeTransform.GetTranslation();
			const FQuat    R = E.RelativeTransform.GetRotation();
			const FVector  S = E.RelativeTransform.GetScale3D();
			const int32    TriCount = MeshTriangleCount(E.PersistentMesh);

			auto Escape = [](const FString& In) -> FString
			{
				FString Out = In;
				Out.ReplaceInline(TEXT("\\"), TEXT("\\\\"));
				Out.ReplaceInline(TEXT("\""), TEXT("\\\""));
				return Out;
			};

			Json += FString::Printf(
				TEXT("    {\n")
				TEXT("      \"path\": \"%s\",\n")
				TEXT("      \"name\": \"%s\",\n")
				TEXT("      \"parent_path\": \"%s\",\n")
				TEXT("      \"node_type\": \"Mesh\",\n")
				TEXT("      \"translate\": [%.6f, %.6f, %.6f],\n")
				TEXT("      \"rotate\": [%.6f, %.6f, %.6f, %.6f],\n")
				TEXT("      \"scale\": [%.6f, %.6f, %.6f],\n")
				TEXT("      \"mesh_triangle_count\": %d,\n")
				TEXT("      \"properties\": {}\n")
				TEXT("    }%s\n"),
				*Escape(Path), *Escape(Name), *Escape(Parent),
				T.X, T.Y, T.Z,
				R.X, R.Y, R.Z, R.W,
				S.X, S.Y, S.Z,
				TriCount,
				(EntryIdx + 1 < Entries.Num()) ? TEXT(",") : TEXT(""));
		}
		Json += TEXT("  ],\n  \"units\": \"centimeters\"\n}\n");

		const FString HierarchyPath = FPaths::Combine(PakOutputDir, FString::Printf(TEXT("%s.hierarchy.json"), *Stem));
		if (!FFileHelper::SaveStringToFile(Json, *HierarchyPath))
		{
			UE_LOG(LogTemp, Warning, TEXT("  hierarchy sidecar write failed: %s"), *HierarchyPath);
		}
	}

	// --- Cross-reference fixup ---
	// Duplicated meshes/materials still point at transient textures/materials
	// by default. Build a transient→persistent map and rewrite references.
	TMap<UObject*, UObject*> ReplacementMap;
	for (const auto& KV : MeshMap) { ReplacementMap.Add(KV.Key, KV.Value); }
	for (const auto& KV : MaterialMap) { ReplacementMap.Add(KV.Key, KV.Value); }
	for (const auto& KV : TextureMap) { ReplacementMap.Add(KV.Key, KV.Value); }
	for (UObject* Obj : DuplicatedAssetsForFixup)
	{
		if (!Obj) continue;
		FArchiveReplaceObjectRef<UObject> Replace(Obj, ReplacementMap, EArchiveReplaceObjectFlags::IgnoreOuterRef);
	}

	// --- Classify each persistent mesh's material slots by blend mode ---
	// Per-mesh bitmask drives both Phase 3 splitting (mixed meshes) and the
	// Nanite-settings branch below (all-translucent meshes get bEnabled=false).
	TMap<UStaticMesh*, TArray<bool>> MeshTranslucencyBitmask;
	int32 SlotsTotal = 0;
	int32 SlotsTranslucent = 0;
	int32 MeshesAllOpaque = 0;
	int32 MeshesAllTranslucent = 0;
	int32 MeshesMixed = 0;
	for (UStaticMesh* Mesh : PersistentMeshes)
	{
		if (!Mesh) continue;
		TArray<bool>& Bitmask = MeshTranslucencyBitmask.Add(Mesh);
		TurboTwinNaniteSplit::ClassifyMaterialSlots(Mesh, Bitmask);
		int32 LocalTrans = 0;
		for (bool b : Bitmask) { if (b) { ++LocalTrans; } }
		SlotsTotal += Bitmask.Num();
		SlotsTranslucent += LocalTrans;
		if (Bitmask.Num() == 0 || LocalTrans == 0)            { ++MeshesAllOpaque; }
		else if (LocalTrans == Bitmask.Num())                 { ++MeshesAllTranslucent; }
		else                                                  { ++MeshesMixed; }
	}
	UE_LOG(LogTemp, Display, TEXT("  Material classification: %d mesh(es), %d slot(s), %d translucent slot(s) [opaque=%d, translucent=%d, mixed=%d]"),
		PersistentMeshes.Num(), SlotsTotal, SlotsTranslucent,
		MeshesAllOpaque, MeshesAllTranslucent, MeshesMixed);

	// --- Split mixed meshes into opaque + translucent halves ---
	// Each split produces two new persistent UStaticMesh assets. The source
	// (mixed) mesh is dropped from PersistentMeshes / Entries and never saved,
	// so it doesn't appear in the asset registry or on disk. Both halves
	// inherit the source's RelativeTransform via Entries-rewriting below, so
	// the pivot pass naturally keeps them co-located.
	if (MeshesMixed > 0)
	{
		TMap<UStaticMesh*, TurboTwinNaniteSplit::FMeshSplitResult> SplitMap;
		TArray<UStaticMesh*> NewPersistentMeshes;
		NewPersistentMeshes.Reserve(PersistentMeshes.Num() + MeshesMixed);

		int32 MeshesSplit = 0;
		for (UStaticMesh* Mesh : PersistentMeshes)
		{
			const TArray<bool>* Bitmask = Mesh ? MeshTranslucencyBitmask.Find(Mesh) : nullptr;
			if (!Mesh || !Bitmask || Bitmask->Num() == 0)
			{
				if (Mesh) NewPersistentMeshes.Add(Mesh);
				continue;
			}
			int32 LocalTrans = 0;
			for (bool b : *Bitmask) { if (b) { ++LocalTrans; } }
			const bool bMixed = (LocalTrans > 0 && LocalTrans < Bitmask->Num());
			if (!bMixed)
			{
				NewPersistentMeshes.Add(Mesh);
				continue;
			}

			TurboTwinNaniteSplit::FMeshSplitResult SplitResult;
			const FString BaseName = Mesh->GetName();
			const bool bSplitOk = TurboTwinNaniteSplit::SplitMeshByTranslucency(Mesh, *Bitmask, MeshDir, BaseName, SplitResult);
			if (!bSplitOk || (!SplitResult.OpaqueHalf && !SplitResult.TranslucentHalf))
			{
				UE_LOG(LogTemp, Warning, TEXT("    Split failed for %s; falling back to single-mesh path"), *BaseName);
				NewPersistentMeshes.Add(Mesh);
				continue;
			}
			SplitMap.Add(Mesh, SplitResult);
			// Each half's classification is known from the split itself —
			// register them so the build loop's MeshTranslucencyBitmask lookup
			// picks the right Nanite settings without re-running material
			// classification per half.
			if (SplitResult.OpaqueHalf)
			{
				NewPersistentMeshes.Add(SplitResult.OpaqueHalf);
				TArray<bool> AllOpaque;
				AllOpaque.Init(false, SplitResult.OpaqueHalf->GetStaticMaterials().Num());
				MeshTranslucencyBitmask.Add(SplitResult.OpaqueHalf, MoveTemp(AllOpaque));
			}
			if (SplitResult.TranslucentHalf)
			{
				NewPersistentMeshes.Add(SplitResult.TranslucentHalf);
				TArray<bool> AllTranslucent;
				AllTranslucent.Init(true, SplitResult.TranslucentHalf->GetStaticMaterials().Num());
				MeshTranslucencyBitmask.Add(SplitResult.TranslucentHalf, MoveTemp(AllTranslucent));
			}
			++MeshesSplit;

			// Phase-3 per-split log: source vs halves triangle counts. Helps
			// customer CI surface "what did the importer do to my model?"
			auto MeshTriCount = [](UStaticMesh* M) -> int32
			{
				if (!M) return 0;
				const FMeshDescription* D = M->GetMeshDescription(0);
				return D ? D->Triangles().Num() : 0;
			};
			UE_LOG(LogTemp, Display, TEXT("    [SPLIT] %s: opaque=%d tris translucent=%d tris (source=%d tris)"),
				*BaseName,
				MeshTriCount(SplitResult.OpaqueHalf),
				MeshTriCount(SplitResult.TranslucentHalf),
				MeshTriCount(Mesh));
		}

		PersistentMeshes = MoveTemp(NewPersistentMeshes);
		TotalMeshesSplit += MeshesSplit;

		// Rewrite Entries: any FCapturedEntry pointing at a split source
		// becomes two entries (one per half), with materials sliced via the
		// OldToNew slot maps. PrimPath + RelativeTransform are shared.
		TArray<FCapturedEntry> NewEntries;
		NewEntries.Reserve(Entries.Num() + MeshesSplit);
		for (FCapturedEntry& Entry : Entries)
		{
			TurboTwinNaniteSplit::FMeshSplitResult* Halves = Entry.PersistentMesh ? SplitMap.Find(Entry.PersistentMesh) : nullptr;
			if (!Halves)
			{
				NewEntries.Add(MoveTemp(Entry));
				continue;
			}

			auto SliceMaterials = [&](const TArray<int32>& OldToNew, int32 NewSlotCount) -> TArray<UMaterialInterface*>
			{
				TArray<UMaterialInterface*> Out;
				if (NewSlotCount <= 0) return Out;
				Out.SetNumZeroed(NewSlotCount);
				for (int32 OldIdx = 0; OldIdx < Entry.PersistentMaterials.Num() && OldIdx < OldToNew.Num(); ++OldIdx)
				{
					const int32 NewIdx = OldToNew[OldIdx];
					if (NewIdx >= 0 && NewIdx < NewSlotCount)
					{
						Out[NewIdx] = Entry.PersistentMaterials[OldIdx];
					}
				}
				return Out;
			};

			if (Halves->OpaqueHalf)
			{
				FCapturedEntry OpaqueEntry;
				OpaqueEntry.PrimPath = Entry.PrimPath;
				OpaqueEntry.PersistentMesh = Halves->OpaqueHalf;
				OpaqueEntry.RelativeTransform = Entry.RelativeTransform;
				OpaqueEntry.PersistentMaterials = SliceMaterials(
					Halves->OpaqueOldToNewSlot,
					Halves->OpaqueHalf->GetStaticMaterials().Num());
				NewEntries.Add(MoveTemp(OpaqueEntry));
			}
			if (Halves->TranslucentHalf)
			{
				FCapturedEntry TransEntry;
				TransEntry.PrimPath = Entry.PrimPath;
				TransEntry.PersistentMesh = Halves->TranslucentHalf;
				TransEntry.RelativeTransform = Entry.RelativeTransform;
				TransEntry.PersistentMaterials = SliceMaterials(
					Halves->TranslucentOldToNewSlot,
					Halves->TranslucentHalf->GetStaticMaterials().Num());
				NewEntries.Add(MoveTemp(TransEntry));
			}
		}
		Entries = MoveTemp(NewEntries);
	}

	// --- Apply Nanite + batched build + save meshes ---
	// Per-mesh Nanite settings are driven by the classification bitmask:
	//   - All-translucent mesh → Nanite off (translucent geometry doesn't get
	//     Nanite; rasterized via legacy path).
	//   - All-opaque or mixed mesh → Nanite on, FallbackPercentTriangles set
	//     explicitly so customer CI doesn't depend on editor project defaults.
	// Mixed meshes (translucent + opaque slots in one mesh) are split in
	// Phase 3 below; the settings here only matter for the source mesh, which
	// won't be saved when split halves replace it.
	// -NoNanite still wins (forces Nanite off everywhere) for legacy debugging.
	int32 NaniteCount = 0;
	for (UStaticMesh* Mesh : PersistentMeshes)
	{
		const TArray<bool>* Bitmask = MeshTranslucencyBitmask.Find(Mesh);
		bool bAllTranslucent = false;
		if (Bitmask && Bitmask->Num() > 0)
		{
			bAllTranslucent = true;
			for (bool b : *Bitmask) { if (!b) { bAllTranslucent = false; break; } }
		}
		const bool bShouldEnableNanite = bEnableNanite && !bAllTranslucent;
#if UE_VERSION_OLDER_THAN(5, 7, 0)
		FMeshNaniteSettings& MeshNaniteSettings = Mesh->NaniteSettings;
#else
		FMeshNaniteSettings& MeshNaniteSettings = Mesh->GetNaniteSettings();
#endif
		MeshNaniteSettings.bEnabled = bShouldEnableNanite;
		if (bShouldEnableNanite)
		{
			MeshNaniteSettings.FallbackPercentTriangles = FallbackPercentTriangles;
			++NaniteCount;
		}
		Mesh->Build(/*bSilent=*/true);
	}
	FStaticMeshCompilingManager::Get().FinishCompilation(PersistentMeshes);

	// Tighten each mesh's ExtendedBounds to the actual triangle-referenced vertex range.
	// UE's USD import sometimes lands RenderData->Bounds wider than the visible mesh
	// (phantom or degenerate vertices, occasional bounds-padding from the import path).
	// Any below-floor drift propagates to GetComponentsBoundingBox which downstream tools
	// (terrain snap, editor End-key snap, gameplay placement) use to find "ground contact".
	// Compute the tight box from each LOD0 triangle index buffer + position buffer, then
	// set bounds extensions (signed) so ExtendedBounds == tight box. Negative extensions
	// shrink, positive grow.
	for (UStaticMesh* Mesh : PersistentMeshes)
	{
		if (!Mesh) continue;
		FStaticMeshRenderData* RD = Mesh->GetRenderData();
		if (!RD || RD->LODResources.Num() == 0) continue;
		FStaticMeshLODResources& LOD = RD->LODResources[0];
		const int32 NumVerts = LOD.VertexBuffers.PositionVertexBuffer.GetNumVertices();
		FIndexArrayView Indices = LOD.IndexBuffer.GetArrayView();
		if (NumVerts == 0 || Indices.Num() == 0) continue;

		FBox TriBox(EForceInit::ForceInit);
		TArray<float> ZValues;
		ZValues.Reserve(Indices.Num());
		TSet<uint32> Seen;
		Seen.Reserve(Indices.Num());
		for (int32 i = 0; i < Indices.Num(); ++i)
		{
			const uint32 VIdx = Indices[i];
			if (VIdx >= (uint32)NumVerts) continue;
			bool bAlready = false;
			Seen.Add(VIdx, &bAlready);
			if (bAlready) continue;
			const FVector3f P = LOD.VertexBuffers.PositionVertexBuffer.VertexPosition(VIdx);
			TriBox += FVector(P);
			ZValues.Add(P.Z);
		}
		if (!TriBox.IsValid) continue;

		// Use the 1st-percentile vertex Z as the "effective bottom" instead of the
		// absolute lowest vertex. Outlier below-wheel detail (chassis lip, axle, exhaust
		// pipe — anything modelled below the tire-contact patch on a small number of verts)
		// stops driving the snap. The bulk of the wheel-bottom vertices wins and the asset
		// lands on the terrain with its wheels touching.
		// Skip for sparse meshes (< 100 unique verts) where the 1% bucket isn't meaningful.
		if (ZValues.Num() >= 100)
		{
			ZValues.Sort();
			const int32 PercentileIdx = FMath::Clamp(ZValues.Num() / 100, 1, ZValues.Num() - 1);
			const float PercentileZ = ZValues[PercentileIdx];
			if (PercentileZ > TriBox.Min.Z)
			{
				TriBox.Min.Z = PercentileZ;
			}
		}

		const FBox CurrentBox = Mesh->GetBoundingBox();
		const FVector DeltaMin = TriBox.Min - CurrentBox.Min;
		const FVector DeltaMax = TriBox.Max - CurrentBox.Max;
		if (FMath::Abs(DeltaMin.Z) < 0.5f && FMath::Abs(DeltaMax.Z) < 0.5f &&
			FMath::Abs(DeltaMin.X) < 0.5f && FMath::Abs(DeltaMax.X) < 0.5f &&
			FMath::Abs(DeltaMin.Y) < 0.5f && FMath::Abs(DeltaMax.Y) < 0.5f)
		{
			continue;
		}
		// Positive extension adds to Max; negative extension is subtracted from Min
		// (i.e. CalculateExtendedBounds does Min -= NegExt). Use signed values.
		Mesh->SetPositiveBoundsExtension(Mesh->GetPositiveBoundsExtension() + DeltaMax);
		Mesh->SetNegativeBoundsExtension(Mesh->GetNegativeBoundsExtension() - DeltaMin);
		Mesh->CalculateExtendedBounds();
		UE_LOG(LogTemp, Display, TEXT("  Tightened bounds for '%s': tri.Z=[%.1f..%.1f] was [%.1f..%.1f] (deltaMin=%.1f deltaMax=%.1f)"),
			*Mesh->GetName(), TriBox.Min.Z, TriBox.Max.Z, CurrentBox.Min.Z, CurrentBox.Max.Z, DeltaMin.Z, DeltaMax.Z);
	}

	for (UStaticMesh* Mesh : PersistentMeshes) { Mesh->PostEditChange(); }
	for (UStaticMesh* Mesh : PersistentMeshes)
	{
		FAssetRegistryModule::AssetCreated(Mesh);
		SavePackageToDisk(Mesh->GetPackage());
	}
	if (NaniteCount > 0)
	{
		UE_LOG(LogTemp, Display, TEXT("  Enabled Nanite on %d mesh(es)"), NaniteCount);
	}

	// Save materials + textures.
	for (const auto& KV : MaterialMap)
	{
		if (!KV.Value) continue;
		FAssetRegistryModule::AssetCreated(KV.Value);
		SavePackageToDisk(KV.Value->GetPackage());
	}
	for (const auto& KV : TextureMap)
	{
		if (!KV.Value) continue;
		FAssetRegistryModule::AssetCreated(KV.Value);
		SavePackageToDisk(KV.Value->GetPackage());
	}

	// --- Group-bounds pivot shift ---
	// Meshes sit at their USD-authored transforms, which can place the group
	// at arbitrary offsets relative to the twin-spawn origin. The USD runtime
	// path hides this via bUsePrimKindsForCollapsing=true (which bakes the
	// hierarchy into the mesh and lands components at the collapsed prim's
	// own frame). We force collapsing=false to preserve per-prim components
	// for selection/highlighting, so we pay the cost of authored offsets here.
	//
	// Compute one uniform group-bounds offset across all persistent meshes
	// and apply it — keeps the group's internal layout intact while moving
	// the whole group to land correctly on the twin actor. Per-mesh
	// recentering would scramble the USD layout.
	//
	// Always compute + log the bounds so operators can see the raw USD-
	// authored offsets even when both toggles are off (debug mode).
	{
		FBox GroupBounds(ForceInit);
		for (const FCapturedEntry& E : Entries)
		{
			if (!E.PersistentMesh) continue;
			const FBox LocalBox = E.PersistentMesh->GetBoundingBox();
			if (!LocalBox.IsValid) continue;
			GroupBounds += LocalBox.TransformBy(E.RelativeTransform);
		}

		if (GroupBounds.IsValid)
		{
			UE_LOG(LogTemp, Display, TEXT("  USD-authored group bounds: min=(%.1f,%.1f,%.1f) max=(%.1f,%.1f,%.1f)"),
				GroupBounds.Min.X, GroupBounds.Min.Y, GroupBounds.Min.Z,
				GroupBounds.Max.X, GroupBounds.Max.Y, GroupBounds.Max.Z);

			FVector AppliedOffset = FVector::ZeroVector;
			if (bCenterPivotZ || bCenterPivotXY)
			{
				const FVector Center = GroupBounds.GetCenter();
				const FVector Offset(
					bCenterPivotXY ? -Center.X : 0.0f,
					bCenterPivotXY ? -Center.Y : 0.0f,
					bCenterPivotZ  ? -GroupBounds.Min.Z : 0.0f);

				if (!Offset.IsNearlyZero(0.01f))
				{
					for (FCapturedEntry& E : Entries)
					{
						E.RelativeTransform.AddToTranslation(Offset);
					}
					AppliedOffset = Offset;
					UE_LOG(LogTemp, Display, TEXT("  Group pivot shift applied: (%.1f, %.1f, %.1f)"),
						Offset.X, Offset.Y, Offset.Z);
				}
			}
			else
			{
				UE_LOG(LogTemp, Display, TEXT("  Pivot shift skipped (both toggles off — USD-authored transforms preserved)"));
			}

			// Stash the FINAL (post-pivot) group AABB so WritePakSidecars can emit an
			// accurate .bounds.json. ComputeAssetUnionAABB (registry-only) can't see the
			// per-prim RelativeTransforms — USD bakes a ~0.001 scale into them, so a naive
			// union over-reports the model by ~1000x. This is the bound the runtime
			// download-proxy box should use.
			GCookedGroupBoundsByStem.Add(Stem, GroupBounds.ShiftBy(AppliedOffset));
		}
	}

	// --- Write manifest ---
	// Pack split halves (two consecutive FCapturedEntry with same PrimPath +
	// RelativeTransform, one with all-opaque slots and one with all-translucent
	// slots) into a single FCookedUsdPrimEntry where Mesh = opaque half and
	// TranslucentMesh = translucent half. TurboTwinCookedManifest::ToMeshData expands this back to
	// two FUSDMeshEntry at runtime.
	//
	// Invariant: Mesh is always populated. For non-split prims, TranslucentMesh
	// stays empty. For all-translucent prims, Mesh holds the (Nanite-off) mesh
	// and TranslucentMesh stays empty.
	{
		auto IsMeshAllTranslucent = [&](UStaticMesh* M) -> bool
		{
			if (!M) return false;
			const TArray<bool>* Bits = MeshTranslucencyBitmask.Find(M);
			if (!Bits || Bits->Num() == 0) return false;
			for (bool b : *Bits) { if (!b) return false; }
			return true;
		};

		TArray<FCookedUsdPrimEntry> ManifestEntries;
		ManifestEntries.Reserve(Entries.Num());
		for (int32 i = 0; i < Entries.Num(); ++i)
		{
			const FCapturedEntry& E = Entries[i];
			// Detect the split-pair pattern: same PrimPath + RelativeTransform
			// as the next entry, current is opaque, next is translucent (or
			// vice versa). Phase 3 emits opaque-then-translucent in that
			// order, but check both for safety.
			const FCapturedEntry* Pair = nullptr;
			if (i + 1 < Entries.Num())
			{
				const FCapturedEntry& Next = Entries[i + 1];
				if (Next.PrimPath == E.PrimPath && Next.RelativeTransform.Equals(E.RelativeTransform))
				{
					Pair = &Next;
				}
			}

			if (Pair)
			{
				const bool bCurrentTranslucent = IsMeshAllTranslucent(E.PersistentMesh);
				const bool bPairTranslucent    = IsMeshAllTranslucent(Pair->PersistentMesh);
				const FCapturedEntry* OpaqueE = bCurrentTranslucent ? Pair : &E;
				const FCapturedEntry* TransE  = bCurrentTranslucent ? &E   : Pair;
				// If both halves classify the same way it's not a split-pair
				// (collision on PrimPath + transform); fall through to single.
				if (bCurrentTranslucent != bPairTranslucent)
				{
					FCookedUsdPrimEntry M;
					M.PrimPath = E.PrimPath;
					M.RelativeTransform = E.RelativeTransform;
					M.Mesh = TSoftObjectPtr<UStaticMesh>(OpaqueE->PersistentMesh);
					for (UMaterialInterface* Mat : OpaqueE->PersistentMaterials)
					{
						M.Materials.Add(TSoftObjectPtr<UMaterialInterface>(Mat));
					}
					M.TranslucentMesh = TSoftObjectPtr<UStaticMesh>(TransE->PersistentMesh);
					for (UMaterialInterface* Mat : TransE->PersistentMaterials)
					{
						M.TranslucentMaterials.Add(TSoftObjectPtr<UMaterialInterface>(Mat));
					}
					ManifestEntries.Add(MoveTemp(M));
					++i; // consumed the pair
					continue;
				}
			}

			// Non-split: single mesh in `Mesh`, regardless of all-opaque vs
			// all-translucent (Nanite settings are baked into the asset).
			FCookedUsdPrimEntry M;
			M.PrimPath = E.PrimPath;
			M.Mesh = TSoftObjectPtr<UStaticMesh>(E.PersistentMesh);
			M.RelativeTransform = E.RelativeTransform;
			for (UMaterialInterface* Mat : E.PersistentMaterials)
			{
				M.Materials.Add(TSoftObjectPtr<UMaterialInterface>(Mat));
			}
			ManifestEntries.Add(MoveTemp(M));
		}

		const FString ManifestPackagePath = AssetBaseDir / TEXT("CookedManifest");
		UPackage* Pkg = CreatePackage(*ManifestPackagePath);
		if (Pkg)
		{
			Pkg->FullyLoad();
			UCookedUsdManifest* Manifest = NewObject<UCookedUsdManifest>(
				Pkg, TEXT("CookedManifest"), RF_Public | RF_Standalone);
			Manifest->SourceUsdPath = FPaths::GetCleanFilename(USDFilePath);
			Manifest->PrimEntries = MoveTemp(ManifestEntries);

			FString PkgFilename;
			if (FPackageName::TryConvertLongPackageNameToFilename(ManifestPackagePath, PkgFilename, FPackageName::GetAssetPackageExtension()))
			{
				IFileManager::Get().MakeDirectory(*FPaths::GetPath(PkgFilename), true);
				Pkg->MarkPackageDirty();
				FSavePackageArgs SaveArgs;
				SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
				SaveArgs.Error = GError;
				const FSavePackageResultStruct Result = UPackage::Save(Pkg, Manifest, *PkgFilename, SaveArgs);
				if (Result.Result == ESavePackageResult::Success)
				{
					FAssetRegistryModule::AssetCreated(Manifest);
					UE_LOG(LogTemp, Display, TEXT("  Manifest saved: %s (%d entries)"),
						*ManifestPackagePath, Manifest->PrimEntries.Num());
				}
				else
				{
					UE_LOG(LogTemp, Error, TEXT("  Manifest save failed (result=%d) for %s"),
						static_cast<int32>(Result.Result), *ManifestPackagePath);
				}
			}
		}
	}

	UE_LOG(LogTemp, Display, TEXT("  Captured %d mesh(es), %d material(s), %d texture(s) across %d prim(s)"),
		MeshMap.Num(), MaterialMap.Num(), TextureMap.Num(), Entries.Num());

	return PersistentMeshes.Num();
}

FVector UUSDToNaniteCommandlet::RecenterMeshPivot(UStaticMesh* Mesh)
{
	if (!Mesh) return FVector::ZeroVector;

	FMeshDescription* MeshDesc = Mesh->GetMeshDescription(0);
	if (!MeshDesc || MeshDesc->Vertices().Num() == 0) return FVector::ZeroVector;

	TVertexAttributesConstRef<FVector3f> VertexPositions = MeshDesc->GetVertexPositions();
	FBox3f Bounds(ForceInit);
	for (const FVertexID VertexID : MeshDesc->Vertices().GetElementIDs())
	{
		Bounds += VertexPositions[VertexID];
	}

	// Mesh's original world-space "pivot target" — the point we're shifting to
	// origin. For XY that's the bounds midpoint; for Z it's the bottom so the
	// mesh sits on its ground plane.
	const FVector3f OriginalPivot(
		bCenterPivotXY ? (Bounds.Min.X + Bounds.Max.X) * 0.5f : 0.f,
		bCenterPivotXY ? (Bounds.Min.Y + Bounds.Max.Y) * 0.5f : 0.f,
		Bounds.Min.Z);

	if (OriginalPivot.IsNearlyZero(0.01f))
	{
		return FVector::ZeroVector;
	}

	// Shift every vertex so the pivot lands at origin.
	const FVector3f Offset = -OriginalPivot;
	TVertexAttributesRef<FVector3f> MutablePositions = MeshDesc->GetVertexPositions();
	for (const FVertexID VertexID : MeshDesc->Vertices().GetElementIDs())
	{
		MutablePositions[VertexID] += Offset;
	}
	Mesh->CommitMeshDescription(0);

	UE_LOG(LogTemp, Verbose, TEXT("    Recentered '%s': originalPivot=(%.1f, %.1f, %.1f)"),
		*Mesh->GetName(), OriginalPivot.X, OriginalPivot.Y, OriginalPivot.Z);

	return FVector(OriginalPivot);
}

// EnableNaniteOnMesh removed — callers set Mesh->NaniteSettings.bEnabled = true
// directly, then issue a single batched Build() + FinishCompilation for all meshes.

// CookAndPakAsset removed — cook+pak logic is now inline in Main() Phase 2
// to support single-pass cooking of all assets.

void UUSDToNaniteCommandlet::SaveCookedManifest(const FString& ManifestPackageDir,
	const FString& SourceUsdPath,
	const TArray<UStaticMesh*>& PersistentMeshes,
	const TArray<FVector>& PerMeshPivots)
{
	if (PersistentMeshes.Num() == 0)
	{
		return;
	}

	// Build entries from the factory's output + per-mesh pivots captured during
	// RecenterMeshPivot. Each mesh is now self-contained at its own local
	// origin, and the entry's RelativeTransform.translation restores its
	// original world-space position inside the actor — so the group's relative
	// layout is preserved and actor-level ScaleFactor scales the whole group
	// uniformly from its center.
	TArray<FCookedUsdPrimEntry> Entries;
	Entries.Reserve(PersistentMeshes.Num());
	for (int32 i = 0; i < PersistentMeshes.Num(); ++i)
	{
		UStaticMesh* Mesh = PersistentMeshes[i];
		if (!Mesh) continue;

		FCookedUsdPrimEntry Out;
		Out.PrimPath = FString::Printf(TEXT("/%s"), *Mesh->GetName());
		Out.Mesh = TSoftObjectPtr<UStaticMesh>(Mesh);
		const FVector Pivot = PerMeshPivots.IsValidIndex(i) ? PerMeshPivots[i] : FVector::ZeroVector;
		Out.RelativeTransform = FTransform(Pivot);
		// Materials inherit from the mesh's own slots; empty override array.
		Entries.Add(MoveTemp(Out));
	}

	// Save the UDataAsset at {ManifestPackageDir}/CookedManifest.
	const FString ManifestPackagePath = ManifestPackageDir / TEXT("CookedManifest");
	UPackage* Pkg = CreatePackage(*ManifestPackagePath);
	if (!Pkg)
	{
		UE_LOG(LogTemp, Error, TEXT("  SaveCookedManifest: failed to create package %s"), *ManifestPackagePath);
		return;
	}
	Pkg->FullyLoad();

	UCookedUsdManifest* Manifest = NewObject<UCookedUsdManifest>(
		Pkg, TEXT("CookedManifest"), RF_Public | RF_Standalone);
	if (!Manifest)
	{
		return;
	}
	Manifest->SourceUsdPath = FPaths::GetCleanFilename(SourceUsdPath);
	Manifest->PrimEntries = MoveTemp(Entries);

	FString PkgFilename;
	if (!FPackageName::TryConvertLongPackageNameToFilename(ManifestPackagePath, PkgFilename, FPackageName::GetAssetPackageExtension()))
	{
		UE_LOG(LogTemp, Error, TEXT("  SaveCookedManifest: could not resolve package filename for %s"), *ManifestPackagePath);
		return;
	}
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(PkgFilename), true);
	Pkg->MarkPackageDirty();

	FSavePackageArgs SaveArgs;
	SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
	SaveArgs.Error = GError;
	const FSavePackageResultStruct Result = UPackage::Save(Pkg, Manifest, *PkgFilename, SaveArgs);
	if (Result.Result != ESavePackageResult::Success)
	{
		UE_LOG(LogTemp, Error, TEXT("  SaveCookedManifest: save failed (result=%d) for %s"),
			static_cast<int32>(Result.Result), *ManifestPackagePath);
		return;
	}

	FAssetRegistryModule::AssetCreated(Manifest);
	UE_LOG(LogTemp, Display, TEXT("  Manifest saved: %s (%d entries)"),
		*ManifestPackagePath, Manifest->PrimEntries.Num());
}

void UUSDToNaniteCommandlet::DeleteImportedContent(const FString& PackageDir)
{
	// Convert /Game/X/Y to disk path under Content/
	FString DiskPath;
	if (FPackageName::TryConvertLongPackageNameToFilename(PackageDir, DiskPath))
	{
		if (FPaths::DirectoryExists(DiskPath))
		{
			IFileManager::Get().DeleteDirectory(*DiskPath, false, true);
			UE_LOG(LogTemp, Display, TEXT("    Deleted content: %s"), *DiskPath);
		}
	}
}

#endif // WITH_USD_EDITOR_SUPPORT

void UUSDToNaniteCommandlet::TickEngine(int32 NumTicks)
{
	for (int32 i = 0; i < NumTicks; ++i)
	{
		FTSTicker::GetCoreTicker().Tick(FApp::GetDeltaTime());
		FTaskGraphInterface::Get().ProcessThreadUntilIdle(ENamedThreads::GameThread);

		if (GEngine)
		{
			GEngine->Tick(FApp::GetDeltaTime(), false);
		}

		FlushAsyncLoading();
	}
}

TArray<FString> UUSDToNaniteCommandlet::FindUSDFiles(const FString& Directory)
{
	TArray<FString> Result;
	TArray<FString> Extensions = { TEXT("usd"), TEXT("usda"), TEXT("usdc"), TEXT("usdz") };

	IFileManager& FileManager = IFileManager::Get();

	for (const FString& Ext : Extensions)
	{
		TArray<FString> Found;
		FileManager.FindFilesRecursive(Found, *Directory, *FString::Printf(TEXT("*.%s"), *Ext), true, false);
		Result.Append(Found);
	}

	Result.Sort();

	if (bSkipComponentLayers)
	{
		// Component-builder exports (Houdini's `componentoutput` LOP and friends) publish
		// one asset as a tiny entry-point stub plus internal sublayers beside it:
		//
		//     assets/AG_Mill/AG_Mill.usd    767 B    entry: `prepend payload = @./payload.usdc@`
		//     assets/AG_Mill/payload.usdc   803 B    references ./geo.usdc + ./mtl.usdc
		//     assets/AG_Mill/geo.usdc        92 MB   the geometry
		//     assets/AG_Mill/mtl.usdc        42 KB   the materials
		//
		// Only the stub is an asset — the USD resolver pulls the sublayers in through it.
		// Importing a sublayer standalone yields junk (geometry with no material bindings,
		// or materials with no geometry), and because cook paths AND asset names are both
		// stem-keyed, every asset's "geo" collides with every other asset's "geo" — which
		// trips the duplicate-stem abort in Main() before any work starts.
		//
		// Opt-in, because a flat export (one self-contained USD per model — the common
		// shape) must keep importing every file it finds.
		//
		// Guard: a layer is only dropped when its own directory also holds a non-layer USD
		// to import through. So a flat export whose model is genuinely named `geo.usd`
		// still gets imported — there is no entry-point stub beside it to supersede it.
		static const TSet<FString> LayerStems = { TEXT("geo"), TEXT("mtl"), TEXT("payload") };

		auto IsLayerStem = [](const FString& File)
		{
			// UE's FString comparison/hashing is case-insensitive, so GEO.usdc matches too.
			return LayerStems.Contains(FPaths::GetBaseFilename(File));
		};

		TSet<FString> DirsWithEntryPoint;
		for (const FString& File : Result)
		{
			if (!IsLayerStem(File))
			{
				DirsWithEntryPoint.Add(FPaths::GetPath(File));
			}
		}

		TArray<FString> Kept;
		Kept.Reserve(Result.Num());
		int32 SkippedCount = 0;
		for (const FString& File : Result)
		{
			if (IsLayerStem(File) && DirsWithEntryPoint.Contains(FPaths::GetPath(File)))
			{
				UE_LOG(LogTemp, Verbose, TEXT("  -SkipComponentLayers: ignoring sublayer %s"), *File);
				++SkippedCount;
				continue;
			}
			Kept.Add(File);
		}

		// Never silent: a skip that swallowed a real asset must be visible in the log.
		UE_LOG(LogTemp, Display,
			TEXT("-SkipComponentLayers: ignored %d internal sublayer(s) beside an entry point; %d USD file(s) remain."),
			SkippedCount, Kept.Num());

		Result = MoveTemp(Kept);
	}

	// `-ExcludeStems=` — drop named assets outright (case-insensitive stem match). Applied
	// after the sublayer skip so counts read against the real asset set. Each exclusion is
	// logged loudly: dropping the wrong stem silently omits an asset from the cook.
	if (ExcludeStems.Num() > 0)
	{
		TArray<FString> Kept;
		Kept.Reserve(Result.Num());
		int32 ExcludedCount = 0;
		for (const FString& File : Result)
		{
			if (ExcludeStems.Contains(FPaths::GetBaseFilename(File)))
			{
				UE_LOG(LogTemp, Display, TEXT("-ExcludeStems: dropping '%s'"), *File);
				++ExcludedCount;
				continue;
			}
			Kept.Add(File);
		}
		UE_LOG(LogTemp, Display, TEXT("-ExcludeStems: dropped %d asset(s); %d USD file(s) remain."),
			ExcludedCount, Kept.Num());
		Result = MoveTemp(Kept);
	}

	return Result;
}
