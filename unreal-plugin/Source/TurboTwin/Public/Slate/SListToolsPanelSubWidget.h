// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class SSearchBox;

DECLARE_DELEGATE_OneParam(FOnSearchTextChanged, const FText& InText);
DECLARE_DELEGATE_TwoParams(FOnSearchTextCommitted, const FText& InText, const ETextCommit::Type InTextAction);
DECLARE_DELEGATE(FOnButtonClicked);

/**
 * 
 */
class TURBOTWIN_API SListToolsPanelSubWidget : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SListToolsPanelSubWidget)
		: _bSearchBarVisible(true)
		, _bSaveButtonVisible(true)
		, _bRefreshButtonVisible(true)
		, _bAddButtonVisible(true)
	{}
		SLATE_EVENT(FOnSearchTextChanged, OnSearchTextChanged)
		SLATE_EVENT(FOnSearchTextCommitted, OnSearchTextCommitted)
		SLATE_EVENT(FOnButtonClicked, OnSaveButtonClicked)
		SLATE_EVENT(FOnButtonClicked, OnRefreshButtonClicked)
		SLATE_EVENT(FOnButtonClicked, OnAddButtonClicked)
		SLATE_ATTRIBUTE(bool, bSearchBarVisible)
		SLATE_ATTRIBUTE(bool, bSaveButtonVisible)
		SLATE_ATTRIBUTE(bool, bRefreshButtonVisible)
		SLATE_ATTRIBUTE(bool, bAddButtonVisible)
	SLATE_END_ARGS()

	FOnSearchTextChanged OnSearchTextChanged;
	FOnSearchTextCommitted OnSearchTextCommitted;
	FOnButtonClicked OnSaveButtonClicked;
	FOnButtonClicked OnRefreshButtonClicked;
	FOnButtonClicked OnAddButtonClicked;

	/** Constructs this widget with InArgs */
	void Construct(const FArguments& InArgs);
	SListToolsPanelSubWidget();
	void SetSearchOnlyMode(bool SearchOnlyMode);

private:
	bool _bSearchBarVisible;
	bool _bRefreshButtonVisible;
	bool _bSaveButtonVisible;
	bool _bAddButtonVisible;

	EVisibility GetVisibilityFromBoolean(bool IsVisible);
};
