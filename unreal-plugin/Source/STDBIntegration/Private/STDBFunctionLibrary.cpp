// Copyright 2026 Arvikasoft.

#include "STDBFunctionLibrary.h"
#include "STDBConnectionManager.h"
#include "Helpers/STDBHelperUtilities.h"
#include "Engine/Engine.h"
#include "TurboTwinListener.h"
#include "WorkOSAuthSubsystem.h"
#include "WorkOSAuthToken.h"
#include "ModuleBindings/Types/TTcComplexValueType.g.h"

// Include all necessary table headers
#include "ModuleBindings/Tables/TTcDigitalTwinTable.g.h"
#include "ModuleBindings/Tables/TTcTurbotwinMetadataTable.g.h"
#include "ModuleBindings/Tables/TTcTwinPositionTable.g.h"
// DTDL Model Content Tables
#include "ModuleBindings/Tables/TTcDtdlPropertyTable.g.h"
#include "ModuleBindings/Tables/TTcDtdlTelemetryTable.g.h"
#include "ModuleBindings/Tables/TTcDtdlRelationshipTable.g.h"
#include "ModuleBindings/Tables/TTcDtdlComponentTable.g.h"
// DTDL Types
#include "ModuleBindings/Types/TTcDtdlTelemetryType.g.h"
#include "ModuleBindings/Types/TTcDtdlRelationshipType.g.h"
#include "ModuleBindings/Types/TTcDtdlComponentType.g.h"
#include "ModuleBindings/Tables/TTcTwinPropertyTable.g.h"
#include "ModuleBindings/Tables/TTcTwinComponentTable.g.h"
#include "ModuleBindings/Tables/TTcTwinRelationshipInstanceTable.g.h"
#include "ModuleBindings/Tables/TTcTwinTelemetryLinkTable.g.h"
#include "ModuleBindings/Tables/TTcSystemConfigTable.g.h"
#include "ModuleBindings/Tables/TTcProjectConfigTable.g.h"
#include "ModuleBindings/Tables/TTcDtdlInterfaceTable.g.h"
#include "ModuleBindings/Types/TTcSystemConfigType.g.h"
#include "ModuleBindings/Types/TTcTwinWithMetadataCreationDataType.g.h"
#include "ModuleBindings/Types/TTcLocationModeType.g.h"

// Property Tables
#include "ModuleBindings/Tables/TTcPrimitivePropertyBoolTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyByteTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyBytesTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyDateTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyDateTimeTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyDecimalTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyDoubleTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyDurationTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyFloatTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyIntegerTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyLongTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyShortTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyStringTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyTimeTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyUnsignedByteTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyUnsignedIntegerTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyUnsignedLongTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyUnsignedShortTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyUuidTable.g.h"
#include "ModuleBindings/Tables/TTcComplexPropertyTable.g.h"
// Enum Schema Types
#include "ModuleBindings/Types/TTcSchemaEnumType.g.h"
#include "ModuleBindings/Types/TTcEnumValuesType.g.h"
#include "ModuleBindings/Types/TTcStringEnumValueType.g.h"
#include "ModuleBindings/Types/TTcIntegerEnumValueType.g.h"
// Map Pair Types
#include "ModuleBindings/Types/TTcStringStringPairType.g.h"
// Geospatial Types
#include "ModuleBindings/Types/TTcGeospatialValueType.g.h"
#include "ModuleBindings/Types/TTcGeoPointType.g.h"
#include "ModuleBindings/Types/TTcGeoPositionType.g.h"

// Telemetry Tables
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

// Client headers (for UDbConnection types)
#include "ModuleBindings/TTcSpacetimeDBClient.g.h"
#include "ModuleBindings/TTtSpacetimeDBClient.g.h"
#include <Kismet/GameplayStatics.h>
#include <Handlers/LogHandler.h>

// Helper macro for logging if the interface is missing
#define LOG_TWIN_ERROR(FunctionName, Target) \
    UE_LOG(LogTemp, Warning, TEXT("%s failed: Object '%s' does not implement the ITurboTwinListener interface."), \
        *FString(FunctionName), *Target->GetName())

// Helper functions
// =================================================================================================
FString USTDBFunctionLibrary::GetTwinDtmi(const FString& TwinId, const FString& OptionalConnectionName)
{
    const FString ConnectionName = FSTDBHelperUtilities::ResolveConnectionName(OptionalConnectionName);

    USTDBConnectionManager* ConnectionManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
    UTTcDbConnection* Conn = ConnectionManager->GetCoreConnection(ConnectionName);
    if (Conn && Conn->Db && Conn->Db->DigitalTwin)
    {
        return Conn->Db->DigitalTwin->TwinId->Find(TwinId).Dtmi;
    }
    return "Model not found!";
}

FString USTDBFunctionLibrary::GetTwinDisplayName(const FString& TwinId, const FString& OptionalConnectionName)
{
    const FString ConnectionName = FSTDBHelperUtilities::ResolveConnectionName(OptionalConnectionName);

    USTDBConnectionManager* ConnectionManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
    if (!ConnectionManager)
    {
        return FString();
    }

    UTTcDbConnection* Conn = ConnectionManager->GetCoreConnection(ConnectionName);
    if (Conn && Conn->Db && Conn->Db->PrimitivePropertyString && Conn->Db->TwinProperty)
    {
        TArray<FTTcTwinPropertyType> TwinProperties = Conn->Db->TwinProperty->TwinId->Filter(TwinId);
        for (const FString& Candidate : GetDisplayNamePropertyCandidates(OptionalConnectionName))
        {
            for (const FTTcTwinPropertyType& TwinProperty : TwinProperties)
            {
                if (TwinProperty.Name == Candidate)
                {
                    FTTcPrimitivePropertyStringType StringProp = Conn->Db->PrimitivePropertyString->PropertyId->Find(TwinProperty.PropertyId);
                    if (!StringProp.Value.IsEmpty())
                    {
                        return StringProp.Value;
                    }
                }
            }
        }
    }
    return FString();
}

TArray<FString> USTDBFunctionLibrary::GetDisplayNamePropertyCandidates(const FString& OptionalConnectionName)
{
    TArray<FString> Candidates;

    const FString ConnectionName = FSTDBHelperUtilities::ResolveConnectionName(OptionalConnectionName);
    USTDBConnectionManager* ConnectionManager = GEngine ? GEngine->GetEngineSubsystem<USTDBConnectionManager>() : nullptr;
    if (ConnectionManager)
    {
        UTTcDbConnection* Conn = ConnectionManager->GetCoreConnection(ConnectionName);
        if (Conn && Conn->Db && Conn->Db->SystemConfig)
        {
            const FString Configured = Conn->Db->SystemConfig->ConfigKey->Find(TEXT("display_name_property")).ConfigValue.TrimStartAndEnd();
            if (!Configured.IsEmpty())
            {
                Candidates.Add(Configured);
            }
        }
    }

    Candidates.AddUnique(TEXT("displayName"));
    Candidates.AddUnique(TEXT("name"));
    return Candidates;
}

FVector USTDBFunctionLibrary::GetTwinMetadataLocation(const FString& TwinId, const FString& OptionalConnectionName)
{
    const FString ConnectionName = FSTDBHelperUtilities::ResolveConnectionName(OptionalConnectionName);

    // This implementation looks fine, assuming GetCoreConnection is a valid function
    USTDBConnectionManager* ConnectionManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
    FVector Result = FVector::ZeroVector;
    UTTcDbConnection* CoreConn = ConnectionManager->GetCoreConnection(ConnectionName);
    if (CoreConn && CoreConn->Db && CoreConn->Db->TurbotwinMetadata)
    {
        FTTcTurboTwinMetadataType Metadata = CoreConn->Db->TurbotwinMetadata->TwinId->Find(TwinId);
        FTTcTurboTwinMetadataType Default;
        if (Metadata == Default)
        {
            UE_LOG(LogTemp, Warning, TEXT("STDBConnectionManager: No metadata found for TwinId '%s'."), *TwinId);
            return Result;
        }
        if (Metadata.LocationMode == ETTcLocationModeType::Static)
        {
            // The pose lives in twin_position; turbotwin_metadata's geo_location_*
            // columns still exist but nothing has written them since the spatial move.
            const FTTcTwinPositionType Pose = CoreConn->Db->TwinPosition
                ? CoreConn->Db->TwinPosition->TwinId->Find(TwinId)
                : FTTcTwinPositionType();
            if (Pose.TwinId != TwinId)
            {
                UE_LOG(LogTemp, Verbose, TEXT("STDBConnectionManager: TwinId '%s' is static but unplaced (no twin_position row)."), *TwinId);
                return Result;
            }
            Result.X = Pose.Latitude;
            Result.Y = Pose.Longitude;
            Result.Z = Pose.Elevation;
        }
        else
        {
            //TODO: Implement dynamic location retrieval
            UTTtDbConnection* TelemetryConn = ConnectionManager->GetTelemetryConnection(ConnectionName);
            if (TelemetryConn)
            {
                UE_LOG(LogTemp, Verbose, TEXT("STDBConnectionManager: TwinId '%s' has dynamic location mode. Use GetTelemetryConnection to query twin_transform table."), *TwinId);
            }
            else
            {
                UE_LOG(LogTemp, Warning, TEXT("STDBConnectionManager: TwinId '%s' has dynamic location mode but telemetry connection not available."), *TwinId);
            }
        }
    }
    else
    {
        UE_LOG(LogTemp, Warning, TEXT("STDBConnectionManager: Unable to get twin metadata for TwinId '%s'."), *TwinId);
    }
    return Result;
}

FRotator USTDBFunctionLibrary::GetTwinMetadataOrientation(const FString& TwinId, const FString& OptionalConnectionName)
{
    const FString ConnectionName = FSTDBHelperUtilities::ResolveConnectionName(OptionalConnectionName);

    USTDBConnectionManager* ConnectionManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
    FRotator Result = FRotator::ZeroRotator;
    UTTcDbConnection* CoreConn = ConnectionManager->GetCoreConnection(ConnectionName);
    if (CoreConn && CoreConn->Db && CoreConn->Db->TurbotwinMetadata)
    {
        FTTcTurboTwinMetadataType Metadata = CoreConn->Db->TurbotwinMetadata->TwinId->Find(TwinId);
        FTTcTurboTwinMetadataType Default;
        if (Metadata == Default)
        {
            return Result;
        }
        if (Metadata.LocationMode == ETTcLocationModeType::Static && CoreConn->Db->TwinPosition)
        {
            // Orientation moved to twin_position together with the pose.
            const FTTcTwinPositionType Pose = CoreConn->Db->TwinPosition->TwinId->Find(TwinId);
            if (Pose.TwinId == TwinId)
            {
                Result.Yaw = Pose.Yaw;
                Result.Pitch = Pose.Pitch;
                Result.Roll = Pose.Roll;
            }
        }
    }
    return Result;
}

FTTcArrayValueType USTDBFunctionLibrary::ArrayValueFor(ETTcPrimitiveSchemaTypeType ElementType, const FTTcComplexValueType* Saved)
{
    if (Saved && Saved->IsArray())
    {
        const FTTcArrayValueType SavedArray = Saved->GetAsArray();
        // Unreal builds that predate this typed default saved an empty String array for every
        // untouched array property, whatever its schema, and twins they saved still hold it (builds still
        // on launcher channels keep writing it). On a non-String schema that one value counts as never
        // saved; it holds no user data. Remove this once no channel ships such a build and a /sql sweep
        // of the core databases finds no String([]) on a non-String array schema.
        const bool bStaleStringDefault = ElementType != ETTcPrimitiveSchemaTypeType::String
            && SavedArray.IsString() && SavedArray.GetAsString().IsEmpty();
        if (!bStaleStringDefault)
        {
            return SavedArray;
        }
    }

    // No saved array: an empty one of the schema's element type, so + adds the right element widget.
    // One factory per tag: Date/DateTime/Time and Decimal/String/Uuid share a payload type.
    switch (ElementType)
    {
    case ETTcPrimitiveSchemaTypeType::Boolean:         return FTTcArrayValueType::Boolean({});
    case ETTcPrimitiveSchemaTypeType::Byte:            return FTTcArrayValueType::Byte({});
    case ETTcPrimitiveSchemaTypeType::Bytes:           return FTTcArrayValueType::Bytes({});
    case ETTcPrimitiveSchemaTypeType::Date:            return FTTcArrayValueType::Date({});
    case ETTcPrimitiveSchemaTypeType::DateTime:        return FTTcArrayValueType::DateTime({});
    case ETTcPrimitiveSchemaTypeType::Decimal:         return FTTcArrayValueType::Decimal({});
    case ETTcPrimitiveSchemaTypeType::Double:          return FTTcArrayValueType::Double({});
    case ETTcPrimitiveSchemaTypeType::Duration:        return FTTcArrayValueType::Duration({});
    case ETTcPrimitiveSchemaTypeType::Float:           return FTTcArrayValueType::Float({});
    case ETTcPrimitiveSchemaTypeType::Integer:         return FTTcArrayValueType::Integer({});
    case ETTcPrimitiveSchemaTypeType::Long:            return FTTcArrayValueType::Long({});
    case ETTcPrimitiveSchemaTypeType::Short:           return FTTcArrayValueType::Short({});
    case ETTcPrimitiveSchemaTypeType::Time:            return FTTcArrayValueType::Time({});
    case ETTcPrimitiveSchemaTypeType::UnsignedByte:    return FTTcArrayValueType::UnsignedByte({});
    case ETTcPrimitiveSchemaTypeType::UnsignedInteger: return FTTcArrayValueType::UnsignedInteger({});
    case ETTcPrimitiveSchemaTypeType::UnsignedLong:    return FTTcArrayValueType::UnsignedLong({});
    case ETTcPrimitiveSchemaTypeType::UnsignedShort:   return FTTcArrayValueType::UnsignedShort({});
    case ETTcPrimitiveSchemaTypeType::Uuid:            return FTTcArrayValueType::Uuid({});
    default:                                           return FTTcArrayValueType::String({});
    }
}

