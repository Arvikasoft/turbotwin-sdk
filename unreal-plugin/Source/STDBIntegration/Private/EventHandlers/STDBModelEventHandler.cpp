// Copyright 2026 Arvikasoft.


#include "EventHandlers/STDBModelEventHandler.h"
#include "STDBSubscriptionManager.h"
#include "TurboTwinListener.h"
#include "Components/Widget.h"
#include "GameFramework/GameStateBase.h"

void USTDBModelEventHandler::Initialize(USTDBSubscriptionManager* InOwnerManager)
{
    OwnerManager = InOwnerManager;
}

void USTDBModelEventHandler::HandleDtdlInterfaceInsert(const FTTcEventContext& Context, const FTTcDtdlInterfaceType& NewRow)
{
    // Initial Logging
    UE_LOG(LogTemp, Verbose, TEXT("Dispatching DtdlInterface Insert for Interface %s"), *NewRow.Dtmi);

    // Broadcast native delegate for Slate widgets
    if (OwnerManager)
    {
        OwnerManager->OnModelAddedNative.Broadcast(NewRow);
        OwnerManager->OnModelAdded.Broadcast(NewRow);
    }

    if (!OwnerManager)
    {
        return;
    }

    // Use unified listener registry - O(1) lookup for all listener types
    TArray<UObject*> Targets = OwnerManager->GetModelUpdateListeners(NewRow.Dtmi);

    // Also check legacy RegisteredWidgets for backward compatibility
    for (UWidget* Widget : OwnerManager->RegisteredWidgets)
    {
        if (Widget && Widget->GetClass()->ImplementsInterface(UTurboTwinListener::StaticClass()))
        {
            Targets.AddUnique(Widget);
        }
    }

    // Dispatch to all listeners
    for (UObject* Target : Targets)
    {
        if (!Target || !IsValid(Target))
        {
            continue;
        }

        if (Target->GetClass()->ImplementsInterface(UTurboTwinListener::StaticClass()))
        {
            // Call new callback with Dtmi parameter
            ITurboTwinListener::Execute_OnModelInserted(Target, NewRow.Dtmi, NewRow);
            // Call legacy callback for backward compatibility
            PRAGMA_DISABLE_DEPRECATION_WARNINGS
            ITurboTwinListener::Execute_OnModelAddedLegacy(Target, NewRow);
            PRAGMA_ENABLE_DEPRECATION_WARNINGS
            UE_LOG(LogTemp, Verbose, TEXT("Dispatched OnModelInserted to: %s"), *Target->GetName());
        }
    }
}

void USTDBModelEventHandler::HandleDtdlInterfaceUpdate(const FTTcEventContext& Context, const FTTcDtdlInterfaceType& OldRow, const FTTcDtdlInterfaceType& NewRow)
{
    // Initial Logging
    UE_LOG(LogTemp, Warning, TEXT("Dispatching DtdlInterface Update for Interface %s"), *NewRow.Dtmi);

    // Broadcast native delegate for Slate widgets
    if (OwnerManager)
    {
        OwnerManager->OnModelUpdatedNative.Broadcast(OldRow, NewRow);
        OwnerManager->OnModelUpdated.Broadcast(OldRow, NewRow);
    }

    if (!OwnerManager)
    {
        return;
    }

    // Use unified listener registry - O(1) lookup for all listener types
    TArray<UObject*> Targets = OwnerManager->GetModelUpdateListeners(NewRow.Dtmi);

    // Also check legacy RegisteredWidgets for backward compatibility
    for (UWidget* Widget : OwnerManager->RegisteredWidgets)
    {
        if (Widget && Widget->GetClass()->ImplementsInterface(UTurboTwinListener::StaticClass()))
        {
            Targets.AddUnique(Widget);
        }
    }

    // Dispatch to all listeners
    for (UObject* Target : Targets)
    {
        if (!Target || !IsValid(Target))
        {
            continue;
        }

        if (Target->GetClass()->ImplementsInterface(UTurboTwinListener::StaticClass()))
        {
            // Call new callback with Dtmi parameter
            ITurboTwinListener::Execute_OnModelUpdated(Target, NewRow.Dtmi, OldRow, NewRow);
            // Call legacy callback for backward compatibility
            PRAGMA_DISABLE_DEPRECATION_WARNINGS
            ITurboTwinListener::Execute_OnModelUpdatedLegacy(Target, OldRow, NewRow);
            PRAGMA_ENABLE_DEPRECATION_WARNINGS
            UE_LOG(LogTemp, Verbose, TEXT("Dispatched OnModelUpdated to: %s"), *Target->GetName());
        }
    }
}

void USTDBModelEventHandler::HandleDtdlInterfaceDelete(const FTTcEventContext& Context, const FTTcDtdlInterfaceType& DeletedRow)
{
    // Initial Logging
    UE_LOG(LogTemp, Warning, TEXT("Dispatching DtdlInterface Delete for Interface %s"), *DeletedRow.Dtmi);

    // Broadcast native delegate for Slate widgets
    if (OwnerManager)
    {
        OwnerManager->OnModelDeletedNative.Broadcast(DeletedRow);
        OwnerManager->OnModelDeleted.Broadcast(DeletedRow);
    }

    if (!OwnerManager)
    {
        return;
    }

    // Use unified listener registry - O(1) lookup for all listener types
    TArray<UObject*> Targets = OwnerManager->GetModelUpdateListeners(DeletedRow.Dtmi);

    // Also check legacy RegisteredWidgets for backward compatibility
    for (UWidget* Widget : OwnerManager->RegisteredWidgets)
    {
        if (Widget && Widget->GetClass()->ImplementsInterface(UTurboTwinListener::StaticClass()))
        {
            Targets.AddUnique(Widget);
        }
    }

    // Dispatch to all listeners
    for (UObject* Target : Targets)
    {
        if (!Target || !IsValid(Target))
        {
            continue;
        }

        if (Target->GetClass()->ImplementsInterface(UTurboTwinListener::StaticClass()))
        {
            // Call new callback with Dtmi parameter
            ITurboTwinListener::Execute_OnModelDeleted(Target, DeletedRow.Dtmi, DeletedRow);
            // Call legacy callback for backward compatibility
            PRAGMA_DISABLE_DEPRECATION_WARNINGS
            ITurboTwinListener::Execute_OnModelDeletedLegacy(Target, DeletedRow);
            PRAGMA_ENABLE_DEPRECATION_WARNINGS
            UE_LOG(LogTemp, Verbose, TEXT("Dispatched OnModelDeleted to: %s"), *Target->GetName());
        }
    }
}