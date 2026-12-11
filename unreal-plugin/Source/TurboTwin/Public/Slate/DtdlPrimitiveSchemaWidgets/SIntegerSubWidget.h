// Copyright 2026 Arvikasoft.

/**
 * @file SIntegerSubWidget.h
 * @brief Slate widget for editing signed Integer (int32) primitive properties.
 */

#pragma once

#include "CoreMinimal.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SAbstractPropertyWidget.h"
#include "Widgets/Input/SNumericEntryBox.h"

/**
 * @class SIntegerSubWidget
 * @brief Slate widget for displaying and editing a signed Integer (int32) primitive property.
 *
 * Displays a numeric entry box for integer value editing.
 * Uses FTTcPrimitivePropertyIntegerType as the backing data type.
 */
class TURBOTWIN_API SIntegerSubWidget : public SAbstractPropertyWidget
{
private:
	/** Backing data for the Integer property. */
	FTTcPrimitivePropertyIntegerType _Data;

	/** Numeric entry box for integer value. */
	TSharedPtr<SNumericEntryBox<int32>> _NumericEntryBox;

public:
	SLATE_BEGIN_ARGS(SIntegerSubWidget)
		PRIMITIVE_WIDGET_ARGS_BODY()
		/** Initial Integer data. */
		SLATE_ARGUMENT(FTTcPrimitivePropertyIntegerType, Data)
	SLATE_END_ARGS()

	/**
	 * Constructs the widget tree.
	 * @param InArgs Slate arguments containing Name, Type, ReadOnly, and Data.
	 */
	void Construct(const FArguments& InArgs);

	/**
	 * Sets the backing data and updates the UI.
	 * @param InData New Integer data.
	 */
	void SetData(const FTTcPrimitivePropertyIntegerType& InData);

	/**
	 * Returns the current Integer data.
	 * @return Copy of the backing data.
	 */
	FTTcPrimitivePropertyIntegerType Data() const { return _Data; }

	/**
	 * Sets the widget value from a string representation.
	 * @param StringValue String value to parse and set.
	 */
	virtual void SetValueFromString(const FString& StringValue) override;
};
