// Copyright 2026 Arvikasoft.

/**
 * @file SMapSubWidget.cpp
 * @brief Implementation of SMapSubWidget for displaying/editing map types.
 */

#include "Slate/DtdlComplexSchemaWidgets/SMapSubWidget.h"
#include "Styles/CustomSlateStyles.h"
#include "Styles/TurboTwinIcons.h"

// Slate core widgets
#include "Framework/Application/SlateApplication.h"
#include "Async/Async.h"
#include "Widgets/Views/STableViewBase.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SExpandableArea.h"

// Primitive widget includes for each supported value type
#include "Slate/DtdlPrimitiveSchemaWidgets/SBooleanSubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SByteSubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SUnsignedByteSubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SIntegerSubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SUnsignedIntegerSubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SDoubleSubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SFloatSubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SLongSubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SUnsignedLongSubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SShortSubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SUnsignedShortSubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SStringSubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SDateTimeSubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SDateSubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/STimeSubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SDecimalSubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SDurationSubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SUuidSubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SBytesSubWidget.h"

// Generated pair types
#include "ModuleBindings/Types/TTcStringBooleanPairType.g.h"
#include "ModuleBindings/Types/TTcStringBytePairType.g.h"
#include "ModuleBindings/Types/TTcStringBytesPairType.g.h"
#include "ModuleBindings/Types/TTcStringDatePairType.g.h"
#include "ModuleBindings/Types/TTcStringDateTimePairType.g.h"
#include "ModuleBindings/Types/TTcStringDecimalPairType.g.h"
#include "ModuleBindings/Types/TTcStringDoublePairType.g.h"
#include "ModuleBindings/Types/TTcStringDurationPairType.g.h"
#include "ModuleBindings/Types/TTcStringFloatPairType.g.h"
#include "ModuleBindings/Types/TTcStringIntegerPairType.g.h"
#include "ModuleBindings/Types/TTcStringLongPairType.g.h"
#include "ModuleBindings/Types/TTcStringShortPairType.g.h"
#include "ModuleBindings/Types/TTcStringStringPairType.g.h"
#include "ModuleBindings/Types/TTcStringTimePairType.g.h"
#include "ModuleBindings/Types/TTcStringUnsignedBytePairType.g.h"
#include "ModuleBindings/Types/TTcStringUnsignedIntegerPairType.g.h"
#include "ModuleBindings/Types/TTcStringUnsignedLongPairType.g.h"
#include "ModuleBindings/Types/TTcStringUnsignedShortPairType.g.h"
#include "ModuleBindings/Types/TTcStringUuidPairType.g.h"

/**
 * Constructs the widget tree including header with label, entry count,
 * add/delete buttons, and an expandable list view for map entries.
 */
void SMapSubWidget::Construct(const FArguments& InArgs)
{
	// Cache construction arguments
	_bReadOnly = InArgs._bReadOnly;
	_Label = InArgs._Label;

	// Build the widget hierarchy
	ChildSlot
	[
		SAssignNew(_ExpandableArea, SExpandableArea)
			.InitiallyCollapsed(true)
			.HeaderContent()
			[
				SNew(SHorizontalBox)
					// Label slot
					+ SHorizontalBox::Slot()
					.FillWidth(1.f)
					[
						SNew(SBox)
							.HAlign(HAlign_Left)
							.VAlign(VAlign_Center)
							.Padding(CustomSlateStyles::_Padding4)
							[
								SNew(STextBlock)
									.Text(_Label)
									.Font(CustomSlateStyles::_LabelFont8())
							]
					]
					// Controls slot (count + add + delete)
					+ SHorizontalBox::Slot()
					.FillWidth(1.f)
					[
						SNew(SHorizontalBox)
							// Entry count
							+ SHorizontalBox::Slot()
							.AutoWidth()
							.HAlign(HAlign_Left)
							.VAlign(VAlign_Center)
							[
								SNew(SBox)
									.HAlign(HAlign_Center)
									.VAlign(VAlign_Center)
									.Padding(-15.f, 0.f, 0.f, 0.f)
									[
										SAssignNew(_EntriesCountTextBlock, STextBlock)
											.Text(FText::FromString(FString::Printf(TEXT("%d Map Element%s"), _MapEntryWidgets.Num(), _MapEntryWidgets.Num() == 1 ? TEXT("") : TEXT("s"))))
											.Font(CustomSlateStyles::_LabelFont8())
									]
							]
							// Spacer
							+ SHorizontalBox::Slot()
							.FillWidth(1.f)
							.HAlign(HAlign_Fill)
							[
								SNew(SBox)
							]
							// Add button
							+ SHorizontalBox::Slot()
							.AutoWidth()
							.HAlign(HAlign_Right)
							.VAlign(VAlign_Fill)
							[
								SNew(SButton)
									.ButtonStyle(&FAppStyle::Get().GetWidgetStyle<FButtonStyle>("SimpleButton"))
									.ToolTipText(FText::FromString(TEXT("Add Entry")))
									.IsEnabled(!_bReadOnly)
									.OnClicked_Lambda([this]() -> FReply
										{
											// Expand area when adding first entry
											if (_ExpandableArea.IsValid())
											{
												_ExpandableArea->SetExpanded(true);
											}
											AddMapEntry();
											return FReply::Handled();
										})
									[
										SNew(SBox)
											.HAlign(HAlign_Center)
											.VAlign(VAlign_Center)
											[
												SNew(SImage)
													.Image(TurboTwinIcons::Action::Create())
													.DesiredSizeOverride(FVector2D(12.f, 12.f))
											]
									]
							]
							// Delete all button
							+ SHorizontalBox::Slot()
							.AutoWidth()
							.HAlign(HAlign_Fill)
							.VAlign(VAlign_Fill)
							[
								SNew(SButton)
									.ButtonStyle(&FAppStyle::Get().GetWidgetStyle<FButtonStyle>("SimpleButton"))
									.ToolTipText(FText::FromString(TEXT("Delete All Elements")))
									.IsEnabled(!_bReadOnly)
									.OnClicked_Lambda([this]() -> FReply
										{
											// Collapse area after clearing
											if (_ExpandableArea.IsValid())
											{
												_ExpandableArea->SetExpanded(false);
											}
											ClearMapEntries();
											return FReply::Handled();
										})
									[
										SNew(SBox)
											.HAlign(HAlign_Center)
											.VAlign(VAlign_Center)
											[
												SNew(SImage)
													.Image(TurboTwinIcons::Action::Delete())
													.ColorAndOpacity(CustomSlateStyles::_Red)
													.DesiredSizeOverride(FVector2D(12.f, 12.f))
											]
									]
							]
					]
			]
			.BodyContent()
			[
				// Scrollable list of map entries
				SNew(SScrollBox)
					+ SScrollBox::Slot()
					[
						SAssignNew(_ListView, SListView<TSharedPtr<SWidget>>)
							.ListItemsSource(&_MapEntryWidgets)
							.SelectionMode(ESelectionMode::None)
							.OnGenerateRow(this, &SMapSubWidget::GenerateMapEntryRow)
					]
			]
	];
}

