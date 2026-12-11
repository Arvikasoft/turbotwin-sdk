// Copyright 2026 Arvikasoft.

#include "STDBCoreTwinEventHandler.h"
#include "STDBSubscriptionManager.h"
#include "TurboTwinListener.h"
#include "ModuleBindings/Tables/TTcDtdlPropertyTable.g.h"
#include "ModuleBindings/Tables/TTcTurbotwinMetadataTable.g.h"
#include "Engine/GameEngine.h"
#include "Engine/GameInstance.h"

namespace
{
    /**
     * Runs Dispatch on every listener registered against this exact TwinId, skipping one object
     * that was already notified through the legacy TwinActorRegistry path.
     *
     * The twin lifecycle handlers below used to resolve a single actor from TwinActorRegistry,
     * so anything registered through the unified API (RegisterToTwin, and now
     * RegisterTwinListener from Blueprint) never heard these events at all.
     *
     * SpecificTwin scope ONLY, via GetSpecificTwinListeners rather than GetTwinUpdateListeners.
     * The callbacks dispatched from here (OnTwinDataUpdated, OnTwinDataDeleted,
     * OnTwinPropertyInserted) carry no TwinId, so a broadcast listener registered through
     * RegisterToAllTwins could not attribute them, and a listener that copies ATwinActor's
     * OnTwinDataDeleted pattern (Destroy()) would tear itself down on an unrelated twin's
     * deletion. Callbacks that DO carry TwinId (properties, metadata, transform) keep using the
     * broadcast-inclusive GetTwinUpdateListeners.
     */
    template <typename FDispatch>
    void ForEachListenerIn(const TArray<UObject*>& Listeners, UObject* AlreadyNotified, FDispatch&& Dispatch)
    {
        for (UObject* Listener : Listeners)
        {
            if (!IsValid(Listener) || Listener == AlreadyNotified)
            {
                continue;
            }

            if (Listener->GetClass()->ImplementsInterface(UTurboTwinListener::StaticClass()))
            {
                Dispatch(Listener);
            }
        }
    }

    template <typename FDispatch>
    void ForEachSpecificTwinListener(USTDBSubscriptionManager* Manager, const FString& TwinId, UObject* AlreadyNotified, FDispatch&& Dispatch)
    {
        if (Manager)
        {
            ForEachListenerIn(Manager->GetSpecificTwinListeners(TwinId), AlreadyNotified, Dispatch);
        }
    }

    /** Resolves the single legacy TwinActorRegistry entry for a twin, interface-checked; null when absent. */
    AActor* ResolveLegacyTwinActor(USTDBSubscriptionManager* Manager, const FString& TwinId)
    {
        if (Manager)
        {
            if (TWeakObjectPtr<AActor>* ActorPtr = Manager->TwinActorRegistry.Find(TwinId))
            {
                AActor* Actor = ActorPtr->Get();
                if (Actor && Actor->GetClass()->ImplementsInterface(UTurboTwinListener::StaticClass()))
                {
                    return Actor;
                }
            }
        }
        return nullptr;
    }
}

void USTDBCoreTwinEventHandler::Initialize(USTDBSubscriptionManager* InOwnerManager)
{
    OwnerManager = InOwnerManager;
}