void USTDBFunctionLibrary::GetTwinPrimitiveProperties(const FString& TwinId, const FString& ParentDtmi, FSTDBTypeHolder& OutPropertiesCollection, const FString& OptionalConnectionName, const FString& ComponentName)
{
    const FString ConnectionName = FSTDBHelperUtilities::ResolveConnectionName(OptionalConnectionName);

    UE_LOG(LogTemp, Log, TEXT("GetTwinPrimitiveProperties: ConnectionName='%s', TwinId='%s', ParentDtmi='%s'"),
        *ConnectionName, *TwinId, *ParentDtmi);

    USTDBConnectionManager* ConnectionManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>();

    // Get the correct connection and cache
    UTTcDbConnection* Conn = ConnectionManager->GetCoreConnection(ConnectionName);
    if (!Conn || !Conn->Db)
    {
        UE_LOG(LogTemp, Error, TEXT("GetTwinPrimitiveProperties: Invalid Connection or Db for ID '%s'"), *ConnectionName);
        return;
    }

    TArray<FTTcDtdlPropertyType> AllProperties = UDtdlHelperFunctionLibrary::GetAllPropertiesForModel(ParentDtmi, true, ConnectionName);

    UE_LOG(LogTemp, Log, TEXT("GetTwinPrimitiveProperties: Processing %d total properties"), AllProperties.Num());

    // ========== Query TwinProperty to get Name -> PropertyId mapping ==========
    // TwinProperty links property names to their unique PropertyId for this twin
    // PrimitiveProperty tables use TwinProperty.PropertyId, NOT DtdlProperty.Id
    // Scope the rows: a component property and a direct property can share a
    // name, so an unscoped name map lets one hijack the other's value.
    uint64 ComponentInstanceId = 0;
    if (!ComponentName.IsEmpty())
    {
        if (Conn->Db->TwinComponent && Conn->Db->TwinComponent->TwinId)
        {
            for (const FTTcTwinComponentType& Comp : Conn->Db->TwinComponent->TwinId->Filter(TwinId))
            {
                if (Comp.ComponentName == ComponentName) { ComponentInstanceId = Comp.Id; break; }
            }
        }
        if (ComponentInstanceId == 0)
        {
            UE_LOG(LogTemp, Warning, TEXT("GetTwinPrimitiveProperties: twin '%s' has no component '%s' in the cache"), *TwinId, *ComponentName);
        }
    }

    TMap<FString, uint64> NameToPropertyId;
    TSet<uint64> ScopedPropertyIds;
    if (Conn->Db->TwinProperty && Conn->Db->TwinProperty->TwinId)
    {
        TArray<FTTcTwinPropertyType> TwinProps = Conn->Db->TwinProperty->TwinId->Filter(TwinId);
        for (const FTTcTwinPropertyType& TwinProp : TwinProps)
        {
            const bool bInScope = ComponentName.IsEmpty()
                ? (!TwinProp.ComponentInstanceId.IsSet() && !TwinProp.RelationshipInstanceId.IsSet())
                : (TwinProp.ComponentInstanceId.IsSet() && TwinProp.ComponentInstanceId.Value == ComponentInstanceId);
            if (!bInScope) continue;
            NameToPropertyId.Add(TwinProp.Name, TwinProp.PropertyId);
            ScopedPropertyIds.Add(TwinProp.PropertyId);
            UE_LOG(LogTemp, Log, TEXT("GetTwinPrimitiveProperties: TwinProperty Name='%s' -> PropertyId=%llu"), *TwinProp.Name, TwinProp.PropertyId);
        }
        UE_LOG(LogTemp, Log, TEXT("GetTwinPrimitiveProperties: Found %d TwinProperty entries for this twin"), TwinProps.Num());
    }

    // ========== Query all saved primitive property values for this twin ==========
    // Build maps of PropertyId -> Value for quick lookup

    TMap<uint64, double> SavedDoubleValues;
    if (Conn->Db->PrimitivePropertyDouble && Conn->Db->PrimitivePropertyDouble->TwinId)
    {
        TArray<FTTcPrimitivePropertyDoubleType> DoubleProps = Conn->Db->PrimitivePropertyDouble->TwinId->Filter(TwinId);
        for (const FTTcPrimitivePropertyDoubleType& Prop : DoubleProps)
        {
            SavedDoubleValues.Add(Prop.PropertyId, Prop.Value);
        }
        UE_LOG(LogTemp, Log, TEXT("GetTwinPrimitiveProperties: Found %d saved double properties"), DoubleProps.Num());
    }

    TMap<uint64, FString> SavedStringValues;
    if (Conn->Db->PrimitivePropertyString && Conn->Db->PrimitivePropertyString->TwinId)
    {
        TArray<FTTcPrimitivePropertyStringType> StringProps = Conn->Db->PrimitivePropertyString->TwinId->Filter(TwinId);
        for (const FTTcPrimitivePropertyStringType& Prop : StringProps)
        {
            SavedStringValues.Add(Prop.PropertyId, Prop.Value);
        }
        UE_LOG(LogTemp, Log, TEXT("GetTwinPrimitiveProperties: Found %d saved string properties"), StringProps.Num());
    }

    TMap<uint64, bool> SavedBoolValues;
    if (Conn->Db->PrimitivePropertyBool && Conn->Db->PrimitivePropertyBool->TwinId)
    {
        TArray<FTTcPrimitivePropertyBoolType> BoolProps = Conn->Db->PrimitivePropertyBool->TwinId->Filter(TwinId);
        for (const FTTcPrimitivePropertyBoolType& Prop : BoolProps)
        {
            SavedBoolValues.Add(Prop.PropertyId, Prop.Value);
        }
        UE_LOG(LogTemp, Log, TEXT("GetTwinPrimitiveProperties: Found %d saved bool properties"), BoolProps.Num());
    }

    TMap<uint64, int32> SavedIntegerValues;
    if (Conn->Db->PrimitivePropertyInteger && Conn->Db->PrimitivePropertyInteger->TwinId)
    {
        TArray<FTTcPrimitivePropertyIntegerType> IntProps = Conn->Db->PrimitivePropertyInteger->TwinId->Filter(TwinId);
        for (const FTTcPrimitivePropertyIntegerType& Prop : IntProps)
        {
            SavedIntegerValues.Add(Prop.PropertyId, Prop.Value);
        }
        UE_LOG(LogTemp, Log, TEXT("GetTwinPrimitiveProperties: Found %d saved integer properties"), IntProps.Num());
    }

    TMap<uint64, float> SavedFloatValues;
    if (Conn->Db->PrimitivePropertyFloat && Conn->Db->PrimitivePropertyFloat->TwinId)
    {
        TArray<FTTcPrimitivePropertyFloatType> FloatProps = Conn->Db->PrimitivePropertyFloat->TwinId->Filter(TwinId);
        for (const FTTcPrimitivePropertyFloatType& Prop : FloatProps)
        {
            SavedFloatValues.Add(Prop.PropertyId, Prop.Value);
        }
        UE_LOG(LogTemp, Log, TEXT("GetTwinPrimitiveProperties: Found %d saved float properties"), FloatProps.Num());
    }

    TMap<uint64, int64> SavedLongValues;
    if (Conn->Db->PrimitivePropertyLong && Conn->Db->PrimitivePropertyLong->TwinId)
    {
        TArray<FTTcPrimitivePropertyLongType> LongProps = Conn->Db->PrimitivePropertyLong->TwinId->Filter(TwinId);
        for (const FTTcPrimitivePropertyLongType& Prop : LongProps)
        {
            SavedLongValues.Add(Prop.PropertyId, Prop.Value);
        }
        UE_LOG(LogTemp, Log, TEXT("GetTwinPrimitiveProperties: Found %d saved long properties"), LongProps.Num());
    }

    TMap<uint64, int16> SavedShortValues;
    if (Conn->Db->PrimitivePropertyShort && Conn->Db->PrimitivePropertyShort->TwinId)
    {
        TArray<FTTcPrimitivePropertyShortType> ShortProps = Conn->Db->PrimitivePropertyShort->TwinId->Filter(TwinId);
        for (const FTTcPrimitivePropertyShortType& Prop : ShortProps)
        {
            SavedShortValues.Add(Prop.PropertyId, Prop.Value);
        }
        UE_LOG(LogTemp, Log, TEXT("GetTwinPrimitiveProperties: Found %d saved short properties"), ShortProps.Num());
    }

    TMap<uint64, FSpacetimeDBTimestamp> SavedDateTimeValues;
    if (Conn->Db->PrimitivePropertyDateTime && Conn->Db->PrimitivePropertyDateTime->TwinId)
    {
        TArray<FTTcPrimitivePropertyDateTimeType> DateTimeProps = Conn->Db->PrimitivePropertyDateTime->TwinId->Filter(TwinId);
        for (const FTTcPrimitivePropertyDateTimeType& Prop : DateTimeProps)
        {
            SavedDateTimeValues.Add(Prop.PropertyId, Prop.Value);
        }
        UE_LOG(LogTemp, Log, TEXT("GetTwinPrimitiveProperties: Found %d saved datetime properties"), DateTimeProps.Num());
    }

    TMap<uint64, FSpacetimeDBTimestamp> SavedDateValues;
    if (Conn->Db->PrimitivePropertyDate && Conn->Db->PrimitivePropertyDate->TwinId)
    {
        TArray<FTTcPrimitivePropertyDateType> DateProps = Conn->Db->PrimitivePropertyDate->TwinId->Filter(TwinId);
        for (const FTTcPrimitivePropertyDateType& Prop : DateProps)
        {
            SavedDateValues.Add(Prop.PropertyId, Prop.Value);
        }
        UE_LOG(LogTemp, Log, TEXT("GetTwinPrimitiveProperties: Found %d saved date properties"), DateProps.Num());
    }

    TMap<uint64, FSpacetimeDBTimestamp> SavedTimeValues;
    if (Conn->Db->PrimitivePropertyTime && Conn->Db->PrimitivePropertyTime->TwinId)
    {
        TArray<FTTcPrimitivePropertyTimeType> TimeProps = Conn->Db->PrimitivePropertyTime->TwinId->Filter(TwinId);
        for (const FTTcPrimitivePropertyTimeType& Prop : TimeProps)
        {
            SavedTimeValues.Add(Prop.PropertyId, Prop.Value);
        }
        UE_LOG(LogTemp, Log, TEXT("GetTwinPrimitiveProperties: Found %d saved time properties"), TimeProps.Num());
    }

    TMap<uint64, FSpacetimeDBTimeDuration> SavedDurationValues;
    if (Conn->Db->PrimitivePropertyDuration && Conn->Db->PrimitivePropertyDuration->TwinId)
    {
        TArray<FTTcPrimitivePropertyDurationType> DurationProps = Conn->Db->PrimitivePropertyDuration->TwinId->Filter(TwinId);
        for (const FTTcPrimitivePropertyDurationType& Prop : DurationProps)
        {
            SavedDurationValues.Add(Prop.PropertyId, Prop.Value);
        }
        UE_LOG(LogTemp, Log, TEXT("GetTwinPrimitiveProperties: Found %d saved duration properties"), DurationProps.Num());
    }

    TMap<uint64, FString> SavedDecimalValues;
    if (Conn->Db->PrimitivePropertyDecimal && Conn->Db->PrimitivePropertyDecimal->TwinId)
    {
        TArray<FTTcPrimitivePropertyDecimalType> DecimalProps = Conn->Db->PrimitivePropertyDecimal->TwinId->Filter(TwinId);
        for (const FTTcPrimitivePropertyDecimalType& Prop : DecimalProps)
        {
            SavedDecimalValues.Add(Prop.PropertyId, Prop.Value);
        }
        UE_LOG(LogTemp, Log, TEXT("GetTwinPrimitiveProperties: Found %d saved decimal properties"), DecimalProps.Num());
    }

    TMap<uint64, FString> SavedUuidValues;
    if (Conn->Db->PrimitivePropertyUuid && Conn->Db->PrimitivePropertyUuid->TwinId)
    {
        TArray<FTTcPrimitivePropertyUuidType> UuidProps = Conn->Db->PrimitivePropertyUuid->TwinId->Filter(TwinId);
        for (const FTTcPrimitivePropertyUuidType& Prop : UuidProps)
        {
            SavedUuidValues.Add(Prop.PropertyId, Prop.Value);
        }
        UE_LOG(LogTemp, Log, TEXT("GetTwinPrimitiveProperties: Found %d saved uuid properties"), UuidProps.Num());
    }

    TMap<uint64, TArray<uint8>> SavedBytesValues;
    if (Conn->Db->PrimitivePropertyBytes && Conn->Db->PrimitivePropertyBytes->TwinId)
    {
        TArray<FTTcPrimitivePropertyBytesType> BytesProps = Conn->Db->PrimitivePropertyBytes->TwinId->Filter(TwinId);
        for (const FTTcPrimitivePropertyBytesType& Prop : BytesProps)
        {
            SavedBytesValues.Add(Prop.PropertyId, Prop.Value);
        }
        UE_LOG(LogTemp, Log, TEXT("GetTwinPrimitiveProperties: Found %d saved bytes properties"), BytesProps.Num());
    }

    TMap<uint64, int8> SavedByteValues;
    if (Conn->Db->PrimitivePropertyByte && Conn->Db->PrimitivePropertyByte->TwinId)
    {
        TArray<FTTcPrimitivePropertyByteType> ByteProps = Conn->Db->PrimitivePropertyByte->TwinId->Filter(TwinId);
        for (const FTTcPrimitivePropertyByteType& Prop : ByteProps)
        {
            SavedByteValues.Add(Prop.PropertyId, Prop.Value);
        }
        UE_LOG(LogTemp, Log, TEXT("GetTwinPrimitiveProperties: Found %d saved byte properties"), ByteProps.Num());
    }

    TMap<uint64, uint8> SavedUnsignedByteValues;
    if (Conn->Db->PrimitivePropertyUnsignedByte && Conn->Db->PrimitivePropertyUnsignedByte->TwinId)
    {
        TArray<FTTcPrimitivePropertyUnsignedByteType> UnsignedByteProps = Conn->Db->PrimitivePropertyUnsignedByte->TwinId->Filter(TwinId);
        for (const FTTcPrimitivePropertyUnsignedByteType& Prop : UnsignedByteProps)
        {
            SavedUnsignedByteValues.Add(Prop.PropertyId, Prop.Value);
        }
        UE_LOG(LogTemp, Log, TEXT("GetTwinPrimitiveProperties: Found %d saved unsigned byte properties"), UnsignedByteProps.Num());
    }

    TMap<uint64, uint32> SavedUnsignedIntegerValues;
    if (Conn->Db->PrimitivePropertyUnsignedInteger && Conn->Db->PrimitivePropertyUnsignedInteger->TwinId)
    {
        TArray<FTTcPrimitivePropertyUnsignedIntegerType> UnsignedIntegerProps = Conn->Db->PrimitivePropertyUnsignedInteger->TwinId->Filter(TwinId);
        for (const FTTcPrimitivePropertyUnsignedIntegerType& Prop : UnsignedIntegerProps)
        {
            SavedUnsignedIntegerValues.Add(Prop.PropertyId, Prop.Value);
        }
        UE_LOG(LogTemp, Log, TEXT("GetTwinPrimitiveProperties: Found %d saved unsigned integer properties"), UnsignedIntegerProps.Num());
    }

    TMap<uint64, uint64> SavedUnsignedLongValues;
    if (Conn->Db->PrimitivePropertyUnsignedLong && Conn->Db->PrimitivePropertyUnsignedLong->TwinId)
    {
        TArray<FTTcPrimitivePropertyUnsignedLongType> UnsignedLongProps = Conn->Db->PrimitivePropertyUnsignedLong->TwinId->Filter(TwinId);
        for (const FTTcPrimitivePropertyUnsignedLongType& Prop : UnsignedLongProps)
        {
            SavedUnsignedLongValues.Add(Prop.PropertyId, Prop.Value);
        }
        UE_LOG(LogTemp, Log, TEXT("GetTwinPrimitiveProperties: Found %d saved unsigned long properties"), UnsignedLongProps.Num());
    }

    TMap<uint64, uint16> SavedUnsignedShortValues;
    if (Conn->Db->PrimitivePropertyUnsignedShort && Conn->Db->PrimitivePropertyUnsignedShort->TwinId)
    {
        TArray<FTTcPrimitivePropertyUnsignedShortType> UnsignedShortProps = Conn->Db->PrimitivePropertyUnsignedShort->TwinId->Filter(TwinId);
        for (const FTTcPrimitivePropertyUnsignedShortType& Prop : UnsignedShortProps)
        {
            SavedUnsignedShortValues.Add(Prop.PropertyId, Prop.Value);
        }
        UE_LOG(LogTemp, Log, TEXT("GetTwinPrimitiveProperties: Found %d saved unsigned short properties"), UnsignedShortProps.Num());
    }

    // Query saved complex properties for this twin
    TMap<FString, FTTcComplexValueType> SavedComplexProperties;
    if (Conn->Db->ComplexProperty && Conn->Db->ComplexProperty->TwinId)
    {
        TArray<FTTcComplexPropertyType> ComplexProps = Conn->Db->ComplexProperty->TwinId->Filter(TwinId);
        for (const FTTcComplexPropertyType& ComplexProp : ComplexProps)
        {
            if (!ScopedPropertyIds.Contains(ComplexProp.PropertyId)) continue;
            SavedComplexProperties.Add(ComplexProp.Name, ComplexProp.Value);
            UE_LOG(LogTemp, Log, TEXT("GetTwinPrimitiveProperties: Found saved complex property '%s' for twin '%s'"),
                *ComplexProp.Name, *TwinId);
        }
    }

    for (const FTTcDtdlPropertyType& DtdlPropertyTypeRef : AllProperties)
    {
        /*if (Conn->Db->TwinProperty && Conn->Db->TwinProperty->DtdlPropertyId)
        {
            TArray<FTTcTwinPropertyType> TwinProperties = Conn->Db->TwinProperty->DtdlPropertyId->Filter(DtdlPropertyTypeRef.Id);
            for (const FTTcTwinPropertyType& TwinPropertyType : TwinProperties)
            {
                if (TwinPropertyType.TwinId == TwinId)
                {


                    if ()
                }
            }
        }*/

        // Handle non-primitive schema types (enum, map, object, geospatial, array)
        if (!DtdlPropertyTypeRef.Schema.IsPrimitive())
        {
            // Handle Enum type specifically - extract available values
            if (DtdlPropertyTypeRef.Schema.Tag == ETTcSchemaValueTag::Enum)
            {
                FTTcSchemaEnumType EnumSchema = DtdlPropertyTypeRef.Schema.GetAsEnum();
                TArray<FString> OptionNames;
                TArray<FString> OptionValues;
                ETTcEnumValueTag EnumType = ETTcEnumValueTag::String;

                // Extract enum values from schema
                if (EnumSchema.EnumValues.IsString())
                {
                    EnumType = ETTcEnumValueTag::String;
                    TArray<FTTcStringEnumValueType> StringValues = EnumSchema.EnumValues.GetAsString();
                    for (const FTTcStringEnumValueType& EnumVal : StringValues)
                    {
                        OptionNames.Add(EnumVal.Name);
                        OptionValues.Add(EnumVal.Value);
                    }
                }
                else if (EnumSchema.EnumValues.IsInteger())
                {
                    EnumType = ETTcEnumValueTag::Integer;
                    TArray<FTTcIntegerEnumValueType> IntValues = EnumSchema.EnumValues.GetAsInteger();
                    for (const FTTcIntegerEnumValueType& EnumVal : IntValues)
                    {
                        OptionNames.Add(EnumVal.Name);
                        OptionValues.Add(FString::FromInt(EnumVal.Value));
                    }
                }

                UE_LOG(LogTemp, Log, TEXT("GetTwinPrimitiveProperties: Adding enum property '%s' with %d options"),
                    *DtdlPropertyTypeRef.Name, OptionNames.Num());

                // Check if there's a saved value for this enum property
                TArray<FTTcEnumValueType> Data;
                FString SelectedValue = OptionValues.Num() > 0 ? OptionValues[0] : TEXT(""); // Default to first option

                if (FTTcComplexValueType* SavedValue = SavedComplexProperties.Find(DtdlPropertyTypeRef.Name))
                {
                    if (SavedValue->IsEnum())
                    {
                        FTTcEnumValueType EnumVal = SavedValue->GetAsEnum();
                        Data.Add(EnumVal);
                        // Extract the selected value from the saved enum
                        if (EnumVal.IsString())
                        {
                            SelectedValue = EnumVal.GetAsString().Value;
                        }
                        else if (EnumVal.IsInteger())
                        {
                            SelectedValue = FString::FromInt(EnumVal.GetAsInteger().Value);
                        }
                        UE_LOG(LogTemp, Log, TEXT("GetTwinPrimitiveProperties: Loaded saved enum value '%s' for property '%s'"),
                            *SelectedValue, *DtdlPropertyTypeRef.Name);
                    }
                }

                OutPropertiesCollection.AddEnum(DtdlPropertyTypeRef.Name, Data, EnumType, OptionNames, OptionValues, SelectedValue);
                continue;
            }

            // Handle Array type
            if (DtdlPropertyTypeRef.Schema.Tag == ETTcSchemaValueTag::Array)
            {
                UE_LOG(LogTemp, Log, TEXT("GetTwinPrimitiveProperties: Adding array property '%s'"),
                    *DtdlPropertyTypeRef.Name);

                OutPropertiesCollection.AddArray(DtdlPropertyTypeRef.Name,
                    ArrayValueFor(DtdlPropertyTypeRef.Schema.GetAsArray(), SavedComplexProperties.Find(DtdlPropertyTypeRef.Name)));
                continue;
            }

            // Handle Map type
            if (DtdlPropertyTypeRef.Schema.Tag == ETTcSchemaValueTag::Map)
            {
                UE_LOG(LogTemp, Log, TEXT("GetTwinPrimitiveProperties: Adding map property '%s'"),
                    *DtdlPropertyTypeRef.Name);

                // Check if there's a saved value for this map property
                TArray<FTTcStringStringPairType> EmptyPairs;
                FTTcMapValueType MapData = FTTcMapValueType::String(EmptyPairs); // Default empty
                if (FTTcComplexValueType* SavedValue = SavedComplexProperties.Find(DtdlPropertyTypeRef.Name))
                {
                    if (SavedValue->IsMap())
                    {
                        MapData = SavedValue->GetAsMap();
                        UE_LOG(LogTemp, Log, TEXT("GetTwinPrimitiveProperties: Loaded saved map value for property '%s'"),
                            *DtdlPropertyTypeRef.Name);
                    }
                }

                OutPropertiesCollection.AddMap(DtdlPropertyTypeRef.Name, MapData);
                continue;
            }

            // Handle Geospatial type
            if (DtdlPropertyTypeRef.Schema.Tag == ETTcSchemaValueTag::Geospatial)
            {
                UE_LOG(LogTemp, Log, TEXT("GetTwinPrimitiveProperties: Adding geospatial property '%s'"),
                    *DtdlPropertyTypeRef.Name);

                // Check if there's a saved value for this geospatial property
                if (FTTcComplexValueType* SavedValue = SavedComplexProperties.Find(DtdlPropertyTypeRef.Name))
                {
                    if (SavedValue->IsGeospatial())
                    {
                        OutPropertiesCollection.AddGeospatial(DtdlPropertyTypeRef.Name, SavedValue->GetAsGeospatial());
                        UE_LOG(LogTemp, Log, TEXT("GetTwinPrimitiveProperties: Loaded saved geospatial value for property '%s'"),
                            *DtdlPropertyTypeRef.Name);
                        continue;
                    }
                }

                // Create default Point at origin if no saved value
                OutPropertiesCollection.AddGeospatialPoint(DtdlPropertyTypeRef.Name, 0.0, 0.0, 0.0, false);
                continue;
            }

            // Handle remaining non-primitive types as string placeholders
            FString SchemaTypeName;
            switch (DtdlPropertyTypeRef.Schema.Tag)
            {
                case ETTcSchemaValueTag::Object:
                    SchemaTypeName = TEXT("[Object]");
                    break;
                case ETTcSchemaValueTag::ScaledDecimal:
                    SchemaTypeName = TEXT("[ScaledDecimal]");
                    break;
                default:
                    SchemaTypeName = TEXT("[Complex]");
                    break;
            }

            UE_LOG(LogTemp, Log, TEXT("GetTwinPrimitiveProperties: Adding non-primitive property '%s' as %s"),
                *DtdlPropertyTypeRef.Name, *SchemaTypeName);

            // Add as string property with type indicator
            FTTcPrimitivePropertyStringType StringValue = FTTcPrimitivePropertyStringType();
            StringValue.Value = SchemaTypeName;
            OutPropertiesCollection.AddString(DtdlPropertyTypeRef.Name, StringValue);
            continue;
        }

        ETTcPrimitiveSchemaTypeType PrimitiveTypeType = DtdlPropertyTypeRef.Schema.GetAsPrimitive();

        // Look up TwinProperty.PropertyId by Name (not DtdlProperty.Id)
        uint64 PropertyId = 0;
        if (uint64* FoundPropertyId = NameToPropertyId.Find(DtdlPropertyTypeRef.Name))
        {
            PropertyId = *FoundPropertyId;
        }

        if (PrimitiveTypeType == ETTcPrimitiveSchemaTypeType::Boolean) {
            FTTcPrimitivePropertyBoolType BoolValue = FTTcPrimitivePropertyBoolType();
            if (PropertyId != 0)
            {
                if (bool* SavedValue = SavedBoolValues.Find(PropertyId))
                {
                    BoolValue.Value = *SavedValue;
                }
            }
            OutPropertiesCollection.AddBool(DtdlPropertyTypeRef.Name, BoolValue);
        }
        else if (PrimitiveTypeType == ETTcPrimitiveSchemaTypeType::Byte) {
            FTTcPrimitivePropertyByteType ByteValue = FTTcPrimitivePropertyByteType();
            if (PropertyId != 0)
            {
                if (int8* SavedValue = SavedByteValues.Find(PropertyId))
                {
                    ByteValue.Value = *SavedValue;
                    UE_LOG(LogTemp, Log, TEXT("GetTwinPrimitiveProperties: FOUND Byte value for '%s'"), *DtdlPropertyTypeRef.Name);
                }
            }
            OutPropertiesCollection.AddByte(DtdlPropertyTypeRef.Name, ByteValue);
        }
        else if (PrimitiveTypeType == ETTcPrimitiveSchemaTypeType::Bytes) {
            FTTcPrimitivePropertyBytesType BytesValue = FTTcPrimitivePropertyBytesType();
            if (PropertyId != 0)
            {
                if (TArray<uint8>* SavedValue = SavedBytesValues.Find(PropertyId))
                {
                    BytesValue.Value = *SavedValue;
                    UE_LOG(LogTemp, Log, TEXT("GetTwinPrimitiveProperties: FOUND Bytes value for '%s'"), *DtdlPropertyTypeRef.Name);
                }
            }
            OutPropertiesCollection.AddBytes(DtdlPropertyTypeRef.Name, BytesValue);
        }
        else if (PrimitiveTypeType == ETTcPrimitiveSchemaTypeType::Date) {
            FTTcPrimitivePropertyDateType DateValue = FTTcPrimitivePropertyDateType();
            if (PropertyId != 0)
            {
                if (FSpacetimeDBTimestamp* SavedValue = SavedDateValues.Find(PropertyId))
                {
                    DateValue.Value = *SavedValue;
                    UE_LOG(LogTemp, Log, TEXT("GetTwinPrimitiveProperties: FOUND Date value for '%s'"), *DtdlPropertyTypeRef.Name);
                }
            }
            OutPropertiesCollection.AddDate(DtdlPropertyTypeRef.Name, DateValue);
        }
        else if (PrimitiveTypeType == ETTcPrimitiveSchemaTypeType::DateTime) {
            FTTcPrimitivePropertyDateTimeType DateTimeValue = FTTcPrimitivePropertyDateTimeType();
            if (PropertyId != 0)
            {
                if (FSpacetimeDBTimestamp* SavedValue = SavedDateTimeValues.Find(PropertyId))
                {
                    DateTimeValue.Value = *SavedValue;
                    UE_LOG(LogTemp, Log, TEXT("GetTwinPrimitiveProperties: FOUND DateTime value for '%s'"), *DtdlPropertyTypeRef.Name);
                }
            }
            OutPropertiesCollection.AddDateTime(DtdlPropertyTypeRef.Name, DateTimeValue);
        }
        else if (PrimitiveTypeType == ETTcPrimitiveSchemaTypeType::Decimal) {
            FTTcPrimitivePropertyDecimalType DecimalValue = FTTcPrimitivePropertyDecimalType();
            if (PropertyId != 0)
            {
                if (FString* SavedValue = SavedDecimalValues.Find(PropertyId))
                {
                    DecimalValue.Value = *SavedValue;
                    UE_LOG(LogTemp, Log, TEXT("GetTwinPrimitiveProperties: FOUND Decimal value for '%s': '%s'"), *DtdlPropertyTypeRef.Name, **SavedValue);
                }
            }
            OutPropertiesCollection.AddDecimal(DtdlPropertyTypeRef.Name, DecimalValue);
        }
        else if (PrimitiveTypeType == ETTcPrimitiveSchemaTypeType::Double) {
            FTTcPrimitivePropertyDoubleType DoubleValue = FTTcPrimitivePropertyDoubleType();
            if (PropertyId != 0)
            {
                if (double* SavedValue = SavedDoubleValues.Find(PropertyId))
                {
                    DoubleValue.Value = *SavedValue;
                    UE_LOG(LogTemp, Log, TEXT("GetTwinPrimitiveProperties: FOUND Double value for '%s': %f"), *DtdlPropertyTypeRef.Name, *SavedValue);
                }
            }
            OutPropertiesCollection.AddDouble(DtdlPropertyTypeRef.Name, DoubleValue);
        }
        else if (PrimitiveTypeType == ETTcPrimitiveSchemaTypeType::Duration) {
            FTTcPrimitivePropertyDurationType DurationValue = FTTcPrimitivePropertyDurationType();
            if (PropertyId != 0)
            {
                if (FSpacetimeDBTimeDuration* SavedValue = SavedDurationValues.Find(PropertyId))
                {
                    DurationValue.Value = *SavedValue;
                    UE_LOG(LogTemp, Log, TEXT("GetTwinPrimitiveProperties: FOUND Duration value for '%s'"), *DtdlPropertyTypeRef.Name);
                }
            }
            OutPropertiesCollection.AddDuration(DtdlPropertyTypeRef.Name, DurationValue);
        }
        else if (PrimitiveTypeType == ETTcPrimitiveSchemaTypeType::Float) {
            FTTcPrimitivePropertyFloatType FloatValue = FTTcPrimitivePropertyFloatType();
            if (PropertyId != 0)
            {
                if (float* SavedValue = SavedFloatValues.Find(PropertyId))
                {
                    FloatValue.Value = *SavedValue;
                }
            }
            OutPropertiesCollection.AddFloat(DtdlPropertyTypeRef.Name, FloatValue);
        }
        else if (PrimitiveTypeType == ETTcPrimitiveSchemaTypeType::Integer) {
            FTTcPrimitivePropertyIntegerType IntegerValue = FTTcPrimitivePropertyIntegerType();
            if (PropertyId != 0)
            {
                if (int32* SavedValue = SavedIntegerValues.Find(PropertyId))
                {
                    IntegerValue.Value = *SavedValue;
                }
            }
            OutPropertiesCollection.AddInteger(DtdlPropertyTypeRef.Name, IntegerValue);
        }
        else if (PrimitiveTypeType == ETTcPrimitiveSchemaTypeType::Long) {
            FTTcPrimitivePropertyLongType LongValue = FTTcPrimitivePropertyLongType();
            if (PropertyId != 0)
            {
                if (int64* SavedValue = SavedLongValues.Find(PropertyId))
                {
                    LongValue.Value = *SavedValue;
                }
            }
            OutPropertiesCollection.AddLong(DtdlPropertyTypeRef.Name, LongValue);
        }
        else if (PrimitiveTypeType == ETTcPrimitiveSchemaTypeType::Short) {
            FTTcPrimitivePropertyShortType ShortValue = FTTcPrimitivePropertyShortType();
            if (PropertyId != 0)
            {
                if (int16* SavedValue = SavedShortValues.Find(PropertyId))
                {
                    ShortValue.Value = *SavedValue;
                }
            }
            OutPropertiesCollection.AddShort(DtdlPropertyTypeRef.Name, ShortValue);
        }
        else if (PrimitiveTypeType == ETTcPrimitiveSchemaTypeType::String) {
            FTTcPrimitivePropertyStringType StringValue = FTTcPrimitivePropertyStringType();
            if (PropertyId != 0)
            {
                if (FString* SavedValue = SavedStringValues.Find(PropertyId))
                {
                    StringValue.Value = *SavedValue;
                    UE_LOG(LogTemp, Log, TEXT("GetTwinPrimitiveProperties: FOUND String value for '%s': '%s'"), *DtdlPropertyTypeRef.Name, **SavedValue);
                }
            }
            OutPropertiesCollection.AddString(DtdlPropertyTypeRef.Name, StringValue);
        }
        else if (PrimitiveTypeType == ETTcPrimitiveSchemaTypeType::Time) {
            FTTcPrimitivePropertyTimeType TimeValue = FTTcPrimitivePropertyTimeType();
            if (PropertyId != 0)
            {
                if (FSpacetimeDBTimestamp* SavedValue = SavedTimeValues.Find(PropertyId))
                {
                    TimeValue.Value = *SavedValue;
                    UE_LOG(LogTemp, Log, TEXT("GetTwinPrimitiveProperties: FOUND Time value for '%s'"), *DtdlPropertyTypeRef.Name);
                }
            }
            OutPropertiesCollection.AddTime(DtdlPropertyTypeRef.Name, TimeValue);
        }
        else if (PrimitiveTypeType == ETTcPrimitiveSchemaTypeType::UnsignedByte) {
            FTTcPrimitivePropertyUnsignedByteType UnsignedByteValue = FTTcPrimitivePropertyUnsignedByteType();
            if (PropertyId != 0)
            {
                if (uint8* SavedValue = SavedUnsignedByteValues.Find(PropertyId))
                {
                    UnsignedByteValue.Value = *SavedValue;
                    UE_LOG(LogTemp, Log, TEXT("GetTwinPrimitiveProperties: FOUND UnsignedByte value for '%s'"), *DtdlPropertyTypeRef.Name);
                }
            }
            OutPropertiesCollection.AddUnsignedByte(DtdlPropertyTypeRef.Name, UnsignedByteValue);
        }
        else if (PrimitiveTypeType == ETTcPrimitiveSchemaTypeType::UnsignedInteger) {
            FTTcPrimitivePropertyUnsignedIntegerType UnsignedIntegerValue = FTTcPrimitivePropertyUnsignedIntegerType();
            if (PropertyId != 0)
            {
                if (uint32* SavedValue = SavedUnsignedIntegerValues.Find(PropertyId))
                {
                    UnsignedIntegerValue.Value = *SavedValue;
                    UE_LOG(LogTemp, Log, TEXT("GetTwinPrimitiveProperties: FOUND UnsignedInteger value for '%s'"), *DtdlPropertyTypeRef.Name);
                }
            }
            OutPropertiesCollection.AddUnsignedInteger(DtdlPropertyTypeRef.Name, UnsignedIntegerValue);
        }
        else if (PrimitiveTypeType == ETTcPrimitiveSchemaTypeType::UnsignedLong) {
            FTTcPrimitivePropertyUnsignedLongType UnsignedLongValue = FTTcPrimitivePropertyUnsignedLongType();
            if (PropertyId != 0)
            {
                if (uint64* SavedValue = SavedUnsignedLongValues.Find(PropertyId))
                {
                    UnsignedLongValue.Value = *SavedValue;
                    UE_LOG(LogTemp, Log, TEXT("GetTwinPrimitiveProperties: FOUND UnsignedLong value for '%s'"), *DtdlPropertyTypeRef.Name);
                }
            }
            OutPropertiesCollection.AddUnsignedLong(DtdlPropertyTypeRef.Name, UnsignedLongValue);
        }
        else if (PrimitiveTypeType == ETTcPrimitiveSchemaTypeType::UnsignedShort) {
            FTTcPrimitivePropertyUnsignedShortType UnsignedShortValue = FTTcPrimitivePropertyUnsignedShortType();
            if (PropertyId != 0)
            {
                if (uint16* SavedValue = SavedUnsignedShortValues.Find(PropertyId))
                {
                    UnsignedShortValue.Value = *SavedValue;
                    UE_LOG(LogTemp, Log, TEXT("GetTwinPrimitiveProperties: FOUND UnsignedShort value for '%s'"), *DtdlPropertyTypeRef.Name);
                }
            }
            OutPropertiesCollection.AddUnsignedShort(DtdlPropertyTypeRef.Name, UnsignedShortValue);
        }
        else if (PrimitiveTypeType == ETTcPrimitiveSchemaTypeType::Uuid) {
            FTTcPrimitivePropertyUuidType UuidValue = FTTcPrimitivePropertyUuidType();
            if (PropertyId != 0)
            {
                if (FString* SavedValue = SavedUuidValues.Find(PropertyId))
                {
                    UuidValue.Value = *SavedValue;
                    UE_LOG(LogTemp, Log, TEXT("GetTwinPrimitiveProperties: FOUND Uuid value for '%s': '%s'"), *DtdlPropertyTypeRef.Name, **SavedValue);
                }
            }
            OutPropertiesCollection.AddUuid(DtdlPropertyTypeRef.Name, UuidValue);
        }
    }
}

