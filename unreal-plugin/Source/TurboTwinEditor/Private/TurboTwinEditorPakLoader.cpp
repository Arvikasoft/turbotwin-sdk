// Copyright 2026 Arvikasoft.

#include "TurboTwinEditorPakLoader.h"
#include "ProjectSettings/TurboTwinSettings.h"
#include "TurboTwinPakLoader.h"
#include "Misc/CoreDelegates.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/PackageName.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "Async/Async.h"
#include "Framework/Notifications/NotificationManager.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "IDirectoryWatcher.h"
#include "DirectoryWatcherModule.h"
#include "Containers/Ticker.h"

#define LOCTEXT_NAMESPACE "TurboTwinEditorPakLoader"

namespace
{
	// Re-entry guard so overlapping MountAllPaks calls don't clobber each other.
	static TAtomic<bool> GPakLoadInProgress{ false };

	// --- Directory watcher state ---
	static FDelegateHandle GWatcherHandle;
	static FString GWatchedDirectory;

	// Debounce: drag-drop of a single pak often fires Added + Modified + Modified
	// in rapid succession. Coalesce into a single MountAllPaks call.
	static FTSTicker::FDelegateHandle GDebounceHandle;
	static double GLastChangeTime = 0.0;
	static TSet<FString> GPendingRemovals;

	void UpdateNotification(const TWeakPtr<SNotificationItem>& WeakNotif, FText Text)
	{
		AsyncTask(ENamedThreads::GameThread, [WeakNotif, Text]()
		{
			if (TSharedPtr<SNotificationItem> N = WeakNotif.Pin())
			{
				N->SetText(Text);
			}
		});
	}

	// Package validation + quarantine live in FTurboTwinPakLoader so the
	// on-demand extract path (ExtractPakForEditorAsync) shares them.
}

