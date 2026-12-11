// Copyright 2026 Arvikasoft.

/**
 * @file SShortSubWidget.cpp
 * @brief Implementation of SShortSubWidget for signed Short (int16) primitive property editing.
 */

#include "Slate/DtdlPrimitiveSchemaWidgets/SShortSubWidget.h"
#include "SlateOptMacros.h"

BEGIN_SLATE_FUNCTION_BUILD_OPTIMIZATION

/**
 * Constructs the widget tree with a numeric entry box for Short value editing.
 * Supports int16 range [-32768, 32767].
 */
void SShortSubWidget::Construct(const FArguments& InArgs)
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
			// Numeric entry box for short input
			+ SHorizontalBox::Slot()
			[
				SAssignNew(_NumericEntryBox, SNumericEntryBox<int16>)
					.IsEnabled_Lambda([this]() -> bool
						{
							return !_bReadOnly;
						})
					.Font(CustomSlateStyles::_LabelFont8())
					.MinValue(TNumericLimits<int16>::Min())
					.MaxValue(TNumericLimits<int16>::Max())
					.Value_Lambda([this]() -> TOptional<int16>
						{
							return _Data.Value;
						})
					.OnValueCommitted_Lambda([this](int16 NewValue, ETextCommit::Type CommitType)
						{
							// Update backing data on commit
							_Data.Value = NewValue;
							UE_LOG(LogTemp, Log, TEXT("Short property '%s' committed: %d (CommitType=%d)"), *_Name, static_cast<int32>(_Data.Value), static_cast<int32>(CommitType));

							// Broadcast value commit when Enter is pressed
							if (CommitType == ETextCommit::OnEnter)
							{
								BroadcastValueCommitted(FString::FromInt(static_cast<int32>(_Data.Value)));
							}
						})
					.OnUndeterminedValueCommitted_Lambda(
						[this](FText InText, ETextCommit::Type CommitType)
						{
							// Handle invalid input
							UE_LOG(LogTemp, Warning, TEXT("Invalid or undetermined value entered: %s"), *InText.ToString());
						})
					.OnValueChanged_Lambda([this](int16 NewValue)
						{
							// Optional: handle live value changes
						})
			]
	];
}

/**
 * Sets the backing data. The numeric entry box will update via its Value_Lambda.
 */
void SShortSubWidget::SetData(const FTTcPrimitivePropertyShortType& InData)
{
	_Data = InData;
	Invalidate(EInvalidateWidgetReason::Paint);
}

END_SLATE_FUNCTION_BUILD_OPTIMIZATION
