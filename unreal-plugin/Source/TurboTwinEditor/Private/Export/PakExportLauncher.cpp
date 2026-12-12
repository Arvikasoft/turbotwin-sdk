// Copyright 2026 Arvikasoft.

#include "Export/PakExportLauncher.h"
#include "Export/PakPublishLauncher.h"

#include "PakCookShared.h"
#include "STDBConnectionManager.h"
#include "TurboTwinEditorPakLoader.h"
#include "TurboTwinPakLoader.h"
#include "Helpers/STDBHelperUtilities.h"
#include "Import/TurboTwinAssetImportSubsystem.h"
#include "ModuleBindings/TTaSpacetimeDBClient.g.h"
#include "ModuleBindings/Tables/TTaMyAssetTable.g.h"
#include "ModuleBindings/Types/TTaAssetType.g.h"

#include "AssetRegistry/IAssetRegistry.h"
#include "Async/Async.h"
#include "Editor.h"
#include "Engine/World.h"
#include "Framework/Notifications/NotificationManager.h"
#include "HAL/PlatformProcess.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "UObject/GarbageCollection.h"
#include "Widgets/Notifications/SNotificationList.h"

#include <atomic>

#define LOCTEXT_NAMESPACE "FTurboTwinPakExportLauncher"

/** One export subprocess at a time: concurrent cooks share Saved/Cooked/<platform> and die
 *  on sharing violations writing the same cooked files (observed once — parallel
 *  exports of two assets both fatal'd in BasePackageWriter on the Water plugin's cooked
 *  output, and BOTH paks were lost). Cleared by the launch's background thread on exit. */
static std::atomic<bool> GPakExportInFlight{ false };

namespace
{
	/** Label of the export subprocess currently running (empty = idle), see
	 *  FTurboTwinPakExportLauncher::GetActiveExportLabel. Written at launch, on each progress
	 *  line and on thread exit; read every frame by the Assets tab Slate binding. */
	FCriticalSection GActiveExportLabelCS;
	FString GActiveExportLabel;

	void SetActiveExportLabel(const FString& Label)
	{
		FScopeLock Lock(&GActiveExportLabelCS);
		GActiveExportLabel = Label;
	}
}

void FTurboTwinPakExportLauncher::LaunchForSlugs(const TArray<FString>& Slugs, const TArray<FString>& ExcludedPayloadClasses, const FString& Format)
{
	if (Slugs.Num() == 0)
	{
		UE_LOG(LogTemp, Warning, TEXT("[PakExportLauncher] LaunchForSlugs: empty slug list -- nothing to export."));
		return;
	}

	// Best-effort upfront total for the notification title. The commandlet's own Phase 1 can
	// drop a slug that fails to resolve (bad/missing ImportRecord), so its reported M can end
	// up <= Slugs.Num() -- the exact M from the commandlet's first "[N/M]" stdout line
	// overwrites this guess once parsing starts (see DisplayTotal below).
	const int32 InitialTotalGuess = Slugs.Num();

	const FString SlugArg = FString::Printf(TEXT("-Slugs=%s"), *FString::Join(Slugs, TEXT(",")));
	FString ExcludeArg;
	if (ExcludedPayloadClasses.Num() > 0)
	{
		ExcludeArg = FString::Printf(TEXT(" -ExcludePayloads=\"%s\""), *FString::Join(ExcludedPayloadClasses, TEXT(",")));
	}
	const FString FormatArg = Format.IsEmpty() ? FString() : FString::Printf(TEXT(" -Format=%s"), *Format);
	// -Module=: the connected asset module, so the commandlet (no Spacetime of its own) can refuse
	// records stamped with another org's module.
	const FString ConnectedModule = FSpacetimeConnectionParams::GetAssetModuleName();
	const FString ModuleArg = ConnectedModule.IsEmpty() ? FString() : FString::Printf(TEXT(" -Module=%s"), *ConnectedModule);

	RunCommandlet(
		SlugArg + ExcludeArg + FormatArg + ModuleArg,
		FText::Format(LOCTEXT("ExportPakStart", "Export pak: 0 / {0}"), FText::AsNumber(InitialTotalGuess)),
		FText::GetEmpty(),
		InitialTotalGuess,
		Slugs.Num() == 1 ? Slugs[0] : FString::Printf(TEXT("%d assets"), Slugs.Num()));
}


