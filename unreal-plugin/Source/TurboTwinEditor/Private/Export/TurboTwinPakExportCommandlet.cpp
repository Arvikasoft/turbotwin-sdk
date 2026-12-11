// Copyright 2026 Arvikasoft.

#include "Export/TurboTwinPakExportCommandlet.h"

#include "PakCookShared.h"

#include "CookedUsdManifest.h"
#include "Editor.h"
#include "HAL/FileManager.h"
#include "Import/TurboTwinAssetImportSubsystem.h"
#include "Import/TurboTwinImportRecord.h"
#include "Import/TurboTwinImportSettings.h"
#include "IPlatformFilePak.h"
#include "Misc/App.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Misc/SecureHash.h"
#include "ProjectSettings/TurboTwinSettings.h"
#include "Settings/ProjectPackagingSettings.h"
#include "TurboTwinPakLoader.h"

UTurboTwinPakExportCommandlet::UTurboTwinPakExportCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

FString UTurboTwinPakExportCommandlet::ResolveDestinationRoot() const
{
	const UTurboTwinImportSettings* Settings = UTurboTwinImportSettings::Get();
	FString Root = (Settings && !Settings->DestinationRoot.IsEmpty())
		? Settings->DestinationRoot
		: TEXT("/Game/TurboTwinImports");
	while (Root.EndsWith(TEXT("/")))
	{
		Root.LeftChopInline(1);
	}
	return Root;
}

TArray<FString> UTurboTwinPakExportCommandlet::ResolveRequestedSlugs(
	const TMap<FString, FString>& ParamMap, const TArray<FString>& Switches, const FString& Root) const
{
	TArray<FString> Slugs;

	if (const FString* SlugsParam = ParamMap.Find(TEXT("Slugs")))
	{
		TArray<FString> RawTokens;
		SlugsParam->ParseIntoArray(RawTokens, TEXT(","), true);
		for (FString Token : RawTokens)
		{
			Token.TrimStartAndEndInline();
			if (!Token.IsEmpty())
			{
				Slugs.AddUnique(Token);
			}
		}
		return Slugs;
	}

	if (Switches.Contains(TEXT("All")))
	{
		FString RootDisk;
		if (!FPackageName::TryConvertLongPackageNameToFilename(Root, RootDisk))
		{
			UE_LOG(LogTemp, Error, TEXT("TurboTwinPakExport: -All: cannot resolve disk path for %s"), *Root);
			return Slugs;
		}

		TArray<FString> SubDirs;
		IFileManager::Get().FindFiles(SubDirs, *(RootDisk / TEXT("*")), /*Files=*/false, /*Directories=*/true);
		SubDirs.Sort();

		for (const FString& Dir : SubDirs)
		{
			TArray<FString> RecordFiles;
			IFileManager::Get().FindFiles(RecordFiles, *(RootDisk / Dir / TEXT("ImportRecord_*.uasset")), /*Files=*/true, /*Directories=*/false);
			if (RecordFiles.Num() > 0)
			{
				Slugs.Add(Dir);
			}
		}
	}

	return Slugs;
}

