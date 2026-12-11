// Copyright 2026 Arvikasoft.

/**
 * @file SStringSubWidget.cpp
 * @brief Implementation of SStringSubWidget for String primitive property editing.
 */

#include "Slate/DtdlPrimitiveSchemaWidgets/SStringSubWidget.h"
#include "SlateOptMacros.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/Layout/SBox.h"

BEGIN_SLATE_FUNCTION_BUILD_OPTIMIZATION

/**
 * Constructs the widget tree with an editable text box for String value editing.
 * Updates the backing data on both text change and commit.
 */
void SStringSubWidget::Construct(const FArguments& InArgs)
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
			// Wrapping multi-line text box: a long description grows up to
			// MaxTextHeight, then scrolls, so the twin details stay short.
			// Enter commits as before; Shift+Enter starts a new line.
			+ SHorizontalBox::Slot()
			[
				SNew(SBox)
				.MaxDesiredHeight(MaxTextHeight)
				[
					SAssignNew(_TextBox, SMultiLineEditableTextBox)
						.Font(CustomSlateStyles::_LabelFont8())
						.AutoWrapText(true)
						.ModiferKeyForNewLine(EModifierKey::Shift)
						.IsReadOnly_Lambda([this]() -> bool
							{
								return _bReadOnly;
							})
						.Text_Lambda([this]() -> FText
							{
								return FText::FromString(_Data.Value);
							})
						.OnTextCommitted_Lambda([this](const FText& NewText, ETextCommit::Type CommitType)
							{
								// Update backing data on commit
								_Data.Value = NewText.ToString();
								UE_LOG(LogTemp, Log, TEXT("String property '%s' committed: %s (CommitType=%d)"), *_Name, *_Data.Value, static_cast<int32>(CommitType));
	
								// Broadcast value commit when Enter is pressed
								if (CommitType == ETextCommit::OnEnter)
								{
									BroadcastValueCommitted(_Data.Value);
								}
							})
						.OnTextChanged_Lambda([this](const FText& NewText)
							{
								// Update backing data on live change
								_Data.Value = NewText.ToString();
							})
				]
			]
	];
}

/**
 * Sets the backing data and updates the text box display.
 * Invalidates the widget to force a UI refresh.
 */
void SStringSubWidget::SetData(const FTTcPrimitivePropertyStringType& InData)
{
	_Data = InData;

	if (_TextBox.IsValid())
	{
		_TextBox->SetText(FText::FromString(_Data.Value));
	}
	Invalidate(EInvalidateWidgetReason::Paint);
}

/**
 * Sets the widget value from a string representation.
 */
void SStringSubWidget::SetValueFromString(const FString& StringValue)
{
	FTTcPrimitivePropertyStringType NewData;
	NewData.Value = StringValue;
	SetData(NewData);
}

/**
 * Sets keyboard focus to the text box.
 */
void SStringSubWidget::FocusEditableWidget()
{
	if (_TextBox.IsValid())
	{
		FSlateApplication::Get().SetKeyboardFocus(_TextBox);
	}
}

END_SLATE_FUNCTION_BUILD_OPTIMIZATION
