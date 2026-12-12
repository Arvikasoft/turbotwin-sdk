// Copyright 2026 Arvikasoft.

#include "Widgets/TwinPropertyListWidget.h"

// Primitive widget includes for each DTDL schema type
#include "Slate/DtdlPrimitiveSchemaWidgets/SAbstractPropertyWidget.h"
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

// Generated type includes for bytes support
#include "ModuleBindings/Types/TTcPrimitivePropertyBytesType.g.h"
#include "ModuleBindings/Types/TTcBytesWrapperType.g.h"

// Generated pair types for map support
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

// Complex/array widget
#include "Slate/DtdlComplexSchemaWidgets/SArraySubWidget.h"
#include "Slate/DtdlComplexSchemaWidgets/SMapSubWidget.h"
#include "Slate/DtdlComplexSchemaWidgets/SEnumSubWidget.h"
#include "Slate/DtdlPrimitiveSchemaWidgets/SEnumSelectionWidget.h"

// Enum type includes
#include "ModuleBindings/Types/TTcEnumValueType.g.h"
#include "ModuleBindings/Types/TTcEnumStringValueType.g.h"
#include "ModuleBindings/Types/TTcEnumIntegerValueType.g.h"

// Slate layout and input helpers
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Input/SNumericEntryBox.h"
#include "Widgets/Views/SListView.h"

// Spacetime integration for property updates
#include "STDBFunctionLibrary.h"
#include "STDBSubscriptionManager.h"
#include "STDBConnectionManager.h"
#include "TurboTwinSubsystem.h"
#include "ModuleBindings/TTcSpacetimeDBClient.g.h"
#include "ModuleBindings/Types/TTcPrimitivePropertyStringType.g.h"
#include "ModuleBindings/Types/TTcPrimitivePropertyIntegerType.g.h"
#include "ModuleBindings/Types/TTcPrimitivePropertyDoubleType.g.h"
#include "ModuleBindings/Types/TTcPrimitivePropertyFloatType.g.h"
#include "ModuleBindings/Types/TTcPrimitivePropertyBoolType.g.h"
#include "ModuleBindings/Types/TTcPrimitivePropertyLongType.g.h"
#include "ModuleBindings/Types/TTcPrimitivePropertyShortType.g.h"
#include "ModuleBindings/Types/TTcPrimitivePropertyByteType.g.h"
#include "ModuleBindings/Types/TTcPrimitivePropertyUnsignedIntegerType.g.h"
#include "ModuleBindings/Types/TTcPrimitivePropertyUnsignedLongType.g.h"
#include "ModuleBindings/Types/TTcPrimitivePropertyUnsignedShortType.g.h"
#include "ModuleBindings/Types/TTcPrimitivePropertyUnsignedByteType.g.h"
#include "ModuleBindings/Types/TTcPrimitivePropertyDateTimeType.g.h"
#include "ModuleBindings/Types/TTcPrimitivePropertyDateType.g.h"
#include "ModuleBindings/Types/TTcPrimitivePropertyTimeType.g.h"
#include "ModuleBindings/Types/TTcPrimitivePropertyDurationType.g.h"
#include "ModuleBindings/Types/TTcPrimitivePropertyDecimalType.g.h"
#include "ModuleBindings/Types/TTcPrimitivePropertyUuidType.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyStringTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyIntegerTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyDoubleTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyFloatTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyBoolTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyLongTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyShortTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyByteTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyUnsignedIntegerTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyUnsignedLongTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyUnsignedShortTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyUnsignedByteTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyDateTimeTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyDateTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyTimeTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyDurationTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyDecimalTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyUuidTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyBytesTable.g.h"
#include "ModuleBindings/Tables/TTcDtdlPropertyTable.g.h"
#include "ModuleBindings/Tables/TTcTwinPropertyTable.g.h"
#include "ModuleBindings/Tables/TTcComplexPropertyTable.g.h"
#include "ModuleBindings/Types/TTcComplexPropertyType.g.h"
#include "ModuleBindings/Types/TTcComplexValueType.g.h"

/**
 * Helper macro to create a primitive widget, bind its commit callback, and add it to _ChildWidgets.
 * Avoids repetitive boilerplate when populating the UI.
 */
#define ADD_PROPERTY_WIDGET(WIDGET_EXPR)                                                  \
	do                                                                                    \
	{                                                                                     \
		TSharedPtr<SAbstractPropertyWidget> NewWidget = WIDGET_EXPR;                      \
		NewWidget->SetOnValueCommitted(FOnPropertyValueCommitted::CreateUObject(          \
			this, &UTwinPropertyListWidget::HandleChildPropertyCommitted));               \
		_ChildWidgets.Add(NewWidget);                                                     \
	} while (0)

/**
 * Constructor: seeds demo data so the widget displays content out of the box.
 * This is useful for testing and previewing the UI without external data.
 */
