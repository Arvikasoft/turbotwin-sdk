// Copyright 2026 Arvikasoft.

/**
 * @file SDateTimeSubWidget.cpp
 * @brief Implementation of SDateTimeSubWidget for full DateTime primitive property editing.
 */

#include "Slate/DtdlPrimitiveSchemaWidgets/SDateTimeSubWidget.h"
#include "SlateOptMacros.h"

/**
 * Initializes all combo box option arrays.
 * Populates days (1-31), months (names), years (1900-2100),
 * hours (1-12), minutes (0-59), seconds (0-59), milliseconds (0-999), and AM/PM.
 */
void SDateTimeSubWidget::InitializeOptions()
{
	// Days: 01-31
	_DayOptions.Empty();
	for (int32 Day = 1; Day <= 31; ++Day)
	{
		_DayOptions.Add(MakeShared<FString>(FString::Printf(TEXT("%02d"), Day)));
	}

	// Months: Full names
	static const TCHAR* MonthNames[12] =
	{
		TEXT("January"), TEXT("February"), TEXT("March"), TEXT("April"),
		TEXT("May"), TEXT("June"), TEXT("July"), TEXT("August"),
		TEXT("September"), TEXT("October"), TEXT("November"), TEXT("December")
	};

	_MonthOptions.Empty();
	for (int32 i = 0; i < 12; ++i)
	{
		_MonthOptions.Add(MakeShared<FString>(MonthNames[i]));
	}

	// Years: 1900-2100
	_YearOptions.Empty();
	const int32 StartYear = 1900;
	const int32 EndYear = 2100;
	for (int32 Year = StartYear; Year <= EndYear; ++Year)
	{
		_YearOptions.Add(MakeShared<FString>(FString::FromInt(Year)));
	}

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
 * Constructs the widget tree with combo boxes for full DateTime editing.
 * Layout: Date row (Day, Month, Year) + Time row (Hour, Minute, Second, [Millisecond], AM/PM).
 */
void SDateTimeSubWidget::Construct(const FArguments& InArgs)
{
	// Cache initial data and common properties
	_Data = InArgs._Data;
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
			// DateTime picker controls
			+ SHorizontalBox::Slot()
			.FillWidth(1.f)
			[
				SNew(SVerticalBox)
					// Date row: Day, Month, Year
					+ SVerticalBox::Slot()
					[
						SNew(SHorizontalBox)
							// Day combo box
							+ SHorizontalBox::Slot()
							.AutoWidth()
							.Padding(1.f, 0.f)
							[
								SAssignNew(_DayComboBox, SComboBox<TSharedPtr<FString>>)
									.OptionsSource(&_DayOptions)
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

											// Update day while preserving other components
											const int32 Day = FCString::Atoi(**NewSelection);

											const int32 Year = _Data.Value.ToFDateTime().GetYear();
											const int32 Month = _Data.Value.ToFDateTime().GetMonth();
											const int32 Hour = _Data.Value.ToFDateTime().GetHour();
											const int32 Minute = _Data.Value.ToFDateTime().GetMinute();
											const int32 Second = _Data.Value.ToFDateTime().GetSecond();
											const int32 Millisecond = _Data.Value.ToFDateTime().GetMillisecond();

											_Data.Value = FSpacetimeDBTimestamp::FromFDateTime(FDateTime(Year, Month, Day, Hour, Minute, Second, Millisecond));
											UE_LOG(LogTemp, Log, TEXT("DateTime property '%s' committed: %s"), *_Name, *_Data.Value.ToString());

											// Broadcast value commit immediately on combo box selection
											BroadcastValueCommitted(_Data.Value.ToString());
										})
									[
										SNew(STextBlock)
											.Font(CustomSlateStyles::_LabelFont8())
											.Text_Lambda([this]() -> FText
												{
													return FText::FromString(FString::Printf(TEXT("%02d"), _Data.Value.ToFDateTime().GetDay()));
												})
									]
							]
							// Month combo box
							+ SHorizontalBox::Slot()
							.AutoWidth()
							.Padding(1.f, 0.f)
							[
								SAssignNew(_MonthComboBox, SComboBox<TSharedPtr<FString>>)
									.OptionsSource(&_MonthOptions)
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

											// Find month index from selection
											int32 NewMonth = _Data.Value.ToFDateTime().GetMonth();
											for (int32 Index = 0; Index < _MonthOptions.Num(); ++Index)
											{
												if (_MonthOptions[Index] == NewSelection)
												{
													NewMonth = Index + 1;
													break;
												}
											}

											const int32 Year = _Data.Value.ToFDateTime().GetYear();
											const int32 Day = _Data.Value.ToFDateTime().GetDay();
											const int32 Hour = _Data.Value.ToFDateTime().GetHour();
											const int32 Minute = _Data.Value.ToFDateTime().GetMinute();
											const int32 Second = _Data.Value.ToFDateTime().GetSecond();
											const int32 Millisecond = _Data.Value.ToFDateTime().GetMillisecond();

											_Data.Value = FSpacetimeDBTimestamp::FromFDateTime(FDateTime(Year, NewMonth, Day, Hour, Minute, Second, Millisecond));
											UE_LOG(LogTemp, Log, TEXT("DateTime property '%s' committed: %s"), *_Name, *_Data.Value.ToString());

											// Broadcast value commit immediately on combo box selection
											BroadcastValueCommitted(_Data.Value.ToString());
										})
									[
										SNew(STextBlock)
											.Font(CustomSlateStyles::_LabelFont8())
											.Text_Lambda([this]() -> FText
												{
													static const TCHAR* MonthNames[12] =
													{
														TEXT("January"), TEXT("February"), TEXT("March"), TEXT("April"),
														TEXT("May"),     TEXT("June"),     TEXT("July"),  TEXT("August"),
														TEXT("September"), TEXT("October"), TEXT("November"), TEXT("December")
													};

													int32 Month = FMath::Clamp(_Data.Value.ToFDateTime().GetMonth(), 1, 12);
													return FText::FromString(MonthNames[Month - 1]);
												})
									]
							]
							// Year combo box
							+ SHorizontalBox::Slot()
							.AutoWidth()
							.Padding(1.f, 0.f)
							[
								SAssignNew(_YearComboBox, SComboBox<TSharedPtr<FString>>)
									.OptionsSource(&_YearOptions)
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

											const int32 Year = FCString::Atoi(**NewSelection);
											const int32 Month = _Data.Value.ToFDateTime().GetMonth();
											const int32 Day = _Data.Value.ToFDateTime().GetDay();
											const int32 Hour = _Data.Value.ToFDateTime().GetHour();
											const int32 Minute = _Data.Value.ToFDateTime().GetMinute();
											const int32 Second = _Data.Value.ToFDateTime().GetSecond();
											const int32 Millisecond = _Data.Value.ToFDateTime().GetMillisecond();

											_Data.Value = FSpacetimeDBTimestamp::FromFDateTime(FDateTime(Year, Month, Day, Hour, Minute, Second, Millisecond));
											UE_LOG(LogTemp, Log, TEXT("DateTime property '%s' committed: %s"), *_Name, *_Data.Value.ToString());

											// Broadcast value commit immediately on combo box selection
											BroadcastValueCommitted(_Data.Value.ToString());
										})
									[
										SNew(STextBlock)
											.Font(CustomSlateStyles::_LabelFont8())
											.Text_Lambda([this]() -> FText
												{
													const int32 Year = _Data.Value.ToFDateTime().GetYear();
													return FText::FromString(FString::FromInt(Year));
												})
									]
							]
					]
					// Time row: Hour, Minute, Second, [Millisecond], AM/PM
					+ SVerticalBox::Slot()
					.Padding(0.f, 2.f, 0.f, 0.f)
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

											UE_LOG(LogTemp, Log, TEXT("DateTime property '%s' committed: %s"), *_Name, *_Data.Value.ToString());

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
											const int32 Year = _Data.Value.ToFDateTime().GetYear();
											const int32 Month = _Data.Value.ToFDateTime().GetMonth();
											const int32 Day = _Data.Value.ToFDateTime().GetDay();
											const int32 Hour = _Data.Value.ToFDateTime().GetHour();
											const int32 Second = _Data.Value.ToFDateTime().GetSecond();
											const int32 Millisecond = _Data.Value.ToFDateTime().GetMillisecond();

											_Data.Value = FSpacetimeDBTimestamp::FromFDateTime(FDateTime(Year, Month, Day, Hour, Minute, Second, Millisecond));
											UE_LOG(LogTemp, Log, TEXT("DateTime property '%s' committed: %s"), *_Name, *_Data.Value.ToString());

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
											const int32 Year = _Data.Value.ToFDateTime().GetYear();
											const int32 Month = _Data.Value.ToFDateTime().GetMonth();
											const int32 Day = _Data.Value.ToFDateTime().GetDay();
											const int32 Hour = _Data.Value.ToFDateTime().GetHour();
											const int32 Minute = _Data.Value.ToFDateTime().GetMinute();
											const int32 Millisecond = _Data.Value.ToFDateTime().GetMillisecond();

											_Data.Value = FSpacetimeDBTimestamp::FromFDateTime(FDateTime(Year, Month, Day, Hour, Minute, Second, Millisecond));
											UE_LOG(LogTemp, Log, TEXT("DateTime property '%s' committed: %s"), *_Name, *_Data.Value.ToString());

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
											const int32 Year = _Data.Value.ToFDateTime().GetYear();
											const int32 Month = _Data.Value.ToFDateTime().GetMonth();
											const int32 Day = _Data.Value.ToFDateTime().GetDay();
											const int32 Hour = _Data.Value.ToFDateTime().GetHour();
											const int32 Minute = _Data.Value.ToFDateTime().GetMinute();
											const int32 Second = _Data.Value.ToFDateTime().GetSecond();

											_Data.Value = FSpacetimeDBTimestamp::FromFDateTime(FDateTime(Year, Month, Day, Hour, Minute, Second, Ms));
											UE_LOG(LogTemp, Log, TEXT("DateTime property '%s' committed: %s"), *_Name, *_Data.Value.ToString());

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

											UE_LOG(LogTemp, Log, TEXT("DateTime property '%s' committed: %s"), *_Name, *_Data.Value.ToString());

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
			]
	];
}

/**
 * Sets the backing data. Combo boxes update via their Text_Lambda bindings.
 */
void SDateTimeSubWidget::SetData(const FTTcPrimitivePropertyDateTimeType& InData)
{
	_Data = InData;
	Invalidate(EInvalidateWidgetReason::Paint);
}

END_SLATE_FUNCTION_BUILD_OPTIMIZATION
