// Copyright 2026 Arvikasoft.
#pragma once

#include "CoreMinimal.h"
#include "ModuleBindings/Types/TTcDigitalTwinType.g.h"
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
#include "ModuleBindings/Types/TTcArrayValueType.g.h"
#include "ModuleBindings/Types/TTcMapValueType.g.h"
#include "ModuleBindings/Types/TTcEnumValueType.g.h"
#include "ModuleBindings/Types/TTcGeospatialValueType.g.h"
#include "ModuleBindings/Types/TTcGeoPointType.g.h"
#include "ModuleBindings/Types/TTcGeoPositionType.g.h"
#include "STDBTypeHolder.generated.h"

USTRUCT(BlueprintType)
struct TURBOTWINCOMMON_API FSTDBBoolProperty
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	FString Name;

	UPROPERTY(BlueprintReadOnly, VisibleAnywhere, Category = "STDB|Type Holder")
	ETTcPrimitiveSchemaTypeType Type = ETTcPrimitiveSchemaTypeType::Boolean;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	FTTcPrimitivePropertyBoolType Data;
};

USTRUCT(BlueprintType)
struct TURBOTWINCOMMON_API FSTDBByteProperty
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	FString Name;

	UPROPERTY(BlueprintReadOnly, VisibleAnywhere, Category = "STDB|Type Holder")
	ETTcPrimitiveSchemaTypeType Type = ETTcPrimitiveSchemaTypeType::Byte;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	FTTcPrimitivePropertyByteType Data;
};

USTRUCT(BlueprintType)
struct TURBOTWINCOMMON_API FSTDBBytesProperty
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	FString Name;

	UPROPERTY(BlueprintReadOnly, VisibleAnywhere, Category = "STDB|Type Holder")
	ETTcPrimitiveSchemaTypeType Type = ETTcPrimitiveSchemaTypeType::Bytes;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	FTTcPrimitivePropertyBytesType Data;
};

USTRUCT(BlueprintType)
struct TURBOTWINCOMMON_API FSTDBDateTimeProperty
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	FString Name;

	UPROPERTY(BlueprintReadOnly, VisibleAnywhere, Category = "STDB|Type Holder")
	ETTcPrimitiveSchemaTypeType Type = ETTcPrimitiveSchemaTypeType::DateTime;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	FTTcPrimitivePropertyDateTimeType Data;
};

USTRUCT(BlueprintType)
struct TURBOTWINCOMMON_API FSTDBDateProperty
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	FString Name;

	UPROPERTY(BlueprintReadOnly, VisibleAnywhere, Category = "STDB|Type Holder")
	ETTcPrimitiveSchemaTypeType Type = ETTcPrimitiveSchemaTypeType::Date;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	FTTcPrimitivePropertyDateType Data;
};

USTRUCT(BlueprintType)
struct TURBOTWINCOMMON_API FSTDBDecimalProperty
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	FString Name;

	UPROPERTY(BlueprintReadOnly, VisibleAnywhere, Category = "STDB|Type Holder")
	ETTcPrimitiveSchemaTypeType Type = ETTcPrimitiveSchemaTypeType::Decimal;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	FTTcPrimitivePropertyDecimalType Data;
};

USTRUCT(BlueprintType)
struct TURBOTWINCOMMON_API FSTDBDoubleProperty
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	FString Name;

	UPROPERTY(BlueprintReadOnly, VisibleAnywhere, Category = "STDB|Type Holder")
	ETTcPrimitiveSchemaTypeType Type = ETTcPrimitiveSchemaTypeType::Double;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	FTTcPrimitivePropertyDoubleType Data;
};

USTRUCT(BlueprintType)
struct TURBOTWINCOMMON_API FSTDBDurationProperty
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	FString Name;

	UPROPERTY(BlueprintReadOnly, VisibleAnywhere, Category = "STDB|Type Holder")
	ETTcPrimitiveSchemaTypeType Type = ETTcPrimitiveSchemaTypeType::Duration;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	FTTcPrimitivePropertyDurationType Data;
};

