// Copyright 2026 Arvikasoft.

#include "Slate/SAllDesignTimeWidget.h"
#include "Styles/CustomSlateStyles.h"
#include "Styling/AppStyle.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"
#include "SlateOptMacros.h"

BEGIN_SLATE_FUNCTION_BUILD_OPTIMIZATION
void SAllDesignTimeWidget::Construct(const FArguments& InArgs)
{
	_ActiveTabIndex = FMath::Clamp(InArgs._ActiveTabIndex, TabAuth, TabImport);

	// One flat tab button. The label of the active tab reads in the TurboTwin accent orange.
	const auto MakeTabButton = [this](const TCHAR* Label, int32 TabIndex) -> TSharedRef<SButton>
	{
		return SNew(SButton)
			.ButtonStyle(FAppStyle::Get(), "FlatButton")
			.OnClicked_Lambda([this, TabIndex]()
			{
				SetActiveTab(TabIndex);
				return FReply::Handled();
			})
			[
				SNew(STextBlock)
				.Text(FText::FromString(Label))
				.Font(FAppStyle::GetFontStyle("SmallFont"))
				.ColorAndOpacity(TAttribute<FSlateColor>::CreateLambda([this, TabIndex]()
				{
					return _ActiveTabIndex == TabIndex
						? FSlateColor(CustomSlateStyles::_Orange)
						: FSlateColor(FLinearColor::White);
				}))
			];
	};
	const FMargin TabPadding(0.0f, 0.0f, 2.0f, 0.0f);

	ChildSlot
	[
		SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush("ToolPanel.DarkGroupBorder"))
		.Padding(FMargin(2.0f))
		[
			SNew(SVerticalBox)
			.Visibility(EVisibility::SelfHitTestInvisible)

			// Tab buttons row
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(FMargin(0.0f, 0.0f, 0.0f, 2.0f))
			[
				SNew(SHorizontalBox)
				.Visibility(EVisibility::SelfHitTestInvisible)
				+ SHorizontalBox::Slot().AutoWidth().Padding(TabPadding)
				[
					MakeTabButton(TEXT("Auth"), TabAuth)
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(TabPadding)
				[
					MakeTabButton(TEXT("Assets"), TabAssets)
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(TabPadding)
				[
					MakeTabButton(TEXT("Import"), TabImport)
				]
			]

			// Content area with widget switcher. The horizontal scrollbox keeps every
			// tab's toolbar and row buttons reachable when the panel is narrow: the
			// FillSize slot fills the full width when there is room and scrolls when
			// the content's desired width exceeds it. Vertical scrolling is per page.
			+ SVerticalBox::Slot()
			.FillHeight(1.0f)
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
				.Padding(FMargin(2.0f))
				[
					SNew(SScrollBox)
					.Orientation(Orient_Horizontal)

					+ SScrollBox::Slot()
					.FillSize(1.0f)
					[
						// Slot order is the tab index order: TabAuth, TabAssets, TabImport.
						SAssignNew(_WidgetSwitcher, SWidgetSwitcher)
						.WidgetIndex(_ActiveTabIndex)

						+ SWidgetSwitcher::Slot()
						[
							InArgs._AuthContent.Widget
						]

						+ SWidgetSwitcher::Slot()
						[
							InArgs._AssetsContent.Widget
						]

						+ SWidgetSwitcher::Slot()
						[
							InArgs._ImportContent.Widget
						]
					]
				]
			]
		]
	];
}
END_SLATE_FUNCTION_BUILD_OPTIMIZATION

void SAllDesignTimeWidget::SetActiveTab(int32 TabIndex)
{
	_ActiveTabIndex = FMath::Clamp(TabIndex, TabAuth, TabImport);
	if (_WidgetSwitcher.IsValid())
	{
		_WidgetSwitcher->SetActiveWidgetIndex(_ActiveTabIndex);
	}
}
