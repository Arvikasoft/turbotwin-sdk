// Copyright 2026 Arvikasoft.

/**
 * @file SDecimalSubWidget.cpp
 * @brief Implementation of SDecimalSubWidget for Decimal (arbitrary-precision) primitive property editing.
 */

#include "Slate/DtdlPrimitiveSchemaWidgets/SDecimalSubWidget.h"
#include "SlateOptMacros.h"
#include "Misc/DefaultValueHelper.h"

/**
 * Validates whether a string represents a valid decimal number.
 * Uses FDefaultValueHelper for float validation.
 * @param InString String to validate.
 * @return True if valid decimal format.
 */
bool SDecimalSubWidget::IsValidDecimalString(const FString& InString)
{
	if (InString.IsEmpty())
	{
		return false;
	}
	return FDefaultValueHelper::IsStringValidFloat(InString);
}

BEGIN_SLATE_FUNCTION_BUILD_OPTIMIZATION

/**
 * Constructs the widget tree with a text box for decimal string editing.
 * Validates input on commit and reverts invalid values.
 */
void SDecimalSubWidget::Construct(const FArguments& InArgs)
{
	// Cache initial data and common properties
	_Data = InArgs._Data;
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
			// Text box for decimal string input
			+ SHorizontalBox::Slot()
			[
				SAssignNew(_TextBox, SEditableTextBox)
					.IsEnabled_Lambda([this]() -> bool
						{
							return !_bReadOnly;
						})
					.Font(CustomSlateStyles::_LabelFont8())
					.Text_Lambda([this]() -> FText
						{
							return FText::FromString(_Data.Value);
						})
					.OnTextCommitted_Lambda([this](const FText& NewText, ETextCommit::Type CommitType)
						{
							const FString NewString = NewText.ToString();

							// Validate decimal format
							if (IsValidDecimalString(NewString))
							{
								_Data.Value = NewString;
								UE_LOG(LogTemp, Log, TEXT("Decimal property '%s' committed: %s (CommitType=%d)"), *_Name, *_Data.Value, static_cast<int32>(CommitType));

								// Broadcast value commit when Enter is pressed
								if (CommitType == ETextCommit::OnEnter)
								{
									BroadcastValueCommitted(_Data.Value);
								}
							}
							else
							{
								// Revert to last valid value
								if (_TextBox.IsValid())
								{
									_TextBox->SetText(FText::FromString(_Data.Value));
								}
							}
						})
			]
	];
}

/**
 * Sets the backing data and updates the text box display.
 */
void SDecimalSubWidget::SetData(const FTTcPrimitivePropertyDecimalType& InData)
{
	_Data = InData;

	if (_TextBox.IsValid())
	{
		_TextBox->SetText(FText::FromString(_Data.Value));
	}
	Invalidate(EInvalidateWidgetReason::Paint);
}

END_SLATE_FUNCTION_BUILD_OPTIMIZATION
