// Copyright 2026 Arvikasoft.

#include "DatasmithToNaniteCommandlet.h"
#include "Misc/EngineVersionComparison.h"

#include "ProjectSettings/TurboTwinSettings.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Engine/StaticMesh.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshOperations.h"
#include "MeshDescription.h"
#include "MeshAttributes.h"
#include "HAL/FileManager.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "Misc/CommandLine.h"
#include "Misc/App.h"
#include "UObject/SavePackage.h"
#include "UObject/Package.h"
#include "GenericPlatform/GenericPlatformProcess.h"

namespace DatasmithToNaniteHelpers
{
	/** Return the host's Engine/Binaries/<subdir>/ path. */
	FString GetEngineBinariesHostDir()
	{
		return FPaths::Combine(FPaths::EngineDir(), TEXT("Binaries"), FPlatformProcess::GetBinariesSubdirectory());
	}

	/** Append the host's executable suffix. */
	FString HostExeName(const FString& StemNoSuffix)
	{
#if PLATFORM_WINDOWS
		return StemNoSuffix + TEXT(".exe");
#else
		return StemNoSuffix;
#endif
	}

	/** Union AABB of every UStaticMesh under a content path (centimeters). */
	FBox ComputeAssetUnionAABB(const FString& PackagePath)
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

	/** Bounding box of a single mesh package. Falls back to ContentPath if direct
	 *  lookup fails (the input might be a single-asset path or a folder). */
	FBox ComputeSingleOrPathAABB(const FString& AssetOrPath)
	{
		IAssetRegistry& Registry =
			FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();

		// Try as asset (LongPackageName like /Foo/Bar/Baz).
		const FAssetData Direct = Registry.GetAssetByObjectPath(FSoftObjectPath(AssetOrPath));
		if (UStaticMesh* Mesh = Cast<UStaticMesh>(Direct.GetAsset()))
		{
			return Mesh->GetBoundingBox();
		}
		// Fall back to union under path.
		return ComputeAssetUnionAABB(AssetOrPath);
	}

	/** Emit cook→launcher sidecars next to a produced .pak.
	 *  Copied from USDToNaniteCommandlet's WritePakSidecars with the dependency
	 *  on USD-specific data removed (hierarchy is just a stub here). */
	void WritePakSidecars(
		const FString& PakOutputDir,
		const FString& Stem,
		const FString& AssetOrPath,
		const FString& OverrideDtmi,
		const FString& OverrideFormat)
	{
		// --- bounds.json ---
		{
			const FBox Box = ComputeSingleOrPathAABB(AssetOrPath);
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
		}

		// --- hierarchy.json (stub — Datasmith hierarchy extraction is a follow-up) ---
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

	/** Save a package to disk. */
	bool SavePackageToDisk(UPackage* Pkg)
	{
		if (!Pkg) return false;
		const FString PkgName = Pkg->GetName();
		FString Filename;
		if (!FPackageName::TryConvertLongPackageNameToFilename(PkgName, Filename, FPackageName::GetAssetPackageExtension()))
		{
			UE_LOG(LogTemp, Warning, TEXT("  SavePackageToDisk: cannot resolve filename for %s"), *PkgName);
			return false;
		}
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Filename), true);
		Pkg->MarkPackageDirty();
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.Error = GError;
		const FSavePackageResultStruct Result = UPackage::Save(Pkg, nullptr, *Filename, Args);
		return Result.Result == ESavePackageResult::Success;
	}

	/**
	 *  Recursive hard-reference dependency closure of the seed packages, restricted
	 *  to one mount root (e.g. "/SnowdonDemo/"). Datasmith meshes hard-reference
	 *  their material instances, which in turn reference textures; without pulling
	 *  these in, only the meshes get cooked/paked and the building renders
	 *  untextured. /Engine and /Script deps are dropped (they live in the host),
	 *  and the result excludes the seeds themselves. Returns dependency package
	 *  names only.
	 */
	static void GatherDependencyClosure(
		IAssetRegistry& Registry,
		const TArray<FString>& SeedPackages,
		const FString& MountRootPrefix,
		TArray<FString>& OutDeps)
	{
		TSet<FName> SeedSet;
		TArray<FName> Stack;
		for (const FString& Seed : SeedPackages)
		{
			const FName N(*Seed);
			SeedSet.Add(N);
			Stack.Add(N);
		}

		TSet<FName> Visited;
		TSet<FString> DepSet;
		while (Stack.Num() > 0)
		{
			const FName Pkg = Stack.Pop();
			if (Visited.Contains(Pkg))
			{
				continue;
			}
			Visited.Add(Pkg);

			TArray<FName> Deps;
			Registry.GetDependencies(
				Pkg, Deps,
				UE::AssetRegistry::EDependencyCategory::Package,
				UE::AssetRegistry::EDependencyQuery::Hard);

			for (const FName& Dep : Deps)
			{
				const FString DepStr = Dep.ToString();
				// Only follow/keep deps inside this plugin's mount root. Host-owned
				// content (/Engine, /Script, Cesium, the TurboTwin plugin) is already
				// available at runtime and must not be baked into a drop-in pak.
				if (!DepStr.StartsWith(MountRootPrefix))
				{
					continue;
				}
				if (!Visited.Contains(Dep))
				{
					Stack.Add(Dep);
				}
				if (!SeedSet.Contains(Dep))
				{
					DepSet.Add(DepStr);
				}
			}
		}

		OutDeps.Reserve(OutDeps.Num() + DepSet.Num());
		for (const FString& Dep : DepSet)
		{
			OutDeps.Add(Dep);
		}
	}
} // namespace DatasmithToNaniteHelpers

