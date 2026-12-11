// Copyright 2026 Arvikasoft.

#include "Widgets/SImportConfigPanel.h"

#include "Import/TurboTwinImportSettings.h"

#include "DetailsViewArgs.h"
#include "IDetailsView.h"
#include "PropertyEditorModule.h"

#include "Framework/Notifications/NotificationManager.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Text/STextBlock.h"
#include "Styling/AppStyle.h"

#define LOCTEXT_NAMESPACE "SImportConfigPanel"

void SImportConfigPanel::Construct(const FArguments& InArgs)
{
	// Canonical details-view recipe (SInterchangePipelineConfigurationDialog.cpp:643-655).
	FPropertyEditorModule& PropertyEditorModule = FModuleManager::GetModuleChecked<FPropertyEditorModule>("PropertyEditor");
	FDetailsViewArgs DetailsViewArgs;
	DetailsViewArgs.bAllowSearch = true;
	DetailsViewArgs.NameAreaSettings = FDetailsViewArgs::HideNameArea;
	_DetailsView = PropertyEditorModule.CreateDetailView(DetailsViewArgs);
	_DetailsView->SetObject(UTurboTwinImportSettings::Get());

	ChildSlot
	[
		SNew(SVerticalBox)

		// Settings details view.
		+ SVerticalBox::Slot()
		.FillHeight(1.0f)
		[
			_DetailsView.ToSharedRef()
		]

		// Bottom row: Save button + hint.
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(FMargin(8.0f, 4.0f))
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
			.Padding(FMargin(8.0f))
			[
				SNew(SVerticalBox)

				+ SVerticalBox::Slot()
				.AutoHeight()
				.HAlign(HAlign_Left)
				[
					SNew(SButton)
					.Text(LOCTEXT("Save", "Save"))
					.ToolTipText(LOCTEXT("SaveTooltip", "Write these settings to Config/DefaultEditor.ini for the whole team."))
					.OnClicked(this, &SImportConfigPanel::HandleSaveClicked)
				]

				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(FMargin(0.0f, 4.0f, 0.0f, 0.0f))
				[
					SNew(STextBlock)
					.AutoWrapText(true)
					.Font(FAppStyle::GetFontStyle("SmallFont"))
					.ColorAndOpacity(FSlateColor::UseSubduedForeground())
					.Text(LOCTEXT("Hint", "Settings apply to Download/Sync All imports and save to DefaultEditor.ini for the team."))
				]
			]
		]
	];
}

FReply SImportConfigPanel::HandleSaveClicked()
{
	if (UTurboTwinImportSettings* Settings = UTurboTwinImportSettings::Get())
	{
		Settings->TryUpdateDefaultConfigFile();

		FNotificationInfo Info(LOCTEXT("Saved", "TurboTwin Import settings saved to DefaultEditor.ini"));
		Info.ExpireDuration = 4.0f;
		FSlateNotificationManager::Get().AddNotification(Info).Get()->SetCompletionState(SNotificationItem::CS_Success);
	}

	return FReply::Handled();
}

#undef LOCTEXT_NAMESPACE