USTRUCT(BlueprintType)
struct TURBOTWINCOMMON_API FSTDBFloatProperty
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	FString Name;

	UPROPERTY(BlueprintReadOnly, VisibleAnywhere, Category = "STDB|Type Holder")
	ETTcPrimitiveSchemaTypeType Type = ETTcPrimitiveSchemaTypeType::Float;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	FTTcPrimitivePropertyFloatType Data;
};

USTRUCT(BlueprintType)
struct TURBOTWINCOMMON_API FSTDBIntegerProperty
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	FString Name;

	UPROPERTY(BlueprintReadOnly, VisibleAnywhere, Category = "STDB|Type Holder")
	ETTcPrimitiveSchemaTypeType Type = ETTcPrimitiveSchemaTypeType::Integer;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	FTTcPrimitivePropertyIntegerType Data;
};

USTRUCT(BlueprintType)
struct TURBOTWINCOMMON_API FSTDBLongProperty
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	FString Name;

	UPROPERTY(BlueprintReadOnly, VisibleAnywhere, Category = "STDB|Type Holder")
	ETTcPrimitiveSchemaTypeType Type = ETTcPrimitiveSchemaTypeType::Long;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	FTTcPrimitivePropertyLongType Data;
};

USTRUCT(BlueprintType)
struct TURBOTWINCOMMON_API FSTDBShortProperty
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	FString Name;

	UPROPERTY(BlueprintReadOnly, VisibleAnywhere, Category = "STDB|Type Holder")
	ETTcPrimitiveSchemaTypeType Type = ETTcPrimitiveSchemaTypeType::Short;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	FTTcPrimitivePropertyShortType Data;
};

USTRUCT(BlueprintType)
struct TURBOTWINCOMMON_API FSTDBStringProperty
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	FString Name;

	UPROPERTY(BlueprintReadOnly, VisibleAnywhere, Category = "STDB|Type Holder")
	ETTcPrimitiveSchemaTypeType Type = ETTcPrimitiveSchemaTypeType::String;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	FTTcPrimitivePropertyStringType Data;
};

USTRUCT(BlueprintType)
struct TURBOTWINCOMMON_API FSTDBTimeProperty
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	FString Name;

	UPROPERTY(BlueprintReadOnly, VisibleAnywhere, Category = "STDB|Type Holder")
	ETTcPrimitiveSchemaTypeType Type = ETTcPrimitiveSchemaTypeType::Time;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	FTTcPrimitivePropertyTimeType Data;
};

USTRUCT(BlueprintType)
struct TURBOTWINCOMMON_API FSTDBUnsignedByteProperty
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	FString Name;

	UPROPERTY(BlueprintReadOnly, VisibleAnywhere, Category = "STDB|Type Holder")
	ETTcPrimitiveSchemaTypeType Type = ETTcPrimitiveSchemaTypeType::UnsignedByte;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	FTTcPrimitivePropertyUnsignedByteType Data;
};

USTRUCT(BlueprintType)
struct TURBOTWINCOMMON_API FSTDBUnsignedIntegerProperty
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	FString Name;

	UPROPERTY(BlueprintReadOnly, VisibleAnywhere, Category = "STDB|Type Holder")
	ETTcPrimitiveSchemaTypeType Type = ETTcPrimitiveSchemaTypeType::UnsignedInteger;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	FTTcPrimitivePropertyUnsignedIntegerType Data;
};

USTRUCT(BlueprintType)
struct TURBOTWINCOMMON_API FSTDBUnsignedLongProperty
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	FString Name;

	UPROPERTY(BlueprintReadOnly, VisibleAnywhere, Category = "STDB|Type Holder")
	ETTcPrimitiveSchemaTypeType Type = ETTcPrimitiveSchemaTypeType::UnsignedLong;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	FTTcPrimitivePropertyUnsignedLongType Data;
};

USTRUCT(BlueprintType)
struct TURBOTWINCOMMON_API FSTDBUnsignedShortProperty
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	FString Name;

	UPROPERTY(BlueprintReadOnly, VisibleAnywhere, Category = "STDB|Type Holder")
	ETTcPrimitiveSchemaTypeType Type = ETTcPrimitiveSchemaTypeType::UnsignedShort;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	FTTcPrimitivePropertyUnsignedShortType Data;
};