/**
 * Generates a table row for a single map entry.
 * Each row contains the entry widget (key + value) and a delete button.
 */
TSharedRef<ITableRow> SMapSubWidget::GenerateMapEntryRow(TSharedPtr<SWidget> ItemWidget, const TSharedRef<STableViewBase>& OwnerTable)
{
	return SNew(STableRow<TSharedPtr<SWidget>>, OwnerTable)
	[
		SNew(SBorder)
			.Padding(FMargin(3.f, 2.f, 3.f, 2.f))
			.BorderImage(FAppStyle::Get().GetBrush("NoBorder"))
			[
				SNew(SHorizontalBox)
					// Entry widget (key + value)
					+ SHorizontalBox::Slot()
					.FillWidth(1.f)
					.VAlign(VAlign_Center)
					[
						ItemWidget.ToSharedRef()
					]
					// Delete button for this entry
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.Padding(5.f, 0.f, 0.f, 0.f)
					[
						SNew(SButton)
							.IsEnabled(!_bReadOnly)
							.ToolTipText(FText::FromString(TEXT("Delete Element")))
							.ButtonStyle(&FAppStyle::Get().GetWidgetStyle<FButtonStyle>("SimpleButton"))
							.OnClicked_Lambda([this, ItemWidget]() -> FReply
								{
									// Look the row up at click time: the list keeps this row
									// when an earlier entry is removed, so its build-time index goes stale.
									RemoveMapEntry(_MapEntryWidgets.Find(ItemWidget));
									return FReply::Handled();
								})
							[
								SNew(SBox)
									.HAlign(HAlign_Center)
									.VAlign(VAlign_Center)
									[
										SNew(SImage)
											.Image(TurboTwinIcons::Action::Delete())
											.ColorAndOpacity(CustomSlateStyles::_Red)
											.DesiredSizeOverride(FVector2D(12.f, 12.f))
									]
							]
					]
			]
	];
}

/**
 * Creates a key text box widget.
 */
TSharedPtr<SEditableTextBox> SMapSubWidget::CreateKeyWidget(const FString& Key)
{
	return SNew(SEditableTextBox)
		.Text(FText::FromString(Key))
		.IsReadOnly(_bReadOnly)
		.Font(CustomSlateStyles::_LabelFont8());
}

/**
 * Adds a new default entry to the map.
 * Creates a widget for the entry type, appends it, and refreshes the UI.
 */
void SMapSubWidget::AddMapEntry()
{
	// Create widget for new entry (index == current count)
	TSharedPtr<SWidget> Widget = CreateWidgetForMapType(_Data.Tag, _MapEntryWidgets.Num());
	if (Widget.IsValid())
	{
		_MapEntryWidgets.Add(Widget);

		// Refresh list view
		if (_ListView.IsValid())
		{
			_ListView->RequestListRefresh();
		}

		// Update header count and sync backing data
		UpdateEntriesCountText();
		UpdateMapDataFromWidgets();
	}
}

/**
 * Removes the entry at the given index.
 * Refreshes the list view and syncs backing data.
 */
void SMapSubWidget::RemoveMapEntry(int32 Index)
{
	if (_MapEntryWidgets.IsValidIndex(Index))
	{
		_MapEntryWidgets.RemoveAt(Index);

		if (_ListView.IsValid())
		{
			_ListView->RequestListRefresh();
		}

		UpdateEntriesCountText();
		UpdateMapDataFromWidgets();
	}
}

/**
 * Clears all entries from the map.
 * Collapses the list view and syncs backing data.
 */
void SMapSubWidget::ClearMapEntries()
{
	_MapEntryWidgets.Empty();

	if (_ListView.IsValid())
	{
		_ListView->RequestListRefresh();
	}

	UpdateEntriesCountText();
	UpdateMapDataFromWidgets();
}

/**
 * Factory method: creates the appropriate entry widget (key + value) for a given map type.
 * Initializes the widget with the key-value pair at ItemIndex if available.
 */