int32 FTurboTwinEditorPakLoader::MountAllPaks()
{
	// Re-entry guard — ignore clicks while a previous load is still running.
	bool bExpected = false;
	if (!GPakLoadInProgress.CompareExchange(bExpected, true))
	{
		UE_LOG(LogTemp, Log, TEXT("[TurboTwinEditorPakLoader] Load already in progress — ignoring"));
		return 0;
	}

	// Mount step (shared with packaged runtime).
	TArray<FTurboTwinPakLoader::FNewlyMountedPak> NewlyMounted;
	const int32 MountedCount = FTurboTwinPakLoader::MountAllPaks(&NewlyMounted);

	if (NewlyMounted.Num() == 0)
	{
		// Nothing newly mounted — still run AR rescan + shader libs in case
		// previous extracts produced new on-disk content the AR hasn't seen.
		FTurboTwinPakLoader::RescanAssetRegistry();
		FTurboTwinPakLoader::LoadShaderLibraries();
		GPakLoadInProgress = false;
		return MountedCount;
	}

	// --- Notification: bottom-right, non-blocking ---
	FNotificationInfo Info(FText::Format(
		LOCTEXT("PakLoadStart", "Loading {0} TurboTwin pak(s)..."), FText::AsNumber(NewlyMounted.Num())));
	Info.bFireAndForget = false;
	Info.bUseThrobber = true;
	Info.FadeOutDuration = 0.5f;
	TSharedPtr<SNotificationItem> Notification = FSlateNotificationManager::Get().AddNotification(Info);
	if (Notification.IsValid())
	{
		Notification->SetCompletionState(SNotificationItem::CS_Pending);
	}
	TWeakPtr<SNotificationItem> WeakNotif = Notification;

	const int32 TotalJobs = NewlyMounted.Num();

	// Paks bake an absolute mount under a synthetic prefix
	// (e.g. .../TurboTwinPaks/Content/USDToNaniteImports/Models/<asset>/<asset>/).
	// Pak entries are leaf-relative (CookedManifest.uasset, Materials/, StaticMeshes/),
	// so the mount-point's tail under /Content/ tells us which sub-tree to
	// rebase the extraction under. Extracts go under <Project>/Intermediate/
	// instead of <Project>/Content/: the latter is scanned by the AssetRegistry
	// during engine init, BEFORE TurboTwinEditor::StartupModule can flip
	// GAllowUnversionedContentInEditor=1, which poisoned the AR cache and broke
	// texture loads in editor sessions. Intermediate isn't in AR's default scan
	// paths, so the deferred ScanPathsSynchronous(/USDToNaniteImports) call runs
	// against a clean slate with the flags already set.
	const FString ExtractBaseDir = FPaths::ConvertRelativePathToFull(FPaths::ProjectIntermediateDir());

	// Register a UFS mount point for every drop-in root NOW — synchronously, on
	// the game thread, BEFORE the background extract kicks off. Registration is
	// cheap and does NOT depend on the extract finishing; it just points
	// /<Root>/ at the on-disk extract dir (e.g. /SnowdonDemo/ ->
	// Intermediate/SnowdonDemo/). Doing it here rather than in the post-extract
	// finalization closes a race: session-ready / startup-map travel can fire
	// during the multi-second UnrealPak extract, and if the mount isn't up yet
	// the travel is skipped ("not a child of an existing mount point"). On a
	// warm launch (extract already up to date) the files are on disk too, so
	// lookups resolve immediately. Idempotent: skip roots already registered
	// (e.g. /USDToNaniteImports/ from StartupModule). The AR scan stays in the
	// finalization because it needs the extracted files to exist.
	TMap<FString, FString> RootMounts;
	for (const FTurboTwinPakLoader::FNewlyMountedPak& Job : NewlyMounted)
	{
		// DeriveScanRootKey handles /Game/-rooted 5.8 cook output (per-asset
		// nested key, longest-match wins over the project's Content root) as
		// well as legacy custom roots ("/USDToNaniteImports/").
		const FString UfsRoot = FTurboTwinPakLoader::DeriveUfsRoot(Job.AbsoluteMountPoint);
		const FString RootPath = FTurboTwinPakLoader::DeriveScanRootKey(UfsRoot);
		if (RootPath.IsEmpty()) { continue; }
		// Authoring machine: loose editable content already serves these
		// package names — never shadow it with the extract mirror (see
		// FTurboTwinPakLoader::LooseContentShadowsMount).
		if (FTurboTwinPakLoader::LooseContentShadowsMount(RootPath)) { continue; }
		FString DestRoot = FPaths::ConvertRelativePathToFull(ExtractBaseDir / RootPath.Mid(1));
		if (!DestRoot.EndsWith(TEXT("/"))) { DestRoot += TEXT("/"); }
		RootMounts.Add(RootPath, DestRoot);
	}
	for (const TPair<FString, FString>& Mount : RootMounts)
	{
		if (!FPackageName::MountPointExists(Mount.Key))
		{
			FPackageName::RegisterMountPoint(Mount.Key, Mount.Value);
			UE_LOG(LogTemp, Display,
				TEXT("[TurboTwinEditorPakLoader] Registered UFS mount %s -> %s"),
				*Mount.Key, *Mount.Value);
		}
	}

	// --- Extraction phase (background thread): editor-only workaround for
	//     paks whose baked mount path doesn't resolve in this project's UFS. ---
	Async(EAsyncExecution::Thread, [Jobs = MoveTemp(NewlyMounted), TotalJobs, WeakNotif, ExtractBaseDir, RootMounts]() mutable
	{
		int32 Extracted = 0;
		int32 Skipped = 0;
		int32 Index = 0;

		// Every job's destination, INCLUDING marker-skipped ones: the quarantine
		// sweep below must also examine files extracted in earlier sessions,
		// which can be torn (editor killed mid-extract) or unreadable despite a
		// valid marker.
		TArray<FString> SweepDirs;

		// RootMounts was computed + registered synchronously before this async
		// extract (see MountAllPaks above); it's captured here only so the
		// finalization can scan those roots into the AssetRegistry once the
		// extracted files exist on disk.

		for (const FTurboTwinPakLoader::FNewlyMountedPak& Job : Jobs)
		{
			++Index;
			const FString PakName = FPaths::GetCleanFilename(Job.PakPath);
			UpdateNotification(WeakNotif, FText::Format(
				LOCTEXT("PakLoadProgress", "Extracting {0}/{1}: {2}"),
				FText::AsNumber(Index), FText::AsNumber(TotalJobs), FText::FromString(PakName)));

			// Derive the /Game/-relative subdir from the pak's baked mount path:
			// take everything after the last "/Content/" segment.
			FString MountFwd = Job.AbsoluteMountPoint.Replace(TEXT("\\"), TEXT("/"));
			while (MountFwd.EndsWith(TEXT("/"))) { MountFwd.LeftChopInline(1); }
			const int32 ContentIdx = MountFwd.Find(TEXT("/Content/"), ESearchCase::IgnoreCase, ESearchDir::FromEnd);
			if (ContentIdx == INDEX_NONE)
			{
				UE_LOG(LogTemp, Warning, TEXT("[TurboTwinEditorPakLoader] Pak mount has no /Content/ segment; cannot rebase: %s"), *Job.AbsoluteMountPoint);
				continue;
			}
			const FString GameRelSubdir = MountFwd.RightChop(ContentIdx + 9 /* len("/Content/") */);

			// Mirror the RootMounts skip: when loose editable content serves
			// this pak's packages, no extract mount was registered — an
			// extract would be dead weight and its files would be exposed if
			// a broader mount ever appears.
			{
				const FString JobUfsRoot = FTurboTwinPakLoader::DeriveUfsRoot(Job.AbsoluteMountPoint);
				const FString JobRootKey = FTurboTwinPakLoader::DeriveScanRootKey(JobUfsRoot);
				if (!JobRootKey.IsEmpty() && FTurboTwinPakLoader::LooseContentShadowsMount(JobRootKey))
				{
					++Skipped;
					continue;
				}
			}

			const FString DestDir = FPaths::ConvertRelativePathToFull(ExtractBaseDir / GameRelSubdir);
			SweepDirs.AddUnique(DestDir);

			// Per-pak marker: skip extract when the marker is at least as new as
			// the pak. Marker lives in Intermediate so it doesn't pollute /Game/.
			const FString MarkerDir = FPaths::ProjectIntermediateDir() / TEXT("TurboTwinPakStamps");
			const FString MarkerFile = MarkerDir / (PakName + TEXT(".stamp"));
			const FDateTime PakTime = IFileManager::Get().GetTimeStamp(*Job.PakPath);
			const FDateTime MarkerTime = IFileManager::Get().GetTimeStamp(*MarkerFile);
			const bool bNeedExtract = (MarkerTime == FDateTime::MinValue()) || (MarkerTime < PakTime);

			if (!bNeedExtract)
			{
				++Skipped;
				continue;
			}

			// Airlocked: extract to staging, quarantine there, then move into
			// DestDir — the AssetRegistry's background gatherer watches DestDir
			// (registered mount) and must never see an unvetted file.
			if (FTurboTwinPakLoader::ExtractPakAirlocked(Job.PakPath, DestDir))
			{
				IFileManager::Get().MakeDirectory(*MarkerDir, true);
				FFileHelper::SaveStringToFile(FString(), *MarkerFile);
				++Extracted;
			}
			else
			{
				UE_LOG(LogTemp, Warning, TEXT("[TurboTwinEditorPakLoader] Extract failed for %s"), *Job.PakPath);
			}
		}

		// Quarantine pass (still on the background thread): drop unreadable
		// packages from every extracted root BEFORE the game-thread
		// AssetRegistry scan can touch them.
		const int32 Quarantined = FTurboTwinPakLoader::QuarantineUnreadablePackages(SweepDirs);
		if (Quarantined > 0)
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[TurboTwinEditorPakLoader] Quarantined %d unreadable extracted package(s) — the owning asset(s) will not render until re-exported/re-uploaded."),
				Quarantined);
		}

		// --- Finalization (game thread): asset registry + shader libs + notification ---
		AsyncTask(ENamedThreads::GameThread, [WeakNotif, TotalJobs, Extracted, Skipped, RootMounts = MoveTemp(RootMounts)]()
		{
			// Mount points were registered synchronously before the extract; now
			// that the extracted files exist on disk, scan each drop-in root into
			// the AssetRegistry so /<Root>/ packages are discoverable.
			TArray<FString> ScanRoots;
			for (const TPair<FString, FString>& Mount : RootMounts)
			{
				FString Root = Mount.Key;
				while (Root.EndsWith(TEXT("/"))) { Root.LeftChopInline(1); }
				ScanRoots.Add(Root);
			}
			if (ScanRoots.Num() > 0 && FModuleManager::Get().IsModuleLoaded(TEXT("AssetRegistry")))
			{
				FAssetRegistryModule& ARM =
					FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry"));
				// false: forced re-reads of unchanged old unversioned packages
				// garbage-alloc multi-GB per file (see
				// FTurboTwinPakLoader::RescanAssetRegistry).
				ARM.Get().ScanPathsSynchronous(ScanRoots, /*bForceRescanExistingAssets=*/false);
			}

			FTurboTwinPakLoader::RescanAssetRegistry();
			FTurboTwinPakLoader::LoadShaderLibraries();

			UE_LOG(LogTemp, Log,
				TEXT("[TurboTwinEditorPakLoader] Load complete — %d extracted, %d up-to-date, %d total"),
				Extracted, Skipped, TotalJobs);

			if (TSharedPtr<SNotificationItem> N = WeakNotif.Pin())
			{
				N->SetText(FText::Format(
					LOCTEXT("PakLoadDone", "Loaded {0} TurboTwin pak(s) ({1} extracted, {2} up-to-date)"),
					FText::AsNumber(TotalJobs), FText::AsNumber(Extracted), FText::AsNumber(Skipped)));
				N->SetCompletionState(SNotificationItem::CS_Success);
				N->ExpireAndFadeout();
			}

			GPakLoadInProgress = false;
		});
	});

	return MountedCount;
}

