// Copyright 2026 Arvikasoft.

/**
 * @file SUuidSubWidget.cpp
 * @brief Implementation of SUuidSubWidget for UUID primitive property editing.
 */

#include "Slate/DtdlPrimitiveSchemaWidgets/SUuidSubWidget.h"
#include "SlateOptMacros.h"
#include "Misc/Guid.h"

/**
 * Validates whether a string represents a valid UUID.
 * Uses FGuid::Parse for validation.
 * @param InString String to validate.
 * @return True if valid UUID format.
 */
bool SUuidSubWidget::IsValidUuidString(const FString& InString)
{
	if (InString.IsEmpty())
	{
		return false;
	}
	FGuid Parsed;
	return FGuid::Parse(InString, Parsed);
}

BEGIN_SLATE_FUNCTION_BUILD_OPTIMIZATION

/**
 * Constructs the widget tree with a text box for UUID editing.
 * Validates input on commit; normalizes to DigitsWithHyphens format.
 */
void SUuidSubWidget::Construct(const FArguments& InArgs)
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
			// Text box for UUID input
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

							// Validate UUID format
							if (IsValidUuidString(NewString))
							{
								FGuid Parsed;
								if (FGuid::Parse(NewString, Parsed))
								{
									// Normalize to standard format
									_Data.Value = Parsed.ToString(EGuidFormats::DigitsWithHyphens);

									if (_TextBox.IsValid())
									{
										_TextBox->SetText(FText::FromString(_Data.Value));
									}

									UE_LOG(LogTemp, Log, TEXT("UUID property '%s' committed: %s (CommitType=%d)"), *_Name, *_Data.Value, static_cast<int32>(CommitType));

									// Broadcast value commit when Enter is pressed
									if (CommitType == ETextCommit::OnEnter)
									{
										BroadcastValueCommitted(_Data.Value);
									}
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
void SUuidSubWidget::SetData(const FTTcPrimitivePropertyUuidType& InData)
{
	_Data = InData;

	if (_TextBox.IsValid())
	{
		_TextBox->SetText(FText::FromString(_Data.Value));
	}
	Invalidate(EInvalidateWidgetReason::Paint);
}

END_SLATE_FUNCTION_BUILD_OPTIMIZATION