UDatasmithToNaniteCommandlet::UDatasmithToNaniteCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

bool UDatasmithToNaniteCommandlet::ApplyNaniteAndPivot(UStaticMesh* Mesh)
{
	if (!Mesh)
	{
		return false;
	}

	bool bDirty = false;

	// Pivot recenter (mutate FMeshDescription before Build so Nanite picks up
	// the new vertex positions).
	if (bCenterPivotZ || bCenterPivotXY)
	{
		FMeshDescription* MeshDesc = Mesh->GetMeshDescription(0);
		if (MeshDesc && MeshDesc->Vertices().Num() > 0)
		{
			TVertexAttributesRef<FVector3f> Positions = MeshDesc->GetVertexPositions();
			FBox3f BoundsLocal(ForceInit);
			for (const FVertexID VID : MeshDesc->Vertices().GetElementIDs())
			{
				BoundsLocal += Positions[VID];
			}

			const FVector3f OriginalPivot(
				bCenterPivotXY ? (BoundsLocal.Min.X + BoundsLocal.Max.X) * 0.5f : 0.f,
				bCenterPivotXY ? (BoundsLocal.Min.Y + BoundsLocal.Max.Y) * 0.5f : 0.f,
				bCenterPivotZ  ? BoundsLocal.Min.Z : 0.f);

			if (!OriginalPivot.IsNearlyZero(0.01f))
			{
				const FVector3f Offset = -OriginalPivot;
				for (const FVertexID VID : MeshDesc->Vertices().GetElementIDs())
				{
					Positions[VID] += Offset;
				}
				Mesh->CommitMeshDescription(0);
				bDirty = true;
				UE_LOG(LogTemp, Verbose, TEXT("    Recentered '%s' by (%.1f, %.1f, %.1f)"),
					*Mesh->GetName(), -Offset.X, -Offset.Y, -Offset.Z);
			}
		}
	}

	// Nanite toggle. (Direct NaniteSettings access is deprecated from 5.7; the accessor arrived with it.)
#if UE_VERSION_OLDER_THAN(5, 7, 0)
	FMeshNaniteSettings& MeshNaniteSettings = Mesh->NaniteSettings;
#else
	FMeshNaniteSettings& MeshNaniteSettings = Mesh->GetNaniteSettings();
#endif
	if (bEnableNanite && !MeshNaniteSettings.bEnabled)
	{
		MeshNaniteSettings.bEnabled = true;
		MeshNaniteSettings.FallbackPercentTriangles = FallbackPercentTriangles;
		bDirty = true;
		UE_LOG(LogTemp, Verbose, TEXT("    Nanite enabled on '%s' (fallback %.3f)"),
			*Mesh->GetName(), FallbackPercentTriangles);
	}

	if (bDirty)
	{
		Mesh->Build(/*bSilent=*/true);
		Mesh->PostEditChange();
		Mesh->MarkPackageDirty();
		if (UPackage* Pkg = Mesh->GetPackage())
		{
			if (!DatasmithToNaniteHelpers::SavePackageToDisk(Pkg))
			{
				UE_LOG(LogTemp, Warning, TEXT("    Save failed for %s"), *Mesh->GetName());
				return false;
			}
		}
	}

	return true;
}