void USTDBFunctionLibrary::GetTwinRelationships(const FString& TwinId, TArray<FTTcTwinRelationshipInstanceType>& OutRelationships, const FString& OptionalConnectionName)
{
    const FString ConnectionName = FSTDBHelperUtilities::ResolveConnectionName(OptionalConnectionName);

    OutRelationships.Empty();

    USTDBConnectionManager* ConnectionManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
    if (!ConnectionManager)
    {
        UE_LOG(LogTemp, Error, TEXT("GetTwinRelationships: Could not get STDBConnectionManager."));
        return;
    }

    // Get the correct connection and cache
    UTTcDbConnection* Conn = ConnectionManager->GetCoreConnection(ConnectionName);
    if (!Conn || !Conn->Db)
    {
        UE_LOG(LogTemp, Error, TEXT("GetTwinRelationships: Invalid Connection or Db for ID '%s'"), *ConnectionName);
        return;
    }

    // Check if the table and its indexes exist
    if (!Conn->Db->TwinRelationshipInstance ||
        !Conn->Db->TwinRelationshipInstance->SourceTwinId || // Assumes index named 'SourceTwinId'
        !Conn->Db->TwinRelationshipInstance->TargetTwinId)   // Assumes index named 'TargetTwinId'
    {
        UE_LOG(LogTemp, Error, TEXT("GetTwinRelationships: TwinRelationshipInstance table or its indexes are not available in the cache."));
        return;
    }

    // Use a TSet to prevent duplicates (e.g., a relationship from a twin to itself)
    TSet<FTTcTwinRelationshipInstanceType> FoundRelationships;

    // Get all OUTGOING relationships (where this twin is the source)
    // Assumes you have an index on the 'SourceTwinId' column
    TArray<FTTcTwinRelationshipInstanceType> Outgoing = Conn->Db->TwinRelationshipInstance->SourceTwinId->Filter(TwinId);
    FoundRelationships.Append(Outgoing);

    // Get all INCOMING relationships (where this twin is the target)
    // Assumes you have an index on the 'TargetTwinId' column
    TArray<FTTcTwinRelationshipInstanceType> Incoming = Conn->Db->TwinRelationshipInstance->TargetTwinId->Filter(TwinId);
    FoundRelationships.Append(Incoming);

    // Convert the TSet back to a TArray for the output
    OutRelationships = FoundRelationships.Array();

    UE_LOG(LogTemp, Log, TEXT("GetTwinRelationships: Found %d total relationships for TwinId '%s'"), OutRelationships.Num(), *TwinId);
}

