// Copyright 2026 Arvikasoft.

/**
 * @file SDateSubWidget.h
 * @brief Slate widget for editing Date (date-only) primitive properties.
 */

#pragma once

#include "CoreMinimal.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SAbstractPropertyWidget.h"
#include "Widgets/Input/SComboBox.h"

/**
 * @class SDateSubWidget
 * @brief Slate widget for displaying and editing a Date (date-only) primitive property.
 *
 * Displays combo boxes for selecting day, month, and year.
 * Uses FTTcPrimitivePropertyDateType as the backing data type.
 */
class TURBOTWIN_API SDateSubWidget : public SAbstractPropertyWidget
{
private:
	/** Backing data for the Date property. */
	FTTcPrimitivePropertyDateType _Data;

	/** Combo box for day selection (1-31). */
	TSharedPtr<SComboBox<TSharedPtr<FString>>> _DayComboBox;

	/** Combo box for month selection (1-12). */
	TSharedPtr<SComboBox<TSharedPtr<FString>>> _MonthComboBox;

	/** Combo box for year selection. */
	TSharedPtr<SComboBox<TSharedPtr<FString>>> _YearComboBox;

	/** Options for day combo box. */
	TArray<TSharedPtr<FString>> _DayOptions;

	/** Options for month combo box. */
	TArray<TSharedPtr<FString>> _MonthOptions;

	/** Options for year combo box. */
	TArray<TSharedPtr<FString>> _YearOptions;

	/**
	 * Initializes all combo box options.
	 */
	void InitializeOptions();

public:
	SLATE_BEGIN_ARGS(SDateSubWidget)
		PRIMITIVE_WIDGET_ARGS_BODY()
		/** Initial Date data. */
		SLATE_ARGUMENT(FTTcPrimitivePropertyDateType, Data)
	SLATE_END_ARGS()

	/**
	 * Constructs the widget tree.
	 * @param InArgs Slate arguments containing Name, Type, ReadOnly, and Data.
	 */
	void Construct(const FArguments& InArgs);

	/**
	 * Sets the backing data and updates the UI.
	 * @param InData New Date data.
	 */
	void SetData(const FTTcPrimitivePropertyDateType& InData);

	/**
	 * Returns the current Date data.
	 * @return Copy of the backing data.
	 */
	FTTcPrimitivePropertyDateType Data() const { return _Data; }
};
