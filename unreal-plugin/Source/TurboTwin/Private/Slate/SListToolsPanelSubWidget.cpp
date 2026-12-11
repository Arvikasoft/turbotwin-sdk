// Copyright 2026 Arvikasoft.


#include "Slate/SListToolsPanelSubWidget.h"
#include "SlateOptMacros.h"
#include "Widgets/Input/SSearchBox.h"
#include "Styles/CustomSlateStyles.h"
#include "Styles/TurboTwinIcons.h"
#include "Styling/AppStyle.h"
#include "Slate/SlateBrushAsset.h"

BEGIN_SLATE_FUNCTION_BUILD_OPTIMIZATION
void SListToolsPanelSubWidget::Construct(const FArguments& InArgs)
{
	_bSearchBarVisible = InArgs._bSearchBarVisible.Get();
	_bRefreshButtonVisible = InArgs._bRefreshButtonVisible.Get();
	_bSaveButtonVisible = InArgs._bSaveButtonVisible.Get();
	_bAddButtonVisible = InArgs._bAddButtonVisible.Get();

	OnSearchTextChanged = InArgs._OnSearchTextChanged;
	OnSearchTextCommitted = InArgs._OnSearchTextCommitted;
	OnRefreshButtonClicked = InArgs._OnRefreshButtonClicked;
	OnSaveButtonClicked = InArgs._OnSaveButtonClicked;
	OnAddButtonClicked = InArgs._OnAddButtonClicked;

	static FSearchBoxStyle CustomSearchBoxStyle;
	CustomSearchBoxStyle = FAppStyle::Get().GetWidgetStyle<FSearchBoxStyle>("SearchBox");
	FSlateFontInfo SearchFont = FCoreStyle::GetDefaultFontStyle("Regular", 9);
	CustomSearchBoxStyle.TextBoxStyle.TextStyle.SetFont(SearchFont);
		
	ChildSlot
	[
		SNew(SBox)
			.Padding(0.f)
			//.MinDesiredHeight(32.0f)
			[
				SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.Padding(CustomSlateStyles::_Padding2_0)
					[
						SNew(SButton) // Add Button
							.ButtonStyle(&FAppStyle::Get().GetWidgetStyle<FButtonStyle>("SimpleButton"))
							.ToolTipText(FText::FromString(TEXT("Add")))
							.Visibility_Lambda([this]()
								{
									return GetVisibilityFromBoolean(_bAddButtonVisible);
								})
							.OnClicked_Lambda([this]() -> FReply
								{
									OnAddButtonClicked.ExecuteIfBound();
									return FReply::Handled();
								})
							[
								SNew(SBox)
									.HAlign(HAlign_Center)
									.VAlign(VAlign_Center)
								[
									SNew(SImage)
									.Image(TurboTwinIcons::Action::Create())
									.DesiredSizeOverride(FVector2D(12.0f, 12.0f))
								]
							]
					]
					+ SHorizontalBox::Slot()
					.FillWidth(1.f)
					.Padding(CustomSlateStyles::_Padding2_0)
					[
						SNew(SSearchBox) // Search Box
							.ToolTipText(FText::FromString(TEXT("Search")))
							.Style(&CustomSearchBoxStyle)
							.Visibility_Lambda([this]()
								{
									return GetVisibilityFromBoolean(_bSearchBarVisible);
								})
							.OnTextChanged_Lambda([this](const FText& InText)
								{
									OnSearchTextChanged.ExecuteIfBound(InText);
								})
							.OnTextCommitted_Lambda([this](const FText& InText, const ETextCommit::Type InTextAction)
								{
									OnSearchTextCommitted.ExecuteIfBound(InText, InTextAction);
								})
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					[
						SNew(SButton)  // Save Button
							.ButtonStyle(&FAppStyle::Get().GetWidgetStyle<FButtonStyle>("SimpleButton"))
							.ToolTipText(FText::FromString(TEXT("Save")))
							.Visibility_Lambda([this]()
								{
									return GetVisibilityFromBoolean(_bSaveButtonVisible);
								})
							.OnClicked_Lambda([this]() -> FReply
								{
									OnSaveButtonClicked.ExecuteIfBound();
									return FReply::Handled();
								})
							[
								SNew(SBox)
									.HAlign(HAlign_Center)
									.VAlign(VAlign_Center)
								[
									SNew(SImage)
									.Image(TurboTwinIcons::Action::Save())
									.DesiredSizeOverride(FVector2D(12.0f, 12.0f))
								]
							]
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					[
						SNew(SButton) // Refresh Button
							.ButtonStyle(&FAppStyle::Get().GetWidgetStyle<FButtonStyle>("SimpleButton"))
							.ToolTipText(FText::FromString(TEXT("Refresh")))
							.Visibility_Lambda([this]()
								{
									return GetVisibilityFromBoolean(_bRefreshButtonVisible);
								})
							.OnClicked_Lambda([this]() -> FReply
								{
									OnRefreshButtonClicked.ExecuteIfBound();
									return FReply::Handled();
								})
							[
								SNew(SBox)
									.HAlign(HAlign_Center)
									.VAlign(VAlign_Center)
								[
									SNew(SImage)
									.Image(TurboTwinIcons::Action::Refresh())
									.DesiredSizeOverride(FVector2D(12.0f, 12.0f))
								]
							]
					]
			]
	];
}

SListToolsPanelSubWidget::SListToolsPanelSubWidget()
	:_bSearchBarVisible(true),
	_bRefreshButtonVisible(true),
	_bSaveButtonVisible(true),
	_bAddButtonVisible(true)
{
}

void SListToolsPanelSubWidget::SetSearchOnlyMode(bool SearchOnlyMode)
{
	_bRefreshButtonVisible = _bRefreshButtonVisible && SearchOnlyMode;
	_bSaveButtonVisible = _bSaveButtonVisible && SearchOnlyMode;
	_bAddButtonVisible = _bAddButtonVisible && SearchOnlyMode;
}

EVisibility SListToolsPanelSubWidget::GetVisibilityFromBoolean(bool IsVisible)
{
	return IsVisible ? EVisibility::Visible : EVisibility::Collapsed;
}
END_SLATE_FUNCTION_BUILD_OPTIMIZATION
