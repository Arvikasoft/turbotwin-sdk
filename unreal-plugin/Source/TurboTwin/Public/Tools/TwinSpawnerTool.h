// Copyright 2026 Arvikasoft.
// Converted from: /TurboTwin/Blueprints/System/ST_TwinSpawner

#pragma once

#include "CoreMinimal.h"
#include "BaseTools/ScriptableModularBehaviorTool.h"
#include "InputState.h"
#include "ModuleBindings/TTcSpacetimeDBClient.g.h"
#include "ModuleBindings/Types/TTcTwinGraphDataType.g.h"
#include "TwinSpawnerTool.generated.h"

class ATTwinActor;
class UEditTwinCoreProgrammaticWidget;
class UFileTreeBaseWidget;
class UWorkspaceItemWidget;
class UTransformProxy;
class UCombinedTransformGizmo;

// Delegate for twin saved event
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnTwinSavedDelegate, const FString&, TwinId);

// Delegate for back button clicked
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnTwinCreationDialogBackClickedDelegate);

/**
 * Tool for spawning twins at a location via hover/click interaction.
 *
 * Usage:
 * 1. Tool activates when user drags a model from the model list
 * 2. Hover shows preview of twin placement location
 * 3. Click to spawn twin at that location
 * 4. Shows EditTwinCoreProgrammaticWidget for configuring the new twin
 *
 * Converted from: /TurboTwin/Blueprints/System/ST_TwinSpawner
 */
UCLASS()
class TURBOTWIN_API UTwinSpawnerTool : public UScriptableModularBehaviorTool
{
	GENERATED_BODY()

public:
	virtual void Setup() override;
	virtual void Shutdown(EToolShutdownType ShutdownType) override;

	/**
	 * Disconnects ToolDrawableGeometry on destroy in case Shutdown() was never
	 * called (Live Coding hot-reload GCs old instances without shutting them down).
	 */
	virtual void BeginDestroy() override;

	// ============================================
	// Delegates (from JSON delegates section)
	// ============================================

	/** Called when twin is saved */
	UPROPERTY(BlueprintAssignable, Category = "TwinSpawner|Events")
	FOnTwinSavedDelegate OnTwinSaved;

	/** Called when back button is clicked in twin creation dialog */
	UPROPERTY(BlueprintAssignable, Category = "TwinSpawner|Events")
	FOnTwinCreationDialogBackClickedDelegate OnTwinCreationDialogBackClicked;

	// ============================================
	// Variables (from JSON variables section)
	// ============================================

	/** Reference to the spawned twin actor */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TwinSpawner")
	TObjectPtr<ATTwinActor> TwinActorRef;

	/** Reference to the edit widget for the spawned twin */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TwinSpawner")
	TObjectPtr<UEditTwinCoreProgrammaticWidget> EditWidgetRef;

	/** The current input ray for hover tracking */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TwinSpawner")
	FInputDeviceRay InputRay;

	/** The model data for the twin to spawn */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TwinSpawner")
	FTTcDtdlInterfaceType ModelData;

	/** The location where the twin will be dropped */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TwinSpawner")
	FVector DropLocation = FVector::ZeroVector;

	// ============================================
	// Functions (from JSON functions section)
	// ============================================

	/**
	 * Initialize the tool with model data and spawn the twin immediately.
	 * Used when creating a new twin via the plus button (not drag-drop).
	 * @param InModelData The model data for the twin to spawn
	 */
	UFUNCTION(BlueprintCallable, Category = "TwinSpawner")
	void InitializeAndSpawn(const FTTcDtdlInterfaceType& InModelData);

	/**
	 * Updates the hover position during drag.
	 * @param HoverPos The current hover position ray
	 * @param Modifiers Current modifier key states
	 * @return True if hover update was successful
	 */
	UFUNCTION(BlueprintCallable, Category = "TwinSpawner")
	bool UpdateHover(FInputDeviceRay HoverPos, FScriptableToolModifierStates Modifiers);

