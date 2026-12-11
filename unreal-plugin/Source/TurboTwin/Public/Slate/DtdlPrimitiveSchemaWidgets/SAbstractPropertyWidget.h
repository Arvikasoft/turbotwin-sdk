// Copyright 2026 Arvikasoft.

/**
 * @file SAbstractPropertyWidget.h
 * @brief Base class for all DTDL primitive schema widgets.
 */

#pragma once

#include "CoreMinimal.h"
#include "ModuleBindings/Types/TTcPrimitivePropertyBoolType.g.h"
#include "ModuleBindings/Types/TTcPrimitivePropertyBytesType.g.h"
#include "ModuleBindings/Types/TTcPrimitivePropertyByteType.g.h"
#include "ModuleBindings/Types/TTcPrimitivePropertyDateTimeType.g.h"
#include "ModuleBindings/Types/TTcPrimitivePropertyDateType.g.h"
#include "ModuleBindings/Types/TTcPrimitivePropertyDecimalType.g.h"
#include "ModuleBindings/Types/TTcPrimitivePropertyDoubleType.g.h"
#include "ModuleBindings/Types/TTcPrimitivePropertyDurationType.g.h"
#include "ModuleBindings/Types/TTcPrimitivePropertyFloatType.g.h"
#include "ModuleBindings/Types/TTcPrimitivePropertyIntegerType.g.h"
#include "ModuleBindings/Types/TTcPrimitivePropertyLongType.g.h"
#include "ModuleBindings/Types/TTcPrimitivePropertyShortType.g.h"
#include "ModuleBindings/Types/TTcPrimitivePropertyStringType.g.h"
#include "ModuleBindings/Types/TTcPrimitivePropertyTimeType.g.h"
#include "ModuleBindings/Types/TTcPrimitivePropertyUnsignedByteType.g.h"
#include "ModuleBindings/Types/TTcPrimitivePropertyUnsignedIntegerType.g.h"
#include "ModuleBindings/Types/TTcPrimitivePropertyUnsignedLongType.g.h"
#include "ModuleBindings/Types/TTcPrimitivePropertyUnsignedShortType.g.h"
#include "ModuleBindings/Types/TTcPrimitivePropertyUuidType.g.h"
#include "ModuleBindings/Types/TTcPrimitiveSchemaTypeType.g.h"
#include "Widgets/SCompoundWidget.h"
#include "Styles/CustomSlateStyles.h"
#include "Widgets/Input/SEditableText.h"
#include "Widgets/Text/STextBlock.h"

/**
 * Delegate signature for property value commits.
 * @param PropertyName Display name of the property.
 * @param Type DTDL primitive schema type.
 * @param StringValue String representation of the committed value.
 */
DECLARE_DELEGATE_ThreeParams(FOnPropertyValueCommitted, const FString& /*PropertyName*/, ETTcPrimitiveSchemaTypeType /*Type*/, const FString& /*StringValue*/);

/**
 * Macro to define common Slate arguments for all primitive widgets.
 * Provides Name, Type, and ReadOnly arguments with default values.
 */
#define PRIMITIVE_WIDGET_ARGS_BODY()                                      \
	: _Name(TEXT(""))                                                     \
	, _Type(ETTcPrimitiveSchemaTypeType::Boolean)                         \
	, _ReadOnly(false)													  \
	{}                                                                    \
	SLATE_ARGUMENT(FString, Name)                                         \
	SLATE_ARGUMENT(ETTcPrimitiveSchemaTypeType, Type)					  \
	SLATE_ARGUMENT(bool, ReadOnly)										  \
	SLATE_ARGUMENT(bool, NameVisible)

/**
 * Macro to create the property name label widget.
 * Creates a read-only SEditableText displaying the property name.
 */
#define ADD_NAME()											\
	SNew(SBox)												\
		.Padding(2.f)										\
		.Visibility_Lambda([this]() {					\
			return _bNameVisible ? EVisibility::Visible : EVisibility::Collapsed; \
		})								\
		.VAlign(VAlign_Center)								\
		[													\
			SAssignNew(_NameTextEditable, SEditableText)	\
			.IsReadOnly(true)								\
			.Text(FText::FromString(Name()))				\
			.Font(CustomSlateStyles::_LabelFont8())			\
		]

/**
 * @class SAbstractPropertyWidget
 * @brief Abstract base class for all DTDL primitive schema widgets.
 *
 * Provides common functionality for primitive property widgets including:
 * - Property name display
 * - Schema type identification
 * - Read-only mode support
 *
 * Derived classes implement specific UI for each primitive type (Boolean, Integer, String, etc.).
 */
