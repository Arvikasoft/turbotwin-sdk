// Copyright 2026 Arvikasoft.

/**
 * @file SDateSubWidget.cpp
 * @brief Implementation of SDateSubWidget for Date (date-only) primitive property editing.
 */

#include "Slate/DtdlPrimitiveSchemaWidgets/SDateSubWidget.h"
#include "SlateOptMacros.h"

/**
 * Initializes all combo box option arrays.
 * Populates days (1-31), months (names), and years (1900-2100).
 */
void SDateSubWidget::InitializeOptions()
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
}

BEGIN_SLATE_FUNCTION_BUILD_OPTIMIZATION

/**
 * Constructs the widget tree with combo boxes for date-only editing.
 * Layout: Day, Month, Year combo boxes.
 */
void SDateSubWidget::Construct(const FArguments& InArgs)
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
			// Date picker controls
			+ SHorizontalBox::Slot()
			.FillWidth(1.f)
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

									// Update day while preserving month and year
									const int32 Day = FCString::Atoi(**NewSelection);
									const FDateTime Current = _Data.Value.ToFDateTime();
									const int32 Year = Current.GetYear();
									const int32 Month = Current.GetMonth();

									_Data.Value = FSpacetimeDBTimestamp::FromFDateTime(FDateTime(Year, Month, Day, 0, 0, 0, 0));
									UE_LOG(LogTemp, Log, TEXT("Date property '%s' committed: %s"), *_Name, *_Data.Value.ToString());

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

									const FDateTime Current = _Data.Value.ToFDateTime();
									const int32 Year = Current.GetYear();
									const int32 Day = Current.GetDay();

									_Data.Value = FSpacetimeDBTimestamp::FromFDateTime(FDateTime(Year, NewMonth, Day, 0, 0, 0, 0));
									UE_LOG(LogTemp, Log, TEXT("Date property '%s' committed: %s"), *_Name, *_Data.Value.ToString());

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
												TEXT("May"), TEXT("June"), TEXT("July"), TEXT("August"),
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
									const FDateTime Current = _Data.Value.ToFDateTime();
									const int32 Month = Current.GetMonth();
									const int32 Day = Current.GetDay();

									_Data.Value = FSpacetimeDBTimestamp::FromFDateTime(FDateTime(Year, Month, Day, 0, 0, 0, 0));
									UE_LOG(LogTemp, Log, TEXT("Date property '%s' committed: %s"), *_Name, *_Data.Value.ToString());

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
	];
}

/**
 * Sets the backing data. Combo boxes update via their Text_Lambda bindings.
 */
void SDateSubWidget::SetData(const FTTcPrimitivePropertyDateType& InData)
{
	_Data = InData;
	Invalidate(EInvalidateWidgetReason::Paint);
}

END_SLATE_FUNCTION_BUILD_OPTIMIZATION