bool USTDBFunctionLibrary::GetProjectGeoLocation(double& Latitude, double& Longitude, double& Altitude, const FString& OptionalConnectionName)
{
    const FString ConnectionName = FSTDBHelperUtilities::ResolveConnectionName(OptionalConnectionName);

    USTDBConnectionManager* ConnectionManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>();

    if (!ConnectionManager)
    {
        UE_LOG(LogTemp, Error, TEXT("GetProjectGeoLocation: Could not get STDBConnectionManager."));
        return false;
    }

    UTTcDbConnection* Conn = ConnectionManager->GetCoreConnection(ConnectionName);
    if (!Conn || !Conn->Db)
    {
        UE_LOG(LogTemp, Error, TEXT("GetProjectGeoLocation: Invalid Connection or Db for ID '%s'"), *ConnectionName);
        return false;
    }

    // Try new ProjectConfig table first
    if (Conn->Db->ProjectConfig)
    {
        FTTcProjectConfigType Config = Conn->Db->ProjectConfig->ConfigId->Find(0);

        if (Config.ProjectLocation.IsStatic())
        {
            FTTcStaticLocationType Loc = Config.ProjectLocation.GetAsStatic();
            Latitude = Loc.Latitude;
            Longitude = Loc.Longitude;
            Altitude = Loc.Altitude;
            return true;
        }

        if (Config.ProjectLocation.IsTwinReference())
        {
            FTTcTwinLocationReferenceType Ref = Config.ProjectLocation.GetAsTwinReference();
            // Look up the referenced twin's pose in twin_position (the metadata
            // geo_location_* columns are unwritten since the spatial move)
            if (Conn->Db->TurbotwinMetadata && Conn->Db->TwinPosition)
            {
                FTTcTurboTwinMetadataType Meta = Conn->Db->TurbotwinMetadata->TwinId->Find(Ref.TwinId);
                if (Meta.LocationMode == ETTcLocationModeType::Static)
                {
                    const FTTcTwinPositionType Pose = Conn->Db->TwinPosition->TwinId->Find(Ref.TwinId);
                    Latitude = Pose.Latitude;
                    Longitude = Pose.Longitude;
                    Altitude = Pose.Elevation;
                    return (Latitude != 0.0 || Longitude != 0.0 || Altitude != 0.0);
                }
            }
            UE_LOG(LogTemp, Warning, TEXT("GetProjectGeoLocation: TwinReference '%s' not found or has no static location"), *Ref.TwinId);
            return false;
        }

        // Mode is None (or table had no rows — Find returns default with Tag=None)
        // Fall through to legacy SystemConfig path
    }

    // Fallback: legacy SystemConfig path (backward compat for un-migrated databases)
    if (Conn->Db->SystemConfig)
    {
        FTTcSystemConfigType LatitudeVal = Conn->Db->SystemConfig->ConfigKey->Find("Latitude");
        FTTcSystemConfigType LongitudeVal = Conn->Db->SystemConfig->ConfigKey->Find("Longitude");
        FTTcSystemConfigType AltitudeVal = Conn->Db->SystemConfig->ConfigKey->Find("Altitude");

        Latitude = FCString::Atod(*LatitudeVal.ConfigValue);
        Longitude = FCString::Atod(*LongitudeVal.ConfigValue);
        Altitude = FCString::Atod(*AltitudeVal.ConfigValue);

        bool bHasValidGeo = (Latitude != 0.0 || Longitude != 0.0 || Altitude != 0.0);
        if (bHasValidGeo)
        {
            UE_LOG(LogTemp, Warning, TEXT("GetProjectGeoLocation: Using legacy SystemConfig geo keys (consider migrating to ProjectConfig)"));
            return true;
        }
    }

    return false;
}

bool USTDBFunctionLibrary::GetStaticTwinMeanGeoLocation(double& Latitude, double& Longitude, double& Altitude, const FString& OptionalConnectionName)
{
    const FString ConnectionName = FSTDBHelperUtilities::ResolveConnectionName(OptionalConnectionName);

    USTDBConnectionManager* ConnectionManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
    UTTcDbConnection* Conn = ConnectionManager ? ConnectionManager->GetCoreConnection(ConnectionName) : nullptr;
    if (!Conn || !Conn->Db || !Conn->Db->TurbotwinMetadata || !Conn->Db->TwinPosition)
    {
        return false;
    }

    // Every Static twin with a twin_position row counts (an unplaced twin has no row),
    // matching the Bevy viewer's twin_derived_origin.
    double SumLat = 0.0, SumLon = 0.0, SumAlt = 0.0;
    int32 Count = 0;
    for (const FTTcTwinPositionType& Pose : Conn->Db->TwinPosition->Iter())
    {
        const FTTcTurboTwinMetadataType Meta = Conn->Db->TurbotwinMetadata->TwinId->Find(Pose.TwinId);
        if (Meta.TwinId != Pose.TwinId || Meta.LocationMode != ETTcLocationModeType::Static)
        {
            continue;
        }
        SumLat += Pose.Latitude;
        SumLon += Pose.Longitude;
        SumAlt += Pose.Elevation;
        ++Count;
    }
    if (Count == 0)
    {
        return false;
    }
    Latitude = SumLat / Count;
    Longitude = SumLon / Count;
    Altitude = SumAlt / Count;
    return true;
}

bool USTDBFunctionLibrary::GetProjectLocationReferenceTwinId(FString& OutTwinId, const FString& OptionalConnectionName)
{
    const FString ConnectionName = FSTDBHelperUtilities::ResolveConnectionName(OptionalConnectionName);

    USTDBConnectionManager* ConnectionManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
    if (!ConnectionManager)
    {
        return false;
    }

    UTTcDbConnection* Conn = ConnectionManager->GetCoreConnection(ConnectionName);
    if (!Conn || !Conn->Db || !Conn->Db->ProjectConfig)
    {
        return false;
    }

    FTTcProjectConfigType Config = Conn->Db->ProjectConfig->ConfigId->Find(0);
    if (Config.ProjectLocation.IsTwinReference())
    {
        OutTwinId = Config.ProjectLocation.GetAsTwinReference().TwinId;
        return true;
    }

    return false;
}

void USTDBFunctionLibrary::BroadcastTwinDragCancelled(UObject* WorldContextObject, const FTTcDtdlInterfaceType& ModelData)
{
    int32 FoundCount = 0;

    // TObjectIterator iterates over ALL currently loaded UObjects in memory.
    for (TObjectIterator<UObject> It; It; ++It)
    {
        UObject* CurrentObject = *It;

        // --- Optimization ---
        // Skip default class objects, templates, and pending kill objects for performance.
        if (!IsValid(CurrentObject))
        {
            continue;
        }

        // Check if the current object implements the ITurboTwinListener interface
        ITurboTwinListener* TwinInterface = Cast<ITurboTwinListener>(CurrentObject);

        if (TwinInterface)
        {
            // Execute the desired BlueprintNativeEvent
            // We are using OnTwinDragCancelled as the event to broadcast.
            TwinInterface->Execute_OnTwinDragCancelled(CurrentObject, ModelData);
            FoundCount++;
        }
    }

    // Log the result of the global broadcast.
    UE_LOG(LogTemp, Log, TEXT("Global Twin Interface Broadcast completed. %d objects received the event."), FoundCount);
}

void USTDBFunctionLibrary::GetSTDBModels(TArray<FTTcDtdlInterfaceType>& OutModels, const FString& OptionalConnectionName)
{
    const FString ConnectionName = FSTDBHelperUtilities::ResolveConnectionName(OptionalConnectionName);

    USTDBConnectionManager* ConnectionManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
    if (ConnectionManager) {
        UTTcDbConnection* Conn = ConnectionManager->GetCoreConnection(ConnectionName);
        if (Conn
            && Conn->Db
            && Conn->Db->DtdlInterface
            && Conn->Db->DtdlInterface->Dtmi
            )
        {
            OutModels = Conn->Db->DtdlInterface->Iter();
        }
    }
}

