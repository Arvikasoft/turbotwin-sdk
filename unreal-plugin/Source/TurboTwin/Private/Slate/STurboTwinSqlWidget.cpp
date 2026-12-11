// Copyright 2026 Arvikasoft.

#include "Slate/STurboTwinSqlWidget.h"
#include "Slate/SStdbResultGrid.h"
#include "Query/StdbCacheQuery.h"

#include "Widgets/SBoxPanel.h"
#include "Widgets/SWindow.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SComboBox.h"
#include "Widgets/Input/SMultiLineEditableTextBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Framework/Application/SlateApplication.h"
#include "Styling/AppStyle.h"
#include "Styling/CoreStyle.h"
#include "SlateOptMacros.h"

#define LOCTEXT_NAMESPACE "TurboTwinSqlWidget"

namespace
{
	FSlateFontInfo SqlFont()  { return FCoreStyle::GetDefaultFontStyle("Regular", 11); }
	FSlateFontInfo TabFont() { return FCoreStyle::GetDefaultFontStyle("Bold", 11); }
}

void STurboTwinSqlWidget::ShowDialog()
{
	TSharedRef<SWindow> Window = SNew(SWindow)
		.Title(LOCTEXT("SqlWindowTitle", "TurboTwin — SQL Cache Query"))
		.ClientSize(FVector2D(900.0f, 600.0f))
		.SupportsMaximize(true)
		.SupportsMinimize(true);

	Window->SetContent(SNew(STurboTwinSqlWidget));
	FSlateApplication::Get().AddWindow(Window);
}

BEGIN_SLATE_FUNCTION_BUILD_OPTIMIZATION
void STurboTwinSqlWidget::Construct(const FArguments& InArgs)
{
	for (const FString& TableName : FStdbCacheQuery::GetTableNames())
	{
		TableOptions.Add(MakeShared<FString>(TableName));
	}

	ChildSlot
	[
		SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush("ToolPanel.DarkGroupBorder"))
		.Padding(FMargin(6.0f))
		[
			SNew(SVerticalBox)

			// Tab bar
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(FMargin(2.0f, 2.0f, 2.0f, 6.0f))
			[
				SNew(SHorizontalBox)

				+ SHorizontalBox::Slot()
				.AutoWidth()
				.Padding(FMargin(0.0f, 0.0f, 4.0f, 0.0f))
				[
					SNew(SButton)
					.ButtonStyle(FAppStyle::Get(), "FlatButton")
					.OnClicked(this, &STurboTwinSqlWidget::OnQueryTabClicked)
					[
						SNew(STextBlock)
						.Text(LOCTEXT("QueryTab", "Query"))
						.Font(TabFont())
						.ColorAndOpacity(FSlateColor(FLinearColor::White))
					]
				]

				+ SHorizontalBox::Slot()
				.AutoWidth()
				[
					SNew(SButton)
					.ButtonStyle(FAppStyle::Get(), "FlatButton")
					.OnClicked(this, &STurboTwinSqlWidget::OnTableTabClicked)
					[
						SNew(STextBlock)
						.Text(LOCTEXT("TableTab", "Table Data"))
						.Font(TabFont())
						.ColorAndOpacity(FSlateColor(FLinearColor::White))
					]
				]
			]

			// Tab content
			+ SVerticalBox::Slot()
			.FillHeight(1.0f)
			[
				SAssignNew(TabSwitcher, SWidgetSwitcher)
				.WidgetIndex(0)

				+ SWidgetSwitcher::Slot()
				[
					BuildQueryTab()
				]

				+ SWidgetSwitcher::Slot()
				[
					BuildTableTab()
				]
			]
		]
	];
}
END_SLATE_FUNCTION_BUILD_OPTIMIZATION

TSharedRef<SWidget> STurboTwinSqlWidget::BuildQueryTab()
{
	const FString TablesHint = FString::Printf(
		TEXT("Client-cache query (subscribed rows only). Tables: %s\nGrammar: SELECT <*|cols> FROM <table> [WHERE col =|!=|<|>|<=|>=|~ value] [LIMIT n]"),
		*FString::Join(FStdbCacheQuery::GetTableNames(), TEXT(", ")));

	return SNew(SVerticalBox)

		// Hint
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(FMargin(2.0f, 0.0f, 2.0f, 6.0f))
		[
			SNew(STextBlock)
			.Text(FText::FromString(TablesHint))
			.Font(SqlFont())
			.ColorAndOpacity(FSlateColor(FLinearColor(0.7f, 0.7f, 0.7f)))
			.AutoWrapText(true)
		]

		// Query editor
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(FMargin(2.0f))
		[
			SNew(SBox)
			.HeightOverride(110.0f)
			[
				SAssignNew(QueryBox, SMultiLineEditableTextBox)
				.Text(FText::FromString(TEXT("SELECT * FROM digital_twin LIMIT 10")))
			]
		]

		// Run + status
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(FMargin(2.0f, 4.0f))
		[
			SNew(SHorizontalBox)

			+ SHorizontalBox::Slot()
			.AutoWidth()
			[
				SNew(SButton)
				.ButtonStyle(FAppStyle::Get(), "FlatButton.Success")
				.OnClicked(this, &STurboTwinSqlWidget::OnRunClicked)
				[
					SNew(STextBlock)
					.Text(LOCTEXT("RunBtn", "Run"))
					.Font(SqlFont())
					.ColorAndOpacity(FSlateColor(FLinearColor::White))
				]
			]

			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			.VAlign(VAlign_Center)
			.Padding(FMargin(10.0f, 0.0f, 0.0f, 0.0f))
			[
				SAssignNew(QueryStatus, STextBlock)
				.Text(LOCTEXT("Ready", "Ready. Press Run."))
				.Font(SqlFont())
			]
		]

		// Results
		+ SVerticalBox::Slot()
		.FillHeight(1.0f)
		.Padding(FMargin(2.0f))
		[
			SAssignNew(QueryGrid, SStdbResultGrid)
		];
}

