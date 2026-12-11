// Copyright 2026 Arvikasoft.

#include "Widgets/SEditorAuthPanel.h"

#include "Editor.h"
#include "Auth/TurboTwinEditorAuthSubsystem.h"
#include "Framework/Notifications/NotificationManager.h"
#include "HAL/FileManager.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Paths.h"
#include "ProjectSettings/TurboTwinProjectSettings.h"
#include "STDBConnectionManager.h"
#include "Styling/AppStyle.h"
#include "TurboTwinConfigOverrides.h"
#include "UObject/Package.h"
#include "UObject/UnrealType.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Images/SThrobber.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "SEditorAuthPanel"

namespace
{
	// The section connection profiles carry, and the one the apply writes.
	static const TCHAR* TurboTwinSettingsSection = TEXT("/Script/TurboTwin.TurboTwinProjectSettings");

	// Profiles exported before the app/project settings split carry the
	// whole app section instead. Apply still reads them, limited to the project keys.
	static const TCHAR* LegacyTurboTwinSettingsSection = TEXT("/Script/TurboTwin.TurboTwinSettings");

	/** The profile section to read: the project section, else the legacy one, else null. */
	const FConfigSection* FindProfileSection(const FConfigFile& Ini)
	{
		if (const FConfigSection* Section = Ini.FindSection(TurboTwinSettingsSection))
		{
			return Section;
		}
		return Ini.FindSection(LegacyTurboTwinSettingsSection);
	}

	/** True when an ini key (with any leading array marker stripped) is a config property of the project settings. */
	bool IsProjectSettingsKey(const FName& Key)
	{
		FString Name = Key.ToString();
		Name.RemoveFromStart(TEXT("+"));
		Name.RemoveFromStart(TEXT("-"));
		Name.RemoveFromStart(TEXT("."));
		Name.RemoveFromStart(TEXT("!"));
		const FProperty* Property = UTurboTwinProjectSettings::StaticClass()->FindPropertyByName(*Name);
		return Property && Property->HasAnyPropertyFlags(CPF_Config);
	}

	// TurboTwin brand accent (the webclient's industrial orange, same constant the
	// plugin uses for relationship-outgoing lines). Marks the active profile.
	// Per-user record of the last applied/exported profile, so profiles sharing an
	// org/project (one exported from another) do not all show as active.
	static const TCHAR* LastProfileSection = TEXT("TurboTwin.ConnectionProfiles");
	static const TCHAR* LastProfileKey = TEXT("LastProfile");

	const FLinearColor TurboTwinAccent = FLinearColor(FColor::FromHex(TEXT("e07012FF")));

	/** {ProjectDir}/Config/TurboTwinProfiles — the committed Import/Export inis. */
	FString ProfilesDirectory()
	{
		return FPaths::Combine(FPaths::ProjectConfigDir(), TEXT("TurboTwinProfiles"));
	}

	/** True when any config property of the live settings differs from the profile's saved snapshot. */
	bool DiffersFromLiveSettings(const UTurboTwinProjectSettings* Saved)
	{
		const UTurboTwinProjectSettings* Live = GetDefault<UTurboTwinProjectSettings>();
		if (!Saved || !Live) { return false; }
		for (TFieldIterator<FProperty> It(UTurboTwinProjectSettings::StaticClass()); It; ++It)
		{
			if (!It->HasAnyPropertyFlags(CPF_Config) || It->Identical_InContainer(Live, Saved))
			{
				continue;
			}
			// Ini text rounds floats/vectors, so compare as text before calling it
			// a change, otherwise Save would never hide after saving.
			FString LiveText, SavedText;
			It->ExportText_InContainer(0, LiveText, Live, nullptr, nullptr, PPF_None);
			It->ExportText_InContainer(0, SavedText, Saved, nullptr, nullptr, PPF_None);
			if (LiveText != SavedText)
			{
				return true;
			}
		}
		return false;
	}
}

