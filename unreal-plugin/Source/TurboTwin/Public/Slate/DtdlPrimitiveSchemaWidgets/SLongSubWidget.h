// Copyright 2026 Arvikasoft.

/**
 * @file SLongSubWidget.h
 * @brief Slate widget for editing signed Long (int64) primitive properties.
 */

#pragma once

#include "CoreMinimal.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SAbstractPropertyWidget.h"
#include "Widgets/Input/SNumericEntryBox.h"

/**
 * @class SLongSubWidget
 * @brief Slate widget for displaying and editing a signed Long (int64) primitive property.
 *
 * Displays a numeric entry box for 64-bit signed integer value editing.
 * Uses FTTcPrimitivePropertyLongType as the backing data type.
 */
class TURBOTWIN_API SLongSubWidget : public SAbstractPropertyWidget
{
private:
	/** Backing data for the Long property. */
	FTTcPrimitivePropertyLongType _Data;

	/** Numeric entry box for long value. */
	TSharedPtr<SNumericEntryBox<int64>> _NumericEntryBox;

public:
	SLATE_BEGIN_ARGS(SLongSubWidget)
		PRIMITIVE_WIDGET_ARGS_BODY()
		/** Initial Long data. */
		SLATE_ARGUMENT(FTTcPrimitivePropertyLongType, Data)
	SLATE_END_ARGS()

	/**
	 * Constructs the widget tree.
	 * @param InArgs Slate arguments containing Name, Type, ReadOnly, and Data.
	 */
	void Construct(const FArguments& InArgs);

	/**
	 * Sets the backing data and updates the UI.
	 * @param InData New Long data.
	 */
	void SetData(const FTTcPrimitivePropertyLongType& InData);

	/**
	 * Returns the current Long data.
	 * @return Copy of the backing data.
	 */
	FTTcPrimitivePropertyLongType Data() const { return _Data; }
};