TSharedRef<SWidget> STurboTwinSqlWidget::BuildTableTab()
{
	return SNew(SVerticalBox)

		// Table picker + status
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(FMargin(2.0f, 2.0f, 2.0f, 6.0f))
		[
			SNew(SHorizontalBox)

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(FMargin(0.0f, 0.0f, 8.0f, 0.0f))
			[
				SNew(STextBlock)
				.Text(LOCTEXT("TableLabel", "Table:"))
				.Font(SqlFont())
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			[
				SNew(SBox)
				.MinDesiredWidth(240.0f)
				[
					SNew(SComboBox<TSharedPtr<FString>>)
					.OptionsSource(&TableOptions)
					.OnGenerateWidget(this, &STurboTwinSqlWidget::OnGenerateTableOption)
					.OnSelectionChanged(this, &STurboTwinSqlWidget::OnTableSelectionChanged)
					[
						SNew(STextBlock)
						.Text(this, &STurboTwinSqlWidget::GetSelectedTableText)
						.Font(SqlFont())
					]
				]
			]

			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			.VAlign(VAlign_Center)
			.Padding(FMargin(10.0f, 0.0f, 0.0f, 0.0f))
			[
				SAssignNew(TableStatus, STextBlock)
				.Text(LOCTEXT("PickTable", "Pick a table to browse its rows."))
				.Font(SqlFont())
			]
		]

		// Results
		+ SVerticalBox::Slot()
		.FillHeight(1.0f)
		.Padding(FMargin(2.0f))
		[
			SAssignNew(TableGrid, SStdbResultGrid)
		];
}

void STurboTwinSqlWidget::SetActiveTab(int32 Index)
{
	if (TabSwitcher.IsValid())
	{
		TabSwitcher->SetActiveWidgetIndex(Index);
	}
}

FReply STurboTwinSqlWidget::OnQueryTabClicked()
{
	SetActiveTab(0);
	return FReply::Handled();
}

FReply STurboTwinSqlWidget::OnTableTabClicked()
{
	SetActiveTab(1);
	return FReply::Handled();
}

FReply STurboTwinSqlWidget::OnRunClicked()
{
	RunQuery();
	return FReply::Handled();
}

void STurboTwinSqlWidget::RunQuery()
{
	const FString Query = QueryBox.IsValid() ? QueryBox->GetText().ToString() : FString();

	// Hand the grid a provider so its Refresh button / Live toggle re-run THIS query
	// (the last one Run, not whatever is currently typed in the box).
	FStdbQueryResult Result;
	if (QueryGrid.IsValid())
	{
		Result = QueryGrid->SetResultProvider([Query]() { return FStdbCacheQuery::Execute(Query); });
	}
	else
	{
		Result = FStdbCacheQuery::Execute(Query);
	}

	if (QueryStatus.IsValid())
	{
		if (Result.bSuccess)
		{
			QueryStatus->SetText(FText::FromString(FString::Printf(
				TEXT("%d row(s) from %s"), Result.Rows.Num(), *Result.TableName)));
			QueryStatus->SetColorAndOpacity(FSlateColor(FLinearColor(0.6f, 0.9f, 0.6f)));
		}
		else
		{
			QueryStatus->SetText(FText::FromString(Result.Error));
			QueryStatus->SetColorAndOpacity(FSlateColor(FLinearColor(1.0f, 0.45f, 0.45f)));
		}
	}
}

TSharedRef<SWidget> STurboTwinSqlWidget::OnGenerateTableOption(TSharedPtr<FString> Item)
{
	return SNew(STextBlock)
		.Text(FText::FromString(Item.IsValid() ? *Item : FString()))
		.Font(SqlFont());
}

void STurboTwinSqlWidget::OnTableSelectionChanged(TSharedPtr<FString> NewSelection, ESelectInfo::Type SelectInfo)
{
	SelectedTable = NewSelection;
	if (!SelectedTable.IsValid() || !TableGrid.IsValid())
	{
		return;
	}

	// Provider so Refresh/Live re-browse the selected table from the live cache.
	const FString Table = *SelectedTable;
	const FStdbQueryResult Result = TableGrid->SetResultProvider(
		[Table]() { return FStdbCacheQuery::Execute(FString::Printf(TEXT("SELECT * FROM %s"), *Table)); });

	if (TableStatus.IsValid())
	{
		if (Result.bSuccess)
		{
			TableStatus->SetText(FText::FromString(FString::Printf(
				TEXT("%d row(s) in %s"), Result.Rows.Num(), *Result.TableName)));
			TableStatus->SetColorAndOpacity(FSlateColor(FLinearColor(0.6f, 0.9f, 0.6f)));
		}
		else
		{
			TableStatus->SetText(FText::FromString(Result.Error));
			TableStatus->SetColorAndOpacity(FSlateColor(FLinearColor(1.0f, 0.45f, 0.45f)));
		}
	}
}

FText STurboTwinSqlWidget::GetSelectedTableText() const
{
	return SelectedTable.IsValid()
		? FText::FromString(*SelectedTable)
		: LOCTEXT("SelectTablePlaceholder", "Select a table…");
}

#undef LOCTEXT_NAMESPACE
