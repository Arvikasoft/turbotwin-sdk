// Copyright 2026 Arvikasoft.
// Converted from: /TurboTwin/Blueprints/System/BP_WorkspaceDragDrop

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/DragDropOperation.h"
#include "ModuleBindings/Tables/TTcDtdlInterfaceTable.g.h"
#include "WorkspaceDragDrop.generated.h"

/** Delegate for when mouse button is released during drag operation */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnMouseButtonReleased, const FTTcDtdlInterfaceType&, STDBModelData);

/**
 * Drag drop operation for workspace model items
 * Converted from: /TurboTwin/Blueprints/System/BP_WorkspaceDragDrop
 */
UCLASS(BlueprintType, Blueprintable)
class TURBOTWIN_API UWorkspaceDragDrop : public UDragDropOperation
{
	GENERATED_BODY()

public:
	/** Called when mouse button is released (drag cancelled) */
	UPROPERTY(BlueprintAssignable, Category = "Workspace")
	FOnMouseButtonReleased OnMouseButtonReleased;

	/** The Spacetime model data being dragged */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Workspace")
	FTTcDtdlInterfaceType STDBModel;

protected:
	//~ Begin UDragDropOperation Interface
	virtual void DragCancelled_Implementation(const FPointerEvent& PointerEvent) override;
	//~ End UDragDropOperation Interface
};
