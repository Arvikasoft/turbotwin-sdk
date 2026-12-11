// Copyright 2026 Arvikasoft.

/**
 * @file SByteSubWidget.cpp
 * @brief Implementation of SByteSubWidget for signed Byte (int8) primitive property editing.
 */

#include "Slate/DtdlPrimitiveSchemaWidgets/SByteSubWidget.h"
#include "SlateOptMacros.h"

BEGIN_SLATE_FUNCTION_BUILD_OPTIMIZATION

/**
 * Constructs the widget tree with a hex text box and spin box for Byte value editing.
 * Supports both hex input (0xNN) and numeric spin control.
 */
void SByteSubWidget::Construct(const FArguments& InArgs)
{
	// Cache initial data and common properties
	_Data = InArgs._Data;
	InitPrimitive(InArgs._Name, InArgs._Type, InArgs._ReadOnly);

	// Build widget hierarchy: Name label + Hex text box + Spin box
	ChildSlot
	[
		SNew(SHorizontalBox)
			// Property name label
			+ SHorizontalBox::Slot()
			[
				ADD_NAME()
			]
			// Input controls
			+ SHorizontalBox::Slot()
			[
				SNew(SHorizontalBox)
					// Hex text box for direct hex input
					+ SHorizontalBox::Slot()
					[
						SAssignNew(_EditableTextBox, SEditableTextBox)
							.Font(CustomSlateStyles::_LabelFont8())
							.IsEnabled_Lambda([this]() -> bool
								{
									return !_bReadOnly;
								})
							.Text_Lambda([this]() -> FText
								{
									return FText::FromString(FString::Printf(TEXT("0x%02X"),
										static_cast<int32>(_Data.Value)));
								})
							.OnTextCommitted_Lambda([this](const FText& NewText, ETextCommit::Type CommitType)
								{
									// Parse hex string (strip "0x" prefix)
									FString NewTextStr = NewText.ToString();
									NewTextStr.RightChopInline(2);
									int32 ParsedValue = static_cast<int32>(FCString::Strtoi(*NewTextStr, nullptr, 16));

									// Validate range [-128, 127]
									if (ParsedValue < TNumericLimits<int8>::Min() ||
										ParsedValue > TNumericLimits<int8>::Max())
									{
										UE_LOG(LogTemp, Warning,
											TEXT("Entered value %d is out of range for byte (int8)"),
											ParsedValue);
										// Revert to current value
										if (_EditableTextBox)
										{
											_EditableTextBox->SetText(FText::FromString(
												FString::Printf(TEXT("0x%02X"),
													static_cast<int32>(_Data.Value))));
										}
										return;
									}

									// Update data and sync spin box
									_Data.Value = static_cast<int8>(ParsedValue);
									if (_SpinBox)
									{
										_SpinBox->SetValue(_Data.Value);
									}
									UE_LOG(LogTemp, Log, TEXT("Byte property '%s' committed: %d (CommitType=%d)"),
										*_Name, static_cast<int32>(_Data.Value), static_cast<int32>(CommitType));

									// Broadcast value commit when Enter is pressed
									if (CommitType == ETextCommit::OnEnter)
									{
										BroadcastValueCommitted(FString::FromInt(static_cast<int32>(_Data.Value)));
									}
								})
					]
					// Spin box for numeric control
					+ SHorizontalBox::Slot()
					.Padding(FMargin(5.0f, 0.0f, 0.f, 0.f))
					[
						SAssignNew(_SpinBox, SSpinBox<int8>)
							.IsEnabled_Lambda([this]() -> bool
								{
									return !_bReadOnly;
								})
							.Font(CustomSlateStyles::_LabelFont8())
							.MinValue(TNumericLimits<int8>::Min())
							.MaxValue(TNumericLimits<int8>::Max())
							.Value(_Data.Value)
							.OnValueChanged_Lambda([this](int8 NewValue)
								{
									// Update data and sync text box
									_Data.Value = NewValue;
									UE_LOG(LogTemp, Log, TEXT("Byte property is now %d"),
										static_cast<int32>(_Data.Value));
									if (_EditableTextBox)
									{
										_EditableTextBox->SetText(FText::FromString(
											FString::Printf(TEXT("0x%02X"),
												static_cast<int32>(_Data.Value))));
									}
								})
							.OnValueCommitted_Lambda([this](int8 NewValue, ETextCommit::Type CommitType)
								{
									// Broadcast value commit when Enter is pressed or focus lost
									_Data.Value = NewValue;
									UE_LOG(LogTemp, Log, TEXT("Byte property '%s' committed from spin box: %d"),
										*_Name, static_cast<int32>(_Data.Value));
									BroadcastValueCommitted(FString::FromInt(static_cast<int32>(_Data.Value)));
								})
					]
			]
	];
}

/**
 * Sets the backing data and updates the spin box display.
 */
void SByteSubWidget::SetData(FTTcPrimitivePropertyByteType InData)
{
	_Data = InData;
	if (_SpinBox.IsValid())
	{
		_SpinBox->SetValue(_Data.Value);
	}
	Invalidate(EInvalidateWidgetReason::Paint);
}

END_SLATE_FUNCTION_BUILD_OPTIMIZATION
