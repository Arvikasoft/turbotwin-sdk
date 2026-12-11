// Copyright 2026 Arvikasoft.

#include "Slate/SDialogBodyWidget.h"
#include "Styles/CustomSlateStyles.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "SlateOptMacros.h"

BEGIN_SLATE_FUNCTION_BUILD_OPTIMIZATION
void SDialogBodyWidget::Construct(const FArguments& InArgs)
{
	_ContentWidget = InArgs._Content.Widget;
	_BackgroundColor = InArgs._BackgroundColor;
	_InteriorPadding = InArgs._InteriorPadding;

	ChildSlot
	[
		// Root: Outer Border with dialog body outer border color
		// Padding (1,0,1,1) as per Blueprint
		SNew(SBorder)
		.Padding(FMargin(1.0f, 0.0f, 1.0f, 1.0f))
		.BorderBackgroundColor(CustomSlateStyles::_DialogBodyOuterBorderColor)
		.BorderImage(&CustomSlateStyles::_DialogBodyOuterBorderBrush())
		[
			// Inner Border with dialog body inner background color
			// Use passed in padding and color
			SAssignNew(_InnerBorder, SBorder)
			.Padding(InArgs._InteriorPadding)
			.BorderBackgroundColor(InArgs._BackgroundColor)
			.BorderImage(&CustomSlateStyles::_DialogBodyInnerBackgroundBrush())
			[
				// Content slot
				_ContentWidget.IsValid() ? _ContentWidget.ToSharedRef() : SNullWidget::NullWidget
			]
		]
	];
}
END_SLATE_FUNCTION_BUILD_OPTIMIZATION

void SDialogBodyWidget::SetBackgroundColor(const FLinearColor& InColor)
{
	_BackgroundColor = InColor;
	if (_InnerBorder.IsValid())
	{
		_InnerBorder->SetBorderBackgroundColor(InColor);
	}
}

void SDialogBodyWidget::SetInteriorPadding(const FMargin& InPadding)
{
	_InteriorPadding = InPadding;
	if (_InnerBorder.IsValid())
	{
		_InnerBorder->SetPadding(InPadding);
	}
}
