// Copyright 2026 Arvikasoft.

#include "TurboTwinPakLoader.h"
#include "Async/Async.h"
#include "ProjectSettings/TurboTwinSettings.h"

#include "Misc/CoreDelegates.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Misc/App.h"
#include "Misc/ScopeLock.h"
#include "Misc/SecureHash.h"
#include "HAL/FileManager.h"
#include "Modules/ModuleManager.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "ShaderCodeLibrary.h"
#include "IPlatformFilePak.h"
#include "HAL/PlatformFileManager.h"
#include "HAL/PlatformProcess.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Serialization/MemoryReader.h"
#include "UObject/PackageFileSummary.h"

DEFINE_LOG_CATEGORY_STATIC(LogTurboTwinPakLoader, Log, All);

TSet<FString> FTurboTwinPakLoader::MountedPakPaths;
TMap<FString, FString> FTurboTwinPakLoader::MountedPakAbsoluteMounts;
TMap<FString, FTurboTwinPakLoader::FRegisteredMount> FTurboTwinPakLoader::PakMountRegistrations;

bool FTurboTwinPakLoader::EnsurePakPlatformFileInitialized()
{
	// Already bound: a packaged build, an editor launched with -UsePaks, or a
	// source-engine editor that auto-mounted {Project}/Content/Paks at startup.
	if (FCoreDelegates::MountPak.IsBound())
	{
		return true;
	}

	// Installed (Rocket) engine editors do not chain FPakPlatformFile at engine
	// init, so MountPak is never bound. Create + initialize the pak platform file
	// and insert it at the top of the platform-file chain — FPakPlatformFile::Initialize
	// is what binds MountPak. An empty command line skips the engine's startup
	// auto-mount loop, so this only wires the delegates; callers drive the actual
	// mounts. Reads for non-pak paths pass through to the inner platform file,
	// exactly as in a packaged/-UsePaks editor. Attempted at most once per process:
	// MountSinglePak calls this on every mount, so a persistent failure must not
	// re-allocate + re-Initialize each time.
	static bool bInitAttempted = false;
	if (bInitAttempted)
	{
		return false;
	}
	bInitAttempted = true;

	if (FPlatformFileManager::Get().FindPlatformFile(FPakPlatformFile::GetTypeName()) != nullptr)
	{
		// Pak platform file already in the chain but MountPak unbound — an
		// unexpected state we can't safely repair by re-wrapping. Surface it.
		UE_LOG(LogTurboTwinPakLoader, Warning,
			TEXT("Pak platform file present but MountPak unbound; pak content may not load."));
		return false;
	}

	// Reuse the PakFile module's own FPakPlatformFile singleton; do NOT allocate
	// our own. FPakFileModule::StartupModule always creates that singleton but, in
	// an installed engine with no -UsePaks, never chains it (which is the whole
	// reason this function exists). GetPlatformFile(TypeName) returns that exact
	// module-owned instance. Allocating a SECOND FPakPlatformFile and chaining that
	// crashes on shutdown: FPakFileModule::ShutdownModule does
	// FindPlatformFile(GetName()) — which matches OUR instance in the chain by the
	// shared name "PakFile" — then RemovePlatformFile(its own singleton), whose
	// pointer is not in the chain. RemovePlatformFile walks off the end and asserts
	// (FoundElement == PlatformFileToRemove). Reusing the singleton keeps the
	// found-by-name and removed-by-pointer instances identical, so shutdown removes
	// cleanly. The module owns the lifetime (it deletes the singleton on shutdown,
	// after removing it from the chain), so we never delete it here.
	IPlatformFile* PakPlatformFile =
		FPlatformFileManager::Get().GetPlatformFile(FPakPlatformFile::GetTypeName());
	if (!PakPlatformFile)
	{
		UE_LOG(LogTurboTwinPakLoader, Error,
			TEXT("PakFile platform file module unavailable; pak content will not load."));
		return false;
	}
	if (!PakPlatformFile->Initialize(&FPlatformFileManager::Get().GetPlatformFile(), TEXT("")))
	{
		// Don't delete the platform file — it's owned by its module.
		UE_LOG(LogTurboTwinPakLoader, Error,
			TEXT("FPakPlatformFile::Initialize failed; pak content will not load."));
		return false;
	}
	FPlatformFileManager::Get().SetPlatformFile(*PakPlatformFile);

	UE_LOG(LogTurboTwinPakLoader, Display,
		TEXT("Initialized pak platform file (installed engine, no -UsePaks); MountPak now bound."));

	// Honest re-check: MountSinglePak calls FCoreDelegates::MountPak.Execute()
	// (which asserts on an unbound delegate) the moment this returns true, so
	// confirm the bind actually happened rather than assuming Initialize's contract.
	return FCoreDelegates::MountPak.IsBound();
}

int32 FTurboTwinPakLoader::MountAllPaks(TArray<FNewlyMountedPak>* OutNewlyMounted)
{
	const UTurboTwinSettings* Settings = GetDefault<UTurboTwinSettings>();
	if (!Settings)
	{
		UE_LOG(LogTurboTwinPakLoader, Warning, TEXT("UTurboTwinSettings unavailable — skipping pak mount."));
		return 0;
	}

	// The Bundled tree is what GetPakDirectory() returns today; a planned
	// migration to {ProjectDir}/TurboTwin/Paks/Bundled/ swaps this path
	// without touching MountAllInDirectory.
	return MountAllInDirectory(Settings->GetPakDirectory(), OutNewlyMounted);
}

