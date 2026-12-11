// Copyright 2026 Arvikasoft.

/**
 * @file SByteSubWidget.h
 * @brief Slate widget for editing signed Byte (int8) primitive properties.
 */

#pragma once

#include "CoreMinimal.h"
#include "Widgets/Input/SSpinBox.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SAbstractPropertyWidget.h"

/**
 * @class SByteSubWidget
 * @brief Slate widget for displaying and editing a signed Byte (int8) primitive property.
 *
 * Displays a spin box for numeric value editing in the range [-128, 127].
 * Uses FTTcPrimitivePropertyByteType as the backing data type.
 */
class TURBOTWIN_API SByteSubWidget : public SAbstractPropertyWidget
{
private:
	/** Checkbox widget (unused but kept for consistency). */
	TSharedPtr<SCheckBox> _CheckBox;

	/** Spin box for signed byte value. */
	TSharedPtr<SSpinBox<int8>> _SpinBox;

	/** Editable text box (alternative input). */
	TSharedPtr<SEditableTextBox> _EditableTextBox;

	/** Backing data for the Byte property. */
	FTTcPrimitivePropertyByteType _Data;

public:
	SLATE_BEGIN_ARGS(SByteSubWidget)
		PRIMITIVE_WIDGET_ARGS_BODY()
		/** Initial Byte data. */
		SLATE_ARGUMENT(FTTcPrimitivePropertyByteType, Data)
	SLATE_END_ARGS()

	/**
	 * Constructs the widget tree.
	 * @param InArgs Slate arguments containing Name, Type, ReadOnly, and Data.
	 */
	void Construct(const FArguments& InArgs);

	/**
	 * Sets the backing data and updates the UI.
	 * @param InData New Byte data.
	 */
	void SetData(FTTcPrimitivePropertyByteType InData);

	/**
	 * Returns the current Byte data.
	 * @return Copy of the backing data.
	 */
	FTTcPrimitivePropertyByteType Data() const { return _Data; }
};
