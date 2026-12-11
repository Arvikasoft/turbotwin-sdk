// Copyright 2026 Arvikasoft.

/**
 * @file STimeSubWidget.h
 * @brief Slate widget for editing Time (time-only) primitive properties.
 */

#pragma once

#include "CoreMinimal.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SAbstractPropertyWidget.h"
#include "Widgets/Input/SComboBox.h"

/**
 * @class STimeSubWidget
 * @brief Slate widget for displaying and editing a Time (time-only) primitive property.
 *
 * Displays combo boxes for selecting hour, minute, second, millisecond, and AM/PM.
 * Uses FTTcPrimitivePropertyTimeType as the backing data type.
 */
class TURBOTWIN_API STimeSubWidget : public SAbstractPropertyWidget
{
private:
	/** Backing data for the Time property. */
	FTTcPrimitivePropertyTimeType _Data;

	/** Whether the current time is AM (used for 12-hour format). */
	bool _bAm = false;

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
	SLATE_BEGIN_ARGS(STimeSubWidget)
		PRIMITIVE_WIDGET_ARGS_BODY()
		/** Initial Time data. */
		SLATE_ARGUMENT(FTTcPrimitivePropertyTimeType, Data)
	SLATE_END_ARGS()

	/**
	 * Constructs the widget tree.
	 * @param InArgs Slate arguments containing Name, Type, ReadOnly, and Data.
	 */
	void Construct(const FArguments& InArgs);

	/**
	 * Sets the backing data and updates the UI.
	 * @param InData New Time data.
	 */
	void SetData(const FTTcPrimitivePropertyTimeType& InData);

	/**
	 * Returns the current Time data.
	 * @return Copy of the backing data.
	 */
	FTTcPrimitivePropertyTimeType Data() const { return _Data; }
};
