// Copyright 2026 Arvikasoft.

#include "Helpers/TelemetryHelperFunctionLibrary.h"
#include "Helpers/STDBHelperUtilities.h"
#include "STDBTelemetryEventHandler.h" // TT_FOREACH_PRIMITIVE_TELEMETRY

// Core module includes
#include "ModuleBindings/TTcSpacetimeDBClient.g.h"
#include "ModuleBindings/Tables/TTcTwinTelemetryLinkTable.g.h"

// Telemetry module includes
#include "ModuleBindings/TTtSpacetimeDBClient.g.h"
#include "ModuleBindings/Tables/TTtTwinTransformTable.g.h"
#include "ModuleBindings/Tables/TTtComplexTelemetryTable.g.h"
#include "ModuleBindings/Types/TTtPrimitiveTelemetryStringType.g.h"
#include "ModuleBindings/Types/TTtPrimitiveTelemetryFloatType.g.h"
#include "ModuleBindings/Types/TTtPrimitiveTelemetryLongType.g.h"
#include "ModuleBindings/Types/TTtPrimitiveTelemetryDecimalType.g.h"

// Core module property types (for FSTDBTypeHolder)
#include "ModuleBindings/Types/TTcPrimitivePropertyDoubleType.g.h"
#include "ModuleBindings/Types/TTcPrimitivePropertyFloatType.g.h"
#include "ModuleBindings/Types/TTcPrimitivePropertyIntegerType.g.h"
#include "ModuleBindings/Types/TTcPrimitivePropertyLongType.g.h"
#include "ModuleBindings/Types/TTcPrimitivePropertyStringType.g.h"
#include "ModuleBindings/Types/TTcPrimitivePropertyBoolType.g.h"
#include "ModuleBindings/Types/TTcPrimitivePropertyDecimalType.g.h"
#include "ModuleBindings/Tables/TTtPrimitiveTelemetryBoolTable.g.h"
#include "ModuleBindings/Tables/TTtPrimitiveTelemetryByteTable.g.h"
#include "ModuleBindings/Tables/TTtPrimitiveTelemetryBytesTable.g.h"
#include "ModuleBindings/Tables/TTtPrimitiveTelemetryDateTable.g.h"
#include "ModuleBindings/Tables/TTtPrimitiveTelemetryDateTimeTable.g.h"
#include "ModuleBindings/Tables/TTtPrimitiveTelemetryDecimalTable.g.h"
#include "ModuleBindings/Tables/TTtPrimitiveTelemetryDoubleTable.g.h"
#include "ModuleBindings/Tables/TTtPrimitiveTelemetryDurationTable.g.h"
#include "ModuleBindings/Tables/TTtPrimitiveTelemetryFloatTable.g.h"
#include "ModuleBindings/Tables/TTtPrimitiveTelemetryIntegerTable.g.h"
#include "ModuleBindings/Tables/TTtPrimitiveTelemetryLongTable.g.h"
#include "ModuleBindings/Tables/TTtPrimitiveTelemetryShortTable.g.h"
#include "ModuleBindings/Tables/TTtPrimitiveTelemetryStringTable.g.h"
#include "ModuleBindings/Tables/TTtPrimitiveTelemetryTimeTable.g.h"
#include "ModuleBindings/Tables/TTtPrimitiveTelemetryUnsignedByteTable.g.h"
#include "ModuleBindings/Tables/TTtPrimitiveTelemetryUnsignedIntegerTable.g.h"
#include "ModuleBindings/Tables/TTtPrimitiveTelemetryUnsignedLongTable.g.h"
#include "ModuleBindings/Tables/TTtPrimitiveTelemetryUnsignedShortTable.g.h"
#include "ModuleBindings/Tables/TTtPrimitiveTelemetryUuidTable.g.h"

// ============================================================================
// Category 1: Stream Link Queries
// ============================================================================

TArray<FTTcTwinTelemetryLinkType> UTelemetryHelperFunctionLibrary::GetTelemetryLinksForTwin(
	const FString& TwinId,
	const FString& OptionalConnectionName)
{
	UTTcDbConnection* Conn = FSTDBHelperUtilities::GetCoreConnection(OptionalConnectionName);
	if (!Conn || !Conn->Db || !Conn->Db->TwinTelemetryLink)
	{
		return {};
	}

	return Conn->Db->TwinTelemetryLink->TwinId->Filter(TwinId);
}

FString UTelemetryHelperFunctionLibrary::GetStreamOwnerTwin(
	const FString& StreamName,
	const FString& OptionalConnectionName)
{
	UTTcDbConnection* Conn = FSTDBHelperUtilities::GetCoreConnection(OptionalConnectionName);
	if (!Conn || !Conn->Db || !Conn->Db->TwinTelemetryLink)
	{
		return FString();
	}

	TArray<FTTcTwinTelemetryLinkType> Links = Conn->Db->TwinTelemetryLink->StreamName->Filter(StreamName);
	if (Links.Num() > 0)
	{
		return Links[0].TwinId;
	}
	return FString();
}