TSharedPtr<SWidget> SMapSubWidget::CreateWidgetForMapType(ETTcMapValueTag MapType, int32 ItemIndex)
{
	FString KeyValue = TEXT("");
	TSharedPtr<SWidget> ValueWidget;

	switch (MapType)
	{
		case ETTcMapValueTag::Boolean:
		{
			FTTcPrimitivePropertyBoolType BoolValue;
			if (_Data.IsBoolean() && _Data.GetAsBoolean().IsValidIndex(ItemIndex))
			{
				KeyValue = _Data.GetAsBoolean()[ItemIndex].Key;
				BoolValue.Value = _Data.GetAsBoolean()[ItemIndex].Value;
			}
			ValueWidget = SNew(SBooleanSubWidget)
				.Data(BoolValue)
				.ReadOnly(_bReadOnly);
			break;
		}
		case ETTcMapValueTag::Byte:
		{
			FTTcPrimitivePropertyByteType ByteValue;
			if (_Data.IsByte() && _Data.GetAsByte().IsValidIndex(ItemIndex))
			{
				KeyValue = _Data.GetAsByte()[ItemIndex].Key;
				ByteValue.Value = _Data.GetAsByte()[ItemIndex].Value;
			}
			ValueWidget = SNew(SByteSubWidget)
				.Data(ByteValue)
				.ReadOnly(_bReadOnly);
			break;
		}
		case ETTcMapValueTag::UnsignedByte:
		{
			FTTcPrimitivePropertyUnsignedByteType UByteValue;
			if (_Data.IsUnsignedByte() && _Data.GetAsUnsignedByte().IsValidIndex(ItemIndex))
			{
				KeyValue = _Data.GetAsUnsignedByte()[ItemIndex].Key;
				UByteValue.Value = _Data.GetAsUnsignedByte()[ItemIndex].Value;
			}
			ValueWidget = SNew(SUnsignedByteSubWidget)
				.Data(UByteValue)
				.ReadOnly(_bReadOnly);
			break;
		}
		case ETTcMapValueTag::Short:
		{
			FTTcPrimitivePropertyShortType ShortValue;
			if (_Data.IsShort() && _Data.GetAsShort().IsValidIndex(ItemIndex))
			{
				KeyValue = _Data.GetAsShort()[ItemIndex].Key;
				ShortValue.Value = _Data.GetAsShort()[ItemIndex].Value;
			}
			ValueWidget = SNew(SShortSubWidget)
				.Data(ShortValue)
				.ReadOnly(_bReadOnly);
			break;
		}
		case ETTcMapValueTag::UnsignedShort:
		{
			FTTcPrimitivePropertyUnsignedShortType UShortValue;
			if (_Data.IsUnsignedShort() && _Data.GetAsUnsignedShort().IsValidIndex(ItemIndex))
			{
				KeyValue = _Data.GetAsUnsignedShort()[ItemIndex].Key;
				UShortValue.Value = _Data.GetAsUnsignedShort()[ItemIndex].Value;
			}
			ValueWidget = SNew(SUnsignedShortSubWidget)
				.Data(UShortValue)
				.ReadOnly(_bReadOnly);
			break;
		}
		case ETTcMapValueTag::Integer:
		{
			FTTcPrimitivePropertyIntegerType IntValue;
			if (_Data.IsInteger() && _Data.GetAsInteger().IsValidIndex(ItemIndex))
			{
				KeyValue = _Data.GetAsInteger()[ItemIndex].Key;
				IntValue.Value = _Data.GetAsInteger()[ItemIndex].Value;
			}
			ValueWidget = SNew(SIntegerSubWidget)
				.Data(IntValue)
				.ReadOnly(_bReadOnly);
			break;
		}
		case ETTcMapValueTag::UnsignedInteger:
		{
			FTTcPrimitivePropertyUnsignedIntegerType UIntValue;
			if (_Data.IsUnsignedInteger() && _Data.GetAsUnsignedInteger().IsValidIndex(ItemIndex))
			{
				KeyValue = _Data.GetAsUnsignedInteger()[ItemIndex].Key;
				UIntValue.Value = _Data.GetAsUnsignedInteger()[ItemIndex].Value;
			}
			ValueWidget = SNew(SUnsignedIntegerSubWidget)
				.Data(UIntValue)
				.ReadOnly(_bReadOnly);
			break;
		}
		case ETTcMapValueTag::Long:
		{
			FTTcPrimitivePropertyLongType LongValue;
			if (_Data.IsLong() && _Data.GetAsLong().IsValidIndex(ItemIndex))
			{
				KeyValue = _Data.GetAsLong()[ItemIndex].Key;
				LongValue.Value = _Data.GetAsLong()[ItemIndex].Value;
			}
			ValueWidget = SNew(SLongSubWidget)
				.Data(LongValue)
				.ReadOnly(_bReadOnly);
			break;
		}
		case ETTcMapValueTag::UnsignedLong:
		{
			FTTcPrimitivePropertyUnsignedLongType ULongValue;
			if (_Data.IsUnsignedLong() && _Data.GetAsUnsignedLong().IsValidIndex(ItemIndex))
			{
				KeyValue = _Data.GetAsUnsignedLong()[ItemIndex].Key;
				ULongValue.Value = _Data.GetAsUnsignedLong()[ItemIndex].Value;
			}
			ValueWidget = SNew(SUnsignedLongSubWidget)
				.Data(ULongValue)
				.ReadOnly(_bReadOnly);
			break;
		}
		case ETTcMapValueTag::Float:
		{
			FTTcPrimitivePropertyFloatType FloatValue;
			if (_Data.IsFloat() && _Data.GetAsFloat().IsValidIndex(ItemIndex))
			{
				KeyValue = _Data.GetAsFloat()[ItemIndex].Key;
				FloatValue.Value = _Data.GetAsFloat()[ItemIndex].Value;
			}
			ValueWidget = SNew(SFloatSubWidget)
				.Data(FloatValue)
				.ReadOnly(_bReadOnly);
			break;
		}
		case ETTcMapValueTag::Double:
		{
			FTTcPrimitivePropertyDoubleType DoubleValue;
			if (_Data.IsDouble() && _Data.GetAsDouble().IsValidIndex(ItemIndex))
			{
				KeyValue = _Data.GetAsDouble()[ItemIndex].Key;
				DoubleValue.Value = _Data.GetAsDouble()[ItemIndex].Value;
			}
			ValueWidget = SNew(SDoubleSubWidget)
				.Data(DoubleValue)
				.ReadOnly(_bReadOnly);
			break;
		}
		case ETTcMapValueTag::String:
		{
			FTTcPrimitivePropertyStringType StringValue;
			if (_Data.IsString() && _Data.GetAsString().IsValidIndex(ItemIndex))
			{
				KeyValue = _Data.GetAsString()[ItemIndex].Key;
				StringValue.Value = _Data.GetAsString()[ItemIndex].Value;
			}
			ValueWidget = SNew(SStringSubWidget)
				.Data(StringValue)
				.ReadOnly(_bReadOnly);
			break;
		}
		case ETTcMapValueTag::DateTime:
		{
			FTTcPrimitivePropertyDateTimeType DateTimeValue;
			if (_Data.IsDateTime() && _Data.GetAsDateTime().IsValidIndex(ItemIndex))
			{
				KeyValue = _Data.GetAsDateTime()[ItemIndex].Key;
				DateTimeValue.Value = _Data.GetAsDateTime()[ItemIndex].Value;
			}
			ValueWidget = SNew(SDateTimeSubWidget)
				.Data(DateTimeValue)
				.ReadOnly(_bReadOnly);
			break;
		}
		case ETTcMapValueTag::Date:
		{
			FTTcPrimitivePropertyDateType DateValue;
			if (_Data.IsDate() && _Data.GetAsDate().IsValidIndex(ItemIndex))
			{
				KeyValue = _Data.GetAsDate()[ItemIndex].Key;
				DateValue.Value = _Data.GetAsDate()[ItemIndex].Value;
			}
			ValueWidget = SNew(SDateSubWidget)
				.Data(DateValue)
				.ReadOnly(_bReadOnly);
			break;
		}
		case ETTcMapValueTag::Time:
		{
			FTTcPrimitivePropertyTimeType TimeValue;
			if (_Data.IsTime() && _Data.GetAsTime().IsValidIndex(ItemIndex))
			{
				KeyValue = _Data.GetAsTime()[ItemIndex].Key;
				TimeValue.Value = _Data.GetAsTime()[ItemIndex].Value;
			}
			ValueWidget = SNew(STimeSubWidget)
				.Data(TimeValue)
				.ReadOnly(_bReadOnly);
			break;
		}
		case ETTcMapValueTag::Duration:
		{
			FTTcPrimitivePropertyDurationType DurationValue;
			if (_Data.IsDuration() && _Data.GetAsDuration().IsValidIndex(ItemIndex))
			{
				KeyValue = _Data.GetAsDuration()[ItemIndex].Key;
				DurationValue.Value = _Data.GetAsDuration()[ItemIndex].Value;
			}
			ValueWidget = SNew(SDurationSubWidget)
				.Data(DurationValue)
				.ReadOnly(_bReadOnly);
			break;
		}
		case ETTcMapValueTag::Decimal:
		{
			FTTcPrimitivePropertyDecimalType DecimalValue;
			if (_Data.IsDecimal() && _Data.GetAsDecimal().IsValidIndex(ItemIndex))
			{
				KeyValue = _Data.GetAsDecimal()[ItemIndex].Key;
				DecimalValue.Value = _Data.GetAsDecimal()[ItemIndex].Value;
			}
			ValueWidget = SNew(SDecimalSubWidget)
				.Data(DecimalValue)
				.ReadOnly(_bReadOnly);
			break;
		}
		case ETTcMapValueTag::Uuid:
		{
			FTTcPrimitivePropertyUuidType UuidValue;
			if (_Data.IsUuid() && _Data.GetAsUuid().IsValidIndex(ItemIndex))
			{
				KeyValue = _Data.GetAsUuid()[ItemIndex].Key;
				UuidValue.Value = _Data.GetAsUuid()[ItemIndex].Value;
			}
			ValueWidget = SNew(SUuidSubWidget)
				.Data(UuidValue)
				.ReadOnly(_bReadOnly);
			break;
		}
		case ETTcMapValueTag::Bytes:
		{
			TSharedPtr<SBytesSubWidget> BytesWidget = SNew(SBytesSubWidget)
				.ReadOnly(_bReadOnly);
			if (_Data.IsBytes() && _Data.GetAsBytes().IsValidIndex(ItemIndex))
			{
				KeyValue = _Data.GetAsBytes()[ItemIndex].Key;
				FTTcPrimitivePropertyBytesType BytesValue;
				BytesValue.Value = _Data.GetAsBytes()[ItemIndex].Value;
				BytesWidget->SetData(BytesValue);
			}
			ValueWidget = StaticCastSharedPtr<SWidget>(BytesWidget);
			break;
		}
		default:
			return nullptr;
	}

	if (!ValueWidget.IsValid())
	{
		return nullptr;
	}

	// Cast to abstract property widget to access commit handling
	SAbstractPropertyWidget* AbstractWidgetPtr = static_cast<SAbstractPropertyWidget*>(ValueWidget.Get());
	// Weak handle for the deferred (next-tick) focus below: a raw pointer can't
	// detect a freed Slate widget, so if the row is torn down between the key
	// commit and the AsyncTask, deref would be use-after-free.
	TWeakPtr<SAbstractPropertyWidget> AbstractWidgetWeak =
		StaticCastSharedPtr<SAbstractPropertyWidget>(ValueWidget);
	if (AbstractWidgetPtr)
	{
		AbstractWidgetPtr->SetNameVisibility(false);

		// Set up Enter handler on value widget - submits the entry
		if (!_bReadOnly)
		{
			AbstractWidgetPtr->SetOnValueCommitted(FOnPropertyValueCommitted::CreateLambda(
				[this](const FString& /*PropertyName*/, ETTcPrimitiveSchemaTypeType /*Type*/, const FString& /*Value*/)
				{
					// Broadcast the complete map entry update
					BroadcastMapEntryCommitted();
				}));
		}
	}

	// Create combined key-value widget with handlers set during construction
	// Note: Primitive value widgets have their own internal name slot which will be empty.
	// We give the key 30% and value 70% to account for the empty name space in the value widget.
	return SNew(SHorizontalBox)
		// Key text box
		+ SHorizontalBox::Slot()
		.FillWidth(1.f)
		.VAlign(VAlign_Center)
		.HAlign(HAlign_Fill)
		.Padding(0.f, 0.f, 5.f, 0.f)
		[
			SNew(SEditableTextBox)
				.Text(FText::FromString(KeyValue))
				.IsReadOnly(_bReadOnly)
				.Font(CustomSlateStyles::_LabelFont8())
				.OnTextCommitted_Lambda([AbstractWidgetWeak](const FText& Text, ETextCommit::Type CommitType)
				{
					UE_LOG(LogTemp, Log, TEXT("SMapSubWidget: Key field committed, CommitType=%d"), static_cast<int32>(CommitType));
					if (CommitType == ETextCommit::OnEnter && AbstractWidgetWeak.IsValid())
					{
						UE_LOG(LogTemp, Log, TEXT("SMapSubWidget: Moving focus to value widget (deferred)"));
						// Defer focus change to next tick - immediate focus during OnTextCommitted doesn't work.
						// Pin the weak handle inside the task; the row may be gone by next tick.
						AsyncTask(ENamedThreads::GameThread, [AbstractWidgetWeak]()
						{
							if (TSharedPtr<SAbstractPropertyWidget> Pinned = AbstractWidgetWeak.Pin())
							{
								Pinned->FocusEditableWidget();
							}
						});
					}
				})
		]
		// Value widget
		+ SHorizontalBox::Slot()
		.FillWidth(1.f)
		.VAlign(VAlign_Center)
		.HAlign(HAlign_Fill)
		.Padding(0.f, 0.f, 0.f, 0.f)
		[
			ValueWidget.ToSharedRef()
		];
}

