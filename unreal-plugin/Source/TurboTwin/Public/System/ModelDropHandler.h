// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "ModuleBindings/Types/TTcDtdlInterfaceType.g.h"
#include "ModelDropHandler.generated.h"

class ATwinActor;

/**
 * Game Instance Subsystem that handles model drag-drop operations to the viewport.
 *
 * This subsystem automatically subscribes to FModelDragDropOp::OnDragDropEnded()
 * and creates temporary twins when models are dropped on the 3D viewport.
 *
 * Workflow:
 * 1. User drags a model item from SWorkspaceItemWidget
 * 2. FModelDragDropOp is created with the model data
 * 3. When the user releases the mouse, OnDrop fires OnDragDropEnded delegate
 * 4. This subsystem receives the event and:
 *    - Checks if the cursor is over the 3D viewport
 *    - Line traces to get the world position
 *    - Creates a temporary TwinActor at that location
 *    - Refocuses the camera to the new twin location
 *    - Opens the EditTwinWidget for configuration
 */
UCLASS()
class TURBOTWIN_API UModelDropHandler : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	//~ Begin USubsystem Interface
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	//~ End USubsystem Interface

	/** Delegate fired when a temporary twin is created from a drop */
	DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnTemporaryTwinCreated, ATwinActor*, TempTwin);

	/** Event fired when a temporary twin is created */
	UPROPERTY(BlueprintAssignable, Category = "ModelDropHandler")
	FOnTemporaryTwinCreated OnTemporaryTwinCreated;

	/**
	 * Whether to automatically focus the camera on newly created twins.
	 * Default: false (twins spawn in front of camera, no need to refocus)
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ModelDropHandler")
	bool bAutoFocusCamera = false;

	/**
	 * Whether to automatically open the edit widget for newly created twins.
	 * Default: true
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ModelDropHandler")
	bool bAutoOpenEditWidget = true;

	/**
	 * Distance offset from the twin when focusing camera.
	 * Default: 500 units
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ModelDropHandler")
	float CameraFocusDistance = 500.0f;

	/**
	 * Manually focus the camera on a specific location.
	 * @param TargetLocation The location to focus on
	 * @param Distance Distance from the target
	 */
	UFUNCTION(BlueprintCallable, Category = "ModelDropHandler")
	void FocusCameraOnLocation(const FVector& TargetLocation, float Distance = 500.0f);

	/**
	 * Open the new twin dialog of the Twins panel for a temporary twin actor.
	 * @param TwinActor The temporary twin actor (adopted by the dialog: cancel destroys it)
	 * @param ModelDtmi The model DTMI for the new twin
	 */
	UFUNCTION(BlueprintCallable, Category = "ModelDropHandler")
	void OpenEditWidgetForTwin(ATwinActor* TwinActor, const FString& ModelDtmi);

private:
	/** Handle the drag-drop end event */
	void HandleDragDropEnded(const FTTcDtdlInterfaceType& ModelData, const FString& ConnectionName, const FString& Dtmi);

	/** Delegate handle for cleanup */
	FDelegateHandle DragDropEndedHandle;
};