void SEditorAuthPanel::Construct(const FArguments& InArgs)
{
	ScanConnectionProfiles();
	const auto StateIs = [this](ETurboTwinEditorAuthState Query) -> bool
	{
		const UTurboTwinEditorAuthSubsystem* Subsystem = GetSubsystem();
		return Subsystem && Subsystem->GetState() == Query;
	};

	// The editor's PrimaryButton shape, retinted to the TurboTwin accent orange.
	AccentButtonStyle = FAppStyle::Get().GetWidgetStyle<FButtonStyle>("PrimaryButton");
	AccentButtonStyle.Normal.TintColor = TurboTwinAccent;
	AccentButtonStyle.Hovered.TintColor = TurboTwinAccent * 1.25f;
	AccentButtonStyle.Pressed.TintColor = TurboTwinAccent * 0.8f;

	// Label + live value row for the Connection section (left-aligned form look,
	// matching SImportConfigPanel rather than a centered text blob).
	const auto MakeInfoRow = [](const FText& Label, TFunction<FString()> Value) -> TSharedRef<SWidget>
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)
			[
				SNew(SBox)
				.WidthOverride(110.0f)
				[
					SNew(STextBlock)
					.Font(FAppStyle::GetFontStyle("SmallFont"))
					.ColorAndOpacity(FSlateColor::UseSubduedForeground())
					.Text(Label)
				]
			]
			+ SHorizontalBox::Slot().FillWidth(1.0f)
			[
				SNew(STextBlock)
				.Text_Lambda([Value]() { return FText::FromString(Value()); })
			];
	};

	ProfileRowsBox = SNew(SVerticalBox);
	RebuildProfileRows();

	ChildSlot
	[
		// Vertical scrollbox so the panel stays reachable in a short window; the
		// FillSize slot keeps the content vertically centered when there is room.
		SNew(SScrollBox)
		.Orientation(Orient_Vertical)

		+ SScrollBox::Slot()
		.FillSize(1.0f)
		[
		SNew(SBox)
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		.MinDesiredWidth(380.0f)
		[
			SNew(SVerticalBox)

			// --- Connection section (house style: GroupBorder + BoldFont header) ---
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(8.0f, 4.0f))
			[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
			.Padding(FMargin(8.0f))
			[
			SNew(SVerticalBox)

			+ SVerticalBox::Slot().AutoHeight().Padding(4, 0, 4, 6)
			[
				SNew(STextBlock)
				.Font(FAppStyle::GetFontStyle("BoldFont"))
				.Text(LOCTEXT("ConnectionHeader", "Connection"))
			]

			// Context: org / project / module / server — label/value rows, live from config.
			+ SVerticalBox::Slot().AutoHeight().Padding(4, 2)
			[
				MakeInfoRow(LOCTEXT("OrgLabel", "Organization"), []() { return TurboTwinConfig::GetOrganizationName(); })
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(4, 2)
			[
				MakeInfoRow(LOCTEXT("ProjectLabel", "Project"), []()
				{
					const FString Project = TurboTwinConfig::GetProjectName();
					return Project.IsEmpty() ? FString(TEXT("(none, set DefaultProjectName)")) : Project;
				})
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(4, 2)
			[
				MakeInfoRow(LOCTEXT("AssetModuleLabel", "Asset module"), []() { return FSpacetimeConnectionParams::GetAssetModuleName(); })
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(4, 2)
			[
				MakeInfoRow(LOCTEXT("ServerLabel", "Server"), []()
				{
					return UTurboTwinProjectSettings::Get() ? UTurboTwinProjectSettings::Get()->DefaultServerURL : FString(TEXT("?"));
				})
			]

			// Status line (state machine message) — red on Error.
			+ SVerticalBox::Slot().AutoHeight().Padding(4, 8, 4, 4)
			[
				SNew(STextBlock)
				.AutoWrapText(true)
				.ColorAndOpacity_Lambda([StateIs]()
				{
					return StateIs(ETurboTwinEditorAuthState::Error)
						? FSlateColor(FLinearColor::Red) : FSlateColor::UseForeground();
				})
				.Text_Lambda([this]()
				{
					const UTurboTwinEditorAuthSubsystem* Subsystem = GetSubsystem();
					if (!Subsystem) { return LOCTEXT("NoSubsystem", "Auth subsystem unavailable"); }
					if (Subsystem->GetState() == ETurboTwinEditorAuthState::LoggedOut && Subsystem->GetStatusMessage().IsEmpty())
					{
						return LOCTEXT("Idle", "Not connected. Sign in to browse the asset store.");
					}
					return FText::FromString(Subsystem->GetStatusMessage());
				})
			]

			// Identity when connected — secondary detail, small + subdued.
			+ SVerticalBox::Slot().AutoHeight().Padding(4, 0, 4, 4)
			[
				SNew(STextBlock)
				.Font(FAppStyle::GetFontStyle("SmallFont"))
				.ColorAndOpacity(FSlateColor::UseSubduedForeground())
				.Visibility_Lambda([StateIs]()
				{
					return StateIs(ETurboTwinEditorAuthState::Connected) ? EVisibility::Visible : EVisibility::Collapsed;
				})
				.Text_Lambda([this]()
				{
					const UTurboTwinEditorAuthSubsystem* Subsystem = GetSubsystem();
					return FText::Format(LOCTEXT("IdentityFmt", "Identity: {0}"),
						FText::FromString(Subsystem ? Subsystem->GetConnectedIdentityHex() : FString()));
				})
			]

			// Busy throbber (Authenticating / Connecting).
			+ SVerticalBox::Slot().AutoHeight().Padding(4).HAlign(HAlign_Left)
			[
				SNew(SThrobber)
				.Visibility_Lambda([StateIs]()
				{
					return (StateIs(ETurboTwinEditorAuthState::Authenticating) || StateIs(ETurboTwinEditorAuthState::Connecting))
						? EVisibility::Visible : EVisibility::Collapsed;
				})
			]

			// Buttons — one row; visibility per state.
			+ SVerticalBox::Slot().AutoHeight().Padding(4, 8, 4, 4).HAlign(HAlign_Left)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)
				[
					SNew(SButton)
					.ButtonStyle(&AccentButtonStyle)
					.Text(LOCTEXT("Login", "Sign in"))
					.OnClicked(this, &SEditorAuthPanel::OnLoginClicked)
					.Visibility_Lambda([StateIs]()
					{
						return StateIs(ETurboTwinEditorAuthState::LoggedOut) ? EVisibility::Visible : EVisibility::Collapsed;
					})
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0)
				[
					SNew(SButton)
					.Text(LOCTEXT("Retry", "Retry"))
					.OnClicked(this, &SEditorAuthPanel::OnRetryClicked)
					.Visibility_Lambda([StateIs]()
					{
						return StateIs(ETurboTwinEditorAuthState::Error) ? EVisibility::Visible : EVisibility::Collapsed;
					})
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0)
				[
					SNew(SButton)
					.Text(LOCTEXT("Disconnect", "Disconnect"))
					.OnClicked(this, &SEditorAuthPanel::OnDisconnectClicked)
					.Visibility_Lambda([StateIs]()
					{
						return StateIs(ETurboTwinEditorAuthState::Connected) ? EVisibility::Visible : EVisibility::Collapsed;
					})
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0)
				[
					SNew(SButton)
					.Text(LOCTEXT("Logout", "Sign out"))
					.OnClicked(this, &SEditorAuthPanel::OnLogoutClicked)
					.Visibility_Lambda([StateIs]()
					{
						return (StateIs(ETurboTwinEditorAuthState::Connected) || StateIs(ETurboTwinEditorAuthState::Error))
							? EVisibility::Visible : EVisibility::Collapsed;
					})
				]
			]
			]
			]

			// --- Connection profiles section — the committed inis under
			// Config/TurboTwinProfiles/ (Project Settings > Plugins > TurboTwin Project >
			// Export writes compatible files). Apply loads one into the live config
			// + DefaultGame.ini and disconnects, so switching deployment targets is
			// two clicks: Apply, Sign in. The export row saves the CURRENT settings
			// as a profile (creating Config/TurboTwinProfiles on first use), so the
			// section is always visible.
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(8.0f, 4.0f))
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
				.Padding(FMargin(8.0f))
				[
					SNew(SVerticalBox)

					+ SVerticalBox::Slot().AutoHeight().Padding(4, 0, 4, 2)
					[
						SNew(STextBlock)
						.Font(FAppStyle::GetFontStyle("BoldFont"))
						.Text(LOCTEXT("ProfilesHeader", "Connection Profiles"))
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(4, 0, 4, 6)
					[
						SNew(STextBlock)
						.AutoWrapText(true)
						.Font(FAppStyle::GetFontStyle("SmallFont"))
						.ColorAndOpacity(FSlateColor::UseSubduedForeground())
						.Text(LOCTEXT("ProfilesHint", "From Config/TurboTwinProfiles. Apply, then sign in to connect."))
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(4, 0)
					[
						ProfileRowsBox.ToSharedRef()
					]

					// Export row: save the current settings as a (new or replaced) profile.
					+ SVerticalBox::Slot().AutoHeight().Padding(4, 8, 4, 0)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(0, 0, 8, 0)
						[
							SAssignNew(ExportNameBox, SEditableTextBox)
							.HintText(LOCTEXT("ExportNameHint", "Profile name"))
							.OnTextCommitted_Lambda([this](const FText&, ETextCommit::Type CommitType)
							{
								if (CommitType == ETextCommit::OnEnter) { OnExportProfileClicked(); }
							})
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[
							SNew(SButton)
							.Text(LOCTEXT("ExportProfile", "Export"))
							.ToolTipText(LOCTEXT("ExportProfileTip", "Save the current TurboTwin settings as this profile (replaces an existing profile of the same name)."))
							.OnClicked(this, &SEditorAuthPanel::OnExportProfileClicked)
						]
					]
				]
			]
		]
		]
	];
}

