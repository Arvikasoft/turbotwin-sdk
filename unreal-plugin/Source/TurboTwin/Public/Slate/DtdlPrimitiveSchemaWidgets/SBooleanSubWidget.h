// Copyright 2026 Arvikasoft.

/**
 * @file SBooleanSubWidget.h
 * @brief Slate widget for editing Boolean primitive properties.
 */

#pragma once

#include "CoreMinimal.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SAbstractPropertyWidget.h"

/**
 * @class SBooleanSubWidget
 * @brief Slate widget for displaying and editing a Boolean primitive property.
 *
 * Displays a checkbox for true/false value editing.
 * Uses FTTcPrimitivePropertyBoolType as the backing data type.
 */
class TURBOTWIN_API SBooleanSubWidget : public SAbstractPropertyWidget
{
private:
	/** Checkbox widget for Boolean value. */
	TSharedPtr<SCheckBox> _CheckBox;

	/** Backing data for the Boolean property. */
	FTTcPrimitivePropertyBoolType _Data;

public:
	SLATE_BEGIN_ARGS(SBooleanSubWidget)
		PRIMITIVE_WIDGET_ARGS_BODY()
		/** Initial Boolean data. */
		SLATE_ARGUMENT(FTTcPrimitivePropertyBoolType, Data)
	SLATE_END_ARGS()

	/**
	 * Constructs the widget tree.
	 * @param InArgs Slate arguments containing Name, Type, ReadOnly, and Data.
	 */
	void Construct(const FArguments& InArgs);

	/**
	 * Sets the backing data and updates the UI.
	 * @param InData New Boolean data.
	 */
	void SetData(FTTcPrimitivePropertyBoolType InData);

	/**
	 * Returns the current Boolean data.
	 * @return Copy of the backing data.
	 */
	FTTcPrimitivePropertyBoolType Data() const { return _Data; }

	/**
	 * Sets the widget value from a string representation.
	 * @param StringValue "true" or "false" string value.
	 */
	virtual void SetValueFromString(const FString& StringValue) override;
};
