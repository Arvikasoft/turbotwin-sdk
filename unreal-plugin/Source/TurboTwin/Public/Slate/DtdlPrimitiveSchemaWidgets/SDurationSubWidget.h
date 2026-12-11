// Copyright 2026 Arvikasoft.

/**
 * @file SDurationSubWidget.h
 * @brief Slate widget for editing Duration (time span) primitive properties.
 */

#pragma once

#include "CoreMinimal.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SAbstractPropertyWidget.h"
#include "Widgets/Input/SNumericEntryBox.h"

/**
 * @class SDurationSubWidget
 * @brief Slate widget for displaying and editing a Duration (time span) primitive property.
 *
 * Displays numeric entry boxes for days, hours, minutes, seconds, and milliseconds.
 * Uses FTTcPrimitivePropertyDurationType as the backing data type.
 */
class TURBOTWIN_API SDurationSubWidget : public SAbstractPropertyWidget
{
private:
	/** Backing data for the Duration property. */
	FTTcPrimitivePropertyDurationType _Data;

	/** Numeric entry box for days. */
	TSharedPtr<SNumericEntryBox<int32>> _DaysBox;

	/** Numeric entry box for hours. */
	TSharedPtr<SNumericEntryBox<int32>> _HoursBox;

	/** Numeric entry box for minutes. */
	TSharedPtr<SNumericEntryBox<int32>> _MinutesBox;

	/** Numeric entry box for seconds. */
	TSharedPtr<SNumericEntryBox<int32>> _SecondsBox;

	/** Numeric entry box for milliseconds. */
	TSharedPtr<SNumericEntryBox<int32>> _MillisBox;

public:
	SLATE_BEGIN_ARGS(SDurationSubWidget)
		PRIMITIVE_WIDGET_ARGS_BODY()
		/** Initial Duration data. */
		SLATE_ARGUMENT(FTTcPrimitivePropertyDurationType, Data)
	SLATE_END_ARGS()

	/**
	 * Constructs the widget tree.
	 * @param InArgs Slate arguments containing Name, Type, ReadOnly, and Data.
	 */
	void Construct(const FArguments& InArgs);

	/**
	 * Sets the backing data and updates the UI.
	 * @param InData New Duration data.
	 */
	void SetData(const FTTcPrimitivePropertyDurationType& InData);

	/**
	 * Returns the current Duration data.
	 * @return Copy of the backing data.
	 */
	FTTcPrimitivePropertyDurationType Data() const { return _Data; }
};