int32 FTurboTwinPakLoader::MountAllInDirectory(const FString& Dir, TArray<FNewlyMountedPak>* OutNewlyMounted)
{
	// Cook commandlet treats MountPak failures as errors and aborts the cook.
	// External paks aren't part of the cook input anyway, so skip entirely.
	if (IsRunningCommandlet())
	{
		return 0;
	}

	if (Dir.IsEmpty())
	{
		UE_LOG(LogTurboTwinPakLoader, Warning, TEXT("MountAllInDirectory: empty directory — skipping."));
		return 0;
	}

	IFileManager::Get().MakeDirectory(*Dir, /*Tree=*/true);

	if (!FPaths::DirectoryExists(Dir))
	{
		UE_LOG(LogTurboTwinPakLoader, Log, TEXT("Pak directory does not exist: %s"), *Dir);
		return 0;
	}

	// Collect pak full paths from the drop-in dir AND its Levels/ subfolder.
	// Map paks live under Levels/<Map>.pak; content paks sit at the top level.
	// A plugin-rooted map pak (DatasmithToNanite's -SeparateMapPak) needs the
	// top-level content pak to register the plugin's UFS root first, so
	// top-level paks are gathered first and the map pak then mounts additively
	// under that root. A project-rooted level pak mounts additively under the
	// engine-owned /Game/ and does not depend on the order (packaged only: the
	// editor skips it, see the loop below).
	TArray<FString> PakFullPaths;
	{
		TArray<FString> TopNames;
		IFileManager::Get().FindFiles(TopNames, *(Dir / TEXT("*.pak")), /*Files=*/true, /*Directories=*/false);
		for (const FString& Name : TopNames)
		{
			PakFullPaths.Add(Dir / Name);
		}

		const FString LevelsDir = Dir / TEXT("Levels");
		if (FPaths::DirectoryExists(LevelsDir))
		{
			TArray<FString> LevelNames;
			IFileManager::Get().FindFiles(LevelNames, *(LevelsDir / TEXT("*.pak")), /*Files=*/true, /*Directories=*/false);
			for (const FString& Name : LevelNames)
			{
				PakFullPaths.Add(LevelsDir / Name);
			}
		}
	}

	// Per-pak sub-mount registration is for PACKAGED only in this all-paks
	// path. In editor we rely on the editor extract step + the broader
	// /USDToNaniteImports/ mount registered in TurboTwinEditor::StartupModule.
	// Per-pak registration would shadow the broader mount and route LoadObject
	// through the editor pak overlay, which the legacy extract-step fallback
	// was added to avoid. The on-demand runtime path (UTurboTwinPakRuntime)
	// uses bRegisterUFSRoot=true unconditionally and is the long-term shape;
	// this loop preserves behavior for the manual editor reload button.
	const bool bRegisterUFSRoot = !GIsEditor;

	int32 MountedCount = 0;

	for (const FString& FullPath : PakFullPaths)
	{
		// Skip cook-generated chunk paks — engine already mounts those.
		if (FPaths::GetCleanFilename(FullPath).StartsWith(TEXT("pakchunk"), ESearchCase::IgnoreCase))
		{
			continue;
		}

		const bool bWasMounted = MountedPakPaths.Contains(FullPath);

		FString AbsoluteMount;
		if (!MountSinglePak(FullPath, &AbsoluteMount, bRegisterUFSRoot))
		{
			continue;
		}

		// Editor: a level pak (project-root or chunk layout) would overlay /Game/
		// and /Engine/, and pak entries win over loose files, so its cooked map
		// would shadow the editable one on an authoring machine. Skip it
		// explicitly, same as ExtractPakForEditorAsync; the editor opens maps
		// from loose content.
		if (!bRegisterUFSRoot && !bWasMounted && DeriveUfsRoot(AbsoluteMount) == TEXT("/Game/"))
		{
			UE_LOG(LogTurboTwinPakLoader, Warning,
				TEXT("MountAllInDirectory: %s is a level pak (engine-owned roots); the editor does not mount it, open the map from loose content instead."),
				*FullPath);
			UnmountSinglePak(FullPath);
			continue;
		}

		// Only count + report newly-mounted paks. Idempotent re-mount of an
		// already-tracked pak returns true but doesn't bump MountedCount.
		if (!bWasMounted)
		{
			++MountedCount;
			if (OutNewlyMounted)
			{
				OutNewlyMounted->Add({ FullPath, MoveTemp(AbsoluteMount) });
			}
		}
	}

	UE_LOG(LogTurboTwinPakLoader, Log, TEXT("MountAllInDirectory(%s) complete — %d new pak(s) mounted."), *Dir, MountedCount);
	return MountedCount;
}

bool FTurboTwinPakLoader::MountSinglePak(const FString& PakPath, FString* OutAbsoluteMount, bool bRegisterUFSRoot, int32 InPakOrder)
{
	// Read the .mount sidecar written by UUSDToNaniteCommandlet (Bundled-paks
	// path). The sidecar contains the exact mount string baked into the pak
	// header — wrap it into the uniform JSON shape the JSON-based overload
	// expects so both Bundled and OnDemand paks converge on one code path.
	const FString SidecarPath = FPaths::ChangeExtension(PakPath, TEXT(".mount"));
	FString BakedMount;
	if (!FPaths::FileExists(SidecarPath) || !FFileHelper::LoadFileToString(BakedMount, *SidecarPath))
	{
		UE_LOG(LogTurboTwinPakLoader, Warning,
			TEXT("Pak missing .mount sidecar, skipping (re-cook required): %s"), *PakPath);
		return false;
	}

	BakedMount.TrimStartAndEndInline();

	// Build the JSON wrapper. TJsonWriter handles escaping (the mount string
	// can contain backslashes on Windows-style paths, which must be escaped
	// when embedded in JSON).
	FString MountInfoJson;
	{
		TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&MountInfoJson);
		Writer->WriteObjectStart();
		Writer->WriteValue(TEXT("mount_point"), BakedMount);
		Writer->WriteObjectEnd();
		Writer->Close();
	}

	return MountSinglePak(PakPath, MountInfoJson, OutAbsoluteMount, bRegisterUFSRoot, InPakOrder);
}

