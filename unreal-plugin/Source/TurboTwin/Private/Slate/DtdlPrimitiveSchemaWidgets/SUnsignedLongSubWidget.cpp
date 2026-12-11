// Copyright 2026 Arvikasoft.

/**
 * @file SUnsignedLongSubWidget.cpp
 * @brief Implementation of SUnsignedLongSubWidget for unsigned Long (uint64) primitive property editing.
 */

#include "Slate/DtdlPrimitiveSchemaWidgets/SUnsignedLongSubWidget.h"
#include "SlateOptMacros.h"

BEGIN_SLATE_FUNCTION_BUILD_OPTIMIZATION

/**
 * Constructs the widget tree with a numeric entry box for Unsigned Long value editing.
 * Supports full uint64 range.
 */
void SUnsignedLongSubWidget::Construct(const FArguments& InArgs)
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
			// Numeric entry box for unsigned long input
			+ SHorizontalBox::Slot()
			[
				SAssignNew(_NumericEntryBox, SNumericEntryBox<uint64>)
					.IsEnabled_Lambda([this]() -> bool
						{
							return !_bReadOnly;
						})
					.Font(CustomSlateStyles::_LabelFont8())
					.MinValue(TNumericLimits<uint64>::Min())
					.MaxValue(TNumericLimits<uint64>::Max())
					.Value_Lambda([this]() -> TOptional<uint64>
						{
							return _Data.Value;
						})
					.OnValueCommitted_Lambda([this](uint64 NewValue, ETextCommit::Type CommitType)
						{
							// Update backing data on commit
							_Data.Value = NewValue;
							UE_LOG(LogTemp, Log, TEXT("UnsignedLong property '%s' committed: %llu (CommitType=%d)"),
								*_Name, static_cast<unsigned long long>(_Data.Value), static_cast<int32>(CommitType));

							// Broadcast value commit when Enter is pressed
							if (CommitType == ETextCommit::OnEnter)
							{
								BroadcastValueCommitted(FString::Printf(TEXT("%llu"), static_cast<unsigned long long>(_Data.Value)));
							}
						})
					.OnUndeterminedValueCommitted_Lambda(
						[this](FText InText, ETextCommit::Type CommitType)
						{
							// Handle invalid input
							UE_LOG(LogTemp, Warning, TEXT("Invalid or undetermined value entered: %s"),
								*InText.ToString());
						})
					.OnValueChanged_Lambda([this](uint64 NewValue)
						{
							// Optional: handle live value changes
						})
			]
	];
}

/**
 * Sets the backing data. The numeric entry box will update via its Value_Lambda.
 */
void SUnsignedLongSubWidget::SetData(const FTTcPrimitivePropertyUnsignedLongType& InData)
{
	_Data = InData;
	Invalidate(EInvalidateWidgetReason::Paint);
}

END_SLATE_FUNCTION_BUILD_OPTIMIZATION