void FTurboTwinEditorPakLoader::UnmountAllPaks()
{
	FTurboTwinPakLoader::UnmountAllPaks();
}

void FTurboTwinEditorPakLoader::ClearAllPaks()
{
	// Unmount first so no live FPakFile holds a handle to anything we're
	// about to delete.
	UnmountAllPaks();

	IFileManager& FileManager = IFileManager::Get();
	int32 ExtractsCleared = 0;
	int32 MarkersCleared = 0;

	// On-disk extracts produced by Phase 2 of MountAllPaks. Deleting the
	// directory tree forces the next reload to re-run UnrealPak -Extract
	// for every pak. Extract location moved to Intermediate to keep the
	// AssetRegistry's default Content scan from seeing cooked unversioned
	// packages at engine init (see MountAllPaks comment).
	const FString ExtractRoot = FPaths::ProjectIntermediateDir() / TEXT("USDToNaniteImports/Models");
	if (FPaths::DirectoryExists(ExtractRoot))
	{
		if (FileManager.DeleteDirectory(*ExtractRoot, /*RequireExists=*/false, /*Tree=*/true))
		{
			ExtractsCleared = 1;
		}
		else
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[TurboTwinEditorPakLoader] ClearAllPaks: failed to delete extract dir %s (something may still hold a handle, try restarting the editor)"),
				*ExtractRoot);
		}
	}

	// Marker files: per-pak markers that gate "is the on-disk extract still
	// up-to-date?" Deleting them forces the next MountAllPaks to re-extract
	// even if the pak's mtime hasn't changed.
	const FString MarkerDir = FPaths::ProjectIntermediateDir() / TEXT("TurboTwinPakStamps");
	if (FPaths::DirectoryExists(MarkerDir))
	{
		TArray<FString> MarkerFiles;
		FileManager.FindFiles(MarkerFiles, *(MarkerDir / TEXT("*.stamp")), /*Files=*/true, /*Directories=*/false);
		for (const FString& Marker : MarkerFiles)
		{
			if (FileManager.Delete(*(MarkerDir / Marker)))
			{
				++MarkersCleared;
			}
		}
	}

	UE_LOG(LogTemp, Display,
		TEXT("[TurboTwinEditorPakLoader] ClearAllPaks: unmounted paks, extract dir cleared=%d, markers deleted=%d. Restart the editor to re-mount + re-extract."),
		ExtractsCleared, MarkersCleared);
}