bool FTurboTwinPakLoader::MountSinglePak(const FString& PakPath, const FString& MountInfoJson, FString* OutAbsoluteMount, bool bRegisterUFSRoot, int32 InPakOrder)
{
	if (IsRunningCommandlet())
	{
		return false;
	}

	if (MountedPakPaths.Contains(PakPath))
	{
		// Already mounted by this loader — no-op success. Still hand back the
		// cached absolute mount point so an idempotent caller can rebuild state:
		// a fresh UGameInstanceSubsystem (PIE restart re-issuing RequestMount for
		// the same asset) has no live IPakFile to query, and without this its
		// AbsoluteMount stays empty -> MountedRootPaths gets an empty root -> the
		// cooked-mesh load fails with "UFS root unknown" and the download proxy
		// box sits at 100% with no mesh, even though the pak is mounted engine-wide.
		if (OutAbsoluteMount)
		{
			if (const FString* Cached = MountedPakAbsoluteMounts.Find(PakPath))
			{
				*OutAbsoluteMount = *Cached;
			}
		}
		return true;
	}

	// Bring the pak platform file up if the engine didn't (installed-engine editor
	// with no -UsePaks). Protects every mount caller regardless of startup ordering.
	if (!EnsurePakPlatformFileInitialized())
	{
		UE_LOG(LogTurboTwinPakLoader, Error, TEXT("MountPak delegate not bound and pak platform file init failed — pak system unavailable."));
		return false;
	}

	if (!FPaths::FileExists(PakPath))
	{
		UE_LOG(LogTurboTwinPakLoader, Warning, TEXT("Pak file not found: %s"), *PakPath);
		return false;
	}

	// Parse the mount JSON. Shape: { "mount_point": "<engine virtual path>" }.
	// Bundled paks pack the .mount sidecar text into this shape; OnDemand
	// paks get it from the asset module's AssetMetadata key="mount" row.
	TSharedPtr<FJsonObject> MountInfo;
	TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(MountInfoJson);
	if (!FJsonSerializer::Deserialize(Reader, MountInfo) || !MountInfo.IsValid())
	{
		UE_LOG(LogTurboTwinPakLoader, Warning,
			TEXT("MountSinglePak: failed to parse mount JSON for %s — payload was: %s"),
			*PakPath, *MountInfoJson);
		return false;
	}

	FString BakedMount;
	if (!MountInfo->TryGetStringField(TEXT("mount_point"), BakedMount) || BakedMount.IsEmpty())
	{
		UE_LOG(LogTurboTwinPakLoader, Warning,
			TEXT("MountSinglePak: mount JSON missing/empty mount_point field for %s"), *PakPath);
		return false;
	}

	// Registering the matching UFS root BEFORE FCoreDelegates::MountPak runs
	// is required: the pak file system snapshots "is this mount under a known
	// UFS root" at mount time and never re-evaluates, so post-mount
	// RegisterMountPoint leaves the pak inert (mounted cosmetically but
	// unreachable for reads).
	BakedMount.TrimStartAndEndInline();
	BakedMount.ReplaceInline(TEXT("\\"), TEXT("/"));
	if (!BakedMount.EndsWith(TEXT("/")))
	{
		BakedMount += TEXT("/");
	}

	// Chunk layout (a level pak, the shape of the engine's own pakchunk*.pak):
	// the mount point is the engine-relative root and every entry carries its
	// full <Project>/Content/..., Engine/Content/... or plugin Content path.
	// Every root such a pak touches is engine-owned and registered already, so
	// it is treated exactly like a project-root pak below.
	const bool bChunkLayout = BakedMount.Equals(TEXT("../../../"));

	// Derive the virtual subpath from the baked mount: take everything past
	// the last "/Content/" and prepend a single slash. The first segment
	// becomes the virtual root (e.g. /USDToNaniteImports/, /Game/, or any
	// plugin root); the rest is the per-pak sub-mount path. Namespace-
	// agnostic, so paks cooked under any virtual root work without per-
	// consumer config. An empty subpath is a project-root pak baked at
	// ../../../<Project>/Content/: its virtual root is /Game/.
	FString MountSubpath;
	if (!bChunkLayout)
	{
		const int32 ContentIdx = BakedMount.Find(TEXT("/Content/"), ESearchCase::IgnoreCase, ESearchDir::FromEnd);
		if (ContentIdx == INDEX_NONE)
		{
			UE_LOG(LogTurboTwinPakLoader, Warning,
				TEXT("Pak mount has no /Content/ segment; skipping: %s (mount=%s)"),
				*PakPath, *BakedMount);
			return false;
		}
		MountSubpath = BakedMount.RightChop(ContentIdx + 9 /* len("/Content/") */);
	}
	const bool bProjectRoot = bChunkLayout || MountSubpath.IsEmpty();
	const FString RootPath = bProjectRoot ? FString(TEXT("/Game/")) : FString(TEXT("/")) + MountSubpath;

	// Tracks whether THIS call registered the UFS root (so failure cleanup only
	// unregisters what it owns, and additive mounts don't tear down a shared root).
	bool bDidRegister = false;
	if (bProjectRoot)
	{
		// /Game/, /Engine/ and enabled plugin roots belong to the engine: always
		// additive, never registered or unregistered here, and nothing goes into
		// PakMountRegistrations (so neither failure cleanup nor UnmountSinglePak
		// can ever touch them). The pak overlays its files onto those roots at mount.
		UE_LOG(LogTurboTwinPakLoader, Log,
			TEXT("Additive mount under engine-owned roots (%s) for %s"),
			bChunkLayout ? TEXT("chunk layout ../../../") : TEXT("/Game/"), *PakPath);
	}
	else if (bRegisterUFSRoot)
	{
		if (FPackageName::MountPointExists(RootPath))
		{
			// Additive mount: if WE already registered this root to the SAME
			// baked mount (e.g. a plugin-rooted content pak registered /SnowdonDemo/
			// and now its Levels/<Map>.pak wants the same root), don't re-register, just
			// mount the pak. The pak filesystem overlays both under the one root,
			// so the map and its meshes share /SnowdonDemo/. If the root is held
			// by something else (a different content path, or an enabled plugin),
			// skip to avoid silently swapping pak mappings.
			bool bOursSameMount = false;
			for (const TPair<FString, FRegisteredMount>& Reg : PakMountRegistrations)
			{
				if (Reg.Value.RootPath == RootPath && Reg.Value.ContentPath == BakedMount)
				{
					bOursSameMount = true;
					break;
				}
			}
			if (!bOursSameMount)
			{
				UE_LOG(LogTurboTwinPakLoader, Warning,
					TEXT("UFS mount already exists for %s (foreign or different content path), skipping pak %s"),
					*RootPath, *PakPath);
				return false;
			}
			UE_LOG(LogTurboTwinPakLoader, Log,
				TEXT("Additive mount under existing root %s for %s"), *RootPath, *PakPath);
		}
		else
		{
			FPackageName::RegisterMountPoint(RootPath, BakedMount);
			PakMountRegistrations.Add(PakPath, FRegisteredMount{ RootPath, BakedMount });
			bDidRegister = true;
		}
	}

	// Caller-supplied priority: when two mounted paks carry the same file (a
	// stale bundled export next to the version-resolved OnDemand download of
	// the same asset), the higher order wins file resolution. Equal orders are
	// ARBITRARY in FPakPlatformFile — that ambiguity served a stale pak over
	// the freshly published one in a packaged build (vehicles rendered black).
	const int32 PakOrder = InPakOrder;
	IPakFile* MountedPak = FCoreDelegates::MountPak.Execute(PakPath, PakOrder);
	if (!MountedPak)
	{
		if (bDidRegister)
		{
			FPackageName::UnRegisterMountPoint(RootPath, BakedMount);
			PakMountRegistrations.Remove(PakPath);
		}
		UE_LOG(LogTurboTwinPakLoader, Error, TEXT("Failed to mount pak: %s"), *PakPath);
		return false;
	}

	MountedPakPaths.Add(PakPath);

	// Cache the absolute baked mount point keyed by pak path, unconditionally (not
	// just when the caller asked for it): a later idempotent MountSinglePak has no
	// live IPakFile to query and returns this via OutAbsoluteMount. See the
	// already-mounted fast path above.
	FString AbsoluteMount = FPaths::ConvertRelativePathToFull(MountedPak->PakGetMountPoint());
	AbsoluteMount.ReplaceInline(TEXT("\\"), TEXT("/"));
	while (AbsoluteMount.EndsWith(TEXT("/")))
	{
		AbsoluteMount.LeftChopInline(1);
	}
	MountedPakAbsoluteMounts.Add(PakPath, AbsoluteMount);

	if (OutAbsoluteMount)
	{
		*OutAbsoluteMount = AbsoluteMount;
	}

	UE_LOG(LogTurboTwinPakLoader, Log,
		TEXT("Mounted pak: %s%s"),
		*PakPath,
		(bRegisterUFSRoot || bProjectRoot) ? *FString::Printf(TEXT(" -> UFS %s"), *RootPath) : TEXT(" (editor: broader mount + extract handles UFS)"));
	return true;
}

