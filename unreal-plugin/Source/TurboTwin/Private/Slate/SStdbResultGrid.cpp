// Copyright 2026 Arvikasoft.

#include "Slate/SStdbResultGrid.h"

#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Views/SListView.h"
#include "Widgets/Views/SHeaderRow.h"
#include "Styling/AppStyle.h"
#include "Styling/CoreStyle.h"
#include "SlateOptMacros.h"

#define LOCTEXT_NAMESPACE "StdbResultGrid"

namespace
{
	FSlateFontInfo CellFont()   { return FCoreStyle::GetDefaultFontStyle("Regular", 11); }
	FSlateFontInfo HeaderFont() { return FCoreStyle::GetDefaultFontStyle("Bold", 11); }
	FSlateFontInfo UiFont()     { return FCoreStyle::GetDefaultFontStyle("Regular", 11); }

	/** Multi-column result row: maps each header column id back to the matching
	 *  cell in the (column-aligned) row array. */
	class SStdbGridRow : public SMultiColumnTableRow<SStdbResultGrid::FRowPtr>
	{
	public:
		SLATE_BEGIN_ARGS(SStdbGridRow) {}
			SLATE_ARGUMENT(SStdbResultGrid::FRowPtr, Item)
			SLATE_ARGUMENT(const TArray<FString>*, Columns)
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs, const TSharedRef<STableViewBase>& OwnerTable)
		{
			Item = InArgs._Item;
			Columns = InArgs._Columns;
			SMultiColumnTableRow<SStdbResultGrid::FRowPtr>::Construct(FSuperRowType::FArguments(), OwnerTable);
		}

		virtual TSharedRef<SWidget> GenerateWidgetForColumn(const FName& ColumnName) override
		{
			const int32 Idx = Columns ? Columns->IndexOfByKey(ColumnName.ToString()) : INDEX_NONE;
			const FString CellText = (Item.IsValid() && Item->IsValidIndex(Idx)) ? (*Item)[Idx] : FString();
			// Wrap each cell in a thin bordered box so the grid shows lines.
			return SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
				.Padding(FMargin(8.0f, 4.0f))
				.VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Text(FText::FromString(CellText))
					.Font(CellFont())
				];
		}

	private:
		SStdbResultGrid::FRowPtr Item;
		const TArray<FString>* Columns = nullptr;
	};
}