bool UDatasmithToNaniteCommandlet::CookManyAssets(const TArray<FString>& AssetPackagePaths)
{
	if (AssetPackagePaths.Num() == 0)
	{
		return true;
	}

	const FString EditorCmd = FPaths::Combine(DatasmithToNaniteHelpers::GetEngineBinariesHostDir(), DatasmithToNaniteHelpers::HostExeName(TEXT("UnrealEditor-Cmd")));
	const TCHAR* UnversionedFlag = bNonVersionedCook ? TEXT(" -Unversioned") : TEXT("");

	// Chunk into batches. At 150-package batches the cook subprocess reliably
	// deadlocks at startup (0 CPU / 4 threads, never gets past module init —
	// reproducible against a 3491-mesh dataset). 50 has been
	// verified working. Hard cap here, no flag — tune by editing.
	constexpr int32 BatchSize = 50;
	const int32 NumBatches = (AssetPackagePaths.Num() + BatchSize - 1) / BatchSize;

	UE_LOG(LogTemp, Display, TEXT("Cooking %d package(s) in %d batch(es) of %d..."),
		AssetPackagePaths.Num(), NumBatches, BatchSize);

	for (int32 BatchIdx = 0; BatchIdx < NumBatches; ++BatchIdx)
	{
		const int32 Start = BatchIdx * BatchSize;
		const int32 End = FMath::Min(Start + BatchSize, AssetPackagePaths.Num());

		FString PackageArgs;
		PackageArgs.Reserve((End - Start) * 128);
		for (int32 i = Start; i < End; ++i)
		{
			PackageArgs += FString::Printf(TEXT(" -Package=%s"), *AssetPackagePaths[i]);
		}

		// -cookincremental + -legacyiterative: reuse previously-cooked packages across
		// batches. Without them each batch does FULL COOK + global-shader recompile, which
		// makes 70 batches absurdly slow — and worse, the full cook opens with a
		// CleanSandbox that DELETES the previous batch's output, so only the final batch
		// survives. The UE 5.6 message quoted here originally ("Neither -legacyiterative nor
		// -cookincremental were specified" => full cook) implied either flag sufficed; 5.8
		// split that gate and -cookincremental alone no longer clears it under -NoIoStore
		// (no ZenStore => no incremental dependency storage => legacy iterative mode, which
		// requires the flag by name). Full rationale + evidence: PakCookShared.cpp's
		// RunBatchedCook, which had the identical defect and lost 50 of 54 assets on
		// one export.
		const FString CookArgs = FString::Printf(
			TEXT("\"%s\" -run=Cook -TargetPlatform=Windows%s -NoIoStore -cookincremental -legacyiterative%s -Unattended -NullRHI"),
			*FPaths::GetProjectFilePath(), *PackageArgs, UnversionedFlag);

		UE_LOG(LogTemp, Display, TEXT("Cook batch %d/%d (%d package(s))..."),
			BatchIdx + 1, NumBatches, End - Start);

		int32 CookRet = -1;
		FPlatformProcess::ExecProcess(*EditorCmd, *CookArgs, &CookRet, nullptr, nullptr);
		if (CookRet != 0)
		{
			UE_LOG(LogTemp, Error, TEXT("Cook batch %d/%d failed (exit %d)"),
				BatchIdx + 1, NumBatches, CookRet);
			return false;
		}
	}

	UE_LOG(LogTemp, Display, TEXT("All %d cook batch(es) succeeded."), NumBatches);
	return true;
}

