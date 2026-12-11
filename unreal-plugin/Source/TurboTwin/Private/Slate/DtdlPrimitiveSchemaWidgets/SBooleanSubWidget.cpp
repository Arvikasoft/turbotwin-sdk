// Copyright 2026 Arvikasoft.

/**
 * @file SBooleanSubWidget.cpp
 * @brief Implementation of SBooleanSubWidget for Boolean primitive property editing.
 */

#include "Slate/DtdlPrimitiveSchemaWidgets/SBooleanSubWidget.h"
#include "Widgets/Input/SCheckBox.h"
#include "SlateOptMacros.h"

BEGIN_SLATE_FUNCTION_BUILD_OPTIMIZATION

/**
 * Constructs the widget tree with a checkbox for Boolean value editing.
 * The checkbox state is synchronized with the backing data.
 */
void SBooleanSubWidget::Construct(const FArguments& InArgs)
{
	// Cache initial data and common properties
	_Data = InArgs._Data;
	InitPrimitive(InArgs._Name, InArgs._Type, InArgs._ReadOnly);

	// Build widget hierarchy: Name label + Checkbox
	ChildSlot
		[
			SNew(SHorizontalBox)
				// Property name label
				+ SHorizontalBox::Slot()
				[
					ADD_NAME()
				]
				// Checkbox for Boolean value
				+ SHorizontalBox::Slot()
				[
					SAssignNew(_CheckBox, SCheckBox)
						.IsEnabled_Lambda([this]() -> bool
							{
								return !_bReadOnly;
							})
						.IsChecked(_Data.Value ? ECheckBoxState::Checked : ECheckBoxState::Unchecked)
						.OnCheckStateChanged_Lambda([this](ECheckBoxState NewState)
							{
								// Update backing data on state change
								_Data.Value = (NewState == ECheckBoxState::Checked);
								UE_LOG(LogTemp, Log, TEXT("Boolean property '%s' committed: %s"), *_Name, _Data.Value ? TEXT("true") : TEXT("false"));

								// Broadcast value commit immediately on checkbox change
								BroadcastValueCommitted(_Data.Value ? TEXT("true") : TEXT("false"));
							})
				]
		];
}

/**
 * Sets the backing data and updates the checkbox state.
 * Invalidates the widget to force a UI refresh.
 */
void SBooleanSubWidget::SetData(FTTcPrimitivePropertyBoolType InData)
{
	_Data = InData;

	if (_CheckBox)
	{
		_CheckBox->SetIsChecked(_Data.Value ? ECheckBoxState::Checked : ECheckBoxState::Unchecked);
	}
	Invalidate(EInvalidateWidgetReason::Paint);
}

/**
 * Sets the widget value from a string representation.
 */
void SBooleanSubWidget::SetValueFromString(const FString& StringValue)
{
	FTTcPrimitivePropertyBoolType NewData;
	NewData.Value = StringValue.Equals(TEXT("true"), ESearchCase::IgnoreCase);
	SetData(NewData);
}

END_SLATE_FUNCTION_BUILD_OPTIMIZATION