// --- Handler Implementations ---
void USTDBCoreTwinEventHandler::HandleDigitalTwinInsert(const FTTcEventContext& Context, const FTTcDigitalTwinType& NewRow)
{
    if (!OwnerManager) return;
    UObject* NotifiedActor = ResolveLegacyTwinActor(OwnerManager, NewRow.TwinId);
    if (NotifiedActor)
    {
        UE_LOG(LogTemp, Verbose, TEXT("Dispatching DigitalTwin Insert/Update for Twin %s"), *NewRow.TwinId);
        // Can reuse the general update or add a specific interface function
        ITurboTwinListener::Execute_OnTwinDataUpdated(NotifiedActor, NewRow);
    }
    else
    {
        // Twin spawning is handled by TurboTwinSubsystem via OnTwinAddedNative delegate
        UE_LOG(LogTemp, Verbose, TEXT("New Twin ID: %s, DTMI: %s (spawn handled by TurboTwinSubsystem)"), *NewRow.TwinId, *NewRow.Dtmi);
    }

    // Listeners registered for this exact twin (widgets, Blueprint listeners, RegisterToTwin)
    ForEachSpecificTwinListener(OwnerManager, NewRow.TwinId, NotifiedActor, [&NewRow](UObject* Listener)
    {
        ITurboTwinListener::Execute_OnTwinDataUpdated(Listener, NewRow);
    });

    // Broadcast to general listeners (for change tracking in UI widgets)
    OwnerManager->OnTwinAddedNative.Broadcast(NewRow);
    OwnerManager->OnTwinAdded.Broadcast(NewRow);
}
void USTDBCoreTwinEventHandler::HandleDigitalTwinUpdate(const FTTcEventContext& Context, const FTTcDigitalTwinType& OldRow, const FTTcDigitalTwinType& NewRow)
{
    if (!OwnerManager) return;

    // Dispatch to registered TwinActor (same logic as Insert)
    UObject* NotifiedActor = ResolveLegacyTwinActor(OwnerManager, NewRow.TwinId);
    if (NotifiedActor)
    {
        UE_LOG(LogTemp, Verbose, TEXT("Dispatching DigitalTwin Update for Twin %s"), *NewRow.TwinId);
        ITurboTwinListener::Execute_OnTwinDataUpdated(NotifiedActor, NewRow);
    }

    // Listeners registered for this exact twin (widgets, Blueprint listeners, RegisterToTwin)
    ForEachSpecificTwinListener(OwnerManager, NewRow.TwinId, NotifiedActor, [&NewRow](UObject* Listener)
    {
        ITurboTwinListener::Execute_OnTwinDataUpdated(Listener, NewRow);
    });

    // Broadcast to general listeners (for change tracking in UI widgets)
    OwnerManager->OnTwinUpdatedNative.Broadcast(OldRow, NewRow);
    OwnerManager->OnTwinUpdated.Broadcast(OldRow, NewRow);
}
void USTDBCoreTwinEventHandler::HandleDigitalTwinDelete(const FTTcEventContext& Context, const FTTcDigitalTwinType& DeletedRow)
{
    if (!OwnerManager) return;
    UObject* NotifiedActor = ResolveLegacyTwinActor(OwnerManager, DeletedRow.TwinId);
    if (NotifiedActor)
    {
        UE_LOG(LogTemp, Verbose, TEXT("Dispatching DigitalTwin Delete for Twin %s"), *DeletedRow.TwinId);
        ITurboTwinListener::Execute_OnTwinDataDeleted(NotifiedActor, DeletedRow);
    }

    // Listeners registered for this exact twin (widgets, Blueprint listeners, RegisterToTwin)
    ForEachSpecificTwinListener(OwnerManager, DeletedRow.TwinId, NotifiedActor, [&DeletedRow](UObject* Listener)
    {
        ITurboTwinListener::Execute_OnTwinDataDeleted(Listener, DeletedRow);
    });

    // Clean up registry if manager doesn't do it
    OwnerManager->TwinActorRegistry.Remove(DeletedRow.TwinId);

    // Broadcast to general listeners (for change tracking in UI widgets)
    OwnerManager->OnTwinDeletedNative.Broadcast(DeletedRow);
    OwnerManager->OnTwinDeleted.Broadcast(DeletedRow);
}

void USTDBCoreTwinEventHandler::HandleTwinPropertyInsert(const FTTcEventContext& Context, const FTTcTwinPropertyType& NewRow)
{
    if (!OwnerManager)
        return;

    AActor* LegacyActor = ResolveLegacyTwinActor(OwnerManager, NewRow.TwinId);

    // SpecificTwin scope only: OnTwinPropertyInserted carries no TwinId, so a broadcast listener
    // could not tell which twin the property appeared on. Same reasoning as
    // ForEachSpecificTwinListener above.
    const TArray<UObject*> SpecificListeners = OwnerManager->GetSpecificTwinListeners(NewRow.TwinId);
    if (!LegacyActor && SpecificListeners.Num() == 0)
    {
        return; // Nobody is listening, skip the two cache lookups below.
    }

    UE_LOG(LogTemp, Verbose, TEXT("Dispatching DigitalTwin Insert property for Twin %s"), *NewRow.TwinId);
    const FString PropertyName = Context.Db->DtdlProperty->Id->Find(NewRow.DtdlPropertyId).Name;
    const FTTcSchemaValueType Schema = Context.Db->DtdlProperty->Id->Find(NewRow.PropertyId).Schema;

    if (LegacyActor)
    {
        ITurboTwinListener::Execute_OnTwinPropertyInserted(LegacyActor, PropertyName, Schema);
    }

    // Listeners registered for this exact twin (widgets, Blueprint listeners, RegisterToTwin)
    ForEachListenerIn(SpecificListeners, LegacyActor, [&PropertyName, &Schema](UObject* Listener)
    {
        ITurboTwinListener::Execute_OnTwinPropertyInserted(Listener, PropertyName, Schema);
    });
}
void USTDBCoreTwinEventHandler::HandleTwinPropertyUpdate(const FTTcEventContext& Context, const FTTcTwinPropertyType& OldRow, const FTTcTwinPropertyType& NewRow)
{
    // TODO: Dispatch update to actor
}
void USTDBCoreTwinEventHandler::HandleTwinPropertyDelete(const FTTcEventContext& Context, const FTTcTwinPropertyType& DeletedRow)
{
    // TODO: Dispatch delete to actor
}

