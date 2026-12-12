// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "InteractiveToolChange.h"
#include "Tools/TwinSelectionToolBase.h"
#include "ModuleBindings/TTcSpacetimeDBClient.g.h"
#include "TwinInteractionTool.generated.h"


class UTransformProxy;
class UCombinedTransformGizmo;
class UEditTwinWidget;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLocationChanged, FVector, Location);

/**
 * @brief Twin interaction tool with gizmo transform, terrain snapping, and editor selection sync.
 *
 * Extends UTwinSelectionToolBase with:
 * - Transform gizmo (translate axes/planes)
 * - Alt-key terrain snapping
 * - Right-click handling (delegates to HandleIconRightClicked BlueprintNativeEvent)
 * - Editor selection sync for Outliner visibility
 * - Spacetime location update callbacks
 */
UCLASS()
class TURBOTWIN_API UTwinInteractionTool : public UTwinSelectionToolBase
{
	GENERATED_BODY()

public:
	virtual void Setup() override;
	virtual void Shutdown(EToolShutdownType ShutdownType) override;
	virtual void OnTick(float DeltaTime) override;

	void OnTransformBegin(UTransformProxy* Proxy);
	void OnTransformEnd(UTransformProxy* Proxy);
	void OnTransformChanged(UTransformProxy* Proxy, FTransform NewTransform);

	void OnTransformUndoRedo(UTransformProxy* Proxy, FTransform NewTransform);

	// Spacetime database update callback
	UFUNCTION()
	void OnDatabaseTwinLocationUpdated(const FTTcReducerEventContext& Context,
		const FString& TwinId,
		double Latitude,
		double Longitude,
		double Elevation
	);

	// Snapping mode key input callbacks
	UFUNCTION()
	void OnAltKeyPressed(FKey Key, FScriptableToolModifierStates Modifiers);

	UFUNCTION(BlueprintCallable, Category = "TwinInteractionTool")
	void OnForceEndCapture();

	void UpdateGizmoForSnappingMode();

	virtual void TwinIconClicked(AActor* TwinActorRef, bool bSelected) override;

	UPROPERTY(BlueprintAssignable, Category = "TwinInteractionTool")
	FOnLocationChanged OnLocationChanged;

	/** Handle right-click on twin actor - shows context menu. Can be overridden in Blueprint. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, meta = (DisplayName = "Handle Twin Icon Right Clicked"), Category = "TwinInteractionTool")
	void HandleIconRightClicked(AActor* TwinActorRef);

protected:
	// ----- UTwinSelectionToolBase Overrides -----

	virtual bool SupportsMultiSelect() const override { return true; }
	virtual void OnTwinRightClicked(AActor* TwinActor) override;
	virtual AActor* PerformTwinRaycast(const FRay& WorldRay, FHitResult& OutHitResult) override;

	// ----- Gizmo State -----

	/** Gizmo drawn on the current selection; it moves TransformProxy. */
	UPROPERTY()
	UCombinedTransformGizmo* TransformGizmo;

	/** Passes the gizmo's transform on to every selected twin. */
	UPROPERTY()
	UTransformProxy* TransformProxy;

	/** Binding to the subsystem's selection-changed event; removed in Shutdown. */
	FDelegateHandle SelectionChangedEventHandle;

	void UpdateGizmoTargets(const TArray<AActor*>& Selection);

private:
	// Sync twin selection to editor selection (for Outliner visibility) without showing default widget
	void SyncTwinSelectionToEditorSelection(const TArray<AActor*>& SelectedTwins);

	bool bIsTransforming = false;

	// Terrain snapping mode
	bool bTerrainSnappingEnabled = false;

	// Core connection the Spacetime location update delegate is bound on (rebound when the connection is replaced)
	TWeakObjectPtr<UTTcDbConnection> LocationUpdateBoundConnection;
};