/**
 * Updates the entries count text block to show the current entry count.
 * Uses singular/plural grammar.
 */
void SMapSubWidget::UpdateEntriesCountText()
{
	if (_EntriesCountTextBlock.IsValid())
	{
		_EntriesCountTextBlock->SetText(FText::FromString(FString::Printf(
			TEXT("%d Map Element%s"),
			_MapEntryWidgets.Num(),
			_MapEntryWidgets.Num() == 1 ? TEXT("") : TEXT("s")
		)));
	}
}

/**
 * Builds child widgets from the current _Data contents.
 * Clears existing widgets first.
 */
void SMapSubWidget::PopulateUIFromMapData()
{
	_MapEntryWidgets.Reset();

	// Early out if data not yet initialized
	if (!_bDataInitialized)
	{
		return;
	}

	// Determine entry count based on tag
	int32 ItemCount = 0;
	switch (_Data.Tag)
	{
		case ETTcMapValueTag::Boolean:        ItemCount = _Data.GetAsBoolean().Num(); break;
		case ETTcMapValueTag::Byte:           ItemCount = _Data.GetAsByte().Num(); break;
		case ETTcMapValueTag::UnsignedByte:   ItemCount = _Data.GetAsUnsignedByte().Num(); break;
		case ETTcMapValueTag::Short:          ItemCount = _Data.GetAsShort().Num(); break;
		case ETTcMapValueTag::UnsignedShort:  ItemCount = _Data.GetAsUnsignedShort().Num(); break;
		case ETTcMapValueTag::Integer:        ItemCount = _Data.GetAsInteger().Num(); break;
		case ETTcMapValueTag::UnsignedInteger:ItemCount = _Data.GetAsUnsignedInteger().Num(); break;
		case ETTcMapValueTag::Long:           ItemCount = _Data.GetAsLong().Num(); break;
		case ETTcMapValueTag::UnsignedLong:   ItemCount = _Data.GetAsUnsignedLong().Num(); break;
		case ETTcMapValueTag::Float:          ItemCount = _Data.GetAsFloat().Num(); break;
		case ETTcMapValueTag::Double:         ItemCount = _Data.GetAsDouble().Num(); break;
		case ETTcMapValueTag::String:         ItemCount = _Data.GetAsString().Num(); break;
		case ETTcMapValueTag::DateTime:       ItemCount = _Data.GetAsDateTime().Num(); break;
		case ETTcMapValueTag::Date:           ItemCount = _Data.GetAsDate().Num(); break;
		case ETTcMapValueTag::Time:           ItemCount = _Data.GetAsTime().Num(); break;
		case ETTcMapValueTag::Duration:       ItemCount = _Data.GetAsDuration().Num(); break;
		case ETTcMapValueTag::Decimal:        ItemCount = _Data.GetAsDecimal().Num(); break;
		case ETTcMapValueTag::Uuid:           ItemCount = _Data.GetAsUuid().Num(); break;
		case ETTcMapValueTag::Bytes:          ItemCount = _Data.GetAsBytes().Num(); break;
		default: return;
	}

	// Create a widget for each entry
	for (int32 i = 0; i < ItemCount; ++i)
	{
		TSharedPtr<SWidget> EntryWidget = CreateWidgetForMapType(_Data.Tag, i);
		if (EntryWidget.IsValid())
		{
			_MapEntryWidgets.Add(EntryWidget);
		}
	}
}