void SEditorAuthPanel::RebuildProfileRows()
{
	ProfileRowsBox->ClearChildren();

	// One row per connection profile ini (imperative because Slate's declarative
	// syntax cannot loop). The active check is live so it follows an apply.
	for (const FConnectionProfile& Profile : Profiles)
	{
		const auto IsActive = [this, Name = Profile.Name]()
		{
			return GetActiveProfileName() == Name;
		};
		// List-row look: each profile in its own panel-brush border.
		ProfileRowsBox->AddSlot().AutoHeight().Padding(0, 1)
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush("Brushes.Panel"))
			.Padding(FMargin(8.0f, 4.0f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(0, 0, 12, 0)
				[
					SNew(STextBlock)
					.Text_Lambda([Profile, IsActive]()
					{
						return FText::FromString(IsActive() ? Profile.Name + TEXT("  (active)") : Profile.Name);
					})
					.ColorAndOpacity_Lambda([IsActive]()
					{
						return IsActive() ? FSlateColor(TurboTwinAccent) : FSlateColor::UseForeground();
					})
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 4, 0)
				[
					SNew(SButton)
					.ButtonStyle(&AccentButtonStyle)
					.Text(LOCTEXT("SaveProfile", "Save"))
					.ToolTipText(LOCTEXT("SaveProfileTip", "The current TurboTwin settings differ from this profile. Overwrite the profile ini with them."))
					.OnClicked_Lambda([this, Name = Profile.Name]()
					{
						WriteCurrentSettingsToProfile(Name);
						return FReply::Handled();
					})
					.Visibility_Lambda([IsActive, Saved = Profile.Saved.Get()]()
					{
						return IsActive() && DiffersFromLiveSettings(Saved) ? EVisibility::Visible : EVisibility::Collapsed;
					})
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SButton)
					.Text(LOCTEXT("ApplyProfile", "Apply"))
					.ToolTipText(LOCTEXT("ApplyProfileTip", "Load this profile into the project settings (like Project Settings > Import) and disconnect."))
					.OnClicked(this, &SEditorAuthPanel::OnApplyProfileClicked, Profile)
				]
			]
		];
	}
}

