// Copyright 2026 Arvikasoft.

/**
 * @file SArraySubWidget.cpp
 * @brief Implementation of SArraySubWidget for displaying/editing primitive arrays.
 */

#include "Slate/DtdlComplexSchemaWidgets/SArraySubWidget.h"
#include "Styles/CustomSlateStyles.h"
#include "Styles/TurboTwinIcons.h"

// Slate core widgets
#include "Widgets/Views/STableViewBase.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SExpandableArea.h"

// Primitive widget includes for each supported element type
#include "Slate/DtdlPrimitiveSchemaWidgets/SByteSubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SUnsignedByteSubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SDoubleSubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SFloatSubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SLongSubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SUnsignedLongSubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SShortSubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SUnsignedShortSubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SUnsignedIntegerSubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SDateTimeSubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SDateSubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/STimeSubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SDecimalSubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SDurationSubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SUuidSubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SBytesSubWidget.h"

// Generated type for bytes wrapper
#include "ModuleBindings/Types/TTcBytesWrapperType.g.h"

/**
 * Constructs the widget tree including header with label, element count,
 * add/delete buttons, and an expandable list view for array elements.
 */
void SArraySubWidget::Construct(const FArguments& InArgs)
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
							// Element count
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
											.Text(FText::FromString(FString::Printf(TEXT("%d Array Element%s"), _ArrayItemWidgets.Num(), _ArrayItemWidgets.Num() < 2 ? TEXT("") : TEXT("s"))))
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
									.ToolTipText(FText::FromString(TEXT("Add Item")))
									.IsEnabled(!_bReadOnly)
									.OnClicked_Lambda([this]() -> FReply
										{
											// Expand area when adding first item
											if (_ExpandableArea.IsValid())
											{
												_ExpandableArea->SetExpanded(true);
											}
											AddArrayItem();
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
									.ToolTipText(FText::FromString(TEXT("Delete All Items")))
									.IsEnabled(!_bReadOnly)
									.OnClicked_Lambda([this]() -> FReply
										{
											// Collapse area after clearing
											if (_ExpandableArea.IsValid())
											{
												_ExpandableArea->SetExpanded(false);
											}
											ClearArrayItems();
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
				// Scrollable list of array elements
				SNew(SScrollBox)
					+ SScrollBox::Slot()
					[
						SAssignNew(_ListView, SListView<TSharedPtr<SWidget>>)
							.ListItemsSource(&_ArrayItemWidgets)
							.SelectionMode(ESelectionMode::None)
							.OnGenerateRow(this, &SArraySubWidget::GenerateArrayItemRow)
					]
			]
	];
}

/**
 * Generates a table row for a single array element.
 * Each row contains the element widget and a delete button.
 */
TSharedRef<ITableRow> SArraySubWidget::GenerateArrayItemRow(TSharedPtr<SWidget> ItemWidget, const TSharedRef<STableViewBase>& OwnerTable)
{
	return SNew(STableRow<TSharedPtr<SWidget>>, OwnerTable)
	[
		SNew(SBorder)
			.Padding(FMargin(3.f, 2.f, 3.f, 2.f))
			.BorderImage(FAppStyle::Get().GetBrush("NoBorder"))
			[
				SNew(SHorizontalBox)
					// Element widget
					+ SHorizontalBox::Slot()
					.FillWidth(1.f)
					.VAlign(VAlign_Center)
					[
						ItemWidget.ToSharedRef()
					]
					// Delete button for this element
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.Padding(5.f, 0.f, 0.f, 0.f)
					[
						SNew(SButton)
							.IsEnabled(!_bReadOnly)
							.ToolTipText(FText::FromString(TEXT("Delete Item")))
							.ButtonStyle(&FAppStyle::Get().GetWidgetStyle<FButtonStyle>("SimpleButton"))
							.OnClicked_Lambda([this, ItemWidget]() -> FReply
								{
									// Look the row up at click time: the list keeps this row
									// when an earlier element is removed, so its build-time index goes stale.
									RemoveArrayItem(_ArrayItemWidgets.Find(ItemWidget));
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
 * Adds a new default element to the array.
 * Creates a widget for the element type, appends it, and refreshes the UI.
 */
void SArraySubWidget::AddArrayItem()
{
	// Create widget for new element (index == current count)
	TSharedPtr<SWidget> Widget = CreateWidgetForArrayType(_Data.Tag, _ArrayItemWidgets.Num());
	if (Widget.IsValid())
	{
		_ArrayItemWidgets.Add(Widget);

		// Refresh list view
		if (_ListView.IsValid())
		{
			_ListView->RequestListRefresh();
		}

		// Update header count and sync backing data
		UpdateEntriesCountText();
		UpdateArrayDataFromWidgets();

		// Broadcast the array modification
		BroadcastArrayEntryCommitted();
	}
}

/**
 * Removes the element at the given index.
 * Refreshes the list view and syncs backing data.
 */
void SArraySubWidget::RemoveArrayItem(int32 Index)
{
	if (_ArrayItemWidgets.IsValidIndex(Index))
	{
		_ArrayItemWidgets.RemoveAt(Index);

		if (_ListView.IsValid())
		{
			_ListView->RequestListRefresh();
		}

		UpdateEntriesCountText();
		UpdateArrayDataFromWidgets();

		// Broadcast the array modification
		BroadcastArrayEntryCommitted();
	}
}

/**
 * Clears all elements from the array.
 * Collapses the list view and syncs backing data.
 */
void SArraySubWidget::ClearArrayItems()
{
	_ArrayItemWidgets.Empty();

	if (_ListView.IsValid())
	{
		_ListView->RequestListRefresh();
	}

	UpdateEntriesCountText();
	UpdateArrayDataFromWidgets();

	// Broadcast the array modification
	BroadcastArrayEntryCommitted();
}

/**
 * Sets up the value commit callback on a child widget.
 * When the child widget commits (Enter pressed), broadcasts the array update.
 */
TSharedPtr<SWidget> SArraySubWidget::SetupChildValueCommitCallback(TSharedPtr<SWidget> Widget)
{
	if (!Widget.IsValid() || _bReadOnly)
	{
		return Widget;
	}

	// Try to cast to SAbstractPropertyWidget to set up the callback
	SAbstractPropertyWidget* AbstractWidget = static_cast<SAbstractPropertyWidget*>(Widget.Get());
	if (AbstractWidget)
	{
		AbstractWidget->SetOnValueCommitted(FOnPropertyValueCommitted::CreateLambda(
			[this](const FString& /*PropertyName*/, ETTcPrimitiveSchemaTypeType /*Type*/, const FString& /*Value*/)
			{
				// Broadcast the complete array update when an element value is committed
				BroadcastArrayEntryCommitted();
			}));
	}

	return Widget;
}

/**
 * Factory method: creates the appropriate primitive widget for a given array element type.
 * Initializes the widget with the value at ItemIndex if available.
 */
TSharedPtr<SWidget> SArraySubWidget::CreateWidgetForArrayType(ETTcArrayValueTag ArrayType, int32 ItemIndex)
{
	switch (ArrayType)
	{
		// Boolean element
		case ETTcArrayValueTag::Boolean:
		{
			FTTcPrimitivePropertyBoolType BoolValue;
			if (_Data.IsBoolean() && _Data.GetAsBoolean().IsValidIndex(ItemIndex))
			{
				BoolValue.Value = _Data.GetAsBoolean()[ItemIndex];
			}
			return SetupChildValueCommitCallback(SNew(SBooleanSubWidget)
				.Data(BoolValue)
				.ReadOnly(_bReadOnly));
		}
		// Signed byte element
		case ETTcArrayValueTag::Byte:
		{
			FTTcPrimitivePropertyByteType ByteValue;
			if (_Data.IsByte() && _Data.GetAsByte().IsValidIndex(ItemIndex))
			{
				ByteValue.Value = _Data.GetAsByte()[ItemIndex];
			}
			return SetupChildValueCommitCallback(SNew(SByteSubWidget)
				.Data(ByteValue)
				.ReadOnly(_bReadOnly));
		}
		// Unsigned byte element
		case ETTcArrayValueTag::UnsignedByte:
		{
			FTTcPrimitivePropertyUnsignedByteType UByteValue;
			if (_Data.IsUnsignedByte() && _Data.GetAsUnsignedByte().IsValidIndex(ItemIndex))
			{
				UByteValue.Value = _Data.GetAsUnsignedByte()[ItemIndex];
			}
			return SetupChildValueCommitCallback(SNew(SUnsignedByteSubWidget)
				.Data(UByteValue)
				.ReadOnly(_bReadOnly));
		}
		// Integer element
		case ETTcArrayValueTag::Integer:
		{
			FTTcPrimitivePropertyIntegerType IntValue;
			if (_Data.IsInteger() && _Data.GetAsInteger().IsValidIndex(ItemIndex))
			{
				IntValue.Value = _Data.GetAsInteger()[ItemIndex];
			}
			return SetupChildValueCommitCallback(SNew(SIntegerSubWidget)
				.Data(IntValue)
				.ReadOnly(_bReadOnly));
		}
		// Long element
		case ETTcArrayValueTag::Long:
		{
			FTTcPrimitivePropertyLongType LongValue;
			if (_Data.IsLong() && _Data.GetAsLong().IsValidIndex(ItemIndex))
			{
				LongValue.Value = _Data.GetAsLong()[ItemIndex];
			}
			return SetupChildValueCommitCallback(SNew(SLongSubWidget)
				.Data(LongValue)
				.ReadOnly(_bReadOnly));
		}
		// Float element
		case ETTcArrayValueTag::Float:
		{
			FTTcPrimitivePropertyFloatType FloatValue;
			if (_Data.IsFloat() && _Data.GetAsFloat().IsValidIndex(ItemIndex))
			{
				FloatValue.Value = _Data.GetAsFloat()[ItemIndex];
			}
			return SetupChildValueCommitCallback(SNew(SFloatSubWidget)
				.Data(FloatValue)
				.ReadOnly(_bReadOnly));
		}
		// Double element
		case ETTcArrayValueTag::Double:
		{
			FTTcPrimitivePropertyDoubleType DoubleValue;
			if (_Data.IsDouble() && _Data.GetAsDouble().IsValidIndex(ItemIndex))
			{
				DoubleValue.Value = _Data.GetAsDouble()[ItemIndex];
			}
			return SetupChildValueCommitCallback(SNew(SDoubleSubWidget)
				.Data(DoubleValue)
				.ReadOnly(_bReadOnly));
		}
		// String element
		case ETTcArrayValueTag::String:
		{
			FTTcPrimitivePropertyStringType StringValue;
			if (_Data.IsString() && _Data.GetAsString().IsValidIndex(ItemIndex))
			{
				StringValue.Value = _Data.GetAsString()[ItemIndex];
			}
			return SetupChildValueCommitCallback(SNew(SStringSubWidget)
				.Data(StringValue)
				.ReadOnly(_bReadOnly));
		}
		// Unsigned short element
		case ETTcArrayValueTag::UnsignedShort:
		{
			FTTcPrimitivePropertyUnsignedShortType UShortValue;
			if (_Data.IsUnsignedShort() && _Data.GetAsUnsignedShort().IsValidIndex(ItemIndex))
			{
				UShortValue.Value = _Data.GetAsUnsignedShort()[ItemIndex];
			}
			return SetupChildValueCommitCallback(SNew(SUnsignedShortSubWidget)
				.Data(UShortValue)
				.ReadOnly(_bReadOnly));
		}
		// Signed short element
		case ETTcArrayValueTag::Short:
		{
			FTTcPrimitivePropertyShortType ShortValue;
			if (_Data.IsShort() && _Data.GetAsShort().IsValidIndex(ItemIndex))
			{
				ShortValue.Value = _Data.GetAsShort()[ItemIndex];
			}
			return SetupChildValueCommitCallback(SNew(SShortSubWidget)
				.Data(ShortValue)
				.ReadOnly(_bReadOnly));
		}
		// Unsigned integer element
		case ETTcArrayValueTag::UnsignedInteger:
		{
			FTTcPrimitivePropertyUnsignedIntegerType UIntValue;
			if (_Data.IsUnsignedInteger() && _Data.GetAsUnsignedInteger().IsValidIndex(ItemIndex))
			{
				UIntValue.Value = _Data.GetAsUnsignedInteger()[ItemIndex];
			}
			return SetupChildValueCommitCallback(SNew(SUnsignedIntegerSubWidget)
				.Data(UIntValue)
				.ReadOnly(_bReadOnly));
		}
		// Unsigned long element
		case ETTcArrayValueTag::UnsignedLong:
		{
			FTTcPrimitivePropertyUnsignedLongType ULongValue;
			if (_Data.IsUnsignedLong() && _Data.GetAsUnsignedLong().IsValidIndex(ItemIndex))
			{
				ULongValue.Value = _Data.GetAsUnsignedLong()[ItemIndex];
			}
			return SetupChildValueCommitCallback(SNew(SUnsignedLongSubWidget)
				.Data(ULongValue)
				.ReadOnly(_bReadOnly));
		}
		// DateTime element
		case ETTcArrayValueTag::DateTime:
		{
			FTTcPrimitivePropertyDateTimeType DateTimeValue;
			if (_Data.IsDateTime() && _Data.GetAsDateTime().IsValidIndex(ItemIndex))
			{
				DateTimeValue.Value = _Data.GetAsDateTime()[ItemIndex];
			}
			return SetupChildValueCommitCallback(SNew(SDateTimeSubWidget)
				.Data(DateTimeValue)
				.ReadOnly(_bReadOnly));
		}
		// Date element
		case ETTcArrayValueTag::Date:
		{
			FTTcPrimitivePropertyDateType DateValue;
			if (_Data.IsDate() && _Data.GetAsDate().IsValidIndex(ItemIndex))
			{
				DateValue.Value = _Data.GetAsDate()[ItemIndex];
			}
			return SetupChildValueCommitCallback(SNew(SDateSubWidget)
				.Data(DateValue)
				.ReadOnly(_bReadOnly));
		}
		// Time element
		case ETTcArrayValueTag::Time:
		{
			FTTcPrimitivePropertyTimeType TimeValue;
			if (_Data.IsTime() && _Data.GetAsTime().IsValidIndex(ItemIndex))
			{
				TimeValue.Value = _Data.GetAsTime()[ItemIndex];
			}
			return SetupChildValueCommitCallback(SNew(STimeSubWidget)
				.Data(TimeValue)
				.ReadOnly(_bReadOnly));
		}
		// Duration element
		case ETTcArrayValueTag::Duration:
		{
			FTTcPrimitivePropertyDurationType DurationValue;
			if (_Data.IsDuration() && _Data.GetAsDuration().IsValidIndex(ItemIndex))
			{
				DurationValue.Value = _Data.GetAsDuration()[ItemIndex];
			}
			return SetupChildValueCommitCallback(SNew(SDurationSubWidget)
				.Data(DurationValue)
				.ReadOnly(_bReadOnly));
		}
		// Decimal element
		case ETTcArrayValueTag::Decimal:
		{
			FTTcPrimitivePropertyDecimalType DecimalValue;
			if (_Data.IsDecimal() && _Data.GetAsDecimal().IsValidIndex(ItemIndex))
			{
				DecimalValue.Value = _Data.GetAsDecimal()[ItemIndex];
			}
			return SetupChildValueCommitCallback(SNew(SDecimalSubWidget)
				.Data(DecimalValue)
				.ReadOnly(_bReadOnly));
		}
		// UUID element
		case ETTcArrayValueTag::Uuid:
		{
			FTTcPrimitivePropertyUuidType UuidValue;
			if (_Data.IsUuid() && _Data.GetAsUuid().IsValidIndex(ItemIndex))
			{
				UuidValue.Value = _Data.GetAsUuid()[ItemIndex];
			}
			return SetupChildValueCommitCallback(SNew(SUuidSubWidget)
				.Data(UuidValue)
				.ReadOnly(_bReadOnly));
		}
		// Bytes element (wrapped)
		case ETTcArrayValueTag::Bytes:
		{
			TSharedPtr<SBytesSubWidget> Widget = SNew(SBytesSubWidget)
				.ReadOnly(_bReadOnly);
			if (_Data.IsBytes() && _Data.GetAsBytes().IsValidIndex(ItemIndex))
			{
				FTTcPrimitivePropertyBytesType BytesValue;
				BytesValue.Value = _Data.GetAsBytes()[ItemIndex].Data;
				Widget->SetData(BytesValue);
			}
			return SetupChildValueCommitCallback(StaticCastSharedPtr<SWidget>(Widget));
		}
		default:
			return nullptr;
	}
}

/**
 * Updates the entries count text block to show the current element count.
 * Uses singular/plural grammar.
 */
void SArraySubWidget::UpdateEntriesCountText()
{
	if (_EntriesCountTextBlock.IsValid())
	{
		_EntriesCountTextBlock->SetText(FText::FromString(FString::Printf(
			TEXT("%d Array Element%s"),
			_ArrayItemWidgets.Num(),
			_ArrayItemWidgets.Num() < 2 ? TEXT("") : TEXT("s")
		)));
	}
}

/**
 * Builds child widgets from the current _Data contents.
 * Clears existing widgets first.
 */
void SArraySubWidget::PopulateUIFromArrayData()
{
	_ArrayItemWidgets.Reset();

	// Early out if data not yet initialized
	if (!_bDataInitialized)
	{
		return;
	}

	// Determine element count based on tag
	int32 ItemCount = 0;
	switch (_Data.Tag)
	{
		case ETTcArrayValueTag::Boolean:      ItemCount = _Data.GetAsBoolean().Num(); break;
		case ETTcArrayValueTag::Byte:         ItemCount = _Data.GetAsByte().Num(); break;
		case ETTcArrayValueTag::Integer:      ItemCount = _Data.GetAsInteger().Num(); break;
		case ETTcArrayValueTag::Long:         ItemCount = _Data.GetAsLong().Num(); break;
		case ETTcArrayValueTag::Float:        ItemCount = _Data.GetAsFloat().Num(); break;
		case ETTcArrayValueTag::Double:       ItemCount = _Data.GetAsDouble().Num(); break;
		case ETTcArrayValueTag::String:       ItemCount = _Data.GetAsString().Num(); break;
		case ETTcArrayValueTag::UnsignedByte: ItemCount = _Data.GetAsUnsignedByte().Num(); break;
		case ETTcArrayValueTag::UnsignedShort:ItemCount = _Data.GetAsUnsignedShort().Num(); break;
		case ETTcArrayValueTag::UnsignedInteger: ItemCount = _Data.GetAsUnsignedInteger().Num(); break;
		case ETTcArrayValueTag::UnsignedLong: ItemCount = _Data.GetAsUnsignedLong().Num(); break;
		case ETTcArrayValueTag::Short:        ItemCount = _Data.GetAsShort().Num(); break;
		case ETTcArrayValueTag::DateTime:     ItemCount = _Data.GetAsDateTime().Num(); break;
		case ETTcArrayValueTag::Date:         ItemCount = _Data.GetAsDate().Num(); break;
		case ETTcArrayValueTag::Time:         ItemCount = _Data.GetAsTime().Num(); break;
		case ETTcArrayValueTag::Duration:     ItemCount = _Data.GetAsDuration().Num(); break;
		case ETTcArrayValueTag::Decimal:      ItemCount = _Data.GetAsDecimal().Num(); break;
		case ETTcArrayValueTag::Uuid:         ItemCount = _Data.GetAsUuid().Num(); break;
		case ETTcArrayValueTag::Bytes:        ItemCount = _Data.GetAsBytes().Num(); break;
		default: return;
	}

	// Create a widget for each element
	for (int32 i = 0; i < ItemCount; ++i)
	{
		TSharedPtr<SWidget> ItemWidget = CreateWidgetForArrayType(_Data.Tag, i);
		if (ItemWidget.IsValid())
		{
			_ArrayItemWidgets.Add(ItemWidget);
		}
	}
}

/**
 * Collects current values from child widgets back into _Data.
 * Overwrites _Data with freshly built array.
 */
void SArraySubWidget::UpdateArrayDataFromWidgets()
{
	if (!_bDataInitialized)
	{
		return;
	}

	const ETTcArrayValueTag ArrayType = _Data.Tag;

	switch (ArrayType)
	{
	case ETTcArrayValueTag::Boolean:
	{
		TArray<bool> Values;
		for (const TSharedPtr<SWidget>& ItemWidget : _ArrayItemWidgets)
		{
			TSharedPtr<SBooleanSubWidget> BoolWidget = StaticCastSharedPtr<SBooleanSubWidget>(ItemWidget);
			if (BoolWidget.IsValid())
			{
				Values.Add(BoolWidget->Data().Value);
			}
		}
		_Data = FTTcArrayValueType::Boolean(Values);
		break;
	}
	case ETTcArrayValueTag::Byte:
	{
		TArray<int8> Values;
		for (const TSharedPtr<SWidget>& ItemWidget : _ArrayItemWidgets)
		{
			TSharedPtr<SByteSubWidget> Widget = StaticCastSharedPtr<SByteSubWidget>(ItemWidget);
			if (Widget.IsValid())
			{
				Values.Add(Widget->Data().Value);
			}
		}
		_Data = FTTcArrayValueType::Byte(Values);
		break;
	}
	case ETTcArrayValueTag::UnsignedByte:
	{
		TArray<uint8> Values;
		for (const TSharedPtr<SWidget>& ItemWidget : _ArrayItemWidgets)
		{
			TSharedPtr<SUnsignedByteSubWidget> Widget = StaticCastSharedPtr<SUnsignedByteSubWidget>(ItemWidget);
			if (Widget.IsValid())
			{
				Values.Add(Widget->Data().Value);
			}
		}
		_Data = FTTcArrayValueType::UnsignedByte(Values);
		break;
	}
	case ETTcArrayValueTag::Integer:
	{
		TArray<int32> Values;
		for (const TSharedPtr<SWidget>& ItemWidget : _ArrayItemWidgets)
		{
			TSharedPtr<SIntegerSubWidget> Widget = StaticCastSharedPtr<SIntegerSubWidget>(ItemWidget);
			if (Widget.IsValid())
			{
				Values.Add(Widget->Data().Value);
			}
		}
		_Data = FTTcArrayValueType::Integer(Values);
		break;
	}
	case ETTcArrayValueTag::Long:
	{
		TArray<int64> Values;
		for (const TSharedPtr<SWidget>& ItemWidget : _ArrayItemWidgets)
		{
			TSharedPtr<SLongSubWidget> Widget = StaticCastSharedPtr<SLongSubWidget>(ItemWidget);
			if (Widget.IsValid())
			{
				Values.Add(Widget->Data().Value);
			}
		}
		_Data = FTTcArrayValueType::Long(Values);
		break;
	}
	case ETTcArrayValueTag::Float:
	{
		TArray<float> Values;
		for (const TSharedPtr<SWidget>& ItemWidget : _ArrayItemWidgets)
		{
			TSharedPtr<SFloatSubWidget> Widget = StaticCastSharedPtr<SFloatSubWidget>(ItemWidget);
			if (Widget.IsValid())
			{
				Values.Add(Widget->Data().Value);
			}
		}
		_Data = FTTcArrayValueType::Float(Values);
		break;
	}
	case ETTcArrayValueTag::Double:
	{
		TArray<double> Values;
		for (const TSharedPtr<SWidget>& ItemWidget : _ArrayItemWidgets)
		{
			TSharedPtr<SDoubleSubWidget> Widget = StaticCastSharedPtr<SDoubleSubWidget>(ItemWidget);
			if (Widget.IsValid())
			{
				Values.Add(Widget->Data().Value);
			}
		}
		_Data = FTTcArrayValueType::Double(Values);
		break;
	}
	case ETTcArrayValueTag::String:
	{
		TArray<FString> Values;
		for (const TSharedPtr<SWidget>& ItemWidget : _ArrayItemWidgets)
		{
			TSharedPtr<SStringSubWidget> Widget = StaticCastSharedPtr<SStringSubWidget>(ItemWidget);
			if (Widget.IsValid())
			{
				Values.Add(Widget->Data().Value);
			}
		}
		_Data = FTTcArrayValueType::String(Values);
		break;
	}
	case ETTcArrayValueTag::UnsignedShort:
	{
		TArray<uint16> Values;
		for (const TSharedPtr<SWidget>& ItemWidget : _ArrayItemWidgets)
		{
			TSharedPtr<SUnsignedShortSubWidget> Widget = StaticCastSharedPtr<SUnsignedShortSubWidget>(ItemWidget);
			if (Widget.IsValid())
			{
				Values.Add(Widget->Data().Value);
			}
		}
		_Data = FTTcArrayValueType::UnsignedShort(Values);
		break;
	}
	case ETTcArrayValueTag::Short:
	{
		TArray<int16> Values;
		for (const TSharedPtr<SWidget>& ItemWidget : _ArrayItemWidgets)
		{
			TSharedPtr<SShortSubWidget> Widget = StaticCastSharedPtr<SShortSubWidget>(ItemWidget);
			if (Widget.IsValid())
			{
				Values.Add(Widget->Data().Value);
			}
		}
		_Data = FTTcArrayValueType::Short(Values);
		break;
	}
	case ETTcArrayValueTag::UnsignedInteger:
	{
		TArray<uint32> Values;
		for (const TSharedPtr<SWidget>& ItemWidget : _ArrayItemWidgets)
		{
			TSharedPtr<SUnsignedIntegerSubWidget> Widget = StaticCastSharedPtr<SUnsignedIntegerSubWidget>(ItemWidget);
			if (Widget.IsValid())
			{
				Values.Add(Widget->Data().Value);
			}
		}
		_Data = FTTcArrayValueType::UnsignedInteger(Values);
		break;
	}
	case ETTcArrayValueTag::UnsignedLong:
	{
		TArray<uint64> Values;
		for (const TSharedPtr<SWidget>& ItemWidget : _ArrayItemWidgets)
		{
			TSharedPtr<SUnsignedLongSubWidget> Widget = StaticCastSharedPtr<SUnsignedLongSubWidget>(ItemWidget);
			if (Widget.IsValid())
			{
				Values.Add(Widget->Data().Value);
			}
		}
		_Data = FTTcArrayValueType::UnsignedLong(Values);
		break;
	}
	case ETTcArrayValueTag::DateTime:
	{
		TArray<FSpacetimeDBTimestamp> Values;
		for (const TSharedPtr<SWidget>& ItemWidget : _ArrayItemWidgets)
		{
			TSharedPtr<SDateTimeSubWidget> Widget = StaticCastSharedPtr<SDateTimeSubWidget>(ItemWidget);
			if (Widget.IsValid())
			{
				Values.Add(Widget->Data().Value);
			}
		}
		_Data = FTTcArrayValueType::DateTime(Values);
		break;
	}
	case ETTcArrayValueTag::Date:
	{
		TArray<FSpacetimeDBTimestamp> Values;
		for (const TSharedPtr<SWidget>& ItemWidget : _ArrayItemWidgets)
		{
			TSharedPtr<SDateSubWidget> Widget = StaticCastSharedPtr<SDateSubWidget>(ItemWidget);
			if (Widget.IsValid())
			{
				Values.Add(Widget->Data().Value);
			}
		}
		_Data = FTTcArrayValueType::Date(Values);
		break;
	}
	case ETTcArrayValueTag::Time:
	{
		TArray<FSpacetimeDBTimestamp> Values;
		for (const TSharedPtr<SWidget>& ItemWidget : _ArrayItemWidgets)
		{
			TSharedPtr<STimeSubWidget> Widget = StaticCastSharedPtr<STimeSubWidget>(ItemWidget);
			if (Widget.IsValid())
			{
				Values.Add(Widget->Data().Value);
			}
		}
		_Data = FTTcArrayValueType::Time(Values);
		break;
	}
	case ETTcArrayValueTag::Duration:
	{
		TArray<FSpacetimeDBTimeDuration> Values;
		for (const TSharedPtr<SWidget>& ItemWidget : _ArrayItemWidgets)
		{
			TSharedPtr<SDurationSubWidget> Widget = StaticCastSharedPtr<SDurationSubWidget>(ItemWidget);
			if (Widget.IsValid())
			{
				Values.Add(Widget->Data().Value);
			}
		}
		_Data = FTTcArrayValueType::Duration(Values);
		break;
	}
	case ETTcArrayValueTag::Decimal:
	{
		TArray<FString> Values;
		for (const TSharedPtr<SWidget>& ItemWidget : _ArrayItemWidgets)
		{
			TSharedPtr<SDecimalSubWidget> Widget = StaticCastSharedPtr<SDecimalSubWidget>(ItemWidget);
			if (Widget.IsValid())
			{
				Values.Add(Widget->Data().Value);
			}
		}
		_Data = FTTcArrayValueType::Decimal(Values);
		break;
	}
	case ETTcArrayValueTag::Uuid:
	{
		TArray<FString> Values;
		for (const TSharedPtr<SWidget>& ItemWidget : _ArrayItemWidgets)
		{
			TSharedPtr<SUuidSubWidget> Widget = StaticCastSharedPtr<SUuidSubWidget>(ItemWidget);
			if (Widget.IsValid())
			{
				Values.Add(Widget->Data().Value);
			}
		}
		_Data = FTTcArrayValueType::Uuid(Values);
		break;
	}
	case ETTcArrayValueTag::Bytes:
	{
		TArray<FTTcBytesWrapperType> Values;
		for (const TSharedPtr<SWidget>& ItemWidget : _ArrayItemWidgets)
		{
			TSharedPtr<SBytesSubWidget> Widget = StaticCastSharedPtr<SBytesSubWidget>(ItemWidget);
			if (Widget.IsValid())
			{
				FTTcBytesWrapperType Wrapper;
				Wrapper.Data = Widget->Data().Value;
				Values.Add(MoveTemp(Wrapper));
			}
		}
		_Data = FTTcArrayValueType::Bytes(Values);
		break;
	}
	default:
		break;
	}
}

/**
 * Sets the backing array data and rebuilds the UI to match.
 * Marks _bDataInitialized true.
 */
void SArraySubWidget::SetData(const FTTcArrayValueType& InData)
{
	_Data = InData;
	_bDataInitialized = true;

	// Rebuild child widgets from new data
	PopulateUIFromArrayData();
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
void SArraySubWidget::RefreshDataFromWidgets()
{
	UpdateArrayDataFromWidgets();
}

/**
 * Broadcasts an array entry commit with current array data.
 * Updates backing data from widgets first to ensure latest values.
 */
void SArraySubWidget::BroadcastArrayEntryCommitted()
{
	// Sync backing data from widgets first
	UpdateArrayDataFromWidgets();

	// Broadcast if delegate is bound
	if (OnArrayEntryCommitted.IsBound())
	{
		OnArrayEntryCommitted.Execute(_Label.ToString(), _Data);
	}
}