/**
 * Helper to extract key from a horizontal box entry widget.
 */
static FString ExtractKeyFromEntryWidget(const TSharedPtr<SWidget>& EntryWidget)
{
	// The entry widget is an SHorizontalBox with the key (SEditableTextBox) in the first slot
	TSharedPtr<SHorizontalBox> HBox = StaticCastSharedPtr<SHorizontalBox>(EntryWidget);
	if (!HBox.IsValid())
	{
		return TEXT("");
	}

	// Get first child (SEditableTextBox for key)
	FChildren* Children = HBox->GetChildren();
	if (Children && Children->Num() > 0)
	{
		TSharedRef<SWidget> FirstSlotContent = Children->GetChildAt(0);
		TSharedPtr<SEditableTextBox> KeyTextBox = StaticCastSharedRef<SEditableTextBox>(FirstSlotContent);
		if (KeyTextBox.IsValid())
		{
			return KeyTextBox->GetText().ToString();
		}
	}
	return TEXT("");
}

/**
 * Helper to extract value widget from a horizontal box entry widget.
 */
static TSharedPtr<SWidget> ExtractValueWidgetFromEntryWidget(const TSharedPtr<SWidget>& EntryWidget)
{
	// The entry widget is an SHorizontalBox with the value widget in the second slot
	TSharedPtr<SHorizontalBox> HBox = StaticCastSharedPtr<SHorizontalBox>(EntryWidget);
	if (!HBox.IsValid())
	{
		return nullptr;
	}

	FChildren* Children = HBox->GetChildren();
	if (Children && Children->Num() > 1)
	{
		return Children->GetChildAt(1);
	}
	return nullptr;
}