UTwinPropertyListWidget::UTwinPropertyListWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// Toggle flag for alternating boolean demo values
	bool Flag = true;

	// Loop once (i=1) to generate one sample of each primitive type
	for (int32 i = 1; i < 2; i++)
	{
		// --- Boolean ---
		FTTcPrimitivePropertyBoolType BoolPayload;
		BoolPayload.Value = Flag;

		// --- Signed Byte (int8) ---
		FTTcPrimitivePropertyByteType BytePayload;
		BytePayload.Value = static_cast<int8>(i);

		// --- Unsigned Byte (uint8) ---
		FTTcPrimitivePropertyUnsignedByteType UnsignedBytePayload;
		UnsignedBytePayload.Value = static_cast<uint8>(i * 2);

		// --- Signed Integer (int32) ---
		FTTcPrimitivePropertyIntegerType IntegerPayload;
		IntegerPayload.Value = static_cast<int32>(i * 10);

		// --- Unsigned Integer (uint32) ---
		FTTcPrimitivePropertyUnsignedIntegerType UnsignedIntegerPayload;
		UnsignedIntegerPayload.Value = static_cast<uint32>(i * 20);

		// --- Double ---
		FTTcPrimitivePropertyDoubleType DoublePayload;
		DoublePayload.Value = static_cast<double>(i * 100);

		// --- Float ---
		FTTcPrimitivePropertyFloatType FloatPayload;
		FloatPayload.Value = static_cast<float>(i * 10000.3236);

		// --- Signed Long (int64) ---
		FTTcPrimitivePropertyLongType LongPayload;
		LongPayload.Value = static_cast<int64>(i * 1000000);

		// --- Unsigned Long (uint64) ---
		FTTcPrimitivePropertyUnsignedLongType UnsignedLongPayload;
		UnsignedLongPayload.Value = static_cast<uint64>(i * 2000000);

		// --- Signed Short (int16) ---
		FTTcPrimitivePropertyShortType ShortPayload;
		ShortPayload.Value = static_cast<int16>(i * 1000);

		// --- Unsigned Short (uint16) ---
		FTTcPrimitivePropertyUnsignedShortType UnsignedShortPayload;
		UnsignedShortPayload.Value = static_cast<uint16>(i * 2000);

		// --- String ---
		FTTcPrimitivePropertyStringType StringPayload;
		StringPayload.Value = TEXT("Test String ") + FString::FormatAsNumber(i);

		// --- DateTime (full timestamp) ---
		FTTcPrimitivePropertyDateTimeType DateTimePayload;
		DateTimePayload.Value = FSpacetimeDBTimestamp::FromFDateTime(FDateTime(2024, 1, i, 12, 0, 0));

		// --- Date (date only) ---
		FTTcPrimitivePropertyDateType DatePayload;
		DatePayload.Value = FSpacetimeDBTimestamp::FromFDateTime(FDateTime(2024, i + 2, i));

		// --- Time (time only) ---
		FTTcPrimitivePropertyTimeType TimePayload;
		TimePayload.Value = FSpacetimeDBTimestamp::FromFDateTime(FDateTime(2024, 1, 1, i, i * 2, 0));

		// --- Decimal (string representation of arbitrary-precision number) ---
		FTTcPrimitivePropertyDecimalType DecimalPayload;
		DecimalPayload.Value = FString::FromInt(i * 123456789) + TEXT(".") + FString::FromInt(i * 987654321);

		// --- Duration (time span) ---
		FTTcPrimitivePropertyDurationType DurationPayload;
		DurationPayload.Value = FSpacetimeDBTimeDuration::FromFTimespan(FTimespan(i, i * 2, i * 3, i * 4));

		// --- UUID ---
		FTTcPrimitivePropertyUuidType UuidPayload;
		const FGuid NewGuid = FGuid::NewGuid();
		UuidPayload.Value = NewGuid.ToString();

		// --- Bytes (raw byte array displayed as hex) ---
		FTTcPrimitivePropertyBytesType BytesPayload;
		BytesPayload.Value = { 0xDF, 0xAE, 0xBA, 0x2F };

		// Alternate boolean flag for next iteration (if loop count > 1)
		Flag = !Flag;

		// Register all primitives with their display names
		_Properties.AddBool(TEXT("Test Boolean ") + FString::FormatAsNumber(i), BoolPayload);
		_Properties.AddByte(TEXT("Test Byte ") + FString::FormatAsNumber(i), BytePayload);
		_Properties.AddUnsignedByte(TEXT("Test Unsigned Byte ") + FString::FormatAsNumber(i), UnsignedBytePayload);
		_Properties.AddInteger(TEXT("Test Integer ") + FString::FormatAsNumber(i), IntegerPayload);
		_Properties.AddUnsignedInteger(TEXT("Test Unsigned Integer ") + FString::FormatAsNumber(i), UnsignedIntegerPayload);
		_Properties.AddDouble(TEXT("Test Double ") + FString::FormatAsNumber(i), DoublePayload);
		_Properties.AddFloat(TEXT("Test Float ") + FString::FormatAsNumber(i), FloatPayload);
		_Properties.AddLong(TEXT("Test Long ") + FString::FormatAsNumber(i), LongPayload);
		_Properties.AddUnsignedLong(TEXT("Test Unsigned Long ") + FString::FormatAsNumber(i), UnsignedLongPayload);
		_Properties.AddShort(TEXT("Test Short ") + FString::FormatAsNumber(i), ShortPayload);
		_Properties.AddUnsignedShort(TEXT("Test Unsigned Short ") + FString::FormatAsNumber(i), UnsignedShortPayload);
		_Properties.AddString(TEXT("Test String ") + FString::FormatAsNumber(i), StringPayload);
		_Properties.AddDateTime(TEXT("Test DateTime ") + FString::FormatAsNumber(i), DateTimePayload);
		_Properties.AddDate(TEXT("Test Date ") + FString::FormatAsNumber(i), DatePayload);
		_Properties.AddTime(TEXT("Test Time ") + FString::FormatAsNumber(i), TimePayload);
		_Properties.AddDecimal(TEXT("Test Decimal ") + FString::FormatAsNumber(i), DecimalPayload);
		_Properties.AddDuration(TEXT("Test Duration ") + FString::FormatAsNumber(i), DurationPayload);
		_Properties.AddUuid(TEXT("Test UUID ") + FString::FormatAsNumber(i), UuidPayload);
		_Properties.AddBytes(TEXT("Test Bytes ") + FString::FormatAsNumber(i), BytesPayload);
	}

	// -----------------------------------------------------------------
	// Seed representative arrays for each supported array element type.
	// These demonstrate how arrays of primitives are handled in the UI.
	// -----------------------------------------------------------------

	// Integer array
	TArray<int32> TestIntegerArray = { 10, 20, 30, 40, 50 };
	_Properties.AddArray(TEXT("Sample Integer Array"), FTTcArrayValueType::Integer(TestIntegerArray));

	// Boolean array
	TArray<bool> TestBoolArray = { true, false, true, true, false };
	_Properties.AddArray(TEXT("Sample Boolean Array"), FTTcArrayValueType::Boolean(TestBoolArray));

	// Float array
	TArray<float> TestFloatArray = { 1.5f, 2.7f, 3.14f, 4.2f, 5.99f };
	_Properties.AddArray(TEXT("Sample Float Array"), FTTcArrayValueType::Float(TestFloatArray));

	// String array
	TArray<FString> TestStringArray = { TEXT("Alpha"), TEXT("Bravo"), TEXT("Charlie"), TEXT("Delta"), TEXT("Echo") };
	_Properties.AddArray(TEXT("Sample String Array"), FTTcArrayValueType::String(TestStringArray));

	// Double array
	TArray<double> TestDoubleArray = { 10.123, 20.456, 30.789, 40.012, 50.345 };
	_Properties.AddArray(TEXT("Sample Double Array"), FTTcArrayValueType::Double(TestDoubleArray));

	// Long (int64) array
	TArray<int64> TestLongArray = { 1000000LL, 2000000LL, 3000000LL, 4000000LL, 5000000LL };
	_Properties.AddArray(TEXT("Sample Long Array"), FTTcArrayValueType::Long(TestLongArray));

	// Signed byte (int8) array
	TArray<int8> TestByteArray = { 1, 2, 3, 4, 5 };
	_Properties.AddArray(TEXT("Sample Byte Array"), FTTcArrayValueType::Byte(TestByteArray));

	// Unsigned byte (uint8) array
	TArray<uint8> TestUnsignedByteArray = { 10, 20, 30, 40, 50 };
	_Properties.AddArray(TEXT("Sample Unsigned Byte Array"), FTTcArrayValueType::UnsignedByte(TestUnsignedByteArray));

	// Short (int16) array
	TArray<int16> TestShortArray = { 100, 200, 300, 400, 500 };
	_Properties.AddArray(TEXT("Sample Short Array"), FTTcArrayValueType::Short(TestShortArray));

	// Unsigned short (uint16) array
	TArray<uint16> TestUnsignedShortArray = { 1000, 2000, 3000, 4000, 5000 };
	_Properties.AddArray(TEXT("Sample Unsigned Short Array"), FTTcArrayValueType::UnsignedShort(TestUnsignedShortArray));

	// Unsigned integer (uint32) array
	TArray<uint32> TestUnsignedIntegerArray = { 100000U, 200000U, 300000U, 400000U, 500000U };
	_Properties.AddArray(TEXT("Sample Unsigned Integer Array"), FTTcArrayValueType::UnsignedInteger(TestUnsignedIntegerArray));

	// Unsigned long (uint64) array
	TArray<uint64> TestUnsignedLongArray = { 10000000ULL, 20000000ULL, 30000000ULL, 40000000ULL, 50000000ULL };
	_Properties.AddArray(TEXT("Sample Unsigned Long Array"), FTTcArrayValueType::UnsignedLong(TestUnsignedLongArray));

	// Date array (date-only timestamps)
	TArray<FSpacetimeDBTimestamp> TestDateArray = {
		FSpacetimeDBTimestamp::FromFDateTime(FDateTime(2024, 1, 1)),
		FSpacetimeDBTimestamp::FromFDateTime(FDateTime(2024, 2, 1)),
		FSpacetimeDBTimestamp::FromFDateTime(FDateTime(2024, 3, 1)),
		FSpacetimeDBTimestamp::FromFDateTime(FDateTime(2024, 4, 1)),
		FSpacetimeDBTimestamp::FromFDateTime(FDateTime(2024, 5, 1))
	};
	_Properties.AddArray(TEXT("Sample Date Array"), FTTcArrayValueType::Date(TestDateArray));

	// DateTime array (full timestamps)
	TArray<FSpacetimeDBTimestamp> TestDateTimeArray = {
		FSpacetimeDBTimestamp::FromFDateTime(FDateTime(2024, 1, 1, 10, 30, 0)),
		FSpacetimeDBTimestamp::FromFDateTime(FDateTime(2024, 1, 2, 14, 45, 30)),
		FSpacetimeDBTimestamp::FromFDateTime(FDateTime(2024, 1, 3, 9, 15, 15)),
		FSpacetimeDBTimestamp::FromFDateTime(FDateTime(2024, 1, 4, 16, 20, 45)),
		FSpacetimeDBTimestamp::FromFDateTime(FDateTime(2024, 1, 5, 11, 0, 0))
	};
	_Properties.AddArray(TEXT("Sample DateTime Array"), FTTcArrayValueType::DateTime(TestDateTimeArray));

	// Time array (time-only timestamps)
	TArray<FSpacetimeDBTimestamp> TestTimeArray = {
		FSpacetimeDBTimestamp::FromFDateTime(FDateTime(2024, 1, 1, 8, 0, 0)),
		FSpacetimeDBTimestamp::FromFDateTime(FDateTime(2024, 1, 1, 12, 30, 0)),
		FSpacetimeDBTimestamp::FromFDateTime(FDateTime(2024, 1, 1, 17, 45, 0)),
		FSpacetimeDBTimestamp::FromFDateTime(FDateTime(2024, 1, 1, 20, 15, 0)),
		FSpacetimeDBTimestamp::FromFDateTime(FDateTime(2024, 1, 1, 22, 0, 0))
	};
	_Properties.AddArray(TEXT("Sample Time Array"), FTTcArrayValueType::Time(TestTimeArray));

	// Duration array (time spans)
	TArray<FSpacetimeDBTimeDuration> TestDurationArray = {
		FSpacetimeDBTimeDuration::FromFTimespan(FTimespan(1, 0, 0, 0)),
		FSpacetimeDBTimeDuration::FromFTimespan(FTimespan(0, 12, 30, 0)),
		FSpacetimeDBTimeDuration::FromFTimespan(FTimespan(0, 6, 15, 30)),
		FSpacetimeDBTimeDuration::FromFTimespan(FTimespan(0, 3, 45, 15)),
		FSpacetimeDBTimeDuration::FromFTimespan(FTimespan(0, 0, 30, 45))
	};
	_Properties.AddArray(TEXT("Sample Duration Array"), FTTcArrayValueType::Duration(TestDurationArray));

	// Decimal array (string representations)
	TArray<FString> TestDecimalArray = { TEXT("1.5"), TEXT("2.75"), TEXT("3.125"), TEXT("4.875"), TEXT("5.25") };
	_Properties.AddArray(TEXT("Sample Decimal Array"), FTTcArrayValueType::Decimal(TestDecimalArray));

	// UUID array
	TArray<FString> TestUuidArray = {
		FGuid::NewGuid().ToString(),
		FGuid::NewGuid().ToString(),
		FGuid::NewGuid().ToString(),
		FGuid::NewGuid().ToString(),
		FGuid::NewGuid().ToString()
	};
	_Properties.AddArray(TEXT("Sample UUID Array"), FTTcArrayValueType::Uuid(TestUuidArray));

	// Bytes array (each element is a wrapper holding raw bytes)
	FTTcBytesWrapperType BytesWrapperA;
	BytesWrapperA.Data = { 0x01, 0x02, 0x03 };
	FTTcBytesWrapperType BytesWrapperB;
	BytesWrapperB.Data = { 0xAA, 0xBB, 0xCC, 0xDD };
	TArray<FTTcBytesWrapperType> BytesArray = { BytesWrapperA, BytesWrapperB };
	_Properties.AddArray(TEXT("Sample Bytes Array"), FTTcArrayValueType::Bytes(BytesArray));

	// -----------------------------------------------------------------
	// Seed representative maps for each supported map value type.
	// These demonstrate how maps (string key -> value) are handled in the UI.
	// -----------------------------------------------------------------

	// String map (string -> string)
	TArray<FTTcStringStringPairType> StringMapPairs;
	{
		FTTcStringStringPairType Pair1; Pair1.Key = TEXT("name"); Pair1.Value = TEXT("Alice");
		FTTcStringStringPairType Pair2; Pair2.Key = TEXT("city"); Pair2.Value = TEXT("Seattle");
		FTTcStringStringPairType Pair3; Pair3.Key = TEXT("role"); Pair3.Value = TEXT("Engineer");
		StringMapPairs = { Pair1, Pair2, Pair3 };
	}
	_Properties.AddMap(TEXT("Sample String Map"), FTTcMapValueType::String(StringMapPairs));

	// Integer map (string -> int32)
	TArray<FTTcStringIntegerPairType> IntegerMapPairs;
	{
		FTTcStringIntegerPairType Pair1; Pair1.Key = TEXT("score"); Pair1.Value = 100;
		FTTcStringIntegerPairType Pair2; Pair2.Key = TEXT("level"); Pair2.Value = 42;
		FTTcStringIntegerPairType Pair3; Pair3.Key = TEXT("rank"); Pair3.Value = 7;
		IntegerMapPairs = { Pair1, Pair2, Pair3 };
	}
	_Properties.AddMap(TEXT("Sample Integer Map"), FTTcMapValueType::Integer(IntegerMapPairs));

	// Float map (string -> float)
	TArray<FTTcStringFloatPairType> FloatMapPairs;
	{
		FTTcStringFloatPairType Pair1; Pair1.Key = TEXT("temperature"); Pair1.Value = 23.5f;
		FTTcStringFloatPairType Pair2; Pair2.Key = TEXT("humidity"); Pair2.Value = 65.2f;
		FTTcStringFloatPairType Pair3; Pair3.Key = TEXT("pressure"); Pair3.Value = 1013.25f;
		FloatMapPairs = { Pair1, Pair2, Pair3 };
	}
	_Properties.AddMap(TEXT("Sample Float Map"), FTTcMapValueType::Float(FloatMapPairs));

	// Double map (string -> double)
	TArray<FTTcStringDoublePairType> DoubleMapPairs;
	{
		FTTcStringDoublePairType Pair1; Pair1.Key = TEXT("latitude"); Pair1.Value = 47.6062;
		FTTcStringDoublePairType Pair2; Pair2.Key = TEXT("longitude"); Pair2.Value = -122.3321;
		FTTcStringDoublePairType Pair3; Pair3.Key = TEXT("altitude"); Pair3.Value = 56.123;
		DoubleMapPairs = { Pair1, Pair2, Pair3 };
	}
	_Properties.AddMap(TEXT("Sample Double Map"), FTTcMapValueType::Double(DoubleMapPairs));

	// Boolean map (string -> bool)
	TArray<FTTcStringBooleanPairType> BooleanMapPairs;
	{
		FTTcStringBooleanPairType Pair1; Pair1.Key = TEXT("isActive"); Pair1.Value = true;
		FTTcStringBooleanPairType Pair2; Pair2.Key = TEXT("isVerified"); Pair2.Value = false;
		FTTcStringBooleanPairType Pair3; Pair3.Key = TEXT("isOnline"); Pair3.Value = true;
		BooleanMapPairs = { Pair1, Pair2, Pair3 };
	}
	_Properties.AddMap(TEXT("Sample Boolean Map"), FTTcMapValueType::Boolean(BooleanMapPairs));

	// Byte map (string -> int8)
	TArray<FTTcStringBytePairType> ByteMapPairs;
	{
		FTTcStringBytePairType Pair1; Pair1.Key = TEXT("priority"); Pair1.Value = 1;
		FTTcStringBytePairType Pair2; Pair2.Key = TEXT("severity"); Pair2.Value = 3;
		FTTcStringBytePairType Pair3; Pair3.Key = TEXT("category"); Pair3.Value = 5;
		ByteMapPairs = { Pair1, Pair2, Pair3 };
	}
	_Properties.AddMap(TEXT("Sample Byte Map"), FTTcMapValueType::Byte(ByteMapPairs));

	// Unsigned Byte map (string -> uint8)
	TArray<FTTcStringUnsignedBytePairType> UnsignedByteMapPairs;
	{
		FTTcStringUnsignedBytePairType Pair1; Pair1.Key = TEXT("red"); Pair1.Value = 255;
		FTTcStringUnsignedBytePairType Pair2; Pair2.Key = TEXT("green"); Pair2.Value = 128;
		FTTcStringUnsignedBytePairType Pair3; Pair3.Key = TEXT("blue"); Pair3.Value = 64;
		UnsignedByteMapPairs = { Pair1, Pair2, Pair3 };
	}
	_Properties.AddMap(TEXT("Sample Unsigned Byte Map"), FTTcMapValueType::UnsignedByte(UnsignedByteMapPairs));

	// Short map (string -> int16)
	TArray<FTTcStringShortPairType> ShortMapPairs;
	{
		FTTcStringShortPairType Pair1; Pair1.Key = TEXT("portA"); Pair1.Value = 8080;
		FTTcStringShortPairType Pair2; Pair2.Key = TEXT("portB"); Pair2.Value = 443;
		FTTcStringShortPairType Pair3; Pair3.Key = TEXT("portC"); Pair3.Value = 22;
		ShortMapPairs = { Pair1, Pair2, Pair3 };
	}
	_Properties.AddMap(TEXT("Sample Short Map"), FTTcMapValueType::Short(ShortMapPairs));

	// Unsigned Short map (string -> uint16)
	TArray<FTTcStringUnsignedShortPairType> UnsignedShortMapPairs;
	{
		FTTcStringUnsignedShortPairType Pair1; Pair1.Key = TEXT("width"); Pair1.Value = 1920;
		FTTcStringUnsignedShortPairType Pair2; Pair2.Key = TEXT("height"); Pair2.Value = 1080;
		FTTcStringUnsignedShortPairType Pair3; Pair3.Key = TEXT("depth"); Pair3.Value = 32;
		UnsignedShortMapPairs = { Pair1, Pair2, Pair3 };
	}
	_Properties.AddMap(TEXT("Sample Unsigned Short Map"), FTTcMapValueType::UnsignedShort(UnsignedShortMapPairs));

	// Unsigned Integer map (string -> uint32)
	TArray<FTTcStringUnsignedIntegerPairType> UnsignedIntegerMapPairs;
	{
		FTTcStringUnsignedIntegerPairType Pair1; Pair1.Key = TEXT("fileSize"); Pair1.Value = 1048576U;
		FTTcStringUnsignedIntegerPairType Pair2; Pair2.Key = TEXT("memoryUsage"); Pair2.Value = 536870912U;
		FTTcStringUnsignedIntegerPairType Pair3; Pair3.Key = TEXT("diskSpace"); Pair3.Value = 107374182U;
		UnsignedIntegerMapPairs = { Pair1, Pair2, Pair3 };
	}
	_Properties.AddMap(TEXT("Sample Unsigned Integer Map"), FTTcMapValueType::UnsignedInteger(UnsignedIntegerMapPairs));

	// Long map (string -> int64)
	TArray<FTTcStringLongPairType> LongMapPairs;
	{
		FTTcStringLongPairType Pair1; Pair1.Key = TEXT("timestamp"); Pair1.Value = 1704067200000LL;
		FTTcStringLongPairType Pair2; Pair2.Key = TEXT("offset"); Pair2.Value = -3600000LL;
		FTTcStringLongPairType Pair3; Pair3.Key = TEXT("duration"); Pair3.Value = 86400000LL;
		LongMapPairs = { Pair1, Pair2, Pair3 };
	}
	_Properties.AddMap(TEXT("Sample Long Map"), FTTcMapValueType::Long(LongMapPairs));

	// Unsigned Long map (string -> uint64)
	TArray<FTTcStringUnsignedLongPairType> UnsignedLongMapPairs;
	{
		FTTcStringUnsignedLongPairType Pair1; Pair1.Key = TEXT("totalBytes"); Pair1.Value = 1099511627776ULL;
		FTTcStringUnsignedLongPairType Pair2; Pair2.Key = TEXT("processedBytes"); Pair2.Value = 549755813888ULL;
		FTTcStringUnsignedLongPairType Pair3; Pair3.Key = TEXT("remainingBytes"); Pair3.Value = 549755813888ULL;
		UnsignedLongMapPairs = { Pair1, Pair2, Pair3 };
	}
	_Properties.AddMap(TEXT("Sample Unsigned Long Map"), FTTcMapValueType::UnsignedLong(UnsignedLongMapPairs));

	// Date map (string -> date timestamp)
	TArray<FTTcStringDatePairType> DateMapPairs;
	{
		FTTcStringDatePairType Pair1; Pair1.Key = TEXT("startDate"); Pair1.Value = FSpacetimeDBTimestamp::FromFDateTime(FDateTime(2024, 1, 1));
		FTTcStringDatePairType Pair2; Pair2.Key = TEXT("endDate"); Pair2.Value = FSpacetimeDBTimestamp::FromFDateTime(FDateTime(2024, 12, 31));
		FTTcStringDatePairType Pair3; Pair3.Key = TEXT("dueDate"); Pair3.Value = FSpacetimeDBTimestamp::FromFDateTime(FDateTime(2024, 6, 15));
		DateMapPairs = { Pair1, Pair2, Pair3 };
	}
	_Properties.AddMap(TEXT("Sample Date Map"), FTTcMapValueType::Date(DateMapPairs));

	// DateTime map (string -> datetime timestamp)
	TArray<FTTcStringDateTimePairType> DateTimeMapPairs;
	{
		FTTcStringDateTimePairType Pair1; Pair1.Key = TEXT("createdAt"); Pair1.Value = FSpacetimeDBTimestamp::FromFDateTime(FDateTime(2024, 1, 15, 10, 30, 0));
		FTTcStringDateTimePairType Pair2; Pair2.Key = TEXT("updatedAt"); Pair2.Value = FSpacetimeDBTimestamp::FromFDateTime(FDateTime(2024, 3, 20, 14, 45, 30));
		FTTcStringDateTimePairType Pair3; Pair3.Key = TEXT("expiresAt"); Pair3.Value = FSpacetimeDBTimestamp::FromFDateTime(FDateTime(2025, 1, 15, 23, 59, 59));
		DateTimeMapPairs = { Pair1, Pair2, Pair3 };
	}
	_Properties.AddMap(TEXT("Sample DateTime Map"), FTTcMapValueType::DateTime(DateTimeMapPairs));

	// Time map (string -> time timestamp)
	TArray<FTTcStringTimePairType> TimeMapPairs;
	{
		FTTcStringTimePairType Pair1; Pair1.Key = TEXT("openTime"); Pair1.Value = FSpacetimeDBTimestamp::FromFDateTime(FDateTime(2024, 1, 1, 9, 0, 0));
		FTTcStringTimePairType Pair2; Pair2.Key = TEXT("closeTime"); Pair2.Value = FSpacetimeDBTimestamp::FromFDateTime(FDateTime(2024, 1, 1, 17, 0, 0));
		FTTcStringTimePairType Pair3; Pair3.Key = TEXT("lunchTime"); Pair3.Value = FSpacetimeDBTimestamp::FromFDateTime(FDateTime(2024, 1, 1, 12, 30, 0));
		TimeMapPairs = { Pair1, Pair2, Pair3 };
	}
	_Properties.AddMap(TEXT("Sample Time Map"), FTTcMapValueType::Time(TimeMapPairs));

	// Duration map (string -> time duration)
	TArray<FTTcStringDurationPairType> DurationMapPairs;
	{
		FTTcStringDurationPairType Pair1; Pair1.Key = TEXT("timeout"); Pair1.Value = FSpacetimeDBTimeDuration::FromFTimespan(FTimespan(0, 0, 30, 0));
		FTTcStringDurationPairType Pair2; Pair2.Key = TEXT("retryInterval"); Pair2.Value = FSpacetimeDBTimeDuration::FromFTimespan(FTimespan(0, 0, 5, 0));
		FTTcStringDurationPairType Pair3; Pair3.Key = TEXT("sessionLength"); Pair3.Value = FSpacetimeDBTimeDuration::FromFTimespan(FTimespan(0, 2, 0, 0));
		DurationMapPairs = { Pair1, Pair2, Pair3 };
	}
	_Properties.AddMap(TEXT("Sample Duration Map"), FTTcMapValueType::Duration(DurationMapPairs));

	// Decimal map (string -> decimal string)
	TArray<FTTcStringDecimalPairType> DecimalMapPairs;
	{
		FTTcStringDecimalPairType Pair1; Pair1.Key = TEXT("price"); Pair1.Value = TEXT("99.99");
		FTTcStringDecimalPairType Pair2; Pair2.Key = TEXT("tax"); Pair2.Value = TEXT("8.25");
		FTTcStringDecimalPairType Pair3; Pair3.Key = TEXT("discount"); Pair3.Value = TEXT("15.50");
		DecimalMapPairs = { Pair1, Pair2, Pair3 };
	}
	_Properties.AddMap(TEXT("Sample Decimal Map"), FTTcMapValueType::Decimal(DecimalMapPairs));

	// UUID map (string -> uuid string)
	TArray<FTTcStringUuidPairType> UuidMapPairs;
	{
		FTTcStringUuidPairType Pair1; Pair1.Key = TEXT("sessionId"); Pair1.Value = FGuid::NewGuid().ToString();
		FTTcStringUuidPairType Pair2; Pair2.Key = TEXT("userId"); Pair2.Value = FGuid::NewGuid().ToString();
		FTTcStringUuidPairType Pair3; Pair3.Key = TEXT("transactionId"); Pair3.Value = FGuid::NewGuid().ToString();
		UuidMapPairs = { Pair1, Pair2, Pair3 };
	}
	_Properties.AddMap(TEXT("Sample UUID Map"), FTTcMapValueType::Uuid(UuidMapPairs));

	// Bytes map (string -> bytes array)
	TArray<FTTcStringBytesPairType> BytesMapPairs;
	{
		FTTcStringBytesPairType Pair1; Pair1.Key = TEXT("signature"); Pair1.Value = { 0xDE, 0xAD, 0xBE, 0xEF };
		FTTcStringBytesPairType Pair2; Pair2.Key = TEXT("checksum"); Pair2.Value = { 0xCA, 0xFE, 0xBA, 0xBE };
		FTTcStringBytesPairType Pair3; Pair3.Key = TEXT("header"); Pair3.Value = { 0x01, 0x02, 0x03, 0x04 };
		BytesMapPairs = { Pair1, Pair2, Pair3 };
	}
	_Properties.AddMap(TEXT("Sample Bytes Map"), FTTcMapValueType::Bytes(BytesMapPairs));

	// -----------------------------------------------------------------
	// Seed representative enums for each supported enum value type.
	// These demonstrate how enums (name-value pairs) are handled in the UI.
	// -----------------------------------------------------------------

	// String enum (enum values are strings)
	TArray<FTTcEnumValueType> StringEnumValues;
	TArray<FString> ColorOptionNames;
	TArray<FString> ColorOptionValues;
	{
		FTTcEnumStringValueType Value1; Value1.Name = TEXT("Red"); Value1.Value = TEXT("red");
		FTTcEnumStringValueType Value2; Value2.Name = TEXT("Green"); Value2.Value = TEXT("green");
		FTTcEnumStringValueType Value3; Value3.Name = TEXT("Blue"); Value3.Value = TEXT("blue");
		FTTcEnumStringValueType Value4; Value4.Name = TEXT("Yellow"); Value4.Value = TEXT("yellow");
		StringEnumValues.Add(FTTcEnumValueType::String(Value1));
		StringEnumValues.Add(FTTcEnumValueType::String(Value2));
		StringEnumValues.Add(FTTcEnumValueType::String(Value3));
		StringEnumValues.Add(FTTcEnumValueType::String(Value4));
		ColorOptionNames.Add(Value1.Name); ColorOptionValues.Add(Value1.Value);
		ColorOptionNames.Add(Value2.Name); ColorOptionValues.Add(Value2.Value);
		ColorOptionNames.Add(Value3.Name); ColorOptionValues.Add(Value3.Value);
		ColorOptionNames.Add(Value4.Name); ColorOptionValues.Add(Value4.Value);
	}
	_Properties.AddEnum(TEXT("Sample Color Enum (String)"), StringEnumValues, ETTcEnumValueTag::String, ColorOptionNames, ColorOptionValues, TEXT("red"));

	// Integer enum (enum values are integers)
	TArray<FTTcEnumValueType> IntegerEnumValues;
	TArray<FString> PriorityOptionNames;
	TArray<FString> PriorityOptionValues;
	{
		FTTcEnumIntegerValueType Value1; Value1.Name = TEXT("Low"); Value1.Value = 0;
		FTTcEnumIntegerValueType Value2; Value2.Name = TEXT("Medium"); Value2.Value = 1;
		FTTcEnumIntegerValueType Value3; Value3.Name = TEXT("High"); Value3.Value = 2;
		FTTcEnumIntegerValueType Value4; Value4.Name = TEXT("Critical"); Value4.Value = 3;
		IntegerEnumValues.Add(FTTcEnumValueType::Integer(Value1));
		IntegerEnumValues.Add(FTTcEnumValueType::Integer(Value2));
		IntegerEnumValues.Add(FTTcEnumValueType::Integer(Value3));
		IntegerEnumValues.Add(FTTcEnumValueType::Integer(Value4));
		PriorityOptionNames.Add(Value1.Name); PriorityOptionValues.Add(FString::FromInt(Value1.Value));
		PriorityOptionNames.Add(Value2.Name); PriorityOptionValues.Add(FString::FromInt(Value2.Value));
		PriorityOptionNames.Add(Value3.Name); PriorityOptionValues.Add(FString::FromInt(Value3.Value));
		PriorityOptionNames.Add(Value4.Name); PriorityOptionValues.Add(FString::FromInt(Value4.Value));
	}
	_Properties.AddEnum(TEXT("Sample Priority Enum (Integer)"), IntegerEnumValues, ETTcEnumValueTag::Integer, PriorityOptionNames, PriorityOptionValues, TEXT("0"));

	// Another string enum example - status values
	TArray<FTTcEnumValueType> StatusEnumValues;
	TArray<FString> StatusOptionNames;
	TArray<FString> StatusOptionValues;
	{
		FTTcEnumStringValueType Value1; Value1.Name = TEXT("Pending"); Value1.Value = TEXT("pending");
		FTTcEnumStringValueType Value2; Value2.Name = TEXT("In Progress"); Value2.Value = TEXT("in_progress");
		FTTcEnumStringValueType Value3; Value3.Name = TEXT("Completed"); Value3.Value = TEXT("completed");
		FTTcEnumStringValueType Value4; Value4.Name = TEXT("Cancelled"); Value4.Value = TEXT("cancelled");
		FTTcEnumStringValueType Value5; Value5.Name = TEXT("On Hold"); Value5.Value = TEXT("on_hold");
		StatusEnumValues.Add(FTTcEnumValueType::String(Value1));
		StatusEnumValues.Add(FTTcEnumValueType::String(Value2));
		StatusEnumValues.Add(FTTcEnumValueType::String(Value3));
		StatusEnumValues.Add(FTTcEnumValueType::String(Value4));
		StatusEnumValues.Add(FTTcEnumValueType::String(Value5));
		StatusOptionNames.Add(Value1.Name); StatusOptionValues.Add(Value1.Value);
		StatusOptionNames.Add(Value2.Name); StatusOptionValues.Add(Value2.Value);
		StatusOptionNames.Add(Value3.Name); StatusOptionValues.Add(Value3.Value);
		StatusOptionNames.Add(Value4.Name); StatusOptionValues.Add(Value4.Value);
		StatusOptionNames.Add(Value5.Name); StatusOptionValues.Add(Value5.Value);
	}
	_Properties.AddEnum(TEXT("Sample Status Enum (String)"), StatusEnumValues, ETTcEnumValueTag::String, StatusOptionNames, StatusOptionValues, TEXT("pending"));

	// Another integer enum example - HTTP status codes
	TArray<FTTcEnumValueType> HttpStatusEnumValues;
	TArray<FString> HttpOptionNames;
	TArray<FString> HttpOptionValues;
	{
		FTTcEnumIntegerValueType Value1; Value1.Name = TEXT("OK"); Value1.Value = 200;
		FTTcEnumIntegerValueType Value2; Value2.Name = TEXT("Created"); Value2.Value = 201;
		FTTcEnumIntegerValueType Value3; Value3.Name = TEXT("Bad Request"); Value3.Value = 400;
		FTTcEnumIntegerValueType Value4; Value4.Name = TEXT("Unauthorized"); Value4.Value = 401;
		FTTcEnumIntegerValueType Value5; Value5.Name = TEXT("Not Found"); Value5.Value = 404;
		FTTcEnumIntegerValueType Value6; Value6.Name = TEXT("Internal Server Error"); Value6.Value = 500;
		HttpStatusEnumValues.Add(FTTcEnumValueType::Integer(Value1));
		HttpStatusEnumValues.Add(FTTcEnumValueType::Integer(Value2));
		HttpStatusEnumValues.Add(FTTcEnumValueType::Integer(Value3));
		HttpStatusEnumValues.Add(FTTcEnumValueType::Integer(Value4));
		HttpStatusEnumValues.Add(FTTcEnumValueType::Integer(Value5));
		HttpStatusEnumValues.Add(FTTcEnumValueType::Integer(Value6));
		HttpOptionNames.Add(Value1.Name); HttpOptionValues.Add(FString::FromInt(Value1.Value));
		HttpOptionNames.Add(Value2.Name); HttpOptionValues.Add(FString::FromInt(Value2.Value));
		HttpOptionNames.Add(Value3.Name); HttpOptionValues.Add(FString::FromInt(Value3.Value));
		HttpOptionNames.Add(Value4.Name); HttpOptionValues.Add(FString::FromInt(Value4.Value));
		HttpOptionNames.Add(Value5.Name); HttpOptionValues.Add(FString::FromInt(Value5.Value));
		HttpOptionNames.Add(Value6.Name); HttpOptionValues.Add(FString::FromInt(Value6.Value));
	}
	_Properties.AddEnum(TEXT("Sample HTTP Status Enum (Integer)"), HttpStatusEnumValues, ETTcEnumValueTag::Integer, HttpOptionNames, HttpOptionValues, TEXT("200"));
}