void USTDBFunctionLibrary::GetAllTwins(TArray<FTTcDigitalTwinType>& OutTwins, const FString& OptionalConnectionName)
{
    const FString ConnectionName = FSTDBHelperUtilities::ResolveConnectionName(OptionalConnectionName);

    OutTwins.Empty();
    USTDBConnectionManager* ConnectionManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
    if (ConnectionManager)
    {
        UTTcDbConnection* Conn = ConnectionManager->GetCoreConnection(ConnectionName);
        if (Conn && Conn->Db && Conn->Db->DigitalTwin)
        {
            OutTwins = Conn->Db->DigitalTwin->Iter();
        }
    }
}

bool USTDBFunctionLibrary::GetTwinById(const FString& TwinId, FTTcDigitalTwinType& OutTwin, const FString& OptionalConnectionName)
{
    const FString ConnectionName = FSTDBHelperUtilities::ResolveConnectionName(OptionalConnectionName);

    USTDBConnectionManager* ConnectionManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
    if (ConnectionManager)
    {
        UTTcDbConnection* Conn = ConnectionManager->GetCoreConnection(ConnectionName);
        if (Conn && Conn->Db && Conn->Db->DigitalTwin && Conn->Db->DigitalTwin->TwinId)
        {
            OutTwin = Conn->Db->DigitalTwin->TwinId->Find(TwinId);
            return !OutTwin.TwinId.IsEmpty();
        }
    }
    return false;
}

void USTDBFunctionLibrary::GetTwinsByModelId(const FString& ModelDtmi, TArray<FTTcDigitalTwinType>& OutTwins, const FString& OptionalConnectionName)
{
    const FString ConnectionName = FSTDBHelperUtilities::ResolveConnectionName(OptionalConnectionName);

    OutTwins.Empty();
    USTDBConnectionManager* ConnectionManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
    if (ConnectionManager)
    {
        UTTcDbConnection* Conn = ConnectionManager->GetCoreConnection(ConnectionName);
        if (Conn && Conn->Db && Conn->Db->DigitalTwin && Conn->Db->DigitalTwin->Dtmi)
        {
            OutTwins = Conn->Db->DigitalTwin->Dtmi->Filter(ModelDtmi);
        }
    }
}

void USTDBFunctionLibrary::GetSTDBModelByDtmi(const FString& Dtmi, FTTcDtdlInterfaceType& OutModel, const FString& OptionalConnectionName)
{
    const FString ConnectionName = FSTDBHelperUtilities::ResolveConnectionName(OptionalConnectionName);

    USTDBConnectionManager* ConnectionManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
    if (ConnectionManager) {
        UTTcDbConnection* Conn = ConnectionManager->GetCoreConnection(ConnectionName);
        if (Conn
            && Conn->Db
            && Conn->Db->DtdlInterface
            && Conn->Db->DtdlInterface->Dtmi
            )
        {
            OutModel = Conn->Db->DtdlInterface->Dtmi->Find(Dtmi);
        }
    }
}

void USTDBFunctionLibrary::GetSTDBModelTelemetry(
    const FString& ParentDtmi,
    TArray<FTTcDtdlTelemetryType>& LocalTelemetry,
    TArray<FTTcDtdlTelemetryType>& InheritedTelemetry,
    bool bFirstStep,
    const FString& OptionalConnectionName
)
{
    const FString ConnectionName = FSTDBHelperUtilities::ResolveConnectionName(OptionalConnectionName);

    // Clear outputs
    LocalTelemetry.Empty();
    InheritedTelemetry.Empty();

    // Use O(1) helper with source info to split local vs inherited
    TArray<FTelemetryWithSource> AllTelemetryWithSources = UDtdlHelperFunctionLibrary::GetAllTelemetryWithSources(
        ParentDtmi, true, ConnectionName);

    // Split by depth: 0 = local, > 0 = inherited
    for (const FTelemetryWithSource& TelemetryWithSource : AllTelemetryWithSources)
    {
        if (TelemetryWithSource.Depth == 0)
        {
            LocalTelemetry.Add(TelemetryWithSource.Telemetry);
        }
        else
        {
            InheritedTelemetry.Add(TelemetryWithSource.Telemetry);
        }
    }
}

void USTDBFunctionLibrary::GetSTDBModelRelationships(
    const FString& ParentDtmi,
    TArray<FTTcDtdlRelationshipType>& LocalRelationships,
    TArray<FTTcDtdlRelationshipType>& InheritedRelationships,
    bool bFirstStep,
    const FString& OptionalConnectionName
)
{
    const FString ConnectionName = FSTDBHelperUtilities::ResolveConnectionName(OptionalConnectionName);

    // Clear outputs
    LocalRelationships.Empty();
    InheritedRelationships.Empty();

    // Use O(1) helper with source info to split local vs inherited
    TArray<FRelationshipWithSource> AllRelationshipsWithSources = UDtdlHelperFunctionLibrary::GetAllRelationshipsWithSources(
        ParentDtmi, true, ConnectionName);

    // Split by depth: 0 = local, > 0 = inherited
    for (const FRelationshipWithSource& RelWithSource : AllRelationshipsWithSources)
    {
        if (RelWithSource.Depth == 0)
        {
            LocalRelationships.Add(RelWithSource.Relationship);
        }
        else
        {
            InheritedRelationships.Add(RelWithSource.Relationship);
        }
    }
}

void USTDBFunctionLibrary::GetSTDBModelComponents(
    const FString& ParentDtmi,
    TArray<FTTcDtdlComponentType>& LocalComponents,
    TArray<FTTcDtdlComponentType>& InheritedComponents,
    bool bFirstStep,
    const FString& OptionalConnectionName
)
{
    const FString ConnectionName = FSTDBHelperUtilities::ResolveConnectionName(OptionalConnectionName);

    // Clear outputs
    LocalComponents.Empty();
    InheritedComponents.Empty();

    // Use O(1) helper with source info to split local vs inherited
    TArray<FComponentWithSource> AllComponentsWithSources = UDtdlHelperFunctionLibrary::GetAllComponentsWithSources(
        ParentDtmi, true, ConnectionName);

    // Split by depth: 0 = local, > 0 = inherited
    for (const FComponentWithSource& CompWithSource : AllComponentsWithSources)
    {
        if (CompWithSource.Depth == 0)
        {
            LocalComponents.Add(CompWithSource.Component);
        }
        else
        {
            InheritedComponents.Add(CompWithSource.Component);
        }
    }
}

bool USTDBFunctionLibrary::AddSTDBModel(const FTTcDtdlModelType& Model, const FString& OptionalConnectionName)
{
    const FString ConnectionName = FSTDBHelperUtilities::ResolveConnectionName(OptionalConnectionName);

    UE_LOG(LogTemp, Log, TEXT("AddSTDBModel: Starting for model '%s' with %d properties"), *Model.Interface.Dtmi, Model.Properties.Num());

    // Log property schemas for debugging
    for (int32 i = 0; i < Model.Properties.Num(); i++)
    {
        const FTTcDtdlPropertyDataType& Prop = Model.Properties[i];
        FString SchemaType = TEXT("Unknown");
        if (Prop.Schema.IsPrimitive()) SchemaType = TEXT("Primitive");
        else if (Prop.Schema.IsArray()) SchemaType = TEXT("Array");
        else if (Prop.Schema.IsMap()) SchemaType = TEXT("Map");
        else if (Prop.Schema.IsEnum()) SchemaType = TEXT("Enum");
        else if (Prop.Schema.IsObject()) SchemaType = TEXT("Object");
        else if (Prop.Schema.IsGeospatial()) SchemaType = TEXT("Geospatial");

        UE_LOG(LogTemp, Log, TEXT("  Property[%d]: Name='%s', SchemaType='%s'"), i, *Prop.Name, *SchemaType);
    }

    USTDBConnectionManager* ConnectionManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
    if (ConnectionManager) {
        UTTcDbConnection* Conn = ConnectionManager->GetCoreConnection(ConnectionName);
        if (Conn)
        {
            UE_LOG(LogTemp, Log, TEXT("AddSTDBModel: Calling Reducers->AddModel"));
            Conn->Reducers->AddModel(Model);
            UE_LOG(LogTemp, Log, TEXT("AddSTDBModel: Reducer called successfully (async - waiting for server response)"));
            return true;
        }
        else
        {
            UE_LOG(LogTemp, Error, TEXT("AddSTDBModel: Connection '%s' not found"), *ConnectionName);
        }
    }
    else
    {
        UE_LOG(LogTemp, Error, TEXT("AddSTDBModel: ConnectionManager not available"));
    }
    return false;
}

bool USTDBFunctionLibrary::UpdateSTDBModel(const FTTcDtdlModelType& Model, const FString& OptionalConnectionName)
{
    const FString ConnectionName = FSTDBHelperUtilities::ResolveConnectionName(OptionalConnectionName);

    USTDBConnectionManager* ConnectionManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
    if (ConnectionManager) {
        UTTcDbConnection* Conn = ConnectionManager->GetCoreConnection(ConnectionName);
        if (Conn)
        {
            Conn->Reducers->UpdateModel(
                Model.Interface.Dtmi, 
                Model.Interface.DisplayName, 
                Model.Interface.Description, 
                Model.Interface.Comment
            );

            /*for (const FTTcDtdlPropertyType& PropRef : Model.Properties)
            {
				ETTcPrimitiveSchemaTypeType PrimitiveType = PropRef.Schema.GetAsPrimitive();
                if (PrimitiveType == ETTcPrimitiveSchemaTypeType::Boolean)
                Conn->Reducers->Delete(Model.Interface.Dtmi, PropRef.Name, PropRef.DisplayName, PropRef.Description, PropRef.Comment);
            }*/

            return true;
        }
    }
    return false;
}

bool USTDBFunctionLibrary::DeleteSTDBModel(const FTTcDtdlInterfaceType& Model, const bool bCascade, const FString& OptionalConnectionName)
{
    const FString ConnectionName = FSTDBHelperUtilities::ResolveConnectionName(OptionalConnectionName);

    USTDBConnectionManager* ConnectionManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
    if (ConnectionManager) {
        UTTcDbConnection* Conn = ConnectionManager->GetCoreConnection(ConnectionName);
        if (Conn)
        {
            if (bCascade)
            {
                Conn->Reducers->DeleteModelCascade(Model.Dtmi);
            }
            else
            {
                Conn->Reducers->DeleteModel(Model.Dtmi);
            }

            return true;
        }
    }
    return false;
}

bool USTDBFunctionLibrary::PrimitiveTypeFromString(const FString& TypeName, FTTcSchemaValueType& OutSchemaValue)
{
    // Get the UEnum data.
    const UEnum* PrimitiveSchemaEnum = StaticEnum<ETTcPrimitiveSchemaTypeType>();

    if (!PrimitiveSchemaEnum)
    {
        UE_LOG(LogTemp, Error, TEXT("PrimitiveTypeFromString failed: Could not find UEnum for ETTcPrimitiveSchemaTypeType."));
        return false;
    }

    // Convert the input type name to lower case for case-insensitive matching.
    const FString LowercaseTypeName = TypeName.ToLower();

    // Iterate through all enum values to find a case-insensitive match for the short name.
    for (int32 i = 0; i < PrimitiveSchemaEnum->NumEnums() - 1; ++i) // -1 to skip the _MAX entry
    {
        // Get the full name (e.g., ETTcPrimitiveSchemaTypeType::String)
        FString FullName = PrimitiveSchemaEnum->GetNameStringByIndex(i);

        // Extract the short name (e.g., "String")
        int32 ColonIndex;
        if (FullName.FindLastChar(TEXT(':'), ColonIndex))
        {
            // Skip the prefix if found (e.g., "::String")
            FullName.RightChopInline(ColonIndex + 1);
        }

        // Check if the lowercase short name matches the input
        if (FullName.ToLower() == LowercaseTypeName)
        {
            // Get the enum value (int64) for the match.
            const int64 EnumValue = PrimitiveSchemaEnum->GetValueByIndex(i);
            const ETTcPrimitiveSchemaTypeType PrimitiveType = static_cast<ETTcPrimitiveSchemaTypeType>(EnumValue);

            // Construct the final FTTcSchemaValueType.
            OutSchemaValue = FTTcSchemaValueType::Primitive(PrimitiveType);

            UE_LOG(LogTemp, Verbose, TEXT("PrimitiveTypeFromString successful: Matched %s to index %d"), *TypeName, i);
            return true;
        }
    }

    // If the loop completes without a match.
    UE_LOG(LogTemp, Warning, TEXT("PrimitiveTypeFromString failed: Unknown primitive type name: %s"), *TypeName);
    return false;
}

bool USTDBFunctionLibrary::PrimitiveTypeToString(const FTTcSchemaValueType& InSchemaValue, FString& OutTypeName)
{
    // Check if the FTTcSchemaValueType actually holds a primitive type.
    if (!InSchemaValue.IsPrimitive())
    {
        OutTypeName.Empty();
        UE_LOG(LogTemp, Warning, TEXT("PrimitiveTypeToString failed: SchemaValue does not hold a Primitive type. Tag: %d"),
            static_cast<int32>(InSchemaValue.Tag));
        return false;
    }

    // Extract the ETTcPrimitiveSchemaTypeType enum value.
    const ETTcPrimitiveSchemaTypeType PrimitiveType = InSchemaValue.GetAsPrimitive();

    // Get the UEnum object.
    const UEnum* PrimitiveSchemaEnum = StaticEnum<ETTcPrimitiveSchemaTypeType>();

    if (!PrimitiveSchemaEnum)
    {
        OutTypeName.Empty();
        UE_LOG(LogTemp, Error, TEXT("PrimitiveTypeToString failed: Could not find UEnum for ETTcPrimitiveSchemaTypeType."));
        return false;
    }

    // Retrieve the string name based on the enum value.
    // This returns the full name (e.g., "ETTcPrimitiveSchemaTypeType::String").
    FString FullName = PrimitiveSchemaEnum->GetNameStringByValue(static_cast<int64>(PrimitiveType));

    // Trim the prefix to get the short, user-friendly name (e.g., "String").
    int32 ColonIndex;
    if (FullName.FindLastChar(TEXT(':'), ColonIndex))
    {
        // Skip the prefix if found (e.g., "::String")
        OutTypeName = FullName.RightChop(ColonIndex + 1);
    }
    else
    {
        // Should not happen for UENUMs, but acts as a fallback.
        OutTypeName = FullName;
    }

    return true;
}

ETTcPrimitiveSchemaTypeType USTDBFunctionLibrary::GetPrimitiveSchemaTypeFromSchema(const FTTcSchemaValueType& InSchemaValue)
{
    if (InSchemaValue.IsPrimitive())
    {
        return InSchemaValue.GetAsPrimitive();
    }
    // Default to String if not a primitive type
    return ETTcPrimitiveSchemaTypeType::String;
}

FString USTDBFunctionLibrary::GetSchemaTypeName(const FTTcSchemaValueType& InSchemaValue)
{
    switch (InSchemaValue.Tag)
    {
    case ETTcSchemaValueTag::Primitive:
        // For Primitive, we can drill down further to get the exact type (e.g., "String", "Int32")
        //if (InSchemaValue.IsPrimitive())
        //{
        //    FString PrimitiveName;
        //    // Reuse the existing To-String logic for primitives if available, otherwise just return "Primitive"
        //    if (PrimitiveTypeToString(InSchemaValue, PrimitiveName))
        //    {
        //        return PrimitiveName;
        //    }
        //}
        return TEXT("Primitive");

    case ETTcSchemaValueTag::Object:
        return TEXT("Object");

    case ETTcSchemaValueTag::Array:
        // For Array, we can often specify the contained primitive type if available.
        if (InSchemaValue.IsArray())
        {
            FString ArrayBaseName;
            // Assuming we use the PrimitiveTypeToString function to get the contained type name
            FTTcSchemaValueType ArrayBaseValue = FTTcSchemaValueType::Primitive(InSchemaValue.GetAsArray());
            if (PrimitiveTypeToString(ArrayBaseValue, ArrayBaseName))
            {
                return FString::Printf(TEXT("Array<%s>"), *ArrayBaseName);
            }
        }
        return TEXT("Array");

    case ETTcSchemaValueTag::Map:
        return TEXT("Map");

    case ETTcSchemaValueTag::Enum:
        return TEXT("Enum");

    case ETTcSchemaValueTag::Geospatial:
        return TEXT("Geospatial");

    case ETTcSchemaValueTag::ScaledDecimal:
        return TEXT("ScaledDecimal");

    default:
        return TEXT("Unknown");
    }
}