void FTurboTwinPakLoader::UnmountSinglePak(const FString& PakPath)
{
	if (!MountedPakPaths.Contains(PakPath))
	{
		return;
	}
	if (FCoreDelegates::OnUnmountPak.IsBound() && FCoreDelegates::OnUnmountPak.Execute(PakPath))
	{
		MountedPakPaths.Remove(PakPath);
		MountedPakAbsoluteMounts.Remove(PakPath);

		// Drop any UFS mount we registered for this pak.
		if (FRegisteredMount* Reg = PakMountRegistrations.Find(PakPath))
		{
			FPackageName::UnRegisterMountPoint(Reg->RootPath, Reg->ContentPath);
			PakMountRegistrations.Remove(PakPath);
		}

		UE_LOG(LogTurboTwinPakLoader, Log, TEXT("Unmounted pak: %s"), *PakPath);
	}
	else
	{
		UE_LOG(LogTurboTwinPakLoader, Warning, TEXT("Failed to unmount pak: %s"), *PakPath);
	}
}

void FTurboTwinPakLoader::UnmountAllPaks()
{
	const TArray<FString> Snapshot = MountedPakPaths.Array();
	for (const FString& PakPath : Snapshot)
	{
		UnmountSinglePak(PakPath);
	}
}

void FTurboTwinPakLoader::RescanAssetRegistry()
{
	if (!FModuleManager::Get().IsModuleLoaded(TEXT("AssetRegistry")))
	{
		return;
	}
	FAssetRegistryModule& AssetRegistryModule =
		FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry"));

	// Scan two layers:
	//   1. The broader /USDToNaniteImports/ prefix - covers the editor's
	//      on-disk extract directory when the editor module's broader mount is
	//      registered. Skipped in packaged (no broader mount): asking the AR
	//      to scan an unmounted path emits a warning AND a multi-second stack
	//      walk, so we gate this on the mount actually existing.
	//   2. Each per-pak sub-mount root - covers the pak overlay for builds
	//      where the file system serves pak content directly (packaged, and
	//      in theory editor too although the editor pak overlay is unreliable
	//      for reads, hence the extract-step fallback).
	TArray<FString> ScanPaths;
	ScanPaths.Reserve(PakMountRegistrations.Num() + 1);
	if (FPackageName::MountPointExists(TEXT("/USDToNaniteImports/")))
	{
		ScanPaths.Add(TEXT("/USDToNaniteImports/Models"));
	}
	for (const TPair<FString, FRegisteredMount>& Entry : PakMountRegistrations)
	{
		FString Root = Entry.Value.RootPath;
		while (Root.EndsWith(TEXT("/")))
		{
			Root.LeftChopInline(1);
		}
		ScanPaths.Add(Root);
	}
	if (ScanPaths.Num() > 0)
	{
		// bForceRescanExistingAssets=false, deliberately: force
		// re-reads EVERY file on EVERY mount. Old unversioned paks (pre-5.8
		// exports) have asset-registry data blocks the 5.8 scanner misparses
		// under assumed-latest versioning — each forced re-read allocates a
		// garbage-length wide-string buffer (~3.8 GB) before the read is
		// refused; a PIE session with dozens of mounts committed ~80 GB and
		// OOM-crashed the editor. Timestamp-based scanning still picks up new
		// and re-extracted files (UnrealPak -Extract writes fresh mtimes), so
		// nothing legitimate is missed.
		AssetRegistryModule.Get().ScanPathsSynchronous(ScanPaths, /*bForceRescanExistingAssets=*/false);
	}
}

void FTurboTwinPakLoader::LoadShaderLibraries()
{
	const FString ContentDir = FPaths::ProjectContentDir();
	TArray<FString> ShaderFiles;
	IFileManager::Get().FindFiles(ShaderFiles, *(ContentDir / TEXT("ShaderArchive-*.ushaderbytecode")), true, false);

	const FString ProjectName = FApp::GetProjectName();
	TSet<FString> LoadedLibraries;
	for (const FString& ShaderFile : ShaderFiles)
	{
		FString LibName = ShaderFile;
		if (!LibName.RemoveFromStart(TEXT("ShaderArchive-")))
		{
			continue;
		}
		const int32 FormatIdx = LibName.Find(TEXT("-PCD"), ESearchCase::IgnoreCase);
		if (FormatIdx != INDEX_NONE)
		{
			LibName.LeftInline(FormatIdx);
		}

		// Engine auto-loads Global + the running project's chunks (<Project>, <Project>_Chunk0, …).
		if (LibName.Equals(TEXT("Global"), ESearchCase::IgnoreCase) ||
			LibName.StartsWith(ProjectName, ESearchCase::IgnoreCase) ||
			LoadedLibraries.Contains(LibName))
		{
			continue;
		}

		if (FShaderCodeLibrary::OpenLibrary(LibName, ContentDir))
		{
			LoadedLibraries.Add(LibName);
			UE_LOG(LogTurboTwinPakLoader, Log, TEXT("Opened shader library: %s"), *LibName);
		}
	}
}

const TSet<FString>& FTurboTwinPakLoader::GetMountedPakPaths()
{
	return MountedPakPaths;
}

