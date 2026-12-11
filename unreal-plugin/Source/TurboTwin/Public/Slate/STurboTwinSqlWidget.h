// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Views/STableViewBase.h"

class SMultiLineEditableTextBox;
class STextBlock;
class SWidgetSwitcher;
class SStdbResultGrid;
template <typename OptionType> class SComboBox;

/**
 * Editor window for inspecting the SpacetimeDB client cache (read-only, subscribed
 * rows only). Two tabs:
 *   - Query: type a mini-SQL query (see FStdbCacheQuery) and run it.
 *   - Table Data: pick a table from a dropdown to browse all its rows.
 * Both render into a shared auto-generated, paginated grid (10 rows/page).
 *
 * Launched modelessly from the TurboTwin editor menu via ShowDialog().
 */
class TURBOTWIN_API STurboTwinSqlWidget : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(STurboTwinSqlWidget) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** Spawn the window (modeless). */
	static void ShowDialog();

private:
	// Tabs
	void SetActiveTab(int32 Index);
	FReply OnQueryTabClicked();
	FReply OnTableTabClicked();

	// Query tab
	TSharedRef<SWidget> BuildQueryTab();
	FReply OnRunClicked();
	void RunQuery();

	// Table Data tab
	TSharedRef<SWidget> BuildTableTab();
	TSharedRef<SWidget> OnGenerateTableOption(TSharedPtr<FString> Item);
	void OnTableSelectionChanged(TSharedPtr<FString> NewSelection, ESelectInfo::Type SelectInfo);
	FText GetSelectedTableText() const;

	TSharedPtr<SWidgetSwitcher> TabSwitcher;

	// Query tab widgets
	TSharedPtr<SMultiLineEditableTextBox> QueryBox;
	TSharedPtr<STextBlock> QueryStatus;
	TSharedPtr<SStdbResultGrid> QueryGrid;

	// Table tab widgets
	TArray<TSharedPtr<FString>> TableOptions;
	TSharedPtr<FString> SelectedTable;
	TSharedPtr<STextBlock> TableStatus;
	TSharedPtr<SStdbResultGrid> TableGrid;
};