TArray<FString> USTDBFunctionLibrary::GetSchemaTypes(STDBSchemaType InSchemaType)
{
    switch (InSchemaType)
    {
	case STDBSchemaType::AllTypes:
        return GetAllSchemaTypes();
	case STDBSchemaType::PrimitiveTypes:
		return GetPrimitiveSchemaTypes();
    case STDBSchemaType::ComplexTypes:
        return GetComplexSchemaTypes();
    default:
        return TArray<FString>();
    }
}

TArray<FString> USTDBFunctionLibrary::GetPrimitiveSchemaTypes()
{
    TArray<FString> TypeNames;
    // Get the UEnum data.
    const UEnum* PrimitiveSchemaEnum = StaticEnum<ETTcPrimitiveSchemaTypeType>();
    if (!PrimitiveSchemaEnum)
    {
        UE_LOG(LogTemp, Error, TEXT("GetPrimtiveSchemaTypesAsStrings failed: Could not find UEnum for ETTcPrimitiveSchemaTypeType."));
        return TypeNames;
    }
    // Iterate through all enum values to get their short names.
    for (int32 i = 0; i < PrimitiveSchemaEnum->NumEnums() - 1; ++i) // -1 to skip the _MAX entry
    {
        // Get the full name (e.g., ETTcPrimitiveSchemaTypeType::String)
        FString FullName = PrimitiveSchemaEnum->GetNameStringByIndex(i);
        // Extract the short name (e.g., "String")
        int32 ColonIndex;
        if (FullName.FindLastChar(TEXT(':'), ColonIndex))
        {
            // Skip the prefix if found (e.g., "::String")
            FullName.RightChopInline(ColonIndex + 1);
        }
        TypeNames.Add(FullName);
    }
	return TypeNames;
}

TArray<FString> USTDBFunctionLibrary::GetComplexSchemaTypes()
{
    TArray<FString> TypeNames;
    // Get the UEnum data.
    const UEnum* ComplexSchemaEnum = StaticEnum<ETTcComplexValueTag>();
    if (!ComplexSchemaEnum)
    {
        UE_LOG(LogTemp, Error, TEXT("GetComplexSchemaTypes failed: Could not find UEnum for ETTcComplexValueTag."));
        return TypeNames;
    }
    // Iterate through all enum values to get their short names.
    for (int32 i = 0; i < ComplexSchemaEnum->NumEnums() - 1; ++i) // -1 to skip the _MAX entry
    {
        // Get the full name (e.g., ETTcComplexValueTag::SomeValue)
        FString FullName = ComplexSchemaEnum->GetNameStringByIndex(i);
        // Extract the short name (e.g., "SomeValue")
        int32 ColonIndex;
        if (FullName.FindLastChar(TEXT(':'), ColonIndex))
        {
            // Skip the prefix if found (e.g., "::SomeValue")
            FullName.RightChopInline(ColonIndex + 1);
        }
        TypeNames.Add(FullName);
    }
    return TypeNames;
}

TArray<FString> USTDBFunctionLibrary::GetAllSchemaTypes()
{
	TArray<FString> TypeNames;
    TypeNames.Append(GetPrimitiveSchemaTypes());
	TypeNames.Append(GetComplexSchemaTypes());
	return TypeNames;
}

// ==================================================================================
// Twin Update Functions
// ==================================================================================

bool USTDBFunctionLibrary::UpdateTwinLocation(const FString& TwinId, double Latitude, double Longitude, double Elevation, const FString& OptionalConnectionName)
{
    const FString ConnectionName = FSTDBHelperUtilities::ResolveConnectionName(OptionalConnectionName);

    UE_LOG(LogTemp, Log, TEXT("UpdateTwinLocation: TwinId=%s, Lat=%f, Lon=%f, Elev=%f"), *TwinId, Latitude, Longitude, Elevation);

    USTDBConnectionManager* ConnectionManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
    if (ConnectionManager)
    {
        UTTcDbConnection* Conn = ConnectionManager->GetCoreConnection(ConnectionName);
        if (Conn && Conn->Reducers)
        {
            Conn->Reducers->UpdateTwinStaticLocation(TwinId, Latitude, Longitude, Elevation);
            UE_LOG(LogTemp, Log, TEXT("UpdateTwinLocation: Reducer called successfully"));
            return true;
        }
        else
        {
            UE_LOG(LogTemp, Error, TEXT("UpdateTwinLocation: Connection '%s' not found or no Reducers"), *ConnectionName);
        }
    }
    else
    {
        UE_LOG(LogTemp, Error, TEXT("UpdateTwinLocation: ConnectionManager not available"));
    }
    return false;
}

bool USTDBFunctionLibrary::UpdateTwinLocationMode(const FString& TwinId, ETTcLocationModeType NewMode, const FString& OptionalConnectionName)
{
    const FString ConnectionName = FSTDBHelperUtilities::ResolveConnectionName(OptionalConnectionName);

    UE_LOG(LogTemp, Log, TEXT("UpdateTwinLocationMode: TwinId=%s, NewMode=%d"), *TwinId, static_cast<int32>(NewMode));

    USTDBConnectionManager* ConnectionManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
    if (ConnectionManager)
    {
        UTTcDbConnection* Conn = ConnectionManager->GetCoreConnection(ConnectionName);
        if (Conn && Conn->Reducers)
        {
            Conn->Reducers->UpdateTwinLocationMode(TwinId, NewMode);
            UE_LOG(LogTemp, Log, TEXT("UpdateTwinLocationMode: Reducer called successfully"));
            return true;
        }
        else
        {
            UE_LOG(LogTemp, Error, TEXT("UpdateTwinLocationMode: Connection '%s' not found or no Reducers"), *ConnectionName);
        }
    }
    else
    {
        UE_LOG(LogTemp, Error, TEXT("UpdateTwinLocationMode: ConnectionManager not available"));
    }
    return false;
}

bool USTDBFunctionLibrary::UpdateTwinDynamicLocationStreamName(const FString& TwinId, const FString& StreamName, const FString& OptionalConnectionName)
{
    const FString ConnectionName = FSTDBHelperUtilities::ResolveConnectionName(OptionalConnectionName);

    UE_LOG(LogTemp, Log, TEXT("UpdateTwinDynamicLocationStreamName: TwinId=%s, StreamName=%s"), *TwinId, *StreamName);

    USTDBConnectionManager* ConnectionManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
    if (ConnectionManager)
    {
        UTTcDbConnection* Conn = ConnectionManager->GetCoreConnection(ConnectionName);
        if (Conn && Conn->Reducers)
        {
            Conn->Reducers->UpdateTwinDynamicLocationStreamName(TwinId, StreamName);
            UE_LOG(LogTemp, Log, TEXT("UpdateTwinDynamicLocationStreamName: Reducer called successfully"));
            return true;
        }
        else
        {
            UE_LOG(LogTemp, Error, TEXT("UpdateTwinDynamicLocationStreamName: Connection '%s' not found or no Reducers"), *ConnectionName);
        }
    }
    else
    {
        UE_LOG(LogTemp, Error, TEXT("UpdateTwinDynamicLocationStreamName: ConnectionManager not available"));
    }
    return false;
}

bool USTDBFunctionLibrary::UpdateTwinProperties(const FString& TwinId, const FSTDBTypeHolder& Properties, const FString& OptionalConnectionName, const FString& ComponentName)
{
    const FString ConnectionName = FSTDBHelperUtilities::ResolveConnectionName(OptionalConnectionName);

    UE_LOG(LogTemp, Log, TEXT("UpdateTwinProperties: TwinId=%s"), *TwinId);

    USTDBConnectionManager* ConnectionManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
    if (!ConnectionManager)
    {
        UE_LOG(LogTemp, Error, TEXT("UpdateTwinProperties: ConnectionManager not available"));
        return false;
    }

    UTTcDbConnection* Conn = ConnectionManager->GetCoreConnection(ConnectionName);
    if (!Conn || !Conn->Reducers)
    {
        UE_LOG(LogTemp, Error, TEXT("UpdateTwinProperties: Connection '%s' not found or no Reducers"), *ConnectionName);
        return false;
    }

    int32 UpdateCount = 0;

    // Component-scoped saves go through the server content path
    // ("<component>.<property>", parse_content_path in the core module).
    auto Path = [&ComponentName](const FString& Name)
    {
        return ComponentName.IsEmpty() ? Name : ComponentName + TEXT(".") + Name;
    };

    // Update Boolean properties
    for (const FSTDBBoolProperty& Prop : Properties.BoolTypes)
    {
        Conn->Reducers->UpdatePropertyBoolean(TwinId, Path(Prop.Name), Prop.Data.Value);
        UpdateCount++;
        UE_LOG(LogTemp, Verbose, TEXT("  Updated Bool property '%s' = %s"), *Path(Prop.Name), Prop.Data.Value ? TEXT("true") : TEXT("false"));
    }

    // Update Integer properties
    for (const FSTDBIntegerProperty& Prop : Properties.IntegerTypes)
    {
        Conn->Reducers->UpdatePropertyInteger(TwinId, Path(Prop.Name), Prop.Data.Value);
        UpdateCount++;
        UE_LOG(LogTemp, Verbose, TEXT("  Updated Integer property '%s' = %d"), *Path(Prop.Name), Prop.Data.Value);
    }

    // Update Float properties
    for (const FSTDBFloatProperty& Prop : Properties.FloatTypes)
    {
        Conn->Reducers->UpdatePropertyFloat(TwinId, Path(Prop.Name), Prop.Data.Value);
        UpdateCount++;
        UE_LOG(LogTemp, Verbose, TEXT("  Updated Float property '%s' = %f"), *Path(Prop.Name), Prop.Data.Value);
    }

    // Update Double properties
    for (const FSTDBDoubleProperty& Prop : Properties.DoubleTypes)
    {
        Conn->Reducers->UpdatePropertyDouble(TwinId, Path(Prop.Name), Prop.Data.Value);
        UpdateCount++;
        UE_LOG(LogTemp, Verbose, TEXT("  Updated Double property '%s' = %f"), *Path(Prop.Name), Prop.Data.Value);
    }

    // Update String properties
    for (const FSTDBStringProperty& Prop : Properties.StringTypes)
    {
        Conn->Reducers->UpdatePropertyString(TwinId, Path(Prop.Name), Prop.Data.Value);
        UpdateCount++;
        UE_LOG(LogTemp, Verbose, TEXT("  Updated String property '%s' = '%s'"), *Path(Prop.Name), *Prop.Data.Value);
    }

    // Update Long properties
    for (const FSTDBLongProperty& Prop : Properties.LongTypes)
    {
        Conn->Reducers->UpdatePropertyLong(TwinId, Path(Prop.Name), Prop.Data.Value);
        UpdateCount++;
        UE_LOG(LogTemp, Verbose, TEXT("  Updated Long property '%s'"), *Path(Prop.Name));
    }

    // Update Short properties
    for (const FSTDBShortProperty& Prop : Properties.ShortTypes)
    {
        Conn->Reducers->UpdatePropertyShort(TwinId, Path(Prop.Name), Prop.Data.Value);
        UpdateCount++;
        UE_LOG(LogTemp, Verbose, TEXT("  Updated Short property '%s' = %d"), *Path(Prop.Name), Prop.Data.Value);
    }

    // Update Byte properties
    for (const FSTDBByteProperty& Prop : Properties.ByteTypes)
    {
        Conn->Reducers->UpdatePropertyByte(TwinId, Path(Prop.Name), Prop.Data.Value);
        UpdateCount++;
        UE_LOG(LogTemp, Verbose, TEXT("  Updated Byte property '%s'"), *Path(Prop.Name));
    }

    // Update DateTime properties
    for (const FSTDBDateTimeProperty& Prop : Properties.DateTimeTypes)
    {
        Conn->Reducers->UpdatePropertyDateTime(TwinId, Path(Prop.Name), Prop.Data.Value);
        UpdateCount++;
        UE_LOG(LogTemp, Verbose, TEXT("  Updated DateTime property '%s'"), *Path(Prop.Name));
    }

    // Update Date properties
    for (const FSTDBDateProperty& Prop : Properties.DateTypes)
    {
        Conn->Reducers->UpdatePropertyDate(TwinId, Path(Prop.Name), Prop.Data.Value);
        UpdateCount++;
        UE_LOG(LogTemp, Verbose, TEXT("  Updated Date property '%s'"), *Path(Prop.Name));
    }

    // Update Time properties
    for (const FSTDBTimeProperty& Prop : Properties.TimeTypes)
    {
        Conn->Reducers->UpdatePropertyTime(TwinId, Path(Prop.Name), Prop.Data.Value);
        UpdateCount++;
        UE_LOG(LogTemp, Verbose, TEXT("  Updated Time property '%s'"), *Path(Prop.Name));
    }

    // Update Duration properties
    for (const FSTDBDurationProperty& Prop : Properties.DurationTypes)
    {
        Conn->Reducers->UpdatePropertyDuration(TwinId, Path(Prop.Name), Prop.Data.Value);
        UpdateCount++;
        UE_LOG(LogTemp, Verbose, TEXT("  Updated Duration property '%s'"), *Path(Prop.Name));
    }

    // Update Decimal properties
    for (const FSTDBDecimalProperty& Prop : Properties.DecimalTypes)
    {
        Conn->Reducers->UpdatePropertyDecimal(TwinId, Path(Prop.Name), Prop.Data.Value);
        UpdateCount++;
        UE_LOG(LogTemp, Verbose, TEXT("  Updated Decimal property '%s'"), *Path(Prop.Name));
    }

    // Update Uuid properties
    for (const FSTDBUuidProperty& Prop : Properties.UuidTypes)
    {
        Conn->Reducers->UpdatePropertyUuid(TwinId, Path(Prop.Name), Prop.Data.Value);
        UpdateCount++;
        UE_LOG(LogTemp, Verbose, TEXT("  Updated Uuid property '%s'"), *Path(Prop.Name));
    }

    // Update Bytes properties
    for (const FSTDBBytesProperty& Prop : Properties.BytesTypes)
    {
        Conn->Reducers->UpdatePropertyBytes(TwinId, Path(Prop.Name), Prop.Data.Value);
        UpdateCount++;
        UE_LOG(LogTemp, Verbose, TEXT("  Updated Bytes property '%s'"), *Path(Prop.Name));
    }

    // Update UnsignedByte properties
    for (const FSTDBUnsignedByteProperty& Prop : Properties.UnsignedByteTypes)
    {
        Conn->Reducers->UpdatePropertyUnsignedByte(TwinId, Path(Prop.Name), Prop.Data.Value);
        UpdateCount++;
        UE_LOG(LogTemp, Verbose, TEXT("  Updated UnsignedByte property '%s'"), *Path(Prop.Name));
    }

    // Update UnsignedInteger properties
    for (const FSTDBUnsignedIntegerProperty& Prop : Properties.UnsignedIntegerTypes)
    {
        Conn->Reducers->UpdatePropertyUnsignedInteger(TwinId, Path(Prop.Name), Prop.Data.Value);
        UpdateCount++;
        UE_LOG(LogTemp, Verbose, TEXT("  Updated UnsignedInteger property '%s'"), *Path(Prop.Name));
    }

    // Update UnsignedLong properties
    for (const FSTDBUnsignedLongProperty& Prop : Properties.UnsignedLongTypes)
    {
        Conn->Reducers->UpdatePropertyUnsignedLong(TwinId, Path(Prop.Name), Prop.Data.Value);
        UpdateCount++;
        UE_LOG(LogTemp, Verbose, TEXT("  Updated UnsignedLong property '%s'"), *Path(Prop.Name));
    }

    // Update UnsignedShort properties
    for (const FSTDBUnsignedShortProperty& Prop : Properties.UnsignedShortTypes)
    {
        Conn->Reducers->UpdatePropertyUnsignedShort(TwinId, Path(Prop.Name), Prop.Data.Value);
        UpdateCount++;
        UE_LOG(LogTemp, Verbose, TEXT("  Updated UnsignedShort property '%s'"), *Path(Prop.Name));
    }

    // Update Enum properties using UpdatePropertyComplex
    for (const FSTDBEnumProperty& Prop : Properties.EnumTypes)
    {
        // Convert selected value back to FTTcEnumValueType
        FTTcEnumValueType EnumValue;
        if (Prop.EnumType == ETTcEnumValueTag::String)
        {
            FTTcEnumStringValueType StringValue;
            StringValue.Value = Prop.SelectedValue;
            EnumValue = FTTcEnumValueType::String(StringValue);
        }
        else
        {
            FTTcEnumIntegerValueType IntValue;
            IntValue.Value = FCString::Atoi(*Prop.SelectedValue);
            EnumValue = FTTcEnumValueType::Integer(IntValue);
        }

        FTTcComplexValueType ComplexValue = FTTcComplexValueType::Enum(EnumValue);
        Conn->Reducers->UpdatePropertyComplex(TwinId, Path(Prop.Name), ComplexValue);
        UpdateCount++;
        UE_LOG(LogTemp, Verbose, TEXT("  Updated Enum property '%s' = '%s'"), *Path(Prop.Name), *Prop.SelectedValue);
    }

    // Update Array properties using UpdatePropertyComplex
    for (const FSTDBArrayProperty& Prop : Properties.ArrayTypes)
    {
        FTTcComplexValueType ComplexValue = FTTcComplexValueType::Array(Prop.Data);
        Conn->Reducers->UpdatePropertyComplex(TwinId, Path(Prop.Name), ComplexValue);
        UpdateCount++;
        UE_LOG(LogTemp, Verbose, TEXT("  Updated Array property '%s'"), *Path(Prop.Name));
    }

    // Update Map properties using UpdatePropertyComplex
    for (const FSTDBMapProperty& Prop : Properties.MapTypes)
    {
        FTTcComplexValueType ComplexValue = FTTcComplexValueType::Map(Prop.Data);
        Conn->Reducers->UpdatePropertyComplex(TwinId, Path(Prop.Name), ComplexValue);
        UpdateCount++;
        UE_LOG(LogTemp, Verbose, TEXT("  Updated Map property '%s'"), *Path(Prop.Name));
    }

    // Update Geospatial properties using UpdatePropertyComplex
    for (const FSTDBGeospatialProperty& Prop : Properties.GeospatialTypes)
    {
        FTTcComplexValueType ComplexValue = FTTcComplexValueType::Geospatial(Prop.Data);
        Conn->Reducers->UpdatePropertyComplex(TwinId, Path(Prop.Name), ComplexValue);
        UpdateCount++;
        UE_LOG(LogTemp, Verbose, TEXT("  Updated Geospatial property '%s'"), *Path(Prop.Name));
    }

    UE_LOG(LogTemp, Log, TEXT("UpdateTwinProperties: Updated %d properties for twin '%s'"), UpdateCount, *TwinId);
    return UpdateCount > 0;
}