FString FTurboTwinPakLoader::DeriveUfsRoot(const FString& MountPoint)
{
	FString M = MountPoint;
	M.ReplaceInline(TEXT("\\"), TEXT("/"));
	// Callers pass the cached absolute mount, which has its trailing slash
	// stripped; restore it so a project-root mount (".../<Project>/Content")
	// still matches "/Content/", the same way MountSinglePak derives it.
	if (!M.EndsWith(TEXT("/")))
	{
		M += TEXT("/");
	}
	const int32 ContentIdx = M.Find(TEXT("/Content/"), ESearchCase::IgnoreCase, ESearchDir::FromEnd);
	if (ContentIdx == INDEX_NONE)
	{
		// A chunk-layout level pak mounts at the engine-relative root "../../../"
		// (no /Content/ segment at all). Its roots are engine-owned, so it is
		// reported as /Game/ like a project-root pak: additive in packaged
		// builds, skipped by the editor paths.
		FString RootDir = FPaths::ConvertRelativePathToFull(FPaths::RootDir());
		RootDir.ReplaceInline(TEXT("\\"), TEXT("/"));
		if (!RootDir.EndsWith(TEXT("/")))
		{
			RootDir += TEXT("/");
		}
		return M.Equals(RootDir, ESearchCase::IgnoreCase) ? FString(TEXT("/Game/")) : FString();
	}
	FString Subpath = M.RightChop(ContentIdx + 9 /* len("/Content/") */);
	while (Subpath.StartsWith(TEXT("/"))) { Subpath.RightChopInline(1); }
	if (Subpath.IsEmpty())
	{
		// Project-root pak (level pak): the engine-owned /Game/ root.
		return FString(TEXT("/Game/"));
	}
	FString Root = FString(TEXT("/")) + Subpath;
	if (!Root.EndsWith(TEXT("/")))
	{
		Root += TEXT("/");
	}
	return Root;
}

namespace
{
	FCriticalSection GBaseFingerprintLock;
	FString GBaseFingerprint;
	bool GBaseFingerprintResolved = false;
}

FString FTurboTwinPakLoader::ComputePakSetFingerprint(TArray<FString> PakPaths)
{
	// File-name order, not path order: the export hashes the staged build and the
	// app hashes its install, and only the names are the same on both sides.
	PakPaths.Sort([](const FString& A, const FString& B)
	{
		return FPaths::GetCleanFilename(A) < FPaths::GetCleanFilename(B);
	});

	FSHA1 Sha;
	TArray<uint8> Buffer;
	Buffer.SetNumUninitialized(4 * 1024 * 1024);
	for (const FString& Path : PakPaths)
	{
		TUniquePtr<FArchive> Reader(IFileManager::Get().CreateFileReader(*Path));
		if (!Reader)
		{
			UE_LOG(LogTurboTwinPakLoader, Warning, TEXT("ComputePakSetFingerprint: cannot read %s"), *Path);
			return FString();
		}
		int64 Remaining = Reader->TotalSize();
		while (Remaining > 0)
		{
			const int64 Chunk = FMath::Min<int64>(Remaining, Buffer.Num());
			Reader->Serialize(Buffer.GetData(), Chunk);
			Sha.Update(Buffer.GetData(), Chunk);
			Remaining -= Chunk;
		}
	}
	Sha.Final();
	FSHAHash Digest;
	Sha.GetHash(Digest.Hash);
	return Digest.ToString().ToLower();
}

FString FTurboTwinPakLoader::GetBaseFingerprint()
{
	FScopeLock Lock(&GBaseFingerprintLock);
	if (GBaseFingerprintResolved)
	{
		return GBaseFingerprint;
	}
	// Resolved once per session, failure included: an empty result means
	// "unknown" and the caller skips the comparison rather than retrying.
	GBaseFingerprintResolved = true;

	IFileManager& FM = IFileManager::Get();
	const FString PaksDir = FPaths::ProjectContentDir() / TEXT("Paks");
	TArray<FString> Names;
	FM.FindFiles(Names, *(PaksDir / TEXT("pakchunk*.pak")), /*Files=*/true, /*Directories=*/false);
	if (Names.Num() == 0)
	{
		return GBaseFingerprint;
	}
	Names.Sort();

	// Cache key: every chunk's name, size and modification time. A reinstall or
	// an app update changes at least one of them and forces a rehash.
	TArray<FString> Paths;
	FString Key;
	for (const FString& Name : Names)
	{
		const FString Path = PaksDir / Name;
		const FFileStatData Stat = FM.GetStatData(*Path);
		Paths.Add(Path);
		Key += FString::Printf(TEXT("%s|%lld|%lld\n"), *Name, Stat.FileSize, Stat.ModificationTime.GetTicks());
	}

	const FString CachePath = FPaths::ProjectSavedDir() / TEXT("TurboTwin") / TEXT("BasePakFingerprint.txt");
	FString Cached;
	if (FFileHelper::LoadFileToString(Cached, *CachePath))
	{
		FString CachedFingerprint, CachedKey;
		if (Cached.Replace(TEXT("\r"), TEXT("")).Split(TEXT("\n"), &CachedFingerprint, &CachedKey) && CachedKey == Key)
		{
			GBaseFingerprint = CachedFingerprint.TrimStartAndEnd();
			return GBaseFingerprint;
		}
	}

	const double Start = FPlatformTime::Seconds();
	GBaseFingerprint = ComputePakSetFingerprint(Paths);
	UE_LOG(LogTurboTwinPakLoader, Log, TEXT("Base fingerprint %s over %d pak chunk(s) in %.1fs"),
		*GBaseFingerprint, Paths.Num(), FPlatformTime::Seconds() - Start);
	if (!GBaseFingerprint.IsEmpty())
	{
		FFileHelper::SaveStringToFile(GBaseFingerprint + TEXT("\n") + Key, *CachePath);
	}
	return GBaseFingerprint;
}

void FTurboTwinPakLoader::StartBaseFingerprintAsync()
{
	{
		FScopeLock Lock(&GBaseFingerprintLock);
		if (GBaseFingerprintResolved)
		{
			return;
		}
	}
	Async(EAsyncExecution::ThreadPool, []() { GetBaseFingerprint(); });
}

