// Copyright 2026 Arvikasoft.

//#pragma once
//
//#include "CoreMinimal.h"
//#include "UObject/Object.h"
//#include "ModuleBindings/SpacetimeDBClient.g.h"
//#include "ModuleBindings/Types/PrimitivePropertyBoolType.g.h"
//#include "ModuleBindings/Types/PrimitivePropertyByteType.g.h"
//#include "ModuleBindings/Types/PrimitivePropertyBytesType.g.h"
//#include "ModuleBindings/Types/PrimitivePropertyDateType.g.h"
//#include "ModuleBindings/Types/PrimitivePropertyDateTimeType.g.h"
//#include "ModuleBindings/Types/PrimitivePropertyDecimalType.g.h"
//#include "ModuleBindings/Types/PrimitivePropertyDoubleType.g.h"
//#include "ModuleBindings/Types/PrimitivePropertyDurationType.g.h"
//#include "ModuleBindings/Types/PrimitivePropertyF32Type.g.h"
//#include "ModuleBindings/Types/PrimitivePropertyF64Type.g.h"
//#include "ModuleBindings/Types/PrimitivePropertyFloatType.g.h"
//#include "ModuleBindings/Types/PrimitivePropertyI128Type.g.h"
//#include "ModuleBindings/Types/PrimitivePropertyI16Type.g.h"
//#include "ModuleBindings/Types/PrimitivePropertyI256Type.g.h"
//#include "ModuleBindings/Types/PrimitivePropertyI32Type.g.h"
//#include "ModuleBindings/Types/PrimitivePropertyI64Type.g.h"
//#include "ModuleBindings/Types/PrimitivePropertyI8Type.g.h"
//#include "ModuleBindings/Types/PrimitivePropertyIntegerType.g.h"
//#include "ModuleBindings/Types/PrimitivePropertyLongType.g.h"
//#include "ModuleBindings/Types/PrimitivePropertyShortType.g.h"
//#include "ModuleBindings/Types/PrimitivePropertyStringType.g.h"
//#include "ModuleBindings/Types/PrimitivePropertyTimeType.g.h"
//#include "ModuleBindings/Types/PrimitivePropertyU128Type.g.h"
//#include "ModuleBindings/Types/PrimitivePropertyU16Type.g.h"
//#include "ModuleBindings/Types/PrimitivePropertyU256Type.g.h"
//#include "ModuleBindings/Types/PrimitivePropertyU32Type.g.h"
//#include "ModuleBindings/Types/PrimitivePropertyU64Type.g.h"
//#include "ModuleBindings/Types/PrimitivePropertyU8Type.g.h"
//#include "ModuleBindings/Types/PrimitivePropertyUnsignedByteType.g.h"
//#include "ModuleBindings/Types/PrimitivePropertyUnsignedIntegerType.g.h"
//#include "ModuleBindings/Types/PrimitivePropertyUnsignedLongType.g.h"
//#include "ModuleBindings/Types/PrimitivePropertyUnsignedShortType.g.h"
//#include "ModuleBindings/Types/PrimitivePropertyUuidType.g.h"
//
//#include "STDBPropertyEventHandler.generated.h"
//
//class USTDBSubscriptionManager;
//
//// Macro to generate handler declarations
//#define DECLARE_PRIMITIVE_PROPERTY_HANDLERS(DataType) \
//    UFUNCTION() \
//    void Handle##DataType##Insert(const FTTcEventContext& Context, const F##DataType##Type& NewRow); \
//    UFUNCTION() \
//    void Handle##DataType##Update(const FTTcEventContext& Context, const F##DataType##Type& OldRow, const F##DataType##Type& NewRow); \
//    UFUNCTION() \
//    void Handle##DataType##Delete(const FTTcEventContext& Context, const F##DataType##Type& DeletedRow);
//
//UCLASS()
//class STDBINTEGRATION_API USTDBPropertyEventHandler : public UObject
//{
//    GENERATED_BODY()
//
//public:
//    void Initialize(USTDBSubscriptionManager* InOwnerManager);
//
//    // Declare handlers using the macro for each primitive property type
//    DECLARE_PRIMITIVE_PROPERTY_HANDLERS(PrimitivePropertyBool)
//    DECLARE_PRIMITIVE_PROPERTY_HANDLERS(PrimitivePropertyByte)
//    DECLARE_PRIMITIVE_PROPERTY_HANDLERS(PrimitivePropertyBytes)
//    DECLARE_PRIMITIVE_PROPERTY_HANDLERS(PrimitivePropertyDate)
//    DECLARE_PRIMITIVE_PROPERTY_HANDLERS(PrimitivePropertyDateTime)
//    DECLARE_PRIMITIVE_PROPERTY_HANDLERS(PrimitivePropertyDecimal)
//    DECLARE_PRIMITIVE_PROPERTY_HANDLERS(PrimitivePropertyDouble)
//    DECLARE_PRIMITIVE_PROPERTY_HANDLERS(PrimitivePropertyDuration)
//    DECLARE_PRIMITIVE_PROPERTY_HANDLERS(PrimitivePropertyF32)
//    DECLARE_PRIMITIVE_PROPERTY_HANDLERS(PrimitivePropertyF64)
//    DECLARE_PRIMITIVE_PROPERTY_HANDLERS(PrimitivePropertyFloat)
//    DECLARE_PRIMITIVE_PROPERTY_HANDLERS(PrimitivePropertyI128)
//    DECLARE_PRIMITIVE_PROPERTY_HANDLERS(PrimitivePropertyI16)
//    DECLARE_PRIMITIVE_PROPERTY_HANDLERS(PrimitivePropertyI256)
//    DECLARE_PRIMITIVE_PROPERTY_HANDLERS(PrimitivePropertyI32)
//    DECLARE_PRIMITIVE_PROPERTY_HANDLERS(PrimitivePropertyI64)
//    DECLARE_PRIMITIVE_PROPERTY_HANDLERS(PrimitivePropertyI8)
//    DECLARE_PRIMITIVE_PROPERTY_HANDLERS(PrimitivePropertyInteger)
//    DECLARE_PRIMITIVE_PROPERTY_HANDLERS(PrimitivePropertyLong)
//    DECLARE_PRIMITIVE_PROPERTY_HANDLERS(PrimitivePropertyShort)
//    DECLARE_PRIMITIVE_PROPERTY_HANDLERS(PrimitivePropertyString)
//    DECLARE_PRIMITIVE_PROPERTY_HANDLERS(PrimitivePropertyTime)
//    DECLARE_PRIMITIVE_PROPERTY_HANDLERS(PrimitivePropertyU128)
//    DECLARE_PRIMITIVE_PROPERTY_HANDLERS(PrimitivePropertyU16)
//    DECLARE_PRIMITIVE_PROPERTY_HANDLERS(PrimitivePropertyU256)
//    DECLARE_PRIMITIVE_PROPERTY_HANDLERS(PrimitivePropertyU32)
//    DECLARE_PRIMITIVE_PROPERTY_HANDLERS(PrimitivePropertyU64)
//    DECLARE_PRIMITIVE_PROPERTY_HANDLERS(PrimitivePropertyU8)
//    DECLARE_PRIMITIVE_PROPERTY_HANDLERS(PrimitivePropertyUnsignedByte)
//    DECLARE_PRIMITIVE_PROPERTY_HANDLERS(PrimitivePropertyUnsignedInteger)
//    DECLARE_PRIMITIVE_PROPERTY_HANDLERS(PrimitivePropertyUnsignedLong)
//    DECLARE_PRIMITIVE_PROPERTY_HANDLERS(PrimitivePropertyUnsignedShort)
//    DECLARE_PRIMITIVE_PROPERTY_HANDLERS(PrimitivePropertyUuid)
//
//private:
//    UPROPERTY()
//    TObjectPtr<USTDBSubscriptionManager> OwnerManager;
//
//    // Generic helper to dispatch updates
//    //UFUNCTION()
//    void DispatchUpdate(const FString& TwinId, const UStruct* DataType, const FName& PropertyName, const void* DataPtr, bool bIsDelete = false);
//};

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "ModuleBindings/TTcSpacetimeDBClient.g.h"
#include "ModuleBindings/Types/TTcPrimitivePropertyBoolType.g.h"
#include "ModuleBindings/Types/TTcPrimitivePropertyByteType.g.h"
#include "ModuleBindings/Types/TTcPrimitivePropertyBytesType.g.h"
#include "ModuleBindings/Types/TTcPrimitivePropertyDateType.g.h"
#include "ModuleBindings/Types/TTcPrimitivePropertyDateTimeType.g.h"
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
#include "ModuleBindings/Types/TTcComplexPropertyType.g.h"