/**
 * Builds the Slate widget tree.
 * Creates a list view that displays all primitive and array widgets.
 */
TSharedRef<SWidget> UTwinPropertyListWidget::RebuildWidget()
{
	// Clear previous widgets before rebuilding
	_ChildWidgets.Reset();

	// Create the list view with no selection and custom row generation
	_ListView = SNew(SListView<TSharedPtr<SAbstractPropertyWidget>>)
		.ListItemsSource(&_ChildWidgets)
		.SelectionMode(ESelectionMode::None)
		.OnGenerateRow_Lambda([](TSharedPtr<SAbstractPropertyWidget> Item, const TSharedRef<STableViewBase>& OwnerTable)
			{
				// Each row wraps the property widget with standard padding
				return SNew(STableRow<TSharedPtr<SAbstractPropertyWidget>>, OwnerTable)
					.Padding(FMargin(5.f, 2.f))
					[
						Item.ToSharedRef()
					];
			});

	_Widget = _ListView;

	// Populate the list with our seeded properties (editable by default)
	PopulatePropertiesInUi(_Properties, false);

	return _Widget.ToSharedRef();
}

/**
 * Releases Slate resources when the widget is destroyed or hidden.
 */
void UTwinPropertyListWidget::ReleaseSlateResources(bool bReleaseChildren)
{
	// Unsubscribe from Spacetime property updates before releasing resources
	UnsubscribeFromPropertyUpdates();

	Super::ReleaseSlateResources(bReleaseChildren);

	_ListView.Reset();
	_Widget.Reset();
	_ChildWidgets.Reset();
}

/**
 * Clears all properties and widgets from the UI.
 * Resets the internal property holder and removes all child widgets.
 */
void UTwinPropertyListWidget::ClearAll()
{
	// Clear the child widgets array
	_ChildWidgets.Reset();

	// Reset the properties holder to default state
	_Properties = FSTDBTypeHolder();

	// Refresh the list view to reflect the cleared state
	if (_ListView.IsValid())
	{
		_ListView->RequestListRefresh();
	}
}

/**
 * Collects current UI values from all child widgets into a property holder.
 * Array widgets are refreshed before data extraction to capture latest edits.
 * @return Snapshot of all properties as currently displayed in the UI.
 */
FSTDBTypeHolder UTwinPropertyListWidget::GetPropertiesFromUi() const
{
	FSTDBTypeHolder PropertiesLocal;

	for (const TSharedPtr<SAbstractPropertyWidget>& AbstractWidget : _ChildWidgets)
	{
		if (!AbstractWidget.IsValid())
		{
			continue;
		}

		// -------------------------------------------------------
		// Array widgets require a data refresh before extraction
		// because their child items may have been edited.
		// -------------------------------------------------------
		if (AbstractWidget->IsArrayWidget())
		{
			TSharedPtr<SArraySubWidget> ArrayWidget = StaticCastSharedPtr<SArraySubWidget>(AbstractWidget);
			if (!ArrayWidget.IsValid() || !ArrayWidget->IsDataInitialized())
			{
				continue;
			}

			// Pull latest values from sub-widgets into backing data
			ArrayWidget->RefreshDataFromWidgets();

			FTTcArrayValueType ArrayData = ArrayWidget->GetData();
			FString ArrayName = ArrayWidget->GetLabel().ToString();
			PropertiesLocal.AddArray(ArrayName, ArrayData);

			// Debug logging for verification
			LogArrayElements(ArrayData, ArrayName);
			continue;
		}

		// -------------------------------------------------------
		// Map widgets require a data refresh before extraction
		// because their child items may have been edited.
		// -------------------------------------------------------
		if (AbstractWidget->IsMapWidget())
		{
			TSharedPtr<SMapSubWidget> MapWidget = StaticCastSharedPtr<SMapSubWidget>(AbstractWidget);
			if (!MapWidget.IsValid() || !MapWidget->IsDataInitialized())
			{
				continue;
			}

			// Pull latest values from sub-widgets into backing data
			MapWidget->RefreshDataFromWidgets();

			FTTcMapValueType MapData = MapWidget->GetData();
			FString MapName = MapWidget->GetLabel().ToString();
			PropertiesLocal.AddMap(MapName, MapData);
			continue;
		}

		// -------------------------------------------------------
		// Enum widgets: extract the full FSTDBEnumProperty data
		// -------------------------------------------------------
		if (AbstractWidget->IsEnumWidget())
		{
			const SEnumSelectionWidget* EnumWidget = static_cast<const SEnumSelectionWidget*>(AbstractWidget.Get());
			if (EnumWidget)
			{
				// Get the full enum data including selected value
				PropertiesLocal.EnumTypes.Add(EnumWidget->Data());
			}
			continue;
		}

		// -------------------------------------------------------
		// Non-array/map/enum primitives: dispatch by schema type
		// Skip if this is not a recognized primitive type.
		// -------------------------------------------------------
		const ETTcPrimitiveSchemaTypeType WidgetType = AbstractWidget->Type();
		
		// Safety check: if the type is invalid (e.g., default uninitialized value),
		// skip this widget to avoid crashes from corrupted data.
		if (static_cast<uint8>(WidgetType) > static_cast<uint8>(ETTcPrimitiveSchemaTypeType::Uuid))
		{
			continue;
		}

		switch (WidgetType)
		{
		case ETTcPrimitiveSchemaTypeType::Boolean:
		{
			TSharedPtr<SBooleanSubWidget> BoolItem = StaticCastSharedPtr<SBooleanSubWidget>(AbstractWidget);
			if (BoolItem.IsValid())
			{
				PropertiesLocal.AddBool(BoolItem->Name(), BoolItem->Data());
			}
			break;
		}
		case ETTcPrimitiveSchemaTypeType::Byte:
		{
			TSharedPtr<SByteSubWidget> ByteItem = StaticCastSharedPtr<SByteSubWidget>(AbstractWidget);
			if (ByteItem.IsValid())
			{
				PropertiesLocal.AddByte(ByteItem->Name(), ByteItem->Data());
			}
			break;
		}
		case ETTcPrimitiveSchemaTypeType::UnsignedByte:
		{
			TSharedPtr<SUnsignedByteSubWidget> UnsignedByteItem = StaticCastSharedPtr<SUnsignedByteSubWidget>(AbstractWidget);
			if (UnsignedByteItem.IsValid())
			{
				PropertiesLocal.AddUnsignedByte(UnsignedByteItem->Name(), UnsignedByteItem->Data());
			}
			break;
		}
		case ETTcPrimitiveSchemaTypeType::Integer:
		{
			TSharedPtr<SIntegerSubWidget> IntegerItem = StaticCastSharedPtr<SIntegerSubWidget>(AbstractWidget);
			if (IntegerItem.IsValid())
			{
				PropertiesLocal.AddInteger(IntegerItem->Name(), IntegerItem->Data());
			}
			break;
		}
		case ETTcPrimitiveSchemaTypeType::UnsignedInteger:
		{
			TSharedPtr<SUnsignedIntegerSubWidget> UnsignedIntegerItem = StaticCastSharedPtr<SUnsignedIntegerSubWidget>(AbstractWidget);
			if (UnsignedIntegerItem.IsValid())
			{
				PropertiesLocal.AddUnsignedInteger(UnsignedIntegerItem->Name(), UnsignedIntegerItem->Data());
			}
			break;
		}
		case ETTcPrimitiveSchemaTypeType::Double:
		{
			TSharedPtr<SDoubleSubWidget> DoubleItem = StaticCastSharedPtr<SDoubleSubWidget>(AbstractWidget);
			if (DoubleItem.IsValid())
			{
				PropertiesLocal.AddDouble(DoubleItem->Name(), DoubleItem->Data());
			}
			break;
		}
		case ETTcPrimitiveSchemaTypeType::Float:
		{
			TSharedPtr<SFloatSubWidget> FloatItem = StaticCastSharedPtr<SFloatSubWidget>(AbstractWidget);
			if (FloatItem.IsValid())
			{
				PropertiesLocal.AddFloat(FloatItem->Name(), FloatItem->Data());
			}
			break;
		}
		case ETTcPrimitiveSchemaTypeType::Long:
		{
			TSharedPtr<SLongSubWidget> LongItem = StaticCastSharedPtr<SLongSubWidget>(AbstractWidget);
			if (LongItem.IsValid())
			{
				PropertiesLocal.AddLong(LongItem->Name(), LongItem->Data());
			}
			break;
		}
		case ETTcPrimitiveSchemaTypeType::UnsignedLong:
		{
			TSharedPtr<SUnsignedLongSubWidget> UnsignedLongItem = StaticCastSharedPtr<SUnsignedLongSubWidget>(AbstractWidget);
			if (UnsignedLongItem.IsValid())
			{
				PropertiesLocal.AddUnsignedLong(UnsignedLongItem->Name(), UnsignedLongItem->Data());
			}
			break;
		}
		case ETTcPrimitiveSchemaTypeType::Short:
		{
			TSharedPtr<SShortSubWidget> ShortItem = StaticCastSharedPtr<SShortSubWidget>(AbstractWidget);
			if (ShortItem.IsValid())
			{
				PropertiesLocal.AddShort(ShortItem->Name(), ShortItem->Data());
			}
			break;
		}
		case ETTcPrimitiveSchemaTypeType::UnsignedShort:
		{
			TSharedPtr<SUnsignedShortSubWidget> UnsignedShortItem = StaticCastSharedPtr<SUnsignedShortSubWidget>(AbstractWidget);
			if (UnsignedShortItem.IsValid())
			{
				PropertiesLocal.AddUnsignedShort(UnsignedShortItem->Name(), UnsignedShortItem->Data());
			}
			break;
		}
		case ETTcPrimitiveSchemaTypeType::String:
		{
			TSharedPtr<SStringSubWidget> StringItem = StaticCastSharedPtr<SStringSubWidget>(AbstractWidget);
			if (StringItem.IsValid())
			{
				PropertiesLocal.AddString(StringItem->Name(), StringItem->Data());
			}
			break;
		}
		case ETTcPrimitiveSchemaTypeType::DateTime:
		{
			TSharedPtr<SDateTimeSubWidget> DateTimeItem = StaticCastSharedPtr<SDateTimeSubWidget>(AbstractWidget);
			if (DateTimeItem.IsValid())
			{
				PropertiesLocal.AddDateTime(DateTimeItem->Name(), DateTimeItem->Data());
			}
			break;
		}
		case ETTcPrimitiveSchemaTypeType::Date:
		{
			TSharedPtr<SDateSubWidget> DateItem = StaticCastSharedPtr<SDateSubWidget>(AbstractWidget);
			if (DateItem.IsValid())
			{
				PropertiesLocal.AddDate(DateItem->Name(), DateItem->Data());
			}
			break;
		}
		case ETTcPrimitiveSchemaTypeType::Time:
		{
			TSharedPtr<STimeSubWidget> TimeItem = StaticCastSharedPtr<STimeSubWidget>(AbstractWidget);
			if (TimeItem.IsValid())
			{
				PropertiesLocal.AddTime(TimeItem->Name(), TimeItem->Data());
			}
			break;
		}
		case ETTcPrimitiveSchemaTypeType::Decimal:
		{
			TSharedPtr<SDecimalSubWidget> DecimalItem = StaticCastSharedPtr<SDecimalSubWidget>(AbstractWidget);
			if (DecimalItem.IsValid())
			{
				PropertiesLocal.AddDecimal(DecimalItem->Name(), DecimalItem->Data());
			}
			break;
		}
		case ETTcPrimitiveSchemaTypeType::Duration:
		{
			TSharedPtr<SDurationSubWidget> DurationItem = StaticCastSharedPtr<SDurationSubWidget>(AbstractWidget);
			if (DurationItem.IsValid())
			{
				PropertiesLocal.AddDuration(DurationItem->Name(), DurationItem->Data());
			}
			break;
		}
		case ETTcPrimitiveSchemaTypeType::Uuid:
		{
			TSharedPtr<SUuidSubWidget> UuidItem = StaticCastSharedPtr<SUuidSubWidget>(AbstractWidget);
			if (UuidItem.IsValid())
			{
				PropertiesLocal.AddUuid(UuidItem->Name(), UuidItem->Data());
			}
			break;
		}
		case ETTcPrimitiveSchemaTypeType::Bytes:
		{
			TSharedPtr<SBytesSubWidget> BytesItem = StaticCastSharedPtr<SBytesSubWidget>(AbstractWidget);
			if (BytesItem.IsValid())
			{
				PropertiesLocal.AddBytes(BytesItem->Name(), BytesItem->Data());
			}
			break;
		}
		default:
			// Unknown type; skip silently
			break;
		}
	}

	return PropertiesLocal;
}

