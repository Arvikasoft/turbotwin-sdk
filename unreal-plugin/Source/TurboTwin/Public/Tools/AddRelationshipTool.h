// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "BaseTools/ScriptableModularBehaviorTool.h"
#include "Tools/TwinInteractionInterface.h"
#include "ModuleBindings/TTcSpacetimeDBClient.g.h"
#include "AddRelationshipTool.generated.h"

class ATwinActor;
class ATTwinActor;

/**
 * Tool for creating relationships between twin actors via click-based selection.
 *
 * Usage:
 * 1. User right-clicks source twin → selects relationship type from context menu
 * 2. Tool activates with source already set; invalid targets are greyed out
 * 3. User clicks a valid target twin icon to create the relationship
 * 4. Right-click cancels the tool
 */
UCLASS()
class TURBOTWIN_API UAddRelationshipTool : public UScriptableModularBehaviorTool, public ITwinInteractionInterface
{
	GENERATED_BODY()

public:
	virtual void Setup() override;
	virtual void Shutdown(EToolShutdownType ShutdownType) override;

	/** Disconnects ToolDrawableGeometry on destroy so Live Coding GC won't ensure. */
	virtual void BeginDestroy() override;

	// ITwinInteractionInterface
	virtual void TwinIconClicked(AActor* TwinActorRef, bool bSelected) override;
	virtual void TwinIconRightClicked(AActor* TwinActorRef) override;

	// ============================================
	// Properties
	// ============================================

	/** Whether add relationship mode is currently active */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AddRelationship")
	bool bAddRelationshipModeActive = true;

	/** The source twin actor (set before tool starts) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AddRelationship")
	TObjectPtr<ATTwinActor> DragStartActor;

	/** The selected relationship type name (set from context menu sub-menu) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AddRelationship")
	FString SelectedRelationshipName;

	/** The target DTMI constraint for the selected relationship (empty = no filtering) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AddRelationship")
	FString SelectedTargetDtmi;

	/** Apply target filtering based on SelectedTargetDtmi. Call after setting DragStartActor and relationship info. */
	void ApplyTargetFilteringForSource();

	/** Check if a cluster grid item should be shown as disabled (used by cluster manager). */
	bool ShouldDisableClusterItem(ATwinActor* TwinActor) const;

private:
	// ============================================
	// Spacetime Callbacks
	// ============================================

	/** Callback when AddRelationship reducer completes */
	UFUNCTION()
	void OnAddRelationshipCallback(
		const FTTcReducerEventContext& Context,
		const FString& SourceTwinId,
		const FString& TargetTwinId,
		const FString& RelationshipName,
		const TArray<FTTcRelationshipPropertyValueDataType>& Properties
	);

	// ============================================
	// Mesh Click Input Behavior
	// ============================================

	/** Hit test for single click behavior — returns hit if a TwinActor mesh was clicked */
	UFUNCTION()
	FInputRayHit TestSingleClickHit(FInputDeviceRay ClickPos, EScriptableToolMouseButton MouseButton);

	/** Called when a single click is confirmed on a TwinActor mesh */
	UFUNCTION()
	void OnSingleClick(FInputDeviceRay ClickPos, FScriptableToolModifierStates Modifiers, EScriptableToolMouseButton MouseButton);

	/** Modifier check for click behavior — always returns true to capture twin mesh clicks */
	UFUNCTION()
	bool CheckModifiers(const FInputDeviceState& InputDeviceState);

	/** Raycast against the world to find a TwinActor mesh under the cursor */
	AActor* PerformTwinRaycast(const FRay& WorldRay, FHitResult& OutHitResult);

	// ============================================
	// Helper Methods
	// ============================================

	/** Creates the relationship between source and target twins */
	void CreateRelationship(const FString& SourceId, const FString& TargetId, const FString& RelationshipName);

	// ============================================
	// Target Filtering
	// ============================================

	/** Check if a twin actor is a valid target for the selected relationship */
	bool IsTwinValidTarget(const ATwinActor* TwinActor) const;

	/** Apply visual filtering: grey out icons of non-matching twins */
	void ApplyTargetFiltering();

	/** Restore all twin visuals to normal */
	void RestoreAllTwinVisuals();

	/** Set or clear the disabled visual on a twin (greys out the icon widget) */
	void SetTwinDisabledVisual(ATwinActor* TwinActor, bool bDisabled);

	/** Get the world location of a twin's icon (ActorUI component position) */
	FVector GetIconWorldLocation(const ATwinActor* TwinActor) const;

	/** Cached connection for delegate cleanup in Shutdown */
	UPROPERTY()
	TObjectPtr<UTTcDbConnection> CachedConnection;

	/** Actors that were visually disabled for filtering */
	UPROPERTY()
	TArray<TObjectPtr<ATwinActor>> DisabledActors;

	/** Whether target filtering is currently active */
	bool bTargetFilteringActive = false;

	/** Whether we're waiting for the Spacetime AddRelationship callback */
	bool bWaitingForCallback = false;

	/** Cached target twin actor — callback only receives string IDs, not the actor pointer */
	UPROPERTY()
	TWeakObjectPtr<ATTwinActor> PendingTargetActor;
};
