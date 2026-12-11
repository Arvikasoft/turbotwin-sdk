// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class SWidgetSwitcher;

/**
 * @brief Content of the TurboTwin editor tab: a tab row (Auth, Assets, Import) over a switcher.
 *
 * Only the editor module builds it. Models, twins and the log are not here: those
 * widgets read the runtime session, which exists only while the game runs.
 */
class TURBOTWIN_API SAllDesignTimeWidget : public SCompoundWidget
{
public:
	/** Tab indices, in the order of the tab row and of the switcher slots. */
	static constexpr int32 TabAuth = 0;
	static constexpr int32 TabAssets = 1;
	static constexpr int32 TabImport = 2;

	SLATE_BEGIN_ARGS(SAllDesignTimeWidget)
		: _ActiveTabIndex(TabAuth)
	{}
		SLATE_ARGUMENT(int32, ActiveTabIndex)
		SLATE_NAMED_SLOT(FArguments, AuthContent)
		SLATE_NAMED_SLOT(FArguments, AssetsContent)
		SLATE_NAMED_SLOT(FArguments, ImportContent)
	SLATE_END_ARGS()

	/** Constructs this widget with InArgs */
	void Construct(const FArguments& InArgs);

	/** Show one of the tabs (TabAuth, TabAssets, TabImport). */
	void SetActiveTab(int32 TabIndex);

private:
	TSharedPtr<SWidgetSwitcher> _WidgetSwitcher;
	int32 _ActiveTabIndex = TabAuth;
};