void FTurboTwinPakExportLauncher::LaunchForMap(const FString& PackagePath)
{
	auto FailToast = [](const FText& Message)
	{
		FNotificationInfo FailInfo(Message);
		FailInfo.ExpireDuration = 10.0f;
		if (TSharedPtr<SNotificationItem> N = FSlateNotificationManager::Get().AddNotification(FailInfo))
		{
			N->SetCompletionState(SNotificationItem::CS_Fail);
		}
	};

	// Must be the long package name of a UWorld asset the registry knows about.
	bool bIsWorld = false;
	if (FPackageName::IsValidLongPackageName(PackagePath))
	{
		TArray<FAssetData> PackageAssets;
		IAssetRegistry::GetChecked().GetAssetsByPackageName(FName(*PackagePath), PackageAssets);
		bIsWorld = PackageAssets.ContainsByPredicate([](const FAssetData& Asset)
		{
			return Asset.AssetClassPath == UWorld::StaticClass()->GetClassPathName();
		});
	}
	if (!bIsWorld)
	{
		FailToast(FText::Format(LOCTEXT("ExportLevelNotAMap",
			"Export level to pak: {0} is not a map (expected the package path of a level, e.g. /Game/Maps/SiteA)."),
			FText::FromString(PackagePath)));
		return;
	}

	// The cook subprocess must not race a map this editor holds open (sharing violations on its
	// cooked output, and the saved state would not be what the cook reads).
	if (GEditor)
	{
		const UWorld* EditorWorld = GEditor->GetEditorWorldContext().World();
		if (EditorWorld && EditorWorld->GetPackage()->GetName().Equals(PackagePath, ESearchCase::IgnoreCase))
		{
			FailToast(FText::Format(LOCTEXT("ExportLevelIsOpen",
				"Export level to pak: {0} is the level open in the editor. Open another level (e.g. the bootstrap map) and export again."),
				FText::FromString(PackagePath)));
			return;
		}
	}

	const FString MapStem = FPackageName::GetShortName(PackagePath);

	// Asset name = map stem, and package-on-demand converges by name across every category
	// (trimmed, case-insensitive, like the launcher's find_asset_by_name), so a model asset with
	// this name would swallow the level pak as one of its renditions. Warn only: the export
	// itself is fine, the publish is what goes wrong. Iterates my_asset on the editor's asset
	// connection; UTurboTwinAssetMountSubsystem is a game-instance subsystem and does not exist
	// outside PIE. Not connected = no check.
	if (UTTaDbConnection* Conn = FSTDBHelperUtilities::GetAssetConnection())
	{
		if (Conn->Db && Conn->Db->MyAsset)
		{
			for (const FTTaAssetType& Row : Conn->Db->MyAsset->Iter())
			{
				// A published level is a Pak asset tagged "level" (package-on-demand sets
				// it). Any other same-named asset, model pak included, is a clash.
				const bool bIsLevel = Row.Category == ETTaAssetCategoryType::Pak
					&& Row.Tags.Contains(TEXT("level"), ESearchCase::IgnoreCase);
				if (!bIsLevel && Row.Name.TrimStartAndEnd().Equals(MapStem, ESearchCase::IgnoreCase))
				{
					FNotificationInfo WarnInfo(FText::Format(LOCTEXT("ExportLevelNameTaken",
						"Level pak name clash: the asset module already holds an asset named \"{0}\" (asset {1}) that is not a level. "
						"Publishing this level pak would attach it to that asset. Rename the map to a stem unique in the org before publishing."),
						FText::FromString(MapStem), FText::AsNumber(Row.AssetId, &FNumberFormattingOptions::DefaultNoGrouping())));
					WarnInfo.ExpireDuration = 15.0f;
					FSlateNotificationManager::Get().AddNotification(WarnInfo);
					break;
				}
			}
		}
	}

	// The commandlet cooks into a fresh isolated per-map tree every time (a reused tree
	// cannot tell stale from current under -legacyiterative), so every export cooks the
	// map's whole closure: about a minute on a site-sized closure, longer on a big one.
	RunCommandlet(
		FString::Printf(TEXT("-Map=%s"), *PackagePath),
		FText::Format(LOCTEXT("ExportLevelStart", "Export level pak: {0}"), FText::FromString(MapStem)),
		LOCTEXT("ExportLevelCook", "Cooks the map's full closure into a fresh tree; a large closure can take as long as a package run."),
		/*InitialTotalGuess=*/1,
		/*ActiveLabel=*/MapStem,
		/*PublishLevelStem=*/MapStem);
}

