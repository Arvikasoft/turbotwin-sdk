// Copyright 2026 Arvikasoft.

/**
 * @file SEnumSelectionWidget.h
 * @brief Slate widget for selecting enum values from a dropdown.
 */

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SAbstractPropertyWidget.h"
#include "Widgets/Input/SComboBox.h"
#include "StructsEnums/STDBTypeHolder.h"

/**
 * Delegate broadcast when the enum selection changes.
 * @param PropertyName Display name of the enum property.
 * @param SelectedValue The newly selected value string.
 */
DECLARE_DELEGATE_TwoParams(FOnEnumSelectionChanged, const FString& /*PropertyName*/, const FString& /*SelectedValue*/);

/**
 * @class SEnumSelectionWidget
 * @brief Slate widget for displaying and editing an Enum property via dropdown selection.
 *
 * Displays a dropdown/combobox with all available enum options.
 * Uses FSTDBEnumProperty as the backing data type.
 */
class TURBOTWIN_API SEnumSelectionWidget : public SAbstractPropertyWidget
{
private:
	/** Backing data for the Enum property. */
	FSTDBEnumProperty _Data;

	/** Options source for the combobox */
	TArray<TSharedPtr<FString>> _OptionItems;

	/** Currently selected option */
	TSharedPtr<FString> _SelectedItem;

	/** Combobox widget */
	TSharedPtr<SComboBox<TSharedPtr<FString>>> _ComboBox;

public:
	SLATE_BEGIN_ARGS(SEnumSelectionWidget)
		: _Name(TEXT(""))
		, _Type(ETTcPrimitiveSchemaTypeType::String) // Enums are not primitive, but we need a default
		, _ReadOnly(false)
		, _NameVisible(true)
		{}
		SLATE_ARGUMENT(FString, Name)
		SLATE_ARGUMENT(ETTcPrimitiveSchemaTypeType, Type)
		SLATE_ARGUMENT(bool, ReadOnly)
		SLATE_ARGUMENT(bool, NameVisible)
		/** Initial Enum data with options. */
		SLATE_ARGUMENT(FSTDBEnumProperty, Data)
	SLATE_END_ARGS()

	/**
	 * Constructs the widget tree.
	 * @param InArgs Slate arguments containing Name, ReadOnly, and Data.
	 */
	void Construct(const FArguments& InArgs);

	/**
	 * Sets the backing data and updates the UI.
	 * @param InData New Enum data with options.
	 */
	void SetData(const FSTDBEnumProperty& InData);

	/**
	 * Returns the current Enum data.
	 * @return Copy of the backing data.
	 */
	FSTDBEnumProperty Data() const { return _Data; }

	/**
	 * Returns the currently selected value.
	 * @return The selected enum value string.
	 */
	FString GetSelectedValue() const { return _Data.SelectedValue; }

	/**
	 * Identifies this as an enum widget.
	 * @return True.
	 */
	virtual bool IsEnumWidget() const override { return true; }

	/**
	 * Sets the callback for when selection changes.
	 * @param InDelegate The delegate to call when selection changes.
	 */
	void SetOnSelectionChanged(FOnEnumSelectionChanged InDelegate) { OnSelectionChangedDelegate = InDelegate; }

private:
	/** Delegate called when selection changes. */
	FOnEnumSelectionChanged OnSelectionChangedDelegate;
	/** Generates the widget for a single combobox row */
	TSharedRef<SWidget> GenerateComboBoxRow(TSharedPtr<FString> InItem);

	/** Called when selection changes */
	void OnSelectionChanged(TSharedPtr<FString> NewValue, ESelectInfo::Type SelectInfo);

	/** Gets the display text for the currently selected item */
	FText GetSelectedText() const;

	/** Refreshes option items from data */
	void RefreshOptions();
};
