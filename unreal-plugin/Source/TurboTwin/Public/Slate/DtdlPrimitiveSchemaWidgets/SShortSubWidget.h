// Copyright 2026 Arvikasoft.

/**
 * @file SShortSubWidget.h
 * @brief Slate widget for editing signed Short (int16) primitive properties.
 */

#pragma once

#include "CoreMinimal.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SAbstractPropertyWidget.h"
#include "Widgets/Input/SNumericEntryBox.h"

/**
 * @class SShortSubWidget
 * @brief Slate widget for displaying and editing a signed Short (int16) primitive property.
 *
 * Displays a numeric entry box for short value editing in the range [-32768, 32767].
 * Uses FTTcPrimitivePropertyShortType as the backing data type.
 */
class TURBOTWIN_API SShortSubWidget : public SAbstractPropertyWidget
{
private:
	/** Backing data for the Short property. */
	FTTcPrimitivePropertyShortType _Data;

	/** Numeric entry box for short value. */
	TSharedPtr<SNumericEntryBox<int16>> _NumericEntryBox;

public:
	SLATE_BEGIN_ARGS(SShortSubWidget)
		PRIMITIVE_WIDGET_ARGS_BODY()
		/** Initial Short data. */
		SLATE_ARGUMENT(FTTcPrimitivePropertyShortType, Data)
	SLATE_END_ARGS()

	/**
	 * Constructs the widget tree.
	 * @param InArgs Slate arguments containing Name, Type, ReadOnly, and Data.
	 */
	void Construct(const FArguments& InArgs);

	/**
	 * Sets the backing data and updates the UI.
	 * @param InData New Short data.
	 */
	void SetData(const FTTcPrimitivePropertyShortType& InData);

	/**
	 * Returns the current Short data.
	 * @return Copy of the backing data.
	 */
	FTTcPrimitivePropertyShortType Data() const { return _Data; }
};