void FTurboTwinPakExportLauncher::RunCommandlet(const FString& CommandletArgs, const FText& StartText, const FText& SubText, int32 InitialTotalGuess, const FString& ActiveLabel, const FString& PublishLevelStem)
{
	// Concurrency guard (see GPakExportInFlight): refuse loudly rather than corrupt both runs.
	bool bExpected = false;
	if (!GPakExportInFlight.compare_exchange_strong(bExpected, true))
	{
		FNotificationInfo BusyInfo(LOCTEXT("ExportPakBusy",
			"An Export pak run is already in progress — wait for it to finish. "
			"For several assets at once, check the rows and use one Export action (one batch = one cook)."));
		BusyInfo.ExpireDuration = 10.0f;
		if (TSharedPtr<SNotificationItem> N = FSlateNotificationManager::Get().AddNotification(BusyInfo))
		{
			N->SetCompletionState(SNotificationItem::CS_Fail);
		}
		return;
	}

	// Pre-launch: unmount, then force a GC pass so nothing in this process still references
	// content pending replacement (Error Code 32 sharing violation otherwise). This export path's
	// own cook targets are loose `/Game/TurboTwinImports/...` content and its `.../Paks/OnDemand/`
	// output is never mounted here, so this only protects the Bundled-tree paks mounted already.
	// ... but a full purge-GC is a multi-second game-thread hitch on this project, and with
	// ZERO paks mounted (the common authoring case: loose content shadows the mounts) the
	// bookend protects nothing at all. Skip both halves then — the freeze right after
	// clicking Export was the single biggest "did it even start?" complaint.
	if (FTurboTwinPakLoader::GetMountedPakPaths().Num() > 0)
	{
		FTurboTwinEditorPakLoader::UnmountAllPaks();
		CollectGarbage(RF_NoFlags, /*bPurgeObjectsBeforeGC=*/true);
	}

	FNotificationInfo Info(StartText);
	Info.SubText = SubText;
	Info.bFireAndForget = false;
	Info.bUseThrobber = true;
	Info.FadeOutDuration = 0.5f;
	// Map mode: the success toast carries the publish step, so a level goes from
	// export to the org's asset module without leaving the editor. The button is
	// only shown once the run succeeded (CS_Success visibility), and the toast is
	// kept on screen longer than a plain "done" so it is not missed.
	const bool bLevelExport = !PublishLevelStem.IsEmpty();
	if (bLevelExport)
	{
		const FString Project = FTurboTwinPakPublishLauncher::GetLevelProjectScope();
		if (!Project.IsEmpty())
		{
			Info.ButtonDetails.Add(FNotificationButtonInfo(
				FText::Format(LOCTEXT("ExportLevelPublishProject", "Publish to {0}"), FText::FromString(Project)),
				LOCTEXT("ExportLevelPublishProject_ToolTip", "Upload this level pak; a new level asset is listed only by this project. A republish keeps the asset's current scope."),
				FSimpleDelegate::CreateLambda([PublishLevelStem]() { FTurboTwinPakPublishLauncher::LaunchForLevel(PublishLevelStem, /*bOrgScope=*/false); }),
				SNotificationItem::CS_Success));
		}
		Info.ButtonDetails.Add(FNotificationButtonInfo(
			LOCTEXT("ExportLevelPublishOrg", "Publish to organization"),
			LOCTEXT("ExportLevelPublishOrg_ToolTip", "Upload this level pak; a new level asset is listed by every project of the org. A republish keeps the asset's current scope."),
			FSimpleDelegate::CreateLambda([PublishLevelStem]() { FTurboTwinPakPublishLauncher::LaunchForLevel(PublishLevelStem, /*bOrgScope=*/true); }),
			SNotificationItem::CS_Success));
	}
	TSharedPtr<SNotificationItem> Notification = FSlateNotificationManager::Get().AddNotification(Info);
	if (Notification.IsValid())
	{
		Notification->SetCompletionState(SNotificationItem::CS_Pending);
	}

	const FString EditorCmd = FPaths::Combine(TurboTwinPakExport::EngineBinariesHostDir(), TurboTwinPakExport::HostExeName(TEXT("UnrealEditor-Cmd")));
	const FString ProjectPath = FPaths::GetProjectFilePath();
	// -NullRHI on the OUTER commandlet invocation too (not just the batched cook subprocess it
	// spawns internally) -- this editor instance's own GPU isn't needed to resolve import
	// records / build manifests / run UnrealPak, same rationale PakCookShared::RunBatchedCook
	// already applies to the inner cook.
	const FString Args = FString::Printf(
		TEXT("\"%s\" -run=TurboTwinPakExport %s -Unattended -stdout -NullRHI"),
		*ProjectPath, *CommandletArgs);

	// From here the thread below always runs and its scope exit clears the indicator.
	SetActiveExportLabel(ActiveLabel);

	TWeakPtr<SNotificationItem> WeakNotif = Notification;

	// Background thread so the editor stays responsive. CreateProc + ReadPipe (not ExecProcess)
	// so stdout can be parsed live for progress.
	Async(EAsyncExecution::Thread, [EditorCmd, Args, WeakNotif, InitialTotalGuess, bLevelExport]()
	{
		// Every exit of this thread (pipe failure, CreateProc failure, normal completion)
		// releases the one-export-at-a-time guard.
		ON_SCOPE_EXIT
		{
			SetActiveExportLabel(FString());
			GPakExportInFlight = false;
		};
		void* StdOutReadPipe = nullptr;
		void* StdOutWritePipe = nullptr;
		if (!FPlatformProcess::CreatePipe(StdOutReadPipe, StdOutWritePipe))
		{
			AsyncTask(ENamedThreads::GameThread, [WeakNotif]()
			{
				if (TSharedPtr<SNotificationItem> N = WeakNotif.Pin())
				{
					N->SetText(LOCTEXT("PipeFail", "Export pak failed: could not open stdout pipe"));
					N->SetCompletionState(SNotificationItem::CS_Fail);
					N->ExpireAndFadeout();
				}
			});
			return;
		}

		uint32 ProcessId = 0;
		// Below-normal priority: the cook saturates every core (shader compiles, texture
		// derived data) and at normal priority it starves the interactive editor into the
		// "app is frozen" experience for minutes. The cook finishing a bit later is a far
		// better trade than the editor being unusable while it runs.
		FProcHandle ProcHandle = FPlatformProcess::CreateProc(
			*EditorCmd, *Args,
			/*bLaunchDetached=*/false, /*bLaunchHidden=*/true, /*bLaunchReallyHidden=*/true,
			&ProcessId, /*PriorityModifier=*/-1, nullptr,
			/*PipeWriteChild=*/StdOutWritePipe, /*PipeReadChild=*/nullptr);

		if (!ProcHandle.IsValid())
		{
			FPlatformProcess::ClosePipe(StdOutReadPipe, StdOutWritePipe);
			AsyncTask(ENamedThreads::GameThread, [WeakNotif]()
			{
				if (TSharedPtr<SNotificationItem> N = WeakNotif.Pin())
				{
					N->SetText(LOCTEXT("ProcFail", "Export pak failed: could not start subprocess"));
					N->SetCompletionState(SNotificationItem::CS_Fail);
					N->ExpireAndFadeout();
				}
			});
			return;
		}

		// Regex-free parse: find lines shaped "[N/M] Paking: <slug>" and "PAK CREATED"
		// (PakCookShared.cpp's RunUnrealPakCreate) with a bracket/slash scan. The commandlet
		// prints "[N/M] Processing: <slug>" today, so only the PAK CREATED tally matches.
		FString Accumulator;
		int32 LastReportedIndex = 0;
		int32 DisplayTotal = InitialTotalGuess;
		int32 PakCount = 0;

		while (FPlatformProcess::IsProcRunning(ProcHandle))
		{
			const FString Chunk = FPlatformProcess::ReadPipe(StdOutReadPipe);
			if (!Chunk.IsEmpty())
			{
				Accumulator += Chunk;

				// Process full lines only; leave any trailing partial in the buffer.
				int32 NewlineIdx;
				while (Accumulator.FindChar(TEXT('\n'), NewlineIdx))
				{
					FString Line = Accumulator.Left(NewlineIdx);
					Line.RemoveFromEnd(TEXT("\r"));
					Accumulator.RightChopInline(NewlineIdx + 1, EAllowShrinking::No);

					// Match "[N/M] Paking: slug"
					const int32 OpenBracket  = Line.Find(TEXT("["));
					const int32 Slash        = Line.Find(TEXT("/"));
					const int32 CloseBracket = Line.Find(TEXT("]"));
					const int32 PakingIdx    = Line.Find(TEXT("Paking:"));

					if (OpenBracket != INDEX_NONE && Slash > OpenBracket && CloseBracket > Slash && PakingIdx > CloseBracket)
					{
						const int32 CurrentIdx = FCString::Atoi(*Line.Mid(OpenBracket + 1, Slash - OpenBracket - 1));
						const int32 TotalFromLine = FCString::Atoi(*Line.Mid(Slash + 1, CloseBracket - Slash - 1));
						FString SlugName = Line.Mid(PakingIdx + FCString::Strlen(TEXT("Paking:")));
						SlugName.TrimStartAndEndInline();

						if (TotalFromLine > 0)
						{
							// Exact M from the commandlet's own Phase 1 output -- replaces
							// InitialTotalGuess once we know it.
							DisplayTotal = TotalFromLine;
						}

						if (CurrentIdx > LastReportedIndex)
						{
							LastReportedIndex = CurrentIdx;
							AsyncTask(ENamedThreads::GameThread,
								[WeakNotif, CurrentIdx, DisplayTotal, SlugName]()
							{
								if (TSharedPtr<SNotificationItem> N = WeakNotif.Pin())
								{
									N->SetText(FText::Format(
										LOCTEXT("ExportPakProgress", "Export pak: {0} / {1} — {2}"),
										FText::AsNumber(CurrentIdx),
										FText::AsNumber(DisplayTotal),
										FText::FromString(SlugName)));
								}
								SetActiveExportLabel(FString::Printf(TEXT("%d/%d %s"), CurrentIdx, DisplayTotal, *SlugName));
							});
						}
					}
					else if (Line.Contains(TEXT("PAK CREATED")))
					{
						++PakCount;
					}
				}
			}
			else
			{
				FPlatformProcess::Sleep(0.1f);
			}
		}

		// Drain any remaining output after the process exits (a trailing PAK CREATED in here
		// isn't tallied into PakCount -- cosmetic only).
		const FString Tail = FPlatformProcess::ReadPipe(StdOutReadPipe);
		(void)Tail;

		int32 ReturnCode = 0;
		FPlatformProcess::GetProcReturnCode(ProcHandle, &ReturnCode);
		FPlatformProcess::CloseProc(ProcHandle);
		FPlatformProcess::ClosePipe(StdOutReadPipe, StdOutWritePipe);

		const bool bOk = (ReturnCode == 0);

		AsyncTask(ENamedThreads::GameThread, [bOk, PakCount, ReturnCode, WeakNotif, bLevelExport]()
		{
			if (TSharedPtr<SNotificationItem> N = WeakNotif.Pin())
			{
				N->SetSubText(FText::GetEmpty());
				if (bOk)
				{
					N->SetText(FText::Format(LOCTEXT("ExportPakOk", "Export pak complete — {0} pak(s)"), FText::AsNumber(PakCount)));
					N->SetCompletionState(SNotificationItem::CS_Success);
					if (bLevelExport)
					{
						// Keep the Publish button reachable; the level export is done here,
						// the publish is the next click.
						N->SetSubText(LOCTEXT("ExportLevelPublishHint", "Publish uploads it to the connected org. The Content Browser's \"Publish level pak\" does the same later."));
						N->SetExpireDuration(60.0f);
					}
				}
				else
				{
					N->SetText(FText::Format(LOCTEXT("ExportPakFail", "Export pak failed (exit {0})"), FText::AsNumber(ReturnCode)));
					N->SetCompletionState(SNotificationItem::CS_Fail);
				}
				N->ExpireAndFadeout();
			}

			// Unconditional, success or failure. This call does NOT make the pak
			// this run just produced usable: MountAllPaks() -> FTurboTwinPakLoader::MountAllPaks()
			// only scans GetPakDirectory() itself, non-recursively (the Bundled/ tree,
			// TurboTwinPakLoader.cpp:112-115), so it never sees anything under .../Paks/OnDemand/
			// -- exactly where this commandlet writes. An exported pak becomes
			// usable only once `launcher package-on-demand` publishes it and
			// UTurboTwinAssetMountSubsystem mounts it from Spacetime AssetMetadata at runtime
			// (OnDemand distribution, not the Bundled/ tree). This call only restores the
			// Bundled/ tree paks the pre-launch unmount took down.
			FTurboTwinEditorPakLoader::MountAllPaks();

			// The Assets tab Status cell and the Levels list read local pak existence when their
			// rows are built, and nothing else tells them a pak just landed on disk.
			if (UTurboTwinAssetImportSubsystem* ImportSubsystem = GEditor ? GEditor->GetEditorSubsystem<UTurboTwinAssetImportSubsystem>() : nullptr)
			{
				ImportSubsystem->MarkDataChanged();
			}
		});
	});
}

FText FTurboTwinPakExportLauncher::GetActiveExportLabel()
{
	FScopeLock Lock(&GActiveExportLabelCS);
	return FText::FromString(GActiveExportLabel);
}

#undef LOCTEXT_NAMESPACE