FString UTelemetryHelperFunctionLibrary::GetTelemetryNameForStream(
	const FString& StreamName,
	const FString& OptionalConnectionName)
{
	UTTcDbConnection* Conn = FSTDBHelperUtilities::GetCoreConnection(OptionalConnectionName);
	if (!Conn || !Conn->Db || !Conn->Db->TwinTelemetryLink)
	{
		return FString();
	}

	TArray<FTTcTwinTelemetryLinkType> Links = Conn->Db->TwinTelemetryLink->StreamName->Filter(StreamName);
	if (Links.Num() > 0)
	{
		return Links[0].TelemetryName;
	}
	return FString();
}

bool UTelemetryHelperFunctionLibrary::IsTelemetryLinkedToTwin(
	const FString& TwinId,
	const FString& TelemetryName,
	const FString& OptionalConnectionName)
{
	TArray<FTTcTwinTelemetryLinkType> Links = GetTelemetryLinksForTwin(TwinId, OptionalConnectionName);
	for (const FTTcTwinTelemetryLinkType& Link : Links)
	{
		if (Link.TelemetryName == TelemetryName)
		{
			return true;
		}
	}
	return false;
}

TArray<FString> UTelemetryHelperFunctionLibrary::GetAllLinkedStreamNames(
	const FString& TwinId,
	const FString& OptionalConnectionName)
{
	TArray<FString> StreamNames;
	TArray<FTTcTwinTelemetryLinkType> Links = GetTelemetryLinksForTwin(TwinId, OptionalConnectionName);
	for (const FTTcTwinTelemetryLinkType& Link : Links)
	{
		StreamNames.Add(Link.StreamName);
	}
	return StreamNames;
}

// ============================================================================
// Category 2: Stream Type Detection
// ============================================================================

ETelemetryStreamType UTelemetryHelperFunctionLibrary::GetTelemetryStreamType(
	const FString& StreamName,
	const FString& OptionalConnectionName)
{
	// Check location first (most specific)
	if (IsLocationStream(StreamName, OptionalConnectionName))
	{
		return ETelemetryStreamType::Location;
	}

	// Check complex telemetry
	if (IsComplexTelemetry(StreamName, OptionalConnectionName))
	{
		return ETelemetryStreamType::Complex;
	}

	// Check primitive telemetry
	if (IsPrimitiveTelemetry(StreamName, OptionalConnectionName))
	{
		return ETelemetryStreamType::Primitive;
	}

	return ETelemetryStreamType::None;
}

bool UTelemetryHelperFunctionLibrary::IsLocationStream(
	const FString& StreamName,
	const FString& OptionalConnectionName)
{
	UTTtDbConnection* Conn = FSTDBHelperUtilities::GetTelemetryConnection(OptionalConnectionName);
	if (!Conn || !Conn->Db || !Conn->Db->TwinTransform)
	{
		return false;
	}

	FTTtTwinTransformType Result = Conn->Db->TwinTransform->StreamName->Find(StreamName);
	FTTtTwinTransformType Default;
	return Result != Default;
}

bool UTelemetryHelperFunctionLibrary::IsComplexTelemetry(
	const FString& StreamName,
	const FString& OptionalConnectionName)
{
	UTTtDbConnection* Conn = FSTDBHelperUtilities::GetTelemetryConnection(OptionalConnectionName);
	if (!Conn || !Conn->Db || !Conn->Db->ComplexTelemetry)
	{
		return false;
	}

	FTTtComplexTelemetryType Result = Conn->Db->ComplexTelemetry->StreamName->Find(StreamName);
	// A miss returns a default row. Never compare it to one: its value variant holds the
	// first alternative while its tag names another, so operator== asserts in TVariant::Get.
	return !Result.StreamName.IsEmpty();
}

bool UTelemetryHelperFunctionLibrary::IsPrimitiveTelemetry(
	const FString& StreamName,
	const FString& OptionalConnectionName)
{
	bool bSuccess = false;
	GetPrimitiveTelemetryType(StreamName, bSuccess, OptionalConnectionName);
	return bSuccess;
}