//void USTDBCoreTwinEventHandler::HandleTwinTelemetryInsert(const FTTcEventContext& Context, const FTTcTwinTelemetryType& NewRow)
//{
//    // TODO: Dispatch update to actor
//}

void USTDBCoreTwinEventHandler::HandleTwinAssetBindingInsert(const FTTcEventContext& /*Context*/, const FTTcTwinAssetBindingType& NewRow)
{
    if (OwnerManager) { OwnerManager->OnTwinAssetBindingChangedNative.Broadcast(NewRow.TwinId); }
}
void USTDBCoreTwinEventHandler::HandleTwinAssetBindingUpdate(const FTTcEventContext& /*Context*/, const FTTcTwinAssetBindingType& /*OldRow*/, const FTTcTwinAssetBindingType& NewRow)
{
    if (OwnerManager) { OwnerManager->OnTwinAssetBindingChangedNative.Broadcast(NewRow.TwinId); }
}
void USTDBCoreTwinEventHandler::HandleTwinAssetBindingDelete(const FTTcEventContext& /*Context*/, const FTTcTwinAssetBindingType& DeletedRow)
{
    // Unlinking is a change too: the twin falls back to its model binding, or to
    // the default mesh. Same signal, the listener re-resolves either way.
    if (OwnerManager) { OwnerManager->OnTwinAssetBindingChangedNative.Broadcast(DeletedRow.TwinId); }
}

void USTDBCoreTwinEventHandler::HandleModelAssetBindingInsert(const FTTcEventContext& /*Context*/, const FTTcModelAssetBindingType& NewRow)
{
    if (OwnerManager) { OwnerManager->OnModelAssetBindingChangedNative.Broadcast(NewRow.Dtmi); }
}
void USTDBCoreTwinEventHandler::HandleModelAssetBindingUpdate(const FTTcEventContext& /*Context*/, const FTTcModelAssetBindingType& /*OldRow*/, const FTTcModelAssetBindingType& NewRow)
{
    if (OwnerManager) { OwnerManager->OnModelAssetBindingChangedNative.Broadcast(NewRow.Dtmi); }
}
void USTDBCoreTwinEventHandler::HandleModelAssetBindingDelete(const FTTcEventContext& /*Context*/, const FTTcModelAssetBindingType& DeletedRow)
{
    if (OwnerManager) { OwnerManager->OnModelAssetBindingChangedNative.Broadcast(DeletedRow.Dtmi); }
}

void USTDBCoreTwinEventHandler::HandleTwinRelationshipInstanceInsert(const FTTcEventContext& Context, const FTTcTwinRelationshipInstanceType& NewRow)
{
    // TODO: Dispatch update to actors involved (Source and Target?)
}
void USTDBCoreTwinEventHandler::HandleTwinRelationshipInstanceUpdate(const FTTcEventContext& Context, const FTTcTwinRelationshipInstanceType& OldRow, const FTTcTwinRelationshipInstanceType& NewRow)
{
    // TODO: Dispatch update to actors involved
}
void USTDBCoreTwinEventHandler::HandleTwinRelationshipInstanceDelete(const FTTcEventContext& Context, const FTTcTwinRelationshipInstanceType& DeletedRow)
{
    // TODO: Dispatch delete to actors involved
}