#include "STDBPropertyEventHandler.generated.h"

class USTDBSubscriptionManager;

UCLASS()
class STDBINTEGRATION_API USTDBPropertyEventHandler : public UObject
{
    GENERATED_BODY()

public:
    void Initialize(USTDBSubscriptionManager* InOwnerManager);

    // --- Handlers for all primitive types ---
    // Bool
    UFUNCTION() void HandlePrimitivePropertyBoolInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyBoolType& NewRow);
    UFUNCTION() void HandlePrimitivePropertyBoolUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyBoolType& OldRow, const FTTcPrimitivePropertyBoolType& NewRow);
    UFUNCTION() void HandlePrimitivePropertyBoolDelete(const FTTcEventContext& Context, const FTTcPrimitivePropertyBoolType& DeletedRow);

    // Byte
    UFUNCTION() void HandlePrimitivePropertyByteInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyByteType& NewRow);
    UFUNCTION() void HandlePrimitivePropertyByteUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyByteType& OldRow, const FTTcPrimitivePropertyByteType& NewRow);
    UFUNCTION() void HandlePrimitivePropertyByteDelete(const FTTcEventContext& Context, const FTTcPrimitivePropertyByteType& DeletedRow);

    // Bytes
    UFUNCTION() void HandlePrimitivePropertyBytesInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyBytesType& NewRow);
    UFUNCTION() void HandlePrimitivePropertyBytesUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyBytesType& OldRow, const FTTcPrimitivePropertyBytesType& NewRow);
    UFUNCTION() void HandlePrimitivePropertyBytesDelete(const FTTcEventContext& Context, const FTTcPrimitivePropertyBytesType& DeletedRow);

    // Date
    UFUNCTION() void HandlePrimitivePropertyDateInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyDateType& NewRow);
    UFUNCTION() void HandlePrimitivePropertyDateUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyDateType& OldRow, const FTTcPrimitivePropertyDateType& NewRow);
    UFUNCTION() void HandlePrimitivePropertyDateDelete(const FTTcEventContext& Context, const FTTcPrimitivePropertyDateType& DeletedRow);

    // DateTime
    UFUNCTION() void HandlePrimitivePropertyDateTimeInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyDateTimeType& NewRow);
    UFUNCTION() void HandlePrimitivePropertyDateTimeUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyDateTimeType& OldRow, const FTTcPrimitivePropertyDateTimeType& NewRow);
    UFUNCTION() void HandlePrimitivePropertyDateTimeDelete(const FTTcEventContext& Context, const FTTcPrimitivePropertyDateTimeType& DeletedRow);

    // Decimal
    UFUNCTION() void HandlePrimitivePropertyDecimalInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyDecimalType& NewRow);
    UFUNCTION() void HandlePrimitivePropertyDecimalUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyDecimalType& OldRow, const FTTcPrimitivePropertyDecimalType& NewRow);
    UFUNCTION() void HandlePrimitivePropertyDecimalDelete(const FTTcEventContext& Context, const FTTcPrimitivePropertyDecimalType& DeletedRow);

    // Double
    UFUNCTION() void HandlePrimitivePropertyDoubleInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyDoubleType& NewRow);
    UFUNCTION() void HandlePrimitivePropertyDoubleUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyDoubleType& OldRow, const FTTcPrimitivePropertyDoubleType& NewRow);
    UFUNCTION() void HandlePrimitivePropertyDoubleDelete(const FTTcEventContext& Context, const FTTcPrimitivePropertyDoubleType& DeletedRow);

    // Duration
    UFUNCTION() void HandlePrimitivePropertyDurationInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyDurationType& NewRow);
    UFUNCTION() void HandlePrimitivePropertyDurationUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyDurationType& OldRow, const FTTcPrimitivePropertyDurationType& NewRow);
    UFUNCTION() void HandlePrimitivePropertyDurationDelete(const FTTcEventContext& Context, const FTTcPrimitivePropertyDurationType& DeletedRow);

    // Float
    UFUNCTION() void HandlePrimitivePropertyFloatInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyFloatType& NewRow);
    UFUNCTION() void HandlePrimitivePropertyFloatUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyFloatType& OldRow, const FTTcPrimitivePropertyFloatType& NewRow);
    UFUNCTION() void HandlePrimitivePropertyFloatDelete(const FTTcEventContext& Context, const FTTcPrimitivePropertyFloatType& DeletedRow);

    // Integer
    UFUNCTION() void HandlePrimitivePropertyIntegerInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyIntegerType& NewRow);
    UFUNCTION() void HandlePrimitivePropertyIntegerUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyIntegerType& OldRow, const FTTcPrimitivePropertyIntegerType& NewRow);
    UFUNCTION() void HandlePrimitivePropertyIntegerDelete(const FTTcEventContext& Context, const FTTcPrimitivePropertyIntegerType& DeletedRow);

    // UnsignedByte
    UFUNCTION() void HandlePrimitivePropertyUnsignedByteInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyUnsignedByteType& NewRow);
    UFUNCTION() void HandlePrimitivePropertyUnsignedByteUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyUnsignedByteType& OldRow, const FTTcPrimitivePropertyUnsignedByteType& NewRow);
    UFUNCTION() void HandlePrimitivePropertyUnsignedByteDelete(const FTTcEventContext& Context, const FTTcPrimitivePropertyUnsignedByteType& DeletedRow);

    UFUNCTION() void HandlePrimitivePropertyUnsignedShortInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyUnsignedShortType& NewRow);
    UFUNCTION() void HandlePrimitivePropertyUnsignedShortUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyUnsignedShortType& OldRow, const FTTcPrimitivePropertyUnsignedShortType& NewRow);
    UFUNCTION() void HandlePrimitivePropertyUnsignedShortDelete(const FTTcEventContext& Context, const FTTcPrimitivePropertyUnsignedShortType& DeletedRow);

    UFUNCTION() void HandlePrimitivePropertyUnsignedIntegerInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyUnsignedIntegerType& NewRow);
    UFUNCTION() void HandlePrimitivePropertyUnsignedIntegerUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyUnsignedIntegerType& OldRow, const FTTcPrimitivePropertyUnsignedIntegerType& NewRow);
    UFUNCTION() void HandlePrimitivePropertyUnsignedIntegerDelete(const FTTcEventContext& Context, const FTTcPrimitivePropertyUnsignedIntegerType& DeletedRow);

    UFUNCTION() void HandlePrimitivePropertyUnsignedLongInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyUnsignedLongType& NewRow);
    UFUNCTION() void HandlePrimitivePropertyUnsignedLongUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyUnsignedLongType& OldRow, const FTTcPrimitivePropertyUnsignedLongType& NewRow);
    UFUNCTION() void HandlePrimitivePropertyUnsignedLongDelete(const FTTcEventContext& Context, const FTTcPrimitivePropertyUnsignedLongType& DeletedRow);

    UFUNCTION() void HandlePrimitivePropertyStringInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyStringType& NewRow);
    UFUNCTION() void HandlePrimitivePropertyStringUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyStringType& OldRow, const FTTcPrimitivePropertyStringType& NewRow);
    UFUNCTION() void HandlePrimitivePropertyStringDelete(const FTTcEventContext& Context, const FTTcPrimitivePropertyStringType& DeletedRow);

    UFUNCTION() void HandlePrimitivePropertyShortInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyShortType& NewRow);
    UFUNCTION() void HandlePrimitivePropertyShortUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyShortType& OldRow, const FTTcPrimitivePropertyShortType& NewRow);
    UFUNCTION() void HandlePrimitivePropertyShortDelete(const FTTcEventContext& Context, const FTTcPrimitivePropertyShortType& DeletedRow);

    UFUNCTION() void HandlePrimitivePropertyLongInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyLongType& NewRow);
    UFUNCTION() void HandlePrimitivePropertyLongUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyLongType& OldRow, const FTTcPrimitivePropertyLongType& NewRow);
    UFUNCTION() void HandlePrimitivePropertyLongDelete(const FTTcEventContext& Context, const FTTcPrimitivePropertyLongType& DeletedRow);

    UFUNCTION() void HandlePrimitivePropertyTimeInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyTimeType& NewRow);
    UFUNCTION() void HandlePrimitivePropertyTimeUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyTimeType& OldRow, const FTTcPrimitivePropertyTimeType& NewRow);
    UFUNCTION() void HandlePrimitivePropertyTimeDelete(const FTTcEventContext& Context, const FTTcPrimitivePropertyTimeType& DeletedRow);

    UFUNCTION() void HandlePrimitivePropertyUuidInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyUuidType& NewRow);
    UFUNCTION() void HandlePrimitivePropertyUuidUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyUuidType& OldRow, const FTTcPrimitivePropertyUuidType& NewRow);
    UFUNCTION() void HandlePrimitivePropertyUuidDelete(const FTTcEventContext& Context, const FTTcPrimitivePropertyUuidType& DeletedRow);

    // --- Complex Property Handlers ---
    UFUNCTION() void HandleComplexPropertyInsert(const FTTcEventContext& Context, const FTTcComplexPropertyType& NewRow);
    UFUNCTION() void HandleComplexPropertyUpdate(const FTTcEventContext& Context, const FTTcComplexPropertyType& OldRow, const FTTcComplexPropertyType& NewRow);
    UFUNCTION() void HandleComplexPropertyDelete(const FTTcEventContext& Context, const FTTcComplexPropertyType& DeletedRow);

    // --- Reducer Result Handlers (for debugging) ---
    UFUNCTION() void HandleUpdatePropertyDoubleReducerResult(const FTTcReducerEventContext& Context, const FString& TwinId, const FString& PropertyName, double Value);

    /**
     * @brief Replays a twin's current property values from the client cache into ONE listener.
     *
     * Initial-state replay. Reads every primitive
     * property row and every complex property row the client cache currently holds for
     * TwinId, and pushes each one through the exact same typed dispatch the live table
     * events use (DispatchPropertyValueToListener / DispatchComplexPropertyValueToListener).
     * A listener therefore cannot tell a replayed value from a real change.
     *
     * Only the listener passed in is touched: no other registered listener sees anything,
     * which is what makes this safe to call at registration time.
     *
     * Property names resolve through the same GetPropertyNameFromTwinPropertyId helper the
     * live path uses, so an unsynced twin_property definition falls back to
     * "UnknownProperty" identically in both paths.
     *
     * Deletes are never replayed: a deleted row is simply absent from the cache, and the
     * live path does not dispatch deletes either.
     *
     * Telemetry is deliberately NOT replayed. Telemetry is a stream of samples, not state,
     * so there is no "current value" to deliver.
     *
     * @param Listener The freshly registered listener to deliver current state to.
     * @param TwinId   The twin whose cached property rows should be replayed.
     * @return Number of property rows delivered (0 if the cache holds nothing for this twin,
     *         which is the normal case when the twin's subscription has not applied yet).
     */
    int32 ReplayTwinPropertiesToListener(UObject* Listener, const FString& TwinId);

