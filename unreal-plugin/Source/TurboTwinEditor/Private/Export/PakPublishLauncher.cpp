// Copyright 2026 Arvikasoft.

#include "Export/PakPublishLauncher.h"

#include "Helpers/STDBHelperUtilities.h"
#include "Import/TurboTwinImportSettings.h"
#include "ModuleBindings/TTaSpacetimeDBClient.g.h"
#include "ModuleBindings/Tables/TTaMyAssetRenditionTable.g.h"
#include "ModuleBindings/Tables/TTaMyAssetTable.g.h"
#include "ModuleBindings/Tables/TTaMyAssetVersionTable.g.h"
#include "ProjectSettings/TurboTwinSettings.h"
#include "ProjectSettings/TurboTwinProjectSettings.h"
#include "STDBConnectionManager.h"
#include "TurboTwinConfigOverrides.h"

#include "Async/Async.h"
#include "Containers/Ticker.h"
#include "Dom/JsonObject.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "Framework/Notifications/NotificationManager.h"
#include "Styling/AppStyle.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Widgets/Notifications/SNotificationList.h"

#define LOCTEXT_NAMESPACE "FTurboTwinPakPublishLauncher"

namespace
{
	/** Label of the publish subprocess currently running (empty = idle) — see
	 *  FTurboTwinPakPublishLauncher::GetActivePublishLabel. Written on the game thread
	 *  at launch/completion, read every frame by the Assets tab's Slate binding. */
	FCriticalSection GActivePublishLabelCS;
	FString GActivePublishLabel;

	void SetActivePublishLabel(const FString& Label)
	{
		FScopeLock Lock(&GActivePublishLabelCS);
		GActivePublishLabel = Label;
	}

	/** stem (asset name; pak stems ARE asset names) -> current pak version right now, read
	 *  straight from the editor's asset-module views so level paks count too (ListAssets
	 *  hides them; the Levels tab lists them). -1 = asset without a pak version yet; a stem
	 *  with no asset is absent. Unset when the editor has no asset-module connection. */
	TOptional<TMap<FString, int32>> SnapshotPakVersions(const TArray<FString>& Stems)
	{
		UTTaDbConnection* Conn = FSTDBHelperUtilities::GetAssetConnection();
		if (!Conn || !Conn->Db || !Conn->Db->MyAsset)
		{
			return {};
		}
		TMap<uint64, FString> StemByAsset;
		for (const FTTaAssetType& Asset : Conn->Db->MyAsset->Iter())
		{
			// Report only: when a project and the org scope both hold this name, the outcome can show the other asset's version.
			if (const FString* Stem = Stems.FindByPredicate([&Asset](const FString& S) { return Asset.Name.Equals(S, ESearchCase::IgnoreCase); }))
			{
				StemByAsset.Add(Asset.AssetId, *Stem);
			}
		}
		TMap<uint64, uint64> PakVersionIdByAsset;
		if (Conn->Db->MyAssetRendition)
		{
			for (const FTTaAssetRenditionType& Rendition : Conn->Db->MyAssetRendition->Iter())
			{
				if (StemByAsset.Contains(Rendition.AssetId) && Rendition.CurrentVersionId.bHasValue &&
					Rendition.Format.Equals(TEXT("pak"), ESearchCase::IgnoreCase))
				{
					PakVersionIdByAsset.Add(Rendition.AssetId, Rendition.CurrentVersionId.Value);
				}
			}
		}
		TMap<uint64, int32> VersionNumberById;
		if (Conn->Db->MyAssetVersion)
		{
			for (const FTTaAssetVersionType& Version : Conn->Db->MyAssetVersion->Iter())
			{
				VersionNumberById.Add(Version.VersionId, static_cast<int32>(Version.Version));
			}
		}
		TMap<FString, int32> Out;
		for (const TPair<uint64, FString>& Pair : StemByAsset)
		{
			const uint64* VersionId = PakVersionIdByAsset.Find(Pair.Key);
			const int32* Number = VersionId ? VersionNumberById.Find(*VersionId) : nullptr;
			Out.FindOrAdd(Pair.Value, Number ? *Number : -1);
		}
		return Out;
	}