	/**
	 * Tests if hover sequence should begin at the given position.
	 * @param HoverPos The current position ray
	 * @param Modifiers Current modifier key states
	 * @return InputRayHit indicating if hover should begin
	 */
	UFUNCTION(BlueprintCallable, Category = "TwinSpawner")
	FInputRayHit BeginHoverSeqHitTest(FInputDeviceRay HoverPos, FScriptableToolModifierStates Modifiers);

private:
	// ============================================
	// Hover Behavior Callbacks
	// ============================================

	/** Called when single click occurs to place the twin */
	UFUNCTION()
	void HandleSingleClick(FInputDeviceRay ClickPos, FScriptableToolModifierStates Modifiers, EScriptableToolMouseButton MouseButton);

	/** Hit test for single click behavior */
	UFUNCTION()
	FInputRayHit TestSingleClickHit(FInputDeviceRay ClickPos, EScriptableToolMouseButton MouseButton);

	/** Called when hover ends */
	UFUNCTION()
	void HandleEndHover();

	/**
	 * Checks if hover capture should be allowed based on modifier state.
	 * Returns true if right mouse button is pressed.
	 */
	UFUNCTION()
	bool HoverCaptureCheck(const FInputDeviceState& InputDeviceState);

	// ============================================
	// FileTree Drag Cancelled Handler
	// ============================================

	/** Called when a FileTreeBaseWidget's WorkspaceItemDragCancelled event fires */
	UFUNCTION()
	void HandleFileTreeDragCancelled(UWorkspaceItemWidget* WidgetRef, const FTTcDtdlInterfaceType& STDBModelData);

	// ============================================
	// Spacetime Callbacks
	// ============================================

	/** Callback when twin is created in Spacetime (OnAddTwinCompleted) */
	UFUNCTION()
	void HandleOnAddTwinCompleted(const FTTcReducerEventContext& Context, const FTTcTwinGraphDataType& TwinData);

	// ============================================
	// Edit Widget Event Handlers
	// ============================================

	/** Called when close button is clicked in edit widget */
	UFUNCTION()
	void HandleEditWidgetCloseClicked();

	/** Called when save button is clicked in edit widget */
	UFUNCTION()
	void HandleEditWidgetSaveClicked();

	/** Called when save twin operation completes */
	UFUNCTION()
	void HandleTwinSaveCompleted();

	// ============================================
	// Helper Methods
	// ============================================

	/** Performs raycast to find drop location */
	bool PerformDropLocationRaycast(const FRay& WorldRay, FVector& OutLocation);

	/** Spawns the twin actor at the drop location and shows edit widget */
	void SpawnTwinAtLocation();

	/** Creates and shows the edit widget for the newly spawned twin */
	void ShowEditWidget();

	/** Calls Spacetime to create the twin in the database */
	void CreateTwinInSTDB();

	/** Gets the effective connection name for Spacetime */
	FString GetEffectiveConnectionName() const;

	// ============================================
	// Gizmo Transform Callbacks
	// ============================================

	/** Called when gizmo transform changes - updates the actor position */
	void OnGizmoTransformChanged(UTransformProxy* Proxy, FTransform NewTransform);

	// ============================================
	// State
	// ============================================

	/** Reference to the core connection for callback management */
	UPROPERTY()
	TObjectPtr<UTTcDbConnection> CoreConnectionRef;

	/** The generated TwinId for the new twin */
	FString NewTwinId;

	/** Array of FileTreeBaseWidget instances we've bound to for cleanup */
	UPROPERTY()
	TArray<TObjectPtr<UFileTreeBaseWidget>> BoundFileTreeWidgets;

	/** Transform proxy for connecting gizmo to actor */
	UPROPERTY()
	TObjectPtr<UTransformProxy> TransformProxy;

	/** The transform gizmo for positioning the spawned twin */
	UPROPERTY()
	TObjectPtr<UCombinedTransformGizmo> TransformGizmo;
};
