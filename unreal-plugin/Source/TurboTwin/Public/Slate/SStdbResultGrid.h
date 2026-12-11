// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Views/STableViewBase.h"
#include "Widgets/Views/STableRow.h"
#include "Styling/SlateTypes.h"
#include "Query/StdbCacheQuery.h"

class SHeaderRow;
class STextBlock;
class ITableRow;
template <typename ItemType> class SListView;

/**
 * Reusable, auto-generated results grid for a FStdbQueryResult: columns follow the
 * result, rows paginate 20/page, cells are bordered (grid lines).
 *
 * Live refresh: callers pass a result *provider* (SetResultProvider) — a closure that
 * re-runs the query against the cache. The Refresh button and the "Live" auto-refresh
 * toggle (1s) re-invoke it and apply the result with a row-level diff: unchanged rows
 * keep their TSharedPtr (so SListView reuses their widgets and they're skipped), only
 * changed rows regenerate, and if nothing changed the grid is left untouched.
 */
class TURBOTWIN_API SStdbResultGrid : public SCompoundWidget
{
public:
	using FRowPtr = TSharedPtr<TArray<FString>>;

	SLATE_BEGIN_ARGS(SStdbResultGrid) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** Set static data with no live-refresh source (Refresh/Live become no-ops). */
	void SetResult(const FStdbQueryResult& InResult);

	/** Set the closure that Refresh()/Live re-run; applies it once now and returns that result. */
	FStdbQueryResult SetResultProvider(TFunction<FStdbQueryResult()> InProvider);

private:
	// Full rebuild (columns + all rows, reset to page 0).
	void ApplyResultFull(const FStdbQueryResult& NewResult);
	// Row-level diff: update only changed rows, keep page; no-op if nothing changed.
	void ApplyResultDiff(const FStdbQueryResult& NewResult);

	void RebuildColumns();
	void RefreshPage();
	int32 NumPages() const;

	TSharedRef<ITableRow> OnGenerateRow(FRowPtr Item, const TSharedRef<STableViewBase>& OwnerTable);
	FReply OnPrevPage();
	FReply OnNextPage();
	FReply OnRefreshClicked();
	void OnLiveChanged(ECheckBoxState NewState);
	EActiveTimerReturnType OnAutoRefreshTick(double InCurrentTime, float InDeltaTime);

	TSharedPtr<SHeaderRow> HeaderRow;
	TSharedPtr<SListView<FRowPtr>> ResultList;
	TSharedPtr<STextBlock> PageText;

	/** Authoritative columns/metadata; Result.Rows mirrors RowPtrs. */
	FStdbQueryResult Result;
	/** Identity-stable per-row pointers (one per Result row); unchanged rows keep identity. */
	TArray<FRowPtr> RowPtrs;
	/** Current page's slice of RowPtrs. */
	TArray<FRowPtr> PageItems;
	int32 CurrentPage = 0;

	/** Re-run by Refresh()/Live; null when data was set via SetResult(). */
	TFunction<FStdbQueryResult()> ResultProvider;
	bool bLive = false;
	TWeakPtr<FActiveTimerHandle> AutoRefreshHandle;

	static constexpr int32 PageSize = 20;
};