bool UTurboTwinPakExportCommandlet::LoadRecordForSlug(const FString& Root, const FString& Slug, const FString& PreferredFormat, const FString& ExportingModule, FExportCandidate& OutCandidate) const
{
	const FString DestPath = Root / Slug;

	FString DiskDir;
	if (!FPackageName::TryConvertLongPackageNameToFilename(DestPath, DiskDir))
	{
		UE_LOG(LogTemp, Error, TEXT("TurboTwinPakExport: %s: cannot resolve disk path for %s"), *Slug, *DestPath);
		return false;
	}

	TArray<FString> RecordFiles;
	IFileManager::Get().FindFiles(RecordFiles, *(DiskDir / TEXT("ImportRecord_*.uasset")), /*Files=*/true, /*Directories=*/false);
	if (RecordFiles.Num() == 0)
	{
		UE_LOG(LogTemp, Error, TEXT("TurboTwinPakExport: %s: no ImportRecord_* found under %s"), *Slug, *DiskDir);
		return false;
	}
	RecordFiles.Sort();

	FString ChosenFile;
	if (!PreferredFormat.IsEmpty())
	{
		// Explicit format from the caller (the Assets tab's dropdown): use exactly that
		// record or fail loudly — silently cooking another imported format is how a glb
		// import once shipped in place of the intended usd one (shifted placements,
		// floating buildings; see header doc).
		const FString Wanted = FString::Printf(TEXT("ImportRecord_%s.uasset"), *PreferredFormat.ToLower());
		const FString* Found = RecordFiles.FindByPredicate(
			[&Wanted](const FString& F) { return F.Equals(Wanted, ESearchCase::IgnoreCase); });
		if (!Found)
		{
			UE_LOG(LogTemp, Error, TEXT("TurboTwinPakExport: %s: -Format=%s requested but %s not found under %s (records: %s)"),
				*Slug, *PreferredFormat, *Wanted, *DiskDir, *FString::Join(RecordFiles, TEXT(", ")));
			return false;
		}
		ChosenFile = *Found;
	}
	else
	{
		if (RecordFiles.Num() > 1)
		{
			// Decision 2 doesn't specify a tie-break for a slug with more than one imported
			// format -- pick deterministically (alphabetically-first) and say so.
			UE_LOG(LogTemp, Warning, TEXT("TurboTwinPakExport: %s: %d import records found under %s; using %s"),
				*Slug, RecordFiles.Num(), *DiskDir, *RecordFiles[0]);
		}
		ChosenFile = RecordFiles[0];
	}

	FString FormatFromFile = FPaths::GetBaseFilename(ChosenFile);
	FormatFromFile.RemoveFromStart(TEXT("ImportRecord_"));

	const FString RecordPackagePath = DestPath / FString::Printf(TEXT("ImportRecord_%s"), *FormatFromFile);
	const FString ShortName = FPackageName::GetShortName(RecordPackagePath);
	const UTurboTwinImportRecord* Record = LoadObject<UTurboTwinImportRecord>(
		nullptr, *FString::Printf(TEXT("%s.%s"), *RecordPackagePath, *ShortName));
	if (!Record)
	{
		UE_LOG(LogTemp, Error, TEXT("TurboTwinPakExport: %s: failed to load %s"), *Slug, *RecordPackagePath);
		return false;
	}
	if (Record->AssetId == 0)
	{
		// Decision 2: "error loudly if the ImportRecord can't provide asset_id" -- stem-name
		// resolution would MISS at publish time (import slugs are not asset names), so a
		// record with no asset_id can never produce a usable .asset.json lineage sidecar.
		UE_LOG(LogTemp, Error, TEXT("TurboTwinPakExport: %s: import record %s has AssetId=0 -- cannot build lineage"),
			*Slug, *RecordPackagePath);
		return false;
	}
	if (!ExportingModule.IsEmpty() && !Record->SourceModule.IsEmpty()
		&& !Record->SourceModule.Equals(ExportingModule, ESearchCase::IgnoreCase))
	{
		// Identity guard: the record's ids are
		// per-module. Cooking it here and publishing would attach another org's geometry to
		// whatever same-named asset this org has -- green toast, wrong content.
		UE_LOG(LogTemp, Error, TEXT("TurboTwinPakExport: %s: import record was written under asset module '%s' (as '%s'), but this export runs under '%s' -- refusing. Export it from that org, or delete the import folder and re-import here."),
			*Slug, *Record->SourceModule, *Record->AssetName, *ExportingModule);
		return false;
	}

	OutCandidate.AssetId = Record->AssetId;
	OutCandidate.Format = Record->RenditionFormat.IsEmpty() ? FormatFromFile : Record->RenditionFormat;
	// Authorized pak-export lineage fix: verbatim from the record (0 = unknown/legacy) — see
	// FTurboTwinAssetLineage::SourceRenditionId's own doc for the graceful-omission contract.
	OutCandidate.SourceRenditionId = Record->SourceRenditionId;
	OutCandidate.AssetName = Record->AssetName;
	OutCandidate.SourceModule = Record->SourceModule;
	OutCandidate.SourceHash = Record->ContentHash;
	return true;
}

