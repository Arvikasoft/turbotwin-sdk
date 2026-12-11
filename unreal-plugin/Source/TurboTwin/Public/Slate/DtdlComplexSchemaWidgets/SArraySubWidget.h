// Copyright 2026 Arvikasoft.

/**
 * @file SArraySubWidget.h
 * @brief Slate widget for displaying and editing arrays of primitive types.
 */

#pragma once

#include "CoreMinimal.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/Views/SListView.h"
#include "ModuleBindings/Types/TTcArrayValueType.g.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SBooleanSubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SIntegerSubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SStringSubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SAbstractPropertyWidget.h"

/**
 * Delegate broadcast when an array is modified (element added, removed, or value changed).
 * @param PropertyName Display name of the array property.
 * @param ArrayData The complete array data after the modification.
 */
DECLARE_DELEGATE_TwoParams(FOnArrayEntryCommitted, const FString& /*PropertyName*/, const FTTcArrayValueType& /*ArrayData*/);

/**
 * @class SArraySubWidget
 * @brief Slate widget for displaying and editing arrays of primitive types.
 *
 * Uses FTTcArrayValueType as the backing data source and supports all primitive
 * array types defined by ETTcArrayValueTag. Provides add/remove/clear controls
 * and an expandable list view for element editing.
 */
class TURBOTWIN_API SArraySubWidget : public SAbstractPropertyWidget
{
private:
	/** Backing array data (tagged union of all supported primitive arrays). */
	FTTcArrayValueType _Data;

	/** Child widgets representing each array element. */
	TArray<TSharedPtr<SWidget>> _ArrayItemWidgets;

	/** List view displaying the array elements. */
	TSharedPtr<SListView<TSharedPtr<SWidget>>> _ListView;

	/** Text block showing the current element count. */
	TSharedPtr<STextBlock> _EntriesCountTextBlock;

	/** Expandable area wrapping the list view. */
	TSharedPtr<SExpandableArea> _ExpandableArea;

	/** Whether the widget is read-only. */
	bool _bReadOnly;

	/** Whether SetData has been called at least once. */
	bool _bDataInitialized = false;

	/** Display label for the array. */
	FText _Label;

	/**
	 * Generates a table row for a given array element widget.
	 * @param Item Element widget to display.
	 * @param OwnerTable Owning list view table.
	 * @return Table row containing the element widget and a delete button.
	 */
	TSharedRef<ITableRow> GenerateArrayItemRow(TSharedPtr<SWidget> Item, const TSharedRef<STableViewBase>& OwnerTable);

	/**
	 * Adds a new default element to the array and refreshes the UI.
	 */
	void AddArrayItem();

	/**
	 * Removes the element at the given index and refreshes the UI.
	 * @param Index Zero-based index of the element to remove.
	 */
	void RemoveArrayItem(int32 Index);

	/**
	 * Clears all elements from the array and refreshes the UI.
	 */
	void ClearArrayItems();

	/**
	 * Collects current values from child widgets back into _Data.
	 */
	void UpdateArrayDataFromWidgets();

	/**
	 * Builds child widgets from the current _Data contents.
	 */
	void PopulateUIFromArrayData();

	/**
	 * Creates an appropriate primitive widget for the given array type and index.
	 * @param ArrayType Tag indicating the element type.
	 * @param ItemIndex Index of the element (used to fetch initial value).
	 * @return Shared pointer to the created widget, or nullptr on failure.
	 */
	TSharedPtr<SWidget> CreateWidgetForArrayType(ETTcArrayValueTag ArrayType, int32 ItemIndex);

	/**
	 * Sets up the value commit callback on a child widget.
	 * When the child widget commits (Enter pressed), broadcasts the array update.
	 * @param Widget The widget to set up the callback on.
	 * @return The same widget for chaining.
	 */
	TSharedPtr<SWidget> SetupChildValueCommitCallback(TSharedPtr<SWidget> Widget);


	/**
	 * Updates the entries count text block to reflect the current element count.
	 */
	void UpdateEntriesCountText();

public:
	SLATE_BEGIN_ARGS(SArraySubWidget)
		: _bReadOnly(false)
		, _Label(FText::GetEmpty())
	{}
		/** If true, the array cannot be edited. */
		SLATE_ARGUMENT(bool, bReadOnly)
		/** Display label shown in the header. */
		SLATE_ARGUMENT(FText, Label)
	SLATE_END_ARGS()

	/**
	 * Constructs the widget tree.
	 * @param InArgs Slate arguments containing bReadOnly and Label.
	 */
	void Construct(const FArguments& InArgs);

	/**
	 * Sets the backing array data and rebuilds the UI.
	 * @param InData Array data to display.
	 */
	void SetData(const FTTcArrayValueType& InData);

	/**
	 * Returns the current array data (may be stale until RefreshDataFromWidgets is called).
	 * @return Copy of the backing array data.
	 */
	FTTcArrayValueType GetData() const { return _Data; }

	/**
	 * Checks whether SetData has been called at least once.
	 * @return True if data has been initialized.
	 */
	bool IsDataInitialized() const { return _bDataInitialized; }

	/**
	 * Returns the display label.
	 * @return Label text.
	 */
	FText GetLabel() const { return _Label; }

	/**
	 * Identifies this widget as an array widget (overrides base).
	 * @return Always true.
	 */
	virtual bool IsArrayWidget() const override { return true; }

	/**
	 * Pulls the latest values from child widgets into _Data.
	 * Call before GetData to ensure up-to-date values.
	 */
	void RefreshDataFromWidgets();

	/**
	 * Returns the property name (overrides base to use label).
	 * @return Property name from label.
	 */
	virtual FString GetPropertyName() const override { return _Label.ToString(); }

	/**
	 * Sets the callback for array entry commits.
	 * @param InDelegate The delegate to call when the array is modified.
	 */
	void SetOnArrayEntryCommitted(FOnArrayEntryCommitted InDelegate) { OnArrayEntryCommitted = InDelegate; }

	/**
	 * Broadcasts an array entry commit with current array data.
	 * Called when user modifies the array (add, remove, or value change via Enter).
	 */
	void BroadcastArrayEntryCommitted();

	/** Virtual destructor. */
	virtual ~SArraySubWidget() = default;

private:
	/** Delegate called when the array is modified. */
	FOnArrayEntryCommitted OnArrayEntryCommitted;
};