/**
 * Collects current values from child widgets back into _Data.
 * Overwrites _Data with freshly built map data.
 */
void SMapSubWidget::UpdateMapDataFromWidgets()
{
	if (!_bDataInitialized)
	{
		return;
	}

	const ETTcMapValueTag MapType = _Data.Tag;

	switch (MapType)
	{
	case ETTcMapValueTag::Boolean:
	{
		TArray<FTTcStringBooleanPairType> Pairs;
		for (const TSharedPtr<SWidget>& EntryWidget : _MapEntryWidgets)
		{
			FString Key = ExtractKeyFromEntryWidget(EntryWidget);
			TSharedPtr<SWidget> ValueWidget = ExtractValueWidgetFromEntryWidget(EntryWidget);
			TSharedPtr<SBooleanSubWidget> TypedWidget = StaticCastSharedPtr<SBooleanSubWidget>(ValueWidget);
			if (TypedWidget.IsValid())
			{
				FTTcStringBooleanPairType Pair;
				Pair.Key = Key;
				Pair.Value = TypedWidget->Data().Value;
				Pairs.Add(Pair);
			}
		}
		_Data = FTTcMapValueType::Boolean(Pairs);
		break;
	}
	case ETTcMapValueTag::Byte:
	{
		TArray<FTTcStringBytePairType> Pairs;
		for (const TSharedPtr<SWidget>& EntryWidget : _MapEntryWidgets)
		{
			FString Key = ExtractKeyFromEntryWidget(EntryWidget);
			TSharedPtr<SWidget> ValueWidget = ExtractValueWidgetFromEntryWidget(EntryWidget);
			TSharedPtr<SByteSubWidget> TypedWidget = StaticCastSharedPtr<SByteSubWidget>(ValueWidget);
			if (TypedWidget.IsValid())
			{
				FTTcStringBytePairType Pair;
				Pair.Key = Key;
				Pair.Value = TypedWidget->Data().Value;
				Pairs.Add(Pair);
			}
		}
		_Data = FTTcMapValueType::Byte(Pairs);
		break;
	}
	case ETTcMapValueTag::UnsignedByte:
	{
		TArray<FTTcStringUnsignedBytePairType> Pairs;
		for (const TSharedPtr<SWidget>& EntryWidget : _MapEntryWidgets)
		{
			FString Key = ExtractKeyFromEntryWidget(EntryWidget);
			TSharedPtr<SWidget> ValueWidget = ExtractValueWidgetFromEntryWidget(EntryWidget);
			TSharedPtr<SUnsignedByteSubWidget> TypedWidget = StaticCastSharedPtr<SUnsignedByteSubWidget>(ValueWidget);
			if (TypedWidget.IsValid())
			{
				FTTcStringUnsignedBytePairType Pair;
				Pair.Key = Key;
				Pair.Value = TypedWidget->Data().Value;
				Pairs.Add(Pair);
			}
		}
		_Data = FTTcMapValueType::UnsignedByte(Pairs);
		break;
	}
	case ETTcMapValueTag::Short:
	{
		TArray<FTTcStringShortPairType> Pairs;
		for (const TSharedPtr<SWidget>& EntryWidget : _MapEntryWidgets)
		{
			FString Key = ExtractKeyFromEntryWidget(EntryWidget);
			TSharedPtr<SWidget> ValueWidget = ExtractValueWidgetFromEntryWidget(EntryWidget);
			TSharedPtr<SShortSubWidget> TypedWidget = StaticCastSharedPtr<SShortSubWidget>(ValueWidget);
			if (TypedWidget.IsValid())
			{
				FTTcStringShortPairType Pair;
				Pair.Key = Key;
				Pair.Value = TypedWidget->Data().Value;
				Pairs.Add(Pair);
			}
		}
		_Data = FTTcMapValueType::Short(Pairs);
		break;
	}
	case ETTcMapValueTag::UnsignedShort:
	{
		TArray<FTTcStringUnsignedShortPairType> Pairs;
		for (const TSharedPtr<SWidget>& EntryWidget : _MapEntryWidgets)
		{
			FString Key = ExtractKeyFromEntryWidget(EntryWidget);
			TSharedPtr<SWidget> ValueWidget = ExtractValueWidgetFromEntryWidget(EntryWidget);
			TSharedPtr<SUnsignedShortSubWidget> TypedWidget = StaticCastSharedPtr<SUnsignedShortSubWidget>(ValueWidget);
			if (TypedWidget.IsValid())
			{
				FTTcStringUnsignedShortPairType Pair;
				Pair.Key = Key;
				Pair.Value = TypedWidget->Data().Value;
				Pairs.Add(Pair);
			}
		}
		_Data = FTTcMapValueType::UnsignedShort(Pairs);
		break;
	}
	case ETTcMapValueTag::Integer:
	{
		TArray<FTTcStringIntegerPairType> Pairs;
		for (const TSharedPtr<SWidget>& EntryWidget : _MapEntryWidgets)
		{
			FString Key = ExtractKeyFromEntryWidget(EntryWidget);
			TSharedPtr<SWidget> ValueWidget = ExtractValueWidgetFromEntryWidget(EntryWidget);
			TSharedPtr<SIntegerSubWidget> TypedWidget = StaticCastSharedPtr<SIntegerSubWidget>(ValueWidget);
			if (TypedWidget.IsValid())
			{
				FTTcStringIntegerPairType Pair;
				Pair.Key = Key;
				Pair.Value = TypedWidget->Data().Value;
				Pairs.Add(Pair);
			}
		}
		_Data = FTTcMapValueType::Integer(Pairs);
		break;
	}
	case ETTcMapValueTag::UnsignedInteger:
	{
		TArray<FTTcStringUnsignedIntegerPairType> Pairs;
		for (const TSharedPtr<SWidget>& EntryWidget : _MapEntryWidgets)
		{
			FString Key = ExtractKeyFromEntryWidget(EntryWidget);
			TSharedPtr<SWidget> ValueWidget = ExtractValueWidgetFromEntryWidget(EntryWidget);
			TSharedPtr<SUnsignedIntegerSubWidget> TypedWidget = StaticCastSharedPtr<SUnsignedIntegerSubWidget>(ValueWidget);
			if (TypedWidget.IsValid())
			{
				FTTcStringUnsignedIntegerPairType Pair;
				Pair.Key = Key;
				Pair.Value = TypedWidget->Data().Value;
				Pairs.Add(Pair);
			}
		}
		_Data = FTTcMapValueType::UnsignedInteger(Pairs);
		break;
	}
	case ETTcMapValueTag::Long:
	{
		TArray<FTTcStringLongPairType> Pairs;
		for (const TSharedPtr<SWidget>& EntryWidget : _MapEntryWidgets)
		{
			FString Key = ExtractKeyFromEntryWidget(EntryWidget);
			TSharedPtr<SWidget> ValueWidget = ExtractValueWidgetFromEntryWidget(EntryWidget);
			TSharedPtr<SLongSubWidget> TypedWidget = StaticCastSharedPtr<SLongSubWidget>(ValueWidget);
			if (TypedWidget.IsValid())
			{
				FTTcStringLongPairType Pair;
				Pair.Key = Key;
				Pair.Value = TypedWidget->Data().Value;
				Pairs.Add(Pair);
			}
		}
		_Data = FTTcMapValueType::Long(Pairs);
		break;
	}
	case ETTcMapValueTag::UnsignedLong:
	{
		TArray<FTTcStringUnsignedLongPairType> Pairs;
		for (const TSharedPtr<SWidget>& EntryWidget : _MapEntryWidgets)
		{
			FString Key = ExtractKeyFromEntryWidget(EntryWidget);
			TSharedPtr<SWidget> ValueWidget = ExtractValueWidgetFromEntryWidget(EntryWidget);
			TSharedPtr<SUnsignedLongSubWidget> TypedWidget = StaticCastSharedPtr<SUnsignedLongSubWidget>(ValueWidget);
			if (TypedWidget.IsValid())
			{
				FTTcStringUnsignedLongPairType Pair;
				Pair.Key = Key;
				Pair.Value = TypedWidget->Data().Value;
				Pairs.Add(Pair);
			}
		}
		_Data = FTTcMapValueType::UnsignedLong(Pairs);
		break;
	}
	case ETTcMapValueTag::Float:
	{
		TArray<FTTcStringFloatPairType> Pairs;
		for (const TSharedPtr<SWidget>& EntryWidget : _MapEntryWidgets)
		{
			FString Key = ExtractKeyFromEntryWidget(EntryWidget);
			TSharedPtr<SWidget> ValueWidget = ExtractValueWidgetFromEntryWidget(EntryWidget);
			TSharedPtr<SFloatSubWidget> TypedWidget = StaticCastSharedPtr<SFloatSubWidget>(ValueWidget);
			if (TypedWidget.IsValid())
			{
				FTTcStringFloatPairType Pair;
				Pair.Key = Key;
				Pair.Value = TypedWidget->Data().Value;
				Pairs.Add(Pair);
			}
		}
		_Data = FTTcMapValueType::Float(Pairs);
		break;
	}
	case ETTcMapValueTag::Double:
	{
		TArray<FTTcStringDoublePairType> Pairs;
		for (const TSharedPtr<SWidget>& EntryWidget : _MapEntryWidgets)
		{
			FString Key = ExtractKeyFromEntryWidget(EntryWidget);
			TSharedPtr<SWidget> ValueWidget = ExtractValueWidgetFromEntryWidget(EntryWidget);
			TSharedPtr<SDoubleSubWidget> TypedWidget = StaticCastSharedPtr<SDoubleSubWidget>(ValueWidget);
			if (TypedWidget.IsValid())
			{
				FTTcStringDoublePairType Pair;
				Pair.Key = Key;
				Pair.Value = TypedWidget->Data().Value;
				Pairs.Add(Pair);
			}
		}
		_Data = FTTcMapValueType::Double(Pairs);
		break;
	}
	case ETTcMapValueTag::String:
	{
		TArray<FTTcStringStringPairType> Pairs;
		for (const TSharedPtr<SWidget>& EntryWidget : _MapEntryWidgets)
		{
			FString Key = ExtractKeyFromEntryWidget(EntryWidget);
			TSharedPtr<SWidget> ValueWidget = ExtractValueWidgetFromEntryWidget(EntryWidget);
			TSharedPtr<SStringSubWidget> TypedWidget = StaticCastSharedPtr<SStringSubWidget>(ValueWidget);
			if (TypedWidget.IsValid())
			{
				FTTcStringStringPairType Pair;
				Pair.Key = Key;
				Pair.Value = TypedWidget->Data().Value;
				Pairs.Add(Pair);
			}
		}
		_Data = FTTcMapValueType::String(Pairs);
		break;
	}
	case ETTcMapValueTag::DateTime:
	{
		TArray<FTTcStringDateTimePairType> Pairs;
		for (const TSharedPtr<SWidget>& EntryWidget : _MapEntryWidgets)
		{
			FString Key = ExtractKeyFromEntryWidget(EntryWidget);
			TSharedPtr<SWidget> ValueWidget = ExtractValueWidgetFromEntryWidget(EntryWidget);
			TSharedPtr<SDateTimeSubWidget> TypedWidget = StaticCastSharedPtr<SDateTimeSubWidget>(ValueWidget);
			if (TypedWidget.IsValid())
			{
				FTTcStringDateTimePairType Pair;
				Pair.Key = Key;
				Pair.Value = TypedWidget->Data().Value;
				Pairs.Add(Pair);
			}
		}
		_Data = FTTcMapValueType::DateTime(Pairs);
		break;
	}
	case ETTcMapValueTag::Date:
	{
		TArray<FTTcStringDatePairType> Pairs;
		for (const TSharedPtr<SWidget>& EntryWidget : _MapEntryWidgets)
		{
			FString Key = ExtractKeyFromEntryWidget(EntryWidget);
			TSharedPtr<SWidget> ValueWidget = ExtractValueWidgetFromEntryWidget(EntryWidget);
			TSharedPtr<SDateSubWidget> TypedWidget = StaticCastSharedPtr<SDateSubWidget>(ValueWidget);
			if (TypedWidget.IsValid())
			{
				FTTcStringDatePairType Pair;
				Pair.Key = Key;
				Pair.Value = TypedWidget->Data().Value;
				Pairs.Add(Pair);
			}
		}
		_Data = FTTcMapValueType::Date(Pairs);
		break;
	}
	case ETTcMapValueTag::Time:
	{
		TArray<FTTcStringTimePairType> Pairs;
		for (const TSharedPtr<SWidget>& EntryWidget : _MapEntryWidgets)
		{
			FString Key = ExtractKeyFromEntryWidget(EntryWidget);
			TSharedPtr<SWidget> ValueWidget = ExtractValueWidgetFromEntryWidget(EntryWidget);
			TSharedPtr<STimeSubWidget> TypedWidget = StaticCastSharedPtr<STimeSubWidget>(ValueWidget);
			if (TypedWidget.IsValid())
			{
				FTTcStringTimePairType Pair;
				Pair.Key = Key;
				Pair.Value = TypedWidget->Data().Value;
				Pairs.Add(Pair);
			}
		}
		_Data = FTTcMapValueType::Time(Pairs);
		break;
	}
	case ETTcMapValueTag::Duration:
	{
		TArray<FTTcStringDurationPairType> Pairs;
		for (const TSharedPtr<SWidget>& EntryWidget : _MapEntryWidgets)
		{
			FString Key = ExtractKeyFromEntryWidget(EntryWidget);
			TSharedPtr<SWidget> ValueWidget = ExtractValueWidgetFromEntryWidget(EntryWidget);
			TSharedPtr<SDurationSubWidget> TypedWidget = StaticCastSharedPtr<SDurationSubWidget>(ValueWidget);
			if (TypedWidget.IsValid())
			{
				FTTcStringDurationPairType Pair;
				Pair.Key = Key;
				Pair.Value = TypedWidget->Data().Value;
				Pairs.Add(Pair);
			}
		}
		_Data = FTTcMapValueType::Duration(Pairs);
		break;
	}
	case ETTcMapValueTag::Decimal:
	{
		TArray<FTTcStringDecimalPairType> Pairs;
		for (const TSharedPtr<SWidget>& EntryWidget : _MapEntryWidgets)
		{
			FString Key = ExtractKeyFromEntryWidget(EntryWidget);
			TSharedPtr<SWidget> ValueWidget = ExtractValueWidgetFromEntryWidget(EntryWidget);
			TSharedPtr<SDecimalSubWidget> TypedWidget = StaticCastSharedPtr<SDecimalSubWidget>(ValueWidget);
			if (TypedWidget.IsValid())
			{
				FTTcStringDecimalPairType Pair;
				Pair.Key = Key;
				Pair.Value = TypedWidget->Data().Value;
				Pairs.Add(Pair);
			}
		}
		_Data = FTTcMapValueType::Decimal(Pairs);
		break;
	}
	case ETTcMapValueTag::Uuid:
	{
		TArray<FTTcStringUuidPairType> Pairs;
		for (const TSharedPtr<SWidget>& EntryWidget : _MapEntryWidgets)
		{
			FString Key = ExtractKeyFromEntryWidget(EntryWidget);
			TSharedPtr<SWidget> ValueWidget = ExtractValueWidgetFromEntryWidget(EntryWidget);
			TSharedPtr<SUuidSubWidget> TypedWidget = StaticCastSharedPtr<SUuidSubWidget>(ValueWidget);
			if (TypedWidget.IsValid())
			{
				FTTcStringUuidPairType Pair;
				Pair.Key = Key;
				Pair.Value = TypedWidget->Data().Value;
				Pairs.Add(Pair);
			}
		}
		_Data = FTTcMapValueType::Uuid(Pairs);
		break;
	}
	case ETTcMapValueTag::Bytes:
	{
		TArray<FTTcStringBytesPairType> Pairs;
		for (const TSharedPtr<SWidget>& EntryWidget : _MapEntryWidgets)
		{
			FString Key = ExtractKeyFromEntryWidget(EntryWidget);
			TSharedPtr<SWidget> ValueWidget = ExtractValueWidgetFromEntryWidget(EntryWidget);
			TSharedPtr<SBytesSubWidget> TypedWidget = StaticCastSharedPtr<SBytesSubWidget>(ValueWidget);
			if (TypedWidget.IsValid())
			{
				FTTcStringBytesPairType Pair;
				Pair.Key = Key;
				Pair.Value = TypedWidget->Data().Value;
				Pairs.Add(Pair);
			}
		}
		_Data = FTTcMapValueType::Bytes(Pairs);
		break;
	}
	default:
		break;
	}
}

/**
 * Sets the backing map data and rebuilds the UI to match.
 * Marks _bDataInitialized true.
 */
void SMapSubWidget::SetData(const FTTcMapValueType& InData)
{
	_Data = InData;
	_bDataInitialized = true;

	// Rebuild child widgets from new data
	PopulateUIFromMapData();
	UpdateEntriesCountText();

	// Refresh list view
	if (_ListView.IsValid())
	{
		_ListView->RequestListRefresh();
	}
}

/**
 * Public helper to pull latest values from child widgets into _Data.
 * Call before GetData to ensure up-to-date values.
 */
void SMapSubWidget::RefreshDataFromWidgets()
{
	UpdateMapDataFromWidgets();
}

/**
 * Broadcasts a map entry commit with current map data.
 * Updates backing data from widgets first to ensure latest values.
 */
void SMapSubWidget::BroadcastMapEntryCommitted()
{
	// Sync backing data from widgets first
	UpdateMapDataFromWidgets();

	// Broadcast if delegate is bound
	if (OnMapEntryCommitted.IsBound())
	{
		OnMapEntryCommitted.Execute(_Label.ToString(), _Data);
	}
}