bool UDatasmithToNaniteCommandlet::PakAllAssets(const TArray<FString>& AssetPackagePaths,
	const FString& PakOutputDirOverride,
	const FString& PakStemOverride)
{
	if (AssetPackagePaths.Num() == 0)
	{
		return true;
	}

	const FString ProjectName = FApp::GetProjectName();
	const FString UnrealPak   = FPaths::Combine(DatasmithToNaniteHelpers::GetEngineBinariesHostDir(), DatasmithToNaniteHelpers::HostExeName(TEXT("UnrealPak")));

	// Plugin name = leading segment of the first asset's package path.
	// e.g. "/SnowdonDemo/Maps/SnowdonTowers" -> "SnowdonDemo".
	FString PluginName;
	{
		FString FirstPath = AssetPackagePaths[0];
		FirstPath.RemoveFromStart(TEXT("/"));
		const int32 FirstSlash = FirstPath.Find(TEXT("/"));
		PluginName = (FirstSlash > 0) ? FirstPath.Left(FirstSlash) : FirstPath;
	}
	if (PluginName.IsEmpty())
	{
		UE_LOG(LogTemp, Error, TEXT("PakAllAssets: could not derive plugin name from %s"), *AssetPackagePaths[0]);
		return false;
	}

	// Output location + filename stem are independently overridable. The MOUNT
	// POINT always derives from PluginName so every pak for one plugin shares
	// the same virtual root (e.g. a map pak in Levels/ still mounts under
	// /SnowdonDemo/ so its placed-actor refs into /SnowdonDemo/... resolve).
	const FString EffectivePakDir = PakOutputDirOverride.IsEmpty() ? PakOutputDir : PakOutputDirOverride;
	const FString PakStem         = PakStemOverride.IsEmpty() ? PluginName : PakStemOverride;
	IFileManager::Get().MakeDirectory(*EffectivePakDir, /*Tree=*/true);

	// Single deep mount under the portable synthetic prefix. All files in the
	// pak go relative to this mount (e.g. "DatasmithSamples/.../Foo.uasset" gets
	// stored at "../../../TurboTwinPaks/Content/SnowdonDemo/DatasmithSamples/.../Foo.uasset").
	const FString PortablePakPrefix = TEXT("../../../TurboTwinPaks/Content/");
	const FString MountPoint = FString::Printf(TEXT("%s%s/"), *PortablePakPrefix, *PluginName);

	const FString CookedProjectRoot = FPaths::Combine(
		FPaths::ProjectSavedDir(), TEXT("Cooked/Windows"), ProjectName);
	const FString CookedProjectRootNorm = CookedProjectRoot.Replace(TEXT("\\"), TEXT("/"));

	// Gather cooked files for every asset.
	TArray<FString> Lines;
	int32 FilesAdded = 0;
	for (const FString& AssetPath : AssetPackagePaths)
	{
		const FString Stem = FPaths::GetCleanFilename(AssetPath);

		// Cook output mirrors the source disk location under <Project>/Saved/Cooked/Windows/<Project>/.
		FString SourceDiskPath;
		if (!FPackageName::TryConvertLongPackageNameToFilename(AssetPath, SourceDiskPath))
		{
			UE_LOG(LogTemp, Warning, TEXT("  Could not resolve disk path for %s — skipping"), *AssetPath);
			continue;
		}
		FString SourceParentDir = FPaths::ConvertRelativePathToFull(FPaths::GetPath(SourceDiskPath));
		const FString ProjectDirFull = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir());
		FString RelToProject = SourceParentDir;
		FPaths::MakePathRelativeTo(RelToProject, *(ProjectDirFull / TEXT("")));

		const FString CookedAssetDir = FPaths::Combine(CookedProjectRoot, RelToProject);
		if (!FPaths::DirectoryExists(CookedAssetDir))
		{
			UE_LOG(LogTemp, Warning, TEXT("  Cooked dir missing for %s (looked at %s)"), *AssetPath, *CookedAssetDir);
			continue;
		}

		TArray<FString> CookedHere;
		IFileManager::Get().FindFilesRecursive(CookedHere, *CookedAssetDir, TEXT("*"), true, false);
		for (const FString& File : CookedHere)
		{
			if (!FPaths::GetBaseFilename(File).Equals(Stem, ESearchCase::IgnoreCase))
			{
				continue;
			}

			FString Src = File;
			Src.ReplaceInline(TEXT("\\"), TEXT("/"));

			// Derive virtual path: everything in `Src` past the cooked-project root.
			// e.g. ".../Saved/Cooked/Windows/TurboTwinTest/SnowdonDemo/DatasmithSamples/Foo/Bar.uasset"
			//   -> "SnowdonDemo/DatasmithSamples/Foo/Bar.uasset"
			const int32 RootIdx = Src.Find(CookedProjectRootNorm, ESearchCase::IgnoreCase);
			if (RootIdx == INDEX_NONE)
			{
				continue;
			}
			FString PathAfterRoot = Src.Mid(RootIdx + CookedProjectRootNorm.Len());
			while (PathAfterRoot.StartsWith(TEXT("/"))) { PathAfterRoot.RemoveAt(0); }

			// Strip everything up to and including "/Content/" so the entry path
			// inside the pak is content-relative (matches the engine virtual
			// path past the plugin/Game root). UnrealPak then bakes the
			// -MountPoint we specified as the pak's mount header, and runtime
			// lookups for /<Plugin>/X resolve to <baked mount> + X.
			//
			// PathAfterRoot examples:
			//   Plugins/SnowdonDemo/Content/Foo.uasset -> Foo.uasset   (plugin)
			//   Content/Maps/Foo.umap                  -> Maps/Foo.umap (/Game/)
			const int32 ContentIdx = PathAfterRoot.Find(TEXT("/Content/"), ESearchCase::IgnoreCase);
			if (ContentIdx != INDEX_NONE)
			{
				PathAfterRoot.RightChopInline(ContentIdx + 9 /* len("/Content/") */);
			}
			else if (PathAfterRoot.StartsWith(TEXT("Content/"), ESearchCase::IgnoreCase))
			{
				PathAfterRoot.RightChopInline(8);
			}

			const FString PakPath = MountPoint + PathAfterRoot;
			Lines.Add(FString::Printf(TEXT("\"%s\" \"%s\""), *Src, *PakPath));
			++FilesAdded;
		}
	}

	if (FilesAdded == 0)
	{
		UE_LOG(LogTemp, Error, TEXT("PakAllAssets: no cooked files matched any of the %d input asset(s)"), AssetPackagePaths.Num());
		return false;
	}

	UE_LOG(LogTemp, Display, TEXT("PakAllAssets: bundling %d cooked file(s) from %d asset(s) into single pak"),
		FilesAdded, AssetPackagePaths.Num());

	const FString ResponseFile = FPaths::Combine(
		FPaths::ProjectIntermediateDir(), FString::Printf(TEXT("%s_filelist.txt"), *PakStem));
	FFileHelper::SaveStringArrayToFile(Lines, *ResponseFile);

	const FString PakOut = FPaths::Combine(EffectivePakDir, FString::Printf(TEXT("%s.pak"), *PakStem));
	if (FPaths::FileExists(PakOut)) { IFileManager::Get().Delete(*PakOut); }

	const FString PakArgs = FString::Printf(
		TEXT("\"%s\" -Create=\"%s\" -MountPoint=\"%s\""),
		*PakOut, *ResponseFile, *MountPoint);

	UE_LOG(LogTemp, Display, TEXT("Invoking UnrealPak: %s"), *PakArgs);
	int32 PakRet = -1;
	FPlatformProcess::ExecProcess(*UnrealPak, *PakArgs, &PakRet, nullptr, nullptr);

	if (PakRet != 0 || !FPaths::FileExists(PakOut))
	{
		UE_LOG(LogTemp, Error, TEXT("UnrealPak failed (exit %d)"), PakRet);
		return false;
	}

	const int64 PakSize = IFileManager::Get().FileSize(*PakOut);
	UE_LOG(LogTemp, Display, TEXT("PAK CREATED: %s (%.1f MB, %d files)"),
		*PakOut, PakSize / 1024.0 / 1024.0, FilesAdded);

	// Sidecars (.mount, .bounds.json, .hierarchy.json [, .dtmi.json])
	const FString MountSidecarPath = FPaths::Combine(EffectivePakDir, FString::Printf(TEXT("%s.mount"), *PakStem));
	FFileHelper::SaveStringToFile(MountPoint, *MountSidecarPath);
	DatasmithToNaniteHelpers::WritePakSidecars(EffectivePakDir, PakStem, ContentPath, OverrideDtmi, OverrideFormat);

	return true;
}

