// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class IDetailsView;

/**
 * @brief Import tab content for the TurboTwin Editor tab (Task 3): a details view over
 * the single team-shared `UTurboTwinImportSettings` CDO, plus an explicit Save button
 * (`TryUpdateDefaultConfigFile()`) and a one-line hint. Pure Slate — no UCLASS.
 *
 * Uses the engine-canonical `FPropertyEditorModule::CreateDetailView` recipe
 * (SInterchangePipelineConfigurationDialog.cpp:643-655): `bAllowSearch = true`,
 * `NameAreaSettings = HideNameArea`, then `SetObject()` on the settings CDO. Saving is
 * USER-initiated only — nothing here writes `DefaultEditor.ini` implicitly.
 */
class TURBOTWINEDITOR_API SImportConfigPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SImportConfigPanel) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

private:
	FReply HandleSaveClicked();

	TSharedPtr<IDetailsView> _DetailsView;
};