ETTcPrimitiveSchemaTypeType UTelemetryHelperFunctionLibrary::GetPrimitiveTelemetryType(
	const FString& StreamName,
	bool& bSuccess,
	const FString& OptionalConnectionName)
{
	bSuccess = false;
	UTTtDbConnection* Conn = FSTDBHelperUtilities::GetTelemetryConnection(OptionalConnectionName);
	if (!Conn || !Conn->Db)
	{
		return ETTcPrimitiveSchemaTypeType::Boolean; // Return value only valid when bSuccess is true
	}

	// Check each primitive type table
	#define CHECK_PRIMITIVE_TABLE(TableName, EnumValue) \
		if (Conn->Db->TableName && Conn->Db->TableName->StreamName) \
		{ \
			auto Result = Conn->Db->TableName->StreamName->Find(StreamName); \
			decltype(Result) Default; \
			if (Result != Default) { bSuccess = true; return ETTcPrimitiveSchemaTypeType::EnumValue; } \
		}

	CHECK_PRIMITIVE_TABLE(PrimitiveTelemetryBool, Boolean)
	CHECK_PRIMITIVE_TABLE(PrimitiveTelemetryByte, Byte)
	CHECK_PRIMITIVE_TABLE(PrimitiveTelemetryBytes, Bytes)
	CHECK_PRIMITIVE_TABLE(PrimitiveTelemetryDate, Date)
	CHECK_PRIMITIVE_TABLE(PrimitiveTelemetryDateTime, DateTime)
	CHECK_PRIMITIVE_TABLE(PrimitiveTelemetryDecimal, Decimal)
	CHECK_PRIMITIVE_TABLE(PrimitiveTelemetryDouble, Double)
	CHECK_PRIMITIVE_TABLE(PrimitiveTelemetryDuration, Duration)
	CHECK_PRIMITIVE_TABLE(PrimitiveTelemetryFloat, Float)
	CHECK_PRIMITIVE_TABLE(PrimitiveTelemetryInteger, Integer)
	CHECK_PRIMITIVE_TABLE(PrimitiveTelemetryLong, Long)
	CHECK_PRIMITIVE_TABLE(PrimitiveTelemetryShort, Short)
	CHECK_PRIMITIVE_TABLE(PrimitiveTelemetryString, String)
	CHECK_PRIMITIVE_TABLE(PrimitiveTelemetryTime, Time)
	CHECK_PRIMITIVE_TABLE(PrimitiveTelemetryUnsignedByte, UnsignedByte)
	CHECK_PRIMITIVE_TABLE(PrimitiveTelemetryUnsignedInteger, UnsignedInteger)
	CHECK_PRIMITIVE_TABLE(PrimitiveTelemetryUnsignedLong, UnsignedLong)
	CHECK_PRIMITIVE_TABLE(PrimitiveTelemetryUnsignedShort, UnsignedShort)
	CHECK_PRIMITIVE_TABLE(PrimitiveTelemetryUuid, Uuid)

	#undef CHECK_PRIMITIVE_TABLE

	return ETTcPrimitiveSchemaTypeType::Boolean; // Return value only valid when bSuccess is true
}

// ============================================================================
// Category 3: Value Retrieval
// ============================================================================