void USTDBCoreTwinEventHandler::HandleTurboTwinMetadataInsert(const FTTcEventContext& Context, const FTTcTurboTwinMetadataType& NewRow)
{
    if (!OwnerManager) return;

    // Notify native listeners (e.g. TurboTwinSubsystem deferred geo-ref) that metadata arrived.
    OwnerManager->OnTwinMetadataInsertedNative.Broadcast(NewRow);

    // Get all listeners for this twin (specific + global + by-model-type)
    TArray<UObject*> Listeners = OwnerManager->GetTwinUpdateListeners(NewRow.TwinId);
    for (UObject* Listener : Listeners)
    {
        if (Listener && Listener->GetClass()->ImplementsInterface(UTurboTwinListener::StaticClass()))
        {
            UE_LOG(LogTemp, Verbose, TEXT("Dispatching Metadata Insert for Twin %s to listener %s"),
                *NewRow.TwinId, *Listener->GetName());
            ITurboTwinListener::Execute_OnMetadataInserted(Listener, NewRow.TwinId, NewRow);
        }
    }
}

void USTDBCoreTwinEventHandler::HandleTurboTwinMetadataUpdate(const FTTcEventContext& Context, const FTTcTurboTwinMetadataType& OldRow, const FTTcTurboTwinMetadataType& NewRow)
{
    if (!OwnerManager) return;

    // Notify native listeners (e.g. TurboTwinSubsystem deferred geo-ref) that metadata changed.
    OwnerManager->OnTwinMetadataUpdatedNative.Broadcast(OldRow, NewRow);

    // Get all listeners for this twin (specific + global + by-model-type)
    TArray<UObject*> Listeners = OwnerManager->GetTwinUpdateListeners(NewRow.TwinId);
    for (UObject* Listener : Listeners)
    {
        if (Listener && Listener->GetClass()->ImplementsInterface(UTurboTwinListener::StaticClass()))
        {
            UE_LOG(LogTemp, Verbose, TEXT("Dispatching Metadata Update for Twin %s to listener %s"),
                *NewRow.TwinId, *Listener->GetName());
            ITurboTwinListener::Execute_OnMetadataUpdated(Listener, NewRow.TwinId, OldRow, NewRow);
        }
    }
}

void USTDBCoreTwinEventHandler::HandleTwinPositionInsert(const FTTcEventContext& Context, const FTTcTwinPositionType& NewRow)
{
    DispatchPoseChangeAsMetadataUpdate(Context, NewRow.TwinId);
}

void USTDBCoreTwinEventHandler::HandleTwinPositionUpdate(const FTTcEventContext& Context, const FTTcTwinPositionType& OldRow, const FTTcTwinPositionType& NewRow)
{
    DispatchPoseChangeAsMetadataUpdate(Context, NewRow.TwinId);
}

void USTDBCoreTwinEventHandler::DispatchPoseChangeAsMetadataUpdate(const FTTcEventContext& Context, const FString& TwinId)
{
    if (!OwnerManager) return;

    UTTcRemoteTables* Db = OwnerManager->GetDatabaseCache();
    if (!Db || !Db->TurbotwinMetadata) return;

    // Listeners re-read the pose from the client cache, so old == new is fine:
    // the row only carries the mode/stream context the handlers gate on.
    const FTTcTurboTwinMetadataType Metadata = Db->TurbotwinMetadata->TwinId->Find(TwinId);
    if (Metadata.TwinId != TwinId)
    {
        // A pose arrived before its metadata row. The metadata insert that
        // follows applies the pose itself, so there is nothing to do here.
        return;
    }

    HandleTurboTwinMetadataUpdate(Context, Metadata, Metadata);
}

void USTDBCoreTwinEventHandler::HandleTurboTwinMetadataDelete(const FTTcEventContext& Context, const FTTcTurboTwinMetadataType& DeletedRow)
{
    if (!OwnerManager) return;

    // Get all listeners for this twin (specific + global + by-model-type)
    TArray<UObject*> Listeners = OwnerManager->GetTwinUpdateListeners(DeletedRow.TwinId);
    for (UObject* Listener : Listeners)
    {
        if (Listener && Listener->GetClass()->ImplementsInterface(UTurboTwinListener::StaticClass()))
        {
            UE_LOG(LogTemp, Verbose, TEXT("Dispatching Metadata Delete for Twin %s to listener %s"),
                *DeletedRow.TwinId, *Listener->GetName());
            ITurboTwinListener::Execute_OnMetadataDeleted(Listener, DeletedRow.TwinId, DeletedRow);
        }
    }
}