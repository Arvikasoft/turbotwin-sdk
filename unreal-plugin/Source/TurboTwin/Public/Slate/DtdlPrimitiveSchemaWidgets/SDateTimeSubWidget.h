// Copyright 2026 Arvikasoft.

/**
 * @file SDateTimeSubWidget.h
 * @brief Slate widget for editing DateTime primitive properties.
 */

#pragma once

#include "CoreMinimal.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SAbstractPropertyWidget.h"
#include "Widgets/Input/SComboBox.h"

/**
 * @class SDateTimeSubWidget
 * @brief Slate widget for displaying and editing a DateTime primitive property.
 *
 * Displays combo boxes for selecting day, month, year, hour, minute, second,
 * millisecond, and AM/PM. Uses FTTcPrimitivePropertyDateTimeType as the backing data type.
 */
class TURBOTWIN_API SDateTimeSubWidget : public SAbstractPropertyWidget
{
private:
	/** Backing data for the DateTime property. */
	FTTcPrimitivePropertyDateTimeType _Data;

	/** Whether the current time is AM (used for 12-hour format). */
	bool _bAm = false;

	/** Combo box for day selection (1-31). */
	TSharedPtr<SComboBox<TSharedPtr<FString>>> _DayComboBox;

	/** Combo box for month selection (1-12). */
	TSharedPtr<SComboBox<TSharedPtr<FString>>> _MonthComboBox;

	/** Combo box for year selection. */
	TSharedPtr<SComboBox<TSharedPtr<FString>>> _YearComboBox;

	/** Combo box for hour selection (1-12 or 0-23). */
	TSharedPtr<SComboBox<TSharedPtr<FString>>> _HourComboBox;

	/** Combo box for minute selection (0-59). */
	TSharedPtr<SComboBox<TSharedPtr<FString>>> _MinuteComboBox;

	/** Combo box for second selection (0-59). */
	TSharedPtr<SComboBox<TSharedPtr<FString>>> _SecondComboBox;

	/** Combo box for millisecond selection (0-999). */
	TSharedPtr<SComboBox<TSharedPtr<FString>>> _MillisecondComboBox;

	/** Combo box for AM/PM selection. */
	TSharedPtr<SComboBox<TSharedPtr<FString>>> _AmPmComboBox;

	/** Options for day combo box. */
	TArray<TSharedPtr<FString>> _DayOptions;

	/** Options for month combo box. */
	TArray<TSharedPtr<FString>> _MonthOptions;

	/** Options for year combo box. */
	TArray<TSharedPtr<FString>> _YearOptions;

	/** Options for hour combo box. */
	TArray<TSharedPtr<FString>> _HourOptions;

	/** Options for minute combo box. */
	TArray<TSharedPtr<FString>> _MinuteOptions;

	/** Options for second combo box. */
	TArray<TSharedPtr<FString>> _SecondOptions;

	/** Options for millisecond combo box. */
	TArray<TSharedPtr<FString>> _MillisecondOptions;

	/** Options for AM/PM combo box. */
	TArray<TSharedPtr<FString>> _AmPmOptions;

	/**
	 * Initializes all combo box options.
	 */
	void InitializeOptions();

public:
	SLATE_BEGIN_ARGS(SDateTimeSubWidget)
		PRIMITIVE_WIDGET_ARGS_BODY()
		/** Initial DateTime data. */
		SLATE_ARGUMENT(FTTcPrimitivePropertyDateTimeType, Data)
	SLATE_END_ARGS()

	/**
	 * Constructs the widget tree.
	 * @param InArgs Slate arguments containing Name, Type, ReadOnly, and Data.
	 */
	void Construct(const FArguments& InArgs);

	/**
	 * Sets the backing data and updates the UI.
	 * @param InData New DateTime data.
	 */
	void SetData(const FTTcPrimitivePropertyDateTimeType& InData);

	/**
	 * Returns the current DateTime data.
	 * @return Copy of the backing data.
	 */
	FTTcPrimitivePropertyDateTimeType Data() const { return _Data; }
};