	/** The Ver column is a wall of unrelated numbers across 30+ rows — nobody can tell
	 *  from it what a publish run actually changed. Compare the pre-launch version
	 *  snapshot against the live rows (the subscription has had a beat to apply), log one
	 *  `stem: vA -> vB` line per pak, and toast the aggregate. */
	void ReportPublishOutcome(const TArray<FString>& Stems, const TOptional<TMap<FString, int32>>& Pre)
	{
		const TOptional<TMap<FString, int32>> Post = SnapshotPakVersions(Stems);
		int32 Bumped = 0;
		int32 Unchanged = 0;
		int32 Unknown = 0;
		UE_LOG(LogTemp, Display, TEXT("[PakPublishLauncher] Publish outcome (%d pak(s)):"), Stems.Num());
		if (!Pre.IsSet() || !Post.IsSet())
		{
			UE_LOG(LogTemp, Display, TEXT("  the editor has no asset-module connection (sign in on the Auth tab), so versions cannot be compared; the launcher's exit code is the only result"));
		}
		for (const FString& Stem : Stems)
		{
			// A stem absent before the launch but present after is a freshly minted asset.
			const int32 NoAsset = -1;
			const int32* Before = Pre.IsSet() ? Pre->Find(Stem) : nullptr;
			const int32* After = Post.IsSet() ? Post->Find(Stem) : nullptr;
			if (Pre.IsSet() && !Before)
			{
				Before = &NoAsset;
			}
			if (!After || !Before)
			{
				++Unknown;
				UE_LOG(LogTemp, Display, TEXT("  %s: version not visible in the module rows"), *Stem);
			}
			else if (*After > *Before)
			{
				++Bumped;
				if (*Before < 0)
				{
					UE_LOG(LogTemp, Display, TEXT("  %s: new asset, v%d"), *Stem, *After);
				}
				else
				{
					UE_LOG(LogTemp, Display, TEXT("  %s: v%d -> v%d"), *Stem, *Before, *After);
				}
			}
			else
			{
				++Unchanged;
				UE_LOG(LogTemp, Display, TEXT("  %s: unchanged (v%d)"), *Stem, *After);
			}
		}

		FNotificationInfo Info(FText::Format(
			LOCTEXT("PublishOutcome", "Publish result: {0} new version(s), {1} unchanged{2}. Per-asset v-numbers in the Output Log."),
			FText::AsNumber(Bumped), FText::AsNumber(Unchanged),
			Unknown > 0
				? FText::Format(LOCTEXT("PublishOutcomeUnknown", ", {0} not visible"), FText::AsNumber(Unknown))
				: FText::GetEmpty()));
		Info.ExpireDuration = 20.0f;
		if (TSharedPtr<SNotificationItem> N = FSlateNotificationManager::Get().AddNotification(Info))
		{
			N->SetCompletionState(Bumped > 0 ? SNotificationItem::CS_Success : SNotificationItem::CS_None);
		}
	}

	/** One-shot error toast for pre-launch validation failures. */
	void PublishFailToast(const FText& Message)
	{
		FNotificationInfo Info(Message);
		Info.ExpireDuration = 15.0f;
		if (TSharedPtr<SNotificationItem> N = FSlateNotificationManager::Get().AddNotification(Info))
		{
			N->SetCompletionState(SNotificationItem::CS_Fail);
		}
	}

	/** Key of the launcher profile signed in to OrgId (most recently used on ties), read from
	 *  the launcher's own store, %LOCALAPPDATA%/TurboTwin/launcher-profiles.json. Empty when
	 *  none matches. Without --profile the CLI runs as whoever last signed in to the
	 *  webclient, which on a multi-org machine is routinely another org: a publish that can
	 *  only fail, whatever the tray shows. */
	FString FindLauncherProfileForOrg(const FString& OrgId)
	{
		const FString Path = FPaths::Combine(FPlatformProcess::UserSettingsDir(), TEXT("TurboTwin"), TEXT("launcher-profiles.json"));
		FString Json;
		TArray<TSharedPtr<FJsonValue>> Records;
		if (OrgId.IsEmpty() || !FFileHelper::LoadFileToString(Json, *Path) ||
			!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Records))
		{
			return FString();
		}
		FString BestKey;
		double BestUsed = -1.0;
		for (const TSharedPtr<FJsonValue>& Value : Records)
		{
			const TSharedPtr<FJsonObject>* Obj = nullptr;
			FString Key, Org;
			double Used = 0.0;
			if (Value.IsValid() && Value->TryGetObject(Obj) &&
				(*Obj)->TryGetStringField(TEXT("key"), Key) &&
				(*Obj)->TryGetStringField(TEXT("org_id"), Org) && Org == OrgId)
			{
				(*Obj)->TryGetNumberField(TEXT("last_used"), Used);
				if (Used > BestUsed)
				{
					BestUsed = Used;
					BestKey = Key;
				}
			}
		}
		return BestKey;
	}

	/** The installed launcher exe: the setting when set, else the standard
	 *  self-update install location ({UserDocuments}/TurboTwin/). */
	FString ResolveLauncherExe()
	{
		const UTurboTwinImportSettings* Settings = UTurboTwinImportSettings::Get();
		if (Settings && !Settings->LauncherExePath.IsEmpty())
		{
			return Settings->LauncherExePath;
		}
		return FPaths::Combine(FPlatformProcess::UserDir(), TEXT("TurboTwin"), TEXT("turbotwin-launcher.exe"));
	}
}

