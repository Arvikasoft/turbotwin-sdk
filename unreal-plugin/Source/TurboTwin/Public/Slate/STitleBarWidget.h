// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class STextBlock;
class SButton;

/** Delegate fired when the close button is clicked */
DECLARE_DELEGATE(FOnTitleBarCloseClicked);

/**
 * Title bar widget - Border with centered caption text and optional close button
 * Converted from WBP_TitleBar
 */
class TURBOTWIN_API STitleBarWidget : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(STitleBarWidget)
		: _TitleText(FText::FromString(TEXT("Add Title Here")))
		, _bShowCloseButton(true)
		, _TitleTextPadding(FMargin(7.0f))
	{}
		SLATE_ARGUMENT(FText, TitleText)
		/** Whether to show the close button */
		SLATE_ARGUMENT(bool, bShowCloseButton)
		/** Padding around title text */
		SLATE_ARGUMENT(FMargin, TitleTextPadding)
		/** Event fired when close button is clicked */
		SLATE_EVENT(FOnTitleBarCloseClicked, OnCloseClicked)
	SLATE_END_ARGS()

	/** Constructs this widget with InArgs */
	void Construct(const FArguments& InArgs);

	/** Set the title text */
	void SetTitleText(const FText& InText);

	/** Set/Get close button visibility */
	void SetCloseButtonVisibility(bool bVisible);
	bool GetCloseButtonVisibility() const { return _bShowCloseButton; }

private:
	TSharedPtr<STextBlock> _CaptionText;
	TSharedPtr<SButton> _CloseButton;
	bool _bShowCloseButton = true;

	// Delegate
	FOnTitleBarCloseClicked _OnCloseClicked;

	/** Handle close button click */
	FReply HandleCloseButtonClicked();
};
