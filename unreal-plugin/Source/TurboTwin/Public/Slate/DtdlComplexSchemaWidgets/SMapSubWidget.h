// Copyright 2026 Arvikasoft.

/**
 * @file SMapSubWidget.h
 * @brief Slate widget for displaying and editing DTDL map types.
 */

#pragma once

#include "CoreMinimal.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/Views/SListView.h"
#include "ModuleBindings/Types/TTcMapValueType.g.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SAbstractPropertyWidget.h"
#include "Styles/CustomSlateStyles.h"

/**
 * Delegate broadcast when a map entry (key-value pair) is committed.
 * @param PropertyName Display name of the map property.
 * @param MapData The complete map data after the entry was updated.
 */
DECLARE_DELEGATE_TwoParams(FOnMapEntryCommitted, const FString& /*PropertyName*/, const FTTcMapValueType& /*MapData*/);

/**
 * @class SMapSubWidget
 * @brief Slate widget for displaying and editing map types (key-value pairs).
 *
 * Uses FTTcMapValueType as the backing data source and supports all primitive
 * value types defined by ETTcMapValueTag. Provides add/remove/clear controls
 * and an expandable list view for entry editing.
 */
class TURBOTWIN_API SMapSubWidget : public SAbstractPropertyWidget
{
private:
	/** Backing map data (tagged union of all supported key-value pair arrays). */
	FTTcMapValueType _Data;

	/** Child widgets representing each map entry (key + value). */
	TArray<TSharedPtr<SWidget>> _MapEntryWidgets;

	/** List view displaying the map entries. */
	TSharedPtr<SListView<TSharedPtr<SWidget>>> _ListView;

	/** Text block showing the current entry count. */
	TSharedPtr<STextBlock> _EntriesCountTextBlock;

	/** Expandable area wrapping the list view. */
	TSharedPtr<SExpandableArea> _ExpandableArea;

	/** Whether the widget is read-only. */
	bool _bReadOnly;

	/** Whether SetData has been called at least once. */
	bool _bDataInitialized = false;

	/** Display label for the map. */
	FText _Label;

	/**
	 * Generates a table row for a given map entry widget.
	 * @param Item Entry widget to display.
	 * @param OwnerTable Owning list view table.
	 * @return Table row containing the entry widget and a delete button.
	 */
	TSharedRef<ITableRow> GenerateMapEntryRow(TSharedPtr<SWidget> Item, const TSharedRef<STableViewBase>& OwnerTable);

	/**
	 * Adds a new default entry to the map and refreshes the UI.
	 */
	void AddMapEntry();

	/**
	 * Removes the entry at the given index and refreshes the UI.
	 * @param Index Zero-based index of the entry to remove.
	 */
	void RemoveMapEntry(int32 Index);

	/**
	 * Clears all entries from the map and refreshes the UI.
	 */
	void ClearMapEntries();

	/**
	 * Collects current values from child widgets back into _Data.
	 */
	void UpdateMapDataFromWidgets();

	/**
	 * Builds child widgets from the current _Data contents.
	 */
	void PopulateUIFromMapData();

	/**
	 * Creates an appropriate entry widget (key + value) for the given map type and index.
	 * @param MapType Tag indicating the value type.
	 * @param ItemIndex Index of the entry (used to fetch initial values).
	 * @return Shared pointer to the created widget, or nullptr on failure.
	 */
	TSharedPtr<SWidget> CreateWidgetForMapType(ETTcMapValueTag MapType, int32 ItemIndex);

	/**
	 * Creates a key text box widget.
	 * @param Key Initial key value.
	 * @return Shared pointer to the created key widget.
	 */
	TSharedPtr<SEditableTextBox> CreateKeyWidget(const FString& Key);


	/**
	 * Updates the entries count text block to reflect the current entry count.
	 */
	void UpdateEntriesCountText();

public:
	SLATE_BEGIN_ARGS(SMapSubWidget)
		: _bReadOnly(false)
		, _Label(FText::GetEmpty())
	{}
		/** If true, the map cannot be edited. */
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
	 * Sets the backing map data and rebuilds the UI.
	 * @param InData Map data to display.
	 */
	void SetData(const FTTcMapValueType& InData);

	/**
	 * Returns the current map data (may be stale until RefreshDataFromWidgets is called).
	 * @return Copy of the backing map data.
	 */
	FTTcMapValueType GetData() const { return _Data; }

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
	 * Returns the property name (overrides base to use label).
	 * @return Property name from label.
	 */
	virtual FString GetPropertyName() const override { return _Label.ToString(); }

	/**
	 * Identifies this widget as a map widget (overrides base).
	 * @return Always true.
	 */
	virtual bool IsMapWidget() const override { return true; }

	/**
	 * Pulls the latest values from child widgets into _Data.
	 * Call before GetData to ensure up-to-date values.
	 */
	void RefreshDataFromWidgets();

	/**
	 * Sets the callback for map entry commits (key-value pair submitted).
	 * @param InDelegate The delegate to call when an entry is committed.
	 */
	void SetOnMapEntryCommitted(FOnMapEntryCommitted InDelegate) { OnMapEntryCommitted = InDelegate; }

	/**
	 * Broadcasts a map entry commit with current map data.
	 * Called when user presses Enter in a value field.
	 */
	void BroadcastMapEntryCommitted();

	/** Virtual destructor. */
	virtual ~SMapSubWidget() = default;

private:
	/** Delegate called when a map entry is committed. */
	FOnMapEntryCommitted OnMapEntryCommitted;
};