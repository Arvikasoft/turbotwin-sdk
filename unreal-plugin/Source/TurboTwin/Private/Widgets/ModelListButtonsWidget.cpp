// Copyright 2026 Arvikasoft.


#include "Widgets/ModelListButtonsWidget.h"
#include "Styles/CustomSlateStyles.h"
#include "Styles/TurboTwinIcons.h"

void UModelListButtonsWidget::SetVisibilityOfAddBaseModelButton(bool bVisible)
{
	_AddBaseModelButton->SetVisibility(bVisible ? EVisibility::Visible : EVisibility::Collapsed);
}

void UModelListButtonsWidget::SetVisibilityOfAddComponentButton(bool bVisible)
{
	_AddComponentButton->SetVisibility(bVisible ? EVisibility::Visible : EVisibility::Collapsed);
}

TSharedRef<SWidget> UModelListButtonsWidget::RebuildWidget()
{
	_Widget = SNew(SBox)
		.Padding(FMargin(0.f, 0.f, 2.f, 0.f))
		[
			SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.Padding(0.f)
				[
					SAssignNew(_AddBaseModelButton, SButton)
					.ToolTipText(FText::FromString(TEXT("Add Base Model")))
					.OnClicked_Lambda([this]()
						{
							OnAddBaseModelButtonClicked.Broadcast();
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
												.Image(TurboTwinIcons::Content::Model())
												.DesiredSizeOverride(FVector2D(12.0f, 12.0f))
										]
								]
						]
				]
				+ SHorizontalBox::Slot()
				.Padding(0.f)
				[
					SAssignNew(_AddComponentButton, SButton)
						.ToolTipText(FText::FromString(TEXT("Add Component")))
						.OnClicked_Lambda([this]()
							{
								OnAddComponentButtonClicked.Broadcast();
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
												.Image(TurboTwinIcons::Content::Component())
												.DesiredSizeOverride(FVector2D(12.0f, 12.0f))
										]
								]
						]
				]
		];
	return _Widget.ToSharedRef();
}

void UModelListButtonsWidget::ReleaseSlateResources(bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);
	_Widget.Reset();
}
