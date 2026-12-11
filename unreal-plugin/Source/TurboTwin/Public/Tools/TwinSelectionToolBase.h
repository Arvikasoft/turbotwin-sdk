// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "TwinInteractionInterface.h"
#include "BaseTools/ScriptableModularBehaviorTool.h"
#include "TwinSelectionToolBase.generated.h"

class ATwinActor;
class UTurboTwinToolsFrameworkSubsystem;

/**
 * @brief Base class for twin selection tools.
 *
 * Provides common selection logic: raycast, left-click selection, double-click / F key
 * camera focus, Esc key clear, and multiplayer selection sync. Subclasses override virtual hooks
 * (OnTwinSelected, OnTwinDeselected, OnTwinRightClicked) for project-specific behavior.
 */
UCLASS(Abstract)
class TURBOTWIN_API UTwinSelectionToolBase : public UScriptableModularBehaviorTool, public ITwinInteractionInterface
{
	GENERATED_BODY()

public:
	virtual void Setup() override;
	virtual void Shutdown(EToolShutdownType ShutdownType) override;
	virtual void OnTick(float DeltaTime) override;

	/**
	 * Live Coding's hot-reload destroys old class instances via GC, bypassing
	 * Shutdown(). UPreviewGeometry::~UPreviewGeometry ensures ParentActor is null,
	 * so we must Disconnect() the inherited ToolDrawableGeometry ourselves.
	 */
	virtual void BeginDestroy() override;

	// ----- ITwinInteractionInterface -----

	virtual void TwinIconClicked(AActor* TwinActorRef, bool bSelected) override;
	virtual void TwinIconRightClicked(AActor* TwinActorRef) override;
	virtual void TwinPickedById(const FString& TwinId) override;

	/** Select a twin actor via the ToolsFramework subsystem, triggering OnTwinSelected. */
	void SelectTwinActor(AActor* TwinActor);

	/** Clear the current selection THROUGH the tool: fires OnTwinDeselected /
	 *  OnTwinDeselectedById for the host project (e.g. to close an info panel)
	 *  before clearing the subsystem's selection + outline. This is the ESC-key
	 *  clear flow, exposed so command dispatch can deselect the same way a user
	 *  does. Calling ToolsFramework's ClearSelection() directly only clears the
	 *  outline and leaves project UI stuck open. */
	void ClearTwinSelection();

protected:

	// ----- Virtual Hooks (override in subclasses) -----

	/** Called after a twin actor is selected. Override for project-specific UI. */
	virtual void OnTwinSelected(AActor* TwinActor);

	/** Called after a twin actor is deselected. Override for cleanup. */
	virtual void OnTwinDeselected(AActor* TwinActor);

	/** Called on right-click on a twin actor. Override for context menus. */
	virtual void OnTwinRightClicked(AActor* TwinActor);

	/** A twin with NO actor was picked by id (twins without a location are never
	 *  spawned). The actor selection is already cleared. Override to show its data. */
	virtual void OnTwinSelectedById(const FString& TwinId) {}

	/** The actor-less pick ended (Esc, close, or another twin picked). */
	virtual void OnTwinDeselectedById(const FString& TwinId) {}

	/** Ends the actor-less pick, if any, firing OnTwinDeselectedById. */
	void ClearPickedTwinId();

	/** The actor-less twin currently picked, empty when none. */
	FString PickedTwinIdWithoutActor;

	/** Whether this tool supports shift+click multi-select. Default: false. */
	virtual bool SupportsMultiSelect() const { return false; }

	// ----- Shared Methods -----

	/** Perform a raycast and return the hit actor (or nullptr). Override to add ignored actors. */
	virtual AActor* PerformTwinRaycast(const FRay& WorldRay, FHitResult& OutHitResult);

	/**
	 * Focus the camera on Actors: editor viewport in the editor world; in game/PIE the same
	 * ATurboTwinCameraController::FlyToTwin the info panel's Focus button uses (frames the
	 * twin's loaded geometry; a consumer's controller override applies). With several actors
	 * the last one (most recently selected) is flown to. No-op while user navigation is
	 * locked. Shared by the F key, a double-click on a twin mesh, and a double-click on a
	 * twin marker icon (parity with the Bevy viewer).
	 */
	void FocusOnActors(const TArray<AActor*>& Actors);

	// ----- State -----

	bool bAddToSelectionEnabled = false;
	bool bToggleSelectionEnabled = false;

	/** Flag to defer selection clearing to avoid array modification during iteration. */
	bool bPendingClearSelection = false;

	/** Delegate handle for MP selection sync on OnSelectionModified. */
	FDelegateHandle MpSelectionSyncHandle;

private:

	// ----- Click Behavior Callbacks -----

	UFUNCTION()
	FInputRayHit TestSingleClickHit(FInputDeviceRay ClickPos, EScriptableToolMouseButton MouseButton);

	UFUNCTION()
	void OnSingleClick(FInputDeviceRay ClickPos, FScriptableToolModifierStates Modifiers, EScriptableToolMouseButton MouseButton);

	UFUNCTION()
	bool CheckModifiers(const FInputDeviceState& InputDeviceState);

	// ----- Double-Click Behavior Callbacks (fly-to on twin mesh) -----