int32 UTurboTwinPakExportCommandlet::RunMapExport(const FString& MapPackage, const FString& BaseBuildDir, const FString& PakOutputDir) const
{
	FString MapFilename;
	if (!FPackageName::IsValidLongPackageName(MapPackage) || !FPackageName::DoesPackageExist(MapPackage, &MapFilename)
		|| FPaths::GetExtension(MapFilename, /*bIncludeDot=*/true) != FPackageName::GetMapPackageExtension())
	{
		UE_LOG(LogTemp, Error, TEXT("TurboTwinPakExport: -Map=%s is not an existing map package (expected a long package path like /Game/Maps/SiteA)."), *MapPackage);
		return 1;
	}

	const FString MapStem = FPackageName::GetShortName(MapPackage);
	const FString ProjectName = FApp::GetProjectName();
	const FString SavedDirFull = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir());
	UE_LOG(LogTemp, Display, TEXT("[1/1] Processing: %s"), *MapStem);

	// Base file set first: a missing base is a hard error and costs seconds, the cook minutes.
	const FString BaseDir = BaseBuildDir.IsEmpty()
		? FPaths::Combine(SavedDirFull, TEXT("StagedBuilds/Windows"))
		: FPaths::ConvertRelativePathToFull(BaseBuildDir);
	TMap<FString, TurboTwinPakExport::FBasePakEntry> BaseEntries;
	if (!TurboTwinPakExport::BuildBaseFileSet(BaseDir, BaseEntries))
	{
		return 1;
	}

	// Isolated per-map cooked tree, wiped before every cook. -legacyiterative keeps every
	// package ever cooked into a tree and reports all of them as cooked again, whether or
	// not the map still references them, so a reused tree cannot tell stale from current
	// (a first run cooked 7000 engine files into this tree through an always-cook entry
	// that was later removed; the next export shipped them all). A fresh tree costs one
	// full closure cook per export, about a minute on a site-sized closure. Never the shared
	// Saved/Cooked either, where a walk would leak one site's content into another's pak.
	// No -TTCookTurboTwinImports here, so the import root's never-cook guard stays in force.
	// Always unversioned: Package Project (UAT) cooks the base unversioned by default, and a
	// versioned cook would differ from it in every shared package and defeat the hash filter.
	// The cooker only warns about unversioned plus -legacyiterative.
	const FString OutputDir = FPaths::Combine(SavedDirFull, TEXT("LevelPaks"), MapStem);
	if (FPaths::DirectoryExists(OutputDir) && !IFileManager::Get().DeleteDirectory(*OutputDir, /*RequireExists=*/false, /*Tree=*/true))
	{
		UE_LOG(LogTemp, Error, TEXT("TurboTwinPakExport: could not clear the previous cook tree %s (a file open in another process?)."), *OutputDir);
		return 1;
	}
	UE_LOG(LogTemp, Display, TEXT("TurboTwinPakExport: cooking %s into a fresh tree %s (full closure every export)..."), *MapPackage, *OutputDir);
	if (!TurboTwinPakExport::RunBatchedCook({ MapPackage }, /*bUnversioned=*/true, FString::Printf(TEXT("-OutputDir=\"%s\""), *OutputDir)))
	{
		UE_LOG(LogTemp, Error, TEXT("TurboTwinPakExport: cook of %s failed."), *MapPackage);
		return 1;
	}

	FString CookRoot;
	if (!TurboTwinPakExport::FindIsolatedCookRoot(OutputDir, ProjectName, CookRoot))
	{
		return 1;
	}

	// Plugins that on-demand import paks mount at ../../../TurboTwinPaks/Content/<Plugin>/ (their
	// .mount sidecars under the pak directory). Such a plugin's Content is an import root: dropped,
	// never required in the base.
	TSet<FString> ImportPlugins;
	{
		const FString PortablePakPrefix = TEXT("../../../TurboTwinPaks/Content/");
		TArray<FString> MountFiles;
		IFileManager::Get().FindFilesRecursive(MountFiles, *GetDefault<UTurboTwinSettings>()->GetPakDirectory(), TEXT("*.mount"), true, false);
		for (const FString& MountFile : MountFiles)
		{
			FString MountText;
			if (FFileHelper::LoadFileToString(MountText, *MountFile) && MountText.TrimStartAndEnd().StartsWith(PortablePakPrefix))
			{
				FString Plugin = MountText.TrimStartAndEnd().Mid(PortablePakPrefix.Len());
				int32 Slash;
				if (Plugin.FindChar(TEXT('/'), Slash))
				{
					Plugin.LeftInline(Slash);
				}
				ImportPlugins.Add(Plugin);
			}
		}
	}

	int32 Kept = 0, DroppedMatching = 0, DroppedMismatch = 0, DroppedImportRoot = 0, DroppedNonContent = 0;

	// Chunk layout, the same shape as the engine's own pakchunk*.pak: the mount point is the
	// engine-relative root and every entry keeps its full cooked-tree path
	// (<Project>/Content/..., Engine/Content/..., <Project>/Plugins/<Plugin>/Content/...).
	// Engine and plugin content the base lacks (a site material's engine material functions,
	// say) rides in the pak instead of forcing an always-cook entry on the consumer. The
	// runtime mounts it additively under the engine-owned roots, which are registered already
	// (FTurboTwinPakLoader::MountSinglePak treats "../../../" like a project-root pak).
	const FString Mount = TEXT("../../../");
	const FString ProjectContentPrefix = Mount + ProjectName + TEXT("/Content/");
	const FString PluginsPrefix = Mount + ProjectName + TEXT("/Plugins/");
	const FString EnginePrefix = Mount + TEXT("Engine/");
	FString ImportRootMount;
	{
		FString ImportRoot = ResolveDestinationRoot();
		if (ImportRoot.RemoveFromStart(TEXT("/Game/")) && !ImportRoot.IsEmpty())
		{
			ImportRootMount = ProjectContentPrefix + ImportRoot + TEXT("/");
		}
	}

	TMap<FString, TRefCountPtr<FPakFile>> OpenBasePaks;
	const auto Keep = [&](const FString& MountPath, const FString& SourceFile) -> bool
	{
		// Only Content folders ship. Cooker metadata (AssetRegistry.bin, Metadata/, global
		// shader caches) lives beside them in the isolated tree and belongs to no pak.
		if (!MountPath.Contains(TEXT("/Content/")))
		{
			++DroppedNonContent;
			return false;
		}
		if (!ImportRootMount.IsEmpty() && MountPath.StartsWith(ImportRootMount))
		{
			++DroppedImportRoot;
			return false;
		}
		// Content of a plugin that on-demand import paks mount is another pak's content.
		// The folder right above the first /Content/ names the plugin (or "Engine").
		if (MountPath.StartsWith(PluginsPrefix) || MountPath.StartsWith(EnginePrefix))
		{
			const FString Rel = MountPath.Mid(Mount.Len());
			if (ImportPlugins.Contains(FPaths::GetCleanFilename(Rel.Left(Rel.Find(TEXT("/Content/"))))))
			{
				++DroppedImportRoot;
				return false;
			}
		}
		const TurboTwinPakExport::FBasePakEntry* Base = BaseEntries.Find(MountPath);
		if (!Base)
		{
			++Kept;
			return true;
		}
		// A compressed entry's listed SHA1 covers the compressed bytes (see BuildBaseFileSet), so
		// hash its decompressed bytes instead. An unreadable entry counts as a mismatch below.
		FString BaseSha1 = Base->Sha1;
		if (Base->bCompressed && !TurboTwinPakExport::HashCompressedBaseEntry(MountPath, *Base, OpenBasePaks, BaseSha1))
		{
			BaseSha1.Reset();
		}
		TArray64<uint8> Bytes;
		const bool bSame = !BaseSha1.IsEmpty() && FFileHelper::LoadFileToArray(Bytes, *SourceFile)
			&& FSHA1::HashBuffer(Bytes.GetData(), Bytes.Num()).ToString().Equals(BaseSha1, ESearchCase::IgnoreCase);
		if (bSame)
		{
			++DroppedMatching;
		}
		else
		{
			// v1 drops a site-side edit to shared content visibly: fix by moving the edit to
			// the base or promoting the asset out of the shared folder. Only project Content
			// can be a site edit, so only that warns. Engine and plugin content differs from
			// the base by construction (this cook inlines shader maps, the base shares them):
			// hundreds of editor materials per run, nothing anyone can act on, logged at Verbose.
			if (MountPath.StartsWith(ProjectContentPrefix))
			{
				UE_LOG(LogTemp, Warning, TEXT("TurboTwinPakExport: differs from the base build, dropped: %s"), *MountPath);
			}
			else
			{
				UE_LOG(LogTemp, Verbose, TEXT("TurboTwinPakExport: engine/plugin file differs from the base build (cook settings), dropped: %s"), *MountPath);
			}
			++DroppedMismatch;
		}
		return false;
	};

	// The whole isolated tree, not just the project Content folder: engine and plugin
	// Content the base lacks is kept with its own path under the chunk-layout mount.
	FString ResponseFile;
	const bool bListed = TurboTwinPakExport::BuildPakFileList(
		CookRoot, MapStem, Mount, ResponseFile, /*bStripStemPrefix=*/false, Keep);

	UE_LOG(LogTemp, Display, TEXT("TurboTwinPakExport: %s: kept %d, dropped-matching %d, dropped-mismatch %d, dropped-import-root %d, dropped-non-content %d"),
		*MapStem, Kept, DroppedMatching, DroppedMismatch, DroppedImportRoot, DroppedNonContent);

	if (!bListed)
	{
		return 1;
	}

	// Compress like the base does (Project Settings > Packaging > Create compressed cooked
	// packages, Oodle by default): a site's 8K textures and Nanite meshes are the bulk of a
	// level pak, and the runtime reads compressed paks natively. Model paks (slug mode) stay
	// uncompressed so their published bytes do not change: compressing them changes every
	// pak's content hash and every client re-downloads every model. Revisit only with a
	// measured size win on a representative asset set (see the slug-mode RunUnrealPakCreate).
	FString PakExtraArgs;
	if (const UProjectPackagingSettings* Packaging = GetDefault<UProjectPackagingSettings>(); Packaging && Packaging->bCompressed)
	{
		const FString Format = Packaging->PackageCompressionFormat.IsEmpty() ? FString(TEXT("Oodle")) : Packaging->PackageCompressionFormat;
		PakExtraArgs = FString::Printf(TEXT("-compress -compressionformats=%s"), *Format);
	}

	const FString PakOutPath = FPaths::Combine(PakOutputDir, FString::Printf(TEXT("%s.pak"), *MapStem));
	if (!TurboTwinPakExport::RunUnrealPakCreate(PakOutPath, ResponseFile, Mount, PakExtraArgs))
	{
		return 1;
	}

	const FString MountSidecarPath = FPaths::Combine(PakOutputDir, FString::Printf(TEXT("%s.mount"), *MapStem));
	if (!FFileHelper::SaveStringToFile(Mount, *MountSidecarPath))
	{
		UE_LOG(LogTemp, Warning, TEXT("  mount sidecar write failed: %s"), *MountSidecarPath);
	}

	// base_build = fingerprint of the base's pak chunks (SHA1 over pakchunk*.pak in name
	// order), the same computation the packaged app runs over its own chunks. Any
	// repackage changes it, which is the point: the runtime warns exactly when the
	// "republish after every base upload" rule was skipped. No manual version bump.
	TArray<FString> BasePakPaths;
	for (const TPair<FString, TurboTwinPakExport::FBasePakEntry>& Entry : BaseEntries)
	{
		BasePakPaths.AddUnique(Entry.Value.PakPath);
	}
	const FString BaseFingerprint = FTurboTwinPakLoader::ComputePakSetFingerprint(BasePakPaths);
	if (BaseFingerprint.IsEmpty())
	{
		UE_LOG(LogTemp, Error, TEXT("TurboTwinPakExport: could not fingerprint the base build's pak chunks under %s."), *BaseDir);
		return 1;
	}
	UE_LOG(LogTemp, Display, TEXT("TurboTwinPakExport: base fingerprint %s over %d pak chunk(s)."), *BaseFingerprint, BasePakPaths.Num());

	TurboTwinPakExport::FTurboTwinAssetLineage Lineage;
	// AssetId stays 0: sentinel for "no store asset yet", the launcher resolves by name (the
	// map stem). See FTurboTwinAssetLineage::AssetId; do not replace it with a real id.
	Lineage.AssetId = 0;
	Lineage.Map = MapPackage;
	Lineage.BaseBuild = BaseFingerprint;
	// A level has no model bounds: an explicit empty box writes the zero-box bounds sidecar
	// without the "no bounds provided" warning.
	TurboTwinPakExport::WriteSidecars(PakOutputDir, MapStem, FBox(ForceInit),
		TEXT("{\n  \"nodes\": [],\n  \"units\": \"centimeters\"\n}\n"), Lineage);

	UE_LOG(LogTemp, Display, TEXT("TurboTwinPakExport: complete -- level pak %s created."), *PakOutPath);
	return 0;
}