FString SEditorAuthPanel::GetActiveProfileName() const
{
	FString Last;
	GConfig->GetString(LastProfileSection, LastProfileKey, Last, GEditorPerProjectIni);

	const FConnectionProfile* FirstMatch = nullptr;
	for (const FConnectionProfile& Profile : Profiles)
	{
		if (Profile.OrganizationName != TurboTwinConfig::GetOrganizationName()
			|| Profile.ProjectName != TurboTwinConfig::GetProjectName())
		{
			continue;
		}
		if (Profile.Name == Last) { return Last; }
		if (!FirstMatch) { FirstMatch = &Profile; }
	}
	return FirstMatch ? FirstMatch->Name : FString();
}

void SEditorAuthPanel::SetLastProfileName(const FString& Name)
{
	GConfig->SetString(LastProfileSection, LastProfileKey, *Name, GEditorPerProjectIni);
}

FReply SEditorAuthPanel::OnExportProfileClicked()
{
	const FString RawName = ExportNameBox.IsValid() ? ExportNameBox->GetText().ToString().TrimStartAndEnd() : FString();
	const FString Name = FPaths::MakeValidFileName(RawName);
	if (Name.IsEmpty())
	{
		FNotificationInfo Info(LOCTEXT("ExportNoName", "Enter a profile name to export."));
		Info.ExpireDuration = 4.0f;
		FSlateNotificationManager::Get().AddNotification(Info).Get()->SetCompletionState(SNotificationItem::CS_Fail);
		return FReply::Handled();
	}

	WriteCurrentSettingsToProfile(Name);
	return FReply::Handled();
}

