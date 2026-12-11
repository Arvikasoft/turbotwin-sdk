// Copyright 2026 Arvikasoft.

#include "Slate/STwinInfoPanel.h"

#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Text/STextBlock.h"
#include "Styling/CoreStyle.h"
#include "Fonts/SlateFontInfo.h"

#define LOCTEXT_NAMESPACE "TwinInfoPanel"

namespace TwinInfoPanelColors
{
	// Dark, slightly translucent panel so it reads as an overlay over the scene
	// (matches SRelationshipLinkTooltip).
	static const FSlateColor Panel(FLinearColor(0.02f, 0.02f, 0.03f, 0.88f));
	static const FLinearColor TitleColor(0.92f, 0.92f, 0.95f, 1.0f);
	static const FLinearColor Accent(0.08f, 0.72f, 0.65f, 1.0f); // group headers (matches rel tooltip title)
	static const FLinearColor BodyColor(0.82f, 0.82f, 0.85f, 1.0f);
	static const FLinearColor MutedColor(0.55f, 0.55f, 0.60f, 1.0f);
	static const FLinearColor AbsentColor(0.50f, 0.50f, 0.55f, 0.55f); // dimmed "—"
}

void STwinInfoPanel::Construct(const FArguments& InArgs)
{
	ChildSlot
	[
		SNew(SBorder)
		.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
		.BorderBackgroundColor(TwinInfoPanelColors::Panel)
		.Padding(FMargin(10.0f, 6.0f))
		[
			SAssignNew(Body, SVerticalBox)
		]
	];

	SetContent(FText::GetEmpty(), TArray<FRow>(), TArray<FRow>());
}

void STwinInfoPanel::AddGroup(const TSharedRef<SVerticalBox>& Container, const FText& Header, const TArray<FRow>& Rows)
{
	if (Rows.Num() == 0)
	{
		// Omit the group entirely — header and all — when it has no rows.
		return;
	}

	const FSlateFontInfo HeaderFont = FCoreStyle::GetDefaultFontStyle("Bold", 8);
	const FSlateFontInfo BodyFont = FCoreStyle::GetDefaultFontStyle("Regular", 9);

	Container->AddSlot()
		.AutoHeight()
		.Padding(0.0f, 6.0f, 0.0f, 1.0f)
		[
			SNew(STextBlock)
			.Text(Header)
			.Font(HeaderFont)
			.ColorAndOpacity(TwinInfoPanelColors::Accent)
		];

	for (const FRow& Row : Rows)
	{
		Container->AddSlot()
			.AutoHeight()
			.Padding(0.0f, 1.0f, 0.0f, 0.0f)
			[
				SNew(SHorizontalBox)

				// Label (muted), left.
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.Padding(0.0f, 0.0f, 12.0f, 0.0f)
				[
					SNew(STextBlock)
					.Text(Row.Label)
					.Font(BodyFont)
					.ColorAndOpacity(TwinInfoPanelColors::MutedColor)
				]

				// Value (right); dimmed when absent.
				+ SHorizontalBox::Slot()
				.FillWidth(1.0f)
				.HAlign(HAlign_Right)
				[
					SNew(STextBlock)
					.Text(Row.Value)
					.Font(BodyFont)
					.ColorAndOpacity(Row.bPresent ? TwinInfoPanelColors::BodyColor : TwinInfoPanelColors::AbsentColor)
				]
			];
	}
}

void STwinInfoPanel::SetContent(const FText& Title, const TArray<FRow>& Properties, const TArray<FRow>& Telemetry)
{
	if (!Body.IsValid())
	{
		return;
	}

	Body->ClearChildren();

	const FSlateFontInfo TitleFont = FCoreStyle::GetDefaultFontStyle("Bold", 11);

	Body->AddSlot()
		.AutoHeight()
		[
			SNew(STextBlock)
			.Text(Title)
			.Font(TitleFont)
			.ColorAndOpacity(TwinInfoPanelColors::TitleColor)
		];

	AddGroup(Body.ToSharedRef(), LOCTEXT("PropertiesHeader", "PROPERTIES"), Properties);
	AddGroup(Body.ToSharedRef(), LOCTEXT("TelemetriesHeader", "TELEMETRIES"), Telemetry);
}

#undef LOCTEXT_NAMESPACE