int32 UTurboTwinPakExportCommandlet::Main(const FString& Params)
{
	TArray<FString> Tokens;
	TArray<FString> Switches;
	TMap<FString, FString> ParamMap;
	ParseCommandLine(*Params, Tokens, Switches, ParamMap);

	// -PrintNeverCook: standalone diagnostic, no -Slugs/-All required. Logs the LIVE, POST
	// command-line-override state of ProjectPackagingSettings.DirectoriesToNeverCook from
	// GConfig -- i.e. exactly what a cook subprocess launched with the SAME -ini: argument(s)
	// would see. Self-verifies the CRITICAL companion override below without needing an
	// imported asset on disk: run this commandlet with the override appended and confirm the
	// printed list lacks the "/Game/TurboTwinImports" entry while every other entry survives.
	if (Switches.Contains(TEXT("PrintNeverCook")))
	{
		TArray<FString> NeverCook;
		GConfig->GetArray(TEXT("/Script/UnrealEd.ProjectPackagingSettings"), TEXT("DirectoriesToNeverCook"), NeverCook, GGameIni);
		UE_LOG(LogTemp, Display, TEXT("TurboTwinPakExport: -PrintNeverCook: %d DirectoriesToNeverCook entr%s (from %s):"),
			NeverCook.Num(), NeverCook.Num() == 1 ? TEXT("y") : TEXT("ies"), *GGameIni);
		for (const FString& Entry : NeverCook)
		{
			UE_LOG(LogTemp, Display, TEXT("  %s"), *Entry);
		}
		return 0;
	}

	const bool bMapMode = ParamMap.Contains(TEXT("Map"));
	if (bMapMode && (ParamMap.Contains(TEXT("Slugs")) || Switches.Contains(TEXT("All"))))
	{
		UE_LOG(LogTemp, Error, TEXT("TurboTwinPakExport: -Map= cannot be combined with -Slugs= or -All."));
		return 1;
	}

	// Decision 4: default pak output = the launcher's package-on-demand scan root.
	// Default output is the pak directory ROOT ({ProjectDir}/TurboTwin/Paks) -- the same
	// place the USD/Datasmith converters write and the editor pak loader + runtime
	// AcquirePakForStem read. (Not the OnDemand/ subtree: that split belongs to the
	// launcher upload workflow, and the user's established pipeline reads the root.)
	// Level paks (-Map) go to the Levels/ subfolder instead: the folder the runtime
	// mounts after the content paks (FTurboTwinPakLoader::MountAllInDirectory), and one
	// that keeps them apart from the model paks a package-on-demand run sweeps up.
	FString PakOutputDir = ParamMap.Contains(TEXT("PakOutputDir"))
		? ParamMap[TEXT("PakOutputDir")]
		: ParamMap.Contains(TEXT("Map"))
			? FPaths::Combine(GetDefault<UTurboTwinSettings>()->GetPakDirectory(), TEXT("Levels"))
			: GetDefault<UTurboTwinSettings>()->GetPakDirectory();
	FPaths::NormalizeDirectoryName(PakOutputDir);
	IFileManager::Get().MakeDirectory(*PakOutputDir, /*Tree=*/true);

	const bool bUnversioned = Switches.Contains(TEXT("Unversioned"));

	if (bMapMode)
	{
		return RunMapExport(ParamMap[TEXT("Map")], ParamMap.FindRef(TEXT("BaseBuild")), PakOutputDir);
	}

	const FString Root = ResolveDestinationRoot();
	const TArray<FString> Slugs = ResolveRequestedSlugs(ParamMap, Switches, Root);
	if (Slugs.Num() == 0)
	{
		UE_LOG(LogTemp, Error, TEXT("TurboTwinPakExport: nothing to export -- pass -Slugs=a,b,c, -All or -Map=/Game/..."));
		UE_LOG(LogTemp, Display, TEXT("Usage: -run=TurboTwinPakExport (-Slugs=Foo_123,Bar_456[@glb] | -All | -Map=/Game/Maps/SiteA) [-BaseBuild=...] [-PakOutputDir=...] [-Unversioned]"));
		return 1;
	}

	// -ExcludePayloads=/Game/..._C,/Game/..._C : payload classes the author
	// UNCHECKED in the editor export dialog. Comma-safe: object paths cannot
	// contain commas. Forwarded into BuildExportManifest, which logs each drop.
	TSet<FString> ExcludedPayloadClasses;
	if (ParamMap.Contains(TEXT("ExcludePayloads")))
	{
		TArray<FString> Parts;
		ParamMap[TEXT("ExcludePayloads")].ParseIntoArray(Parts, TEXT(","), /*CullEmpty=*/true);
		ExcludedPayloadClasses.Append(Parts);
	}

	UTurboTwinAssetImportSubsystem* ImportSubsystem = GEditor ? GEditor->GetEditorSubsystem<UTurboTwinAssetImportSubsystem>() : nullptr;
	if (!ImportSubsystem)
	{
		UE_LOG(LogTemp, Error, TEXT("TurboTwinPakExport: UTurboTwinAssetImportSubsystem unavailable."));
		return 1;
	}

	int32 TotalErrors = 0;
	int32 TotalPaksCreated = 0;

	// --- Phase 1: resolve + (re)generate every slug's export manifest up front, so a bad
	// slug is dropped (loudly) before any cook subprocess is spent on the batch. ---
	TArray<FExportCandidate> Candidates;
	Candidates.Reserve(Slugs.Num());
	// Optional -Format=<fmt>: the Assets tab forwards its dropdown selection so the
	// export cooks the record the user is LOOKING at, not the alphabetical winner.
	const FString* FormatParam = ParamMap.Find(TEXT("Format"));
	const FString PreferredFormat = FormatParam ? *FormatParam : FString();
	// Optional -Module=<asset module>: the editor's connected module, compared against each
	// record's SourceModule field (see LoadRecordForSlug). Absent = no check (legacy callers).
	const FString ExportingModule = ParamMap.FindRef(TEXT("Module"));
	const FString ProjectName = FApp::GetProjectName();
	const FString ProjectDirFull = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir());

	for (const FString& Token : Slugs)
	{
		// "Slug@fmt" overrides -Format per slug (the Assets tab with several formats listed,
		// where rows differ). '@' is not a valid package-name character, so it cannot be a slug's.
		FString Slug = Token;
		FString SlugFormat = PreferredFormat;
		Token.Split(TEXT("@"), &Slug, &SlugFormat);
		FExportCandidate Candidate;
		Candidate.Slug = Slug;
		Candidate.DestPath = Root / Slug;
		if (!LoadRecordForSlug(Root, Slug, SlugFormat, ExportingModule, Candidate))
		{
			++TotalErrors;
			continue;
		}
		const uint64 AssetId = Candidate.AssetId;
		const FString Format = Candidate.Format;

		if (!ImportSubsystem->BuildExportManifest(AssetId, Format, Candidate.ManifestPackagePath, Candidate.BoundsCm, &Candidate.bHasPayloadActors,
			ExcludedPayloadClasses.Num() > 0 ? &ExcludedPayloadClasses : nullptr))
		{
			++TotalErrors;
			continue;
		}

		FString SourceParentDir;
		if (!FPackageName::TryConvertLongPackageNameToFilename(Candidate.DestPath, SourceParentDir))
		{
			UE_LOG(LogTemp, Error, TEXT("  Could not resolve source disk path for %s"), *Candidate.DestPath);
			++TotalErrors;
			continue;
		}
		SourceParentDir = FPaths::ConvertRelativePathToFull(SourceParentDir);
		FString RelToProject = SourceParentDir;
		FPaths::MakePathRelativeTo(RelToProject, *(ProjectDirFull / TEXT("")));
		Candidate.CookedRoot = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Cooked/Windows"), ProjectName, RelToProject);

		Candidates.Add(MoveTemp(Candidate));
	}

	if (Candidates.Num() == 0)
	{
		UE_LOG(LogTemp, Error, TEXT("TurboTwinPakExport: no exportable asset produced a manifest -- nothing to cook."));
		return TotalErrors > 0 ? 1 : 0;
	}

	// --- Phase 2: batched cook of every candidate's manifest target in one subprocess. ---
	TArray<FString> PackageTargets;
	PackageTargets.Reserve(Candidates.Num());
	for (const FExportCandidate& Candidate : Candidates)
	{
		PackageTargets.Add(Candidate.ManifestPackagePath);
	}

	// CRITICAL companion to DefaultGame.ini's +DirectoriesToNeverCook=(Path="/Game/TurboTwinImports")
	// (added alongside this commandlet, so packaged builds never ship the working import
	// content) -- that entry would otherwise deny these exact -Package= targets, since they
	// live inside the very directory it excludes.
	//
	// This used to be the engine's targeted-removal -ini override
	// (`-ini:Game:[...]:-DirectoriesToNeverCook=(Path="/Game/TurboTwinImports")`), which
	// requires the value text to BYTE-match the ini entry's raw string, inner quotes included.
	// The quotes did not reliably survive the subprocess command-line round-trip (observed
	// in a consumer project: the cook child logged the override quote-less, the
	// removal no-op'd against the quoted ini entry, and the cook silently skipped every
	// export target -- "BuildPakFileList: cooked output not found" with a 0-error cook log).
	// The switch below is quoting-proof: FTurboTwinEditorModule::StartupModule detects it in
	// the cook subprocess and removes the entry from the UProjectPackagingSettings CDO by
	// PARSED path comparison, immune to ini formatting. -PrintNeverCook remains the
	// diagnostic for the live post-override array.
	const FString NeverCookOverride = TEXT("-TTCookTurboTwinImports");

	UE_LOG(LogTemp, Display, TEXT("============================================"));
	UE_LOG(LogTemp, Display, TEXT("TurboTwinPakExport: cooking %d asset(s)..."), Candidates.Num());
	UE_LOG(LogTemp, Display, TEXT("============================================"));

	if (!TurboTwinPakExport::RunBatchedCook(PackageTargets, bUnversioned, NeverCookOverride))
	{
		UE_LOG(LogTemp, Error, TEXT("TurboTwinPakExport: batched cook failed -- skipping pak creation for all %d asset(s)."),
			Candidates.Num());
		return 1;
	}

	// base_build for model paks: the same fingerprint as -Map= mode (SHA1 over the base's
	// pakchunk*.pak in name order), so the runtime can warn when a pak predates the running
	// base. Optional here: the Assets tab passes no -BaseBuild, and a missing staged base
	// only drops the `base_build` field, never the export. No base file set or filter in slug mode.
	FString BaseFingerprint;
	{
		const FString BaseBuildParam = ParamMap.FindRef(TEXT("BaseBuild"));
		const FString BaseDir = BaseBuildParam.IsEmpty()
			? FPaths::Combine(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()), TEXT("StagedBuilds/Windows"))
			: FPaths::ConvertRelativePathToFull(BaseBuildParam);
		TArray<FString> BasePaks;
		if (FPaths::DirectoryExists(BaseDir))
		{
			IFileManager::Get().FindFilesRecursive(BasePaks, *BaseDir, TEXT("pakchunk*.pak"), /*Files=*/true, /*Directories=*/false);
		}
		if (BasePaks.Num() > 0)
		{
			BaseFingerprint = FTurboTwinPakLoader::ComputePakSetFingerprint(BasePaks);
		}
		if (BaseFingerprint.IsEmpty())
		{
			UE_LOG(LogTemp, Display, TEXT("TurboTwinPakExport: no staged base, model paks exported without base_build (looked in %s)."), *BaseDir);
		}
		else
		{
			UE_LOG(LogTemp, Display, TEXT("TurboTwinPakExport: base fingerprint %s over %d pak chunk(s) under %s."), *BaseFingerprint, BasePaks.Num(), *BaseDir);
		}
	}

	// --- Phase 3: per-asset pak + sidecars from the batched cook's output. ---
	// SINGLE-SLUG per-asset mount: the pak mounts at the asset's own import root, so every
	// cooked package appears in the UFS at exactly its cooked name — required for the
	// manifest's mesh/material soft references to resolve in a packaged build.
	// USDToNaniteCommandlet's deep {Stem}/{Stem}/ shape is correct only there, because that
	// commandlet IMPORTS into doubled paths; editor imports are single-slug, and the doubled
	// mount shipped paks whose meshes sat one level away from every referenced name (see
	// BuildExportManifest's manifest-location comment for the packaged-build failure).
	const FString PortablePakPrefix = TEXT("../../../TurboTwinPaks/Content/");
	const FString HierarchyStub = TEXT("{\n  \"nodes\": [],\n  \"units\": \"centimeters\"\n}\n");
	TSet<FString> UsedPakStems; // same-name assets collide on output stems -- warn, don't silently clobber

	for (int32 i = 0; i < Candidates.Num(); ++i)
	{
		const FExportCandidate& Candidate = Candidates[i];
		// Note: FTurboTwinPakExportLauncher's stdout progress parse looks for "Paking:", so it
		// does not pick this line up and shows no per-asset progress.
		UE_LOG(LogTemp, Display, TEXT("[%d/%d] Processing: %s"), i + 1, Candidates.Num(), *Candidate.Slug);

		// The cook does not retry a package that failed before until its source changes: a later
		// run reports success and leaves it out. A pak without its point cloud would look fine all
		// the way to publish, so refuse it here.
		bool bMissingPointCloud = false;
		if (const UCookedUsdManifest* Manifest = LoadObject<UCookedUsdManifest>(nullptr, *(Candidate.ManifestPackagePath + TEXT(".CookedManifest"))))
		{
			for (const TSoftObjectPtr<UObject>& Cloud : Manifest->PointClouds)
			{
				const FString CookedFile = Candidate.CookedRoot / Cloud.GetAssetName() + TEXT(".uasset");
				if (!FPaths::FileExists(CookedFile))
				{
					UE_LOG(LogTemp, Error, TEXT("TurboTwinPakExport: %s: the cook left out point cloud %s (no %s). If an earlier cook of it failed, delete %s and export again."),
						*Candidate.Slug, *Cloud.ToString(), *CookedFile,
						*FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Cooked/Windows"))));
					bMissingPointCloud = true;
				}
			}
		}
		if (bMissingPointCloud)
		{
			++TotalErrors;
			continue;
		}

		// Output basenames use the asset's NAME, not the import-folder slug: the slug's
		// _{AssetId} suffix exists to keep CONTENT folders unique, but paks follow the
		// established stem convention (AG_Mill.pak, not AG_Mill_7.pak). The .asset.json
		// lineage pins publishing to the right asset regardless of the stem, and a
		// same-name collision inside one run is warned about below rather than silently
		// overwritten.
		FString PakStem = Candidate.Slug;
		{
			const FString IdSuffix = FString::Printf(TEXT("_%llu"), Candidate.AssetId);
			if (PakStem.EndsWith(IdSuffix))
			{
				PakStem.LeftChopInline(IdSuffix.Len());
			}
		}
		if (UsedPakStems.Contains(PakStem))
		{
			UE_LOG(LogTemp, Warning,
				TEXT("  pak stem '%s' already produced by another asset in this run -- overwriting. ")
				TEXT("Rename one of the assets in the store if both outputs are needed."), *PakStem);
		}
		UsedPakStems.Add(PakStem);

		FString AssetRelative = Candidate.DestPath;
		AssetRelative.RemoveFromStart(TEXT("/"));
		const FString MountPoint = FString::Printf(TEXT("%s%s/"), *PortablePakPrefix, *AssetRelative);

		// Ship only cooked files whose source package still exists, so a mesh dropped by a
		// re-import never ships in a later pak of this slug. Never delete the slug's cooked
		// folder instead: -legacyiterative trusts the shared tree's
		// Metadata/DevelopmentAssetRegistry.bin, counts unchanged packages as already cooked
		// and would never rewrite the deleted files. The cooker removes cooked files of
		// deleted sources itself (FLooseCookedPackageWriter::PopulateOplog); this is the guard.
		const auto KeepCurrentPackages = [&Candidate](const FString& MountPath, const FString& SourceFile)
		{
			FString Rel = SourceFile.Mid(Candidate.CookedRoot.Len());
			while (Rel.StartsWith(TEXT("/"))) { Rel.RemoveAt(0); }
			// Strip every extension of the leaf: Mesh.uasset, Mesh.uexp, Mesh.m.ubulk -> Mesh.
			const int32 LeafStart = Rel.Find(TEXT("/"), ESearchCase::CaseSensitive, ESearchDir::FromEnd) + 1;
			const int32 Dot = Rel.Find(TEXT("."), ESearchCase::CaseSensitive, ESearchDir::FromStart, LeafStart);
			if (Dot != INDEX_NONE) { Rel.LeftInline(Dot); }
			const FString PackageName = Candidate.DestPath / Rel;
			if (FPackageName::DoesPackageExist(PackageName))
			{
				return true;
			}
			UE_LOG(LogTemp, Display, TEXT("TurboTwinPakExport: leaving out %s, its source package %s no longer exists."),
				*MountPath, *PackageName);
			return false;
		};
		FString ResponseFile;
		if (!TurboTwinPakExport::BuildPakFileList(Candidate.CookedRoot, Candidate.Slug, MountPoint, ResponseFile,
			/*bStripStemPrefix=*/true, KeepCurrentPackages))
		{
			++TotalErrors;
			continue;
		}

		const FString PakOutPath = FPaths::Combine(PakOutputDir, FString::Printf(TEXT("%s.pak"), *PakStem));
		// Uncompressed on purpose, unlike level paks (RunMapExport): compression changes every
		// model pak's content hash, so every client would re-download every model on its next
		// republish. Decision: stay uncompressed until a measured size win on a representative
		// asset set justifies that one-time re-download.
		if (!TurboTwinPakExport::RunUnrealPakCreate(PakOutPath, ResponseFile, MountPoint))
		{
			++TotalErrors;
			continue;
		}
		++TotalPaksCreated;

		// .mount: not part of TurboTwinPakExport::WriteSidecars (bounds/hierarchy/asset only)
		// -- written directly, same convention as USDToNaniteCommandlet.cpp:1343-1344.
		const FString MountSidecarPath = FPaths::Combine(PakOutputDir, FString::Printf(TEXT("%s.mount"), *PakStem));
		if (!FFileHelper::SaveStringToFile(MountPoint, *MountSidecarPath))
		{
			UE_LOG(LogTemp, Warning, TEXT("  mount sidecar write failed: %s"), *MountSidecarPath);
		}

		TurboTwinPakExport::FTurboTwinAssetLineage Lineage;
		Lineage.AssetId = Candidate.AssetId;
		Lineage.bHasPayloadActors = Candidate.bHasPayloadActors;
		// Authorized pak-export lineage fix: UTurboTwinImportRecord::SourceRenditionId now
		// carries the rendition row's own id (populated at import time by WriteImportRecord,
		// TurboTwinAssetImportSubsystem.cpp), so it's read verbatim here rather than left
		// unset -- 0 (unresolved/legacy record) still means "omit" per FTurboTwinAssetLineage's
		// own doc comment.
		if (Candidate.SourceRenditionId != 0)
		{
			Lineage.SourceRenditionId = Candidate.SourceRenditionId;
		}
		Lineage.AssetName = Candidate.AssetName;
		Lineage.SourceModule = Candidate.SourceModule;
		Lineage.SourceHash = Candidate.SourceHash;
		// Map stays empty: the launcher reads that as a model pak and writes base_build into
		// the `mount` row, not the `level` row.
		Lineage.BaseBuild = BaseFingerprint;
		TurboTwinPakExport::WriteSidecars(PakOutputDir, PakStem, Candidate.BoundsCm, HierarchyStub, Lineage);
	}

	UE_LOG(LogTemp, Display, TEXT("TurboTwinPakExport: complete -- %d pak(s) created, %d error(s)."), TotalPaksCreated, TotalErrors);
	return TotalErrors > 0 ? 1 : 0;
}
