// Copyright 2026 Arvikasoft.

/**
 * @file SEnumSubWidget.h
 * @brief Slate widget for displaying and editing DTDL enum types.
 */

#pragma once

#include "CoreMinimal.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/Views/SListView.h"
#include "ModuleBindings/Types/TTcEnumValueType.g.h"
#include "ModuleBindings/Types/TTcEnumStringValueType.g.h"
#include "ModuleBindings/Types/TTcEnumIntegerValueType.g.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SAbstractPropertyWidget.h"
#include "Styles/CustomSlateStyles.h"

/**
 * Delegate broadcast when an enum is modified (entry added, removed, or value changed).
 * @param PropertyName Display name of the enum property.
 * @param EnumData The complete enum data after the modification.
 */
DECLARE_DELEGATE_TwoParams(FOnEnumEntryCommitted, const FString& /*PropertyName*/, const TArray<FTTcEnumValueType>& /*EnumData*/);

class SEditableTextBox;
class SExpandableArea;
class STextBlock;

/**
 * @class SEnumSubWidget
 * @brief Slate widget for displaying and editing enum types (name-value pairs).
 *
 * Uses FTTcEnumValueType as the backing data source and supports both
 * String and Integer enum value types. Provides add/remove/clear controls
 * and an expandable list view for entry editing.
 */
class TURBOTWIN_API SEnumSubWidget : public SAbstractPropertyWidget
{
private:
	/** Backing enum data (array of tagged union enum values). */
	TArray<FTTcEnumValueType> _Data;

	/** The type of enum values (String or Integer). */
	ETTcEnumValueTag _EnumType = ETTcEnumValueTag::String;

	/** Child widgets representing each enum entry (name + value). */
	TArray<TSharedPtr<SWidget>> _EnumEntryWidgets;

	/** List view displaying the enum entries. */
	TSharedPtr<SListView<TSharedPtr<SWidget>>> _ListView;

	/** Text block showing the current entry count. */
	TSharedPtr<STextBlock> _EntriesCountTextBlock;

	/** Expandable area wrapping the list view. */
	TSharedPtr<SExpandableArea> _ExpandableArea;

	/** Whether the widget is read-only. */
	bool _bReadOnly;

	/** Whether SetData has been called at least once. */
	bool _bDataInitialized = false;

	/** Display label for the enum. */
	FText _Label;

	/**
	 * Generates a table row for a given enum entry widget.
	 * @param Item Entry widget to display.
	 * @param OwnerTable Owning list view table.
	 * @return Table row containing the entry widget and a delete button.
	 */
	TSharedRef<ITableRow> GenerateEnumEntryRow(TSharedPtr<SWidget> Item, const TSharedRef<STableViewBase>& OwnerTable);

	/**
	 * Adds a new default entry to the enum and refreshes the UI.
	 */
	void AddEnumEntry();

	/**
	 * Removes the entry at the given index and refreshes the UI.
	 * @param Index Zero-based index of the entry to remove.
	 */
	void RemoveEnumEntry(int32 Index);

	/**
	 * Clears all entries from the enum and refreshes the UI.
	 */
	void ClearEnumEntries();

	/**
	 * Collects current values from child widgets back into _Data.
	 */
	void UpdateEnumDataFromWidgets();

	/**
	 * Builds child widgets from the current _Data contents.
	 */
	void PopulateUIFromEnumData();

	/**
	 * Creates an entry widget (name + value) for the given index.
	 * @param ItemIndex Index of the entry (used to fetch initial values).
	 * @return Shared pointer to the created widget, or nullptr on failure.
	 */
	TSharedPtr<SWidget> CreateWidgetForEnumEntry(int32 ItemIndex);

	/**
	 * Creates a name text box widget.
	 * @param Name Initial name value.
	 * @return Shared pointer to the created name widget.
	 */
	TSharedPtr<SEditableTextBox> CreateNameWidget(const FString& Name);

	/**
	 * Creates a value text box widget for string enums.
	 * @param Value Initial value.
	 * @return Shared pointer to the created value widget.
	 */
	TSharedPtr<SEditableTextBox> CreateStringValueWidget(const FString& Value);

	/**
	 * Creates a value text box widget for integer enums.
	 * @param Value Initial value.
	 * @return Shared pointer to the created value widget.
	 */
	TSharedPtr<SEditableTextBox> CreateIntegerValueWidget(int32 Value);


	/**
	 * Updates the entries count text block to reflect the current entry count.
	 */
	void UpdateEntriesCountText();

public:
	SLATE_BEGIN_ARGS(SEnumSubWidget)
		: _bReadOnly(false)
		, _Label(FText::GetEmpty())
		, _EnumType(ETTcEnumValueTag::String)
	{}
		/** If true, the enum cannot be edited. */
		SLATE_ARGUMENT(bool, bReadOnly)
		/** Display label shown in the header. */
		SLATE_ARGUMENT(FText, Label)
		/** The type of enum values (String or Integer). */
		SLATE_ARGUMENT(ETTcEnumValueTag, EnumType)
	SLATE_END_ARGS()

	/**
	 * Constructs the widget tree.
	 * @param InArgs Slate arguments containing bReadOnly, Label, and EnumType.
	 */
	void Construct(const FArguments& InArgs);

	/**
	 * Sets the backing enum data and rebuilds the UI.
	 * @param InData Enum data to display.
	 */
	void SetData(const TArray<FTTcEnumValueType>& InData);

	/**
	 * Returns the current enum data (may be stale until RefreshDataFromWidgets is called).
	 * @return Copy of the backing enum data.
	 */
	TArray<FTTcEnumValueType> GetData() const { return _Data; }

	/**
	 * Returns the enum value type (String or Integer).
	 * @return Enum type tag.
	 */
	ETTcEnumValueTag GetEnumType() const { return _EnumType; }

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
	 * Identifies this widget as an enum widget (overrides base).
	 * @return Always true.
	 */
	virtual bool IsEnumWidget() const { return true; }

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
	 * Sets the callback for enum entry commits.
	 * @param InDelegate The delegate to call when the enum is modified.
	 */
	void SetOnEnumEntryCommitted(FOnEnumEntryCommitted InDelegate) { OnEnumEntryCommitted = InDelegate; }

	/**
	 * Broadcasts an enum entry commit with current enum data.
	 * Called when user modifies the enum (add, remove, or value change via Enter).
	 */
	void BroadcastEnumEntryCommitted();

	/** Virtual destructor. */
	virtual ~SEnumSubWidget() = default;

private:
	/** Delegate called when the enum is modified. */
	FOnEnumEntryCommitted OnEnumEntryCommitted;
};


