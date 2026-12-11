// Copyright 2026 Arvikasoft.


#include "Widgets/TwinListButtonsWidget.h"
#include "Styles/CustomSlateStyles.h"
#include "Styles/TurboTwinIcons.h"

TSharedRef<SWidget> UTwinListButtonsWidget::RebuildWidget()
{
	_Widget = SNew(SBox)
		.Padding(FMargin(0.f, 0.f, 2.f, 0.f))
		.WidthOverride(72.f)
		[
			SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.Padding(0.f)
				[
					SAssignNew(_FetchRelationshipsButton, SButton)
					.ToolTipText(FText::FromString(TEXT("Fetch Relationships")))
					.OnClicked_Lambda([this]()
						{
							OnFetchRelationshipsButtonClicked.Broadcast();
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
												.Image(TurboTwinIcons::Action::Download())
												.DesiredSizeOverride(FVector2D(12.0f, 12.0f))
										]
								]
						]
				]
				+ SHorizontalBox::Slot()
				.Padding(0.)
				[
					SAssignNew(_HighlightRelationshipsButton, SButton)
						.ToolTipText(FText::FromString(TEXT("Highlight Relationships")))
						.OnClicked_Lambda([this]()
							{
								OnHighlightRelationshipsButtonClicked.Broadcast();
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
												.Image(TurboTwinIcons::Content::Relationship())
												.DesiredSizeOverride(FVector2D(12.0f, 12.0f))
										]
								]
						]
				]
				+ SHorizontalBox::Slot()
				.Padding(0.f)
				.AutoWidth()
				[
					SAssignNew(_OrphanedTwinsButton, SCheckBox)
						.Style(&CustomSlateStyles::_ToggleButtonStyle())
						.IsChecked(ECheckBoxState::Unchecked)
						.OnCheckStateChanged_Lambda([this](ECheckBoxState NewState)
							{
								bool Checked = NewState == ECheckBoxState::Checked;
								if (_FetchRelationshipsButton && _HighlightRelationshipsButton)
								{
									_FetchRelationshipsButton->SetEnabled(!Checked);
									_HighlightRelationshipsButton->SetEnabled(!Checked);
								}
								OnOrphanedTwinsButtonToggled.Broadcast(Checked);
							})
						.ToolTipText(FText::FromString(TEXT("Orphaned Twins")))
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot()
							.AutoWidth()
							.HAlign(HAlign_Center)
							.VAlign(VAlign_Center)
							[
								SNew(SImage)
								.Image(TurboTwinIcons::Status::Warning())
								.ColorAndOpacity(CustomSlateStyles::_Orange)
								.DesiredSizeOverride(FVector2D(12.0f, 12.0f))
							]
						]
				]
		];
	return _Widget.ToSharedRef();
}

void UTwinListButtonsWidget::ReleaseSlateResources(bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);
	_Widget.Reset();
}