void FTurboTwinEditorPakLoader::UnmountSinglePak(const FString& PakPath)
{
	FTurboTwinPakLoader::UnmountSinglePak(PakPath);
}

namespace
{
	// Called ~500ms after the last file change. Flushes pending removals,
	// then lets MountAllPaks pick up any newly-added or re-added paks.
	bool OnDebounceTick(float /*DeltaTime*/)
	{
		// Process removals first — unmount paks whose files no longer exist.
		if (GPendingRemovals.Num() > 0)
		{
			for (const FString& PakPath : GPendingRemovals)
			{
				FTurboTwinEditorPakLoader::UnmountSinglePak(PakPath);
			}
			GPendingRemovals.Empty();
		}

		// Then mount any new paks. MountAllPaks skips already-mounted entries.
		FTurboTwinEditorPakLoader::MountAllPaks();

		// One-shot ticker — clear the handle so a future change re-arms it.
		GDebounceHandle.Reset();
		return false;
	}

	void OnDirectoryChanged(const TArray<FFileChangeData>& FileChanges)
	{
		bool bRelevantChange = false;

		for (const FFileChangeData& Change : FileChanges)
		{
			// Only care about .pak files (DirectoryWatcher reports everything)
			if (!Change.Filename.EndsWith(TEXT(".pak"), ESearchCase::IgnoreCase))
			{
				continue;
			}

			const FString FullPath = FPaths::ConvertRelativePathToFull(Change.Filename);

			switch (Change.Action)
			{
			case FFileChangeData::FCA_Added:
			case FFileChangeData::FCA_Modified:
				// Don't mount directly — debounce, since writes fire many events
				GPendingRemovals.Remove(FullPath);
				bRelevantChange = true;
				break;

			case FFileChangeData::FCA_Removed:
				GPendingRemovals.Add(FullPath);
				bRelevantChange = true;
				break;

			default:
				break;
			}
		}

		if (!bRelevantChange)
		{
			return;
		}

		GLastChangeTime = FPlatformTime::Seconds();

		// (Re-)arm the 500ms debounce. If a new change comes in before it fires,
		// we just update GLastChangeTime and the existing ticker waits longer.
		if (!GDebounceHandle.IsValid())
		{
			GDebounceHandle = FTSTicker::GetCoreTicker().AddTicker(
				TEXT("TurboTwinPakWatchDebounce"),
				0.5f,
				[](float DeltaTime) -> bool
				{
					// Coalesce further changes: if another event landed in the
					// last 500ms, keep waiting.
					if (FPlatformTime::Seconds() - GLastChangeTime < 0.5)
					{
						return true; // keep ticking
					}
					return OnDebounceTick(DeltaTime);
				});
		}
	}
}

