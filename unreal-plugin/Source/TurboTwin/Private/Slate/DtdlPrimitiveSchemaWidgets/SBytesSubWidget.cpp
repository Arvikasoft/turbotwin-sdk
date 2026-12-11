// Copyright 2026 Arvikasoft.

/**
 * @file SBytesSubWidget.cpp
 * @brief Implementation of SBytesSubWidget for Bytes (raw byte array) primitive property editing.
 */

#include "Slate/DtdlPrimitiveSchemaWidgets/SBytesSubWidget.h"
#include "SlateOptMacros.h"
#include "Misc/Char.h"

/**
 * Refreshes the text box to display the current hex string.
 * Uses reentrancy guard to avoid recursive text change callbacks.
 */
void SBytesSubWidget::RefreshTextbox()
{
	if (_TextBox.IsValid())
	{
		_bUpdatingText = true;
		_TextBox->SetText(FText::FromString(_HexString));
		_bUpdatingText = false;
	}
}

BEGIN_SLATE_FUNCTION_BUILD_OPTIMIZATION

/**
 * Constructs the widget tree with a text box for hex string editing.
 * Updates backing data on both text commit and live text change.
 */
void SBytesSubWidget::Construct(const FArguments& InArgs)
{
	// Cache initial data and common properties
	_Data = InArgs._Data;
	_HexString = BytesToHexString(_Data.Value);
	InitPrimitive(InArgs._Name, InArgs._Type, InArgs._ReadOnly);

	// Build widget hierarchy: Name label + Text box
	ChildSlot
	[
		SNew(SHorizontalBox)
			// Property name label
			+ SHorizontalBox::Slot()
			[
				ADD_NAME()
			]
			// Text box for hex string input
			+ SHorizontalBox::Slot()
			[
				SAssignNew(_TextBox, SEditableTextBox)
					.Font(CustomSlateStyles::_LabelFont8())
					.IsReadOnly_Lambda([this]() -> bool
						{
							return _bReadOnly;
						})
					.Text_Lambda([this]() -> FText
						{
							return FText::FromString(_HexString);
						})
					.OnTextCommitted_Lambda([this](const FText& NewText, ETextCommit::Type CommitType)
						{
							// Skip if we're updating programmatically
							if (_bUpdatingText)
							{
								return;
							}
							const FString Candidate = NewText.ToString();
							TArray<uint8> Parsed;
							if (HexStringToBytes(Candidate, Parsed))
							{
								_HexString = Candidate;
								_Data.Value = MoveTemp(Parsed);
								UE_LOG(LogTemp, Log, TEXT("Bytes property '%s' committed: %s (CommitType=%d)"), *_Name, *_HexString, static_cast<int32>(CommitType));

								// Broadcast value commit when Enter is pressed
								if (CommitType == ETextCommit::OnEnter)
								{
									BroadcastValueCommitted(_HexString);
								}
							}
							else
							{
								// Revert to last valid value
								RefreshTextbox();
							}
						})
					.OnTextChanged_Lambda([this](const FText& NewText)
						{
							// Skip if we're updating programmatically
							if (_bUpdatingText)
							{
								return;
							}
							const FString Candidate = NewText.ToString();
							TArray<uint8> Parsed;
							if (HexStringToBytes(Candidate, Parsed))
							{
								_HexString = Candidate;
								_Data.Value = MoveTemp(Parsed);
							}
						})
			]
	];
}

/**
 * Sets the backing data and updates the text box display.
 */
void SBytesSubWidget::SetData(const FTTcPrimitivePropertyBytesType& InData)
{
	_Data = InData;
	_HexString = BytesToHexString(_Data.Value);
	RefreshTextbox();
	Invalidate(EInvalidateWidgetReason::Paint);
}

/**
 * Converts a byte array to a hex string.
 * @param InBytes Byte array to convert.
 * @return Uppercase hex string (e.g., "DEADBEEF").
 */
FString SBytesSubWidget::BytesToHexString(const TArray<uint8>& InBytes) const
{
	if (InBytes.Num() == 0)
	{
		return TEXT("");
	}

	FString Result;
	Result.Reserve(InBytes.Num() * 2);
	for (uint8 Byte : InBytes)
	{
		Result.Append(FString::Printf(TEXT("%02X"), Byte));
	}
	return Result;
}

/**
 * Converts a hex string to a byte array.
 * Strips spaces and tabs; rejects invalid hex characters or odd-length strings.
 * @param InHex Hex string to convert.
 * @param OutBytes [out] Resulting byte array.
 * @return True if conversion succeeded; false if input was invalid.
 */
bool SBytesSubWidget::HexStringToBytes(const FString& InHex, TArray<uint8>& OutBytes) const
{
	OutBytes.Reset();

	// Strip whitespace
	FString CleanHex = InHex;
	CleanHex.ReplaceInline(TEXT(" "), TEXT(""));
	CleanHex.ReplaceInline(TEXT("\t"), TEXT(""));

	// Validate all characters are hex digits
	for (TCHAR Char : CleanHex)
	{
		if (!FChar::IsHexDigit(Char))
		{
			OutBytes.Reset();
			return false;
		}
	}

	// Empty string is valid (empty array)
	if (CleanHex.IsEmpty())
	{
		return true;
	}

	// Must be even length (pairs of hex digits)
	if ((CleanHex.Len() % 2) != 0)
	{
		return false;
	}

	// Parse pairs into bytes
	const int32 PairCount = CleanHex.Len() / 2;
	OutBytes.Reserve(PairCount);

	for (int32 i = 0; i < PairCount; ++i)
	{
		const FString Pair = CleanHex.Mid(i * 2, 2);
		int32 ByteValue = FCString::Strtoi(*Pair, nullptr, 16);
		if (ByteValue < 0 || ByteValue > 255)
		{
			OutBytes.Reset();
			return false;
		}
		OutBytes.Add(static_cast<uint8>(ByteValue));
	}

	return true;
}

END_SLATE_FUNCTION_BUILD_OPTIMIZATION
