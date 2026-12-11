// Copyright 2026 Arvikasoft.

/**
 * @file SMapPropertyWidget.cpp
 * @brief Implementation of SMapPropertyWidget for Map property editing.
 */

#include "Slate/DtdlPrimitiveSchemaWidgets/SMapPropertyWidget.h"
#include "SlateOptMacros.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Views/STableRow.h"
#include "Widgets/Layout/SScrollBox.h"
#include "ModuleBindings/Types/TTcStringStringPairType.g.h"
#include "ModuleBindings/Types/TTcStringIntegerPairType.g.h"
#include "ModuleBindings/Types/TTcStringDoublePairType.g.h"
#include "ModuleBindings/Types/TTcStringBooleanPairType.g.h"

BEGIN_SLATE_FUNCTION_BUILD_OPTIMIZATION

void SMapPropertyWidget::Construct(const FArguments& InArgs)
{
	// Cache initial data and common properties
	_Data = InArgs._Data;
	InitPrimitive(InArgs._Name, InArgs._Type, InArgs._ReadOnly);
	_bNameVisible = InArgs._NameVisible;

	// Build pairs from data
	RefreshPairs();

	// Get value type name
	FString ValueTypeName;
	switch (_Data.Data.Tag)
	{
		case ETTcMapValueTag::String: ValueTypeName = TEXT("String"); break;
		case ETTcMapValueTag::Integer: ValueTypeName = TEXT("Integer"); break;
		case ETTcMapValueTag::Double: ValueTypeName = TEXT("Double"); break;
		case ETTcMapValueTag::Float: ValueTypeName = TEXT("Float"); break;
		case ETTcMapValueTag::Boolean: ValueTypeName = TEXT("Boolean"); break;
		case ETTcMapValueTag::Long: ValueTypeName = TEXT("Long"); break;
		default: ValueTypeName = TEXT("Value"); break;
	}

	// Build widget hierarchy
	ChildSlot
	[
		SNew(SVerticalBox)
			// Header with property name
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0, 0, 0, 4)
			[
				SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					[
						SNew(SBox)
							.Visibility_Lambda([this]() {
								return _bNameVisible ? EVisibility::Visible : EVisibility::Collapsed;
							})
							[
								SNew(STextBlock)
									.Font(CustomSlateStyles::_LabelFont8())
									.Text(FText::FromString(FString::Printf(TEXT("%s [Map<String, %s>]"), *_Name, *ValueTypeName)))
							]
					]
					+ SHorizontalBox::Slot()
					.FillWidth(1.0f)
					[
						SNullWidget::NullWidget
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.Padding(4, 0, 0, 0)
					[
						SNew(SButton)
							.Text(FText::FromString(TEXT("+")))
							.IsEnabled_Lambda([this]() { return !_bReadOnly; })
							.OnClicked(this, &SMapPropertyWidget::OnAddClicked)
					]
			]
			// Column headers
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0, 0, 0, 2)
			[
				SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.FillWidth(0.4f)
					.Padding(0, 0, 4, 0)
					[
						SNew(STextBlock)
							.Font(CustomSlateStyles::_LabelFont8())
							.Text(FText::FromString(TEXT("Key")))
					]
					+ SHorizontalBox::Slot()
					.FillWidth(0.6f)
					[
						SNew(STextBlock)
							.Font(CustomSlateStyles::_LabelFont8())
							.Text(FText::FromString(TEXT("Value")))
					]
			]
			// List of key-value pairs
			+ SVerticalBox::Slot()
			.AutoHeight()
			.MaxHeight(200.0f)
			[
				SNew(SScrollBox)
					+ SScrollBox::Slot()
					[
						SAssignNew(_ListView, SListView<TSharedPtr<FMapKeyValuePair>>)
							.ListItemsSource(&_Pairs)
							.OnGenerateRow(this, &SMapPropertyWidget::GenerateRow)
							.SelectionMode(ESelectionMode::None)
					]
			]
	];
}

