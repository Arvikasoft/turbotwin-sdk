// Copyright 2026 Arvikasoft.

/**
 * @file SDoubleSubWidget.h
 * @brief Slate widget for editing Double (64-bit) primitive properties.
 */

#pragma once

#include "CoreMinimal.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SAbstractPropertyWidget.h"
#include "Widgets/Input/SNumericEntryBox.h"

/**
 * @class SDoubleSubWidget
 * @brief Slate widget for displaying and editing a Double (64-bit) primitive property.
 *
 * Displays a numeric entry box for double-precision floating-point value editing.
 * Uses FTTcPrimitivePropertyDoubleType as the backing data type.
 */
class TURBOTWIN_API SDoubleSubWidget : public SAbstractPropertyWidget
{
private:
	/** Backing data for the Double property. */
	FTTcPrimitivePropertyDoubleType _Data;

	/** Numeric entry box for double value. */
	TSharedPtr<SNumericEntryBox<double>> _NumericEntryBox;

public:
	SLATE_BEGIN_ARGS(SDoubleSubWidget)
		PRIMITIVE_WIDGET_ARGS_BODY()
		/** Initial Double data. */
		SLATE_ARGUMENT(FTTcPrimitivePropertyDoubleType, Data)
	SLATE_END_ARGS()

	/**
	 * Constructs the widget tree.
	 * @param InArgs Slate arguments containing Name, Type, ReadOnly, and Data.
	 */
	void Construct(const FArguments& InArgs);

	/**
	 * Sets the backing data and updates the UI.
	 * @param InData New Double data.
	 */
	void SetData(const FTTcPrimitivePropertyDoubleType& InData);

	/**
	 * Returns the current Double data.
	 * @return Copy of the backing data.
	 */
	FTTcPrimitivePropertyDoubleType Data() const { return _Data; }

	/**
	 * Sets the widget value from a string representation.
	 * @param StringValue String value to parse and set.
	 */
	virtual void SetValueFromString(const FString& StringValue) override;
};
