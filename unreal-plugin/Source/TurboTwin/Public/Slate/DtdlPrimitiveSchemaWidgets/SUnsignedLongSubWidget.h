// Copyright 2026 Arvikasoft.

/**
 * @file SUnsignedLongSubWidget.h
 * @brief Slate widget for editing unsigned Long (uint64) primitive properties.
 */

#pragma once

#include "CoreMinimal.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SAbstractPropertyWidget.h"
#include "Widgets/Input/SNumericEntryBox.h"

/**
 * @class SUnsignedLongSubWidget
 * @brief Slate widget for displaying and editing an unsigned Long (uint64) primitive property.
 *
 * Displays a numeric entry box for 64-bit unsigned integer value editing.
 * Uses FTTcPrimitivePropertyUnsignedLongType as the backing data type.
 */
class TURBOTWIN_API SUnsignedLongSubWidget : public SAbstractPropertyWidget
{
private:
	/** Backing data for the Unsigned Long property. */
	FTTcPrimitivePropertyUnsignedLongType _Data;

	/** Numeric entry box for unsigned long value. */
	TSharedPtr<SNumericEntryBox<uint64>> _NumericEntryBox;

public:
	SLATE_BEGIN_ARGS(SUnsignedLongSubWidget)
		PRIMITIVE_WIDGET_ARGS_BODY()
		/** Initial Unsigned Long data. */
		SLATE_ARGUMENT(FTTcPrimitivePropertyUnsignedLongType, Data)
	SLATE_END_ARGS()

	/**
	 * Constructs the widget tree.
	 * @param InArgs Slate arguments containing Name, Type, ReadOnly, and Data.
	 */
	void Construct(const FArguments& InArgs);

	/**
	 * Sets the backing data and updates the UI.
	 * @param InData New Unsigned Long data.
	 */
	void SetData(const FTTcPrimitivePropertyUnsignedLongType& InData);

	/**
	 * Returns the current Unsigned Long data.
	 * @return Copy of the backing data.
	 */
	FTTcPrimitivePropertyUnsignedLongType Data() const { return _Data; }
};