bool USTDBFunctionLibrary::UpdateTwinPropertyString(const FString& TwinId, const FString& PropertyName, const FString& Value, const FString& OptionalConnectionName)
{
    const FString ConnectionName = FSTDBHelperUtilities::ResolveConnectionName(OptionalConnectionName);

    UE_LOG(LogTemp, Warning, TEXT(">>> UpdateTwinPropertyString CALLED - ConnectionName='%s', TwinId='%s', Property='%s', Value='%s'"),
        *ConnectionName, *TwinId, *PropertyName, *Value);

    USTDBConnectionManager* ConnectionManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
    if (!ConnectionManager)
    {
        UE_LOG(LogTemp, Error, TEXT(">>> UpdateTwinPropertyString FAILED - ConnectionManager is NULL!"));
        return false;
    }

    UTTcDbConnection* Conn = ConnectionManager->GetCoreConnection(ConnectionName);
    if (!Conn)
    {
        UE_LOG(LogTemp, Error, TEXT(">>> UpdateTwinPropertyString FAILED - Connection '%s' not found!"), *ConnectionName);
        return false;
    }

    if (!Conn->Reducers)
    {
        UE_LOG(LogTemp, Error, TEXT(">>> UpdateTwinPropertyString FAILED - Connection '%s' has no Reducers!"), *ConnectionName);
        return false;
    }

    UE_LOG(LogTemp, Warning, TEXT(">>> UpdateTwinPropertyString - Calling Reducers->UpdatePropertyString..."));
    Conn->Reducers->UpdatePropertyString(TwinId, PropertyName, Value);
    UE_LOG(LogTemp, Warning, TEXT(">>> UpdateTwinPropertyString SUCCESS - Reducer called"));
    return true;
}

bool USTDBFunctionLibrary::UpdateTwinPropertyInteger(const FString& TwinId, const FString& PropertyName, int32 Value, const FString& OptionalConnectionName)
{
    const FString ConnectionName = FSTDBHelperUtilities::ResolveConnectionName(OptionalConnectionName);

    UE_LOG(LogTemp, Warning, TEXT(">>> UpdateTwinPropertyInteger CALLED - ConnectionName='%s', TwinId='%s', Property='%s', Value=%d"),
        *ConnectionName, *TwinId, *PropertyName, Value);

    USTDBConnectionManager* ConnectionManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
    if (!ConnectionManager)
    {
        UE_LOG(LogTemp, Error, TEXT(">>> UpdateTwinPropertyInteger FAILED - ConnectionManager is NULL!"));
        return false;
    }

    UTTcDbConnection* Conn = ConnectionManager->GetCoreConnection(ConnectionName);
    if (!Conn)
    {
        UE_LOG(LogTemp, Error, TEXT(">>> UpdateTwinPropertyInteger FAILED - Connection '%s' not found!"), *ConnectionName);
        return false;
    }

    if (Conn->Reducers)
    {
        UE_LOG(LogTemp, Warning, TEXT(">>> UpdateTwinPropertyInteger - Calling Reducers->UpdatePropertyInteger..."));
        Conn->Reducers->UpdatePropertyInteger(TwinId, PropertyName, Value);
        UE_LOG(LogTemp, Warning, TEXT(">>> UpdateTwinPropertyInteger SUCCESS - Reducer called"));
        return true;
    }
    else
    {
        UE_LOG(LogTemp, Error, TEXT(">>> UpdateTwinPropertyInteger FAILED - Connection has no Reducers!"));
    }
    return false;
}

bool USTDBFunctionLibrary::UpdateTwinPropertyDouble(const FString& TwinId, const FString& PropertyName, double Value, const FString& OptionalConnectionName)
{
    const FString ConnectionName = FSTDBHelperUtilities::ResolveConnectionName(OptionalConnectionName);

    UE_LOG(LogTemp, Warning, TEXT(">>> UpdateTwinPropertyDouble CALLED - ConnectionName='%s', TwinId='%s', Property='%s', Value=%f"),
        *ConnectionName, *TwinId, *PropertyName, Value);

    USTDBConnectionManager* ConnectionManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
    if (!ConnectionManager)
    {
        UE_LOG(LogTemp, Error, TEXT(">>> UpdateTwinPropertyDouble FAILED - ConnectionManager is NULL!"));
        return false;
    }

    UTTcDbConnection* Conn = ConnectionManager->GetCoreConnection(ConnectionName);
    if (!Conn)
    {
        UE_LOG(LogTemp, Error, TEXT(">>> UpdateTwinPropertyDouble FAILED - Connection '%s' not found!"), *ConnectionName);
        return false;
    }

    if (Conn->Reducers)
    {
        UE_LOG(LogTemp, Warning, TEXT(">>> UpdateTwinPropertyDouble - Calling Reducers->UpdatePropertyDouble..."));
        Conn->Reducers->UpdatePropertyDouble(TwinId, PropertyName, Value);
        UE_LOG(LogTemp, Warning, TEXT(">>> UpdateTwinPropertyDouble SUCCESS - Reducer called"));
        return true;
    }
    else
    {
        UE_LOG(LogTemp, Error, TEXT(">>> UpdateTwinPropertyDouble FAILED - Connection has no Reducers!"));
    }
    return false;
}

bool USTDBFunctionLibrary::UpdateTwinPropertyFloat(const FString& TwinId, const FString& PropertyName, float Value, const FString& OptionalConnectionName)
{
    const FString ConnectionName = FSTDBHelperUtilities::ResolveConnectionName(OptionalConnectionName);

    USTDBConnectionManager* ConnectionManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
    if (ConnectionManager)
    {
        UTTcDbConnection* Conn = ConnectionManager->GetCoreConnection(ConnectionName);
        if (Conn && Conn->Reducers)
        {
            Conn->Reducers->UpdatePropertyFloat(TwinId, PropertyName, Value);
            return true;
        }
    }
    return false;
}

bool USTDBFunctionLibrary::UpdateTwinPropertyBoolean(const FString& TwinId, const FString& PropertyName, bool Value, const FString& OptionalConnectionName)
{
    const FString ConnectionName = FSTDBHelperUtilities::ResolveConnectionName(OptionalConnectionName);

    UE_LOG(LogTemp, Warning, TEXT(">>> UpdateTwinPropertyBoolean CALLED - ConnectionName='%s', TwinId='%s', Property='%s', Value=%s"),
        *ConnectionName, *TwinId, *PropertyName, Value ? TEXT("true") : TEXT("false"));

    USTDBConnectionManager* ConnectionManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
    if (!ConnectionManager)
    {
        UE_LOG(LogTemp, Error, TEXT(">>> UpdateTwinPropertyBoolean FAILED - ConnectionManager is NULL!"));
        return false;
    }

    UTTcDbConnection* Conn = ConnectionManager->GetCoreConnection(ConnectionName);
    if (!Conn)
    {
        UE_LOG(LogTemp, Error, TEXT(">>> UpdateTwinPropertyBoolean FAILED - Connection '%s' not found!"), *ConnectionName);
        return false;
    }

    if (Conn->Reducers)
    {
        UE_LOG(LogTemp, Warning, TEXT(">>> UpdateTwinPropertyBoolean - Calling Reducers->UpdatePropertyBoolean..."));
        Conn->Reducers->UpdatePropertyBoolean(TwinId, PropertyName, Value);
        UE_LOG(LogTemp, Warning, TEXT(">>> UpdateTwinPropertyBoolean SUCCESS - Reducer called"));
        return true;
    }
    else
    {
        UE_LOG(LogTemp, Error, TEXT(">>> UpdateTwinPropertyBoolean FAILED - Connection has no Reducers!"));
    }
    return false;
}

bool USTDBFunctionLibrary::UpdateTwinPropertyMap(const FString& TwinId, const FString& PropertyName, const FTTcMapValueType& MapData, const FString& OptionalConnectionName)
{
    const FString ConnectionName = FSTDBHelperUtilities::ResolveConnectionName(OptionalConnectionName);

    USTDBConnectionManager* ConnectionManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
    if (ConnectionManager)
    {
        UTTcDbConnection* Conn = ConnectionManager->GetCoreConnection(ConnectionName);
        if (Conn && Conn->Reducers)
        {
            // Wrap map data in ComplexValueType
            FTTcComplexValueType ComplexValue = FTTcComplexValueType::Map(MapData);
            Conn->Reducers->UpdatePropertyComplex(TwinId, PropertyName, ComplexValue);
            return true;
        }
    }
    return false;
}

bool USTDBFunctionLibrary::UpdateTwinPropertyArray(const FString& TwinId, const FString& PropertyName, const FTTcArrayValueType& ArrayData, const FString& OptionalConnectionName)
{
    const FString ConnectionName = FSTDBHelperUtilities::ResolveConnectionName(OptionalConnectionName);

    USTDBConnectionManager* ConnectionManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
    if (ConnectionManager)
    {
        UTTcDbConnection* Conn = ConnectionManager->GetCoreConnection(ConnectionName);
        if (Conn && Conn->Reducers)
        {
            // Wrap array data in ComplexValueType
            FTTcComplexValueType ComplexValue = FTTcComplexValueType::Array(ArrayData);
            Conn->Reducers->UpdatePropertyComplex(TwinId, PropertyName, ComplexValue);
            return true;
        }
    }
    return false;
}

bool USTDBFunctionLibrary::UpdateTwinPropertyEnum(const FString& TwinId, const FString& PropertyName, const FTTcEnumValueType& EnumValue, const FString& OptionalConnectionName)
{
    const FString ConnectionName = FSTDBHelperUtilities::ResolveConnectionName(OptionalConnectionName);

    USTDBConnectionManager* ConnectionManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
    if (ConnectionManager)
    {
        UTTcDbConnection* Conn = ConnectionManager->GetCoreConnection(ConnectionName);
        if (Conn && Conn->Reducers)
        {
            // Wrap enum value in ComplexValueType
            FTTcComplexValueType ComplexValue = FTTcComplexValueType::Enum(EnumValue);
            Conn->Reducers->UpdatePropertyComplex(TwinId, PropertyName, ComplexValue);
            return true;
        }
    }
    return false;
}

bool USTDBFunctionLibrary::UpdateTwinPropertyDateTime(const FString& TwinId, const FString& PropertyName, const FString& Iso8601String, const FString& OptionalConnectionName)
{
    const FString ConnectionName = FSTDBHelperUtilities::ResolveConnectionName(OptionalConnectionName);

    USTDBConnectionManager* ConnectionManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
    if (ConnectionManager)
    {
        UTTcDbConnection* Conn = ConnectionManager->GetCoreConnection(ConnectionName);
        if (Conn && Conn->Reducers)
        {
            // Parse ISO 8601 string to FDateTime, then convert to FSpacetimeDBTimestamp
            FDateTime ParsedDateTime;
            if (FDateTime::ParseIso8601(*Iso8601String, ParsedDateTime))
            {
                FSpacetimeDBTimestamp Timestamp = FSpacetimeDBTimestamp::FromFDateTime(ParsedDateTime);
                Conn->Reducers->UpdatePropertyDateTime(TwinId, PropertyName, Timestamp);
                UE_LOG(LogTemp, Log, TEXT("UpdateTwinPropertyDateTime: Twin=%s, Property=%s, Value=%s"), *TwinId, *PropertyName, *Iso8601String);
                return true;
            }
            else
            {
                UE_LOG(LogTemp, Warning, TEXT("UpdateTwinPropertyDateTime: Failed to parse ISO 8601 string: %s"), *Iso8601String);
            }
        }
    }
    return false;
}

