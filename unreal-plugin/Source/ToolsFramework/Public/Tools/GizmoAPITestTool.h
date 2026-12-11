// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "InteractiveToolBuilder.h"
#include "BaseTools/ScriptableModularBehaviorTool.h"
#include "BaseBehaviors/ClickDragBehavior.h"
#include "GizmoAPITestTool.generated.h"

/**
 * Test tool to demonstrate and validate Scriptable Tools Gizmo API functionality
 * Tests: CreateTRSGizmo, DestroyTRSGizmo, SetGizmoVisible, SetGizmoTransform, GetGizmoTransform
 * Tests: OnGizmoTransformChanged and OnGizmoTransformStateChange events
 */
UCLASS()
class TOOLSFRAMEWORK_API UGizmoAPITestTool : public UScriptableModularBehaviorTool, public IClickDragBehaviorTarget
{
	GENERATED_BODY()

public:
	virtual void Setup() override;
	virtual bool HasCancel() const override { return true; }
	virtual bool HasAccept() const override { return true; }
	virtual bool CanAccept() const override { return true; }

	// Blueprint callable functions for testing
	UFUNCTION(BlueprintCallable, Category = "Gizmo API Test")
	void CreateTestGizmo(FVector Location, FString GizmoName = TEXT("TestGizmo1"));

	UFUNCTION(BlueprintCallable, Category = "Gizmo API Test")
	void DestroyTestGizmo(FString GizmoName = TEXT("TestGizmo1"));

	UFUNCTION(BlueprintCallable, Category = "Gizmo API Test")
	void ToggleGizmoVisibility(FString GizmoName = TEXT("TestGizmo1"));

	UFUNCTION(BlueprintCallable, Category = "Gizmo API Test")
	void MoveGizmoToOrigin(FString GizmoName = TEXT("TestGizmo1"));

	UFUNCTION(BlueprintCallable, Category = "Gizmo API Test")
	FTransform GetTestGizmoTransform(FString GizmoName = TEXT("TestGizmo1"));

	UFUNCTION(BlueprintCallable, Category = "Gizmo API Test")
	int32 GetGizmoCount() const { return ActiveGizmoNames.Num(); }

protected:
	// IClickDragBehaviorTarget interface
	virtual FInputRayHit CanBeginClickDragSequence(const FInputDeviceRay& PressPos) override;
	virtual void OnClickPress(const FInputDeviceRay& PressPos) override;
	virtual void OnClickDrag(const FInputDeviceRay& DragPos) override {}
	virtual void OnClickRelease(const FInputDeviceRay& ReleasePos) override {}
	virtual void OnTerminateDragSequence() override {}

private:
	UPROPERTY()
	TArray<FString> ActiveGizmoNames;

	UPROPERTY()
	TMap<FString, bool> GizmoVisibilityState;

	int32 GizmoCounter = 0;
};