// The per-asset pak path (`PakSingleAsset`) was removed in favor of a single
// bundled pak. The full pre-bundle implementation can be recovered from git
// history if the per-mesh shape is ever wanted again.
#if 0
bool UDatasmithToNaniteCommandlet::PakSingleAssetRemoved(const FString& AssetPackagePath)
{
	const FString ProjectName = FApp::GetProjectName();
	const FString UnrealPak   = FPaths::Combine(DatasmithToNaniteHelpers::GetEngineBinariesHostDir(), DatasmithToNaniteHelpers::HostExeName(TEXT("UnrealPak")));

	// Stem = leaf of the package path (e.g. "/SnowdonDemo/Maps/SnowdonTowers" -> "SnowdonTowers").
	const FString Stem = FPaths::GetCleanFilename(AssetPackagePath);

	// --- Locate cooked files ---
	// AssetPackagePath like "/SnowdonDemo/Maps/SnowdonTowers"
	// Cook output lands under <Saved>/Cooked/Windows/<Project>/<ProjectRelDir>/
	// where ProjectRelDir is the on-disk parent dir of the source asset relative
	// to ProjectDir.
	FString SourceDiskPath;
	if (!FPackageName::TryConvertLongPackageNameToFilename(AssetPackagePath, SourceDiskPath))
	{
		UE_LOG(LogTemp, Error, TEXT("  Could not resolve disk path for %s"), *AssetPackagePath);
		return false;
	}
	FString SourceParentDir = FPaths::GetPath(SourceDiskPath);
	SourceParentDir = FPaths::ConvertRelativePathToFull(SourceParentDir);

	const FString ProjectDirFull = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir());
	FString RelToProject = SourceParentDir;
	FPaths::MakePathRelativeTo(RelToProject, *(ProjectDirFull / TEXT("")));

	const FString CookedRoot = FPaths::Combine(
		FPaths::ProjectSavedDir(), TEXT("Cooked/Windows"), ProjectName, RelToProject);

	if (!FPaths::DirectoryExists(CookedRoot))
	{
		UE_LOG(LogTemp, Error, TEXT("  Cooked output not found: %s"), *CookedRoot);
		return false;
	}

	// Filter cooked files to just this asset's stem (cook may have produced
	// adjacent siblings if they were dependencies).
	TArray<FString> AllCookedFiles;
	IFileManager::Get().FindFilesRecursive(AllCookedFiles, *CookedRoot, TEXT("*"), true, false);

	TArray<FString> CookedFiles;
	for (const FString& File : AllCookedFiles)
	{
		const FString BaseName = FPaths::GetBaseFilename(File);
		if (BaseName.Equals(Stem, ESearchCase::IgnoreCase))
		{
			CookedFiles.Add(File);
		}
	}

	if (CookedFiles.Num() == 0)
	{
		UE_LOG(LogTemp, Error, TEXT("  No cooked files for stem '%s' under %s"), *Stem, *CookedRoot);
		return false;
	}

	// --- Build response file + UnrealPak invocation ---
	// Per-pak deep mount: <PortablePakPrefix><AssetRelative>/<stem>/, where
	// AssetRelative is the package path past the leading slash.
	const FString PortablePakPrefix = TEXT("../../../TurboTwinPaks/Content/");
	FString AssetRelative = AssetPackagePath;
	AssetRelative.RemoveFromStart(TEXT("/"));
	// Strip the stem off — AssetRelative should be the parent virtual dir, then
	// we append the stem as the per-pak deep subdir.
	{
		const int32 LastSlash = AssetRelative.Find(TEXT("/"), ESearchCase::IgnoreCase, ESearchDir::FromEnd);
		if (LastSlash != INDEX_NONE)
		{
			AssetRelative = AssetRelative.Left(LastSlash);
		}
		else
		{
			AssetRelative.Empty();
		}
	}
	const FString DeepPerAssetMount = AssetRelative.IsEmpty()
		? FString::Printf(TEXT("%s%s/"), *PortablePakPrefix, *Stem)
		: FString::Printf(TEXT("%s%s/%s/"), *PortablePakPrefix, *AssetRelative, *Stem);

	const FString ResponseFile = FPaths::Combine(
		FPaths::ProjectIntermediateDir(), FString::Printf(TEXT("%s_filelist.txt"), *Stem));

	TArray<FString> Lines;
	for (const FString& File : CookedFiles)
	{
		// Pack each file at its leaf name (one level below the deep mount).
		FString LeafName = FPaths::GetCleanFilename(File);
		FString Src = File;
		Src.ReplaceInline(TEXT("\\"), TEXT("/"));
		const FString MountPath = DeepPerAssetMount + LeafName;
		Lines.Add(FString::Printf(TEXT("\"%s\" \"%s\""), *Src, *MountPath));
	}
	FFileHelper::SaveStringArrayToFile(Lines, *ResponseFile);

	const FString PakOut = FPaths::Combine(PakOutputDir, FString::Printf(TEXT("%s.pak"), *Stem));
	if (FPaths::FileExists(PakOut)) { IFileManager::Get().Delete(*PakOut); }

	const FString PakArgs = FString::Printf(
		TEXT("\"%s\" -Create=\"%s\" -MountPoint=\"%s\""),
		*PakOut, *ResponseFile, *DeepPerAssetMount);
	int32 PakRet = -1;
	FPlatformProcess::ExecProcess(*UnrealPak, *PakArgs, &PakRet, nullptr, nullptr);

	if (PakRet != 0 || !FPaths::FileExists(PakOut))
	{
		UE_LOG(LogTemp, Error, TEXT("  UnrealPak failed for %s (exit %d)"), *Stem, PakRet);
		return false;
	}

	const int64 PakSize = IFileManager::Get().FileSize(*PakOut);
	UE_LOG(LogTemp, Display, TEXT("  PAK CREATED: %s (%.1f KB, %d files)"),
		*PakOut, PakSize / 1024.0, CookedFiles.Num());

	// --- Sidecars ---
	const FString MountSidecarPath = FPaths::Combine(PakOutputDir, FString::Printf(TEXT("%s.mount"), *Stem));
	FFileHelper::SaveStringToFile(DeepPerAssetMount, *MountSidecarPath);

	DatasmithToNaniteHelpers::WritePakSidecars(PakOutputDir, Stem, AssetPackagePath, OverrideDtmi, OverrideFormat);

	return true;
}
#endif // 0