/**
 * Safely extracts array data and name from an array widget.
 * Logs the extracted elements for debugging purposes.
 * @param ArrayWidget Source widget to extract from.
 * @param OutArrayData Filled with the array's typed data.
 * @param OutArrayName Filled with the array's display name.
 */
void UTwinPropertyListWidget::GetArrayDataSafely(class SArraySubWidget* ArrayWidget, FTTcArrayValueType& OutArrayData, FString& OutArrayName) const
{
	if (!ArrayWidget)
	{
		UE_LOG(LogTemp, Warning, TEXT("GetArrayDataSafely: Array widget is invalid"));
		return;
	}

	OutArrayData = ArrayWidget->GetData();
	OutArrayName = ArrayWidget->GetLabel().ToString();

	// Log for verification
	LogArrayElements(OutArrayData, OutArrayName);
}

/**
 * Logs all elements of an array for debugging.
 * Each element is printed with its index and formatted value.
 * @param ArrayData Array data to log.
 * @param ArrayName Name of the array being logged.
 */
void UTwinPropertyListWidget::LogArrayElements(const FTTcArrayValueType& ArrayData, const FString& ArrayName) const
{
	UE_LOG(LogTemp, Log, TEXT("Array Name: %s, Type: %d"), *ArrayName, static_cast<uint8>(ArrayData.Tag));

	switch (ArrayData.Tag)
	{
	case ETTcArrayValueTag::Boolean:
	{
		const TArray<bool>& BoolArray = ArrayData.GetAsBoolean();
		for (int32 i = 0; i < BoolArray.Num(); ++i)
		{
			UE_LOG(LogTemp, Log, TEXT("  [%d] Boolean: %s"), i, BoolArray[i] ? TEXT("true") : TEXT("false"));
		}
		break;
	}
	case ETTcArrayValueTag::Byte:
	{
		const TArray<int8>& ByteArray = ArrayData.GetAsByte();
		for (int32 i = 0; i < ByteArray.Num(); ++i)
		{
			UE_LOG(LogTemp, Log, TEXT("  [%d] Byte: %d"), i, ByteArray[i]);
		}
		break;
	}
	case ETTcArrayValueTag::UnsignedByte:
	{
		const TArray<uint8>& UByteArray = ArrayData.GetAsUnsignedByte();
		for (int32 i = 0; i < UByteArray.Num(); ++i)
		{
			UE_LOG(LogTemp, Log, TEXT("  [%d] UnsignedByte: %u"), i, UByteArray[i]);
		}
		break;
	}
	case ETTcArrayValueTag::Short:
	{
		const TArray<int16>& ShortArray = ArrayData.GetAsShort();
		for (int32 i = 0; i < ShortArray.Num(); ++i)
		{
			UE_LOG(LogTemp, Log, TEXT("  [%d] Short: %d"), i, ShortArray[i]);
		}
		break;
	}
	case ETTcArrayValueTag::UnsignedShort:
	{
		const TArray<uint16>& UShortArray = ArrayData.GetAsUnsignedShort();
		for (int32 i = 0; i < UShortArray.Num(); ++i)
		{
			UE_LOG(LogTemp, Log, TEXT("  [%d] UnsignedShort: %u"), i, UShortArray[i]);
		}
		break;
	}
	case ETTcArrayValueTag::Integer:
	{
		const TArray<int32>& IntArray = ArrayData.GetAsInteger();
		for (int32 i = 0; i < IntArray.Num(); ++i)
		{
			UE_LOG(LogTemp, Log, TEXT("  [%d] Integer: %d"), i, IntArray[i]);
		}
		break;
	}
	case ETTcArrayValueTag::UnsignedInteger:
	{
		const TArray<uint32>& UIntArray = ArrayData.GetAsUnsignedInteger();
		for (int32 i = 0; i < UIntArray.Num(); ++i)
		{
			UE_LOG(LogTemp, Log, TEXT("  [%d] UnsignedInteger: %u"), i, UIntArray[i]);
		}
		break;
	}
	case ETTcArrayValueTag::Long:
	{
		const TArray<int64>& LongArray = ArrayData.GetAsLong();
		for (int32 i = 0; i < LongArray.Num(); ++i)
		{
			UE_LOG(LogTemp, Log, TEXT("  [%d] Long: %lld"), i, LongArray[i]);
		}
		break;
	}
	case ETTcArrayValueTag::UnsignedLong:
	{
		const TArray<uint64>& ULongArray = ArrayData.GetAsUnsignedLong();
		for (int32 i = 0; i < ULongArray.Num(); ++i)
		{
			UE_LOG(LogTemp, Log, TEXT("  [%d] UnsignedLong: %llu"), i, ULongArray[i]);
		}
		break;
	}
	case ETTcArrayValueTag::Float:
	{
		const TArray<float>& FloatArray = ArrayData.GetAsFloat();
		for (int32 i = 0; i < FloatArray.Num(); ++i)
		{
			UE_LOG(LogTemp, Log, TEXT("  [%d] Float: %f"), i, FloatArray[i]);
		}
		break;
	}
	case ETTcArrayValueTag::Double:
	{
		const TArray<double>& DoubleArray = ArrayData.GetAsDouble();
		for (int32 i = 0; i < DoubleArray.Num(); ++i)
		{
			UE_LOG(LogTemp, Log, TEXT("  [%d] Double: %f"), i, DoubleArray[i]);
		}
		break;
	}
	case ETTcArrayValueTag::String:
	{
		const TArray<FString>& StringArray = ArrayData.GetAsString();
		for (int32 i = 0; i < StringArray.Num(); ++i)
		{
			UE_LOG(LogTemp, Log, TEXT("  [%d] String: %s"), i, *StringArray[i]);
		}
		break;
	}
	case ETTcArrayValueTag::Bytes:
	{
		// Bytes are logged as hex strings for readability
		const TArray<FTTcBytesWrapperType>& BytesArray = ArrayData.GetAsBytes();
		for (int32 i = 0; i < BytesArray.Num(); ++i)
		{
			const TArray<uint8>& Data = BytesArray[i].Data;
			FString Hex;
			Hex.Reserve(Data.Num() * 2);
			for (uint8 Byte : Data)
			{
				Hex.Append(FString::Printf(TEXT("%02X"), Byte));
			}
			UE_LOG(LogTemp, Log, TEXT("  [%d] Bytes: %s"), i, *Hex);
		}
		break;
	}
	case ETTcArrayValueTag::Date:
	{
		const TArray<FSpacetimeDBTimestamp>& DateArray = ArrayData.GetAsDate();
		for (int32 i = 0; i < DateArray.Num(); ++i)
		{
			UE_LOG(LogTemp, Log, TEXT("  [%d] Date: %s"), i, *DateArray[i].ToString());
		}
		break;
	}
	case ETTcArrayValueTag::DateTime:
	{
		const TArray<FSpacetimeDBTimestamp>& DateTimeArray = ArrayData.GetAsDateTime();
		for (int32 i = 0; i < DateTimeArray.Num(); ++i)
		{
			UE_LOG(LogTemp, Log, TEXT("  [%d] DateTime: %s"), i, *DateTimeArray[i].ToString());
		}
		break;
	}
	case ETTcArrayValueTag::Time:
	{
		const TArray<FSpacetimeDBTimestamp>& TimeArray = ArrayData.GetAsTime();
		for (int32 i = 0; i < TimeArray.Num(); ++i)
		{
			UE_LOG(LogTemp, Log, TEXT("  [%d] Time: %s"), i, *TimeArray[i].ToString());
		}
		break;
	}
	case ETTcArrayValueTag::Duration:
	{
		const TArray<FSpacetimeDBTimeDuration>& DurationArray = ArrayData.GetAsDuration();
		for (int32 i = 0; i < DurationArray.Num(); ++i)
		{
			UE_LOG(LogTemp, Log, TEXT("  [%d] Duration: %s"), i, *DurationArray[i].ToString());
		}
		break;
	}
	case ETTcArrayValueTag::Decimal:
	{
		const TArray<FString>& DecimalArray = ArrayData.GetAsDecimal();
		for (int32 i = 0; i < DecimalArray.Num(); ++i)
		{
			UE_LOG(LogTemp, Log, TEXT("  [%d] Decimal: %s"), i, *DecimalArray[i]);
		}
		break;
	}
	case ETTcArrayValueTag::Uuid:
	{
		const TArray<FString>& UuidArray = ArrayData.GetAsUuid();
		for (int32 i = 0; i < UuidArray.Num(); ++i)
		{
			UE_LOG(LogTemp, Log, TEXT("  [%d] UUID: %s"), i, *UuidArray[i]);
		}
		break;
	}
	default:
		UE_LOG(LogTemp, Warning, TEXT("LogArrayElements: Unknown array type %d"), static_cast<uint8>(ArrayData.Tag));
		break;
	}
}

/**
 * Populates the UI list with widgets built from the provided property holder.
 * Clears existing widgets and rebuilds the list to reflect new data.
 * @param InProperties Data source for building widgets.
 * @param InReadOnly If true, all widgets are read-only.
 */
void UTwinPropertyListWidget::PopulatePropertiesInUi(const FSTDBTypeHolder& InProperties, bool InReadOnly)
{
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget::PopulatePropertiesInUi() START - TwinId='%s', InReadOnly=%d"), *TwinId, InReadOnly ? 1 : 0);

	// Clear existing child widgets
	_ChildWidgets.Reset();

	// Cache the properties for later retrieval
	_Properties = InProperties;

	// -----------------------------------------
	// Primitive properties: create typed widgets
	// -----------------------------------------

	for (const auto& Property : InProperties.GetBoolProperties())
	{
		ADD_PROPERTY_WIDGET(
			SNew(SBooleanSubWidget)
			.Type(Property.Type)
			.Data(Property.Data)
			.Name(Property.Name)
			.ReadOnly(InReadOnly)
		);
	}

	for (const auto& Property : InProperties.GetIntegerProperties())
	{
		ADD_PROPERTY_WIDGET(
			SNew(SIntegerSubWidget)
			.Type(Property.Type)
			.Data(Property.Data)
			.Name(Property.Name)
			.ReadOnly(InReadOnly)
		);
	}

	for (const auto& Property : InProperties.GetUnsignedIntegerProperties())
	{
		ADD_PROPERTY_WIDGET(
			SNew(SUnsignedIntegerSubWidget)
			.Type(Property.Type)
			.Data(Property.Data)
			.Name(Property.Name)
			.ReadOnly(InReadOnly)
		);
	}

	for (const auto& Property : InProperties.GetDoubleProperties())
	{
		ADD_PROPERTY_WIDGET(
			SNew(SDoubleSubWidget)
			.Type(Property.Type)
			.Data(Property.Data)
			.Name(Property.Name)
			.ReadOnly(InReadOnly)
		);
	}

	for (const auto& Property : InProperties.GetFloatProperties())
	{
		ADD_PROPERTY_WIDGET(
			SNew(SFloatSubWidget)
			.Type(Property.Type)
			.Data(Property.Data)
			.Name(Property.Name)
			.ReadOnly(InReadOnly)
		);
	}

	for (const auto& Property : InProperties.GetLongProperties())
	{
		ADD_PROPERTY_WIDGET(
			SNew(SLongSubWidget)
			.Type(Property.Type)
			.Data(Property.Data)
			.Name(Property.Name)
			.ReadOnly(InReadOnly)
		);
	}

	for (const auto& Property : InProperties.GetUnsignedLongProperties())
	{
		ADD_PROPERTY_WIDGET(
			SNew(SUnsignedLongSubWidget)
			.Type(Property.Type)
			.Data(Property.Data)
			.Name(Property.Name)
			.ReadOnly(InReadOnly)
		);
	}

	for (const auto& Property : InProperties.GetShortProperties())
	{
		ADD_PROPERTY_WIDGET(
			SNew(SShortSubWidget)
			.Type(Property.Type)
			.Data(Property.Data)
			.Name(Property.Name)
			.ReadOnly(InReadOnly)
		);
	}

	for (const auto& Property : InProperties.GetUnsignedShortProperties())
	{
		ADD_PROPERTY_WIDGET(
			SNew(SUnsignedShortSubWidget)
			.Type(Property.Type)
			.Data(Property.Data)
			.Name(Property.Name)
			.ReadOnly(InReadOnly)
		);
	}

	for (const auto& Property : InProperties.GetByteProperties())
	{
		ADD_PROPERTY_WIDGET(
			SNew(SByteSubWidget)
			.Type(Property.Type)
			.Data(Property.Data)
			.Name(Property.Name)
			.ReadOnly(InReadOnly)
		);
	}

	for (const auto& Property : InProperties.GetUnsignedByteProperties())
	{
		ADD_PROPERTY_WIDGET(
			SNew(SUnsignedByteSubWidget)
			.Type(Property.Type)
			.Data(Property.Data)
			.Name(Property.Name)
			.ReadOnly(InReadOnly)
		);
	}

	for (const auto& Property : InProperties.GetStringProperties())
	{
		ADD_PROPERTY_WIDGET(
			SNew(SStringSubWidget)
			.Type(Property.Type)
			.Data(Property.Data)
			.Name(Property.Name)
			.ReadOnly(InReadOnly)
		);
	}

	for (const auto& Property : InProperties.GetDateTimeProperties())
	{
		ADD_PROPERTY_WIDGET(
			SNew(SDateTimeSubWidget)
			.Type(Property.Type)
			.Data(Property.Data)
			.Name(Property.Name)
			.ReadOnly(InReadOnly)
		);
	}

	for (const auto& Property : InProperties.GetDateProperties())
	{
		ADD_PROPERTY_WIDGET(
			SNew(SDateSubWidget)
			.Type(Property.Type)
			.Data(Property.Data)
			.Name(Property.Name)
			.ReadOnly(InReadOnly)
		);
	}

	for (const auto& Property : InProperties.GetTimeProperties())
	{
		ADD_PROPERTY_WIDGET(
			SNew(STimeSubWidget)
			.Type(Property.Type)
			.Data(Property.Data)
			.Name(Property.Name)
			.ReadOnly(InReadOnly)
		);
	}

	for (const auto& Property : InProperties.GetDecimalProperties())
	{
		ADD_PROPERTY_WIDGET(
			SNew(SDecimalSubWidget)
			.Type(Property.Type)
			.Data(Property.Data)
			.Name(Property.Name)
			.ReadOnly(InReadOnly)
		);
	}

	for (const auto& Property : InProperties.GetDurationProperties())
	{
		ADD_PROPERTY_WIDGET(
			SNew(SDurationSubWidget)
			.Type(Property.Type)
			.Data(Property.Data)
			.Name(Property.Name)
			.ReadOnly(InReadOnly)
		);
	}

	for (const auto& Property : InProperties.GetUuidProperties())
	{
		ADD_PROPERTY_WIDGET(
			SNew(SUuidSubWidget)
			.Type(Property.Type)
			.Data(Property.Data)
			.Name(Property.Name)
			.ReadOnly(InReadOnly)
		);
	}

	for (const auto& Property : InProperties.GetBytesProperties())
	{
		ADD_PROPERTY_WIDGET(
			SNew(SBytesSubWidget)
			.Type(Property.Type)
			.Data(Property.Data)
			.Name(Property.Name)
			.ReadOnly(InReadOnly)
		);
	}

	// -----------------------------------------
	// Array properties: create expandable array widgets
	// -----------------------------------------
	for (const auto& ArrayProperty : InProperties.GetArrayProperties())
	{
		TSharedPtr<SArraySubWidget> ArrayWidget = SNew(SArraySubWidget)
			.bReadOnly(InReadOnly)
			.Label(FText::FromString(ArrayProperty.Name));

		// Populate widget with array data
		ArrayWidget->SetData(ArrayProperty.Data);

		// Bind array entry commit handler (only for editable widgets)
		if (!InReadOnly)
		{
			ArrayWidget->SetOnArrayEntryCommitted(FOnArrayEntryCommitted::CreateUObject(
				this, &UTwinPropertyListWidget::HandleChildArrayCommitted));
		}

		// Cast to base class for storage in _ChildWidgets
		_ChildWidgets.Add(StaticCastSharedPtr<SAbstractPropertyWidget>(ArrayWidget));
	}

	// -----------------------------------------
	// Map properties: create expandable map widgets
	// -----------------------------------------
	for (const auto& MapProperty : InProperties.GetMapProperties())
	{
		TSharedPtr<SMapSubWidget> MapWidget = SNew(SMapSubWidget)
			.bReadOnly(InReadOnly)
			.Label(FText::FromString(MapProperty.Name));

		// Populate widget with map data
		MapWidget->SetData(MapProperty.Data);

		// Bind map entry commit handler (only for editable widgets)
		if (!InReadOnly)
		{
			MapWidget->SetOnMapEntryCommitted(FOnMapEntryCommitted::CreateUObject(
				this, &UTwinPropertyListWidget::HandleChildMapCommitted));
		}

		// Cast to base class for storage in _ChildWidgets
		_ChildWidgets.Add(StaticCastSharedPtr<SAbstractPropertyWidget>(MapWidget));
	}

	// -----------------------------------------
	// Enum properties: create dropdown selection widgets
	// -----------------------------------------
	for (const auto& EnumProperty : InProperties.GetEnumProperties())
	{
		TSharedPtr<SEnumSelectionWidget> EnumWidget = SNew(SEnumSelectionWidget)
			.Name(EnumProperty.Name)
			.ReadOnly(InReadOnly)
			.Data(EnumProperty);

		// Bind selection change handler (only for editable widgets)
		if (!InReadOnly)
		{
			EnumWidget->SetOnSelectionChanged(FOnEnumSelectionChanged::CreateUObject(
				this, &UTwinPropertyListWidget::HandleChildEnumSelectionChanged));
		}

		// Cast to base class for storage in _ChildWidgets
		_ChildWidgets.Add(StaticCastSharedPtr<SAbstractPropertyWidget>(EnumWidget));
	}

	// Refresh the list view to reflect new widgets
	if (_ListView.IsValid())
	{
		_ListView->RequestListRefresh();
	}

	// Subscribe to Spacetime property updates for real-time sync
	// Only subscribes if TwinId is set (existing twin)
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget::PopulatePropertiesInUi() end - TwinId='%s', calling SubscribeToPropertyUpdates if not empty"), *TwinId);
	if (!TwinId.IsEmpty())
	{
		SubscribeToPropertyUpdates();
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("TwinPropertyListWidget: TwinId is empty, skipping subscription"));
	}
}

