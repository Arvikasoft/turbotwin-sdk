// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"

// Telemetry Module Bindings (TTt prefix)
#include "ModuleBindings/TTtSpacetimeDBClient.g.h"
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

#include "STDBTelemetryEventHandler.generated.h"

class USTDBSubscriptionManager;

/**
 * Every primitive telemetry table, by the suffix shared between the table proxy
 * (Db->PrimitiveTelemetry<T>), its row type (FTTtPrimitiveTelemetry<T>Type) and the
 * handler pair below. X-macro so the subscription manager binds and unbinds them all
 * in one place.
 */
#define TT_FOREACH_PRIMITIVE_TELEMETRY(X) \
    X(Bool) X(Byte) X(Bytes) X(Date) X(DateTime) X(Decimal) X(Double) X(Duration) X(Float) \
    X(Integer) X(Long) X(Short) X(String) X(Time) X(UnsignedByte) X(UnsignedInteger) \
    X(UnsignedLong) X(UnsignedShort) X(Uuid)

/**
 * @brief Routes primitive telemetry rows to the twin's ITurboTwinListener implementers.
 *
 * One Insert/Update handler pair per table; each resolves the stream's twin through the
 * core TwinTelemetryLink cache and calls the matching OnTelemetry<T>Received.
 */
UCLASS()
class STDBINTEGRATION_API USTDBTelemetryEventHandler : public UObject
{
    GENERATED_BODY()

public:
    void Initialize(USTDBSubscriptionManager* InOwnerManager);