USTRUCT(BlueprintType)
struct TURBOTWINCOMMON_API FSTDBUuidProperty
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	FString Name;

	UPROPERTY(BlueprintReadOnly, VisibleAnywhere, Category = "STDB|Type Holder")
	ETTcPrimitiveSchemaTypeType Type = ETTcPrimitiveSchemaTypeType::Uuid;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	FTTcPrimitivePropertyUuidType Data;
};

USTRUCT(BlueprintType)
struct TURBOTWINCOMMON_API FSTDBArrayProperty
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	FString Name;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	FTTcArrayValueType Data;
};

USTRUCT(BlueprintType)
struct TURBOTWINCOMMON_API FSTDBMapProperty
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	FString Name;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	FTTcMapValueType Data;
};

USTRUCT(BlueprintType)
struct TURBOTWINCOMMON_API FSTDBEnumProperty
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	FString Name;

	/** Currently selected enum value(s) */
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	TArray<FTTcEnumValueType> Data;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	ETTcEnumValueTag EnumType = ETTcEnumValueTag::String;

	/** Available options for dropdown selection (Name=display, Value=stored) */
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	TArray<FString> OptionNames;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	TArray<FString> OptionValues;

	/** Currently selected value as string (for UI binding) */
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	FString SelectedValue;
};

USTRUCT(BlueprintType)
struct TURBOTWINCOMMON_API FSTDBGeospatialProperty
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	FString Name;

	/** The geospatial data (Point, MultiPoint, LineString, etc.) */
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	FTTcGeospatialValueType Data;

	/** Simplified coordinates for Point type (most common use case) */
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	double Longitude = 0.0;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	double Latitude = 0.0;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	double Altitude = 0.0;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	bool bHasAltitude = false;
};

