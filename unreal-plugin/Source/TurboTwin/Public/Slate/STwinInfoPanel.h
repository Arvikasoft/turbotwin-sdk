// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class SVerticalBox;

/**
 * Floating info panel shown above a twin — the Unreal analogue of the web/bevy
 * ShowTwinInfo card. A dark overlay panel with the twin name, then a
 * "PROPERTIES" group and a "TELEMETRIES" group, each a colored header over
 * label/value rows. A group with no rows is omitted together with its header.
 * Mirrors the dark-panel style of SRelationshipLinkTooltip.
 *
 * The owning UTwinInfoPanelSubsystem positions this in the viewport (anchored
 * over the twin) and feeds it data via SetContent().
 */
class TURBOTWIN_API STwinInfoPanel : public SCompoundWidget
{
public:
	/** One label/value row, plus whether the value is actually present (absent
	 *  values render dimmed as an em dash). */
	struct FRow
	{
		FText Label;
		FText Value;
		bool bPresent = false;
	};

	SLATE_BEGIN_ARGS(STwinInfoPanel) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** Rebuild the panel body: title, then the Properties and Telemetries groups.
	 *  An empty group (and its header) is dropped. */
	void SetContent(const FText& Title, const TArray<FRow>& Properties, const TArray<FRow>& Telemetry);

private:
	TSharedPtr<SVerticalBox> Body;

	/** Append a group (colored header + rows) to Container when Rows is non-empty. */
	void AddGroup(const TSharedRef<SVerticalBox>& Container, const FText& Header, const TArray<FRow>& Rows);
};
