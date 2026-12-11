// Copyright 2026 Arvikasoft.

/**
 * @file SGeospatialPropertyWidget.cpp
 * @brief Implementation of SGeospatialPropertyWidget for Geospatial property editing.
 */

#include "Slate/DtdlPrimitiveSchemaWidgets/SGeospatialPropertyWidget.h"
#include "SlateOptMacros.h"
#include "Widgets/Text/STextBlock.h"

BEGIN_SLATE_FUNCTION_BUILD_OPTIMIZATION

void SGeospatialPropertyWidget::Construct(const FArguments& InArgs)
{
	// Cache initial data and common properties
	_Data = InArgs._Data;
	InitPrimitive(InArgs._Name, InArgs._Type, InArgs._ReadOnly);
	_bNameVisible = InArgs._NameVisible;

	// Build widget hierarchy: Name label + Coordinate inputs
	ChildSlot
	[
		SNew(SVerticalBox)
			// Property name
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0, 0, 0, 4)
			[
				SNew(SBox)
					.Visibility_Lambda([this]() {
						return _bNameVisible ? EVisibility::Visible : EVisibility::Collapsed;
					})
					[
						SNew(STextBlock)
							.Font(CustomSlateStyles::_LabelFont8())
							.Text(FText::FromString(_Name))
					]
			]
			// Latitude
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0, 2)
			[
				SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					.Padding(0, 0, 8, 0)
					[
						SNew(SBox)
							.MinDesiredWidth(60)
							[
								SNew(STextBlock)
									.Font(CustomSlateStyles::_LabelFont8())
									.Text(FText::FromString(TEXT("Latitude")))
							]
					]
					+ SHorizontalBox::Slot()
					.FillWidth(1.0f)
					[
						SAssignNew(_LatitudeBox, SEditableTextBox)
							.Font(CustomSlateStyles::_LabelFont8())
							.IsReadOnly_Lambda([this]() { return _bReadOnly; })
							.Text(FText::AsNumber(_Data.Latitude))
							.OnTextChanged(this, &SGeospatialPropertyWidget::OnLatitudeChanged)
					]
			]
			// Longitude
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0, 2)
			[
				SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					.Padding(0, 0, 8, 0)
					[
						SNew(SBox)
							.MinDesiredWidth(60)
							[
								SNew(STextBlock)
									.Font(CustomSlateStyles::_LabelFont8())
									.Text(FText::FromString(TEXT("Longitude")))
							]
					]
					+ SHorizontalBox::Slot()
					.FillWidth(1.0f)
					[
						SAssignNew(_LongitudeBox, SEditableTextBox)
							.Font(CustomSlateStyles::_LabelFont8())
							.IsReadOnly_Lambda([this]() { return _bReadOnly; })
							.Text(FText::AsNumber(_Data.Longitude))
							.OnTextChanged(this, &SGeospatialPropertyWidget::OnLongitudeChanged)
					]
			]
			// Altitude
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0, 2)
			[
				SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					.Padding(0, 0, 8, 0)
					[
						SNew(SBox)
							.MinDesiredWidth(60)
							[
								SNew(STextBlock)
									.Font(CustomSlateStyles::_LabelFont8())
									.Text(FText::FromString(TEXT("Altitude")))
							]
					]
					+ SHorizontalBox::Slot()
					.FillWidth(1.0f)
					[
						SAssignNew(_AltitudeBox, SEditableTextBox)
							.Font(CustomSlateStyles::_LabelFont8())
							.IsReadOnly_Lambda([this]() { return _bReadOnly; })
							.Text(FText::AsNumber(_Data.Altitude))
							.OnTextChanged(this, &SGeospatialPropertyWidget::OnAltitudeChanged)
					]
			]
	];
}

void SGeospatialPropertyWidget::OnLatitudeChanged(const FText& NewText)
{
	_Data.Latitude = FCString::Atod(*NewText.ToString());
	UE_LOG(LogTemp, Log, TEXT("Geospatial property '%s' Latitude changed to: %f"), *_Name, _Data.Latitude);
}

void SGeospatialPropertyWidget::OnLongitudeChanged(const FText& NewText)
{
	_Data.Longitude = FCString::Atod(*NewText.ToString());
	UE_LOG(LogTemp, Log, TEXT("Geospatial property '%s' Longitude changed to: %f"), *_Name, _Data.Longitude);
}

void SGeospatialPropertyWidget::OnAltitudeChanged(const FText& NewText)
{
	_Data.Altitude = FCString::Atod(*NewText.ToString());
	_Data.bHasAltitude = true;
	UE_LOG(LogTemp, Log, TEXT("Geospatial property '%s' Altitude changed to: %f"), *_Name, _Data.Altitude);
}

void SGeospatialPropertyWidget::SetData(const FSTDBGeospatialProperty& InData)
{
	_Data = InData;

	if (_LatitudeBox.IsValid())
	{
		_LatitudeBox->SetText(FText::AsNumber(_Data.Latitude));
	}
	if (_LongitudeBox.IsValid())
	{
		_LongitudeBox->SetText(FText::AsNumber(_Data.Longitude));
	}
	if (_AltitudeBox.IsValid())
	{
		_AltitudeBox->SetText(FText::AsNumber(_Data.Altitude));
	}
}

END_SLATE_FUNCTION_BUILD_OPTIMIZATION