int32 UDatasmithToNaniteCommandlet::Main(const FString& Params)
{
	TArray<FString> Tokens;
	TArray<FString> Switches;
	TMap<FString, FString> ParamMap;
	ParseCommandLine(*Params, Tokens, Switches, ParamMap);

	if (!ParamMap.Contains(TEXT("ContentPath")))
	{
		UE_LOG(LogTemp, Error, TEXT("DatasmithToNanite: -ContentPath is required."));
		UE_LOG(LogTemp, Display, TEXT("Usage: -run=DatasmithToNanite -ContentPath=\"/Plugin/Path/To/Geometries\" [-MapPath=\"/Plugin/Maps/MyMap\"] [-PakOutputDir=\"C:/Paks\"] [-NoNanite] [-NoPivotCenterZ] [-NoPivotCenterXY] [-Recursive] [-Unversioned] [-FallbackPercent=0.15] [-Dtmi=...] [-Format=pak]"));
		return 1;
	}

	ContentPath = ParamMap[TEXT("ContentPath")];
	while (ContentPath.EndsWith(TEXT("/"))) { ContentPath.LeftChopInline(1); }

	MapPath = ParamMap.Contains(TEXT("MapPath")) ? ParamMap[TEXT("MapPath")] : FString();
	while (MapPath.EndsWith(TEXT("/"))) { MapPath.LeftChopInline(1); }

	PakOutputDir = ParamMap.Contains(TEXT("PakOutputDir"))
		? ParamMap[TEXT("PakOutputDir")]
		: GetDefault<UTurboTwinSettings>()->GetPakDirectory();

	OverrideDtmi   = ParamMap.Contains(TEXT("Dtmi"))   ? ParamMap[TEXT("Dtmi")]   : FString();
	OverrideFormat = ParamMap.Contains(TEXT("Format")) ? ParamMap[TEXT("Format")] : FString();

	bEnableNanite     = !Switches.Contains(TEXT("NoNanite"));
	bCenterPivotZ     = !Switches.Contains(TEXT("NoPivotCenterZ"));
	bCenterPivotXY    = !Switches.Contains(TEXT("NoPivotCenterXY"));
	bRecursive        = Switches.Contains(TEXT("Recursive"));
	bNonVersionedCook = Switches.Contains(TEXT("Unversioned"));
	bSeparateMapPak   = !Switches.Contains(TEXT("BundleMap"));

	if (ParamMap.Contains(TEXT("FallbackPercent")))
	{
		const float Parsed = FCString::Atof(*ParamMap[TEXT("FallbackPercent")]);
		if (Parsed >= 0.0f && Parsed <= 1.0f)
		{
			FallbackPercentTriangles = Parsed;
		}
	}

	if (ParamMap.Contains(TEXT("MaxCount")))
	{
		MaxCount = FMath::Max(0, FCString::Atoi(*ParamMap[TEXT("MaxCount")]));
	}

	UE_LOG(LogTemp, Display, TEXT("============================================"));
	UE_LOG(LogTemp, Display, TEXT("Datasmith to Nanite (per-mesh PAK) Batch Processor"));
	UE_LOG(LogTemp, Display, TEXT("============================================"));
	UE_LOG(LogTemp, Display, TEXT("  ContentPath  : %s"), *ContentPath);
	UE_LOG(LogTemp, Display, TEXT("  MapPath      : %s"), MapPath.IsEmpty() ? TEXT("(none)") : *MapPath);
	UE_LOG(LogTemp, Display, TEXT("  PakOutputDir : %s"), *PakOutputDir);
	UE_LOG(LogTemp, Display, TEXT("  Nanite       : %s"), bEnableNanite ? TEXT("Enabled") : TEXT("Disabled"));
	UE_LOG(LogTemp, Display, TEXT("  Pivot Center : XY=%s, Z-bottom=%s"),
		bCenterPivotXY ? TEXT("on") : TEXT("off"),
		bCenterPivotZ ? TEXT("on") : TEXT("off"));
	UE_LOG(LogTemp, Display, TEXT("  Recursive    : %s"), bRecursive ? TEXT("Yes") : TEXT("No"));
	UE_LOG(LogTemp, Display, TEXT("  Versioned    : %s"), bNonVersionedCook ? TEXT("No") : TEXT("Yes"));
	UE_LOG(LogTemp, Display, TEXT("  Fallback %%   : %.3f"), FallbackPercentTriangles);
	UE_LOG(LogTemp, Display, TEXT("  Map pak      : %s"),
		MapPath.IsEmpty() ? TEXT("(no map)") : (bSeparateMapPak ? TEXT("separate Levels/<Map>.pak") : TEXT("bundled into content pak")));
	UE_LOG(LogTemp, Display, TEXT("============================================"));

	IFileManager::Get().MakeDirectory(*PakOutputDir, true);

	// --- Phase 1: Enumerate static meshes under ContentPath ---
	IAssetRegistry& Registry =
		FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
	// Force a rescan of the input path so newly-added plugin content is visible.
	Registry.ScanPathsSynchronous({ ContentPath }, /*bForceRescanExistingAssets=*/false);

	TArray<FAssetData> AssetData;
	Registry.GetAssetsByPath(FName(*ContentPath), AssetData, /*bRecursive=*/bRecursive);

	TArray<UStaticMesh*> Meshes;
	Meshes.Reserve(AssetData.Num());
	for (const FAssetData& Data : AssetData)
	{
		if (UStaticMesh* Mesh = Cast<UStaticMesh>(Data.GetAsset()))
		{
			Meshes.Add(Mesh);
		}
	}

	if (Meshes.Num() == 0 && MapPath.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("DatasmithToNanite: No UStaticMesh assets under %s and no -MapPath. Nothing to do."), *ContentPath);
		return 0;
	}

	UE_LOG(LogTemp, Display, TEXT("Found %d static mesh(es) under %s"), Meshes.Num(), *ContentPath);

	if (MaxCount > 0 && Meshes.Num() > MaxCount)
	{
		UE_LOG(LogTemp, Display, TEXT("Limiting to first %d mesh(es) (-MaxCount=%d)"), MaxCount, MaxCount);
		Meshes.SetNum(MaxCount);
	}

	// --- Phase 1: Apply Nanite + pivot recenter to each mesh ---
	if (bEnableNanite || bCenterPivotZ || bCenterPivotXY)
	{
		UE_LOG(LogTemp, Display, TEXT("--- Phase 1: Nanite + pivot ---"));
		for (int32 i = 0; i < Meshes.Num(); ++i)
		{
			UStaticMesh* Mesh = Meshes[i];
			UE_LOG(LogTemp, Display, TEXT("[%d/%d] %s"), i + 1, Meshes.Num(), *Mesh->GetName());
			if (!ApplyNaniteAndPivot(Mesh))
			{
				TotalErrors++;
			}
		}
	}

	// --- Phase 2: Batched cook (one editor subprocess for everything) ---
	UE_LOG(LogTemp, Display, TEXT("--- Phase 2: Batched cook ---"));
	TArray<FString> PathsToCook;
	PathsToCook.Reserve(Meshes.Num() + 1);
	for (UStaticMesh* Mesh : Meshes)
	{
		PathsToCook.Add(Mesh->GetPackage()->GetName());
	}
	if (!MapPath.IsEmpty())
	{
		PathsToCook.Add(MapPath);
	}

	// Pull in the meshes' (and map's) hard-reference dependency closure — material
	// instances and their textures — restricted to this plugin's mount root. The
	// pak step only gathers cooked files per listed package, so without these the
	// pak ships geometry with no materials and the building renders untextured.
	{
		FString MountRootPrefix;
		{
			FString Root = ContentPath;
			Root.RemoveFromStart(TEXT("/"));
			int32 Slash = INDEX_NONE;
			Root.FindChar(TEXT('/'), Slash);
			const FString FirstSegment = (Slash != INDEX_NONE) ? Root.Left(Slash) : Root;
			MountRootPrefix = FString::Printf(TEXT("/%s/"), *FirstSegment);
		}

		TArray<FString> DependencyPaths;
		DatasmithToNaniteHelpers::GatherDependencyClosure(Registry, PathsToCook, MountRootPrefix, DependencyPaths);

		UE_LOG(LogTemp, Display, TEXT("Dependency closure: %d additional package(s) (materials/textures) under %s"),
			DependencyPaths.Num(), *MountRootPrefix);

		PathsToCook.Append(DependencyPaths);
	}

	if (!CookManyAssets(PathsToCook))
	{
		UE_LOG(LogTemp, Error, TEXT("Batched cook failed — skipping pak phase for all assets."));
		TotalErrors += PathsToCook.Num();
		return 1;
	}

	// --- Phase 3: Pak cooked assets ---
	TotalMeshesProcessed = Meshes.Num();

	const bool bSplitMap = bSeparateMapPak && !MapPath.IsEmpty();
	if (bSplitMap)
	{
		// Content pak = everything except the map; map pak = map alone, in Levels/.
		// Both share the plugin's mount point so the map's mesh refs resolve.
		UE_LOG(LogTemp, Display, TEXT("--- Phase 3a: Content pak (meshes) ---"));
		TArray<FString> MeshPaths = PathsToCook;
		MeshPaths.Remove(MapPath);

		if (MeshPaths.Num() > 0)
		{
			if (PakAllAssets(MeshPaths)) { ++TotalPaksCreated; }
			else { TotalErrors += MeshPaths.Num(); }
		}
		else
		{
			UE_LOG(LogTemp, Display, TEXT("No meshes to pak — map-only run."));
		}

		UE_LOG(LogTemp, Display, TEXT("--- Phase 3b: Map pak (Levels/) ---"));
		const FString LevelsDir = FPaths::Combine(PakOutputDir, TEXT("Levels"));
		const FString MapStem   = FPaths::GetCleanFilename(MapPath);
		if (PakAllAssets({ MapPath }, LevelsDir, MapStem)) { ++TotalPaksCreated; }
		else { ++TotalErrors; }
	}
	else
	{
		UE_LOG(LogTemp, Display, TEXT("--- Phase 3: Single-bundle pak ---"));
		if (PakAllAssets(PathsToCook)) { ++TotalPaksCreated; }
		else { TotalErrors += PathsToCook.Num(); }
	}

	// --- Summary ---
	UE_LOG(LogTemp, Display, TEXT("============================================"));
	UE_LOG(LogTemp, Display, TEXT("Summary"));
	UE_LOG(LogTemp, Display, TEXT("  Meshes processed : %d"), TotalMeshesProcessed);
	UE_LOG(LogTemp, Display, TEXT("  Paks created     : %d"), TotalPaksCreated);
	UE_LOG(LogTemp, Display, TEXT("  Errors           : %d"), TotalErrors);
	UE_LOG(LogTemp, Display, TEXT("============================================"));

	return TotalErrors > 0 ? 1 : 0;
}
