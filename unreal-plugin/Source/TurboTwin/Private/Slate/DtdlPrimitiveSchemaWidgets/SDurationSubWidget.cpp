// Copyright 2026 Arvikasoft.
/**
 * @file SDurationSubWidget.cpp
 * @brief Implementation of SDurationSubWidget for Duration (time span) primitive property editing.
 */

#include "Slate/DtdlPrimitiveSchemaWidgets/SDurationSubWidget.h"
#include "SlateOptMacros.h"
#include "Styles/CustomSlateStyles.h"
#include "UI/UiUtilities.h"

BEGIN_SLATE_FUNCTION_BUILD_OPTIMIZATION

/**
 * Constructs the widget tree with numeric entry boxes for duration editing.
 * Layout: Days (D), Hours (H), Minutes (M), Seconds (S), Milliseconds (MS).
 */
void SDurationSubWidget::Construct(const FArguments& InArgs)
{
	// Cache initial data and common properties
	_Data = InArgs._Data;
	InitPrimitive(InArgs._Name, InArgs._Type, InArgs._ReadOnly);

	// Build widget hierarchy
	ChildSlot
		[
			SNew(SHorizontalBox)
				// Property name label
				+ SHorizontalBox::Slot()
				[
					ADD_NAME()
				]
				// Duration input controls
				+ SHorizontalBox::Slot()
				[
					SNew(SHorizontalBox)
						// Days label
						+ SHorizontalBox::Slot()
						.AutoWidth()
						.Padding(1.f, 0.f, 2.f, 0.f)
						.VAlign(VAlign_Center)
						[
							MAKE_TEXTBLOCK("D", CustomSlateStyles::_LabelFont8())
								.ToolTipText(FText::FromString(TEXT("Days")))
						]
						// Days numeric entry box
						+ SHorizontalBox::Slot()
						.AutoWidth()
						.Padding(1.f, 0.f)
						[
							SAssignNew(_DaysBox, SNumericEntryBox<int32>)
								.IsEnabled_Lambda([this]() -> bool
									{
										return !_bReadOnly;
									})
								.Font(CustomSlateStyles::_LabelFont8())
								.Value_Lambda([this]() -> TOptional<int32>
									{
										const FTimespan Ts = _Data.Value.ToFTimespan();
										return Ts.GetDays();
									})
								.OnValueCommitted_Lambda([this](int32 NewValue, ETextCommit::Type CommitType)
									{
										// Clamp to non-negative and update duration
										const int32 Days = NewValue < 0 ? 0 : NewValue;

										const FTimespan Current = _Data.Value.ToFTimespan();
										const int32 Hours = Current.GetHours();
										const int32 Minutes = Current.GetMinutes();
										const int32 Seconds = Current.GetSeconds();
										const int32 Millis = Current.GetFractionMilli();

										const int32 FractionNano = Millis * 1000000;
										const FTimespan NewTs(Days, Hours, Minutes, Seconds, FractionNano);

										_Data.Value = FSpacetimeDBTimeDuration::FromFTimespan(NewTs);
										UE_LOG(LogTemp, Log, TEXT("Duration property '%s' committed: %s (CommitType=%d)"), *_Name, *_Data.Value.ToString(), static_cast<int32>(CommitType));

										// Broadcast value commit when Enter is pressed
										if (CommitType == ETextCommit::OnEnter)
										{
											BroadcastValueCommitted(_Data.Value.ToString());
										}
									})
						]
						// Hours label
						+ SHorizontalBox::Slot()
						.AutoWidth()
						.Padding(5.f, 0.f, 2.f, 0.f)
						.VAlign(VAlign_Center)
						[
							MAKE_TEXTBLOCK("H", CustomSlateStyles::_LabelFont8())
								.ToolTipText(FText::FromString(TEXT("Hours")))
						]
						// Hours numeric entry box
						+ SHorizontalBox::Slot()
						.AutoWidth()
						.Padding(1.f, 0.f)
						[
							SAssignNew(_HoursBox, SNumericEntryBox<int32>)
								.IsEnabled_Lambda([this]() -> bool
									{
										return !_bReadOnly;
									})
								.Font(CustomSlateStyles::_LabelFont8())
								.Value_Lambda([this]() -> TOptional<int32>
									{
										const FTimespan Ts = _Data.Value.ToFTimespan();
										return Ts.GetHours();
									})
								.OnValueCommitted_Lambda([this](int32 NewValue, ETextCommit::Type CommitType)
									{
										const int32 Hours = NewValue < 0 ? 0 : NewValue;

										const FTimespan Current = _Data.Value.ToFTimespan();
										const int32 Days = Current.GetDays();
										const int32 Minutes = Current.GetMinutes();
										const int32 Seconds = Current.GetSeconds();
										const int32 Millis = Current.GetFractionMilli();

										const int32 FractionNano = Millis * 1000000;
										const FTimespan NewTs(Days, Hours, Minutes, Seconds, FractionNano);

										_Data.Value = FSpacetimeDBTimeDuration::FromFTimespan(NewTs);
										UE_LOG(LogTemp, Log, TEXT("Duration property '%s' committed: %s (CommitType=%d)"), *_Name, *_Data.Value.ToString(), static_cast<int32>(CommitType));

										// Broadcast value commit when Enter is pressed
										if (CommitType == ETextCommit::OnEnter)
										{
											BroadcastValueCommitted(_Data.Value.ToString());
										}
									})
						]
						// Minutes label
						+ SHorizontalBox::Slot()
						.AutoWidth()
						.Padding(5.f, 0.f, 2.f, 0.f)
						.VAlign(VAlign_Center)
						[
							MAKE_TEXTBLOCK("M", CustomSlateStyles::_LabelFont8())
								.ToolTipText(FText::FromString(TEXT("Minutes")))
						]
						// Minutes numeric entry box
						+ SHorizontalBox::Slot()
						.AutoWidth()
						.Padding(1.f, 0.f)
						[
							SAssignNew(_MinutesBox, SNumericEntryBox<int32>)
								.IsEnabled_Lambda([this]() -> bool
									{
										return !_bReadOnly;
									})
								.Font(CustomSlateStyles::_LabelFont8())
								.Value_Lambda([this]() -> TOptional<int32>
									{
										const FTimespan Ts = _Data.Value.ToFTimespan();
										return Ts.GetMinutes();
									})
								.OnValueCommitted_Lambda([this](int32 NewValue, ETextCommit::Type CommitType)
									{
										const int32 Minutes = NewValue < 0 ? 0 : NewValue;

										const FTimespan Current = _Data.Value.ToFTimespan();
										const int32 Days = Current.GetDays();
										const int32 Hours = Current.GetHours();
										const int32 Seconds = Current.GetSeconds();
										const int32 Millis = Current.GetFractionMilli();

										const int32 FractionNano = Millis * 1000000;
										const FTimespan NewTs(Days, Hours, Minutes, Seconds, FractionNano);

										_Data.Value = FSpacetimeDBTimeDuration::FromFTimespan(NewTs);
										UE_LOG(LogTemp, Log, TEXT("Duration property '%s' committed: %s (CommitType=%d)"), *_Name, *_Data.Value.ToString(), static_cast<int32>(CommitType));

										// Broadcast value commit when Enter is pressed
										if (CommitType == ETextCommit::OnEnter)
										{
											BroadcastValueCommitted(_Data.Value.ToString());
										}
									})
						]
						// Seconds label
						+ SHorizontalBox::Slot()
						.AutoWidth()
						.Padding(5.f, 0.f, 2.f, 0.f)
						.VAlign(VAlign_Center)
						[
							MAKE_TEXTBLOCK("S", CustomSlateStyles::_LabelFont8())
								.ToolTipText(FText::FromString(TEXT("Seconds")))
						]
						// Seconds numeric entry box
						+ SHorizontalBox::Slot()
						.AutoWidth()
						.Padding(1.f, 0.f)
						[
							SAssignNew(_SecondsBox, SNumericEntryBox<int32>)
								.IsEnabled_Lambda([this]() -> bool
									{
										return !_bReadOnly;
									})
								.Font(CustomSlateStyles::_LabelFont8())
								.Value_Lambda([this]() -> TOptional<int32>
									{
										const FTimespan Ts = _Data.Value.ToFTimespan();
										return Ts.GetSeconds();
									})
								.OnValueCommitted_Lambda([this](int32 NewValue, ETextCommit::Type CommitType)
									{
										const int32 Seconds = NewValue < 0 ? 0 : NewValue;

										const FTimespan Current = _Data.Value.ToFTimespan();
										const int32 Days = Current.GetDays();
										const int32 Hours = Current.GetHours();
										const int32 Minutes = Current.GetMinutes();
										const int32 Millis = Current.GetFractionMilli();

										const int32 FractionNano = Millis * 1000000;
										const FTimespan NewTs(Days, Hours, Minutes, Seconds, FractionNano);

										_Data.Value = FSpacetimeDBTimeDuration::FromFTimespan(NewTs);
										UE_LOG(LogTemp, Log, TEXT("Duration property '%s' committed: %s (CommitType=%d)"), *_Name, *_Data.Value.ToString(), static_cast<int32>(CommitType));

										// Broadcast value commit when Enter is pressed
										if (CommitType == ETextCommit::OnEnter)
										{
											BroadcastValueCommitted(_Data.Value.ToString());
										}
									})
						]
						// Milliseconds label
						+ SHorizontalBox::Slot()
						.AutoWidth()
						.Padding(5.f, 0.f, 2.f, 0.f)
						.VAlign(VAlign_Center)
						[
							MAKE_TEXTBLOCK("MS", CustomSlateStyles::_LabelFont8())
								.ToolTipText(FText::FromString(TEXT("Milliseconds")))
						]
						// Milliseconds numeric entry box
						+ SHorizontalBox::Slot()
						.AutoWidth()
						.Padding(1.f, 0.f)
						[
							SAssignNew(_MillisBox, SNumericEntryBox<int32>)
								.IsEnabled_Lambda([this]() -> bool
									{
										return !_bReadOnly;
									})
								.Font(CustomSlateStyles::_LabelFont8())
								.Value_Lambda([this]() -> TOptional<int32>
									{
										const FTimespan Ts = _Data.Value.ToFTimespan();
										return Ts.GetFractionMilli();
									})
								.OnValueCommitted_Lambda([this](int32 NewValue, ETextCommit::Type CommitType)
									{
										const int32 Millis = NewValue < 0 ? 0 : NewValue;

										const FTimespan Current = _Data.Value.ToFTimespan();
										const int32 Days = Current.GetDays();
										const int32 Hours = Current.GetHours();
										const int32 Minutes = Current.GetMinutes();
										const int32 Seconds = Current.GetSeconds();

										const int32 FractionNano = Millis * 1000000;
										const FTimespan NewTs(Days, Hours, Minutes, Seconds, FractionNano);

										_Data.Value = FSpacetimeDBTimeDuration::FromFTimespan(NewTs);
										UE_LOG(LogTemp, Log, TEXT("Duration property '%s' committed: %s (CommitType=%d)"), *_Name, *_Data.Value.ToString(), static_cast<int32>(CommitType));

										// Broadcast value commit when Enter is pressed
										if (CommitType == ETextCommit::OnEnter)
										{
											BroadcastValueCommitted(_Data.Value.ToString());
										}
									})
						]
				]
		];
}

/**
 * Sets the backing data. Numeric entry boxes update via their Value_Lambda bindings.
 */
void SDurationSubWidget::SetData(const FTTcPrimitivePropertyDurationType& InData)
{
	_Data = InData;
	Invalidate(EInvalidateWidgetReason::Paint);
}

END_SLATE_FUNCTION_BUILD_OPTIMIZATION
