// Copyright 2026 Arvikasoft.

#include "Slate/SRelationshipLinkTooltip.h"

#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Text/STextBlock.h"
#include "Styling/CoreStyle.h"
#include "Fonts/SlateFontInfo.h"

#define LOCTEXT_NAMESPACE "RelationshipLinkTooltip"

void SRelationshipLinkTooltip::Construct(const FArguments& InArgs)
{
	// Dark, slightly translucent panel so it reads as an overlay tooltip over the scene.
	const FSlateColor PanelColor(FLinearColor(0.02f, 0.02f, 0.03f, 0.88f));
	const FLinearColor BodyColor(0.82f, 0.82f, 0.85f, 1.0f);
	const FLinearColor MutedColor(0.55f, 0.55f, 0.60f, 1.0f);

	const FSlateFontInfo TitleFont = FCoreStyle::GetDefaultFontStyle("Bold", 11);
	const FSlateFontInfo BodyFont = FCoreStyle::GetDefaultFontStyle("Regular", 9);
	const FSlateFontInfo SmallFont = FCoreStyle::GetDefaultFontStyle("Regular", 8);

	ChildSlot
	[
		SNew(SBorder)
		.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
		.BorderBackgroundColor(PanelColor)
		.Padding(FMargin(10.0f, 6.0f))
		[
			SNew(SVerticalBox)

			// Relationship name — colored by direction, matching the line.
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SAssignNew(TitleText, STextBlock)
				.Font(TitleFont)
				.ColorAndOpacity(FLinearColor(0.08f, 0.72f, 0.65f, 1.0f))
				.Text(FText::GetEmpty())
			]

			// Source -> Target twins.
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 3.0f, 0.0f, 0.0f)
			[
				SAssignNew(EndpointsText, STextBlock)
				.Font(BodyFont)
				.ColorAndOpacity(BodyColor)
				.Text(FText::GetEmpty())
			]

			// Direction (relative to the selected twin).
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 2.0f, 0.0f, 0.0f)
			[
				SAssignNew(DirectionText, STextBlock)
				.Font(SmallFont)
				.ColorAndOpacity(MutedColor)
				.Text(FText::GetEmpty())
			]

			// Created date.
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 1.0f, 0.0f, 0.0f)
			[
				SAssignNew(CreatedText, STextBlock)
				.Font(SmallFont)
				.ColorAndOpacity(MutedColor)
				.Text(FText::GetEmpty())
			]
		]
	];
}

void SRelationshipLinkTooltip::SetInfo(const FText& RelationshipName, const FLinearColor& TitleColor,
	const FText& SourceLabel, const FText& TargetLabel,
	const FText& DirectionLabel, const FText& CreatedLabel)
{
	if (TitleText.IsValid())
	{
		TitleText->SetText(RelationshipName);
		TitleText->SetColorAndOpacity(TitleColor);
	}
	if (EndpointsText.IsValid())
	{
		EndpointsText->SetText(FText::Format(
			LOCTEXT("EndpointsFmt", "{0}  →  {1}"), SourceLabel, TargetLabel));
	}
	if (DirectionText.IsValid())
	{
		DirectionText->SetText(DirectionLabel);
	}
	if (CreatedText.IsValid())
	{
		CreatedText->SetText(CreatedLabel);
	}
	SetDetailRowsVisible(true);
}

void SRelationshipLinkTooltip::SetTitleOnly(const FText& Title, const FLinearColor& TitleColor)
{
	if (TitleText.IsValid())
	{
		TitleText->SetText(Title);
		TitleText->SetColorAndOpacity(TitleColor);
	}
	SetDetailRowsVisible(false);
}

void SRelationshipLinkTooltip::SetDetailRowsVisible(bool bVisible)
{
	const EVisibility Vis = bVisible ? EVisibility::Visible : EVisibility::Collapsed;
	for (const TSharedPtr<STextBlock>& Row : { EndpointsText, DirectionText, CreatedText })
	{
		if (Row.IsValid())
		{
			Row->SetVisibility(Vis);
		}
	}
}

#undef LOCTEXT_NAMESPACE
