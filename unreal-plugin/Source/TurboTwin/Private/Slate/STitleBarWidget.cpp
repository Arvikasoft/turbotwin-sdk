// Copyright 2026 Arvikasoft.

#include "Slate/STitleBarWidget.h"
#include "Styles/CustomSlateStyles.h"
#include "Styles/TurboTwinIcons.h"
#include "Styling/CoreStyle.h"
#include "Styling/AppStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Text/STextBlock.h"
#include "SlateOptMacros.h"

BEGIN_SLATE_FUNCTION_BUILD_OPTIMIZATION
void STitleBarWidget::Construct(const FArguments& InArgs)
{
	_bShowCloseButton = InArgs._bShowCloseButton;
	_OnCloseClicked = InArgs._OnCloseClicked;

	ChildSlot
	[
		// Root: Border with title bar background color (dark blue)
		SNew(SBorder)
		.Padding(CustomSlateStyles::_TitleBarPadding)
		.BorderBackgroundColor(CustomSlateStyles::_TitleBarBackgroundColor)
		.BorderImage(&CustomSlateStyles::_TitleBarBackgroundBrush())
		[
			SNew(SHorizontalBox)

			// Title text (fills available space)
			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			.VAlign(VAlign_Center)
			.Padding(InArgs._TitleTextPadding)
			[
				SAssignNew(_CaptionText, STextBlock)
				.Text(InArgs._TitleText)
				.Font(CustomSlateStyles::_LabelFont12())
				.Justification(ETextJustify::Center)
				.ColorAndOpacity(FSlateColor(FLinearColor::White))
			]

			// Close button (auto width, right aligned)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(FMargin(0.0f, 0.0f, 5.0f, 0.0f))
			[
				SAssignNew(_CloseButton, SButton)
				.ButtonStyle(&FAppStyle::Get().GetWidgetStyle<FButtonStyle>("SimpleButton"))
				.OnClicked(this, &STitleBarWidget::HandleCloseButtonClicked)
				.ToolTipText(FText::FromString(TEXT("Close")))
				.Visibility(InArgs._bShowCloseButton ? EVisibility::Visible : EVisibility::Collapsed)
				[
					SNew(SImage)
					.Image(TurboTwinIcons::Action::Remove())
					.DesiredSizeOverride(FVector2D(12.0f, 12.0f))
					.ColorAndOpacity(FSlateColor(FLinearColor::White))
				]
			]
		]
	];
}
END_SLATE_FUNCTION_BUILD_OPTIMIZATION

void STitleBarWidget::SetTitleText(const FText& InText)
{
	if (_CaptionText.IsValid())
	{
		_CaptionText->SetText(InText);
	}
}

void STitleBarWidget::SetCloseButtonVisibility(bool bVisible)
{
	_bShowCloseButton = bVisible;
	if (_CloseButton.IsValid())
	{
		_CloseButton->SetVisibility(bVisible ? EVisibility::Visible : EVisibility::Collapsed);
	}
}

FReply STitleBarWidget::HandleCloseButtonClicked()
{
	_OnCloseClicked.ExecuteIfBound();
	return FReply::Handled();
}
