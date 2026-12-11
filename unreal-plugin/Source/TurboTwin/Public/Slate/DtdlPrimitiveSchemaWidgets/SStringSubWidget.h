// Copyright 2026 Arvikasoft.

/**
 * @file SStringSubWidget.h
 * @brief Slate widget for editing String primitive properties.
 */

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SAbstractPropertyWidget.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SMultiLineEditableTextBox.h"

/**
 * @class SStringSubWidget
 * @brief Slate widget for displaying and editing a String primitive property.
 *
 * Displays a wrapping multi-line text box, capped in height with a scrollbar.
 * Uses FTTcPrimitivePropertyStringType as the backing data type.
 */
class TURBOTWIN_API SStringSubWidget : public SAbstractPropertyWidget
{
private:
	/** Backing data for the String property. */
	FTTcPrimitivePropertyStringType _Data;

	/** Wrapping multi-line text box for the string value. */
	TSharedPtr<SMultiLineEditableTextBox> _TextBox;

	/** Tallest the text box grows (about six lines) before it scrolls. */
	static constexpr float MaxTextHeight = 96.f;

public:
	SLATE_BEGIN_ARGS(SStringSubWidget)
		PRIMITIVE_WIDGET_ARGS_BODY()
		/** Initial String data. */
		SLATE_ARGUMENT(FTTcPrimitivePropertyStringType, Data)
	SLATE_END_ARGS()

	/**
	 * Constructs the widget tree.
	 * @param InArgs Slate arguments containing Name, Type, ReadOnly, and Data.
	 */
	void Construct(const FArguments& InArgs);

	/**
	 * Sets the backing data and updates the UI.
	 * @param InData New String data.
	 */
	void SetData(const FTTcPrimitivePropertyStringType& InData);

	/**
	 * Returns the current String data.
	 * @return Copy of the backing data.
	 */
	FTTcPrimitivePropertyStringType Data() const { return _Data; }

	/**
	 * Sets the widget value from a string representation.
	 * @param StringValue String value to set.
	 */
	virtual void SetValueFromString(const FString& StringValue) override;

	/**
	 * Sets keyboard focus to the text box.
	 */
	virtual void FocusEditableWidget() override;
};
