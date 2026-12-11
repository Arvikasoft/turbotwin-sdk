// Copyright 2026 Arvikasoft.

/**
 * @file SUuidSubWidget.h
 * @brief Slate widget for editing UUID primitive properties.
 */

#pragma once

#include "CoreMinimal.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SAbstractPropertyWidget.h"
#include "Widgets/Input/SEditableTextBox.h"

/**
 * @class SUuidSubWidget
 * @brief Slate widget for displaying and editing a UUID primitive property.
 *
 * Displays a text box for UUID string editing (e.g., "550e8400-e29b-41d4-a716-446655440000").
 * Validates input to ensure it represents a valid UUID format.
 * Uses FTTcPrimitivePropertyUuidType as the backing data type.
 */
class TURBOTWIN_API SUuidSubWidget : public SAbstractPropertyWidget
{
private:
	/** Backing data for the UUID property. */
	FTTcPrimitivePropertyUuidType _Data;

	/** Editable text box for UUID string. */
	TSharedPtr<SEditableTextBox> _TextBox;

	/**
	 * Validates whether a string represents a valid UUID.
	 * @param InString String to validate.
	 * @return True if valid UUID format.
	 */
	static bool IsValidUuidString(const FString& InString);

public:
	SLATE_BEGIN_ARGS(SUuidSubWidget)
		PRIMITIVE_WIDGET_ARGS_BODY()
		/** Initial UUID data. */
		SLATE_ARGUMENT(FTTcPrimitivePropertyUuidType, Data)
	SLATE_END_ARGS()

	/**
	 * Constructs the widget tree.
	 * @param InArgs Slate arguments containing Name, Type, ReadOnly, and Data.
	 */
	void Construct(const FArguments& InArgs);

	/**
	 * Sets the backing data and updates the UI.
	 * @param InData New UUID data.
	 */
	void SetData(const FTTcPrimitivePropertyUuidType& InData);

	/**
	 * Returns the current UUID data.
	 * @return Copy of the backing data.
	 */
	FTTcPrimitivePropertyUuidType Data() const { return _Data; }
};