void FTurboTwinPakPublishLauncher::LaunchForStem(const FString& PakStem)
{
	LaunchForStems({ PakStem });
}

FString FTurboTwinPakPublishLauncher::GetLevelProjectScope()
{
	// Scope = the org's project_name, which is lowercase; a cased profile name matches no grant.
	return TurboTwinConfig::GetProjectName().ToLower();
}

void FTurboTwinPakPublishLauncher::LaunchForLevel(const FString& MapStem, bool bOrgScope)
{
	const FString Scope = bOrgScope ? FString(TEXT("turbotwin")) : GetLevelProjectScope();
	if (Scope.IsEmpty())
	{
		PublishFailToast(LOCTEXT("PublishLevelNoProject", "Publish level: no project selected (Auth tab). Pick a project, or publish to the organization."));
		return;
	}
	LaunchForStems({ MapStem }, FPaths::Combine(GetDefault<UTurboTwinSettings>()->GetPakDirectory(), TEXT("Levels")), Scope);
}

void FTurboTwinPakPublishLauncher::AddLevelPublishEntries(FMenuBuilder& Menu, const FString& MapStem, bool bCanPublish)
{
	const FString Project = GetLevelProjectScope();
	const bool bCanProject = bCanPublish && !Project.IsEmpty();
	Menu.AddMenuEntry(
		Project.IsEmpty()
			? LOCTEXT("PublishLevelProjectNone", "Publish level pak to project")
			: FText::Format(LOCTEXT("PublishLevelProject", "Publish level pak to project {0}"), FText::FromString(Project)),
		bCanPublish
			? LOCTEXT("PublishLevelProjectTip", "Upload the level pak; a new level asset lands in this project's scope, listed only by this project. A republish keeps the asset's current scope.")
			: LOCTEXT("PublishLevelMissingTip", "No local level pak. Export first."),
		FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Save"),
		FUIAction(
			FExecuteAction::CreateLambda([MapStem]() { LaunchForLevel(MapStem, /*bOrgScope=*/false); }),
			FCanExecuteAction::CreateLambda([bCanProject]() { return bCanProject; })));
	Menu.AddMenuEntry(
		LOCTEXT("PublishLevelOrg", "Publish level pak to organization"),
		bCanPublish
			? LOCTEXT("PublishLevelOrgTip", "Upload the level pak; a new level asset lands org-wide, listed by every project of the org (for a level several projects share). A republish keeps the asset's current scope.")
			: LOCTEXT("PublishLevelMissingTip", "No local level pak. Export first."),
		FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Save"),
		FUIAction(
			FExecuteAction::CreateLambda([MapStem]() { LaunchForLevel(MapStem, /*bOrgScope=*/true); }),
			FCanExecuteAction::CreateLambda([bCanPublish]() { return bCanPublish; })));
}