#if WITH_EDITOR
FString FTurboTwinPakLoader::DeriveScanRootKey(const FString& UfsRoot)
{
	// "/USDToNaniteImports/Models/foo/foo/" -> "/USDToNaniteImports/"
	// "/Game/TurboTwinImports/foo/"         -> "/Game/TurboTwinImports/foo/"
	// "/Game/" alone has no safe key (never re-register the Content root).
	//
	// /Game/-rooted keys are PER-ASSET (the full UfsRoot), never a shared
	// prefix: registering "/Game/TurboTwinImports/" wholesale pointed the
	// WHOLE import folder at the extract mirror, shadowing every asset's
	// loose ImportRecord/meshes on the authoring machine (Assets tab froze
	// loading a shadowed record). Longest-prefix matching makes
	// many per-asset mounts cheap and correct.
	TArray<FString> Segs;
	UfsRoot.ParseIntoArray(Segs, TEXT("/"), /*CullEmpty=*/true);
	if (Segs.Num() == 0)
	{
		return FString();
	}
	const bool bGameRooted = Segs[0].Equals(TEXT("Game"), ESearchCase::IgnoreCase);
	if (bGameRooted && Segs.Num() < 2)
	{
		return FString();
	}
	return bGameRooted
		? FString::Printf(TEXT("/%s/"), *FString::Join(Segs, TEXT("/")))
		: FString::Printf(TEXT("/%s/"), *Segs[0]);
}

#if WITH_EDITOR
bool FTurboTwinPakLoader::LooseContentShadowsMount(const FString& RootMountKey)
{
	// Authoring machine: the pak's /Game/ packages already exist as LOOSE
	// editable content — they ARE the export's source, so they serve every
	// package name the pak provides. Registering the extract mount on top
	// would shadow them with cooked copies (uneditable ImportRecords, cooked
	// skeletal meshes the editor cannot even load). On machines without the
	// loose folder (downloaded paks) the mount is what makes the content
	// loadable, so it stays.
	// Only a loose folder that holds the CookedManifest counts: a partial or
	// pre-manifest import (ImportRecord + meshes, no manifest) serves nothing
	// the twin loads, and skipping the mount for it leaves the twin on its
	// proxy forever ("not in the AssetRegistry" from BeginLoadManifest).
	if (!RootMountKey.StartsWith(TEXT("/Game/")))
	{
		return false;
	}
	const FString LooseDir = FPaths::ProjectContentDir() / RootMountKey.RightChop(6);
	return FPaths::FileExists(LooseDir / TEXT("CookedManifest") + FPackageName::GetAssetPackageExtension());
}
#endif
#endif // WITH_EDITOR — the probe below is needed in PACKAGED builds too

bool FTurboTwinPakLoader::IsReadablePackageFile(const FString& FilePath, FString& OutReason)
{
	// A malformed extracted package must never reach the AssetRegistry scan:
	// FPackageReader parses the summary off the raw FILE archive, and a garbage
	// count/offset in a truncated or engine-version-mismatched file makes it
	// grind through millions of failed EOF reads, each error-logged through
	// OutputDebugString — a multi-minute-to-hours editor hard-freeze (as seen
	// in practice). Parsing the summary from a bounded MEMORY copy makes every
	// overrun a cheap silent error instead.
	TUniquePtr<FArchive> Reader(IFileManager::Get().CreateFileReader(*FilePath));
	if (!Reader)
	{
		OutReason = TEXT("file unreadable");
		return false;
	}
	const int64 FileSize = Reader->TotalSize();
	// The summary always sits at the head of the file; 256 KiB covers any real
	// one while keeping the probe cheap.
	const int64 ProbeSize = FMath::Min<int64>(FileSize, 256 * 1024);
	TArray<uint8> HeadBytes;
	HeadBytes.SetNumUninitialized(static_cast<int32>(ProbeSize));
	Reader->Serialize(HeadBytes.GetData(), ProbeSize);
	if (Reader->IsError())
	{
		OutReason = TEXT("read error");
		return false;
	}

	// Manual pre-parse of the fixed-layout header prefix BEFORE handing the
	// bytes to FPackageFileSummary::Serialize. The engine parse of an
	// unversioned summary assumes the CURRENT field layout; on a file cooked
	// by another engine version a garbage string length gets read and the
	// TArray resize ALLOCATES (multi-GB) before the bounded read can fail —
	// this probe itself was the OOM allocator (stack:
	// IsReadablePackageFile → operator<< → ResizeAllocation → OnOutOfMemory).
	// Layout: [0] Tag u32, [4] LegacyFileVersion i32, [8] LegacyUE3Version,
	// [12] FileVersionUE4, [16] FileVersionUE5 (only when legacy <= -8),
	// then FileVersionLicensee.
	if (ProbeSize < 24)
	{
		OutReason = TEXT("too small for a package summary");
		return false;
	}
	const uint8* Head = HeadBytes.GetData();
	const uint32 Tag = *reinterpret_cast<const uint32*>(Head);
	const int32 LegacyFileVersion = *reinterpret_cast<const int32*>(Head + 4);
	if (Tag != PACKAGE_FILE_TAG)
	{
		OutReason = TEXT("bad package tag");
		return false;
	}
	if (LegacyFileVersion > -7 || LegacyFileVersion < -9)
	{
		OutReason = FString::Printf(TEXT("unsupported summary version %d"), LegacyFileVersion);
		return false;
	}
	const int32 FileVersionUE4 = *reinterpret_cast<const int32*>(Head + 12);
	const int32 FileVersionUE5 = (LegacyFileVersion <= -8)
		? *reinterpret_cast<const int32*>(Head + 16)
		: 0;
	const int32 FileVersionLicensee = *reinterpret_cast<const int32*>(
		Head + ((LegacyFileVersion <= -8) ? 20 : 16));

	// Unversioned cooked packages parse under ASSUMED-latest engine versions,
	// so an engine-version mismatch is undetectable by design and misparses.
	// TurboTwin pak exports cook VERSIONED (no -Unversioned); pre-5.8
	// unversioned paks need re-export. Rejected HERE, before the engine
	// parse, so the probe never allocates from garbage lengths.
	if (FileVersionUE4 == 0 && FileVersionUE5 == 0 && FileVersionLicensee == 0)
	{
		OutReason = TEXT("unversioned cooked package — engine-version mismatch is undetectable and misparses; re-export the asset (versioned) on the current engine");
		return false;
	}

	FMemoryReader Mem(HeadBytes);
	FPackageFileSummary Summary;
	Mem << Summary;
	if (Mem.IsError() || Mem.IsCriticalError() || Summary.Tag != PACKAGE_FILE_TAG)
	{
		OutReason = TEXT("corrupt or truncated package summary");
		return false;
	}
	if (Summary.TotalHeaderSize > FileSize)
	{
		OutReason = FString::Printf(TEXT("summary header %d bytes > file %lld bytes (truncated)"),
			Summary.TotalHeaderSize, FileSize);
		return false;
	}

	// UNVERSIONED cooked packages carry no version info, so a package cooked by
	// a different engine version parses without error into a MISALIGNED summary:
	// tag and sizes land right but section offsets/counts become garbage. A
	// genuinely-parsed summary has every section offset inside the header;
	// out-of-range values are the misparse fingerprint.
	const auto SectionOk = [&](int32 Offset, int32 Count) -> bool
	{
		if (Count == 0)
		{
			return true; // absent section: offset is unused
		}
		return Count > 0 && Offset > 0 && Offset < Summary.TotalHeaderSize;
	};
	if (!SectionOk(Summary.NameOffset, Summary.NameCount) ||
		!SectionOk(Summary.ImportOffset, Summary.ImportCount) ||
		!SectionOk(Summary.ExportOffset, Summary.ExportCount) ||
		(Summary.AssetRegistryDataOffset != 0 &&
			(Summary.AssetRegistryDataOffset < 0 || Summary.AssetRegistryDataOffset >= Summary.TotalHeaderSize)))
	{
		OutReason = TEXT("summary sections outside header (unversioned package cooked by a different engine version)");
		return false;
	}
	return true;
}