    // Written out by hand: UHT does not expand macros.
    UFUNCTION() void HandlePrimitiveTelemetryBoolInsert(const FTTtEventContext& Context, const FTTtPrimitiveTelemetryBoolType& NewRow);
    UFUNCTION() void HandlePrimitiveTelemetryBoolUpdate(const FTTtEventContext& Context, const FTTtPrimitiveTelemetryBoolType& OldRow, const FTTtPrimitiveTelemetryBoolType& NewRow);
    UFUNCTION() void HandlePrimitiveTelemetryByteInsert(const FTTtEventContext& Context, const FTTtPrimitiveTelemetryByteType& NewRow);
    UFUNCTION() void HandlePrimitiveTelemetryByteUpdate(const FTTtEventContext& Context, const FTTtPrimitiveTelemetryByteType& OldRow, const FTTtPrimitiveTelemetryByteType& NewRow);
    UFUNCTION() void HandlePrimitiveTelemetryBytesInsert(const FTTtEventContext& Context, const FTTtPrimitiveTelemetryBytesType& NewRow);
    UFUNCTION() void HandlePrimitiveTelemetryBytesUpdate(const FTTtEventContext& Context, const FTTtPrimitiveTelemetryBytesType& OldRow, const FTTtPrimitiveTelemetryBytesType& NewRow);
    UFUNCTION() void HandlePrimitiveTelemetryDateInsert(const FTTtEventContext& Context, const FTTtPrimitiveTelemetryDateType& NewRow);
    UFUNCTION() void HandlePrimitiveTelemetryDateUpdate(const FTTtEventContext& Context, const FTTtPrimitiveTelemetryDateType& OldRow, const FTTtPrimitiveTelemetryDateType& NewRow);
    UFUNCTION() void HandlePrimitiveTelemetryDateTimeInsert(const FTTtEventContext& Context, const FTTtPrimitiveTelemetryDateTimeType& NewRow);
    UFUNCTION() void HandlePrimitiveTelemetryDateTimeUpdate(const FTTtEventContext& Context, const FTTtPrimitiveTelemetryDateTimeType& OldRow, const FTTtPrimitiveTelemetryDateTimeType& NewRow);
    UFUNCTION() void HandlePrimitiveTelemetryDecimalInsert(const FTTtEventContext& Context, const FTTtPrimitiveTelemetryDecimalType& NewRow);
    UFUNCTION() void HandlePrimitiveTelemetryDecimalUpdate(const FTTtEventContext& Context, const FTTtPrimitiveTelemetryDecimalType& OldRow, const FTTtPrimitiveTelemetryDecimalType& NewRow);
    UFUNCTION() void HandlePrimitiveTelemetryDoubleInsert(const FTTtEventContext& Context, const FTTtPrimitiveTelemetryDoubleType& NewRow);
    UFUNCTION() void HandlePrimitiveTelemetryDoubleUpdate(const FTTtEventContext& Context, const FTTtPrimitiveTelemetryDoubleType& OldRow, const FTTtPrimitiveTelemetryDoubleType& NewRow);
    UFUNCTION() void HandlePrimitiveTelemetryDurationInsert(const FTTtEventContext& Context, const FTTtPrimitiveTelemetryDurationType& NewRow);
    UFUNCTION() void HandlePrimitiveTelemetryDurationUpdate(const FTTtEventContext& Context, const FTTtPrimitiveTelemetryDurationType& OldRow, const FTTtPrimitiveTelemetryDurationType& NewRow);
    UFUNCTION() void HandlePrimitiveTelemetryFloatInsert(const FTTtEventContext& Context, const FTTtPrimitiveTelemetryFloatType& NewRow);
    UFUNCTION() void HandlePrimitiveTelemetryFloatUpdate(const FTTtEventContext& Context, const FTTtPrimitiveTelemetryFloatType& OldRow, const FTTtPrimitiveTelemetryFloatType& NewRow);
    UFUNCTION() void HandlePrimitiveTelemetryIntegerInsert(const FTTtEventContext& Context, const FTTtPrimitiveTelemetryIntegerType& NewRow);
    UFUNCTION() void HandlePrimitiveTelemetryIntegerUpdate(const FTTtEventContext& Context, const FTTtPrimitiveTelemetryIntegerType& OldRow, const FTTtPrimitiveTelemetryIntegerType& NewRow);
    UFUNCTION() void HandlePrimitiveTelemetryLongInsert(const FTTtEventContext& Context, const FTTtPrimitiveTelemetryLongType& NewRow);
    UFUNCTION() void HandlePrimitiveTelemetryLongUpdate(const FTTtEventContext& Context, const FTTtPrimitiveTelemetryLongType& OldRow, const FTTtPrimitiveTelemetryLongType& NewRow);
    UFUNCTION() void HandlePrimitiveTelemetryShortInsert(const FTTtEventContext& Context, const FTTtPrimitiveTelemetryShortType& NewRow);
    UFUNCTION() void HandlePrimitiveTelemetryShortUpdate(const FTTtEventContext& Context, const FTTtPrimitiveTelemetryShortType& OldRow, const FTTtPrimitiveTelemetryShortType& NewRow);
    UFUNCTION() void HandlePrimitiveTelemetryStringInsert(const FTTtEventContext& Context, const FTTtPrimitiveTelemetryStringType& NewRow);
    UFUNCTION() void HandlePrimitiveTelemetryStringUpdate(const FTTtEventContext& Context, const FTTtPrimitiveTelemetryStringType& OldRow, const FTTtPrimitiveTelemetryStringType& NewRow);
    UFUNCTION() void HandlePrimitiveTelemetryTimeInsert(const FTTtEventContext& Context, const FTTtPrimitiveTelemetryTimeType& NewRow);
    UFUNCTION() void HandlePrimitiveTelemetryTimeUpdate(const FTTtEventContext& Context, const FTTtPrimitiveTelemetryTimeType& OldRow, const FTTtPrimitiveTelemetryTimeType& NewRow);
    UFUNCTION() void HandlePrimitiveTelemetryUnsignedByteInsert(const FTTtEventContext& Context, const FTTtPrimitiveTelemetryUnsignedByteType& NewRow);
    UFUNCTION() void HandlePrimitiveTelemetryUnsignedByteUpdate(const FTTtEventContext& Context, const FTTtPrimitiveTelemetryUnsignedByteType& OldRow, const FTTtPrimitiveTelemetryUnsignedByteType& NewRow);
    UFUNCTION() void HandlePrimitiveTelemetryUnsignedIntegerInsert(const FTTtEventContext& Context, const FTTtPrimitiveTelemetryUnsignedIntegerType& NewRow);
    UFUNCTION() void HandlePrimitiveTelemetryUnsignedIntegerUpdate(const FTTtEventContext& Context, const FTTtPrimitiveTelemetryUnsignedIntegerType& OldRow, const FTTtPrimitiveTelemetryUnsignedIntegerType& NewRow);
    UFUNCTION() void HandlePrimitiveTelemetryUnsignedLongInsert(const FTTtEventContext& Context, const FTTtPrimitiveTelemetryUnsignedLongType& NewRow);
    UFUNCTION() void HandlePrimitiveTelemetryUnsignedLongUpdate(const FTTtEventContext& Context, const FTTtPrimitiveTelemetryUnsignedLongType& OldRow, const FTTtPrimitiveTelemetryUnsignedLongType& NewRow);
    UFUNCTION() void HandlePrimitiveTelemetryUnsignedShortInsert(const FTTtEventContext& Context, const FTTtPrimitiveTelemetryUnsignedShortType& NewRow);
    UFUNCTION() void HandlePrimitiveTelemetryUnsignedShortUpdate(const FTTtEventContext& Context, const FTTtPrimitiveTelemetryUnsignedShortType& OldRow, const FTTtPrimitiveTelemetryUnsignedShortType& NewRow);
    UFUNCTION() void HandlePrimitiveTelemetryUuidInsert(const FTTtEventContext& Context, const FTTtPrimitiveTelemetryUuidType& NewRow);
    UFUNCTION() void HandlePrimitiveTelemetryUuidUpdate(const FTTtEventContext& Context, const FTTtPrimitiveTelemetryUuidType& OldRow, const FTTtPrimitiveTelemetryUuidType& NewRow);

private:
    UPROPERTY()
    TObjectPtr<USTDBSubscriptionManager> OwnerManager;

    /** Resolve the row's twin and short telemetry name, then Invoke(Listener, Name, Row) on each of the twin's listeners. */
    template <typename TRow, typename TInvoke>
    void Route(const TRow& NewRow, TInvoke Invoke);
};