private:
    UPROPERTY()
    TObjectPtr<USTDBSubscriptionManager> OwnerManager;

    FName GetPropertyNameFromTwinPropertyId(uint64 PropertyId);

    void DispatchUpdate(const FString& TwinId, const UStruct* DataType, const FName& PropertyName, const void* DataPtr, bool bIsDelete = false);

    void DispatchComplexPropertyUpdate(const FString& TwinId, const FName& PropertyName, const FTTcComplexValueType& Value, bool bIsDelete = false);

    /**
     * @brief The typed primitive-property call, for exactly one listener.
     *
     * Extracted from DispatchUpdate's target loop so that live dispatch and initial-state
     * replay share one body: if the two ever diverged, a replayed value would stop being
     * indistinguishable from a live one. DispatchUpdate calls this per collected target,
     * ReplayTwinPropertiesToListener calls it for the single listener being replayed to.
     *
     * @param Target       The listener to call. Ignored if invalid or not implementing ITurboTwinListener.
     * @param TwinId       The twin the value belongs to (first parameter of every callback).
     * @param DataType     StaticStruct of the row type, used to pick the typed callback.
     * @param PropertyName Resolved property name.
     * @param DataPtr      Pointer to the row struct matching DataType.
     */
    void DispatchPropertyValueToListener(UObject* Target, const FString& TwinId, const UStruct* DataType, const FName& PropertyName, const void* DataPtr);

    /**
     * @brief The typed complex-property call, for exactly one listener.
     *
     * Extracted from DispatchComplexPropertyUpdate's target loop for the same reason as
     * DispatchPropertyValueToListener: one body shared by live dispatch and replay.
     *
     * @param Target       The listener to call. Ignored if invalid or not implementing ITurboTwinListener.
     * @param TwinId       The twin the value belongs to.
     * @param PropertyName Resolved property name.
     * @param Value        The complex value; its Tag selects the callback.
     */
    void DispatchComplexPropertyValueToListener(UObject* Target, const FString& TwinId, const FName& PropertyName, const FTTcComplexValueType& Value);
};
