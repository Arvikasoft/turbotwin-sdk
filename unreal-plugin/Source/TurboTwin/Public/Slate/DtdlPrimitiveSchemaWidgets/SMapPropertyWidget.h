// Copyright 2026 Arvikasoft.

/**
 * @file SMapPropertyWidget.h
 * @brief Slate widget for editing Map properties.
 */

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SAbstractPropertyWidget.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Views/SListView.h"
#include "StructsEnums/STDBTypeHolder.h"

/** Simple struct to hold a key-value pair for display */
struct FMapKeyValuePair
{
	FString Key;
	FString Value;

	FMapKeyValuePair() = default;
	FMapKeyValuePair(const FString& InKey, const FString& InValue)
		: Key(InKey), Value(InValue) {}
};

/**
 * @class SMapPropertyWidget
 * @brief Slate widget for displaying and editing Map properties.
 *
 * Displays key-value pairs as a list with add/remove functionality.
 * Uses FSTDBMapProperty as the backing data type.
 */
class TURBOTWIN_API SMapPropertyWidget : public SAbstractPropertyWidget
{
private:
	/** Backing data for the Map property. */
	FSTDBMapProperty _Data;

	/** Key-value pairs for display */
	TArray<TSharedPtr<FMapKeyValuePair>> _Pairs;

	/** List view widget */
	TSharedPtr<SListView<TSharedPtr<FMapKeyValuePair>>> _ListView;

public:
	SLATE_BEGIN_ARGS(SMapPropertyWidget)
		: _Name(TEXT(""))
		, _Type(ETTcPrimitiveSchemaTypeType::String)
		, _ReadOnly(false)
		, _NameVisible(true)
		{}
		SLATE_ARGUMENT(FString, Name)
		SLATE_ARGUMENT(ETTcPrimitiveSchemaTypeType, Type)
		SLATE_ARGUMENT(bool, ReadOnly)
		SLATE_ARGUMENT(bool, NameVisible)
		/** Initial Map data. */
		SLATE_ARGUMENT(FSTDBMapProperty, Data)
	SLATE_END_ARGS()

	/**
	 * Constructs the widget tree.
	 * @param InArgs Slate arguments containing Name, ReadOnly, and Data.
	 */
	void Construct(const FArguments& InArgs);

	/**
	 * Sets the backing data and updates the UI.
	 * @param InData New Map data.
	 */
	void SetData(const FSTDBMapProperty& InData);

	/**
	 * Returns the current Map data.
	 * @return Copy of the backing data.
	 */
	FSTDBMapProperty Data() const { return _Data; }

	virtual bool IsMapWidget() const override { return true; }

private:
	/** Generates a row for the list view */
	TSharedRef<ITableRow> GenerateRow(TSharedPtr<FMapKeyValuePair> Item, const TSharedRef<STableViewBase>& OwnerTable);

	/** Refreshes the pairs from the data */
	void RefreshPairs();

	/** Adds a new key-value pair */
	FReply OnAddClicked();

	/** Removes a key-value pair */
	void OnRemoveClicked(TSharedPtr<FMapKeyValuePair> Item);

	/** Called when a key is changed */
	void OnKeyChanged(const FText& NewText, TSharedPtr<FMapKeyValuePair> Item);

	/** Called when a value is changed */
	void OnValueChanged(const FText& NewText, TSharedPtr<FMapKeyValuePair> Item);

	/** Syncs _Data.Data from _Pairs */
	void SyncDataFromPairs();
};