class SAbstractPropertyWidget : public SCompoundWidget
{
protected:
	/** Display name of the property. */
	FString _Name;

	/** DTDL primitive schema type (Boolean, Integer, String, etc.). */
	ETTcPrimitiveSchemaTypeType _Type;

	/** Whether the widget is read-only. */
	bool _bReadOnly;

	/** Whether the property name label is visible. */
	bool _bNameVisible = true;

	/** Editable text widget for displaying the property name. */
	TSharedPtr<SEditableText> _NameTextEditable;

	/**
	 * Initializes common primitive widget properties.
	 * @param InName Property display name.
	 * @param InType DTDL primitive schema type.
	 * @param InReadOnly Whether the widget should be read-only.
	 */
	void InitPrimitive(const FString& InName, ETTcPrimitiveSchemaTypeType InType, bool InReadOnly)
	{
		_Name = InName;
		_Type = InType;
		_bReadOnly = InReadOnly;
	}

public:
	/**
	 * Returns the property display name.
	 * @return Property name string.
	 */
	const FString Name() const { return _Name; }

	/**
	 * Returns the property display name (alias for Name()).
	 * Used for property table subscription updates.
	 * @return Property name string.
	 */
	virtual FString GetPropertyName() const { return _Name; }

	/**
	 * Returns the DTDL primitive schema type.
	 * @return Schema type enum value.
	 */
	ETTcPrimitiveSchemaTypeType Type() const { return _Type; }

	/**
	 * Sets the widget value from a string representation.
	 * Override in derived classes to handle type-specific parsing.
	 * @param StringValue String representation of the value.
	 */
	virtual void SetValueFromString(const FString& StringValue) { }

	/**
	 * Sets keyboard focus to the primary editable widget.
	 * Override in derived classes to focus the appropriate input widget.
	 */
	virtual void FocusEditableWidget() { }

	/**
	 * Returns whether the widget is read-only.
	 * @return True if read-only.
	 */
	bool IsReadOnly() const { return _bReadOnly; }

	/**
	 * Identifies whether this widget is an array widget.
	 * @return False for primitive widgets; overridden by SArraySubWidget.
	 */
	virtual bool IsArrayWidget() const { return false; }

	/**
	 * Identifies whether this widget is a map widget.
	 * @return False for primitive widgets; overridden by SMapSubWidget.
	 */
	virtual bool IsMapWidget() const { return false; }

	/**
	 * Identifies whether this widget is an enum widget.
	 * @return False for primitive widgets; overridden by SEnumSubWidget.
	 */
	virtual bool IsEnumWidget() const { return false; }

	/**
	 * Identifies whether this widget is a geospatial widget.
	 * @return False for primitive widgets; overridden by SGeospatialPropertyWidget.
	 */
	virtual bool IsGeospatialWidget() const { return false; }

	/**
	 * Sets the property display name and updates the UI.
	 * @param InName New property name.
	 */
	void SetName(const FString& InName)
	{
		_Name = InName;
		if (_NameTextEditable)
		{
			_NameTextEditable->SetText(FText::FromString(InName));
		}
	}

	/**
	 * Sets the DTDL primitive schema type.
	 * @param InType New schema type.
	 */
	void SetType(ETTcPrimitiveSchemaTypeType InType) { _Type = InType; }

	/**
	 * Sets the read-only state.
	 * @param InReadOnly New read-only state.
	 */
	void SetIsReadOnly(bool InReadOnly) { _bReadOnly = InReadOnly; }

	void SetNameVisibility(bool bVisible) { _bNameVisible = bVisible; }

	/**
	 * Sets the callback for when a property value is committed (e.g., Enter pressed).
	 * @param InCallback Delegate to invoke on value commit.
	 */
	void SetOnValueCommitted(FOnPropertyValueCommitted InCallback) { OnValueCommitted = InCallback; }

protected:
	/** Callback invoked when a value is committed (e.g., Enter pressed). */
	FOnPropertyValueCommitted OnValueCommitted;

	/**
	 * Helper to broadcast value commit if delegate is bound.
	 * @param StringValue String representation of the committed value.
	 */
	void BroadcastValueCommitted(const FString& StringValue)
	{
		if (OnValueCommitted.IsBound())
		{
			OnValueCommitted.Execute(_Name, _Type, StringValue);
		}
	}
};
