// Copyright 2026 Arvikasoft.

/**
 * @file SUnsignedIntegerSubWidget.h
 * @brief Slate widget for editing unsigned Integer (uint32) primitive properties.
 */

#pragma once

#include "CoreMinimal.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SAbstractPropertyWidget.h"
#include "Widgets/Input/SNumericEntryBox.h"

/**
 * @class SUnsignedIntegerSubWidget
 * @brief Slate widget for displaying and editing an unsigned Integer (uint32) primitive property.
 *
 * Displays a numeric entry box for unsigned integer value editing.
 * Uses FTTcPrimitivePropertyUnsignedIntegerType as the backing data type.
 */
class TURBOTWIN_API SUnsignedIntegerSubWidget : public SAbstractPropertyWidget
{
private:
	/** Backing data for the Unsigned Integer property. */
	FTTcPrimitivePropertyUnsignedIntegerType _Data;

	/** Numeric entry box for unsigned integer value. */
	TSharedPtr<SNumericEntryBox<uint32>> _NumericEntryBox;

public:
	SLATE_BEGIN_ARGS(SUnsignedIntegerSubWidget)
		PRIMITIVE_WIDGET_ARGS_BODY()
		/** Initial Unsigned Integer data. */
		SLATE_ARGUMENT(FTTcPrimitivePropertyUnsignedIntegerType, Data)
	SLATE_END_ARGS()

	/**
	 * Constructs the widget tree.
	 * @param InArgs Slate arguments containing Name, Type, ReadOnly, and Data.
	 */
	void Construct(const FArguments& InArgs);

	/**
	 * Sets the backing data and updates the UI.
	 * @param InData New Unsigned Integer data.
	 */
	void SetData(const FTTcPrimitivePropertyUnsignedIntegerType& InData);

	/**
	 * Returns the current Unsigned Integer data.
	 * @return Copy of the backing data.
	 */
	FTTcPrimitivePropertyUnsignedIntegerType Data() const { return _Data; }
};
