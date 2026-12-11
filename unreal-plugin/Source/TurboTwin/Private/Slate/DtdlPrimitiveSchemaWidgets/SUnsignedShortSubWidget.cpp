// Copyright 2026 Arvikasoft.

/**
 * @file SUnsignedShortSubWidget.cpp
 * @brief Implementation of SUnsignedShortSubWidget for unsigned Short (uint16) primitive property editing.
 */

#include "Slate/DtdlPrimitiveSchemaWidgets/SUnsignedShortSubWidget.h"
#include "SlateOptMacros.h"

BEGIN_SLATE_FUNCTION_BUILD_OPTIMIZATION

/**
 * Constructs the widget tree with a numeric entry box for Unsigned Short value editing.
 * Supports uint16 range [0, 65535].
 */
void SUnsignedShortSubWidget::Construct(const FArguments& InArgs)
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
			// Numeric entry box for unsigned short input
			+ SHorizontalBox::Slot()
			[
				SAssignNew(_NumericEntryBox, SNumericEntryBox<uint16>)
					.IsEnabled_Lambda([this]() -> bool
						{
							return !_bReadOnly;
						})
					.Font(CustomSlateStyles::_LabelFont8())
					.MinValue(TNumericLimits<uint16>::Min())
					.MaxValue(TNumericLimits<uint16>::Max())
					.Value_Lambda([this]() -> TOptional<uint16>
						{
							return _Data.Value;
						})
					.OnValueCommitted_Lambda([this](uint16 NewValue, ETextCommit::Type CommitType)
						{
							// Update backing data on commit
							_Data.Value = NewValue;
							UE_LOG(LogTemp, Log, TEXT("UnsignedShort property '%s' committed: %u (CommitType=%d)"),
								*_Name, static_cast<uint32>(_Data.Value), static_cast<int32>(CommitType));

							// Broadcast value commit when Enter is pressed
							if (CommitType == ETextCommit::OnEnter)
							{
								BroadcastValueCommitted(FString::Printf(TEXT("%u"), static_cast<uint32>(_Data.Value)));
							}
						})
					.OnUndeterminedValueCommitted_Lambda(
						[this](FText InText, ETextCommit::Type CommitType)
						{
							// Handle invalid input
							UE_LOG(LogTemp, Warning,
								TEXT("Invalid or undetermined value entered: %s"),
								*InText.ToString());
						})
					.OnValueChanged_Lambda([this](uint16 NewValue)
						{
							// Optional: handle live value changes
						})
			]
	];
}

/**
 * Sets the backing data. The numeric entry box will update via its Value_Lambda.
 */
void SUnsignedShortSubWidget::SetData(const FTTcPrimitivePropertyUnsignedShortType& InData)
{
	_Data = InData;
	Invalidate(EInvalidateWidgetReason::Paint);
}

END_SLATE_FUNCTION_BUILD_OPTIMIZATION