/**
 * Handles property value commits from child widgets.
 * Sends the update to Spacetime and broadcasts OnPropertyCommitted delegate.
 */
void UTwinPropertyListWidget::HandleChildPropertyCommitted(const FString& PropertyName, ETTcPrimitiveSchemaTypeType Type, const FString& StringValue)
{
	UE_LOG(LogTemp, Warning, TEXT(">>> HandleChildPropertyCommitted CALLED - Property='%s', Type=%d, Value='%s', TwinId='%s', ConnectionName='%s', bIsNewTwin=%s"),
		*PropertyName, static_cast<int32>(Type), *StringValue, *TwinId, *ConnectionName, bIsNewTwin ? TEXT("true") : TEXT("false"));

	// Skip Spacetime update for new twins (they don't exist in database yet)
	if (bIsNewTwin)
	{
		UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Skipping property commit for new twin (not in Spacetime yet) - Property: '%s'"), *PropertyName);
		OnPropertyCommitted.Broadcast(PropertyName, Type, StringValue);
		return;
	}

	if (TwinId.IsEmpty() || ConnectionName.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("TwinPropertyListWidget: Cannot commit property '%s' - TwinId or ConnectionName not set"), *PropertyName);
		return;
	}

	bool bSuccess = false;

	// Call appropriate Spacetime reducer based on property type
	switch (Type)
	{
	case ETTcPrimitiveSchemaTypeType::String:
		bSuccess = USTDBFunctionLibrary::UpdateTwinPropertyString(TwinId, PropertyName, StringValue, ConnectionName);
		break;

	case ETTcPrimitiveSchemaTypeType::Integer:
		bSuccess = USTDBFunctionLibrary::UpdateTwinPropertyInteger(TwinId, PropertyName, FCString::Atoi(*StringValue), ConnectionName);
		break;

	case ETTcPrimitiveSchemaTypeType::Double:
		bSuccess = USTDBFunctionLibrary::UpdateTwinPropertyDouble(TwinId, PropertyName, FCString::Atod(*StringValue), ConnectionName);
		break;

	case ETTcPrimitiveSchemaTypeType::Float:
		bSuccess = USTDBFunctionLibrary::UpdateTwinPropertyFloat(TwinId, PropertyName, FCString::Atof(*StringValue), ConnectionName);
		break;

	case ETTcPrimitiveSchemaTypeType::Boolean:
		{
			const bool bValue = StringValue.Equals(TEXT("true"), ESearchCase::IgnoreCase);
			bSuccess = USTDBFunctionLibrary::UpdateTwinPropertyBoolean(TwinId, PropertyName, bValue, ConnectionName);
		}
		break;

	case ETTcPrimitiveSchemaTypeType::DateTime:
		bSuccess = USTDBFunctionLibrary::UpdateTwinPropertyDateTime(TwinId, PropertyName, StringValue, ConnectionName);
		break;

	case ETTcPrimitiveSchemaTypeType::Date:
		bSuccess = USTDBFunctionLibrary::UpdateTwinPropertyDate(TwinId, PropertyName, StringValue, ConnectionName);
		break;

	case ETTcPrimitiveSchemaTypeType::Time:
		bSuccess = USTDBFunctionLibrary::UpdateTwinPropertyTime(TwinId, PropertyName, StringValue, ConnectionName);
		break;

	case ETTcPrimitiveSchemaTypeType::Duration:
		bSuccess = USTDBFunctionLibrary::UpdateTwinPropertyDuration(TwinId, PropertyName, StringValue, ConnectionName);
		break;

	case ETTcPrimitiveSchemaTypeType::Byte:
		bSuccess = USTDBFunctionLibrary::UpdateTwinPropertyByte(TwinId, PropertyName, FCString::Atoi(*StringValue), ConnectionName);
		break;

	case ETTcPrimitiveSchemaTypeType::Bytes:
		bSuccess = USTDBFunctionLibrary::UpdateTwinPropertyBytes(TwinId, PropertyName, StringValue, ConnectionName);
		break;

	case ETTcPrimitiveSchemaTypeType::Uuid:
		bSuccess = USTDBFunctionLibrary::UpdateTwinPropertyUuid(TwinId, PropertyName, StringValue, ConnectionName);
		break;

	// For types without direct Spacetime functions, log and skip for now
	case ETTcPrimitiveSchemaTypeType::Long:
	case ETTcPrimitiveSchemaTypeType::Short:
	case ETTcPrimitiveSchemaTypeType::UnsignedInteger:
	case ETTcPrimitiveSchemaTypeType::UnsignedLong:
	case ETTcPrimitiveSchemaTypeType::UnsignedShort:
	case ETTcPrimitiveSchemaTypeType::UnsignedByte:
	case ETTcPrimitiveSchemaTypeType::Decimal:
		UE_LOG(LogTemp, Warning, TEXT("TwinPropertyListWidget: Property type '%d' not yet supported for Spacetime update. Property: '%s', Value: '%s'"),
			static_cast<int32>(Type), *PropertyName, *StringValue);
		break;

	default:
		UE_LOG(LogTemp, Warning, TEXT("TwinPropertyListWidget: Unknown property type '%d' for property '%s'"),
			static_cast<int32>(Type), *PropertyName);
		break;
	}

	if (bSuccess)
	{
		UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Property '%s' updated in Spacetime for twin '%s'. Value: '%s'"), *PropertyName, *TwinId, *StringValue);
	}

	// Broadcast delegate regardless of Spacetime success (for UI feedback)
	OnPropertyCommitted.Broadcast(PropertyName, Type, StringValue);
}

/**
 * Handles map entry commits from map widgets.
 * Sends the complete map data update to Spacetime.
 */
void UTwinPropertyListWidget::HandleChildMapCommitted(const FString& PropertyName, const FTTcMapValueType& MapData)
{
	// Skip Spacetime update for new twins (they don't exist in database yet)
	if (bIsNewTwin)
	{
		UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Skipping map property commit for new twin (not in Spacetime yet) - Property: '%s'"), *PropertyName);
		return;
	}

	if (TwinId.IsEmpty() || ConnectionName.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("TwinPropertyListWidget: Cannot commit map property '%s' - TwinId or ConnectionName not set"), *PropertyName);
		return;
	}

	// Update the complex property in Spacetime
	bool bSuccess = USTDBFunctionLibrary::UpdateTwinPropertyMap(TwinId, PropertyName, MapData, ConnectionName);

	if (bSuccess)
	{
		UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Map property '%s' updated in Spacetime for twin '%s'"), *PropertyName, *TwinId);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("TwinPropertyListWidget: Failed to update map property '%s' in Spacetime for twin '%s'"), *PropertyName, *TwinId);
	}
}

/**
 * Handles array entry commits from array widgets.
 * Sends the complete array data update to Spacetime.
 */
void UTwinPropertyListWidget::HandleChildArrayCommitted(const FString& PropertyName, const FTTcArrayValueType& ArrayData)
{
	// Skip Spacetime update for new twins (they don't exist in database yet)
	if (bIsNewTwin)
	{
		UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Skipping array property commit for new twin (not in Spacetime yet) - Property: '%s'"), *PropertyName);
		return;
	}

	if (TwinId.IsEmpty() || ConnectionName.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("TwinPropertyListWidget: Cannot commit array property '%s' - TwinId or ConnectionName not set"), *PropertyName);
		return;
	}

	// Update the complex property in Spacetime
	bool bSuccess = USTDBFunctionLibrary::UpdateTwinPropertyArray(TwinId, PropertyName, ArrayData, ConnectionName);

	if (bSuccess)
	{
		UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Array property '%s' updated in Spacetime for twin '%s'"), *PropertyName, *TwinId);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("TwinPropertyListWidget: Failed to update array property '%s' in Spacetime for twin '%s'"), *PropertyName, *TwinId);
	}
}

/**
 * Handles enum selection changes from dropdown widgets.
 * Sends the selected enum value to Spacetime.
 */
void UTwinPropertyListWidget::HandleChildEnumSelectionChanged(const FString& PropertyName, const FString& SelectedValue)
{
	// Skip Spacetime update for new twins (they don't exist in database yet)
	if (bIsNewTwin)
	{
		UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Skipping enum property commit for new twin (not in Spacetime yet) - Property: '%s'"), *PropertyName);
		return;
	}

	if (TwinId.IsEmpty() || ConnectionName.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("TwinPropertyListWidget: Cannot commit enum property '%s' - TwinId or ConnectionName not set"), *PropertyName);
		return;
	}

	// Create enum value from the selected string value
	// Note: We default to String type since that's the most common case
	FTTcEnumStringValueType StringEnumValue;
	StringEnumValue.Name = SelectedValue; // Use value as name for simplicity
	StringEnumValue.Value = SelectedValue;
	FTTcEnumValueType EnumValue = FTTcEnumValueType::String(StringEnumValue);

	// Update the complex property in Spacetime
	bool bSuccess = USTDBFunctionLibrary::UpdateTwinPropertyEnum(TwinId, PropertyName, EnumValue, ConnectionName);

	if (bSuccess)
	{
		UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Enum property '%s' updated to '%s' in Spacetime for twin '%s'"), *PropertyName, *SelectedValue, *TwinId);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("TwinPropertyListWidget: Failed to update enum property '%s' in Spacetime for twin '%s'"), *PropertyName, *TwinId);
	}
}

/**
 * Legacy handler for enum entry commits from SEnumSubWidget.
 * Kept for backwards compatibility but no longer used by default.
 */
void UTwinPropertyListWidget::HandleChildEnumCommitted(const FString& PropertyName, const TArray<FTTcEnumValueType>& EnumData)
{
	// Skip Spacetime update for new twins (they don't exist in database yet)
	if (bIsNewTwin)
	{
		UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Skipping enum property commit for new twin (not in Spacetime yet) - Property: '%s'"), *PropertyName);
		return;
	}

	if (TwinId.IsEmpty() || ConnectionName.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("TwinPropertyListWidget: Cannot commit enum property '%s' - TwinId or ConnectionName not set"), *PropertyName);
		return;
	}

	if (EnumData.Num() == 0)
	{
		UE_LOG(LogTemp, Warning, TEXT("TwinPropertyListWidget: Enum property '%s' has no entries to commit"), *PropertyName);
		return;
	}

	// Use the first enum entry as the selected value
	const FTTcEnumValueType& SelectedValue = EnumData[0];

	// Update the complex property in Spacetime
	bool bSuccess = USTDBFunctionLibrary::UpdateTwinPropertyEnum(TwinId, PropertyName, SelectedValue, ConnectionName);

	if (bSuccess)
	{
		UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Enum property '%s' updated in Spacetime for twin '%s'"), *PropertyName, *TwinId);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("TwinPropertyListWidget: Failed to update enum property '%s' in Spacetime for twin '%s'"), *PropertyName, *TwinId);
	}
}

// ====== Spacetime Property Table Subscription ======

void UTwinPropertyListWidget::SubscribeToPropertyUpdates()
{
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget::SubscribeToPropertyUpdates() called - TwinId='%s', bSubscribedToPropertyUpdates=%d"), *TwinId, bSubscribedToPropertyUpdates ? 1 : 0);

	if (TwinId.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("TwinPropertyListWidget: Cannot subscribe - TwinId not set"));
		return;
	}

	// Get the connection manager to access the database
	USTDBConnectionManager* ConnectionManager = GEngine ? GEngine->GetEngineSubsystem<USTDBConnectionManager>() : nullptr;
	if (!ConnectionManager)
	{
		UE_LOG(LogTemp, Warning, TEXT("TwinPropertyListWidget: Cannot subscribe - ConnectionManager not found"));
		return;
	}

	FString EffectiveConnectionName = ConnectionName;
	if (EffectiveConnectionName.IsEmpty())
	{
		EffectiveConnectionName = TEXT("mainconnection");
	}

	UTTcDbConnection* Conn = ConnectionManager->GetCoreConnection(EffectiveConnectionName);

	// The core connection object is replaced on EndSession/reconnect, which silently
	// stops delegates bound to the old one: rebind whenever it changed.
	if (bSubscribedToPropertyUpdates)
	{
		if (BoundConnection.Get() == Conn)
		{
			UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Already subscribed, skipping"));
			return; // Already subscribed
		}
		UnsubscribeFromPropertyUpdates();
	}

	// Session ready also fires after every reconnect, so an open panel resubscribes there.
	if (UTurboTwinSubsystem* TTSubsystem = GEngine->GetEngineSubsystem<UTurboTwinSubsystem>())
	{
		TTSubsystem->OnSessionReady.AddUniqueDynamic(this, &UTwinPropertyListWidget::HandleSessionReady);
	}

	if (!Conn || !Conn->Db)
	{
		UE_LOG(LogTemp, Warning, TEXT("TwinPropertyListWidget: Cannot subscribe - Database connection not available"));
		return;
	}

	// Bind to property table OnUpdate AND OnInsert delegates
	// NOTE: Initial subscription data arrives via OnInsert, not OnUpdate, so we need both
	if (Conn->Db->PrimitivePropertyString)
	{
		Conn->Db->PrimitivePropertyString->OnUpdate.AddDynamic(this, &UTwinPropertyListWidget::OnTableStringPropertyUpdate);
		Conn->Db->PrimitivePropertyString->OnInsert.AddDynamic(this, &UTwinPropertyListWidget::HandleStringPropertyInsert);
	}
	if (Conn->Db->PrimitivePropertyInteger)
	{
		Conn->Db->PrimitivePropertyInteger->OnUpdate.AddDynamic(this, &UTwinPropertyListWidget::OnTableIntegerPropertyUpdate);
		Conn->Db->PrimitivePropertyInteger->OnInsert.AddDynamic(this, &UTwinPropertyListWidget::HandleIntegerPropertyInsert);
	}
	if (Conn->Db->PrimitivePropertyDouble)
	{
		Conn->Db->PrimitivePropertyDouble->OnUpdate.AddDynamic(this, &UTwinPropertyListWidget::OnTableDoublePropertyUpdate);
		Conn->Db->PrimitivePropertyDouble->OnInsert.AddDynamic(this, &UTwinPropertyListWidget::HandleDoublePropertyInsert);
	}
	if (Conn->Db->PrimitivePropertyFloat)
	{
		Conn->Db->PrimitivePropertyFloat->OnUpdate.AddDynamic(this, &UTwinPropertyListWidget::OnTableFloatPropertyUpdate);
		Conn->Db->PrimitivePropertyFloat->OnInsert.AddDynamic(this, &UTwinPropertyListWidget::HandleFloatPropertyInsert);
	}
	if (Conn->Db->PrimitivePropertyBool)
	{
		Conn->Db->PrimitivePropertyBool->OnUpdate.AddDynamic(this, &UTwinPropertyListWidget::OnTableBoolPropertyUpdate);
		Conn->Db->PrimitivePropertyBool->OnInsert.AddDynamic(this, &UTwinPropertyListWidget::HandleBoolPropertyInsert);
	}
	if (Conn->Db->PrimitivePropertyLong)
	{
		Conn->Db->PrimitivePropertyLong->OnUpdate.AddDynamic(this, &UTwinPropertyListWidget::OnTableLongPropertyUpdate);
		Conn->Db->PrimitivePropertyLong->OnInsert.AddDynamic(this, &UTwinPropertyListWidget::HandleLongPropertyInsert);
	}
	if (Conn->Db->PrimitivePropertyShort)
	{
		Conn->Db->PrimitivePropertyShort->OnUpdate.AddDynamic(this, &UTwinPropertyListWidget::OnTableShortPropertyUpdate);
		Conn->Db->PrimitivePropertyShort->OnInsert.AddDynamic(this, &UTwinPropertyListWidget::HandleShortPropertyInsert);
	}
	if (Conn->Db->PrimitivePropertyByte)
	{
		Conn->Db->PrimitivePropertyByte->OnUpdate.AddDynamic(this, &UTwinPropertyListWidget::OnTableBytePropertyUpdate);
		Conn->Db->PrimitivePropertyByte->OnInsert.AddDynamic(this, &UTwinPropertyListWidget::HandleBytePropertyInsert);
	}
	if (Conn->Db->PrimitivePropertyUnsignedInteger)
	{
		Conn->Db->PrimitivePropertyUnsignedInteger->OnUpdate.AddDynamic(this, &UTwinPropertyListWidget::OnTableUnsignedIntegerPropertyUpdate);
		Conn->Db->PrimitivePropertyUnsignedInteger->OnInsert.AddDynamic(this, &UTwinPropertyListWidget::HandleUnsignedIntegerPropertyInsert);
	}
	if (Conn->Db->PrimitivePropertyUnsignedLong)
	{
		Conn->Db->PrimitivePropertyUnsignedLong->OnUpdate.AddDynamic(this, &UTwinPropertyListWidget::OnTableUnsignedLongPropertyUpdate);
		Conn->Db->PrimitivePropertyUnsignedLong->OnInsert.AddDynamic(this, &UTwinPropertyListWidget::HandleUnsignedLongPropertyInsert);
	}
	if (Conn->Db->PrimitivePropertyUnsignedShort)
	{
		Conn->Db->PrimitivePropertyUnsignedShort->OnUpdate.AddDynamic(this, &UTwinPropertyListWidget::OnTableUnsignedShortPropertyUpdate);
		Conn->Db->PrimitivePropertyUnsignedShort->OnInsert.AddDynamic(this, &UTwinPropertyListWidget::HandleUnsignedShortPropertyInsert);
	}
	if (Conn->Db->PrimitivePropertyUnsignedByte)
	{
		Conn->Db->PrimitivePropertyUnsignedByte->OnUpdate.AddDynamic(this, &UTwinPropertyListWidget::OnTableUnsignedBytePropertyUpdate);
		Conn->Db->PrimitivePropertyUnsignedByte->OnInsert.AddDynamic(this, &UTwinPropertyListWidget::HandleUnsignedBytePropertyInsert);
	}
	if (Conn->Db->PrimitivePropertyDateTime)
	{
		Conn->Db->PrimitivePropertyDateTime->OnUpdate.AddDynamic(this, &UTwinPropertyListWidget::OnTableDateTimePropertyUpdate);
		Conn->Db->PrimitivePropertyDateTime->OnInsert.AddDynamic(this, &UTwinPropertyListWidget::HandleDateTimePropertyInsert);
	}
	if (Conn->Db->PrimitivePropertyDate)
	{
		Conn->Db->PrimitivePropertyDate->OnUpdate.AddDynamic(this, &UTwinPropertyListWidget::OnTableDatePropertyUpdate);
		Conn->Db->PrimitivePropertyDate->OnInsert.AddDynamic(this, &UTwinPropertyListWidget::HandleDatePropertyInsert);
	}
	if (Conn->Db->PrimitivePropertyTime)
	{
		Conn->Db->PrimitivePropertyTime->OnUpdate.AddDynamic(this, &UTwinPropertyListWidget::OnTableTimePropertyUpdate);
		Conn->Db->PrimitivePropertyTime->OnInsert.AddDynamic(this, &UTwinPropertyListWidget::HandleTimePropertyInsert);
	}
	if (Conn->Db->PrimitivePropertyDuration)
	{
		Conn->Db->PrimitivePropertyDuration->OnUpdate.AddDynamic(this, &UTwinPropertyListWidget::OnTableDurationPropertyUpdate);
		Conn->Db->PrimitivePropertyDuration->OnInsert.AddDynamic(this, &UTwinPropertyListWidget::HandleDurationPropertyInsert);
	}
	if (Conn->Db->PrimitivePropertyDecimal)
	{
		Conn->Db->PrimitivePropertyDecimal->OnUpdate.AddDynamic(this, &UTwinPropertyListWidget::OnTableDecimalPropertyUpdate);
		Conn->Db->PrimitivePropertyDecimal->OnInsert.AddDynamic(this, &UTwinPropertyListWidget::HandleDecimalPropertyInsert);
	}
	if (Conn->Db->PrimitivePropertyUuid)
	{
		Conn->Db->PrimitivePropertyUuid->OnUpdate.AddDynamic(this, &UTwinPropertyListWidget::OnTableUuidPropertyUpdate);
		Conn->Db->PrimitivePropertyUuid->OnInsert.AddDynamic(this, &UTwinPropertyListWidget::HandleUuidPropertyInsert);
	}
	if (Conn->Db->PrimitivePropertyBytes)
	{
		Conn->Db->PrimitivePropertyBytes->OnUpdate.AddDynamic(this, &UTwinPropertyListWidget::OnTableBytesPropertyUpdate);
		Conn->Db->PrimitivePropertyBytes->OnInsert.AddDynamic(this, &UTwinPropertyListWidget::HandleBytesPropertyInsert);
	}
	if (Conn->Db->ComplexProperty)
	{
		// NOTE: The Rust reducer does DELETE + INSERT (not UPDATE), so we must bind to OnInsert
		Conn->Db->ComplexProperty->OnInsert.AddDynamic(this, &UTwinPropertyListWidget::HandleComplexPropertyInsert);
		Conn->Db->ComplexProperty->OnUpdate.AddDynamic(this, &UTwinPropertyListWidget::HandleComplexPropertyUpdate);
		bool bIsBound = Conn->Db->ComplexProperty->OnInsert.IsBound();
		UE_LOG(LogTemp, Warning, TEXT("TwinPropertyListWidget: Subscribed to ComplexProperty.OnInsert delegate - IsBound=%d, this=%p, Conn=%p, Table=%p"),
			bIsBound ? 1 : 0, this, Conn, Conn->Db->ComplexProperty);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("TwinPropertyListWidget: ComplexProperty table not available for subscription"));
	}

	// Create Spacetime subscription query for complex_property table
	// This ensures the Spacetime client receives updates for this twin's complex properties
	TArray<FString> SubscriptionQueries;
	SubscriptionQueries.Add(FString::Printf(TEXT("SELECT * FROM complex_property WHERE twin_id = '%s'"), *TwinId));

	FTTcOnSubscriptionError ErrorDelegate;
	ErrorDelegate.BindDynamic(this, &UTwinPropertyListWidget::HandleSubscriptionError);

	ComplexPropertySubscriptionHandle = Conn->SubscriptionBuilder()
		->OnError(ErrorDelegate)
		->Subscribe(SubscriptionQueries);
	if (ComplexPropertySubscriptionHandle)
	{
		UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Created Spacetime subscription for complex_property WHERE twin_id='%s'"), *TwinId);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("TwinPropertyListWidget: Failed to create Spacetime subscription for complex_property"));
	}

	bSubscribedToPropertyUpdates = true;
	BoundConnection = Conn;
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Subscribed to property updates for TwinId: %s"), *TwinId);
}

