// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class SBorder;

/**
 * Dialog body widget - Overlay with nested borders and content slot
 * Converted from WBP_DialogBody
 */
class TURBOTWIN_API SDialogBodyWidget : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SDialogBodyWidget)
		: _BackgroundColor(FLinearColor(0.020833f, 0.020833f, 0.020833f, 1.0f))
		, _InteriorPadding(FMargin(5.0f))
	{}
		/** Background color for the dialog body */
		SLATE_ARGUMENT(FLinearColor, BackgroundColor)
		/** Interior padding for the content */
		SLATE_ARGUMENT(FMargin, InteriorPadding)
		SLATE_DEFAULT_SLOT(FArguments, Content)
	SLATE_END_ARGS()

	/** Constructs this widget with InArgs */
	void Construct(const FArguments& InArgs);

	/** Set/Get the background color */
	void SetBackgroundColor(const FLinearColor& InColor);
	FLinearColor GetBackgroundColor() const { return _BackgroundColor; }

	/** Set/Get the interior padding */
	void SetInteriorPadding(const FMargin& InPadding);
	FMargin GetInteriorPadding() const { return _InteriorPadding; }

private:
	TSharedPtr<SWidget> _ContentWidget;
	TSharedPtr<SBorder> _InnerBorder;

	// Styling state
	FLinearColor _BackgroundColor;
	FMargin _InteriorPadding;
};
