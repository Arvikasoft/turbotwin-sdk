// Copyright 2026 Arvikasoft.

/**
 * @file SGeospatialPropertyWidget.h
 * @brief Slate widget for editing Geospatial (Point) properties.
 */

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SAbstractPropertyWidget.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "StructsEnums/STDBTypeHolder.h"

/**
 * @class SGeospatialPropertyWidget
 * @brief Slate widget for displaying and editing Geospatial Point properties.
 *
 * Displays editable text boxes for Latitude, Longitude, and Altitude.
 * Uses FSTDBGeospatialProperty as the backing data type.
 */
class TURBOTWIN_API SGeospatialPropertyWidget : public SAbstractPropertyWidget
{
private:
	/** Backing data for the Geospatial property. */
	FSTDBGeospatialProperty _Data;

	/** Text boxes for coordinates */
	TSharedPtr<SEditableTextBox> _LatitudeBox;
	TSharedPtr<SEditableTextBox> _LongitudeBox;
	TSharedPtr<SEditableTextBox> _AltitudeBox;

public:
	SLATE_BEGIN_ARGS(SGeospatialPropertyWidget)
		: _Name(TEXT(""))
		, _Type(ETTcPrimitiveSchemaTypeType::String)
		, _ReadOnly(false)
		, _NameVisible(true)
		{}
		SLATE_ARGUMENT(FString, Name)
		SLATE_ARGUMENT(ETTcPrimitiveSchemaTypeType, Type)
		SLATE_ARGUMENT(bool, ReadOnly)
		SLATE_ARGUMENT(bool, NameVisible)
		/** Initial Geospatial data. */
		SLATE_ARGUMENT(FSTDBGeospatialProperty, Data)
	SLATE_END_ARGS()

	/**
	 * Constructs the widget tree.
	 * @param InArgs Slate arguments containing Name, ReadOnly, and Data.
	 */
	void Construct(const FArguments& InArgs);

	/**
	 * Sets the backing data and updates the UI.
	 * @param InData New Geospatial data.
	 */
	void SetData(const FSTDBGeospatialProperty& InData);

	/**
	 * Returns the current Geospatial data.
	 * @return Copy of the backing data.
	 */
	FSTDBGeospatialProperty Data() const { return _Data; }

	/**
	 * Identifies this as a geospatial widget.
	 * @return True.
	 */
	virtual bool IsGeospatialWidget() const override { return true; }

private:
	void OnLatitudeChanged(const FText& NewText);
	void OnLongitudeChanged(const FText& NewText);
	void OnAltitudeChanged(const FText& NewText);
};