FString UTelemetryHelperFunctionLibrary::GetTelemetryValueAsString(
	const FString& StreamName,
	const FString& OptionalConnectionName)
{
	UTTtDbConnection* Conn = FSTDBHelperUtilities::GetTelemetryConnection(OptionalConnectionName);
	if (!Conn || !Conn->Db)
	{
		return FString();
	}

	// Check TwinTransform first
	if (Conn->Db->TwinTransform && Conn->Db->TwinTransform->StreamName)
	{
		FTTtTwinTransformType Result = Conn->Db->TwinTransform->StreamName->Find(StreamName);
		FTTtTwinTransformType Default;
		if (Result != Default)
		{
			return FString::Printf(TEXT("Lat:%f, Lon:%f, Elev:%f, Yaw:%f, Pitch:%f, Roll:%f"),
				Result.Latitude, Result.Longitude, Result.Elevation,
				Result.Yaw, Result.Pitch, Result.Roll);
		}
	}

	// Check ComplexTelemetry
	if (Conn->Db->ComplexTelemetry && Conn->Db->ComplexTelemetry->StreamName)
	{
		FTTtComplexTelemetryType Result = Conn->Db->ComplexTelemetry->StreamName->Find(StreamName);
		// A miss returns a default row. Never compare it to one: its value variant holds the
		// first alternative while its tag names another, so operator== asserts in TVariant::Get.
		if (!Result.StreamName.IsEmpty())
		{
			// Complex telemetry value is a struct - convert to JSON-like string
			return TEXT("[Complex Telemetry]");
		}
	}

	// Check Bool type separately (needs special string handling)
	if (Conn->Db->PrimitiveTelemetryBool && Conn->Db->PrimitiveTelemetryBool->StreamName)
	{
		FTTtPrimitiveTelemetryBoolType Result = Conn->Db->PrimitiveTelemetryBool->StreamName->Find(StreamName);
		FTTtPrimitiveTelemetryBoolType Default;
		if (Result != Default)
		{
			return Result.Value ? TEXT("true") : TEXT("false");
		}
	}

	// Check numeric primitive types and return string representation
	#define CHECK_AND_RETURN_STRING(TableName, ValueField, FormatSpec) \
		if (Conn->Db->TableName && Conn->Db->TableName->StreamName) \
		{ \
			auto Result = Conn->Db->TableName->StreamName->Find(StreamName); \
			decltype(Result) Default; \
			if (Result != Default) return FString::Printf(TEXT(FormatSpec), Result.ValueField); \
		}

	CHECK_AND_RETURN_STRING(PrimitiveTelemetryDouble, Value, "%f")
	CHECK_AND_RETURN_STRING(PrimitiveTelemetryFloat, Value, "%f")
	CHECK_AND_RETURN_STRING(PrimitiveTelemetryInteger, Value, "%d")
	CHECK_AND_RETURN_STRING(PrimitiveTelemetryLong, Value, "%lld")
	CHECK_AND_RETURN_STRING(PrimitiveTelemetryShort, Value, "%d")
	CHECK_AND_RETURN_STRING(PrimitiveTelemetryByte, Value, "%d")
	CHECK_AND_RETURN_STRING(PrimitiveTelemetryUnsignedInteger, Value, "%u")
	CHECK_AND_RETURN_STRING(PrimitiveTelemetryUnsignedLong, Value, "%llu")
	CHECK_AND_RETURN_STRING(PrimitiveTelemetryUnsignedShort, Value, "%u")
	CHECK_AND_RETURN_STRING(PrimitiveTelemetryUnsignedByte, Value, "%u")

	#undef CHECK_AND_RETURN_STRING

	// String type needs special handling
	if (Conn->Db->PrimitiveTelemetryString && Conn->Db->PrimitiveTelemetryString->StreamName)
	{
		FTTtPrimitiveTelemetryStringType Result = Conn->Db->PrimitiveTelemetryString->StreamName->Find(StreamName);
		FTTtPrimitiveTelemetryStringType Default;
		if (Result != Default)
		{
			return Result.Value;
		}
	}

	// For remaining types, just indicate the type
	#define CHECK_AND_RETURN_TYPE(TableName, TypeName) \
		if (Conn->Db->TableName && Conn->Db->TableName->StreamName) \
		{ \
			auto Result = Conn->Db->TableName->StreamName->Find(StreamName); \
			decltype(Result) Default; \
			if (Result != Default) return TEXT("[" TypeName "]"); \
		}

	CHECK_AND_RETURN_TYPE(PrimitiveTelemetryBytes, "Bytes")
	CHECK_AND_RETURN_TYPE(PrimitiveTelemetryDate, "Date")
	CHECK_AND_RETURN_TYPE(PrimitiveTelemetryDateTime, "DateTime")
	CHECK_AND_RETURN_TYPE(PrimitiveTelemetryDecimal, "Decimal")
	CHECK_AND_RETURN_TYPE(PrimitiveTelemetryDuration, "Duration")
	CHECK_AND_RETURN_TYPE(PrimitiveTelemetryTime, "Time")
	CHECK_AND_RETURN_TYPE(PrimitiveTelemetryUuid, "Uuid")

	#undef CHECK_AND_RETURN_TYPE

	return FString();
}

double UTelemetryHelperFunctionLibrary::GetTelemetryValueDouble(
	const FString& StreamName,
	bool& bSuccess,
	const FString& OptionalConnectionName)
{
	bSuccess = false;
	UTTtDbConnection* Conn = FSTDBHelperUtilities::GetTelemetryConnection(OptionalConnectionName);
	if (!Conn || !Conn->Db || !Conn->Db->PrimitiveTelemetryDouble)
	{
		return 0.0;
	}

	FTTtPrimitiveTelemetryDoubleType Result = Conn->Db->PrimitiveTelemetryDouble->StreamName->Find(StreamName);
	FTTtPrimitiveTelemetryDoubleType Default;
	if (Result != Default)
	{
		bSuccess = true;
		return Result.Value;
	}
	return 0.0;
}

int32 UTelemetryHelperFunctionLibrary::GetTelemetryValueInteger(
	const FString& StreamName,
	bool& bSuccess,
	const FString& OptionalConnectionName)
{
	bSuccess = false;
	UTTtDbConnection* Conn = FSTDBHelperUtilities::GetTelemetryConnection(OptionalConnectionName);
	if (!Conn || !Conn->Db || !Conn->Db->PrimitiveTelemetryInteger)
	{
		return 0;
	}

	FTTtPrimitiveTelemetryIntegerType Result = Conn->Db->PrimitiveTelemetryInteger->StreamName->Find(StreamName);
	FTTtPrimitiveTelemetryIntegerType Default;
	if (Result != Default)
	{
		bSuccess = true;
		return Result.Value;
	}
	return 0;
}