	UFUNCTION()
	FInputRayHit TestDoubleClickHit(FInputDeviceRay ClickPos, EScriptableToolMouseButton MouseButton);

	UFUNCTION()
	void OnDoubleClick(FInputDeviceRay ClickPos, FScriptableToolModifierStates Modifiers, EScriptableToolMouseButton MouseButton);

	UFUNCTION()
	bool CheckDoubleClickModifiers(const FInputDeviceState& InputDeviceState);

	// ----- Right-Click Behavior Callbacks (context menu on twin mesh) -----

	UFUNCTION()
	FInputRayHit TestRightClickHit(FInputDeviceRay ClickPos, EScriptableToolMouseButton MouseButton);

	/** Opens the context menu (OnTwinRightClicked), unless the press was a camera drag (RightPressTravel). */
	UFUNCTION()
	void OnRightClick(FInputDeviceRay ClickPos, FScriptableToolModifierStates Modifiers, EScriptableToolMouseButton MouseButton);

	/** Captures a right press only over a twin mesh. The capture does not stop the camera turning:
	 *  AToolsFrameworkPlayerController leaves the right button to the camera. */
	UFUNCTION()
	bool CheckRightClickModifiers(const FInputDeviceState& InputDeviceState);

	/** Adds up RightPressTravel from the PlayerController's input (OnTick). Game and PIE only: the
	 *  editor's tool mode has no PlayerController, so there every right press counts as a click. */
	void TrackRightPressTravel();

	/** How far the mouse moved (raw mouse counts, about pixels) during the current right press.
	 *  While the camera turns, the cursor is hidden and stays at the press point, so the release
	 *  still hits the twin it was pressed on (inside a building: always). Only this travel tells a
	 *  click from a camera drag. */
	float RightPressTravel = 0.0f;

	/** Icon widgets are UMG buttons with no double-click event, so TwinIconClicked detects
	 *  two plain clicks on the same actor within IconDoubleClickWindowSec itself. */
	double LastIconClickTime = 0.0;
	TWeakObjectPtr<AActor> LastIconClickActor;

	// ----- Hover Behavior Callbacks (relationship line + geo line tooltip) -----

	/** Hit-test: capture hover only while the cursor is over a relationship line or a geo line. */
	UFUNCTION()
	FInputRayHit TestRelationshipHover(FInputDeviceRay HoverPos, FScriptableToolModifierStates Modifiers);

	UFUNCTION()
	void OnRelationshipHoverBegin(FInputDeviceRay HoverPos, FScriptableToolModifierStates Modifiers);

	/** Keep the tooltip in sync each frame; return false to end the hover when off all lines. */
	UFUNCTION()
	bool OnRelationshipHoverUpdate(FInputDeviceRay HoverPos, FScriptableToolModifierStates Modifiers);

	UFUNCTION()
	void OnRelationshipHoverEnd();

	UFUNCTION()
	bool CheckHoverModifiers(const FInputDeviceState& InputDeviceState);

	/** Resolve the closest hovered relationship line or geo line and show/move the tooltip
	 *  (a geo line also brightens and shows its twin's display name); hide + return false if none. */
	bool UpdateRelationshipTooltip(const FInputDeviceRay& DeviceRay);

	/** Remove the tooltip from the viewport and un-hover any geo line (no-op if not shown). */
	void HideRelationshipTooltip();

	/** Closest geo line under the cursor whose owner is a selectable twin, or nullptr. */
	class AGeoLineStringVisualActor* FindGeoLineAtCursor(const FInputDeviceRay& CursorPos, float& OutRayDistance) const;

	/** Move the hover brightening to Line (nullptr clears it). */
	void SetHoveredGeoLine(class AGeoLineStringVisualActor* Line);

	TWeakObjectPtr<class AGeoLineStringVisualActor> HoveredGeoLine;

	/** Current camera world location (for distance-scaled hover tolerance). */
	bool GetViewCameraLocation(FVector& OutCamLoc) const;

	/** Floating relationship tooltip + its viewport host canvas, created on first hover. */
	TSharedPtr<class SRelationshipLinkTooltip> RelationshipTooltip;
	TSharedPtr<class SConstraintCanvas> RelationshipTooltipHost;

	/** Cursor-anchored position (slate units) the tooltip slot reads each frame. */
	FVector2D RelationshipTooltipPos = FVector2D::ZeroVector;

	// ----- Relationship-line click selection -----

	/** Closest relationship line under the cursor ray. Returns the twin actor at the
	 *  line's far end (the related twin) and its ray distance, or nullptr if none. */
	AActor* FindRelationshipLineAtCursor(const FInputDeviceRay& CursorPos, float& OutRayDistance);

	/** A click fell on a relationship line (not a twin): select the twin at the line's
	 *  far end and show that twin's relationships. Returns true if a line was hit. */
	bool TrySelectTwinFromRelationshipLine(const FInputDeviceRay& ClickPos);

	// ----- Key Behavior Callbacks -----

	UFUNCTION()
	void OnFocusKeyPressed(FKey Key, FScriptableToolModifierStates Modifiers);

	UFUNCTION()
	void OnEscKeyPressed(FKey Key, FScriptableToolModifierStates Modifiers);

	UFUNCTION()
	bool CheckFocusKeyModifiers(const FInputDeviceState& InputDeviceState);
};