#if WITH_EDITOR
int32 FTurboTwinPakLoader::QuarantineUnreadablePackages(const TArray<FString>& DestDirs)
{
	// Deletion is the quarantine: an absent package fails downstream consumers
	// gracefully (CookedMeshCache registry preflight, per-twin load-failed
	// path), while a present-but-unreadable one freezes the scanner.
	int32 Removed = 0;
	for (const FString& Dir : DestDirs)
	{
		TArray<FString> PackageFiles;
		IFileManager::Get().FindFilesRecursive(PackageFiles, *Dir, TEXT("*.uasset"), /*Files=*/true, /*Dirs=*/false);
		IFileManager::Get().FindFilesRecursive(PackageFiles, *Dir, TEXT("*.umap"), /*Files=*/true, /*Dirs=*/false, /*bClearFileNames=*/false);
		for (const FString& File : PackageFiles)
		{
			FString Reason;
			if (!IsReadablePackageFile(File, Reason))
			{
				UE_LOG(LogTurboTwinPakLoader, Warning,
					TEXT("Quarantining unreadable extracted package (%s): %s"), *Reason, *File);
				IFileManager::Get().Delete(*File, /*RequireExists=*/false, /*EvenReadOnly=*/true);
				++Removed;
			}
		}
	}
	return Removed;
}

bool FTurboTwinPakLoader::ExtractPakAirlocked(const FString& PakPath, const FString& DestDir)
{
	IFileManager& FM = IFileManager::Get();

	// Staging lives under its own Intermediate subtree that is NEVER
	// registered as a content root, so nothing the AssetRegistry watches can
	// see the files until the post-quarantine move below.
	const FString StagingDir = FPaths::ConvertRelativePathToFull(
		FPaths::ProjectIntermediateDir() / TEXT("TurboTwinPakExtractStaging") / FPaths::GetBaseFilename(PakPath));
	FM.DeleteDirectory(*StagingDir, /*RequireExists=*/false, /*Tree=*/true);
	FM.MakeDirectory(*StagingDir, /*Tree=*/true);

	const FString UnrealPak = FPaths::Combine(FPaths::EngineDir(), TEXT("Binaries/Win64/UnrealPak.exe"));
	const FString Args = FString::Printf(TEXT("\"%s\" -Extract \"%s\""), *PakPath, *StagingDir);
	int32 ExtractExit = -1;
	FPlatformProcess::ExecProcess(*UnrealPak, *Args, &ExtractExit, nullptr, nullptr);
	if (ExtractExit != 0)
	{
		UE_LOG(LogTurboTwinPakLoader, Warning,
			TEXT("ExtractPakAirlocked: UnrealPak -Extract failed (exit %d) for %s"), ExtractExit, *PakPath);
		FM.DeleteDirectory(*StagingDir, /*RequireExists=*/false, /*Tree=*/true);
		return false;
	}

	QuarantineUnreadablePackages({ StagingDir });

	// Replace DestDir with the vetted staged tree. Same volume, so per-file
	// Move is a cheap rename; per-file (not whole-dir rename) so a locked
	// leftover in DestDir can't fail the entire pak.
	FM.DeleteDirectory(*DestDir, /*RequireExists=*/false, /*Tree=*/true);
	TArray<FString> StagedFiles;
	FM.FindFilesRecursive(StagedFiles, *StagingDir, TEXT("*"), /*Files=*/true, /*Dirs=*/false);
	bool bAllMoved = true;
	for (const FString& Src : StagedFiles)
	{
		FString Rel = Src;
		FPaths::MakePathRelativeTo(Rel, *(StagingDir + TEXT("/")));
		const FString Dst = DestDir / Rel;
		FM.MakeDirectory(*FPaths::GetPath(Dst), /*Tree=*/true);
		if (!FM.Move(*Dst, *Src, /*bReplace=*/true, /*bEvenIfReadOnly=*/true))
		{
			UE_LOG(LogTurboTwinPakLoader, Warning,
				TEXT("ExtractPakAirlocked: failed to move %s -> %s"), *Src, *Dst);
			bAllMoved = false;
		}
	}
	FM.DeleteDirectory(*StagingDir, /*RequireExists=*/false, /*Tree=*/true);
	return bAllMoved;
}