void UTwinPropertyListWidget::HandleSessionReady(const FString& InConnectionName)
{
	SubscribeToPropertyUpdates();
}

void UTwinPropertyListWidget::UnsubscribeFromPropertyUpdates()
{
	if (UTurboTwinSubsystem* TTSubsystem = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr)
	{
		TTSubsystem->OnSessionReady.RemoveDynamic(this, &UTwinPropertyListWidget::HandleSessionReady);
	}

	if (!bSubscribedToPropertyUpdates)
	{
		return; // Not subscribed
	}

	// Unbind from the connection we bound to, which may no longer be the current one
	UTTcDbConnection* Conn = BoundConnection.Get();
	BoundConnection.Reset();
	if (Conn && Conn->Db)
	{
		// Unbind from property table OnUpdate AND OnInsert delegates
		if (Conn->Db->PrimitivePropertyString)
		{
			Conn->Db->PrimitivePropertyString->OnUpdate.RemoveDynamic(this, &UTwinPropertyListWidget::OnTableStringPropertyUpdate);
			Conn->Db->PrimitivePropertyString->OnInsert.RemoveDynamic(this, &UTwinPropertyListWidget::HandleStringPropertyInsert);
		}
		if (Conn->Db->PrimitivePropertyInteger)
		{
			Conn->Db->PrimitivePropertyInteger->OnUpdate.RemoveDynamic(this, &UTwinPropertyListWidget::OnTableIntegerPropertyUpdate);
			Conn->Db->PrimitivePropertyInteger->OnInsert.RemoveDynamic(this, &UTwinPropertyListWidget::HandleIntegerPropertyInsert);
		}
		if (Conn->Db->PrimitivePropertyDouble)
		{
			Conn->Db->PrimitivePropertyDouble->OnUpdate.RemoveDynamic(this, &UTwinPropertyListWidget::OnTableDoublePropertyUpdate);
			Conn->Db->PrimitivePropertyDouble->OnInsert.RemoveDynamic(this, &UTwinPropertyListWidget::HandleDoublePropertyInsert);
		}
		if (Conn->Db->PrimitivePropertyFloat)
		{
			Conn->Db->PrimitivePropertyFloat->OnUpdate.RemoveDynamic(this, &UTwinPropertyListWidget::OnTableFloatPropertyUpdate);
			Conn->Db->PrimitivePropertyFloat->OnInsert.RemoveDynamic(this, &UTwinPropertyListWidget::HandleFloatPropertyInsert);
		}
		if (Conn->Db->PrimitivePropertyBool)
		{
			Conn->Db->PrimitivePropertyBool->OnUpdate.RemoveDynamic(this, &UTwinPropertyListWidget::OnTableBoolPropertyUpdate);
			Conn->Db->PrimitivePropertyBool->OnInsert.RemoveDynamic(this, &UTwinPropertyListWidget::HandleBoolPropertyInsert);
		}
		if (Conn->Db->PrimitivePropertyLong)
		{
			Conn->Db->PrimitivePropertyLong->OnUpdate.RemoveDynamic(this, &UTwinPropertyListWidget::OnTableLongPropertyUpdate);
			Conn->Db->PrimitivePropertyLong->OnInsert.RemoveDynamic(this, &UTwinPropertyListWidget::HandleLongPropertyInsert);
		}
		if (Conn->Db->PrimitivePropertyShort)
		{
			Conn->Db->PrimitivePropertyShort->OnUpdate.RemoveDynamic(this, &UTwinPropertyListWidget::OnTableShortPropertyUpdate);
			Conn->Db->PrimitivePropertyShort->OnInsert.RemoveDynamic(this, &UTwinPropertyListWidget::HandleShortPropertyInsert);
		}
		if (Conn->Db->PrimitivePropertyByte)
		{
			Conn->Db->PrimitivePropertyByte->OnUpdate.RemoveDynamic(this, &UTwinPropertyListWidget::OnTableBytePropertyUpdate);
			Conn->Db->PrimitivePropertyByte->OnInsert.RemoveDynamic(this, &UTwinPropertyListWidget::HandleBytePropertyInsert);
		}
		if (Conn->Db->PrimitivePropertyUnsignedInteger)
		{
			Conn->Db->PrimitivePropertyUnsignedInteger->OnUpdate.RemoveDynamic(this, &UTwinPropertyListWidget::OnTableUnsignedIntegerPropertyUpdate);
			Conn->Db->PrimitivePropertyUnsignedInteger->OnInsert.RemoveDynamic(this, &UTwinPropertyListWidget::HandleUnsignedIntegerPropertyInsert);
		}
		if (Conn->Db->PrimitivePropertyUnsignedLong)
		{
			Conn->Db->PrimitivePropertyUnsignedLong->OnUpdate.RemoveDynamic(this, &UTwinPropertyListWidget::OnTableUnsignedLongPropertyUpdate);
			Conn->Db->PrimitivePropertyUnsignedLong->OnInsert.RemoveDynamic(this, &UTwinPropertyListWidget::HandleUnsignedLongPropertyInsert);
		}
		if (Conn->Db->PrimitivePropertyUnsignedShort)
		{
			Conn->Db->PrimitivePropertyUnsignedShort->OnUpdate.RemoveDynamic(this, &UTwinPropertyListWidget::OnTableUnsignedShortPropertyUpdate);
			Conn->Db->PrimitivePropertyUnsignedShort->OnInsert.RemoveDynamic(this, &UTwinPropertyListWidget::HandleUnsignedShortPropertyInsert);
		}
		if (Conn->Db->PrimitivePropertyUnsignedByte)
		{
			Conn->Db->PrimitivePropertyUnsignedByte->OnUpdate.RemoveDynamic(this, &UTwinPropertyListWidget::OnTableUnsignedBytePropertyUpdate);
			Conn->Db->PrimitivePropertyUnsignedByte->OnInsert.RemoveDynamic(this, &UTwinPropertyListWidget::HandleUnsignedBytePropertyInsert);
		}
		if (Conn->Db->PrimitivePropertyDateTime)
		{
			Conn->Db->PrimitivePropertyDateTime->OnUpdate.RemoveDynamic(this, &UTwinPropertyListWidget::OnTableDateTimePropertyUpdate);
			Conn->Db->PrimitivePropertyDateTime->OnInsert.RemoveDynamic(this, &UTwinPropertyListWidget::HandleDateTimePropertyInsert);
		}
		if (Conn->Db->PrimitivePropertyDate)
		{
			Conn->Db->PrimitivePropertyDate->OnUpdate.RemoveDynamic(this, &UTwinPropertyListWidget::OnTableDatePropertyUpdate);
			Conn->Db->PrimitivePropertyDate->OnInsert.RemoveDynamic(this, &UTwinPropertyListWidget::HandleDatePropertyInsert);
		}
		if (Conn->Db->PrimitivePropertyTime)
		{
			Conn->Db->PrimitivePropertyTime->OnUpdate.RemoveDynamic(this, &UTwinPropertyListWidget::OnTableTimePropertyUpdate);
			Conn->Db->PrimitivePropertyTime->OnInsert.RemoveDynamic(this, &UTwinPropertyListWidget::HandleTimePropertyInsert);
		}
		if (Conn->Db->PrimitivePropertyDuration)
		{
			Conn->Db->PrimitivePropertyDuration->OnUpdate.RemoveDynamic(this, &UTwinPropertyListWidget::OnTableDurationPropertyUpdate);
			Conn->Db->PrimitivePropertyDuration->OnInsert.RemoveDynamic(this, &UTwinPropertyListWidget::HandleDurationPropertyInsert);
		}
		if (Conn->Db->PrimitivePropertyDecimal)
		{
			Conn->Db->PrimitivePropertyDecimal->OnUpdate.RemoveDynamic(this, &UTwinPropertyListWidget::OnTableDecimalPropertyUpdate);
			Conn->Db->PrimitivePropertyDecimal->OnInsert.RemoveDynamic(this, &UTwinPropertyListWidget::HandleDecimalPropertyInsert);
		}
		if (Conn->Db->PrimitivePropertyUuid)
		{
			Conn->Db->PrimitivePropertyUuid->OnUpdate.RemoveDynamic(this, &UTwinPropertyListWidget::OnTableUuidPropertyUpdate);
			Conn->Db->PrimitivePropertyUuid->OnInsert.RemoveDynamic(this, &UTwinPropertyListWidget::HandleUuidPropertyInsert);
		}
		if (Conn->Db->PrimitivePropertyBytes)
		{
			Conn->Db->PrimitivePropertyBytes->OnUpdate.RemoveDynamic(this, &UTwinPropertyListWidget::OnTableBytesPropertyUpdate);
			Conn->Db->PrimitivePropertyBytes->OnInsert.RemoveDynamic(this, &UTwinPropertyListWidget::HandleBytesPropertyInsert);
		}
		if (Conn->Db->ComplexProperty)
		{
			Conn->Db->ComplexProperty->OnInsert.RemoveDynamic(this, &UTwinPropertyListWidget::HandleComplexPropertyInsert);
			Conn->Db->ComplexProperty->OnUpdate.RemoveDynamic(this, &UTwinPropertyListWidget::HandleComplexPropertyUpdate);
		}
	}

	// Unsubscribe from Spacetime complex_property subscription
	if (ComplexPropertySubscriptionHandle)
	{
		// The handle keeps a raw pointer to the connection it was made on: only
		// unsubscribe while that connection still exists.
		if (Conn)
		{
			ComplexPropertySubscriptionHandle->Unsubscribe();
		}
		ComplexPropertySubscriptionHandle = nullptr;
		UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Unsubscribed from Spacetime complex_property subscription"));
	}

	bSubscribedToPropertyUpdates = false;
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Unsubscribed from property updates"));
}

FString UTwinPropertyListWidget::GetPropertyNameFromId(uint64 PropertyId) const
{
	USTDBConnectionManager* ConnectionManager = GEngine ? GEngine->GetEngineSubsystem<USTDBConnectionManager>() : nullptr;
	if (!ConnectionManager)
	{
		return FString();
	}

	FString EffectiveConnectionName = ConnectionName;
	if (EffectiveConnectionName.IsEmpty())
	{
		EffectiveConnectionName = TEXT("mainconnection");
	}

	UTTcDbConnection* Conn = ConnectionManager->GetCoreConnection(EffectiveConnectionName);

	// Look up property name from TwinProperty table (has direct Name field)
	if (Conn && Conn->Db && Conn->Db->TwinProperty && Conn->Db->TwinProperty->PropertyId)
	{
		const FTTcTwinPropertyType FoundProp = Conn->Db->TwinProperty->PropertyId->Find(PropertyId);
		UE_LOG(LogTemp, Log, TEXT("GetPropertyNameFromId: Looking up PropertyId=%llu in TwinProperty, Found Name='%s', TwinId='%s'"),
			PropertyId, *FoundProp.Name, *FoundProp.TwinId);
		if (!FoundProp.Name.IsEmpty())
		{
			return FoundProp.Name;
		}
	}

	UE_LOG(LogTemp, Warning, TEXT("GetPropertyNameFromId: Failed to find property for PropertyId=%llu"), PropertyId);
	return FString();
}

bool UTwinPropertyListWidget::UpdateChildWidgetValue(const FString& PropertyName, const FString& NewValue)
{
	// Find the child widget with matching property name and update its value
	for (const TSharedPtr<SAbstractPropertyWidget>& Widget : _ChildWidgets)
	{
		if (Widget.IsValid() && Widget->GetPropertyName() == PropertyName)
		{
			Widget->SetValueFromString(NewValue);
			UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Updated widget '%s' with value '%s'"), *PropertyName, *NewValue);
			return true;
		}
	}
	return false;
}

// ====== ITurboTwinListener Interface Implementations ======
// These are called by STDBPropertyEventHandler when property updates are received

void UTwinPropertyListWidget::OnStringPropertyChanged_Implementation(const FString& InTwinId, FName PropertyName, const FString& NewValue)
{
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget::OnStringPropertyChanged_Implementation - TwinId: %s, Property: %s, Value: %s"),
		*InTwinId, *PropertyName.ToString(), *NewValue);
	UpdateChildWidgetValue(PropertyName.ToString(), NewValue);
}

void UTwinPropertyListWidget::OnDoublePropertyChanged_Implementation(const FString& InTwinId, FName PropertyName, double NewValue)
{
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget::OnDoublePropertyChanged_Implementation - TwinId: %s, Property: %s, Value: %f"),
		*InTwinId, *PropertyName.ToString(), NewValue);
	UpdateChildWidgetValue(PropertyName.ToString(), FString::SanitizeFloat(NewValue));
}

