// Copyright 2026 Arvikasoft.

#include "Slate/STwinPropertyListWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SAbstractPropertyWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SBooleanSubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SByteSubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SBytesSubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SDateSubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SDateTimeSubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SDecimalSubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SDoubleSubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SDurationSubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SFloatSubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SIntegerSubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SLongSubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SShortSubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SStringSubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/STimeSubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SUnsignedByteSubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SUnsignedIntegerSubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SUnsignedLongSubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SUnsignedShortSubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SUuidSubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SEnumSelectionWidget.h"
#include "Slate/DtdlComplexSchemaWidgets/SArraySubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SMapPropertyWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SGeospatialPropertyWidget.h"
#include "Styles/CustomSlateStyles.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Views/STableRow.h"
#include "SlateOptMacros.h"

BEGIN_SLATE_FUNCTION_BUILD_OPTIMIZATION
void STwinPropertyListWidget::Construct(const FArguments& InArgs)
{
	_bReadOnly = InArgs._ReadOnly;
	_Properties = InArgs._Properties;

	ChildSlot
	[
		SNew(SBorder)
		.BorderImage(&CustomSlateStyles::_WhiteBrush())
		.BorderBackgroundColor(FLinearColor(0.05f, 0.05f, 0.05f, 1.0f))
		.Padding(FMargin(2.0f))
		[
			SAssignNew(_ListView, SListView<TSharedPtr<SAbstractPropertyWidget>>)
			.ListItemsSource(&_ChildWidgets)
			.OnGenerateRow(this, &STwinPropertyListWidget::HandleGenerateRow)
			.SelectionMode(ESelectionMode::None)
		]
	];

	// Build initial property widgets if properties provided
	if (_Properties.BoolTypes.Num() > 0 ||
		_Properties.IntegerTypes.Num() > 0 ||
		_Properties.FloatTypes.Num() > 0 ||
		_Properties.DoubleTypes.Num() > 0 ||
		_Properties.StringTypes.Num() > 0 ||
		_Properties.EnumTypes.Num() > 0 ||
		_Properties.ArrayTypes.Num() > 0 ||
		_Properties.MapTypes.Num() > 0 ||
		_Properties.GeospatialTypes.Num() > 0)
	{
		BuildPropertyWidgets(_Properties, _bReadOnly);
	}
}
END_SLATE_FUNCTION_BUILD_OPTIMIZATION

void STwinPropertyListWidget::PopulatePropertiesInUi(const FSTDBTypeHolder& InProperties, bool InReadOnly)
{
	_Properties = InProperties;
	_bReadOnly = InReadOnly;
	BuildPropertyWidgets(InProperties, InReadOnly);
}