void FTurboTwinEditorPakLoader::StartWatching()
{
	if (GWatcherHandle.IsValid())
	{
		return; // already watching
	}

	const UTurboTwinSettings* Settings = UTurboTwinSettings::Get();
	if (!Settings)
	{
		return;
	}

	FString Dir = Settings->GetPakDirectory();
	if (Dir.IsEmpty() || !FPaths::DirectoryExists(Dir))
	{
		UE_LOG(LogTemp, Log,
			TEXT("[TurboTwinEditorPakLoader] Skipping directory watch — pak directory does not exist: %s"), *Dir);
		return;
	}

	FDirectoryWatcherModule& DWModule =
		FModuleManager::LoadModuleChecked<FDirectoryWatcherModule>(TEXT("DirectoryWatcher"));
	IDirectoryWatcher* Watcher = DWModule.Get();
	if (!Watcher)
	{
		UE_LOG(LogTemp, Warning, TEXT("[TurboTwinEditorPakLoader] DirectoryWatcher not available"));
		return;
	}

	Watcher->RegisterDirectoryChangedCallback_Handle(
		Dir,
		IDirectoryWatcher::FDirectoryChanged::CreateStatic(&OnDirectoryChanged),
		GWatcherHandle,
		IDirectoryWatcher::WatchOptions::IncludeDirectoryChanges);

	GWatchedDirectory = Dir;
	UE_LOG(LogTemp, Log, TEXT("[TurboTwinEditorPakLoader] Watching: %s"), *Dir);
}

void FTurboTwinEditorPakLoader::StopWatching()
{
	if (!GWatcherHandle.IsValid())
	{
		return;
	}

	if (FDirectoryWatcherModule* DWModule =
		FModuleManager::GetModulePtr<FDirectoryWatcherModule>(TEXT("DirectoryWatcher")))
	{
		if (IDirectoryWatcher* Watcher = DWModule->Get())
		{
			Watcher->UnregisterDirectoryChangedCallback_Handle(GWatchedDirectory, GWatcherHandle);
		}
	}

	GWatcherHandle.Reset();
	GWatchedDirectory.Empty();

	if (GDebounceHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(GDebounceHandle);
		GDebounceHandle.Reset();
	}

	GPendingRemovals.Empty();

	UE_LOG(LogTemp, Log, TEXT("[TurboTwinEditorPakLoader] Stopped watching"));
}

#undef LOCTEXT_NAMESPACE
