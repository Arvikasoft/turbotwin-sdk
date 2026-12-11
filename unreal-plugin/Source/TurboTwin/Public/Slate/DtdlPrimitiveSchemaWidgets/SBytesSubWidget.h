// Copyright 2026 Arvikasoft.

/**
 * @file SBytesSubWidget.h
 * @brief Slate widget for editing Bytes (raw byte array) primitive properties.
 */

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SAbstractPropertyWidget.h"
#include "Widgets/Input/SEditableTextBox.h"

/**
 * @class SBytesSubWidget
 * @brief Slate widget for displaying and editing a Bytes (raw byte array) primitive property.
 *
 * Displays a text box for hex string input (e.g., "DEADBEEF").
 * Validates input to accept only valid hex characters.
 * Uses FTTcPrimitivePropertyBytesType as the backing data type.
 */
class TURBOTWIN_API SBytesSubWidget : public SAbstractPropertyWidget
{
private:
	/** Backing data for the Bytes property. */
	FTTcPrimitivePropertyBytesType _Data;

	/** Current hex string representation of the byte array. */
	FString _HexString;

	/** Reentrancy guard for text updates. */
	bool _bUpdatingText = false;

	/** Text box for hex string input. */
	TSharedPtr<SEditableTextBox> _TextBox;

	/**
	 * Converts a byte array to a hex string.
	 * @param InBytes Byte array to convert.
	 * @return Hex string representation (e.g., "DEADBEEF").
	 */
	FString BytesToHexString(const TArray<uint8>& InBytes) const;

	/**
	 * Converts a hex string to a byte array.
	 * Strips spaces and tabs; rejects invalid hex characters.
	 * @param InHex Hex string to convert.
	 * @param OutBytes [out] Resulting byte array.
	 * @return True if conversion succeeded; false if input was invalid.
	 */
	bool HexStringToBytes(const FString& InHex, TArray<uint8>& OutBytes) const;

public:
	SLATE_BEGIN_ARGS(SBytesSubWidget)
		PRIMITIVE_WIDGET_ARGS_BODY()
		/** Initial Bytes data. */
		SLATE_ARGUMENT(FTTcPrimitivePropertyBytesType, Data)
	SLATE_END_ARGS()

	/**
	 * Constructs the widget tree.
	 * @param InArgs Slate arguments containing Name, Type, ReadOnly, and Data.
	 */
	void Construct(const FArguments& InArgs);

	/**
	 * Sets the backing data and updates the UI.
	 * @param InData New Bytes data.
	 */
	void SetData(const FTTcPrimitivePropertyBytesType& InData);

	/**
	 * Returns the current Bytes data.
	 * @return Copy of the backing data.
	 */
	FTTcPrimitivePropertyBytesType Data() const { return _Data; }

	/**
	 * Refreshes the text box to display the current hex string.
	 * Uses reentrancy guard to avoid recursive updates.
	 */
	void RefreshTextbox();
};