void SEditorAuthPanel::WriteCurrentSettingsToProfile(const FString& Name)
{
	IFileManager::Get().MakeDirectory(*ProfilesDirectory(), /*Tree=*/true);
	const FString ProfilePath = ProfilesDirectory() / Name + TEXT(".ini");
	const bool bReplaced = IFileManager::Get().FileExists(*ProfilePath);

	// Write the CURRENT TurboTwinSettings section into the profile file (the same
	// section Apply and Project Settings > Import read back).
	UTurboTwinProjectSettings* Settings = GetMutableDefault<UTurboTwinProjectSettings>();
	Settings->SaveConfig(CPF_Config, *ProfilePath);
	GConfig->Flush(false, ProfilePath);
	SetLastProfileName(Name);

	ScanConnectionProfiles();
	RebuildProfileRows();

	FNotificationInfo Info(FText::Format(
		bReplaced
			? LOCTEXT("ExportReplacedFmt", "Replaced profile '{0}' with the current settings.")
			: LOCTEXT("ExportCreatedFmt", "Exported current settings as profile '{0}'."),
		FText::FromString(Name)));
	Info.ExpireDuration = 4.0f;
	FSlateNotificationManager::Get().AddNotification(Info).Get()->SetCompletionState(SNotificationItem::CS_Success);
}

void SEditorAuthPanel::ScanConnectionProfiles()
{
	Profiles.Reset();

	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *(ProfilesDirectory() / TEXT("*.ini")), /*Files=*/true, /*Directories=*/false);
	Files.Sort();

	for (const FString& File : Files)
	{
		FConnectionProfile Profile;
		Profile.Name = FPaths::GetBaseFilename(File);
		Profile.Path = ProfilesDirectory() / File;

		FConfigFile Ini;
		Ini.Read(Profile.Path);
		if (const FConfigSection* Section = FindProfileSection(Ini))
		{
			if (const FConfigValue* Org = Section->Find(TEXT("DefaultOrganizationName"))) { Profile.OrganizationName = Org->GetValue(); }
			if (const FConfigValue* Proj = Section->Find(TEXT("DefaultProjectName"))) { Profile.ProjectName = Proj->GetValue(); }
		}

		// Snapshot = live settings with the profile's keys loaded on top (straight
		// from the file, bypassing GConfig's cache). Keys the profile lacks stay at
		// today's live value, matching what Apply would leave untouched.
		Profile.Saved.Reset(NewObject<UTurboTwinProjectSettings>(GetTransientPackage()));
		UObject::FLoadConfigParams LoadParams;
		LoadParams.OverrideFile = &Ini;
		Profile.Saved->LoadConfig(LoadParams);

		Profiles.Add(MoveTemp(Profile));
	}
}

