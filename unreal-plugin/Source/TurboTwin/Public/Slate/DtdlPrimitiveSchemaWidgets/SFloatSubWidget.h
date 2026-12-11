// Copyright 2026 Arvikasoft.

/**
 * @file SFloatSubWidget.h
 * @brief Slate widget for editing Float (32-bit) primitive properties.
 */

#pragma once

#include "CoreMinimal.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SAbstractPropertyWidget.h"
#include "Widgets/Input/SNumericEntryBox.h"

/**
 * @class SFloatSubWidget
 * @brief Slate widget for displaying and editing a Float (32-bit) primitive property.
 *
 * Displays a numeric entry box for single-precision floating-point value editing.
 * Uses FTTcPrimitivePropertyFloatType as the backing data type.
 */
class TURBOTWIN_API SFloatSubWidget : public SAbstractPropertyWidget
{
private:
	/** Backing data for the Float property. */
	FTTcPrimitivePropertyFloatType _Data;

	/** Numeric entry box for float value. */
	TSharedPtr<SNumericEntryBox<float>> _NumericEntryBox;

public:
	SLATE_BEGIN_ARGS(SFloatSubWidget)
		PRIMITIVE_WIDGET_ARGS_BODY()
		/** Initial Float data. */
		SLATE_ARGUMENT(FTTcPrimitivePropertyFloatType, Data)
	SLATE_END_ARGS()

	/**
	 * Constructs the widget tree.
	 * @param InArgs Slate arguments containing Name, Type, ReadOnly, and Data.
	 */
	void Construct(const FArguments& InArgs);

	/**
	 * Sets the backing data and updates the UI.
	 * @param InData New Float data.
	 */
	void SetData(const FTTcPrimitivePropertyFloatType& InData);

	/**
	 * Returns the current Float data.
	 * @return Copy of the backing data.
	 */
	FTTcPrimitivePropertyFloatType Data() const { return _Data; }

	/**
	 * Sets the widget value from a string representation.
	 * @param StringValue String value to parse and set.
	 */
	virtual void SetValueFromString(const FString& StringValue) override;
};