void SMapPropertyWidget::RefreshPairs()
{
	_Pairs.Empty();

	// Convert map data to key-value pairs based on type
	if (_Data.Data.IsString())
	{
		TArray<FTTcStringStringPairType> Entries = _Data.Data.GetAsString();
		for (const FTTcStringStringPairType& Entry : Entries)
		{
			_Pairs.Add(MakeShareable(new FMapKeyValuePair(Entry.Key, Entry.Value)));
		}
	}
	else if (_Data.Data.IsInteger())
	{
		TArray<FTTcStringIntegerPairType> Entries = _Data.Data.GetAsInteger();
		for (const FTTcStringIntegerPairType& Entry : Entries)
		{
			_Pairs.Add(MakeShareable(new FMapKeyValuePair(Entry.Key, FString::FromInt(Entry.Value))));
		}
	}
	else if (_Data.Data.IsDouble())
	{
		TArray<FTTcStringDoublePairType> Entries = _Data.Data.GetAsDouble();
		for (const FTTcStringDoublePairType& Entry : Entries)
		{
			_Pairs.Add(MakeShareable(new FMapKeyValuePair(Entry.Key, FString::Printf(TEXT("%f"), Entry.Value))));
		}
	}
	else if (_Data.Data.IsBoolean())
	{
		TArray<FTTcStringBooleanPairType> Entries = _Data.Data.GetAsBoolean();
		for (const FTTcStringBooleanPairType& Entry : Entries)
		{
			_Pairs.Add(MakeShareable(new FMapKeyValuePair(Entry.Key, Entry.Value ? TEXT("true") : TEXT("false"))));
		}
	}
	else
	{
		// For other types, show a placeholder
		_Pairs.Add(MakeShareable(new FMapKeyValuePair(TEXT(""), TEXT("[Unsupported map type]"))));
	}
}

TSharedRef<ITableRow> SMapPropertyWidget::GenerateRow(TSharedPtr<FMapKeyValuePair> Item, const TSharedRef<STableViewBase>& OwnerTable)
{
	return SNew(STableRow<TSharedPtr<FMapKeyValuePair>>, OwnerTable)
		.Padding(FMargin(2.0f))
		[
			SNew(SHorizontalBox)
				// Key input
				+ SHorizontalBox::Slot()
				.FillWidth(0.4f)
				.Padding(0, 0, 4, 0)
				[
					SNew(SEditableTextBox)
						.Font(CustomSlateStyles::_LabelFont8())
						.IsReadOnly_Lambda([this]() { return _bReadOnly; })
						.Text(FText::FromString(Item.IsValid() ? Item->Key : TEXT("")))
						.OnTextCommitted_Lambda([this, Item](const FText& NewText, ETextCommit::Type)
						{
							OnKeyChanged(NewText, Item);
						})
				]
				// Value input
				+ SHorizontalBox::Slot()
				.FillWidth(0.6f)
				[
					SNew(SEditableTextBox)
						.Font(CustomSlateStyles::_LabelFont8())
						.IsReadOnly_Lambda([this]() { return _bReadOnly; })
						.Text(FText::FromString(Item.IsValid() ? Item->Value : TEXT("")))
						.OnTextCommitted_Lambda([this, Item](const FText& NewText, ETextCommit::Type)
						{
							OnValueChanged(NewText, Item);
						})
				]
				// Remove button
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.Padding(4, 0, 0, 0)
				[
					SNew(SButton)
						.Text(FText::FromString(TEXT("-")))
						.IsEnabled_Lambda([this]() { return !_bReadOnly; })
						.OnClicked_Lambda([this, Item]()
						{
							OnRemoveClicked(Item);
							return FReply::Handled();
						})
				]
		];
}

FReply SMapPropertyWidget::OnAddClicked()
{
	// Add a new empty key-value pair
	_Pairs.Add(MakeShareable(new FMapKeyValuePair(TEXT(""), TEXT(""))));

	if (_ListView.IsValid())
	{
		_ListView->RequestListRefresh();
	}

	// Update backing data
	SyncDataFromPairs();

	UE_LOG(LogTemp, Log, TEXT("Map property '%s': Added new pair, count is now %d"), *_Name, _Pairs.Num());
	return FReply::Handled();
}

