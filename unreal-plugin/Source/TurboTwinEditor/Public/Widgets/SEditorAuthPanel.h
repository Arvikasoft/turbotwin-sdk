// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Styling/SlateTypes.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SCompoundWidget.h"

class UTurboTwinEditorAuthSubsystem;
class UTurboTwinProjectSettings;

/**
 * @brief Auth tab content for the TurboTwin Editor tab: editor-time login +
 * asset-module connection status. Pure Slate; state lives in
 * UTurboTwinEditorAuthSubsystem.
 */
class TURBOTWINEDITOR_API SEditorAuthPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SEditorAuthPanel) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

private:
	UTurboTwinEditorAuthSubsystem* GetSubsystem() const;

	FReply OnLoginClicked();
	FReply OnDisconnectClicked();
	FReply OnLogoutClicked();
	FReply OnRetryClicked();

	/**
	 * A connection profile ini found in {ProjectDir}/Config/TurboTwinProfiles/.
	 * These are the committed Import/Export files (e.g. exported from Project
	 * Settings > Plugins > TurboTwin); Org/Project are cached here so the row
	 * can show which profile matches the currently configured target.
	 */
	struct FConnectionProfile
	{
		FString Name;
		FString Path;
		FString OrganizationName;
		FString ProjectName;
		/** The profile's saved values loaded onto a transient settings object, so
		 *  the active row can show Save when the live settings differ. */
		TStrongObjectPtr<UTurboTwinProjectSettings> Saved;
	};

	/** Scan {ProjectDir}/Config/TurboTwinProfiles (*.ini) into Profiles. */
	void ScanConnectionProfiles();

	/** Refill ProfileRowsBox from Profiles (initial build and after an export). */
	void RebuildProfileRows();

	/** Export the CURRENT TurboTwin settings section into
	 *  Config/TurboTwinProfiles/{name}.ini (creating the folder, replacing an
	 *  existing profile of the same name), then rescan the list. */
	FReply OnExportProfileClicked();

	/** Write the CURRENT TurboTwin settings to Config/TurboTwinProfiles/{Name}.ini
	 *  and rescan. Shared by Export and the active row's Save. */
	void WriteCurrentSettingsToProfile(const FString& Name);

	/** Apply a profile: write its TurboTwinSettings section into the live config
	 *  and DefaultGame.ini (same effect as Project Settings > Import), then
	 *  disconnect so the next sign-in targets the new settings. */
	FReply OnApplyProfileClicked(FConnectionProfile Profile);

	/** The one active profile: the last applied/exported one while it still
	 *  matches the live org/project, else the first profile that matches. */
	FString GetActiveProfileName() const;

	/** Remember Name as the last applied/exported profile (per-user editor ini). */
	static void SetLastProfileName(const FString& Name);

	TArray<FConnectionProfile> Profiles;

	/** The profile list rows; rebuilt in place after an export. */
	TSharedPtr<class SVerticalBox> ProfileRowsBox;

	/** Name input for the export row. */
	TSharedPtr<class SEditableTextBox> ExportNameBox;

	/** PrimaryButton retinted to the TurboTwin accent orange (Sign in). Must
	 *  outlive the widgets referencing it, hence a member. */
	FButtonStyle AccentButtonStyle;
};
