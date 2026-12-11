// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "UObject/NoExportTypes.h"
#include "ModuleBindings/Types/TTcDtdlInterfaceType.g.h"
#include "TwinCreationHandler.generated.h"

class ATwinActor;
class UEditTwinWidget;

/**
 * Handles temporary twin creation when models are dragged and dropped on the viewport.
 *
 * Workflow:
 * 1. User drags a model from the model list and drops it on the 3D viewport
 * 2. A temporary TwinActor is spawned at the drop location (not saved to database)
 * 3. The EditTwinWidget opens for the user to configure the twin
 * 4. User clicks Save to upload to database, or Cancel to delete the temp twin
 */
UCLASS(BlueprintType)
class TURBOTWIN_API UTwinCreationHandler : public UObject
{
	GENERATED_BODY()

public:
	/**
	 * Handle a model drop on the viewport - creates a temporary twin and opens the editor.
	 *
	 * @param WorldContext The world context object
	 * @param ConnectionName The database connection name
	 * @param ModelData The model data from the drag operation
	 * @param WorldLocation The world position where the drop occurred
	 * @return The spawned temporary TwinActor, or nullptr if failed
	 */
	UFUNCTION(BlueprintCallable, Category = "TwinCreation")
	static ATwinActor* HandleModelDropOnViewport(
		UObject* WorldContext,
		const FString& ConnectionName,
		const FTTcDtdlInterfaceType& ModelData,
		const FVector& WorldLocation);

	/**
	 * Check if the current cursor position is over the 3D viewport.
	 *
	 * @return True if cursor is over a viewport
	 */
	UFUNCTION(BlueprintCallable, Category = "TwinCreation")
	static bool IsCursorOverViewport();

	/**
	 * Get the world location under the current cursor position via line trace.
	 *
	 * @param WorldContext The world context object
	 * @param OutLocation The resulting world location
	 * @param OutNormal The surface normal at the hit location
	 * @return True if a valid location was found
	 */
	UFUNCTION(BlueprintCallable, Category = "TwinCreation")
	static bool GetWorldLocationUnderCursor(UObject* WorldContext, FVector& OutLocation, FVector& OutNormal);

	/**
	 * Handle a drop from a Slate FModelDragDropOp.
	 * This is called from Slate-level drop handling when a drag operation ends.
	 *
	 * @param WorldContext The world context object
	 * @return True if the drop was handled successfully
	 */
	UFUNCTION(BlueprintCallable, Category = "TwinCreation")
	static bool HandleSlateDragDrop(UObject* WorldContext);
};
