// Copyright 2026 Arvikasoft.

/**
 * @file STimeSubWidget.cpp
 * @brief Implementation of STimeSubWidget for Time (time-only) primitive property editing.
 */

#include "Slate/DtdlPrimitiveSchemaWidgets/STimeSubWidget.h"
#include "SlateOptMacros.h"

/**
 * Initializes all combo box option arrays.
 * Populates hours (1-12), minutes (0-59), seconds (0-59),
 * milliseconds (0-999), and AM/PM.
 */
void STimeSubWidget::InitializeOptions()
{
	// Hours: 01-12 (12-hour format)
	_HourOptions.Empty();
	for (int32 Hour = 1; Hour <= 12; ++Hour)
	{
		_HourOptions.Add(MakeShared<FString>(FString::Printf(TEXT("%02d"), Hour)));
	}

	// Minutes and Seconds: 00-59
	_MinuteOptions.Empty();
	_SecondOptions.Empty();
	for (int32 V = 0; V <= 59; ++V)
	{
		_MinuteOptions.Add(MakeShared<FString>(FString::Printf(TEXT("%02d"), V)));
		_SecondOptions.Add(MakeShared<FString>(FString::Printf(TEXT("%02d"), V)));
	}

	// Milliseconds: 000-999
	_MillisecondOptions.Empty();
	for (int32 Ms = 0; Ms <= 999; ++Ms)
	{
		_MillisecondOptions.Add(MakeShared<FString>(FString::Printf(TEXT("%03d"), Ms)));
	}

	// AM/PM
	static const TCHAR* AmPm[2] =
	{
		TEXT("AM"), TEXT("PM")
	};

	_AmPmOptions.Empty();
	for (int32 i = 0; i < 2; ++i)
	{
		_AmPmOptions.Add(MakeShared<FString>(AmPm[i]));
	}
}

BEGIN_SLATE_FUNCTION_BUILD_OPTIMIZATION

/**
 * Constructs the widget tree with combo boxes for time-only editing.
 * Layout: Hour, Minute, Second, [Millisecond], AM/PM combo boxes.
 */
