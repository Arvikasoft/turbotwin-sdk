// Copyright 2026 Arvikasoft.

/**
 * @file SIntegerSubWidget.cpp
 * @brief Implementation of SIntegerSubWidget for signed Integer (int32) primitive property editing.
 */

#include "Slate/DtdlPrimitiveSchemaWidgets/SIntegerSubWidget.h"
#include "SlateOptMacros.h"

BEGIN_SLATE_FUNCTION_BUILD_OPTIMIZATION

/**
 * Constructs the widget tree with a numeric entry box for Integer value editing.
 * Supports full int32 range with value commit and change callbacks.
 */
void SIntegerSubWidget::Construct(const FArguments& InArgs)
{
	// Cache initial data and common properties
	_Data = InArgs._Data;
	InitPrimitive(InArgs._Name, InArgs._Type, InArgs._ReadOnly);

	// Build widget hierarchy: Name label + Numeric entry box
	ChildSlot
	[
		SNew(SHorizontalBox)
			// Property name label
			+ SHorizontalBox::Slot()
			[
				ADD_NAME()
			]
			// Numeric entry box for integer input
			+ SHorizontalBox::Slot()
			[
				SAssignNew(_NumericEntryBox, SNumericEntryBox<int32>)
					.IsEnabled_Lambda([this]() -> bool
						{
							return !_bReadOnly;
						})
					.Font(CustomSlateStyles::_LabelFont8())
					.MinValue(TNumericLimits<int32>::Min())
					.MaxValue(TNumericLimits<int32>::Max())
					.Value_Lambda([this]() -> TOptional<int32>
						{
							return _Data.Value;
						})
					.OnValueCommitted_Lambda([this](int32 NewValue, ETextCommit::Type CommitType)
						{
							// Update backing data on commit
							_Data.Value = NewValue;
							UE_LOG(LogTemp, Log, TEXT("Integer property '%s' committed: %d (CommitType=%d)"), *_Name, _Data.Value, static_cast<int32>(CommitType));

							// Broadcast value commit when Enter is pressed
							if (CommitType == ETextCommit::OnEnter)
							{
								BroadcastValueCommitted(FString::FromInt(_Data.Value));
							}
						})
					.OnUndeterminedValueCommitted_Lambda(
						[this](FText InText, ETextCommit::Type CommitType)
						{
							// Handle invalid input
							UE_LOG(LogTemp, Warning, TEXT("Invalid or undetermined value entered: %s"), *InText.ToString());
						})
					.OnValueChanged_Lambda([this](int32 NewValue)
						{
							// Optional: handle live value changes
						})
			]
	];
}

/**
 * Sets the backing data. The numeric entry box will update via its Value_Lambda.
 * Invalidates the widget to force a UI refresh.
 */
void SIntegerSubWidget::SetData(const FTTcPrimitivePropertyIntegerType& InData)
{
	_Data = InData;
	Invalidate(EInvalidateWidgetReason::Paint);
}

/**
 * Sets the widget value from a string representation.
 */
void SIntegerSubWidget::SetValueFromString(const FString& StringValue)
{
	FTTcPrimitivePropertyIntegerType NewData;
	NewData.Value = FCString::Atoi(*StringValue);
	SetData(NewData);
}

END_SLATE_FUNCTION_BUILD_OPTIMIZATION
