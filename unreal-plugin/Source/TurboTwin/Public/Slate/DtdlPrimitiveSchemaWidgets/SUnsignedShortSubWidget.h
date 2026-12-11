// Copyright 2026 Arvikasoft.

/**
 * @file SUnsignedShortSubWidget.h
 * @brief Slate widget for editing unsigned Short (uint16) primitive properties.
 */

#pragma once

#include "CoreMinimal.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SAbstractPropertyWidget.h"
#include "Widgets/Input/SNumericEntryBox.h"

/**
 * @class SUnsignedShortSubWidget
 * @brief Slate widget for displaying and editing an unsigned Short (uint16) primitive property.
 *
 * Displays a numeric entry box for unsigned short value editing in the range [0, 65535].
 * Uses FTTcPrimitivePropertyUnsignedShortType as the backing data type.
 */
class TURBOTWIN_API SUnsignedShortSubWidget : public SAbstractPropertyWidget
{
private:
	/** Backing data for the Unsigned Short property. */
	FTTcPrimitivePropertyUnsignedShortType _Data;

	/** Numeric entry box for unsigned short value. */
	TSharedPtr<SNumericEntryBox<uint16>> _NumericEntryBox;

public:
	SLATE_BEGIN_ARGS(SUnsignedShortSubWidget)
		PRIMITIVE_WIDGET_ARGS_BODY()
		/** Initial Unsigned Short data. */
		SLATE_ARGUMENT(FTTcPrimitivePropertyUnsignedShortType, Data)
	SLATE_END_ARGS()

	/**
	 * Constructs the widget tree.
	 * @param InArgs Slate arguments containing Name, Type, ReadOnly, and Data.
	 */
	void Construct(const FArguments& InArgs);

	/**
	 * Sets the backing data and updates the UI.
	 * @param InData New Unsigned Short data.
	 */
	void SetData(const FTTcPrimitivePropertyUnsignedShortType& InData);

	/**
	 * Returns the current Unsigned Short data.
	 * @return Copy of the backing data.
	 */
	FTTcPrimitivePropertyUnsignedShortType Data() const { return _Data; }
};
