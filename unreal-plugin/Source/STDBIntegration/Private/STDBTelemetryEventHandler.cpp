// Copyright 2026 Arvikasoft.

#include "STDBTelemetryEventHandler.h"
#include "STDBSubscriptionManager.h"
#include "TurboTwinListener.h"
#include "ModuleBindings/Tables/TTcTwinTelemetryLinkTable.g.h"

void USTDBTelemetryEventHandler::Initialize(USTDBSubscriptionManager* InOwnerManager)
{
    OwnerManager = InOwnerManager;
    UE_LOG(LogTemp, Log, TEXT("STDBTelemetryEventHandler: Initialized"));
}

template <typename TRow, typename TInvoke>
void USTDBTelemetryEventHandler::Route(const TRow& NewRow, TInvoke Invoke)
{
    // Look up the twin from the core module's TwinTelemetryLink table.
    UTTcRemoteTables* CoreCache = OwnerManager ? OwnerManager->GetDatabaseCache() : nullptr;
    if (!CoreCache || !CoreCache->TwinTelemetryLink || !CoreCache->TwinTelemetryLink->StreamName)
    {
        UE_LOG(LogTemp, Warning, TEXT("TelemetryHandler: TwinTelemetryLink cache not available, dropping StreamName=%s"), *NewRow.StreamName);
        return;
    }

    const TArray<FTTcTwinTelemetryLinkType> Links = CoreCache->TwinTelemetryLink->StreamName->Filter(NewRow.StreamName);
    if (Links.Num() == 0)
    {
        UE_LOG(LogTemp, Verbose, TEXT("TelemetryHandler: No TwinTelemetryLink found for StreamName=%s"), *NewRow.StreamName);
        return;
    }
    const FTTcTwinTelemetryLinkType& Link = Links[0];

    // Dispatch the link's SHORT telemetry name ("speed_kmh"), not the twin-prefixed stream
    // name ("TRK_..._speed_kmh"): per-twin listeners (payload Blueprints especially) match on
    // the short name, the stream name is a transport detail. Legacy links without one fall
    // back to the stream name.
    const FString& Name = Link.TelemetryName.IsEmpty() ? NewRow.StreamName : Link.TelemetryName;

    // Unified listener registry (UObjects, widgets and actors alike).
    TSet<UObject*> Dispatched;
    for (UObject* Listener : OwnerManager->GetTwinUpdateListeners(Link.TwinId))
    {
        if (Listener && Listener->GetClass()->ImplementsInterface(UTurboTwinListener::StaticClass()))
        {
            Invoke(Listener, Name, NewRow);
            Dispatched.Add(Listener);
        }
    }

    // Legacy TwinActorRegistry, for actors that never registered as listeners.
    const TWeakObjectPtr<AActor>* ActorPtr = OwnerManager->TwinActorRegistry.Find(Link.TwinId);
    AActor* Actor = ActorPtr ? ActorPtr->Get() : nullptr;
    if (Actor && !Dispatched.Contains(Actor) && Actor->GetClass()->ImplementsInterface(UTurboTwinListener::StaticClass()))
    {
        Invoke(Actor, Name, NewRow);
    }
}

// BlueprintNativeEvent callbacks go through the generated Execute_ thunk so Blueprint and
// C++ implementers both hear them; the seven schemas Blueprint cannot carry are plain
// virtuals on the interface and reach C++ implementers only.
#define TT_INVOKE_BP(T, Fn) \
    [](UObject* L, const FString& N, const FTTtPrimitiveTelemetry##T##Type& R) { ITurboTwinListener::Execute_##Fn(L, N, R.Value, R.EventTime); }
#define TT_INVOKE_NATIVE(T, Fn) \
    [](UObject* L, const FString& N, const FTTtPrimitiveTelemetry##T##Type& R) { if (ITurboTwinListener* I = Cast<ITurboTwinListener>(L)) { I->Fn(N, R.Value, R.EventTime); } }

#define TT_TELEMETRY_HANDLERS(T, INVOKE) \
    void USTDBTelemetryEventHandler::HandlePrimitiveTelemetry##T##Insert(const FTTtEventContext&, const FTTtPrimitiveTelemetry##T##Type& NewRow) \
    { \
        Route(NewRow, INVOKE); \
    } \
    void USTDBTelemetryEventHandler::HandlePrimitiveTelemetry##T##Update(const FTTtEventContext&, const FTTtPrimitiveTelemetry##T##Type&, const FTTtPrimitiveTelemetry##T##Type& NewRow) \
    { \
        Route(NewRow, INVOKE); \
    }

TT_TELEMETRY_HANDLERS(Bool,            TT_INVOKE_BP(Bool, OnTelemetryBoolReceived))
TT_TELEMETRY_HANDLERS(Byte,            TT_INVOKE_NATIVE(Byte, OnTelemetryByteReceived))
TT_TELEMETRY_HANDLERS(Bytes,           TT_INVOKE_NATIVE(Bytes, OnTelemetryBytesReceived))
TT_TELEMETRY_HANDLERS(Date,            TT_INVOKE_BP(Date, OnTelemetryDateReceived))
TT_TELEMETRY_HANDLERS(DateTime,        TT_INVOKE_BP(DateTime, OnTelemetryDateTimeReceived))
TT_TELEMETRY_HANDLERS(Decimal,         TT_INVOKE_BP(Decimal, OnTelemetryDecimalReceived))
TT_TELEMETRY_HANDLERS(Double,          TT_INVOKE_BP(Double, OnTelemetryDoubleReceived))
TT_TELEMETRY_HANDLERS(Duration,        TT_INVOKE_BP(Duration, OnTelemetryDurationReceived))
TT_TELEMETRY_HANDLERS(Float,           TT_INVOKE_BP(Float, OnTelemetryFloatReceived))
TT_TELEMETRY_HANDLERS(Integer,         TT_INVOKE_BP(Integer, OnTelemetryIntegerReceived))
TT_TELEMETRY_HANDLERS(Long,            TT_INVOKE_BP(Long, OnTelemetryLongReceived))
TT_TELEMETRY_HANDLERS(Short,           TT_INVOKE_NATIVE(Short, OnTelemetryShortReceived))
TT_TELEMETRY_HANDLERS(String,          TT_INVOKE_BP(String, OnTelemetryStringReceived))
TT_TELEMETRY_HANDLERS(Time,            TT_INVOKE_BP(Time, OnTelemetryTimeReceived))
TT_TELEMETRY_HANDLERS(UnsignedByte,    TT_INVOKE_NATIVE(UnsignedByte, OnTelemetryUnsignedByteReceived))
TT_TELEMETRY_HANDLERS(UnsignedInteger, TT_INVOKE_NATIVE(UnsignedInteger, OnTelemetryUnsignedIntegerReceived))
TT_TELEMETRY_HANDLERS(UnsignedLong,    TT_INVOKE_NATIVE(UnsignedLong, OnTelemetryUnsignedLongReceived))
TT_TELEMETRY_HANDLERS(UnsignedShort,   TT_INVOKE_NATIVE(UnsignedShort, OnTelemetryUnsignedShortReceived))
TT_TELEMETRY_HANDLERS(Uuid,            TT_INVOKE_BP(Uuid, OnTelemetryUuidReceived))

#undef TT_TELEMETRY_HANDLERS
#undef TT_INVOKE_NATIVE
#undef TT_INVOKE_BP