void STimeSubWidget::Construct(const FArguments& InArgs)
{
	// Cache initial data and common properties
	_Data = InArgs._Data;
	_bAm = _Data.Value.ToFDateTime().GetHour() < 12;
	InitPrimitive(InArgs._Name, InArgs._Type, InArgs._ReadOnly);
	InitializeOptions();

	// Build widget hierarchy
	ChildSlot
	[
		SNew(SHorizontalBox)
			// Property name label
			+ SHorizontalBox::Slot()
			.AutoWidth()
			[
				ADD_NAME()
			]
			// Time picker controls
			+ SHorizontalBox::Slot()
			.FillWidth(1.f)
			[
				SNew(SHorizontalBox)
					// Hour combo box (12-hour format)
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.Padding(1.f, 0.f)
					[
						SAssignNew(_HourComboBox, SComboBox<TSharedPtr<FString>>)
							.OptionsSource(&_HourOptions)
							.IsEnabled_Lambda([this]() -> bool
								{
									return !_bReadOnly;
								})
							.OnGenerateWidget_Lambda([](TSharedPtr<FString> InItem)
								{
									return SNew(STextBlock)
										.Font(CustomSlateStyles::_LabelFont8())
										.Text(FText::FromString(InItem.IsValid() ? *InItem : TEXT("")));
								})
							.OnSelectionChanged_Lambda([this](TSharedPtr<FString> NewSelection, ESelectInfo::Type)
								{
									if (!NewSelection.IsValid())
									{
										return;
									}

									// Convert 12-hour to 24-hour format
									FDateTime Current = _Data.Value.ToFDateTime();
									const int32 SelectedHour12 = FCString::Atoi(**NewSelection);
									const bool bIsAm = Current.GetHour() < 12;
									int32 NewHour24 = SelectedHour12 % 12;
									if (!bIsAm)
									{
										NewHour24 += 12;
									}

									_Data.Value = FSpacetimeDBTimestamp::FromFDateTime(
										FDateTime(Current.GetYear(), Current.GetMonth(), Current.GetDay(),
											NewHour24, Current.GetMinute(), Current.GetSecond(), Current.GetMillisecond()));

									UE_LOG(LogTemp, Log, TEXT("Time property '%s' committed: %s"), *_Name, *_Data.Value.ToString());

									// Broadcast value commit immediately on combo box selection
									BroadcastValueCommitted(_Data.Value.ToString());
								})
							[
								SNew(STextBlock)
									.Font(CustomSlateStyles::_LabelFont8())
									.Text_Lambda([this]() -> FText
										{
											const int32 Hour24 = _Data.Value.ToFDateTime().GetHour();
											int32 Hour12 = Hour24 % 12;
											if (Hour12 == 0)
											{
												Hour12 = 12;
											}
											return FText::FromString(FString::Printf(TEXT("%02d"), Hour12));
										})
							]
					]
					// Minute combo box
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.Padding(1.f, 0.f)
					[
						SAssignNew(_MinuteComboBox, SComboBox<TSharedPtr<FString>>)
							.OptionsSource(&_MinuteOptions)
							.IsEnabled_Lambda([this]() -> bool
								{
									return !_bReadOnly;
								})
							.OnGenerateWidget_Lambda([](TSharedPtr<FString> InItem)
								{
									return SNew(STextBlock)
										.Font(CustomSlateStyles::_LabelFont8())
										.Text(FText::FromString(InItem.IsValid() ? *InItem : TEXT("")));
								})
							.OnSelectionChanged_Lambda([this](TSharedPtr<FString> NewSelection, ESelectInfo::Type)
								{
									if (!NewSelection.IsValid())
									{
										return;
									}

									const int32 Minute = FCString::Atoi(**NewSelection);
									const FDateTime Current = _Data.Value.ToFDateTime();
									const int32 Year = Current.GetYear();
									const int32 Month = Current.GetMonth();
									const int32 Day = Current.GetDay();
									const int32 Hour = Current.GetHour();
									const int32 Second = Current.GetSecond();
									const int32 Millisecond = Current.GetMillisecond();

									_Data.Value = FSpacetimeDBTimestamp::FromFDateTime(FDateTime(Year, Month, Day, Hour, Minute, Second, Millisecond));
									UE_LOG(LogTemp, Log, TEXT("Time property '%s' committed: %s"), *_Name, *_Data.Value.ToString());

									// Broadcast value commit immediately on combo box selection
									BroadcastValueCommitted(_Data.Value.ToString());
								})
							[
								SNew(STextBlock)
									.Font(CustomSlateStyles::_LabelFont8())
									.Text_Lambda([this]() -> FText
										{
											return FText::FromString(FString::Printf(TEXT("%02d"), _Data.Value.ToFDateTime().GetMinute()));
										})
							]
					]
					// Second combo box
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.Padding(1.f, 0.f)
					[
						SAssignNew(_SecondComboBox, SComboBox<TSharedPtr<FString>>)
							.OptionsSource(&_SecondOptions)
							.IsEnabled_Lambda([this]() -> bool
								{
									return !_bReadOnly;
								})
							.OnGenerateWidget_Lambda([](TSharedPtr<FString> InItem)
								{
									return SNew(STextBlock)
										.Font(CustomSlateStyles::_LabelFont8())
										.Text(FText::FromString(InItem.IsValid() ? *InItem : TEXT("")));
								})
							.OnSelectionChanged_Lambda([this](TSharedPtr<FString> NewSelection, ESelectInfo::Type)
								{
									if (!NewSelection.IsValid())
									{
										return;
									}

									const int32 Second = FCString::Atoi(**NewSelection);
									const FDateTime Current = _Data.Value.ToFDateTime();
									const int32 Year = Current.GetYear();
									const int32 Month = Current.GetMonth();
									const int32 Day = Current.GetDay();
									const int32 Hour = Current.GetHour();
									const int32 Minute = Current.GetMinute();
									const int32 Millisecond = Current.GetMillisecond();

									_Data.Value = FSpacetimeDBTimestamp::FromFDateTime(FDateTime(Year, Month, Day, Hour, Minute, Second, Millisecond));
									UE_LOG(LogTemp, Log, TEXT("Time property '%s' committed: %s"), *_Name, *_Data.Value.ToString());

									// Broadcast value commit immediately on combo box selection
									BroadcastValueCommitted(_Data.Value.ToString());
								})
							[
								SNew(STextBlock)
									.Font(CustomSlateStyles::_LabelFont8())
									.Text_Lambda([this]() -> FText
										{
											return FText::FromString(FString::Printf(TEXT("%02d"), _Data.Value.ToFDateTime().GetSecond()));
										})
							]
					]
					// Millisecond combo box (collapsed by default)
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.Padding(4.f, 0.f, 1.f, 0.f)
					[
						SAssignNew(_MillisecondComboBox, SComboBox<TSharedPtr<FString>>)
							.Visibility(EVisibility::Collapsed)
							.OptionsSource(&_MillisecondOptions)
							.IsEnabled_Lambda([this]() -> bool
								{
									return !_bReadOnly;
								})
							.OnGenerateWidget_Lambda([](TSharedPtr<FString> InItem)
								{
									return SNew(STextBlock)
										.Font(CustomSlateStyles::_LabelFont8())
										.Text(FText::FromString(InItem.IsValid() ? *InItem : TEXT("")));
								})
							.OnSelectionChanged_Lambda([this](TSharedPtr<FString> NewSelection, ESelectInfo::Type)
								{
									if (!NewSelection.IsValid())
									{
										return;
									}

									const int32 Ms = FCString::Atoi(**NewSelection);
									const FDateTime Current = _Data.Value.ToFDateTime();
									const int32 Year = Current.GetYear();
									const int32 Month = Current.GetMonth();
									const int32 Day = Current.GetDay();
									const int32 Hour = Current.GetHour();
									const int32 Minute = Current.GetMinute();
									const int32 Second = Current.GetSecond();

									_Data.Value = FSpacetimeDBTimestamp::FromFDateTime(FDateTime(Year, Month, Day, Hour, Minute, Second, Ms));
									UE_LOG(LogTemp, Log, TEXT("Time property '%s' committed: %s"), *_Name, *_Data.Value.ToString());

									// Broadcast value commit immediately on combo box selection
									BroadcastValueCommitted(_Data.Value.ToString());
								})
							[
								SNew(STextBlock)
									.Font(CustomSlateStyles::_LabelFont8())
									.Text_Lambda([this]() -> FText
										{
											return FText::FromString(
												FString::Printf(TEXT("%03d"), _Data.Value.ToFDateTime().GetMillisecond()));
										})
							]
					]
					// AM/PM combo box
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.Padding(1.f, 0.f)
					[
						SAssignNew(_AmPmComboBox, SComboBox<TSharedPtr<FString>>)
							.OptionsSource(&_AmPmOptions)
							.IsEnabled_Lambda([this]() -> bool
								{
									return !_bReadOnly;
								})
							.OnGenerateWidget_Lambda([](TSharedPtr<FString> InItem)
								{
									return SNew(STextBlock)
										.Font(CustomSlateStyles::_LabelFont8())
										.Text(FText::FromString(InItem.IsValid() ? *InItem : TEXT("")));
								})
							.OnSelectionChanged_Lambda([this](TSharedPtr<FString> NewSelection, ESelectInfo::Type)
								{
									if (!NewSelection.IsValid())
									{
										return;
									}

									// Toggle AM/PM and adjust hour accordingly
									FDateTime Current = _Data.Value.ToFDateTime();
									int32 Hour = Current.GetHour();

									if (NewSelection->Equals(TEXT("AM")))
									{
										_bAm = true;
										if (Hour >= 12)
										{
											Hour -= 12;
										}
									}
									else
									{
										_bAm = false;
										if (Hour < 12)
										{
											Hour += 12;
										}
									}

									const int32 Year = Current.GetYear();
									const int32 Month = Current.GetMonth();
									const int32 Day = Current.GetDay();
									const int32 Minute = Current.GetMinute();
									const int32 Second = Current.GetSecond();
									const int32 Ms = Current.GetMillisecond();

									_Data.Value = FSpacetimeDBTimestamp::FromFDateTime(
										FDateTime(Year, Month, Day, Hour, Minute, Second, Ms));

									UE_LOG(LogTemp, Log, TEXT("Time property '%s' committed: %s"), *_Name, *_Data.Value.ToString());

									// Broadcast value commit immediately on combo box selection
									BroadcastValueCommitted(_Data.Value.ToString());
								})
							[
								SNew(STextBlock)
									.Font(CustomSlateStyles::_LabelFont8())
									.Text_Lambda([this]() -> FText
										{
											return FText::FromString(_bAm ? TEXT("AM") : TEXT("PM"));
										})
							]
					]
			]
	];
}

/**
 * Sets the backing data. Combo boxes update via their Text_Lambda bindings.
 */
void STimeSubWidget::SetData(const FTTcPrimitivePropertyTimeType& InData)
{
	_Data = InData;
	Invalidate(EInvalidateWidgetReason::Paint);
}

END_SLATE_FUNCTION_BUILD_OPTIMIZATION
