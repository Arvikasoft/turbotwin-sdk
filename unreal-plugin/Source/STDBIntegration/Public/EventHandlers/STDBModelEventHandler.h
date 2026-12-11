// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "UObject/NoExportTypes.h"
#include "ModuleBindings/Types/TTcDtdlInterfaceType.g.h"
#include "ModuleBindings/Tables/TTcDtdlInterfaceTable.g.h"
#include "STDBModelEventHandler.generated.h"

class USTDBSubscriptionManager;

UCLASS()
class STDBINTEGRATION_API USTDBModelEventHandler : public UObject
{
	GENERATED_BODY()

public:
	void Initialize(USTDBSubscriptionManager* InOwnerManager);

    /**
     * Handles the 'OnInsert' delegate for the DtdlInterface table.
     * Dispatches the ITurboTwinListener::OnModelAdded interface call to all registered widgets.
     */
    UFUNCTION()
    void HandleDtdlInterfaceInsert(const FTTcEventContext& Context, const FTTcDtdlInterfaceType& NewRow);

    /**
     * Handles the 'OnUpdate' delegate for the DtdlInterface table.
     * Dispatches the ITurboTwinListener::OnModelUpdated interface call to all registered widgets.
     */
    UFUNCTION()
    void HandleDtdlInterfaceUpdate(const FTTcEventContext& Context, const FTTcDtdlInterfaceType& OldRow, const FTTcDtdlInterfaceType& NewRow);

    /**
     * Handles the 'OnDelete' delegate for the DtdlInterface table.
     * Dispatches the ITurboTwinListener::OnModelDeleted interface call to all registered widgets.
     */
    UFUNCTION()
    void HandleDtdlInterfaceDelete(const FTTcEventContext& Context, const FTTcDtdlInterfaceType& DeletedRow);

private:
	UPROPERTY()
	TObjectPtr<USTDBSubscriptionManager> OwnerManager;

};
