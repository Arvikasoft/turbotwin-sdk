// Copyright 2026 Arvikasoft.

/**
 * @file SUnsignedByteSubWidget.h
 * @brief Slate widget for editing unsigned Byte (uint8) primitive properties.
 */

#pragma once

#include "CoreMinimal.h"
#include "Widgets/Input/SSpinBox.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SAbstractPropertyWidget.h"

/**
 * @class SUnsignedByteSubWidget
 * @brief Slate widget for displaying and editing an unsigned Byte (uint8) primitive property.
 *
 * Displays a spin box for numeric value editing in the range [0, 255].
 * Uses FTTcPrimitivePropertyUnsignedByteType as the backing data type.
 */
class TURBOTWIN_API SUnsignedByteSubWidget : public SAbstractPropertyWidget
{
private:
	/** Checkbox widget (unused but kept for consistency). */
	TSharedPtr<SCheckBox> _CheckBox;

	/** Spin box for unsigned byte value. */
	TSharedPtr<SSpinBox<uint8>> _SpinBox;

	/** Editable text box (alternative input). */
	TSharedPtr<SEditableTextBox> _EditableTextBox;

	/** Backing data for the Unsigned Byte property. */
	FTTcPrimitivePropertyUnsignedByteType _Data;

public:
	SLATE_BEGIN_ARGS(SUnsignedByteSubWidget)
		PRIMITIVE_WIDGET_ARGS_BODY()
		/** Initial Unsigned Byte data. */
		SLATE_ARGUMENT(FTTcPrimitivePropertyUnsignedByteType, Data)
	SLATE_END_ARGS()

	/**
	 * Constructs the widget tree.
	 * @param InArgs Slate arguments containing Name, Type, ReadOnly, and Data.
	 */
	void Construct(const FArguments& InArgs);

	/**
	 * Sets the backing data and updates the UI.
	 * @param InData New Unsigned Byte data.
	 */
	void SetData(FTTcPrimitivePropertyUnsignedByteType InData);

	/**
	 * Returns the current Unsigned Byte data.
	 * @return Copy of the backing data.
	 */
	FTTcPrimitivePropertyUnsignedByteType Data() const { return _Data; }
};