BEGIN_SLATE_FUNCTION_BUILD_OPTIMIZATION
void SStdbResultGrid::Construct(const FArguments& InArgs)
{
	ChildSlot
	[
		SNew(SVerticalBox)

		// Grid
		+ SVerticalBox::Slot()
		.FillHeight(1.0f)
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
			.Padding(FMargin(2.0f))
			[
				SAssignNew(ResultList, SListView<FRowPtr>)
				.ListItemsSource(&PageItems)
				.OnGenerateRow(this, &SStdbResultGrid::OnGenerateRow)
				.SelectionMode(ESelectionMode::Single)
				.HeaderRow(SAssignNew(HeaderRow, SHeaderRow))
			]
		]

		// Toolbar: Refresh + Live (left), pager (right)
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(FMargin(2.0f, 4.0f, 2.0f, 2.0f))
		[
			SNew(SHorizontalBox)

			// Refresh
			+ SHorizontalBox::Slot()
			.AutoWidth()
			[
				SNew(SButton)
				.ButtonStyle(FAppStyle::Get(), "FlatButton")
				.OnClicked(this, &SStdbResultGrid::OnRefreshClicked)
				.ToolTipText(LOCTEXT("RefreshTip", "Re-run the current query against the cache"))
				[
					SNew(STextBlock)
					.Text(LOCTEXT("Refresh", "⟳ Refresh"))
					.Font(UiFont())
					.ColorAndOpacity(FSlateColor(FLinearColor::White))
				]
			]

			// Live toggle
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(FMargin(10.0f, 0.0f, 0.0f, 0.0f))
			[
				SNew(SCheckBox)
				.OnCheckStateChanged(this, &SStdbResultGrid::OnLiveChanged)
				.ToolTipText(LOCTEXT("LiveTip", "Auto-refresh every second; only changed rows update"))
				[
					SNew(STextBlock)
					.Text(LOCTEXT("Live", "Live (1s)"))
					.Font(UiFont())
				]
			]

			// Spacer
			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			[
				SNullWidget::NullWidget
			]

			// Pager
			+ SHorizontalBox::Slot()
			.AutoWidth()
			[
				SNew(SButton)
				.ButtonStyle(FAppStyle::Get(), "FlatButton")
				.OnClicked(this, &SStdbResultGrid::OnPrevPage)
				[
					SNew(STextBlock)
					.Text(LOCTEXT("Prev", "◀ Prev"))
					.Font(UiFont())
					.ColorAndOpacity(FSlateColor(FLinearColor::White))
				]
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(FMargin(12.0f, 0.0f))
			[
				SAssignNew(PageText, STextBlock)
				.Text(LOCTEXT("Page0", "Page 0 / 0  (0 rows)"))
				.Font(UiFont())
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			[
				SNew(SButton)
				.ButtonStyle(FAppStyle::Get(), "FlatButton")
				.OnClicked(this, &SStdbResultGrid::OnNextPage)
				[
					SNew(STextBlock)
					.Text(LOCTEXT("Next", "Next ▶"))
					.Font(UiFont())
					.ColorAndOpacity(FSlateColor(FLinearColor::White))
				]
			]
		]
	];
}
END_SLATE_FUNCTION_BUILD_OPTIMIZATION

void SStdbResultGrid::SetResult(const FStdbQueryResult& InResult)
{
	ResultProvider = nullptr;
	ApplyResultFull(InResult);
}

FStdbQueryResult SStdbResultGrid::SetResultProvider(TFunction<FStdbQueryResult()> InProvider)
{
	ResultProvider = MoveTemp(InProvider);
	FStdbQueryResult R = ResultProvider ? ResultProvider() : FStdbQueryResult();
	ApplyResultFull(R);
	return R;
}

void SStdbResultGrid::ApplyResultFull(const FStdbQueryResult& NewResult)
{
	Result = NewResult;

	RowPtrs.Reset();
	RowPtrs.Reserve(Result.Rows.Num());
	for (const TArray<FString>& Row : Result.Rows)
	{
		RowPtrs.Add(MakeShared<TArray<FString>>(Row));
	}

	CurrentPage = 0;
	RebuildColumns();
	RefreshPage();
}

void SStdbResultGrid::ApplyResultDiff(const FStdbQueryResult& NewResult)
{
	// Different shape (columns changed, e.g. a different query was provided) → full rebuild.
	if (NewResult.Columns != Result.Columns)
	{
		ApplyResultFull(NewResult);
		return;
	}

	bool bChanged = false;
	const int32 NewNum = NewResult.Rows.Num();
	const int32 OldNum = RowPtrs.Num();
	const int32 Common = FMath::Min(NewNum, OldNum);

	// Overlapping rows: replace identity only where the cells actually differ, so
	// unchanged rows keep their TSharedPtr and SListView reuses their widgets.
	for (int32 i = 0; i < Common; ++i)
	{
		if (!RowPtrs[i].IsValid() || *RowPtrs[i] != NewResult.Rows[i])
		{
			RowPtrs[i] = MakeShared<TArray<FString>>(NewResult.Rows[i]);
			bChanged = true;
		}
	}
	// Appended rows.
	for (int32 i = OldNum; i < NewNum; ++i)
	{
		RowPtrs.Add(MakeShared<TArray<FString>>(NewResult.Rows[i]));
		bChanged = true;
	}
	// Removed rows.
	if (NewNum < OldNum)
	{
		RowPtrs.SetNum(NewNum);
		bChanged = true;
	}

	if (!bChanged)
	{
		return; // Nothing actually changed — leave the grid (and page/scroll) untouched.
	}

	Result = NewResult;

	const int32 Pages = NumPages();
	if (CurrentPage >= Pages)
	{
		CurrentPage = FMath::Max(0, Pages - 1);
	}
	RefreshPage();
}

void SStdbResultGrid::RebuildColumns()
{
	if (!HeaderRow.IsValid())
	{
		return;
	}

	HeaderRow->ClearColumns();
	for (const FString& Col : Result.Columns)
	{
		HeaderRow->AddColumn(
			SHeaderRow::Column(FName(*Col))
			.FillWidth(1.0f)
			.HeaderContentPadding(FMargin(8.0f, 4.0f))
			.HeaderContent()
			[
				SNew(STextBlock)
				.Text(FText::FromString(Col))
				.Font(HeaderFont())
			]);
	}
}

void SStdbResultGrid::RefreshPage()
{
	PageItems.Reset();

	const int32 Start = CurrentPage * PageSize;
	const int32 End = FMath::Min(Start + PageSize, RowPtrs.Num());
	for (int32 i = Start; i < End; ++i)
	{
		PageItems.Add(RowPtrs[i]); // same TSharedPtr → widget reuse for unchanged rows
	}

	if (ResultList.IsValid())
	{
		ResultList->RequestListRefresh();
	}

	if (PageText.IsValid())
	{
		const int32 Pages = NumPages();
		PageText->SetText(FText::FromString(FString::Printf(
			TEXT("Page %d / %d  (%d rows)"),
			Pages == 0 ? 0 : CurrentPage + 1, Pages, RowPtrs.Num())));
	}
}

int32 SStdbResultGrid::NumPages() const
{
	return FMath::DivideAndRoundUp(RowPtrs.Num(), PageSize);
}

TSharedRef<ITableRow> SStdbResultGrid::OnGenerateRow(FRowPtr Item, const TSharedRef<STableViewBase>& OwnerTable)
{
	return SNew(SStdbGridRow, OwnerTable)
		.Item(Item)
		.Columns(&Result.Columns);
}

FReply SStdbResultGrid::OnPrevPage()
{
	if (CurrentPage > 0)
	{
		--CurrentPage;
		RefreshPage();
	}
	return FReply::Handled();
}

FReply SStdbResultGrid::OnNextPage()
{
	if (CurrentPage + 1 < NumPages())
	{
		++CurrentPage;
		RefreshPage();
	}
	return FReply::Handled();
}

FReply SStdbResultGrid::OnRefreshClicked()
{
	if (ResultProvider)
	{
		ApplyResultDiff(ResultProvider());
	}
	return FReply::Handled();
}

void SStdbResultGrid::OnLiveChanged(ECheckBoxState NewState)
{
	bLive = (NewState == ECheckBoxState::Checked);
	if (bLive)
	{
		if (!AutoRefreshHandle.IsValid())
		{
			AutoRefreshHandle = RegisterActiveTimer(
				1.0f, FWidgetActiveTimerDelegate::CreateSP(this, &SStdbResultGrid::OnAutoRefreshTick));
		}
	}
	else if (TSharedPtr<FActiveTimerHandle> Handle = AutoRefreshHandle.Pin())
	{
		UnRegisterActiveTimer(Handle.ToSharedRef());
		AutoRefreshHandle.Reset();
	}
}

EActiveTimerReturnType SStdbResultGrid::OnAutoRefreshTick(double /*InCurrentTime*/, float /*InDeltaTime*/)
{
	if (ResultProvider)
	{
		ApplyResultDiff(ResultProvider());
	}
	return bLive ? EActiveTimerReturnType::Continue : EActiveTimerReturnType::Stop;
}

#undef LOCTEXT_NAMESPACE
