// Copyright 2026 Arvikasoft.

/**
 * @file SDoubleSubWidget.cpp
 * @brief Implementation of SDoubleSubWidget for Double (64-bit) primitive property editing.
 */

#include "Slate/DtdlPrimitiveSchemaWidgets/SDoubleSubWidget.h"
#include "SlateOptMacros.h"

BEGIN_SLATE_FUNCTION_BUILD_OPTIMIZATION

/**
 * Constructs the widget tree with a numeric entry box for Double value editing.
 * Supports full double-precision floating-point range.
 */
void SDoubleSubWidget::Construct(const FArguments& InArgs)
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
			// Numeric entry box for double input
			+ SHorizontalBox::Slot()
			[
				SAssignNew(_NumericEntryBox, SNumericEntryBox<double>)
					.IsEnabled_Lambda([this]() -> bool
						{
							return !_bReadOnly;
						})
					.Font(CustomSlateStyles::_LabelFont8())
					.MinValue(TNumericLimits<double>::Lowest())
					.MaxValue(TNumericLimits<double>::Max())
					.Value_Lambda([this]() -> TOptional<double>
						{
							return _Data.Value;
						})
					.OnValueCommitted_Lambda([this](double NewValue, ETextCommit::Type CommitType)
						{
							// Update backing data on commit
							_Data.Value = NewValue;
							UE_LOG(LogTemp, Log, TEXT("Double property '%s' committed: %f (CommitType=%d)"), *_Name, _Data.Value, static_cast<int32>(CommitType));

							// Broadcast value commit when Enter is pressed
							if (CommitType == ETextCommit::OnEnter)
							{
								BroadcastValueCommitted(FString::Printf(TEXT("%.17g"), _Data.Value));
							}
						})
					.OnUndeterminedValueCommitted_Lambda(
						[this](FText InText, ETextCommit::Type CommitType)
						{
							// Handle invalid input
							UE_LOG(LogTemp, Warning, TEXT("Invalid or undetermined value entered: %s"), *InText.ToString());
						})
					.OnValueChanged_Lambda([this](double NewValue)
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
void SDoubleSubWidget::SetData(const FTTcPrimitivePropertyDoubleType& InData)
{
	_Data = InData;
	Invalidate(EInvalidateWidgetReason::Paint);
}

/**
 * Sets the widget value from a string representation.
 */
void SDoubleSubWidget::SetValueFromString(const FString& StringValue)
{
	FTTcPrimitivePropertyDoubleType NewData;
	NewData.Value = FCString::Atod(*StringValue);
	SetData(NewData);
}

END_SLATE_FUNCTION_BUILD_OPTIMIZATION