void UTwinPropertyListWidget::OnBoolPropertyChanged_Implementation(const FString& InTwinId, FName PropertyName, bool NewValue)
{
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget::OnBoolPropertyChanged_Implementation - TwinId: %s, Property: %s, Value: %s"),
		*InTwinId, *PropertyName.ToString(), NewValue ? TEXT("true") : TEXT("false"));
	UpdateChildWidgetValue(PropertyName.ToString(), NewValue ? TEXT("true") : TEXT("false"));
}

void UTwinPropertyListWidget::OnIntegerPropertyChanged_Implementation(const FString& InTwinId, FName PropertyName, int32 NewValue)
{
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget::OnIntegerPropertyChanged_Implementation - TwinId: %s, Property: %s, Value: %d"),
		*InTwinId, *PropertyName.ToString(), NewValue);
	UpdateChildWidgetValue(PropertyName.ToString(), FString::FromInt(NewValue));
}

void UTwinPropertyListWidget::OnFloatPropertyChanged_Implementation(const FString& InTwinId, FName PropertyName, float NewValue)
{
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget::OnFloatPropertyChanged_Implementation - TwinId: %s, Property: %s, Value: %f"),
		*InTwinId, *PropertyName.ToString(), NewValue);
	UpdateChildWidgetValue(PropertyName.ToString(), FString::SanitizeFloat(static_cast<double>(NewValue)));
}

void UTwinPropertyListWidget::OnLongPropertyChanged_Implementation(const FString& InTwinId, FName PropertyName, int64 NewValue)
{
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget::OnLongPropertyChanged_Implementation - TwinId: %s, Property: %s, Value: %lld"),
		*InTwinId, *PropertyName.ToString(), NewValue);
	UpdateChildWidgetValue(PropertyName.ToString(), FString::Printf(TEXT("%lld"), NewValue));
}

void UTwinPropertyListWidget::OnShortPropertyChanged(const FString& InTwinId, FName PropertyName, int16 NewValue)
{
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget::OnShortPropertyChanged - TwinId: %s, Property: %s, Value: %d"),
		*InTwinId, *PropertyName.ToString(), static_cast<int32>(NewValue));
	UpdateChildWidgetValue(PropertyName.ToString(), FString::FromInt(static_cast<int32>(NewValue)));
}

void UTwinPropertyListWidget::OnBytePropertyChanged(const FString& InTwinId, FName PropertyName, int8 NewValue)
{
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget::OnBytePropertyChanged - TwinId: %s, Property: %s, Value: %d"),
		*InTwinId, *PropertyName.ToString(), static_cast<int32>(NewValue));
	UpdateChildWidgetValue(PropertyName.ToString(), FString::FromInt(static_cast<int32>(NewValue)));
}

void UTwinPropertyListWidget::OnBytesPropertyChanged(const FString& InTwinId, FName PropertyName, const TArray<uint8>& NewValue)
{
	// Convert bytes to hex string for display
	FString HexString;
	for (uint8 Byte : NewValue)
	{
		HexString += FString::Printf(TEXT("%02X"), Byte);
	}
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget::OnBytesPropertyChanged - TwinId: %s, Property: %s, Value: %s (length: %d)"),
		*InTwinId, *PropertyName.ToString(), *HexString, NewValue.Num());
	UpdateChildWidgetValue(PropertyName.ToString(), HexString);
}

void UTwinPropertyListWidget::OnUnsignedIntegerPropertyChanged(const FString& InTwinId, FName PropertyName, uint32 NewValue)
{
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget::OnUnsignedIntegerPropertyChanged - TwinId: %s, Property: %s, Value: %u"),
		*InTwinId, *PropertyName.ToString(), NewValue);
	UpdateChildWidgetValue(PropertyName.ToString(), FString::Printf(TEXT("%u"), NewValue));
}

void UTwinPropertyListWidget::OnUnsignedLongPropertyChanged(const FString& InTwinId, FName PropertyName, uint64 NewValue)
{
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget::OnUnsignedLongPropertyChanged - TwinId: %s, Property: %s, Value: %llu"),
		*InTwinId, *PropertyName.ToString(), NewValue);
	UpdateChildWidgetValue(PropertyName.ToString(), FString::Printf(TEXT("%llu"), NewValue));
}

void UTwinPropertyListWidget::OnUnsignedShortPropertyChanged(const FString& InTwinId, FName PropertyName, uint16 NewValue)
{
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget::OnUnsignedShortPropertyChanged - TwinId: %s, Property: %s, Value: %u"),
		*InTwinId, *PropertyName.ToString(), static_cast<uint32>(NewValue));
	UpdateChildWidgetValue(PropertyName.ToString(), FString::Printf(TEXT("%u"), static_cast<uint32>(NewValue)));
}

void UTwinPropertyListWidget::OnUnsignedBytePropertyChanged(const FString& InTwinId, FName PropertyName, uint8 NewValue)
{
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget::OnUnsignedBytePropertyChanged - TwinId: %s, Property: %s, Value: %u"),
		*InTwinId, *PropertyName.ToString(), static_cast<uint32>(NewValue));
	UpdateChildWidgetValue(PropertyName.ToString(), FString::Printf(TEXT("%u"), static_cast<uint32>(NewValue)));
}

void UTwinPropertyListWidget::OnDatePropertyChanged_Implementation(const FString& InTwinId, FName PropertyName, const FString& NewValue)
{
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget::OnDatePropertyChanged_Implementation - TwinId: %s, Property: %s, Value: %s"),
		*InTwinId, *PropertyName.ToString(), *NewValue);
	UpdateChildWidgetValue(PropertyName.ToString(), NewValue);
}

void UTwinPropertyListWidget::OnDateTimePropertyChanged_Implementation(const FString& InTwinId, FName PropertyName, const FSpacetimeDBTimestamp& NewValue)
{
	FString DateTimeString = NewValue.ToFDateTime().ToString(TEXT("%Y-%m-%d %H:%M:%S"));
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget::OnDateTimePropertyChanged_Implementation - TwinId: %s, Property: %s, Value: %s"),
		*InTwinId, *PropertyName.ToString(), *DateTimeString);
	UpdateChildWidgetValue(PropertyName.ToString(), DateTimeString);
}

void UTwinPropertyListWidget::OnTimePropertyChanged_Implementation(const FString& InTwinId, FName PropertyName, const FString& NewValue)
{
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget::OnTimePropertyChanged_Implementation - TwinId: %s, Property: %s, Value: %s"),
		*InTwinId, *PropertyName.ToString(), *NewValue);
	UpdateChildWidgetValue(PropertyName.ToString(), NewValue);
}

void UTwinPropertyListWidget::OnDurationPropertyChanged_Implementation(const FString& InTwinId, FName PropertyName, const FString& NewValue)
{
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget::OnDurationPropertyChanged_Implementation - TwinId: %s, Property: %s, Value: %s"),
		*InTwinId, *PropertyName.ToString(), *NewValue);
	UpdateChildWidgetValue(PropertyName.ToString(), NewValue);
}

void UTwinPropertyListWidget::OnDecimalPropertyChanged_Implementation(const FString& InTwinId, FName PropertyName, const FString& NewValue)
{
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget::OnDecimalPropertyChanged_Implementation - TwinId: %s, Property: %s, Value: %s"),
		*InTwinId, *PropertyName.ToString(), *NewValue);
	UpdateChildWidgetValue(PropertyName.ToString(), NewValue);
}

void UTwinPropertyListWidget::OnUuidPropertyChanged_Implementation(const FString& InTwinId, FName PropertyName, const FString& NewValue)
{
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget::OnUuidPropertyChanged_Implementation - TwinId: %s, Property: %s, Value: %s"),
		*InTwinId, *PropertyName.ToString(), *NewValue);
	UpdateChildWidgetValue(PropertyName.ToString(), NewValue);
}

// ====== Property Table Update Handlers ======

void UTwinPropertyListWidget::OnTableStringPropertyUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyStringType& OldRow, const FTTcPrimitivePropertyStringType& NewRow)
{
	// Filter by TwinId - only process updates for our twin
	if (NewRow.TwinId != TwinId)
	{
		return;
	}

	FString PropertyName = GetPropertyNameFromId(NewRow.PropertyId);
	if (PropertyName.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("TwinPropertyListWidget: Could not resolve property name for ID %llu"), NewRow.PropertyId);
		return;
	}

	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Received string property update - Twin: %s, Property: %s, Value: %s"),
		*NewRow.TwinId, *PropertyName, *NewRow.Value);

	UpdateChildWidgetValue(PropertyName, NewRow.Value);
}

void UTwinPropertyListWidget::OnTableIntegerPropertyUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyIntegerType& OldRow, const FTTcPrimitivePropertyIntegerType& NewRow)
{
	if (NewRow.TwinId != TwinId)
	{
		return;
	}

	FString PropertyName = GetPropertyNameFromId(NewRow.PropertyId);
	if (PropertyName.IsEmpty())
	{
		return;
	}

	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Received integer property update - Twin: %s, Property: %s, Value: %d"),
		*NewRow.TwinId, *PropertyName, NewRow.Value);

	UpdateChildWidgetValue(PropertyName, FString::FromInt(NewRow.Value));
}

void UTwinPropertyListWidget::OnTableDoublePropertyUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyDoubleType& OldRow, const FTTcPrimitivePropertyDoubleType& NewRow)
{
	if (NewRow.TwinId != TwinId)
	{
		return;
	}

	FString PropertyName = GetPropertyNameFromId(NewRow.PropertyId);
	if (PropertyName.IsEmpty())
	{
		return;
	}

	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Received double property update - Twin: %s, Property: %s, Value: %f"),
		*NewRow.TwinId, *PropertyName, NewRow.Value);

	UpdateChildWidgetValue(PropertyName, FString::SanitizeFloat(NewRow.Value));
}

void UTwinPropertyListWidget::OnTableFloatPropertyUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyFloatType& OldRow, const FTTcPrimitivePropertyFloatType& NewRow)
{
	if (NewRow.TwinId != TwinId)
	{
		return;
	}

	FString PropertyName = GetPropertyNameFromId(NewRow.PropertyId);
	if (PropertyName.IsEmpty())
	{
		return;
	}

	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Received float property update - Twin: %s, Property: %s, Value: %f"),
		*NewRow.TwinId, *PropertyName, NewRow.Value);

	UpdateChildWidgetValue(PropertyName, FString::SanitizeFloat(NewRow.Value));
}

void UTwinPropertyListWidget::OnTableBoolPropertyUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyBoolType& OldRow, const FTTcPrimitivePropertyBoolType& NewRow)
{
	if (NewRow.TwinId != TwinId)
	{
		return;
	}

	FString PropertyName = GetPropertyNameFromId(NewRow.PropertyId);
	if (PropertyName.IsEmpty())
	{
		return;
	}

	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Received bool property update - Twin: %s, Property: %s, Value: %s"),
		*NewRow.TwinId, *PropertyName, NewRow.Value ? TEXT("true") : TEXT("false"));

	UpdateChildWidgetValue(PropertyName, NewRow.Value ? TEXT("true") : TEXT("false"));
}

void UTwinPropertyListWidget::OnTableLongPropertyUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyLongType& OldRow, const FTTcPrimitivePropertyLongType& NewRow)
{
	if (NewRow.TwinId != TwinId) return;
	FString PropertyName = GetPropertyNameFromId(NewRow.PropertyId);
	if (PropertyName.IsEmpty()) return;
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Received long property update - Twin: %s, Property: %s"), *NewRow.TwinId, *PropertyName);
	UpdateChildWidgetValue(PropertyName, FString::Printf(TEXT("%lld"), NewRow.Value));
}

void UTwinPropertyListWidget::OnTableShortPropertyUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyShortType& OldRow, const FTTcPrimitivePropertyShortType& NewRow)
{
	if (NewRow.TwinId != TwinId) return;
	FString PropertyName = GetPropertyNameFromId(NewRow.PropertyId);
	if (PropertyName.IsEmpty()) return;
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Received short property update - Twin: %s, Property: %s"), *NewRow.TwinId, *PropertyName);
	UpdateChildWidgetValue(PropertyName, FString::FromInt(NewRow.Value));
}

void UTwinPropertyListWidget::OnTableBytePropertyUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyByteType& OldRow, const FTTcPrimitivePropertyByteType& NewRow)
{
	if (NewRow.TwinId != TwinId) return;
	FString PropertyName = GetPropertyNameFromId(NewRow.PropertyId);
	if (PropertyName.IsEmpty()) return;
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Received byte property update - Twin: %s, Property: %s"), *NewRow.TwinId, *PropertyName);
	UpdateChildWidgetValue(PropertyName, FString::FromInt(NewRow.Value));
}

void UTwinPropertyListWidget::OnTableUnsignedIntegerPropertyUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyUnsignedIntegerType& OldRow, const FTTcPrimitivePropertyUnsignedIntegerType& NewRow)
{
	if (NewRow.TwinId != TwinId) return;
	FString PropertyName = GetPropertyNameFromId(NewRow.PropertyId);
	if (PropertyName.IsEmpty()) return;
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Received unsigned integer property update - Twin: %s, Property: %s"), *NewRow.TwinId, *PropertyName);
	UpdateChildWidgetValue(PropertyName, FString::Printf(TEXT("%u"), NewRow.Value));
}

void UTwinPropertyListWidget::OnTableUnsignedLongPropertyUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyUnsignedLongType& OldRow, const FTTcPrimitivePropertyUnsignedLongType& NewRow)
{
	if (NewRow.TwinId != TwinId) return;
	FString PropertyName = GetPropertyNameFromId(NewRow.PropertyId);
	if (PropertyName.IsEmpty()) return;
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Received unsigned long property update - Twin: %s, Property: %s"), *NewRow.TwinId, *PropertyName);
	UpdateChildWidgetValue(PropertyName, FString::Printf(TEXT("%llu"), NewRow.Value));
}

void UTwinPropertyListWidget::OnTableUnsignedShortPropertyUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyUnsignedShortType& OldRow, const FTTcPrimitivePropertyUnsignedShortType& NewRow)
{
	if (NewRow.TwinId != TwinId) return;
	FString PropertyName = GetPropertyNameFromId(NewRow.PropertyId);
	if (PropertyName.IsEmpty()) return;
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Received unsigned short property update - Twin: %s, Property: %s"), *NewRow.TwinId, *PropertyName);
	UpdateChildWidgetValue(PropertyName, FString::Printf(TEXT("%u"), NewRow.Value));
}

void UTwinPropertyListWidget::OnTableUnsignedBytePropertyUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyUnsignedByteType& OldRow, const FTTcPrimitivePropertyUnsignedByteType& NewRow)
{
	if (NewRow.TwinId != TwinId) return;
	FString PropertyName = GetPropertyNameFromId(NewRow.PropertyId);
	if (PropertyName.IsEmpty()) return;
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Received unsigned byte property update - Twin: %s, Property: %s"), *NewRow.TwinId, *PropertyName);
	UpdateChildWidgetValue(PropertyName, FString::Printf(TEXT("%u"), NewRow.Value));
}

void UTwinPropertyListWidget::OnTableDateTimePropertyUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyDateTimeType& OldRow, const FTTcPrimitivePropertyDateTimeType& NewRow)
{
	if (NewRow.TwinId != TwinId) return;
	FString PropertyName = GetPropertyNameFromId(NewRow.PropertyId);
	if (PropertyName.IsEmpty()) return;
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Received datetime property update - Twin: %s, Property: %s"), *NewRow.TwinId, *PropertyName);
	UpdateChildWidgetValue(PropertyName, NewRow.Value.ToString());
}

void UTwinPropertyListWidget::OnTableDatePropertyUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyDateType& OldRow, const FTTcPrimitivePropertyDateType& NewRow)
{
	if (NewRow.TwinId != TwinId) return;
	FString PropertyName = GetPropertyNameFromId(NewRow.PropertyId);
	if (PropertyName.IsEmpty()) return;
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Received date property update - Twin: %s, Property: %s"), *NewRow.TwinId, *PropertyName);
	UpdateChildWidgetValue(PropertyName, NewRow.Value.ToString());
}

void UTwinPropertyListWidget::OnTableTimePropertyUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyTimeType& OldRow, const FTTcPrimitivePropertyTimeType& NewRow)
{
	if (NewRow.TwinId != TwinId) return;
	FString PropertyName = GetPropertyNameFromId(NewRow.PropertyId);
	if (PropertyName.IsEmpty()) return;
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Received time property update - Twin: %s, Property: %s"), *NewRow.TwinId, *PropertyName);
	UpdateChildWidgetValue(PropertyName, NewRow.Value.ToString());
}

void UTwinPropertyListWidget::OnTableDurationPropertyUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyDurationType& OldRow, const FTTcPrimitivePropertyDurationType& NewRow)
{
	if (NewRow.TwinId != TwinId) return;
	FString PropertyName = GetPropertyNameFromId(NewRow.PropertyId);
	if (PropertyName.IsEmpty()) return;
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Received duration property update - Twin: %s, Property: %s"), *NewRow.TwinId, *PropertyName);
	UpdateChildWidgetValue(PropertyName, NewRow.Value.ToString());
}

void UTwinPropertyListWidget::OnTableDecimalPropertyUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyDecimalType& OldRow, const FTTcPrimitivePropertyDecimalType& NewRow)
{
	if (NewRow.TwinId != TwinId) return;
	FString PropertyName = GetPropertyNameFromId(NewRow.PropertyId);
	if (PropertyName.IsEmpty()) return;
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Received decimal property update - Twin: %s, Property: %s"), *NewRow.TwinId, *PropertyName);
	UpdateChildWidgetValue(PropertyName, NewRow.Value);
}

void UTwinPropertyListWidget::OnTableUuidPropertyUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyUuidType& OldRow, const FTTcPrimitivePropertyUuidType& NewRow)
{
	if (NewRow.TwinId != TwinId) return;
	FString PropertyName = GetPropertyNameFromId(NewRow.PropertyId);
	if (PropertyName.IsEmpty()) return;
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Received uuid property update - Twin: %s, Property: %s"), *NewRow.TwinId, *PropertyName);
	UpdateChildWidgetValue(PropertyName, NewRow.Value);
}