void FTurboTwinPakLoader::ExtractPakForEditorAsync(const FString& PakPath, const FString& AbsoluteMountPoint, TFunction<void(bool)> OnComplete)
{
	const FString UfsRoot = DeriveUfsRoot(AbsoluteMountPoint);
	if (UfsRoot.IsEmpty())
	{
		UE_LOG(LogTurboTwinPakLoader, Warning,
			TEXT("ExtractPakForEditorAsync: mount '%s' has no /Content/ segment; cannot extract %s"),
			*AbsoluteMountPoint, *PakPath);
		OnComplete(false);
		return;
	}

	// Project-root (level) pak: skip on purpose. Mirroring it under
	// Intermediate and registering a mount over /Game/ would shadow the
	// project's own loose content. Unmount it too, so the pak overlay does not
	// shadow those loose files either; the caller records nothing on failure.
	if (UfsRoot == TEXT("/Game/"))
	{
		UE_LOG(LogTurboTwinPakLoader, Warning,
			TEXT("ExtractPakForEditorAsync: %s is a project-root pak (/Game/); the editor does not extract or mount it, open the map from loose content instead."),
			*PakPath);
		UnmountSinglePak(PakPath);
		OnComplete(false);
		return;
	}

	// UfsRoot = "/USDToNaniteImports/Models/foo/foo/" or "/Game/TurboTwinImports/foo/".
	// GameRelSubdir drops the leading slash and mirrors the full root under
	// Intermediate; the registered mount key is DeriveScanRootKey's shared prefix.
	FString GameRelSubdir = UfsRoot.RightChop(1);
	while (GameRelSubdir.EndsWith(TEXT("/"))) { GameRelSubdir.LeftChopInline(1); }

	const FString RootMountKey = DeriveScanRootKey(UfsRoot);
	if (RootMountKey.IsEmpty())
	{
		UE_LOG(LogTurboTwinPakLoader, Warning,
			TEXT("ExtractPakForEditorAsync: no safe scan root for mount '%s'; cannot extract %s"),
			*AbsoluteMountPoint, *PakPath);
		OnComplete(false);
		return;
	}

	// Authoring machine: loose editable content already serves these package
	// names — skip mount + extract entirely (see LooseContentShadowsMount).
	if (LooseContentShadowsMount(RootMountKey))
	{
		UE_LOG(LogTurboTwinPakLoader, Log,
			TEXT("ExtractPakForEditorAsync: loose content exists for %s — skipping extract mount (loose assets serve these packages)."),
			*RootMountKey);
		OnComplete(true);
		return;
	}

	const FString ExtractBaseDir = FPaths::ConvertRelativePathToFull(FPaths::ProjectIntermediateDir());

	// Register the key -> <Intermediate>/<key-path> if nothing owns it yet.
	// TurboTwinEditor::StartupModule already registers /USDToNaniteImports/ at the
	// same location, so this is normally a no-op; the guard keeps us from clobbering
	// it (or any other consumer's root). For /Game/-rooted paks (5.8 cook output)
	// the key is the NESTED "/Game/<Sub>/", never "/Game/" itself: nested mounts
	// win by longest match, so the project's Content root stays untouched while
	// /Game/<Sub>/ packages resolve to the Intermediate extract. Registration stays
	// synchronous on the game thread — cheap, and FPackageName is not safe to
	// mutate off-thread (same pattern as FTurboTwinEditorPakLoader::MountAllPaks).
	if (!FPackageName::MountPointExists(RootMountKey))
	{
		FString DestRoot = FPaths::ConvertRelativePathToFull(ExtractBaseDir / RootMountKey.Mid(1));
		if (!DestRoot.EndsWith(TEXT("/"))) { DestRoot += TEXT("/"); }
		FPackageName::RegisterMountPoint(RootMountKey, DestRoot);
		UE_LOG(LogTurboTwinPakLoader, Display,
			TEXT("ExtractPakForEditorAsync: registered UFS mount %s -> %s"), *RootMountKey, *DestRoot);
	}

	const FString DestDir = FPaths::ConvertRelativePathToFull(ExtractBaseDir / GameRelSubdir);

	// Per-pak marker file: skip the extract when the on-disk copy is at least as new as
	// the pak. Marker lives in Intermediate alongside the bundled flow's markers.
	const FString PakName = FPaths::GetCleanFilename(PakPath);
	const FString StampDir = FPaths::ProjectIntermediateDir() / TEXT("TurboTwinPakStamps");
	const FString StampFile = StampDir / (PakName + TEXT(".stamp"));
	const FDateTime PakTime = IFileManager::Get().GetTimeStamp(*PakPath);
	const FDateTime StampTime = IFileManager::Get().GetTimeStamp(*StampFile);
	const bool bNeedExtract = (StampTime == FDateTime::MinValue()) || (StampTime < PakTime);

	// UnrealPak -Extract on a pool thread; scan + completion back on the game
	// thread. On a warm start (marker up to date) the async hop is kept anyway so
	// OnComplete ordering is identical on both paths. ThreadPool, never
	// EAsyncExecution::Thread: per-call OS-thread spawn deadlocks the caller in
	// FRunnableThreadWin::CreateInternal's infinite init wait if the new thread
	// dies before signaling (the same class of freeze was seen in the SDK).
	Async(EAsyncExecution::ThreadPool,
		[PakPath, PakName, DestDir, StampDir, StampFile, UfsRoot, bNeedExtract, OnComplete = MoveTemp(OnComplete)]() mutable
	{
		bool bOk = true;
		if (bNeedExtract)
		{
			// Airlocked: extract to staging, quarantine there, then move into
			// DestDir — the AssetRegistry's background gatherer watches DestDir
			// (registered mount) and must never see an unvetted file.
			if (ExtractPakAirlocked(PakPath, DestDir))
			{
				IFileManager::Get().MakeDirectory(*StampDir, /*Tree=*/true);
				FFileHelper::SaveStringToFile(FString(), *StampFile);
				UE_LOG(LogTurboTwinPakLoader, Log,
					TEXT("ExtractPakForEditorAsync: extracted %s -> %s"), *PakName, *DestDir);
			}
			else
			{
				bOk = false;
			}
		}
		else
		{
			// Up-to-date dir left by an earlier session: sweep it in place
			// (files from before the airlock existed can be unreadable).
			QuarantineUnreadablePackages({ DestDir });
		}

		AsyncTask(ENamedThreads::GameThread, [UfsRoot, bOk, bNeedExtract, OnComplete = MoveTemp(OnComplete)]()
		{
			// Scan the extracted root into the AssetRegistry so LoadPackage /
			// streaming can resolve the cooked packages now on disk.
			if (bOk && FModuleManager::Get().IsModuleLoaded(TEXT("AssetRegistry")))
			{
				FAssetRegistryModule& ARM =
					FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry"));
				FString ScanRoot = UfsRoot;
				while (ScanRoot.EndsWith(TEXT("/"))) { ScanRoot.LeftChopInline(1); }
				// Force only right after a fresh extract. The mount was registered
				// BEFORE the extract, so the background gatherer may already have
				// completed a scan of the still-empty dir; a non-forced scan then
				// early-exits (ScanDir IsComplete) and the extracted CookedManifest
				// never reaches the registry (BeginLoadManifest "not in the
				// AssetRegistry", twin stuck on its proxy). One forced pass over
				// files we just extracted and vetted costs the same as a first
				// scan. Never force on the up-to-date path: forced re-reads of
				// unchanged old unversioned packages garbage-alloc multi-GB per
				// file (see RescanAssetRegistry).
				ARM.Get().ScanPathsSynchronous({ ScanRoot }, /*bForceRescanExistingAssets=*/bNeedExtract);
			}
			OnComplete(bOk);
		});
	});
}
#endif