void FTurboTwinPakPublishLauncher::LaunchForStems(const TArray<FString>& PakStems, const FString& PakDirOverride, const FString& ScopeOverride)
{
	const FString PakDir = PakDirOverride.IsEmpty()
		? GetDefault<UTurboTwinSettings>()->GetPakDirectory()
		: PakDirOverride;

	// Validate every stem up front — the launcher hard-requires .mount and
	// resolves the target asset from the .asset.json lineage, so failing here
	// beats a subprocess error with no output. A batch drops bad stems with a
	// warning toast rather than refusing the whole run.
	TArray<FString> Stems;
	TArray<FString> Skipped;
	for (const FString& PakStem : PakStems)
	{
		if (PakStem.IsEmpty())
		{
			continue;
		}
		const bool bComplete = FPaths::FileExists(PakDir / PakStem + TEXT(".pak")) &&
			FPaths::FileExists(PakDir / PakStem + TEXT(".mount")) &&
			FPaths::FileExists(PakDir / PakStem + TEXT(".asset.json"));
		(bComplete ? Stems : Skipped).Add(PakStem);
	}
	if (Stems.Num() == 0)
	{
		PublishFailToast(Skipped.Num() > 0
			? FText::Format(
				LOCTEXT("PublishNothingValid", "Publish: nothing publishable — missing pak or sidecars for {0}. Export first."),
				FText::FromString(FString::Join(Skipped, TEXT(", "))))
			: LOCTEXT("PublishNothing", "Publish: nothing to publish."));
		return;
	}
	if (Skipped.Num() > 0)
	{
		PublishFailToast(FText::Format(
			LOCTEXT("PublishPartialSkip", "Publish: skipping {0} (missing pak or sidecars — re-export)."),
			FText::FromString(FString::Join(Skipped, TEXT(", ")))));
	}

	const FString LauncherExe = ResolveLauncherExe();
	if (!FPaths::FileExists(LauncherExe))
	{
		PublishFailToast(FText::Format(
			LOCTEXT("PublishNoLauncher", "Publish pak: launcher not found at {0}. Set Launcher Exe Path in TurboTwin Import settings."),
			FText::FromString(LauncherExe)));
		return;
	}

	// Stage every {Stem}.* into ONE scratch dir and run package-on-demand
	// once over it — the CLI uploads every pak in the directory it is given,
	// so a batch is its native shape (one subprocess, one login, one toast).
	const FString StageDir = FPaths::Combine(FPaths::ProjectIntermediateDir(), TEXT("TurboTwinPakPublish"),
		Stems.Num() == 1 ? Stems[0] : FString(TEXT("_batch")));
	IFileManager& FM = IFileManager::Get();
	FM.DeleteDirectory(*StageDir, /*RequireExists=*/false, /*Tree=*/true);
	FM.MakeDirectory(*StageDir, /*Tree=*/true);
	for (const FString& PakStem : Stems)
	{
		TArray<FString> SidecarNames;
		FM.FindFiles(SidecarNames, *(PakDir / PakStem + TEXT(".*")), /*Files=*/true, /*Directories=*/false);
		for (const FString& Name : SidecarNames)
		{
			if (FM.Copy(*(StageDir / Name), *(PakDir / Name)) != COPY_OK)
			{
				PublishFailToast(FText::Format(
					LOCTEXT("PublishStageFail", "Publish pak: could not stage {0} (file locked?)."),
					FText::FromString(Name)));
				return;
			}
		}
	}

	// The notification/result surface below names ONE thing; give batches a
	// count label ("7 paks") and singles their stem.
	const FString PakStem = Stems.Num() == 1
		? Stems[0]
		: FString::Printf(TEXT("%d paks"), Stems.Num());

	const UTurboTwinImportSettings* Settings = UTurboTwinImportSettings::Get();
	const FString AssetModule = FSpacetimeConnectionParams::GetAssetModuleName();
	// --scope is a REQUIRED CLI arg (clap exits 2 without it) even though a
	// republish with .asset.json lineage never consults it; it only matters
	// when the launcher mints a NEW asset for a lineage-less pak.
	const FString Scope = !ScopeOverride.IsEmpty() ? ScopeOverride
		: (Settings && !Settings->PublishScope.IsEmpty())
		? Settings->PublishScope
		: TEXT("turbotwin");
	FString Args = FString::Printf(TEXT("package-on-demand --asset-module %s --path \"%s\" --scope %s"),
		*AssetModule, *StageDir, *Scope);
	// Explicit setting wins; otherwise run as the launcher profile of the org this editor
	// authenticates as, never the CLI's "last webclient sign-in" default.
	FString Profile = Settings ? Settings->LauncherProfile : FString();
	if (Profile.IsEmpty())
	{
		Profile = FindLauncherProfileForOrg(GetDefault<UTurboTwinProjectSettings>()->WorkOSOrganizationId);
	}
	if (!Profile.IsEmpty())
	{
		// Top-level launcher flag: clap rejects it after the subcommand (exit 2).
		Args = FString::Printf(TEXT("--profile %s "), *Profile) + Args;
	}

	FNotificationInfo Info(FText::Format(
		LOCTEXT("PublishStart", "Publishing {0} to {1}..."),
		FText::FromString(PakStem), FText::FromString(AssetModule)));
	Info.bFireAndForget = false;
	Info.bUseThrobber = true;
	Info.FadeOutDuration = 0.5f;
	TSharedPtr<SNotificationItem> Notification = FSlateNotificationManager::Get().AddNotification(Info);
	if (Notification.IsValid())
	{
		Notification->SetCompletionState(SNotificationItem::CS_Pending);
	}
	TWeakPtr<SNotificationItem> WeakNotif = Notification;

	UE_LOG(LogTemp, Display, TEXT("[PakPublishLauncher] %s %s"), *LauncherExe, *Args);

	// From here the completion AsyncTask below ALWAYS runs (even a CreateProc failure
	// resolves with ReturnCode -1), so it is the single clear point for the indicator.
	SetActivePublishLabel(PakStem);

	// Version snapshot for the outcome report (see ReportPublishOutcome).
	const TOptional<TMap<FString, int32>> PreVersions = SnapshotPakVersions(Stems);

	Async(EAsyncExecution::Thread, [LauncherExe, Args, PakStem, AssetModule, WeakNotif, Stems, PreVersions]()
	{
		// No pipe: the launcher CLI prints nothing to a non-console stdout, so
		// the exit code is the entire result surface.
		FProcHandle Proc = FPlatformProcess::CreateProc(
			*LauncherExe, *Args, /*bLaunchDetached=*/false, /*bLaunchHidden=*/true,
			/*bLaunchReallyHidden=*/true, nullptr, 0, nullptr, nullptr);
		int32 ReturnCode = -1;
		if (Proc.IsValid())
		{
			FPlatformProcess::WaitForProc(Proc);
			FPlatformProcess::GetProcReturnCode(Proc, &ReturnCode);
			FPlatformProcess::CloseProc(Proc);
		}

		AsyncTask(ENamedThreads::GameThread, [PakStem, AssetModule, WeakNotif, ReturnCode, Stems, PreVersions]()
		{
			SetActivePublishLabel(FString());
			if (ReturnCode == 0 || ReturnCode == 3)
			{
				// Give the my_asset_version subscription a beat to apply the last
				// uploads, then report what actually changed per stem.
				FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda(
					[Stems, PreVersions](float) -> bool
					{
						ReportPublishOutcome(Stems, PreVersions);
						return false; // one-shot
					}), 3.0f);
			}
			TSharedPtr<SNotificationItem> N = WeakNotif.Pin();
			if (!N.IsValid())
			{
				return;
			}
			if (ReturnCode == 0)
			{
				N->SetText(FText::Format(
					LOCTEXT("PublishOk", "Published {0} — clients pick up the new version on next resolve."),
					FText::FromString(PakStem)));
				N->SetCompletionState(SNotificationItem::CS_Success);
			}
			else if (ReturnCode == 3) // EXIT_ALL_SKIPPED_NO_DIFF (package_unreal.rs)
			{
				N->SetText(FText::Format(
					LOCTEXT("PublishNoDiff", "No new version published — {0} identical to the current version (re-export after changing something)."),
					FText::FromString(PakStem)));
				N->SetCompletionState(SNotificationItem::CS_Fail);
			}
			else
			{
				// The most common nonzero on multi-org machines is the silent
				// wrong-profile connect timeout; name it so nobody burns an
				// afternoon on it again.
				N->SetText(FText::Format(
					LOCTEXT("PublishFail", "Publish {0} failed (exit {1}). Check the launcher is logged in, and on multi-org machines set Launcher Profile in TurboTwin Import settings to the profile owning {2}."),
					FText::FromString(PakStem), FText::AsNumber(ReturnCode), FText::FromString(AssetModule)));
				N->SetCompletionState(SNotificationItem::CS_Fail);
			}
			// Long dwell: the result text carries instructions (especially the
			// failure's profile hint), and the default expiry vanished it
			// before anyone finished reading. Failures linger longest.
			N->SetExpireDuration(ReturnCode == 0 ? 12.0f : 30.0f);
			N->SetFadeOutDuration(1.5f);
			N->ExpireAndFadeout();
		});
	});
}

FText FTurboTwinPakPublishLauncher::GetActivePublishLabel()
{
	FScopeLock Lock(&GActivePublishLabelCS);
	return GActivePublishLabel.IsEmpty() ? FText::GetEmpty() : FText::FromString(GActivePublishLabel);
}

#undef LOCTEXT_NAMESPACE
