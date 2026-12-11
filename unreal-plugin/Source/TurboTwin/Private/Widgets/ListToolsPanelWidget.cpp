// Copyright 2026 Arvikasoft.


#include "Widgets/ListToolsPanelWidget.h"
#include "Slate/SListToolsPanelSubWidget.h"

TSharedRef<SWidget> UListToolsPanelWidget::RebuildWidget()
{
	_Widget = SNew(SListToolsPanelSubWidget)
		.bSearchBarVisible_Lambda([this]()
			{
				return bSearchBarVisible;
			})
		.bAddButtonVisible_Lambda([this]()
			{
				return bAddButtonVisible;
			})
		.bRefreshButtonVisible_Lambda([this]()
			{
				return bRefreshButtonVisible;
			})
		.bSaveButtonVisible_Lambda([this]()
			{
				return bSaveButtonVisible;
			})
		.OnSearchTextChanged_Lambda([this](const FText& InText)
			{
				OnSearchTextChanged.Broadcast(InText);
			})
		.OnSearchTextCommitted_Lambda([this](const FText& InText, const ETextCommit::Type InTextAction)
			{
				OnSearchTextCommitted.Broadcast(InText, InTextAction);
			})
		.OnRefreshButtonClicked_Lambda([this]()
			{
				OnRefreshButtonClicked.Broadcast();
			})
		.OnSaveButtonClicked_Lambda([this]()
			{
				OnSaveButtonClicked.Broadcast();
			})
		.OnAddButtonClicked_Lambda([this]()
			{
				OnAddButtonClicked.Broadcast();
			})
		;
	return _Widget.ToSharedRef();
}

void UListToolsPanelWidget::ReleaseSlateResources(bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);
	_Widget.Reset();
}

UListToolsPanelWidget::UListToolsPanelWidget():
	_Widget(nullptr),
	bSearchBarVisible(true),
	bAddButtonVisible(true),
	bRefreshButtonVisible(true),
	bSaveButtonVisible(true)
{
}

void UListToolsPanelWidget::SetSearchOnlyMode(bool SearchOnlyMode)
{
	bRefreshButtonVisible = !SearchOnlyMode;
	bSaveButtonVisible = !SearchOnlyMode;
	bAddButtonVisible = !SearchOnlyMode;

	if (_Widget)
	{
		auto Panel = StaticCastSharedPtr<SListToolsPanelSubWidget>(_Widget);
		if (Panel)
		{
			Panel->SetSearchOnlyMode(!SearchOnlyMode);
		}
	}

	RebuildWidget();
}
