// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "InteractiveToolBuilder.h"
#include "BaseTools/ScriptableModularBehaviorTool.h"
#include "InputBehaviorsTestTool.generated.h"

/**
 * Comprehensive test tool to demonstrate and validate ALL Scriptable Tools Input Behavior APIs
 * Tests all behavior types:
 * - AddSingleClickBehavior, AddDoubleClickBehavior
 * - AddClickDragBehavior, AddSingleClickOrDragBehavior
 * - AddMouseWheelBehavior, AddMultiClickSequenceBehavior
 * - AddMouseHoverBehavior, AddSingleKeyInputBehavior, AddMultiKeyInputBehavior
 * - Modifier key checks: IsShiftDown, IsCtrlDown, IsAltDown, GetActiveModifiers
 */
UCLASS()
class TOOLSFRAMEWORK_API UInputBehaviorsTestTool : public UScriptableModularBehaviorTool
{
	GENERATED_BODY()

public:
	virtual void Setup() override;
	virtual void OnTick(float DeltaTime) override;
	virtual void Render(IToolsContextRenderAPI* RenderAPI) override;
	virtual bool HasCancel() const override { return true; }
	virtual bool HasAccept() const override { return true; }
	virtual bool CanAccept() const override { return true; }

	// Blueprint callable functions for testing
	UFUNCTION(BlueprintCallable, Category = "Input Behaviors Test")
	void LogBehaviorStats();

	UFUNCTION(BlueprintCallable, Category = "Input Behaviors Test")
	void ClearAllTracking();

private:
	// Single Click Behavior callbacks - Note: requires MouseButton parameter
	UFUNCTION()
	FInputRayHit TestSingleClickHit(FInputDeviceRay ClickPos, EScriptableToolMouseButton MouseButton);

	UFUNCTION()
	void OnSingleClick(FInputDeviceRay ClickPos, FScriptableToolModifierStates Modifiers, EScriptableToolMouseButton MouseButton);

	// Double Click Behavior callbacks
	UFUNCTION()
	FInputRayHit TestDoubleClickHit(FInputDeviceRay ClickPos, EScriptableToolMouseButton MouseButton);

	UFUNCTION()
	void OnDoubleClick(FInputDeviceRay ClickPos, FScriptableToolModifierStates Modifiers, EScriptableToolMouseButton MouseButton);

	// Click Drag Behavior callbacks
	UFUNCTION()
	FInputRayHit TestCanBeginDrag(FInputDeviceRay PressPos, FScriptableToolModifierStates Modifiers, EScriptableToolMouseButton MouseButton);

	UFUNCTION()
	void OnDragPress(FInputDeviceRay PressPos, FScriptableToolModifierStates Modifiers, EScriptableToolMouseButton MouseButton);

	UFUNCTION()
	void OnDrag(FInputDeviceRay DragPos, FScriptableToolModifierStates Modifiers, EScriptableToolMouseButton MouseButton);

	UFUNCTION()
	void OnDragRelease(FInputDeviceRay ReleasePos, FScriptableToolModifierStates Modifiers, EScriptableToolMouseButton MouseButton);

	UFUNCTION()
	void OnDragTerminate(FScriptableToolModifierStates Modifiers, EScriptableToolMouseButton MouseButton);

	// Mouse Wheel Behavior callbacks
	UFUNCTION()
	FInputRayHit TestMouseWheelHit(FInputDeviceRay CurrentPos);

	UFUNCTION()
	void OnMouseWheelUp(FInputDeviceRay CurrentPos, FScriptableToolModifierStates Modifiers);

	UFUNCTION()
	void OnMouseWheelDown(FInputDeviceRay CurrentPos, FScriptableToolModifierStates Modifiers);

	// Multi-Click Sequence Behavior callbacks
	UFUNCTION()
	void OnSequenceBeginPreview(FInputDeviceRay PreviewPos, FScriptableToolModifierStates Modifiers, EScriptableToolMouseButton MouseButton);

	UFUNCTION()
	bool TestCanBeginSequence(FInputDeviceRay ClickPos, EScriptableToolMouseButton MouseButton);

	UFUNCTION()
	void OnSequenceBegin(FInputDeviceRay ClickPos, FScriptableToolModifierStates Modifiers, EScriptableToolMouseButton MouseButton);

	UFUNCTION()
	void OnSequenceNextPreview(FInputDeviceRay PreviewPos, FScriptableToolModifierStates Modifiers, EScriptableToolMouseButton MouseButton);

	UFUNCTION()
	bool OnSequenceNextClick(FInputDeviceRay ClickPos, FScriptableToolModifierStates Modifiers, EScriptableToolMouseButton MouseButton);

	UFUNCTION()
	void OnSequenceTerminate(FScriptableToolModifierStates Modifiers, EScriptableToolMouseButton MouseButton);

	UFUNCTION()
	bool RequestSequenceAbort();

	// Mouse Hover Behavior callbacks
	UFUNCTION()
	FInputRayHit TestBeginHover(FInputDeviceRay HoverPos, FScriptableToolModifierStates Modifiers);

	UFUNCTION()
	void OnHoverBegin(FInputDeviceRay HoverPos, FScriptableToolModifierStates Modifiers);

	UFUNCTION()
	bool OnHoverUpdate(FInputDeviceRay HoverPos, FScriptableToolModifierStates Modifiers);

	UFUNCTION()
	void OnHoverEnd();

	// Key Input Behavior callbacks - Note: requires Key and Modifiers parameters
	UFUNCTION()
	void OnKey_Q_Pressed(FKey Key, FScriptableToolModifierStates Modifiers);

	UFUNCTION()
	void OnKey_Q_Released(FKey Key, FScriptableToolModifierStates Modifiers);

	UFUNCTION()
	void OnKey_Ctrl_Shift_Pressed(FKey Key, FScriptableToolModifierStates Modifiers);

	UFUNCTION()
	void OnKey_Ctrl_Shift_Released(FKey Key, FScriptableToolModifierStates Modifiers);

	UFUNCTION()
	void OnForceEndCapture();

	// Modifier check callback
	UFUNCTION()
	bool CheckModifiers(const FInputDeviceState& InputDeviceState);

	// Tracking data
	UPROPERTY()
	int32 SingleClickCount = 0;

	UPROPERTY()
	int32 DoubleClickCount = 0;

	UPROPERTY()
	int32 DragCount = 0;

	UPROPERTY()
	int32 MouseWheelUpCount = 0;

	UPROPERTY()
	int32 MouseWheelDownCount = 0;

	UPROPERTY()
	int32 SequenceClickCount = 0;

	UPROPERTY()
	int32 HoverUpdateCount = 0;

	UPROPERTY()
	int32 KeyPressCount = 0;

	UPROPERTY()
	FVector LastClickLocation = FVector::ZeroVector;

	UPROPERTY()
	FVector CurrentDragLocation = FVector::ZeroVector;

	UPROPERTY()
	FVector CurrentHoverLocation = FVector::ZeroVector;

	UPROPERTY()
	TArray<FVector> SequencePoints;

	bool bIsDragging = false;
	bool bIsHovering = false;
	bool bIsInSequence = false;
};
