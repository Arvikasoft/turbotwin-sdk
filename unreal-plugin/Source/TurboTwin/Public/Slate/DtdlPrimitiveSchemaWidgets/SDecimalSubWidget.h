// Copyright 2026 Arvikasoft.

/**
 * @file SDecimalSubWidget.h
 * @brief Slate widget for editing Decimal (arbitrary-precision) primitive properties.
 */

#pragma once

#include "CoreMinimal.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SAbstractPropertyWidget.h"
#include "Widgets/Input/SEditableTextBox.h"

/**
 * @class SDecimalSubWidget
 * @brief Slate widget for displaying and editing a Decimal (arbitrary-precision) primitive property.
 *
 * Displays a text box for string-based decimal value editing (e.g., "123.456789").
 * Validates input to ensure it represents a valid decimal number.
 * Uses FTTcPrimitivePropertyDecimalType as the backing data type.
 */
class TURBOTWIN_API SDecimalSubWidget : public SAbstractPropertyWidget
{
private:
	/** Backing data for the Decimal property. */
	FTTcPrimitivePropertyDecimalType _Data;

	/** Editable text box for decimal string. */
	TSharedPtr<SEditableTextBox> _TextBox;

	/**
	 * Validates whether a string represents a valid decimal number.
	 * @param InString String to validate.
	 * @return True if valid decimal format.
	 */
	static bool IsValidDecimalString(const FString& InString);

public:
	SLATE_BEGIN_ARGS(SDecimalSubWidget)
		PRIMITIVE_WIDGET_ARGS_BODY()
		/** Initial Decimal data. */
		SLATE_ARGUMENT(FTTcPrimitivePropertyDecimalType, Data)
	SLATE_END_ARGS()

	/**
	 * Constructs the widget tree.
	 * @param InArgs Slate arguments containing Name, Type, ReadOnly, and Data.
	 */
	void Construct(const FArguments& InArgs);

	/**
	 * Sets the backing data and updates the UI.
	 * @param InData New Decimal data.
	 */
	void SetData(const FTTcPrimitivePropertyDecimalType& InData);

	/**
	 * Returns the current Decimal data.
	 * @return Copy of the backing data.
	 */
	FTTcPrimitivePropertyDecimalType Data() const { return _Data; }
};