void SMapPropertyWidget::OnRemoveClicked(TSharedPtr<FMapKeyValuePair> Item)
{
	_Pairs.Remove(Item);

	if (_ListView.IsValid())
	{
		_ListView->RequestListRefresh();
	}

	// Update backing data
	SyncDataFromPairs();

	UE_LOG(LogTemp, Log, TEXT("Map property '%s': Removed pair, count is now %d"), *_Name, _Pairs.Num());
}

void SMapPropertyWidget::OnKeyChanged(const FText& NewText, TSharedPtr<FMapKeyValuePair> Item)
{
	if (Item.IsValid())
	{
		Item->Key = NewText.ToString();
		UE_LOG(LogTemp, Log, TEXT("Map property '%s' key changed to: %s"), *_Name, *Item->Key);

		// Update backing data
		SyncDataFromPairs();
	}
}

void SMapPropertyWidget::OnValueChanged(const FText& NewText, TSharedPtr<FMapKeyValuePair> Item)
{
	if (Item.IsValid())
	{
		Item->Value = NewText.ToString();
		UE_LOG(LogTemp, Log, TEXT("Map property '%s' value changed to: %s"), *_Name, *Item->Value);

		// Update backing data
		SyncDataFromPairs();
	}
}

void SMapPropertyWidget::SyncDataFromPairs()
{
	// Convert _Pairs back to the appropriate map type in _Data.Data
	if (_Data.Data.IsString() || _Data.Data.Tag == ETTcMapValueTag::String)
	{
		TArray<FTTcStringStringPairType> Entries;
		for (const TSharedPtr<FMapKeyValuePair>& Pair : _Pairs)
		{
			if (Pair.IsValid())
			{
				FTTcStringStringPairType Entry;
				Entry.Key = Pair->Key;
				Entry.Value = Pair->Value;
				Entries.Add(Entry);
			}
		}
		_Data.Data = FTTcMapValueType::String(Entries);
	}
	else if (_Data.Data.IsInteger())
	{
		TArray<FTTcStringIntegerPairType> Entries;
		for (const TSharedPtr<FMapKeyValuePair>& Pair : _Pairs)
		{
			if (Pair.IsValid())
			{
				FTTcStringIntegerPairType Entry;
				Entry.Key = Pair->Key;
				Entry.Value = FCString::Atoi(*Pair->Value);
				Entries.Add(Entry);
			}
		}
		_Data.Data = FTTcMapValueType::Integer(Entries);
	}
	else if (_Data.Data.IsDouble())
	{
		TArray<FTTcStringDoublePairType> Entries;
		for (const TSharedPtr<FMapKeyValuePair>& Pair : _Pairs)
		{
			if (Pair.IsValid())
			{
				FTTcStringDoublePairType Entry;
				Entry.Key = Pair->Key;
				Entry.Value = FCString::Atod(*Pair->Value);
				Entries.Add(Entry);
			}
		}
		_Data.Data = FTTcMapValueType::Double(Entries);
	}
	else if (_Data.Data.IsBoolean())
	{
		TArray<FTTcStringBooleanPairType> Entries;
		for (const TSharedPtr<FMapKeyValuePair>& Pair : _Pairs)
		{
			if (Pair.IsValid())
			{
				FTTcStringBooleanPairType Entry;
				Entry.Key = Pair->Key;
				Entry.Value = Pair->Value.Equals(TEXT("true"), ESearchCase::IgnoreCase) || Pair->Value.Equals(TEXT("1"));
				Entries.Add(Entry);
			}
		}
		_Data.Data = FTTcMapValueType::Boolean(Entries);
	}
}

void SMapPropertyWidget::SetData(const FSTDBMapProperty& InData)
{
	_Data = InData;
	RefreshPairs();

	if (_ListView.IsValid())
	{
		_ListView->RequestListRefresh();
	}
}

END_SLATE_FUNCTION_BUILD_OPTIMIZATION