void UTwinPropertyListWidget::OnTableBytesPropertyUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyBytesType& OldRow, const FTTcPrimitivePropertyBytesType& NewRow)
{
	if (NewRow.TwinId != TwinId) return;
	FString PropertyName = GetPropertyNameFromId(NewRow.PropertyId);
	if (PropertyName.IsEmpty()) return;
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Received bytes property update - Twin: %s, Property: %s"), *NewRow.TwinId, *PropertyName);
	// Convert bytes array to hex string for display
	FString HexString;
	for (uint8 Byte : NewRow.Value)
	{
		HexString += FString::Printf(TEXT("%02X"), Byte);
	}
	UpdateChildWidgetValue(PropertyName, HexString);
}

// ====== Primitive Property Insert Handlers ======
// NOTE: Initial subscription data arrives via OnInsert, not OnUpdate
// These handlers mirror the OnUpdate handlers but with different signatures

void UTwinPropertyListWidget::HandleStringPropertyInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyStringType& NewRow)
{
	if (NewRow.TwinId != TwinId) return;
	FString PropertyName = GetPropertyNameFromId(NewRow.PropertyId);
	if (PropertyName.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("TwinPropertyListWidget: Could not resolve property name for ID %llu (String Insert)"), NewRow.PropertyId);
		return;
	}
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Received string property INSERT - Twin: %s, Property: %s, Value: %s"),
		*NewRow.TwinId, *PropertyName, *NewRow.Value);
	UpdateChildWidgetValue(PropertyName, NewRow.Value);
}

void UTwinPropertyListWidget::HandleIntegerPropertyInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyIntegerType& NewRow)
{
	if (NewRow.TwinId != TwinId) return;
	FString PropertyName = GetPropertyNameFromId(NewRow.PropertyId);
	if (PropertyName.IsEmpty()) return;
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Received integer property INSERT - Twin: %s, Property: %s, Value: %d"),
		*NewRow.TwinId, *PropertyName, NewRow.Value);
	UpdateChildWidgetValue(PropertyName, FString::FromInt(NewRow.Value));
}

void UTwinPropertyListWidget::HandleDoublePropertyInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyDoubleType& NewRow)
{
	if (NewRow.TwinId != TwinId) return;
	FString PropertyName = GetPropertyNameFromId(NewRow.PropertyId);
	if (PropertyName.IsEmpty()) return;
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Received double property INSERT - Twin: %s, Property: %s, Value: %f"),
		*NewRow.TwinId, *PropertyName, NewRow.Value);
	UpdateChildWidgetValue(PropertyName, FString::SanitizeFloat(NewRow.Value));
}

void UTwinPropertyListWidget::HandleFloatPropertyInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyFloatType& NewRow)
{
	if (NewRow.TwinId != TwinId) return;
	FString PropertyName = GetPropertyNameFromId(NewRow.PropertyId);
	if (PropertyName.IsEmpty()) return;
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Received float property INSERT - Twin: %s, Property: %s, Value: %f"),
		*NewRow.TwinId, *PropertyName, NewRow.Value);
	UpdateChildWidgetValue(PropertyName, FString::SanitizeFloat(NewRow.Value));
}

void UTwinPropertyListWidget::HandleBoolPropertyInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyBoolType& NewRow)
{
	if (NewRow.TwinId != TwinId) return;
	FString PropertyName = GetPropertyNameFromId(NewRow.PropertyId);
	if (PropertyName.IsEmpty()) return;
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Received bool property INSERT - Twin: %s, Property: %s, Value: %s"),
		*NewRow.TwinId, *PropertyName, NewRow.Value ? TEXT("true") : TEXT("false"));
	UpdateChildWidgetValue(PropertyName, NewRow.Value ? TEXT("true") : TEXT("false"));
}

void UTwinPropertyListWidget::HandleLongPropertyInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyLongType& NewRow)
{
	if (NewRow.TwinId != TwinId) return;
	FString PropertyName = GetPropertyNameFromId(NewRow.PropertyId);
	if (PropertyName.IsEmpty()) return;
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Received long property INSERT - Twin: %s, Property: %s, Value: %lld"),
		*NewRow.TwinId, *PropertyName, NewRow.Value);
	UpdateChildWidgetValue(PropertyName, FString::Printf(TEXT("%lld"), NewRow.Value));
}

void UTwinPropertyListWidget::HandleShortPropertyInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyShortType& NewRow)
{
	if (NewRow.TwinId != TwinId) return;
	FString PropertyName = GetPropertyNameFromId(NewRow.PropertyId);
	if (PropertyName.IsEmpty()) return;
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Received short property INSERT - Twin: %s, Property: %s, Value: %d"),
		*NewRow.TwinId, *PropertyName, NewRow.Value);
	UpdateChildWidgetValue(PropertyName, FString::FromInt(NewRow.Value));
}

void UTwinPropertyListWidget::HandleBytePropertyInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyByteType& NewRow)
{
	if (NewRow.TwinId != TwinId) return;
	FString PropertyName = GetPropertyNameFromId(NewRow.PropertyId);
	if (PropertyName.IsEmpty()) return;
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Received byte property INSERT - Twin: %s, Property: %s, Value: %d"),
		*NewRow.TwinId, *PropertyName, NewRow.Value);
	UpdateChildWidgetValue(PropertyName, FString::FromInt(NewRow.Value));
}

void UTwinPropertyListWidget::HandleUnsignedIntegerPropertyInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyUnsignedIntegerType& NewRow)
{
	if (NewRow.TwinId != TwinId) return;
	FString PropertyName = GetPropertyNameFromId(NewRow.PropertyId);
	if (PropertyName.IsEmpty()) return;
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Received unsigned integer property INSERT - Twin: %s, Property: %s, Value: %u"),
		*NewRow.TwinId, *PropertyName, NewRow.Value);
	UpdateChildWidgetValue(PropertyName, FString::Printf(TEXT("%u"), NewRow.Value));
}

void UTwinPropertyListWidget::HandleUnsignedLongPropertyInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyUnsignedLongType& NewRow)
{
	if (NewRow.TwinId != TwinId) return;
	FString PropertyName = GetPropertyNameFromId(NewRow.PropertyId);
	if (PropertyName.IsEmpty()) return;
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Received unsigned long property INSERT - Twin: %s, Property: %s, Value: %llu"),
		*NewRow.TwinId, *PropertyName, NewRow.Value);
	UpdateChildWidgetValue(PropertyName, FString::Printf(TEXT("%llu"), NewRow.Value));
}

void UTwinPropertyListWidget::HandleUnsignedShortPropertyInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyUnsignedShortType& NewRow)
{
	if (NewRow.TwinId != TwinId) return;
	FString PropertyName = GetPropertyNameFromId(NewRow.PropertyId);
	if (PropertyName.IsEmpty()) return;
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Received unsigned short property INSERT - Twin: %s, Property: %s, Value: %u"),
		*NewRow.TwinId, *PropertyName, NewRow.Value);
	UpdateChildWidgetValue(PropertyName, FString::Printf(TEXT("%u"), NewRow.Value));
}

void UTwinPropertyListWidget::HandleUnsignedBytePropertyInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyUnsignedByteType& NewRow)
{
	if (NewRow.TwinId != TwinId) return;
	FString PropertyName = GetPropertyNameFromId(NewRow.PropertyId);
	if (PropertyName.IsEmpty()) return;
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Received unsigned byte property INSERT - Twin: %s, Property: %s, Value: %u"),
		*NewRow.TwinId, *PropertyName, NewRow.Value);
	UpdateChildWidgetValue(PropertyName, FString::Printf(TEXT("%u"), NewRow.Value));
}

void UTwinPropertyListWidget::HandleDateTimePropertyInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyDateTimeType& NewRow)
{
	if (NewRow.TwinId != TwinId) return;
	FString PropertyName = GetPropertyNameFromId(NewRow.PropertyId);
	if (PropertyName.IsEmpty()) return;
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Received datetime property INSERT - Twin: %s, Property: %s"),
		*NewRow.TwinId, *PropertyName);
	UpdateChildWidgetValue(PropertyName, NewRow.Value.ToString());
}

void UTwinPropertyListWidget::HandleDatePropertyInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyDateType& NewRow)
{
	if (NewRow.TwinId != TwinId) return;
	FString PropertyName = GetPropertyNameFromId(NewRow.PropertyId);
	if (PropertyName.IsEmpty()) return;
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Received date property INSERT - Twin: %s, Property: %s"),
		*NewRow.TwinId, *PropertyName);
	UpdateChildWidgetValue(PropertyName, NewRow.Value.ToString());
}

void UTwinPropertyListWidget::HandleTimePropertyInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyTimeType& NewRow)
{
	if (NewRow.TwinId != TwinId) return;
	FString PropertyName = GetPropertyNameFromId(NewRow.PropertyId);
	if (PropertyName.IsEmpty()) return;
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Received time property INSERT - Twin: %s, Property: %s"),
		*NewRow.TwinId, *PropertyName);
	UpdateChildWidgetValue(PropertyName, NewRow.Value.ToString());
}

void UTwinPropertyListWidget::HandleDurationPropertyInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyDurationType& NewRow)
{
	if (NewRow.TwinId != TwinId) return;
	FString PropertyName = GetPropertyNameFromId(NewRow.PropertyId);
	if (PropertyName.IsEmpty()) return;
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Received duration property INSERT - Twin: %s, Property: %s"),
		*NewRow.TwinId, *PropertyName);
	UpdateChildWidgetValue(PropertyName, NewRow.Value.ToString());
}

void UTwinPropertyListWidget::HandleDecimalPropertyInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyDecimalType& NewRow)
{
	if (NewRow.TwinId != TwinId) return;
	FString PropertyName = GetPropertyNameFromId(NewRow.PropertyId);
	if (PropertyName.IsEmpty()) return;
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Received decimal property INSERT - Twin: %s, Property: %s"),
		*NewRow.TwinId, *PropertyName);
	UpdateChildWidgetValue(PropertyName, NewRow.Value);
}

void UTwinPropertyListWidget::HandleUuidPropertyInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyUuidType& NewRow)
{
	if (NewRow.TwinId != TwinId) return;
	FString PropertyName = GetPropertyNameFromId(NewRow.PropertyId);
	if (PropertyName.IsEmpty()) return;
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Received uuid property INSERT - Twin: %s, Property: %s"),
		*NewRow.TwinId, *PropertyName);
	UpdateChildWidgetValue(PropertyName, NewRow.Value);
}

void UTwinPropertyListWidget::HandleBytesPropertyInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyBytesType& NewRow)
{
	if (NewRow.TwinId != TwinId) return;
	FString PropertyName = GetPropertyNameFromId(NewRow.PropertyId);
	if (PropertyName.IsEmpty()) return;
	UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Received bytes property INSERT - Twin: %s, Property: %s"), *NewRow.TwinId, *PropertyName);
	FString HexString;
	for (uint8 Byte : NewRow.Value)
	{
		HexString += FString::Printf(TEXT("%02X"), Byte);
	}
	UpdateChildWidgetValue(PropertyName, HexString);
}

void UTwinPropertyListWidget::HandleSubscriptionError(FTTcErrorContext Context)
{
	UE_LOG(LogTemp, Error, TEXT("TwinPropertyListWidget: complex_property subscription failed for TwinId='%s': %s"),
		*TwinId, *Context.Error);
}

void UTwinPropertyListWidget::HandleComplexPropertyUpdate(const FTTcEventContext& Context, const FTTcComplexPropertyType& OldRow, const FTTcComplexPropertyType& NewRow)
{
	UE_LOG(LogTemp, Warning, TEXT(">>> TwinPropertyListWidget::HandleComplexPropertyUpdate CALLED - NewRow.TwinId='%s', Our TwinId='%s', PropertyName='%s'"),
		*NewRow.TwinId, *TwinId, *NewRow.Name);

	// Filter by TwinId - only process updates for our twin
	if (NewRow.TwinId != TwinId)
	{
		UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Ignoring ComplexProperty update - TwinId mismatch"));
		return;
	}

	// ComplexProperty has Name directly in the row, no lookup needed
	const FString& PropertyName = NewRow.Name;
	if (PropertyName.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("TwinPropertyListWidget: Received complex property update with empty name"));
		return;
	}

	// Handle based on complex value type
	if (NewRow.Value.IsMap())
	{
		UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Received map property update - Twin: %s, Property: %s"),
			*NewRow.TwinId, *PropertyName);
		UpdateChildMapWidgetValue(PropertyName, NewRow.Value.GetAsMap());
	}
	else if (NewRow.Value.IsArray())
	{
		UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Received array property update - Twin: %s, Property: %s"),
			*NewRow.TwinId, *PropertyName);
		UpdateChildArrayWidgetValue(PropertyName, NewRow.Value.GetAsArray());
	}
	else if (NewRow.Value.IsEnum())
	{
		UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Received enum property update - Twin: %s, Property: %s"),
			*NewRow.TwinId, *PropertyName);
		UpdateChildEnumWidgetValue(PropertyName, NewRow.Value.GetAsEnum());
	}
}

void UTwinPropertyListWidget::HandleComplexPropertyInsert(const FTTcEventContext& Context, const FTTcComplexPropertyType& NewRow)
{
	UE_LOG(LogTemp, Warning, TEXT(">>> TwinPropertyListWidget::HandleComplexPropertyInsert CALLED - NewRow.TwinId='%s', Our TwinId='%s', PropertyName='%s'"),
		*NewRow.TwinId, *TwinId, *NewRow.Name);

	// Filter by TwinId - only process inserts for our twin
	if (NewRow.TwinId != TwinId)
	{
		UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Ignoring ComplexProperty insert - TwinId mismatch"));
		return;
	}

	// ComplexProperty has Name directly in the row, no lookup needed
	const FString& PropertyName = NewRow.Name;
	if (PropertyName.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("TwinPropertyListWidget: Received complex property insert with empty name"));
		return;
	}

	// Handle based on complex value type
	if (NewRow.Value.IsMap())
	{
		UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Received map property insert - Twin: %s, Property: %s"),
			*NewRow.TwinId, *PropertyName);
		UpdateChildMapWidgetValue(PropertyName, NewRow.Value.GetAsMap());
	}
	else if (NewRow.Value.IsArray())
	{
		UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Received array property insert - Twin: %s, Property: %s"),
			*NewRow.TwinId, *PropertyName);
		UpdateChildArrayWidgetValue(PropertyName, NewRow.Value.GetAsArray());
	}
	else if (NewRow.Value.IsEnum())
	{
		UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Received enum property insert - Twin: %s, Property: %s"),
			*NewRow.TwinId, *PropertyName);
		UpdateChildEnumWidgetValue(PropertyName, NewRow.Value.GetAsEnum());
	}
}

bool UTwinPropertyListWidget::UpdateChildMapWidgetValue(const FString& PropertyName, const FTTcMapValueType& NewMapData)
{
	// Find the child widget with matching property name and update its map data
	for (const TSharedPtr<SAbstractPropertyWidget>& Widget : _ChildWidgets)
	{
		if (Widget.IsValid() && Widget->GetPropertyName() == PropertyName && Widget->IsMapWidget())
		{
			// Cast to SMapSubWidget and update data
			SMapSubWidget* MapWidget = static_cast<SMapSubWidget*>(Widget.Get());
			if (MapWidget)
			{
				MapWidget->SetData(NewMapData);
				UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Updated map widget '%s'"), *PropertyName);
				return true;
			}
		}
	}
	UE_LOG(LogTemp, Warning, TEXT("TwinPropertyListWidget: Could not find map widget for property '%s'"), *PropertyName);
	return false;
}

bool UTwinPropertyListWidget::UpdateChildArrayWidgetValue(const FString& PropertyName, const FTTcArrayValueType& NewArrayData)
{
	// Find the child widget with matching property name and update its array data
	for (const TSharedPtr<SAbstractPropertyWidget>& Widget : _ChildWidgets)
	{
		if (Widget.IsValid() && Widget->GetPropertyName() == PropertyName && Widget->IsArrayWidget())
		{
			// Cast to SArraySubWidget and update data
			SArraySubWidget* ArrayWidget = static_cast<SArraySubWidget*>(Widget.Get());
			if (ArrayWidget)
			{
				ArrayWidget->SetData(NewArrayData);
				UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Updated array widget '%s'"), *PropertyName);
				return true;
			}
		}
	}
	UE_LOG(LogTemp, Warning, TEXT("TwinPropertyListWidget: Could not find array widget for property '%s'"), *PropertyName);
	return false;
}

bool UTwinPropertyListWidget::UpdateChildEnumWidgetValue(const FString& PropertyName, const FTTcEnumValueType& NewEnumValue)
{
	// Find the child widget with matching property name and update its enum data
	for (const TSharedPtr<SAbstractPropertyWidget>& Widget : _ChildWidgets)
	{
		if (Widget.IsValid() && Widget->GetPropertyName() == PropertyName && Widget->IsEnumWidget())
		{
			// Cast to SEnumSelectionWidget and update selected value
			SEnumSelectionWidget* EnumWidget = static_cast<SEnumSelectionWidget*>(Widget.Get());
			if (EnumWidget)
			{
				// Get the current data and update the selected value
				FSTDBEnumProperty EnumData = EnumWidget->Data();

				// Extract the value string from the enum value
				if (NewEnumValue.IsString())
				{
					EnumData.SelectedValue = NewEnumValue.GetAsString().Value;
				}
				else if (NewEnumValue.IsInteger())
				{
					EnumData.SelectedValue = FString::FromInt(NewEnumValue.GetAsInteger().Value);
				}

				EnumWidget->SetData(EnumData);
				UE_LOG(LogTemp, Log, TEXT("TwinPropertyListWidget: Updated enum widget '%s' to value '%s'"), *PropertyName, *EnumData.SelectedValue);
				return true;
			}
		}
	}
	UE_LOG(LogTemp, Warning, TEXT("TwinPropertyListWidget: Could not find enum widget for property '%s'"), *PropertyName);
	return false;
}