bool USTDBFunctionLibrary::UpdateTwinPropertyDate(const FString& TwinId, const FString& PropertyName, const FString& Iso8601String, const FString& OptionalConnectionName)
{
    const FString ConnectionName = FSTDBHelperUtilities::ResolveConnectionName(OptionalConnectionName);

    USTDBConnectionManager* ConnectionManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
    if (ConnectionManager)
    {
        UTTcDbConnection* Conn = ConnectionManager->GetCoreConnection(ConnectionName);
        if (Conn && Conn->Reducers)
        {
            // Parse ISO 8601 string to FDateTime, then convert to FSpacetimeDBTimestamp
            FDateTime ParsedDateTime;
            if (FDateTime::ParseIso8601(*Iso8601String, ParsedDateTime))
            {
                FSpacetimeDBTimestamp Timestamp = FSpacetimeDBTimestamp::FromFDateTime(ParsedDateTime);
                Conn->Reducers->UpdatePropertyDate(TwinId, PropertyName, Timestamp);
                UE_LOG(LogTemp, Log, TEXT("UpdateTwinPropertyDate: Twin=%s, Property=%s, Value=%s"), *TwinId, *PropertyName, *Iso8601String);
                return true;
            }
            else
            {
                UE_LOG(LogTemp, Warning, TEXT("UpdateTwinPropertyDate: Failed to parse ISO 8601 string: %s"), *Iso8601String);
            }
        }
    }
    return false;
}

bool USTDBFunctionLibrary::UpdateTwinPropertyTime(const FString& TwinId, const FString& PropertyName, const FString& Iso8601String, const FString& OptionalConnectionName)
{
    const FString ConnectionName = FSTDBHelperUtilities::ResolveConnectionName(OptionalConnectionName);

    USTDBConnectionManager* ConnectionManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
    if (ConnectionManager)
    {
        UTTcDbConnection* Conn = ConnectionManager->GetCoreConnection(ConnectionName);
        if (Conn && Conn->Reducers)
        {
            // Parse ISO 8601 string to FDateTime, then convert to FSpacetimeDBTimestamp
            FDateTime ParsedDateTime;
            if (FDateTime::ParseIso8601(*Iso8601String, ParsedDateTime))
            {
                FSpacetimeDBTimestamp Timestamp = FSpacetimeDBTimestamp::FromFDateTime(ParsedDateTime);
                Conn->Reducers->UpdatePropertyTime(TwinId, PropertyName, Timestamp);
                UE_LOG(LogTemp, Log, TEXT("UpdateTwinPropertyTime: Twin=%s, Property=%s, Value=%s"), *TwinId, *PropertyName, *Iso8601String);
                return true;
            }
            else
            {
                UE_LOG(LogTemp, Warning, TEXT("UpdateTwinPropertyTime: Failed to parse ISO 8601 string: %s"), *Iso8601String);
            }
        }
    }
    return false;
}

bool USTDBFunctionLibrary::UpdateTwinPropertyDuration(const FString& TwinId, const FString& PropertyName, const FString& DurationString, const FString& OptionalConnectionName)
{
    const FString ConnectionName = FSTDBHelperUtilities::ResolveConnectionName(OptionalConnectionName);

    USTDBConnectionManager* ConnectionManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
    if (ConnectionManager)
    {
        UTTcDbConnection* Conn = ConnectionManager->GetCoreConnection(ConnectionName);
        if (Conn && Conn->Reducers)
        {
            // Parse duration string format: "[-]d.hh:mm:ss.ffffff"
            bool bIsNegative = DurationString.StartsWith(TEXT("-"));
            FString CleanString = bIsNegative ? DurationString.Mid(1) : DurationString;

            // Parse days
            int32 DotIndex;
            int32 Days = 0;
            if (CleanString.FindChar(TEXT('.'), DotIndex) && DotIndex < CleanString.Find(TEXT(":")))
            {
                Days = FCString::Atoi(*CleanString.Left(DotIndex));
                CleanString = CleanString.Mid(DotIndex + 1);
            }

            // Parse time components (hh:mm:ss.ffffff)
            TArray<FString> TimeParts;
            CleanString.ParseIntoArray(TimeParts, TEXT(":"));

            int32 Hours = 0, Minutes = 0, Seconds = 0, Microseconds = 0;
            if (TimeParts.Num() >= 1) Hours = FCString::Atoi(*TimeParts[0]);
            if (TimeParts.Num() >= 2) Minutes = FCString::Atoi(*TimeParts[1]);
            if (TimeParts.Num() >= 3)
            {
                // Parse seconds.microseconds
                FString SecondsPart = TimeParts[2];
                int32 SecDotIndex;
                if (SecondsPart.FindChar(TEXT('.'), SecDotIndex))
                {
                    Seconds = FCString::Atoi(*SecondsPart.Left(SecDotIndex));
                    FString MicroString = SecondsPart.Mid(SecDotIndex + 1);
                    // Pad or truncate to 6 digits
                    while (MicroString.Len() < 6) MicroString += TEXT("0");
                    if (MicroString.Len() > 6) MicroString = MicroString.Left(6);
                    Microseconds = FCString::Atoi(*MicroString);
                }
                else
                {
                    Seconds = FCString::Atoi(*SecondsPart);
                }
            }

            // Calculate total microseconds
            int64 TotalMicroseconds =
                static_cast<int64>(Days) * 24LL * 60LL * 60LL * 1000000LL +
                static_cast<int64>(Hours) * 60LL * 60LL * 1000000LL +
                static_cast<int64>(Minutes) * 60LL * 1000000LL +
                static_cast<int64>(Seconds) * 1000000LL +
                static_cast<int64>(Microseconds);

            if (bIsNegative) TotalMicroseconds = -TotalMicroseconds;

            FSpacetimeDBTimeDuration Duration(TotalMicroseconds);
            Conn->Reducers->UpdatePropertyDuration(TwinId, PropertyName, Duration);
            UE_LOG(LogTemp, Log, TEXT("UpdateTwinPropertyDuration: Twin=%s, Property=%s, Value=%s (microseconds=%lld)"),
                *TwinId, *PropertyName, *DurationString, TotalMicroseconds);
            return true;
        }
    }
    return false;
}

bool USTDBFunctionLibrary::UpdateTwinPropertyByte(const FString& TwinId, const FString& PropertyName, int32 Value, const FString& OptionalConnectionName)
{
    const FString ConnectionName = FSTDBHelperUtilities::ResolveConnectionName(OptionalConnectionName);

    USTDBConnectionManager* ConnectionManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
    if (ConnectionManager)
    {
        UTTcDbConnection* Conn = ConnectionManager->GetCoreConnection(ConnectionName);
        if (Conn && Conn->Reducers)
        {
            // Clamp to int8 range
            int8 ByteValue = static_cast<int8>(FMath::Clamp(Value, -128, 127));
            Conn->Reducers->UpdatePropertyByte(TwinId, PropertyName, ByteValue);
            UE_LOG(LogTemp, Log, TEXT("UpdateTwinPropertyByte: Twin=%s, Property=%s, Value=%d"), *TwinId, *PropertyName, static_cast<int32>(ByteValue));
            return true;
        }
    }
    return false;
}

bool USTDBFunctionLibrary::UpdateTwinPropertyBytes(const FString& TwinId, const FString& PropertyName, const FString& HexString, const FString& OptionalConnectionName)
{
    const FString ConnectionName = FSTDBHelperUtilities::ResolveConnectionName(OptionalConnectionName);

    USTDBConnectionManager* ConnectionManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
    if (ConnectionManager)
    {
        UTTcDbConnection* Conn = ConnectionManager->GetCoreConnection(ConnectionName);
        if (Conn && Conn->Reducers)
        {
            // Parse hex string to byte array
            TArray<uint8> ByteArray;
            FString CleanHex = HexString;
            CleanHex.ReplaceInline(TEXT(" "), TEXT(""));
            CleanHex.ReplaceInline(TEXT("\t"), TEXT(""));

            // Must be even length
            if (CleanHex.Len() % 2 != 0)
            {
                UE_LOG(LogTemp, Warning, TEXT("UpdateTwinPropertyBytes: Invalid hex string length (must be even): %s"), *HexString);
                return false;
            }

            const int32 PairCount = CleanHex.Len() / 2;
            ByteArray.Reserve(PairCount);

            for (int32 i = 0; i < PairCount; ++i)
            {
                const FString Pair = CleanHex.Mid(i * 2, 2);
                int32 ByteValue = FCString::Strtoi(*Pair, nullptr, 16);
                ByteArray.Add(static_cast<uint8>(ByteValue));
            }

            Conn->Reducers->UpdatePropertyBytes(TwinId, PropertyName, ByteArray);
            UE_LOG(LogTemp, Log, TEXT("UpdateTwinPropertyBytes: Twin=%s, Property=%s, Value=%s (%d bytes)"),
                *TwinId, *PropertyName, *HexString, ByteArray.Num());
            return true;
        }
    }
    return false;
}

bool USTDBFunctionLibrary::UpdateTwinPropertyUuid(const FString& TwinId, const FString& PropertyName, const FString& UuidString, const FString& OptionalConnectionName)
{
    const FString ConnectionName = FSTDBHelperUtilities::ResolveConnectionName(OptionalConnectionName);

    USTDBConnectionManager* ConnectionManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
    if (ConnectionManager)
    {
        UTTcDbConnection* Conn = ConnectionManager->GetCoreConnection(ConnectionName);
        if (Conn && Conn->Reducers)
        {
            // Validate UUID format
            FGuid ParsedGuid;
            if (!FGuid::Parse(UuidString, ParsedGuid))
            {
                UE_LOG(LogTemp, Warning, TEXT("UpdateTwinPropertyUuid: Invalid UUID format: %s"), *UuidString);
                return false;
            }

            // Normalize to lowercase with hyphens
            FString NormalizedUuid = ParsedGuid.ToString(EGuidFormats::DigitsWithHyphens);

            Conn->Reducers->UpdatePropertyUuid(TwinId, PropertyName, NormalizedUuid);
            UE_LOG(LogTemp, Log, TEXT("UpdateTwinPropertyUuid: Twin=%s, Property=%s, Value=%s"),
                *TwinId, *PropertyName, *NormalizedUuid);
            return true;
        }
    }
    return false;
}

bool USTDBFunctionLibrary::CreateTwinWithMetadata(const FString& TwinId, const FString& ModelDtmi, double Latitude, double Longitude, double Elevation, ETTcLocationModeType LocationMode, const FString& StreamName, const FString& OptionalConnectionName)
{
    const FString ConnectionName = FSTDBHelperUtilities::ResolveConnectionName(OptionalConnectionName);

    UE_LOG(LogTemp, Log, TEXT("CreateTwinWithMetadata: TwinId=%s, ModelDtmi=%s, Lat=%f, Lon=%f, Elev=%f, LocationMode=%d, StreamName=%s"),
        *TwinId, *ModelDtmi, Latitude, Longitude, Elevation, static_cast<int32>(LocationMode), *StreamName);

    USTDBConnectionManager* ConnectionManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
    if (ConnectionManager)
    {
        UTTcDbConnection* Conn = ConnectionManager->GetCoreConnection(ConnectionName);
        if (Conn && Conn->Reducers)
        {
            // Build the twin creation data
            FTTcTwinWithMetadataCreationDataType TwinData;
            TwinData.TwinData.TwinId = TwinId;
            TwinData.TwinData.Dtmi = ModelDtmi;

            // Set location metadata
            TwinData.Metadata.LocationMode = LocationMode;
            TwinData.Metadata.GeoLocationLatitude.bHasValue = true;
            TwinData.Metadata.GeoLocationLatitude.Value = Latitude;
            TwinData.Metadata.GeoLocationLongitude.bHasValue = true;
            TwinData.Metadata.GeoLocationLongitude.Value = Longitude;
            TwinData.Metadata.GeoLocationElevation.bHasValue = true;
            TwinData.Metadata.GeoLocationElevation.Value = Elevation;

            // Set stream name if provided (for Dynamic mode)
            if (!StreamName.IsEmpty())
            {
                TwinData.Metadata.StreamName.bHasValue = true;
                TwinData.Metadata.StreamName.Value = StreamName;
            }

            Conn->Reducers->AddTwinWithMetadata(TwinData);
            UE_LOG(LogTemp, Log, TEXT("CreateTwinWithMetadata: Reducer called successfully"));
            return true;
        }
        else
        {
            UE_LOG(LogTemp, Error, TEXT("CreateTwinWithMetadata: Connection '%s' not found or no Reducers"), *ConnectionName);
        }
    }
    else
    {
        UE_LOG(LogTemp, Error, TEXT("CreateTwinWithMetadata: ConnectionManager not available"));
    }
    return false;
}

bool USTDBFunctionLibrary::DeleteTwinFromSTDB(const FString& TwinId, const FString& OptionalConnectionName)
{
    const FString ConnectionName = FSTDBHelperUtilities::ResolveConnectionName(OptionalConnectionName);

    UE_LOG(LogTemp, Warning, TEXT("[Spacetime Delete] DeleteTwinFromSTDB CALLED: TwinId=%s, ConnectionName=%s"), *TwinId, *ConnectionName);

    UTTcDbConnection* Conn = FSTDBHelperUtilities::GetCoreConnection(ConnectionName);
    if (Conn && Conn->Reducers)
    {
        Conn->Reducers->DeleteTwin(TwinId);
        UE_LOG(LogTemp, Warning, TEXT("[Spacetime Delete] Reducer called successfully for TwinId=%s"), *TwinId);
        return true;
    }
    else
    {
        UE_LOG(LogTemp, Error, TEXT("[Spacetime Delete] Could not get connection or Reducers for ConnectionName='%s'"), *ConnectionName);
    }
    return false;
}

//AGeoReferencingSystem* USTDBFunctionLibrary::SpawnGeoReferencingSystemActor(const FString& ConnectionName)
//{
//    /** World reference needed to get actors from the scene in editor mode */
//    UWorld* World = GetWorld();
//    if (!World)
//    {
//        return nullptr;
//    }
//
//    /** First attemp trying to find GeoReferencingSystem actor in the scene*/
//    AActor* GeoRefActor = UGameplayStatics::GetActorOfClass(World, AGeoReferencingSystem::StaticClass());
//    AGeoReferencingSystem* GeoRefSystem = Cast<AGeoReferencingSystem>(GeoRefActor);
//    if (GeoRefSystem == nullptr) {
//
//        /** Let's spawn a new one if GeoReferencingSystem actor not found in the scene */
//        AActor* GeoRefActorRef = World->SpawnActor(AGeoReferencingSystem::StaticClass());
//        GeoRefSystem = Cast<AGeoReferencingSystem>(GeoRefActorRef);
//        if (GeoRefSystem == nullptr) {
//
//            /** Print to log if spawning fails */
//            Handlers::LogHandler::AddMessageToLog("Creating Geo Referencing System Actor failed!", ELogMessageType::Error);
//            return GeoRefSystem;
//        }
//    }
//
//    /** Setting params after spawning GeoReferencingSystem actor */
//    GeoRefSystem->GeographicCRS = FString(TEXT("EPSG:4979"));
//    GeoRefSystem->PlanetShape = EPlanetShape::RoundPlanet;
//    GeoRefSystem->bOriginLocationInProjectedCRS = false;
//    GeoRefSystem->bOriginAtPlanetCenter = false;
//    GeoRefSystem->OriginLatitude = GeoRefOrigin.Latitude;
//    GeoRefSystem->OriginLongitude = GeoRefOrigin.Longitude;
//    GeoRefSystem->OriginAltitude = GeoRefOrigin.Altitude;
//    GeoRefSystem->ApplySettings();
//
//    GeoReferencing = GeoRefSystem;
//    return GeoRefSystem;
//}