FReply SEditorAuthPanel::OnApplyProfileClicked(FConnectionProfile Profile)
{
	FConfigFile Ini;
	Ini.Read(Profile.Path);

	const FConfigSection* Section = FindProfileSection(Ini);
	if (!Section)
	{
		FNotificationInfo Info(FText::Format(
			LOCTEXT("ProfileNoSectionFmt", "'{0}' has no [/Script/TurboTwin.TurboTwinProjectSettings] section."),
			FText::FromString(Profile.Name)));
		Info.ExpireDuration = 4.0f;
		FSlateNotificationManager::Get().AddNotification(Info).Get()->SetCompletionState(SNotificationItem::CS_Fail);
		return FReply::Handled();
	}

	// Apply every project key the profile carries into the in-memory GGameIni (what
	// TurboTwinConfig:: resolves from). A legacy whole-app profile also carries app
	// keys; those are skipped so applying it cannot touch the app settings.
	for (const TPair<FName, FConfigValue>& Pair : *Section)
	{
		if (IsProjectSettingsKey(Pair.Key))
		{
			GConfig->SetString(TurboTwinSettingsSection, *Pair.Key.ToString(), *Pair.Value.GetValue(), GGameIni);
		}
	}

	// ... refresh the settings CDO from the updated config and persist to
	// DefaultGame.ini — the same end state as Project Settings > Import.
	UTurboTwinProjectSettings* Settings = GetMutableDefault<UTurboTwinProjectSettings>();
	Settings->LoadConfig();
	Settings->TryUpdateDefaultConfigFile();
	SetLastProfileName(Profile.Name);

	// Snapshots fill keys a profile lacks from the live settings; re-take them now
	// the live settings changed so the Save check stays accurate.
	ScanConnectionProfiles();
	RebuildProfileRows();

	// A live session keeps its old target; drop it so the next sign-in connects
	// with the new settings.
	if (UTurboTwinEditorAuthSubsystem* Subsystem = GetSubsystem())
	{
		if (Subsystem->GetState() == ETurboTwinEditorAuthState::Connected)
		{
			Subsystem->Disconnect();
		}
	}

	FNotificationInfo Info(FText::Format(
		LOCTEXT("ProfileAppliedFmt", "Applied '{0}'. Sign in to connect with the new settings."),
		FText::FromString(Profile.Name)));
	Info.ExpireDuration = 4.0f;
	FSlateNotificationManager::Get().AddNotification(Info).Get()->SetCompletionState(SNotificationItem::CS_Success);
	return FReply::Handled();
}

UTurboTwinEditorAuthSubsystem* SEditorAuthPanel::GetSubsystem() const
{
	return GEditor ? GEditor->GetEditorSubsystem<UTurboTwinEditorAuthSubsystem>() : nullptr;
}

FReply SEditorAuthPanel::OnLoginClicked()
{
	if (UTurboTwinEditorAuthSubsystem* Subsystem = GetSubsystem()) { Subsystem->LoginAndConnect(); }
	return FReply::Handled();
}

FReply SEditorAuthPanel::OnRetryClicked()
{
	if (UTurboTwinEditorAuthSubsystem* Subsystem = GetSubsystem()) { Subsystem->LoginAndConnect(); }
	return FReply::Handled();
}

FReply SEditorAuthPanel::OnDisconnectClicked()
{
	if (UTurboTwinEditorAuthSubsystem* Subsystem = GetSubsystem()) { Subsystem->Disconnect(); }
	return FReply::Handled();
}

FReply SEditorAuthPanel::OnLogoutClicked()
{
	if (UTurboTwinEditorAuthSubsystem* Subsystem = GetSubsystem()) { Subsystem->Logout(); }
	return FReply::Handled();
}

#undef LOCTEXT_NAMESPACE