FSTDBTypeHolder STwinPropertyListWidget::GetPropertiesFromUi() const
{
	FSTDBTypeHolder Result;

	UE_LOG(LogTemp, Warning, TEXT("GetPropertiesFromUi: Processing %d child widgets"), _ChildWidgets.Num());

	for (const TSharedPtr<SAbstractPropertyWidget>& Widget : _ChildWidgets)
	{
		if (!Widget.IsValid())
		{
			UE_LOG(LogTemp, Warning, TEXT("GetPropertiesFromUi: Skipping invalid widget"));
			continue;
		}

		UE_LOG(LogTemp, Warning, TEXT("GetPropertiesFromUi: Processing widget '%s', IsEnum=%d, IsArray=%d, IsMap=%d, IsGeo=%d, Type=%d"),
			*Widget->Name(), Widget->IsEnumWidget(), Widget->IsArrayWidget(), Widget->IsMapWidget(), Widget->IsGeospatialWidget(), (int32)Widget->Type());

		// Check for complex types first using the Is*Widget() methods
		if (Widget->IsEnumWidget())
		{
			if (const SEnumSelectionWidget* EnumWidget = static_cast<const SEnumSelectionWidget*>(Widget.Get()))
			{
				Result.EnumTypes.Add(EnumWidget->Data());
			}
		}
		else if (Widget->IsArrayWidget())
		{
			if (SArraySubWidget* ArrayWidget = static_cast<SArraySubWidget*>(Widget.Get()))
			{
				// Pull element edits into the backing data first. The name is the label: Name() is empty here.
				ArrayWidget->RefreshDataFromWidgets();
				Result.AddArray(ArrayWidget->GetPropertyName(), ArrayWidget->GetData());
			}
		}
		else if (Widget->IsMapWidget())
		{
			if (const SMapPropertyWidget* MapWidget = static_cast<const SMapPropertyWidget*>(Widget.Get()))
			{
				Result.MapTypes.Add(MapWidget->Data());
			}
		}
		else if (Widget->IsGeospatialWidget())
		{
			if (const SGeospatialPropertyWidget* GeoWidget = static_cast<const SGeospatialPropertyWidget*>(Widget.Get()))
			{
				Result.GeospatialTypes.Add(GeoWidget->Data());
			}
		}
		else
		{
			// Handle primitive types based on schema type
			switch (Widget->Type())
			{
			case ETTcPrimitiveSchemaTypeType::Boolean:
				if (const SBooleanSubWidget* BoolWidget = static_cast<const SBooleanSubWidget*>(Widget.Get()))
				{
					FSTDBBoolProperty Prop;
					Prop.Name = Widget->Name();
					Prop.Data = BoolWidget->Data();
					Result.BoolTypes.Add(Prop);
				}
				break;
			case ETTcPrimitiveSchemaTypeType::Byte:
				if (const SByteSubWidget* ByteWidget = static_cast<const SByteSubWidget*>(Widget.Get()))
				{
					FSTDBByteProperty Prop;
					Prop.Name = Widget->Name();
					Prop.Data = ByteWidget->Data();
					Result.ByteTypes.Add(Prop);
				}
				break;
			case ETTcPrimitiveSchemaTypeType::UnsignedByte:
				if (const SUnsignedByteSubWidget* UByteWidget = static_cast<const SUnsignedByteSubWidget*>(Widget.Get()))
				{
					FSTDBUnsignedByteProperty Prop;
					Prop.Name = Widget->Name();
					Prop.Data = UByteWidget->Data();
					Result.UnsignedByteTypes.Add(Prop);
				}
				break;
			case ETTcPrimitiveSchemaTypeType::Short:
				if (const SShortSubWidget* ShortWidget = static_cast<const SShortSubWidget*>(Widget.Get()))
				{
					FSTDBShortProperty Prop;
					Prop.Name = Widget->Name();
					Prop.Data = ShortWidget->Data();
					Result.ShortTypes.Add(Prop);
				}
				break;
			case ETTcPrimitiveSchemaTypeType::UnsignedShort:
				if (const SUnsignedShortSubWidget* UShortWidget = static_cast<const SUnsignedShortSubWidget*>(Widget.Get()))
				{
					FSTDBUnsignedShortProperty Prop;
					Prop.Name = Widget->Name();
					Prop.Data = UShortWidget->Data();
					Result.UnsignedShortTypes.Add(Prop);
				}
				break;
			case ETTcPrimitiveSchemaTypeType::Integer:
				if (const SIntegerSubWidget* IntWidget = static_cast<const SIntegerSubWidget*>(Widget.Get()))
				{
					FSTDBIntegerProperty Prop;
					Prop.Name = Widget->Name();
					Prop.Data = IntWidget->Data();
					Result.IntegerTypes.Add(Prop);
				}
				break;
			case ETTcPrimitiveSchemaTypeType::UnsignedInteger:
				if (const SUnsignedIntegerSubWidget* UIntWidget = static_cast<const SUnsignedIntegerSubWidget*>(Widget.Get()))
				{
					FSTDBUnsignedIntegerProperty Prop;
					Prop.Name = Widget->Name();
					Prop.Data = UIntWidget->Data();
					Result.UnsignedIntegerTypes.Add(Prop);
				}
				break;
			case ETTcPrimitiveSchemaTypeType::Long:
				if (const SLongSubWidget* LongWidget = static_cast<const SLongSubWidget*>(Widget.Get()))
				{
					FSTDBLongProperty Prop;
					Prop.Name = Widget->Name();
					Prop.Data = LongWidget->Data();
					Result.LongTypes.Add(Prop);
				}
				break;
			case ETTcPrimitiveSchemaTypeType::UnsignedLong:
				if (const SUnsignedLongSubWidget* ULongWidget = static_cast<const SUnsignedLongSubWidget*>(Widget.Get()))
				{
					FSTDBUnsignedLongProperty Prop;
					Prop.Name = Widget->Name();
					Prop.Data = ULongWidget->Data();
					Result.UnsignedLongTypes.Add(Prop);
				}
				break;
			case ETTcPrimitiveSchemaTypeType::Float:
				if (const SFloatSubWidget* FloatWidget = static_cast<const SFloatSubWidget*>(Widget.Get()))
				{
					FSTDBFloatProperty Prop;
					Prop.Name = Widget->Name();
					Prop.Data = FloatWidget->Data();
					Result.FloatTypes.Add(Prop);
				}
				break;
			case ETTcPrimitiveSchemaTypeType::Double:
				if (const SDoubleSubWidget* DoubleWidget = static_cast<const SDoubleSubWidget*>(Widget.Get()))
				{
					FSTDBDoubleProperty Prop;
					Prop.Name = Widget->Name();
					Prop.Data = DoubleWidget->Data();
					Result.DoubleTypes.Add(Prop);
				}
				break;
			case ETTcPrimitiveSchemaTypeType::Decimal:
				if (const SDecimalSubWidget* DecimalWidget = static_cast<const SDecimalSubWidget*>(Widget.Get()))
				{
					FSTDBDecimalProperty Prop;
					Prop.Name = Widget->Name();
					Prop.Data = DecimalWidget->Data();
					Result.DecimalTypes.Add(Prop);
				}
				break;
			case ETTcPrimitiveSchemaTypeType::String:
				if (const SStringSubWidget* StringWidget = static_cast<const SStringSubWidget*>(Widget.Get()))
				{
					FSTDBStringProperty Prop;
					Prop.Name = Widget->Name();
					Prop.Data = StringWidget->Data();
					Result.StringTypes.Add(Prop);
				}
				break;
			case ETTcPrimitiveSchemaTypeType::Uuid:
				if (const SUuidSubWidget* UuidWidget = static_cast<const SUuidSubWidget*>(Widget.Get()))
				{
					FSTDBUuidProperty Prop;
					Prop.Name = Widget->Name();
					Prop.Data = UuidWidget->Data();
					Result.UuidTypes.Add(Prop);
				}
				break;
			case ETTcPrimitiveSchemaTypeType::Date:
				if (const SDateSubWidget* DateWidget = static_cast<const SDateSubWidget*>(Widget.Get()))
				{
					FSTDBDateProperty Prop;
					Prop.Name = Widget->Name();
					Prop.Data = DateWidget->Data();
					Result.DateTypes.Add(Prop);
				}
				break;
			case ETTcPrimitiveSchemaTypeType::DateTime:
				if (const SDateTimeSubWidget* DateTimeWidget = static_cast<const SDateTimeSubWidget*>(Widget.Get()))
				{
					FSTDBDateTimeProperty Prop;
					Prop.Name = Widget->Name();
					Prop.Data = DateTimeWidget->Data();
					Result.DateTimeTypes.Add(Prop);
				}
				break;
			case ETTcPrimitiveSchemaTypeType::Time:
				if (const STimeSubWidget* TimeWidget = static_cast<const STimeSubWidget*>(Widget.Get()))
				{
					FSTDBTimeProperty Prop;
					Prop.Name = Widget->Name();
					Prop.Data = TimeWidget->Data();
					Result.TimeTypes.Add(Prop);
				}
				break;
			case ETTcPrimitiveSchemaTypeType::Duration:
				if (const SDurationSubWidget* DurationWidget = static_cast<const SDurationSubWidget*>(Widget.Get()))
				{
					FSTDBDurationProperty Prop;
					Prop.Name = Widget->Name();
					Prop.Data = DurationWidget->Data();
					Result.DurationTypes.Add(Prop);
				}
				break;
			case ETTcPrimitiveSchemaTypeType::Bytes:
				if (const SBytesSubWidget* BytesWidget = static_cast<const SBytesSubWidget*>(Widget.Get()))
				{
					FSTDBBytesProperty Prop;
					Prop.Name = Widget->Name();
					Prop.Data = BytesWidget->Data();
					Result.BytesTypes.Add(Prop);
				}
				break;
			default:
				UE_LOG(LogTemp, Warning, TEXT("STwinPropertyListWidget::GetPropertiesFromUi: Unknown widget type for property '%s'"), *Widget->Name());
				break;
			}
		}
	}

	UE_LOG(LogTemp, Warning, TEXT("GetPropertiesFromUi: Result - Enums=%d, Arrays=%d, Maps=%d, Geo=%d, Strings=%d, Ints=%d, Bools=%d"),
		Result.EnumTypes.Num(), Result.ArrayTypes.Num(), Result.MapTypes.Num(), Result.GeospatialTypes.Num(),
		Result.StringTypes.Num(), Result.IntegerTypes.Num(), Result.BoolTypes.Num());

	return Result;
}