bool UTelemetryHelperFunctionLibrary::GetTelemetryValueBool(
	const FString& StreamName,
	bool& bSuccess,
	const FString& OptionalConnectionName)
{
	bSuccess = false;
	UTTtDbConnection* Conn = FSTDBHelperUtilities::GetTelemetryConnection(OptionalConnectionName);
	if (!Conn || !Conn->Db || !Conn->Db->PrimitiveTelemetryBool)
	{
		return false;
	}

	FTTtPrimitiveTelemetryBoolType Result = Conn->Db->PrimitiveTelemetryBool->StreamName->Find(StreamName);
	FTTtPrimitiveTelemetryBoolType Default;
	if (Result != Default)
	{
		bSuccess = true;
		return Result.Value;
	}
	return false;
}

FDateTime UTelemetryHelperFunctionLibrary::GetLatestTelemetryEventTime(
	const FString& StreamName,
	bool& bSuccess,
	const FString& OptionalConnectionName)
{
	bSuccess = false;
	UTTtDbConnection* Conn = FSTDBHelperUtilities::GetTelemetryConnection(OptionalConnectionName);
	if (!Conn || !Conn->Db)
	{
		return FDateTime();
	}

	// Check each table type for the stream and return event time
	// TwinTransform
	if (Conn->Db->TwinTransform && Conn->Db->TwinTransform->StreamName)
	{
		FTTtTwinTransformType Result = Conn->Db->TwinTransform->StreamName->Find(StreamName);
		FTTtTwinTransformType Default;
		if (Result != Default)
		{
			bSuccess = true;
			// Convert FSpacetimeDBTimestamp to FDateTime
			return FDateTime::FromUnixTimestamp(Result.EventTime.MicrosecondsSinceEpoch / 1000000);
		}
	}

	// ComplexTelemetry
	if (Conn->Db->ComplexTelemetry && Conn->Db->ComplexTelemetry->StreamName)
	{
		FTTtComplexTelemetryType Result = Conn->Db->ComplexTelemetry->StreamName->Find(StreamName);
		// A miss returns a default row. Never compare it to one: its value variant holds the
		// first alternative while its tag names another, so operator== asserts in TVariant::Get.
		if (!Result.StreamName.IsEmpty())
		{
			bSuccess = true;
			return FDateTime::FromUnixTimestamp(Result.EventTime.MicrosecondsSinceEpoch / 1000000);
		}
	}

	// Every primitive table (with only Double checked, every other type
	// reported no event time). A found row always carries its stream name.
#define TT_CHECK_EVENT_TIME(T) \
	if (Conn->Db->PrimitiveTelemetry##T && Conn->Db->PrimitiveTelemetry##T->StreamName) \
	{ \
		const FTTtPrimitiveTelemetry##T##Type Result = Conn->Db->PrimitiveTelemetry##T->StreamName->Find(StreamName); \
		if (!Result.StreamName.IsEmpty()) \
		{ \
			bSuccess = true; \
			return FDateTime::FromUnixTimestamp(Result.EventTime.MicrosecondsSinceEpoch / 1000000); \
		} \
	}
	TT_FOREACH_PRIMITIVE_TELEMETRY(TT_CHECK_EVENT_TIME)
#undef TT_CHECK_EVENT_TIME

	return FDateTime();
}

// ============================================================================
// Category 4: Stream Metadata
// ============================================================================

bool UTelemetryHelperFunctionLibrary::StreamExists(
	const FString& StreamName,
	const FString& OptionalConnectionName)
{
	return GetTelemetryStreamType(StreamName, OptionalConnectionName) != ETelemetryStreamType::None;
}

FString UTelemetryHelperFunctionLibrary::GetStreamDescription(
	const FString& StreamName,
	const FString& OptionalConnectionName)
{
	UTTtDbConnection* Conn = FSTDBHelperUtilities::GetTelemetryConnection(OptionalConnectionName);
	if (!Conn || !Conn->Db)
	{
		return FString();
	}

	// Check ComplexTelemetry
	if (Conn->Db->ComplexTelemetry && Conn->Db->ComplexTelemetry->StreamName)
	{
		FTTtComplexTelemetryType Result = Conn->Db->ComplexTelemetry->StreamName->Find(StreamName);
		// A miss returns a default row. Never compare it to one: its value variant holds the
		// first alternative while its tag names another, so operator== asserts in TVariant::Get.
		if (!Result.StreamName.IsEmpty())
		{
			return Result.Description;
		}
	}

	// Check Double (common primitive type)
	if (Conn->Db->PrimitiveTelemetryDouble && Conn->Db->PrimitiveTelemetryDouble->StreamName)
	{
		FTTtPrimitiveTelemetryDoubleType Result = Conn->Db->PrimitiveTelemetryDouble->StreamName->Find(StreamName);
		FTTtPrimitiveTelemetryDoubleType Default;
		if (Result != Default)
		{
			return Result.Description;
		}
	}

	// Check String
	if (Conn->Db->PrimitiveTelemetryString && Conn->Db->PrimitiveTelemetryString->StreamName)
	{
		FTTtPrimitiveTelemetryStringType Result = Conn->Db->PrimitiveTelemetryString->StreamName->Find(StreamName);
		FTTtPrimitiveTelemetryStringType Default;
		if (Result != Default)
		{
			return Result.Description;
		}
	}

	return FString();
}

TMap<FString, int32> UTelemetryHelperFunctionLibrary::GetStreamStatistics(
	const FString& OptionalConnectionName)
{
	TMap<FString, int32> Stats;
	UTTtDbConnection* Conn = FSTDBHelperUtilities::GetTelemetryConnection(OptionalConnectionName);
	if (!Conn || !Conn->Db)
	{
		return Stats;
	}

	#define ADD_TABLE_COUNT(TableName, DisplayName) \
		if (Conn->Db->TableName) \
		{ \
			Stats.Add(TEXT(DisplayName), Conn->Db->TableName->Count()); \
		}

	ADD_TABLE_COUNT(TwinTransform, "Location")
	ADD_TABLE_COUNT(ComplexTelemetry, "Complex")
	ADD_TABLE_COUNT(PrimitiveTelemetryBool, "Bool")
	ADD_TABLE_COUNT(PrimitiveTelemetryByte, "Byte")
	ADD_TABLE_COUNT(PrimitiveTelemetryBytes, "Bytes")
	ADD_TABLE_COUNT(PrimitiveTelemetryDate, "Date")
	ADD_TABLE_COUNT(PrimitiveTelemetryDateTime, "DateTime")
	ADD_TABLE_COUNT(PrimitiveTelemetryDecimal, "Decimal")
	ADD_TABLE_COUNT(PrimitiveTelemetryDouble, "Double")
	ADD_TABLE_COUNT(PrimitiveTelemetryDuration, "Duration")
	ADD_TABLE_COUNT(PrimitiveTelemetryFloat, "Float")
	ADD_TABLE_COUNT(PrimitiveTelemetryInteger, "Integer")
	ADD_TABLE_COUNT(PrimitiveTelemetryLong, "Long")
	ADD_TABLE_COUNT(PrimitiveTelemetryShort, "Short")
	ADD_TABLE_COUNT(PrimitiveTelemetryString, "String")
	ADD_TABLE_COUNT(PrimitiveTelemetryTime, "Time")
	ADD_TABLE_COUNT(PrimitiveTelemetryUnsignedByte, "UnsignedByte")
	ADD_TABLE_COUNT(PrimitiveTelemetryUnsignedInteger, "UnsignedInteger")
	ADD_TABLE_COUNT(PrimitiveTelemetryUnsignedLong, "UnsignedLong")
	ADD_TABLE_COUNT(PrimitiveTelemetryUnsignedShort, "UnsignedShort")
	ADD_TABLE_COUNT(PrimitiveTelemetryUuid, "Uuid")

	#undef ADD_TABLE_COUNT

	return Stats;
}

// ============================================================================
// Category 5: Bulk Operations
// ============================================================================

TMap<FString, FString> UTelemetryHelperFunctionLibrary::GetAllTelemetriesForTwin(
	const FString& TwinId,
	const FString& OptionalConnectionName)
{
	TMap<FString, FString> Result;
	TArray<FString> StreamNames = GetAllLinkedStreamNames(TwinId, OptionalConnectionName);

	for (const FString& StreamName : StreamNames)
	{
		FString Value = GetTelemetryValueAsString(StreamName, OptionalConnectionName);
		Result.Add(StreamName, Value);
	}

	return Result;
}

TMap<FString, FString> UTelemetryHelperFunctionLibrary::GetTelemetrySnapshot(
	const TArray<FString>& StreamNames,
	const FString& OptionalConnectionName)
{
	TMap<FString, FString> Result;

	for (const FString& StreamName : StreamNames)
	{
		FString Value = GetTelemetryValueAsString(StreamName, OptionalConnectionName);
		Result.Add(StreamName, Value);
	}

	return Result;
}

void UTelemetryHelperFunctionLibrary::GetAllTelemetriesForTwinTyped(
	const FString& TwinId,
	FSTDBTypeHolder& OutTelemetries,
	const FString& OptionalConnectionName)
{
	// Get telemetry links for this twin
	TArray<FTTcTwinTelemetryLinkType> Links = GetTelemetryLinksForTwin(TwinId, OptionalConnectionName);

	UTTtDbConnection* TelemetryConn = FSTDBHelperUtilities::GetTelemetryConnection(OptionalConnectionName);
	if (!TelemetryConn || !TelemetryConn->Db)
	{
		return;
	}

	// For each link, query the appropriate primitive telemetry table
	for (const FTTcTwinTelemetryLinkType& Link : Links)
	{
		const FString& StreamName = Link.StreamName;
		const FString& TelemetryName = Link.TelemetryName;

		// Query Double telemetry
		if (TelemetryConn->Db->PrimitiveTelemetryDouble && TelemetryConn->Db->PrimitiveTelemetryDouble->StreamName)
		{
			FTTtPrimitiveTelemetryDoubleType Result = TelemetryConn->Db->PrimitiveTelemetryDouble->StreamName->Find(StreamName);
			if (!Result.StreamName.IsEmpty())
			{
				FTTcPrimitivePropertyDoubleType PropData;
				PropData.Value = Result.Value;
				OutTelemetries.AddDouble(TelemetryName, PropData);
				continue;
			}
		}

		// Query Float telemetry
		if (TelemetryConn->Db->PrimitiveTelemetryFloat && TelemetryConn->Db->PrimitiveTelemetryFloat->StreamName)
		{
			FTTtPrimitiveTelemetryFloatType Result = TelemetryConn->Db->PrimitiveTelemetryFloat->StreamName->Find(StreamName);
			if (!Result.StreamName.IsEmpty())
			{
				FTTcPrimitivePropertyFloatType PropData;
				PropData.Value = Result.Value;
				OutTelemetries.AddFloat(TelemetryName, PropData);
				continue;
			}
		}

		// Query Integer telemetry
		if (TelemetryConn->Db->PrimitiveTelemetryInteger && TelemetryConn->Db->PrimitiveTelemetryInteger->StreamName)
		{
			FTTtPrimitiveTelemetryIntegerType Result = TelemetryConn->Db->PrimitiveTelemetryInteger->StreamName->Find(StreamName);
			if (!Result.StreamName.IsEmpty())
			{
				FTTcPrimitivePropertyIntegerType PropData;
				PropData.Value = Result.Value;
				OutTelemetries.AddInteger(TelemetryName, PropData);
				continue;
			}
		}

		// Query Long telemetry
		if (TelemetryConn->Db->PrimitiveTelemetryLong && TelemetryConn->Db->PrimitiveTelemetryLong->StreamName)
		{
			FTTtPrimitiveTelemetryLongType Result = TelemetryConn->Db->PrimitiveTelemetryLong->StreamName->Find(StreamName);
			if (!Result.StreamName.IsEmpty())
			{
				FTTcPrimitivePropertyLongType PropData;
				PropData.Value = Result.Value;
				OutTelemetries.AddLong(TelemetryName, PropData);
				continue;
			}
		}

		// Query String telemetry
		if (TelemetryConn->Db->PrimitiveTelemetryString && TelemetryConn->Db->PrimitiveTelemetryString->StreamName)
		{
			FTTtPrimitiveTelemetryStringType Result = TelemetryConn->Db->PrimitiveTelemetryString->StreamName->Find(StreamName);
			if (!Result.StreamName.IsEmpty())
			{
				FTTcPrimitivePropertyStringType PropData;
				PropData.Value = Result.Value;
				OutTelemetries.AddString(TelemetryName, PropData);
				continue;
			}
		}

		// Query Bool telemetry
		if (TelemetryConn->Db->PrimitiveTelemetryBool && TelemetryConn->Db->PrimitiveTelemetryBool->StreamName)
		{
			FTTtPrimitiveTelemetryBoolType Result = TelemetryConn->Db->PrimitiveTelemetryBool->StreamName->Find(StreamName);
			if (!Result.StreamName.IsEmpty())
			{
				FTTcPrimitivePropertyBoolType PropData;
				PropData.Value = Result.Value;
				OutTelemetries.AddBool(TelemetryName, PropData);
				continue;
			}
		}

		// Query Decimal telemetry
		if (TelemetryConn->Db->PrimitiveTelemetryDecimal && TelemetryConn->Db->PrimitiveTelemetryDecimal->StreamName)
		{
			FTTtPrimitiveTelemetryDecimalType Result = TelemetryConn->Db->PrimitiveTelemetryDecimal->StreamName->Find(StreamName);
			if (!Result.StreamName.IsEmpty())
			{
				FTTcPrimitivePropertyDecimalType PropData;
				PropData.Value = Result.Value;
				OutTelemetries.AddDecimal(TelemetryName, PropData);
				continue;
			}
		}
	}
}

// ============================================================================
// Category 6: Location Streams
// ============================================================================

FTTtTwinTransformType UTelemetryHelperFunctionLibrary::GetTwinTransformByStreamName(
	const FString& StreamName,
	bool& bSuccess,
	const FString& OptionalConnectionName)
{
	bSuccess = false;
	UTTtDbConnection* Conn = FSTDBHelperUtilities::GetTelemetryConnection(OptionalConnectionName);
	if (!Conn || !Conn->Db || !Conn->Db->TwinTransform)
	{
		return FTTtTwinTransformType();
	}

	FTTtTwinTransformType Result = Conn->Db->TwinTransform->StreamName->Find(StreamName);
	FTTtTwinTransformType Default;
	if (Result != Default)
	{
		bSuccess = true;
		return Result;
	}
	return FTTtTwinTransformType();
}

FVector UTelemetryHelperFunctionLibrary::GetTwinLocationAsVector(
	const FString& StreamName,
	bool& bSuccess,
	const FString& OptionalConnectionName)
{
	FTTtTwinTransformType Transform = GetTwinTransformByStreamName(StreamName, bSuccess, OptionalConnectionName);
	if (bSuccess)
	{
		return FVector(Transform.Latitude, Transform.Longitude, Transform.Elevation);
	}
	return FVector::ZeroVector;
}

FRotator UTelemetryHelperFunctionLibrary::GetTwinRotationAsRotator(
	const FString& StreamName,
	bool& bSuccess,
	const FString& OptionalConnectionName)
{
	FTTtTwinTransformType Transform = GetTwinTransformByStreamName(StreamName, bSuccess, OptionalConnectionName);
	if (bSuccess)
	{
		return FRotator(Transform.Pitch, Transform.Yaw, Transform.Roll);
	}
	return FRotator::ZeroRotator;
}

// ============================================================================
// Category 6: History (telemetry_window procedure), one entry point per DTDL schema
// ============================================================================

#define TT_TYPED_HISTORY_REQUEST(Schema, Name, SeriesType, Getter) \
	void UTelemetryHelperFunctionLibrary::Request##Schema##TelemetryHistoryForTwin( \
		const FString& TwinId, int32 Minutes, int32 Samples, const TArray<FString>& OptionalTelemetryNames, \
		FOnTelemetry##Name##HistoryComplete OnComplete) \
	{ \
		UTelemetryHistoryRequest::Start(TwinId, Minutes, Samples, ETTcPrimitiveSchemaTypeType::Schema, OptionalTelemetryNames, \
			[OnComplete](UTelemetryHistoryRequest::FRawSeriesMap&& Raw, bool bComplete) \
			{ \
				OnComplete.ExecuteIfBound( \
					UTelemetryHistoryRequest::ToTyped<SeriesType>(Raw, ETTcPrimitiveSchemaTypeType::Schema, \
						[](const FTTtTelemetryValueType& V) { return V.Getter(); }), \
					bComplete); \
			}); \
	}

//                       DTDL schema  Unreal type  series struct                    value getter
TT_TYPED_HISTORY_REQUEST(Double,      Double,      FTelemetryDoubleHistorySeries,    GetAsDouble)
TT_TYPED_HISTORY_REQUEST(Float,       Float,       FTelemetryFloatHistorySeries,     GetAsFloat)
TT_TYPED_HISTORY_REQUEST(Integer,     Integer,     FTelemetryIntegerHistorySeries,   GetAsInteger)
TT_TYPED_HISTORY_REQUEST(Long,        Long,        FTelemetryLongHistorySeries,      GetAsLong)
TT_TYPED_HISTORY_REQUEST(String,      String,      FTelemetryStringHistorySeries,    GetAsString)
TT_TYPED_HISTORY_REQUEST(Boolean,     Bool,        FTelemetryBoolHistorySeries,      GetAsBool)
TT_TYPED_HISTORY_REQUEST(Date,        Timestamp,   FTelemetryTimestampHistorySeries, GetAsDate)
TT_TYPED_HISTORY_REQUEST(DateTime,    Timestamp,   FTelemetryTimestampHistorySeries, GetAsDateTime)
TT_TYPED_HISTORY_REQUEST(Time,        Timestamp,   FTelemetryTimestampHistorySeries, GetAsTime)
TT_TYPED_HISTORY_REQUEST(Duration,    Duration,    FTelemetryDurationHistorySeries,  GetAsDuration)
TT_TYPED_HISTORY_REQUEST(Decimal,     String,      FTelemetryStringHistorySeries,    GetAsDecimal)
TT_TYPED_HISTORY_REQUEST(Uuid,        String,      FTelemetryStringHistorySeries,    GetAsUuid)

#undef TT_TYPED_HISTORY_REQUEST

void UTelemetryHelperFunctionLibrary::RequestTransformHistoryForTwin(
	const FString& TwinId, int32 Minutes, int32 Samples, const TArray<FString>& OptionalTelemetryNames,
	FOnTransformHistoryComplete OnComplete)
{
	UTransformHistoryRequest::Start(TwinId, Minutes, Samples, OptionalTelemetryNames, MoveTemp(OnComplete));
}
