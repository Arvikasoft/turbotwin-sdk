// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "InteractiveToolBuilder.h"
#include "BaseTools/ScriptableModularBehaviorTool.h"
#include "BaseBehaviors/ClickDragBehavior.h"
#include "TriangleSetTestTool.generated.h"

/**
 * Test tool to demonstrate and validate Scriptable Tools TriangleSet Drawing API
 * Tests: AddTriangleSet, GetDefaultTriangleSet, and triangle/quad rendering
 */
UCLASS()
class TOOLSFRAMEWORK_API UTriangleSetTestTool : public UScriptableModularBehaviorTool, public IClickDragBehaviorTarget
{
	GENERATED_BODY()

public:
	virtual void Setup() override;
	virtual bool HasCancel() const override { return true; }
	virtual bool HasAccept() const override { return true; }
	virtual bool CanAccept() const override { return true; }

	// Blueprint callable functions for testing
	UFUNCTION(BlueprintCallable, Category = "TriangleSet API Test")
	void AddTestTriangle(FVector V1, FVector V2, FVector V3, FLinearColor Color = FLinearColor::Red);

	UFUNCTION(BlueprintCallable, Category = "TriangleSet API Test")
	void AddTestQuad(FVector Center, float Size, FLinearColor Color = FLinearColor::Blue);

	UFUNCTION(BlueprintCallable, Category = "TriangleSet API Test")
	void CreateTestMesh();

	UFUNCTION(BlueprintCallable, Category = "TriangleSet API Test")
	void ClearAllTriangles();

	UFUNCTION(BlueprintCallable, Category = "TriangleSet API Test")
	int32 GetTriangleCount() const { return TriangleCount; }

protected:
	// IClickDragBehaviorTarget interface
	virtual FInputRayHit CanBeginClickDragSequence(const FInputDeviceRay& PressPos) override;
	virtual void OnClickPress(const FInputDeviceRay& PressPos) override;
	virtual void OnClickDrag(const FInputDeviceRay& DragPos) override {}
	virtual void OnClickRelease(const FInputDeviceRay& ReleasePos) override {}
	virtual void OnTerminateDragSequence() override {}

private:
	UPROPERTY()
	class UScriptableToolTriangleSet* TriangleSetComponent = nullptr;

	UPROPERTY()
	int32 TriangleCount = 0;
};
