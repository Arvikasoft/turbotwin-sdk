// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "ModuleBindings/TTcSpacetimeDBClient.g.h"

#include "ModuleBindings/Types/TTcTwinPropertyType.g.h"
//#include "ModuleBindings/Types/TTcTwinTelemetryType.g.h"
#include "ModuleBindings/Types/TTcTwinRelationshipInstanceType.g.h"
#include "ModuleBindings/Types/TTcTurboTwinMetadataType.g.h"
#include "ModuleBindings/Types/TTcTwinPositionType.g.h"
#include "ModuleBindings/Types/TTcDigitalTwinType.g.h"
#include "ModuleBindings/Types/TTcTwinAssetBindingType.g.h"
#include "ModuleBindings/Types/TTcModelAssetBindingType.g.h"

#include "ModuleBindings/Tables/TTcDtdlPropertyTable.g.h"
#include "STDBCoreTwinEventHandler.generated.h"

class USTDBSubscriptionManager;

UCLASS()
class STDBINTEGRATION_API USTDBCoreTwinEventHandler : public UObject
{
    GENERATED_BODY()
public:
    void Initialize(USTDBSubscriptionManager* InOwnerManager);

    // --- Handlers for Core Twin Tables ---
    UFUNCTION() 
    void HandleDigitalTwinInsert(const FTTcEventContext& Context, const FTTcDigitalTwinType& NewRow);

    UFUNCTION() 
    void HandleDigitalTwinUpdate(const FTTcEventContext& Context, const FTTcDigitalTwinType& OldRow, const FTTcDigitalTwinType& NewRow);

    UFUNCTION() 
    void HandleDigitalTwinDelete(const FTTcEventContext& Context, const FTTcDigitalTwinType& DeletedRow);

    // TwinProperty
    UFUNCTION() 
    void HandleTwinPropertyInsert(const FTTcEventContext& Context, const FTTcTwinPropertyType& NewRow);

    UFUNCTION() 
    void HandleTwinPropertyUpdate(const FTTcEventContext& Context, const FTTcTwinPropertyType& OldRow, const FTTcTwinPropertyType& NewRow);

    UFUNCTION() 
    void HandleTwinPropertyDelete(const FTTcEventContext& Context, const FTTcTwinPropertyType& DeletedRow);

    // TwinTelemetry (Insert only)
    //UFUNCTION() 
    //void HandleTwinTelemetryInsert(const FTTcEventContext& Context, const FTTcTwinTelemetryType& NewRow);

    // TwinRelationshipInstance
    UFUNCTION() 
    void HandleTwinRelationshipInstanceInsert(const FTTcEventContext& Context, const FTTcTwinRelationshipInstanceType& NewRow);

    UFUNCTION() 
    void HandleTwinRelationshipInstanceUpdate(const FTTcEventContext& Context, const FTTcTwinRelationshipInstanceType& OldRow, const FTTcTwinRelationshipInstanceType& NewRow);

    UFUNCTION() 
    void HandleTwinRelationshipInstanceDelete(const FTTcEventContext& Context, const FTTcTwinRelationshipInstanceType& DeletedRow);

    // TurboTwinMetadata
    UFUNCTION() 
    void HandleTurboTwinMetadataInsert(const FTTcEventContext& Context, const FTTcTurboTwinMetadataType& NewRow);

    UFUNCTION() 
    void HandleTurboTwinMetadataUpdate(const FTTcEventContext& Context, const FTTcTurboTwinMetadataType& OldRow, const FTTcTurboTwinMetadataType& NewRow);

    UFUNCTION()
    void HandleTurboTwinMetadataDelete(const FTTcEventContext& Context, const FTTcTurboTwinMetadataType& DeletedRow);

    // TwinPosition — the authoritative pose table. turbotwin_metadata still
    // carries location_mode / stream_name, but its geo_location_* and
    // orientation_* columns are unwritten, so a pose edit shows up HERE and
    // nowhere else. Both handlers re-dispatch the twin's metadata row as an
    // OnMetadataUpdated so every existing listener (ATwinActor's transform update, the
    // deferred geo-referencing in UTurboTwinSubsystem, Blueprint listeners)
    // keeps working unchanged — listeners re-read the pose from the cache.
    UFUNCTION()
    void HandleTwinPositionInsert(const FTTcEventContext& Context, const FTTcTwinPositionType& NewRow);

    UFUNCTION()
    void HandleTwinPositionUpdate(const FTTcEventContext& Context, const FTTcTwinPositionType& OldRow, const FTTcTwinPositionType& NewRow);

    // TwinAssetBinding / ModelAssetBinding — the webclient's "Visual Asset"
    // picker writes these. All six forward to the owning manager's
    // OnTwinAssetBindingChangedNative / OnModelAssetBindingChangedNative so
    // spawned twins can swap their visual without an app restart; the row
    // contents don't matter, only which twin (or model) is affected.
    UFUNCTION()
    void HandleTwinAssetBindingInsert(const FTTcEventContext& Context, const FTTcTwinAssetBindingType& NewRow);

    UFUNCTION()
    void HandleTwinAssetBindingUpdate(const FTTcEventContext& Context, const FTTcTwinAssetBindingType& OldRow, const FTTcTwinAssetBindingType& NewRow);

    UFUNCTION()
    void HandleTwinAssetBindingDelete(const FTTcEventContext& Context, const FTTcTwinAssetBindingType& DeletedRow);

    UFUNCTION()
    void HandleModelAssetBindingInsert(const FTTcEventContext& Context, const FTTcModelAssetBindingType& NewRow);

    UFUNCTION()
    void HandleModelAssetBindingUpdate(const FTTcEventContext& Context, const FTTcModelAssetBindingType& OldRow, const FTTcModelAssetBindingType& NewRow);

    UFUNCTION()
    void HandleModelAssetBindingDelete(const FTTcEventContext& Context, const FTTcModelAssetBindingType& DeletedRow);

private:

    /** Shared body of the two TwinPosition handlers: re-dispatch the twin's
     *  metadata row as an update so pose listeners re-read the cache. */
    void DispatchPoseChangeAsMetadataUpdate(const FTTcEventContext& Context, const FString& TwinId);

    UPROPERTY()
    TObjectPtr<USTDBSubscriptionManager> OwnerManager;
    // Add dispatch helpers if needed
};