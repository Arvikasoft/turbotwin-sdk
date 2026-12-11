// Copyright 2026 Arvikasoft.


#include "Widgets/TwinPropertiesButtonsWidget.h"
#include "Widgets/TwinListButtonsWidget.h"
#include "Styles/CustomSlateStyles.h"
#include "Styles/TurboTwinIcons.h"

UTwinPropertiesButtonsWidget::UTwinPropertiesButtonsWidget()
{
}

void UTwinPropertiesButtonsWidget::SetToolUseMode(bool ToolUseMode)
{
	bForToolUse = ToolUseMode;
	if (_BackButton && _CloseButton)
	{
		if (ToolUseMode)
		{
			_BackButton->SetVisibility(EVisibility::Collapsed);
			_CloseButton->SetVisibility(EVisibility::Visible);
		}
		else
		{
			_BackButton->SetVisibility(EVisibility::Visible);
			_CloseButton->SetVisibility(EVisibility::Collapsed);
		}
	}
}

void UTwinPropertiesButtonsWidget::SetSaveButtonVisible(bool bVisible)
{
	if (_SaveButton)
	{
		_SaveButton->SetVisibility(bVisible ? EVisibility::Visible : EVisibility::Collapsed);
	}
}

TSharedRef<SWidget> UTwinPropertiesButtonsWidget::RebuildWidget()
{
	_Widget = SNew(SBox)
		.Padding(CustomSlateStyles::_Padding2)
		[
			SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				[
					SAssignNew(_BackButton, SButton)
						.Visibility(bForToolUse ? EVisibility::Collapsed : EVisibility::Visible)
						.ToolTipText(FText::FromString(TEXT("Go back to twin list")))
						.OnClicked_Lambda([this]()
							{
								OnBackCloseButtonClicked.Broadcast();
								return FReply::Handled();
							})
						.ButtonStyle(&FAppStyle::Get().GetWidgetStyle<FButtonStyle>("SimpleButton"))
						[
							SNew(SBox)
								[
									SNew(SBox)
										.HAlign(HAlign_Center)
										.VAlign(VAlign_Center)
										[
											SNew(SImage)
												.Image(TurboTwinIcons::Action::Back())
												.DesiredSizeOverride(FVector2D(12.0, 12.0)) // the old Brush_ asset's size
										]
								]
						]
				]
				+ SHorizontalBox::Slot()
				.VAlign(VAlign_Center)
				.HAlign(HAlign_Center)
				.Padding(CustomSlateStyles::_Padding2)
				.FillWidth(1.f)
				[
					SNew(STextBlock)
						.Text(FText::FromString(TEXT("Twin Properties")))
						.Font(CustomSlateStyles::_LabelFont8())
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				[
					SAssignNew(_CopyFromButton, SButton)
						.ToolTipText(FText::FromString(TEXT("Copy from existing twin")))
						.OnClicked_Lambda([this]()
							{
								OnCopyFromButtonClicked.Broadcast();
								return FReply::Handled();
							})
						.ButtonStyle(&FAppStyle::Get().GetWidgetStyle<FButtonStyle>("SimpleButton"))
						[
							SNew(SBox)
								[
									SNew(SBox)
										.HAlign(HAlign_Center)
										.VAlign(VAlign_Center)
										.Padding(FMargin(0.f,3.f))
										[
											SNew(SImage)
												.Image(TurboTwinIcons::Action::Copy())
												.DesiredSizeOverride(FVector2D(12.0, 12.0)) // the old Brush_ asset's size
										]
								]
						]
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				[
					SAssignNew(_SaveButton, SButton)
						.ToolTipText(FText::FromString(TEXT("Save changes")))
						.OnClicked_Lambda([this]()
							{
								OnSaveButtonClicked.Broadcast();
								return FReply::Handled();
							})
						.ButtonStyle(&FAppStyle::Get().GetWidgetStyle<FButtonStyle>("SimpleButton"))
						[
							SNew(SBox)
								[
									SNew(SBox)
										.HAlign(HAlign_Center)
										.VAlign(VAlign_Center)
										[
											SNew(SImage)
												.Image(TurboTwinIcons::Action::Save())
												.DesiredSizeOverride(FVector2D(12.0, 12.0)) // the old Brush_ asset's size
										]
								]
						]
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				[
					SAssignNew(_CloseButton, SButton)
						.ToolTipText(FText::FromString(TEXT("Close")))
						.Visibility(!bForToolUse ? EVisibility::Collapsed : EVisibility::Visible)
						.OnClicked_Lambda([this]()
							{
								OnBackCloseButtonClicked.Broadcast();
								return FReply::Handled();
							})
						.ButtonStyle(&FAppStyle::Get().GetWidgetStyle<FButtonStyle>("SimpleButton"))
						[
							SNew(SBox)
								[
									SNew(SBox)
										.HAlign(HAlign_Center)
										.VAlign(VAlign_Center)
										[
											SNew(SImage)
												.Image(TurboTwinIcons::Action::Remove())
												.DesiredSizeOverride(FVector2D(10.0, 10.0)) // the old Brush_ asset's size
										]
								]
						]
				]
		];
	return _Widget.ToSharedRef();
}

void UTwinPropertiesButtonsWidget::ReleaseSlateResources(bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);
	_Widget.Reset();
}