void STwinPropertyListWidget::ClearProperties()
{
	_ChildWidgets.Empty();
	if (_ListView.IsValid())
	{
		_ListView->RequestListRefresh();
	}
}

TSharedRef<ITableRow> STwinPropertyListWidget::HandleGenerateRow(TSharedPtr<SAbstractPropertyWidget> Item, const TSharedRef<STableViewBase>& OwnerTable)
{
	return SNew(STableRow<TSharedPtr<SAbstractPropertyWidget>>, OwnerTable)
		[
			Item.ToSharedRef()
		];
}

void STwinPropertyListWidget::BuildPropertyWidgets(const FSTDBTypeHolder& InProperties, bool InReadOnly)
{
	ClearProperties();

	// Boolean properties
	for (const FSTDBBoolProperty& Prop : InProperties.BoolTypes)
	{
		TSharedRef<SBooleanSubWidget> Widget = SNew(SBooleanSubWidget)
			.Name(Prop.Name)
			.Type(Prop.Type)
			.ReadOnly(InReadOnly)
			.Data(Prop.Data);
		_ChildWidgets.Add(Widget);
	}

	// Byte properties
	for (const FSTDBByteProperty& Prop : InProperties.ByteTypes)
	{
		TSharedRef<SByteSubWidget> Widget = SNew(SByteSubWidget)
			.Name(Prop.Name)
			.Type(Prop.Type)
			.ReadOnly(InReadOnly)
			.Data(Prop.Data);
		_ChildWidgets.Add(Widget);
	}

	// Unsigned Byte properties
	for (const FSTDBUnsignedByteProperty& Prop : InProperties.UnsignedByteTypes)
	{
		TSharedRef<SUnsignedByteSubWidget> Widget = SNew(SUnsignedByteSubWidget)
			.Name(Prop.Name)
			.Type(Prop.Type)
			.ReadOnly(InReadOnly)
			.Data(Prop.Data);
		_ChildWidgets.Add(Widget);
	}

	// Short properties
	for (const FSTDBShortProperty& Prop : InProperties.ShortTypes)
	{
		TSharedRef<SShortSubWidget> Widget = SNew(SShortSubWidget)
			.Name(Prop.Name)
			.Type(Prop.Type)
			.ReadOnly(InReadOnly)
			.Data(Prop.Data);
		_ChildWidgets.Add(Widget);
	}

	// Unsigned Short properties
	for (const FSTDBUnsignedShortProperty& Prop : InProperties.UnsignedShortTypes)
	{
		TSharedRef<SUnsignedShortSubWidget> Widget = SNew(SUnsignedShortSubWidget)
			.Name(Prop.Name)
			.Type(Prop.Type)
			.ReadOnly(InReadOnly)
			.Data(Prop.Data);
		_ChildWidgets.Add(Widget);
	}

	// Integer properties
	for (const FSTDBIntegerProperty& Prop : InProperties.IntegerTypes)
	{
		TSharedRef<SIntegerSubWidget> Widget = SNew(SIntegerSubWidget)
			.Name(Prop.Name)
			.Type(Prop.Type)
			.ReadOnly(InReadOnly)
			.Data(Prop.Data);
		_ChildWidgets.Add(Widget);
	}

	// Unsigned Integer properties
	for (const FSTDBUnsignedIntegerProperty& Prop : InProperties.UnsignedIntegerTypes)
	{
		TSharedRef<SUnsignedIntegerSubWidget> Widget = SNew(SUnsignedIntegerSubWidget)
			.Name(Prop.Name)
			.Type(Prop.Type)
			.ReadOnly(InReadOnly)
			.Data(Prop.Data);
		_ChildWidgets.Add(Widget);
	}

	// Long properties
	for (const FSTDBLongProperty& Prop : InProperties.LongTypes)
	{
		TSharedRef<SLongSubWidget> Widget = SNew(SLongSubWidget)
			.Name(Prop.Name)
			.Type(Prop.Type)
			.ReadOnly(InReadOnly)
			.Data(Prop.Data);
		_ChildWidgets.Add(Widget);
	}

	// Unsigned Long properties
	for (const FSTDBUnsignedLongProperty& Prop : InProperties.UnsignedLongTypes)
	{
		TSharedRef<SUnsignedLongSubWidget> Widget = SNew(SUnsignedLongSubWidget)
			.Name(Prop.Name)
			.Type(Prop.Type)
			.ReadOnly(InReadOnly)
			.Data(Prop.Data);
		_ChildWidgets.Add(Widget);
	}

	// Float properties
	for (const FSTDBFloatProperty& Prop : InProperties.FloatTypes)
	{
		TSharedRef<SFloatSubWidget> Widget = SNew(SFloatSubWidget)
			.Name(Prop.Name)
			.Type(Prop.Type)
			.ReadOnly(InReadOnly)
			.Data(Prop.Data);
		_ChildWidgets.Add(Widget);
	}

	// Double properties
	for (const FSTDBDoubleProperty& Prop : InProperties.DoubleTypes)
	{
		TSharedRef<SDoubleSubWidget> Widget = SNew(SDoubleSubWidget)
			.Name(Prop.Name)
			.Type(Prop.Type)
			.ReadOnly(InReadOnly)
			.Data(Prop.Data);
		_ChildWidgets.Add(Widget);
	}

	// Decimal properties
	for (const FSTDBDecimalProperty& Prop : InProperties.DecimalTypes)
	{
		TSharedRef<SDecimalSubWidget> Widget = SNew(SDecimalSubWidget)
			.Name(Prop.Name)
			.Type(Prop.Type)
			.ReadOnly(InReadOnly)
			.Data(Prop.Data);
		_ChildWidgets.Add(Widget);
	}

	// String properties
	for (const FSTDBStringProperty& Prop : InProperties.StringTypes)
	{
		TSharedRef<SStringSubWidget> Widget = SNew(SStringSubWidget)
			.Name(Prop.Name)
			.Type(Prop.Type)
			.ReadOnly(InReadOnly)
			.Data(Prop.Data);
		_ChildWidgets.Add(Widget);
	}

	// UUID properties
	for (const FSTDBUuidProperty& Prop : InProperties.UuidTypes)
	{
		TSharedRef<SUuidSubWidget> Widget = SNew(SUuidSubWidget)
			.Name(Prop.Name)
			.Type(Prop.Type)
			.ReadOnly(InReadOnly)
			.Data(Prop.Data);
		_ChildWidgets.Add(Widget);
	}

	// Date properties
	for (const FSTDBDateProperty& Prop : InProperties.DateTypes)
	{
		TSharedRef<SDateSubWidget> Widget = SNew(SDateSubWidget)
			.Name(Prop.Name)
			.Type(Prop.Type)
			.ReadOnly(InReadOnly)
			.Data(Prop.Data);
		_ChildWidgets.Add(Widget);
	}

	// DateTime properties
	for (const FSTDBDateTimeProperty& Prop : InProperties.DateTimeTypes)
	{
		TSharedRef<SDateTimeSubWidget> Widget = SNew(SDateTimeSubWidget)
			.Name(Prop.Name)
			.Type(Prop.Type)
			.ReadOnly(InReadOnly)
			.Data(Prop.Data);
		_ChildWidgets.Add(Widget);
	}

	// Time properties
	for (const FSTDBTimeProperty& Prop : InProperties.TimeTypes)
	{
		TSharedRef<STimeSubWidget> Widget = SNew(STimeSubWidget)
			.Name(Prop.Name)
			.Type(Prop.Type)
			.ReadOnly(InReadOnly)
			.Data(Prop.Data);
		_ChildWidgets.Add(Widget);
	}

	// Duration properties
	for (const FSTDBDurationProperty& Prop : InProperties.DurationTypes)
	{
		TSharedRef<SDurationSubWidget> Widget = SNew(SDurationSubWidget)
			.Name(Prop.Name)
			.Type(Prop.Type)
			.ReadOnly(InReadOnly)
			.Data(Prop.Data);
		_ChildWidgets.Add(Widget);
	}

	// Bytes properties
	for (const FSTDBBytesProperty& Prop : InProperties.BytesTypes)
	{
		TSharedRef<SBytesSubWidget> Widget = SNew(SBytesSubWidget)
			.Name(Prop.Name)
			.Type(Prop.Type)
			.ReadOnly(InReadOnly)
			.Data(Prop.Data);
		_ChildWidgets.Add(Widget);
	}

	// Enum properties - dropdown selection
	for (const FSTDBEnumProperty& Prop : InProperties.EnumTypes)
	{
		TSharedRef<SEnumSelectionWidget> Widget = SNew(SEnumSelectionWidget)
			.Name(Prop.Name)
			.ReadOnly(InReadOnly)
			.Data(Prop);
		_ChildWidgets.Add(Widget);
	}

	// Array properties - list editor
	for (const FSTDBArrayProperty& Prop : InProperties.ArrayTypes)
	{
		// No commit delegate: the twin editor saves every property on Save.
		TSharedRef<SArraySubWidget> Widget = SNew(SArraySubWidget)
			.bReadOnly(InReadOnly)
			.Label(FText::FromString(Prop.Name));
		Widget->SetData(Prop.Data);
		_ChildWidgets.Add(Widget);
	}

	// Map properties - key-value pair editor
	for (const FSTDBMapProperty& Prop : InProperties.MapTypes)
	{
		TSharedRef<SMapPropertyWidget> Widget = SNew(SMapPropertyWidget)
			.Name(Prop.Name)
			.Type(ETTcPrimitiveSchemaTypeType::String)
			.ReadOnly(InReadOnly)
			.Data(Prop);
		_ChildWidgets.Add(Widget);
	}

	// Geospatial properties - coordinate editor
	for (const FSTDBGeospatialProperty& Prop : InProperties.GeospatialTypes)
	{
		TSharedRef<SGeospatialPropertyWidget> Widget = SNew(SGeospatialPropertyWidget)
			.Name(Prop.Name)
			.Type(ETTcPrimitiveSchemaTypeType::Double)
			.ReadOnly(InReadOnly)
			.Data(Prop);
		_ChildWidgets.Add(Widget);
	}

	UE_LOG(LogTemp, Log, TEXT("STwinPropertyListWidget: Built %d property widgets"), _ChildWidgets.Num());

	if (_ListView.IsValid())
	{
		_ListView->RequestListRefresh();
	}
}