USTRUCT(BlueprintType)
struct TURBOTWINCOMMON_API FSTDBTypeHolder
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	TArray<FSTDBBoolProperty> BoolTypes;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	TArray<FSTDBByteProperty> ByteTypes;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	TArray<FSTDBBytesProperty> BytesTypes;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	TArray<FSTDBDateTimeProperty> DateTimeTypes;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	TArray<FSTDBDateProperty> DateTypes;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	TArray<FSTDBDecimalProperty> DecimalTypes;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	TArray<FSTDBDoubleProperty> DoubleTypes;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	TArray<FSTDBDurationProperty> DurationTypes;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	TArray<FSTDBFloatProperty> FloatTypes;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	TArray<FSTDBIntegerProperty> IntegerTypes;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	TArray<FSTDBLongProperty> LongTypes;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	TArray<FSTDBShortProperty> ShortTypes;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	TArray<FSTDBStringProperty> StringTypes;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	TArray<FSTDBTimeProperty> TimeTypes;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	TArray<FSTDBUnsignedByteProperty> UnsignedByteTypes;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	TArray<FSTDBUnsignedIntegerProperty> UnsignedIntegerTypes;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	TArray<FSTDBUnsignedLongProperty> UnsignedLongTypes;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	TArray<FSTDBUnsignedShortProperty> UnsignedShortTypes;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	TArray<FSTDBUuidProperty> UuidTypes;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	TArray<FSTDBArrayProperty> ArrayTypes;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	TArray<FSTDBMapProperty> MapTypes;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	TArray<FSTDBEnumProperty> EnumTypes;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "STDB|Type Holder")
	TArray<FSTDBGeospatialProperty> GeospatialTypes;

	void AddBool(const FString& Name, const FTTcPrimitivePropertyBoolType& Data)
	{
		FSTDBBoolProperty Prop;
		Prop.Name = Name;
		Prop.Data = Data;
		BoolTypes.Add(MoveTemp(Prop));
	}

	void AddByte(const FString& Name, const FTTcPrimitivePropertyByteType& Data)
	{
		FSTDBByteProperty Prop;
		Prop.Name = Name;
		Prop.Data = Data;
		ByteTypes.Add(MoveTemp(Prop));
	}

	void AddBytes(const FString& Name, const FTTcPrimitivePropertyBytesType& Data)
	{
		FSTDBBytesProperty Prop;
		Prop.Name = Name;
		Prop.Data = Data;
		BytesTypes.Add(MoveTemp(Prop));
	}

	void AddDateTime(const FString& Name, const FTTcPrimitivePropertyDateTimeType& Data)
	{
		FSTDBDateTimeProperty Prop;
		Prop.Name = Name;
		Prop.Data = Data;
		DateTimeTypes.Add(MoveTemp(Prop));
	}

	void AddDate(const FString& Name, const FTTcPrimitivePropertyDateType& Data)
	{
		FSTDBDateProperty Prop;
		Prop.Name = Name;
		Prop.Data = Data;
		DateTypes.Add(MoveTemp(Prop));
	}

	void AddDecimal(const FString& Name, const FTTcPrimitivePropertyDecimalType& Data)
	{
		FSTDBDecimalProperty Prop;
		Prop.Name = Name;
		Prop.Data = Data;
		DecimalTypes.Add(MoveTemp(Prop));
	}

	void AddDouble(const FString& Name, const FTTcPrimitivePropertyDoubleType& Data)
	{
		FSTDBDoubleProperty Prop;
		Prop.Name = Name;
		Prop.Data = Data;
		DoubleTypes.Add(MoveTemp(Prop));
	}

	void AddDuration(const FString& Name, const FTTcPrimitivePropertyDurationType& Data)
	{
		FSTDBDurationProperty Prop;
		Prop.Name = Name;
		Prop.Data = Data;
		DurationTypes.Add(MoveTemp(Prop));
	}

	void AddFloat(const FString& Name, const FTTcPrimitivePropertyFloatType& Data)
	{
		FSTDBFloatProperty Prop;
		Prop.Name = Name;
		Prop.Data = Data;
		FloatTypes.Add(MoveTemp(Prop));
	}

	void AddInteger(const FString& Name, const FTTcPrimitivePropertyIntegerType& Data)
	{
		FSTDBIntegerProperty Prop;
		Prop.Name = Name;
		Prop.Data = Data;
		IntegerTypes.Add(MoveTemp(Prop));
	}

	void AddLong(const FString& Name, const FTTcPrimitivePropertyLongType& Data)
	{
		FSTDBLongProperty Prop;
		Prop.Name = Name;
		Prop.Data = Data;
		LongTypes.Add(MoveTemp(Prop));
	}

	void AddShort(const FString& Name, const FTTcPrimitivePropertyShortType& Data)
	{
		FSTDBShortProperty Prop;
		Prop.Name = Name;
		Prop.Data = Data;
		ShortTypes.Add(MoveTemp(Prop));
	}

	void AddString(const FString& Name, const FTTcPrimitivePropertyStringType& Data)
	{
		FSTDBStringProperty Prop;
		Prop.Name = Name;
		Prop.Data = Data;
		StringTypes.Add(MoveTemp(Prop));
	}

	void AddTime(const FString& Name, const FTTcPrimitivePropertyTimeType& Data)
	{
		FSTDBTimeProperty Prop;
		Prop.Name = Name;
		Prop.Data = Data;
		TimeTypes.Add(MoveTemp(Prop));
	}

	void AddUnsignedByte(const FString& Name, const FTTcPrimitivePropertyUnsignedByteType& Data)
	{
		FSTDBUnsignedByteProperty Prop;
		Prop.Name = Name;
		Prop.Data = Data;
		UnsignedByteTypes.Add(MoveTemp(Prop));
	}

	void AddUnsignedInteger(const FString& Name, const FTTcPrimitivePropertyUnsignedIntegerType& Data)
	{
		FSTDBUnsignedIntegerProperty Prop;
		Prop.Name = Name;
		Prop.Data = Data;
		UnsignedIntegerTypes.Add(MoveTemp(Prop));
	}

	void AddUnsignedLong(const FString& Name, const FTTcPrimitivePropertyUnsignedLongType& Data)
	{
		FSTDBUnsignedLongProperty Prop;
		Prop.Name = Name;
		Prop.Data = Data;
		UnsignedLongTypes.Add(MoveTemp(Prop));
	}

	void AddUnsignedShort(const FString& Name, const FTTcPrimitivePropertyUnsignedShortType& Data)
	{
		FSTDBUnsignedShortProperty Prop;
		Prop.Name = Name;
		Prop.Data = Data;
		UnsignedShortTypes.Add(MoveTemp(Prop));
	}

	void AddUuid(const FString& Name, const FTTcPrimitivePropertyUuidType& Data)
	{
		FSTDBUuidProperty Prop;
		Prop.Name = Name;
		Prop.Data = Data;
		UuidTypes.Add(MoveTemp(Prop));
	}

	void AddArray(const FString& Name, const FTTcArrayValueType& Data)
	{
		FSTDBArrayProperty Prop;
		Prop.Name = Name;
		Prop.Data = Data;
		ArrayTypes.Add(MoveTemp(Prop));
	}

	void AddMap(const FString& Name, const FTTcMapValueType& Data)
	{
		FSTDBMapProperty Prop;
		Prop.Name = Name;
		Prop.Data = Data;
		MapTypes.Add(MoveTemp(Prop));
	}

	void AddEnum(const FString& Name, const TArray<FTTcEnumValueType>& Data, ETTcEnumValueTag EnumType,
		const TArray<FString>& OptionNames, const TArray<FString>& OptionValues, const FString& SelectedValue = TEXT(""))
	{
		FSTDBEnumProperty Prop;
		Prop.Name = Name;
		Prop.Data = Data;
		Prop.EnumType = EnumType;
		Prop.OptionNames = OptionNames;
		Prop.OptionValues = OptionValues;
		Prop.SelectedValue = SelectedValue;
		EnumTypes.Add(MoveTemp(Prop));
	}

	void AddGeospatial(const FString& Name, const FTTcGeospatialValueType& Data)
	{
		FSTDBGeospatialProperty Prop;
		Prop.Name = Name;
		Prop.Data = Data;
		// Extract Point coordinates if applicable
		if (Data.IsPoint())
		{
			FTTcGeoPointType Point = Data.GetAsPoint();
			Prop.Longitude = Point.Coordinates.Longitude;
			Prop.Latitude = Point.Coordinates.Latitude;
			Prop.bHasAltitude = Point.Coordinates.Altitude.bHasValue;
			if (Prop.bHasAltitude)
			{
				Prop.Altitude = Point.Coordinates.Altitude.Value;
			}
		}
		GeospatialTypes.Add(MoveTemp(Prop));
	}

	void AddGeospatialPoint(const FString& Name, double Longitude, double Latitude, double Altitude = 0.0, bool bHasAltitude = false)
	{
		FSTDBGeospatialProperty Prop;
		Prop.Name = Name;
		Prop.Longitude = Longitude;
		Prop.Latitude = Latitude;
		Prop.Altitude = Altitude;
		Prop.bHasAltitude = bHasAltitude;
		// Create a Point geospatial value
		FTTcGeoPointType Point;
		Point.Coordinates.Longitude = Longitude;
		Point.Coordinates.Latitude = Latitude;
		Point.Coordinates.Altitude.bHasValue = bHasAltitude;
		Point.Coordinates.Altitude.Value = Altitude;
		Prop.Data = FTTcGeospatialValueType::Point(Point);
		GeospatialTypes.Add(MoveTemp(Prop));
	}

	TArray<FSTDBBoolProperty>& GetBoolProperties() { return BoolTypes; }
	const TArray<FSTDBBoolProperty>& GetBoolProperties() const { return BoolTypes; }

	TArray<FSTDBByteProperty>& GetByteProperties() { return ByteTypes; }
	const TArray<FSTDBByteProperty>& GetByteProperties() const { return ByteTypes; }

	TArray<FSTDBBytesProperty>& GetBytesProperties() { return BytesTypes; }
	const TArray<FSTDBBytesProperty>& GetBytesProperties() const { return BytesTypes; }

	TArray<FSTDBDateTimeProperty>& GetDateTimeProperties() { return DateTimeTypes; }
	const TArray<FSTDBDateTimeProperty>& GetDateTimeProperties() const { return DateTimeTypes; }

	TArray<FSTDBDateProperty>& GetDateProperties() { return DateTypes; }
	const TArray<FSTDBDateProperty>& GetDateProperties() const { return DateTypes; }

	TArray<FSTDBDecimalProperty>& GetDecimalProperties() { return DecimalTypes; }
	const TArray<FSTDBDecimalProperty>& GetDecimalProperties() const { return DecimalTypes; }

	TArray<FSTDBDoubleProperty>& GetDoubleProperties() { return DoubleTypes; }
	const TArray<FSTDBDoubleProperty>& GetDoubleProperties() const { return DoubleTypes; }

	TArray<FSTDBDurationProperty>& GetDurationProperties() { return DurationTypes; }
	const TArray<FSTDBDurationProperty>& GetDurationProperties() const { return DurationTypes; }

	TArray<FSTDBFloatProperty>& GetFloatProperties() { return FloatTypes; }
	const TArray<FSTDBFloatProperty>& GetFloatProperties() const { return FloatTypes; }

	TArray<FSTDBIntegerProperty>& GetIntegerProperties() { return IntegerTypes; }
	const TArray<FSTDBIntegerProperty>& GetIntegerProperties() const { return IntegerTypes; }

	TArray<FSTDBLongProperty>& GetLongProperties() { return LongTypes; }
	const TArray<FSTDBLongProperty>& GetLongProperties() const { return LongTypes; }

	TArray<FSTDBShortProperty>& GetShortProperties() { return ShortTypes; }
	const TArray<FSTDBShortProperty>& GetShortProperties() const { return ShortTypes; }

	TArray<FSTDBStringProperty>& GetStringProperties() { return StringTypes; }
	const TArray<FSTDBStringProperty>& GetStringProperties() const { return StringTypes; }

	TArray<FSTDBTimeProperty>& GetTimeProperties() { return TimeTypes; }
	const TArray<FSTDBTimeProperty>& GetTimeProperties() const { return TimeTypes; }

	TArray<FSTDBUnsignedByteProperty>& GetUnsignedByteProperties() { return UnsignedByteTypes; }
	const TArray<FSTDBUnsignedByteProperty>& GetUnsignedByteProperties() const { return UnsignedByteTypes; }

	TArray<FSTDBUnsignedIntegerProperty>& GetUnsignedIntegerProperties() { return UnsignedIntegerTypes; }
	const TArray<FSTDBUnsignedIntegerProperty>& GetUnsignedIntegerProperties() const { return UnsignedIntegerTypes; }

	TArray<FSTDBUnsignedLongProperty>& GetUnsignedLongProperties() { return UnsignedLongTypes; }
	const TArray<FSTDBUnsignedLongProperty>& GetUnsignedLongProperties() const { return UnsignedLongTypes; }

	TArray<FSTDBUnsignedShortProperty>& GetUnsignedShortProperties() { return UnsignedShortTypes; }
	const TArray<FSTDBUnsignedShortProperty>& GetUnsignedShortProperties() const { return UnsignedShortTypes; }

	TArray<FSTDBUuidProperty>& GetUuidProperties() { return UuidTypes; }
	const TArray<FSTDBUuidProperty>& GetUuidProperties() const { return UuidTypes; }

	TArray<FSTDBArrayProperty>& GetArrayProperties() { return ArrayTypes; }
	const TArray<FSTDBArrayProperty>& GetArrayProperties() const { return ArrayTypes; }

	TArray<FSTDBMapProperty>& GetMapProperties() { return MapTypes; }
	const TArray<FSTDBMapProperty>& GetMapProperties() const { return MapTypes; }

	TArray<FSTDBEnumProperty>& GetEnumProperties() { return EnumTypes; }
	const TArray<FSTDBEnumProperty>& GetEnumProperties() const { return EnumTypes; }
};

/**
 * Groups twins by their DTMI (model ID) using native Spacetime types.
 * Replaces FDTDLTwinGroup for the STDB-only architecture.
 */
USTRUCT(BlueprintType)
struct TURBOTWINCOMMON_API FTwinGroup
{
	GENERATED_BODY()

	/** The DTMI (Digital Twin Model Identifier) that all twins in this group share */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TwinGroup")
	FString Dtmi;

	/** List of twins in this group, using native Spacetime types */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TwinGroup")
	TArray<FTTcDigitalTwinType> Twins;

	/** Default constructor */
	FTwinGroup() = default;

	/** Constructor with DTMI */
	explicit FTwinGroup(const FString& InDtmi) : Dtmi(InDtmi) {}
};
