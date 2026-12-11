// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class STextBlock;

/**
 * Small floating tooltip shown when the cursor hovers a relationship line in the
 * 3D scene. Mirrors the dark-panel style used elsewhere in the app: a colored
 * relationship-name title (teal incoming / orange outgoing, matching the line)
 * over Source -> Target, a direction label, and the created date.
 *
 * The owning tool positions this in the viewport and feeds it data via SetInfo().
 */
class TURBOTWIN_API SRelationshipLinkTooltip : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SRelationshipLinkTooltip) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** Refresh the panel for the currently hovered line. */
	void SetInfo(const FText& RelationshipName, const FLinearColor& TitleColor,
				const FText& SourceLabel, const FText& TargetLabel,
				const FText& DirectionLabel, const FText& CreatedLabel);

	/** Show just a coloured title (e.g. a hovered geo line's twin name); hides the other rows. */
	void SetTitleOnly(const FText& Title, const FLinearColor& TitleColor);

private:
	void SetDetailRowsVisible(bool bVisible);

	TSharedPtr<STextBlock> TitleText;
	TSharedPtr<STextBlock> EndpointsText;
	TSharedPtr<STextBlock> DirectionText;
	TSharedPtr<STextBlock> CreatedText;
};
