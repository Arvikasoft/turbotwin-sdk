// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "InteractiveToolBuilder.h"
#include "BaseTools/ScriptableModularBehaviorTool.h"
#include "BaseBehaviors/ClickDragBehavior.h"
#include "DrawingAPITestTool.generated.h"

// Test data structures for drawing API
USTRUCT()
struct FTestPoint
{
	GENERATED_BODY()

	UPROPERTY()
	FVector Location = FVector::ZeroVector;

	UPROPERTY()
	FLinearColor Color = FLinearColor::Red;

	UPROPERTY()
	float Size = 50.0f;

	FTestPoint() = default;
	FTestPoint(const FVector& InLocation, const FLinearColor& InColor, float InSize = 50.0f)
		: Location(InLocation), Color(InColor), Size(InSize) {}
};

USTRUCT()
struct FTestLine
{
	GENERATED_BODY()

	UPROPERTY()
	FVector Start = FVector::ZeroVector;

	UPROPERTY()
	FVector End = FVector::ZeroVector;

	UPROPERTY()
	FLinearColor Color = FLinearColor::Blue;

	UPROPERTY()
	float Thickness = 2.0f;

	FTestLine() = default;
	FTestLine(const FVector& InStart, const FVector& InEnd, const FLinearColor& InColor, float InThickness = 2.0f)
		: Start(InStart), End(InEnd), Color(InColor), Thickness(InThickness) {}
};

// Note: Tool builder is now handled by URuntimeScriptableToolBuilder in ToolsFrameworkSubsystem

/**
 * Test tool to demonstrate and validate Scriptable Tools Drawing API functionality
 * Shows how to use AddPointSet, AddLineSet, etc. in runtime environments
 */
UCLASS()
class TOOLSFRAMEWORK_API UDrawingAPITestTool : public UScriptableModularBehaviorTool, public IClickDragBehaviorTarget
{
	GENERATED_BODY()

public:
	virtual void Setup() override;
	virtual bool HasCancel() const override { return true; }
	virtual bool HasAccept() const override { return true; }
	virtual bool CanAccept() const override { return true; }

	// Blueprint callable functions for testing
	UFUNCTION(BlueprintCallable, Category = "Drawing API Test")
	void AddTestPoint(FVector Location, FLinearColor Color = FLinearColor::Red);

	UFUNCTION(BlueprintCallable, Category = "Drawing API Test")
	void AddTestLine(FVector Start, FVector End, FLinearColor Color = FLinearColor::Blue);

	UFUNCTION(BlueprintCallable, Category = "Drawing API Test")
	void ClearAllPoints();

	UFUNCTION(BlueprintCallable, Category = "Drawing API Test")
	void ClearAllLines();

	UFUNCTION(BlueprintCallable, Category = "Drawing API Test")
	bool IsRenderingActive() const;

	UFUNCTION(BlueprintCallable, Category = "Drawing API Test")
	int32 GetPointCount() const { return TestPoints.Num(); }

	UFUNCTION(BlueprintCallable, Category = "Drawing API Test")
	int32 GetLineCount() const { return TestLines.Num(); }

protected:
	// IClickDragBehaviorTarget interface
	virtual FInputRayHit CanBeginClickDragSequence(const FInputDeviceRay& PressPos) override;
	virtual void OnClickPress(const FInputDeviceRay& PressPos) override;
	virtual void OnClickDrag(const FInputDeviceRay& DragPos) override {}
	virtual void OnClickRelease(const FInputDeviceRay& ReleasePos) override {}
	virtual void OnTerminateDragSequence() override {}

private:
	UPROPERTY()
	TArray<FTestPoint> TestPoints;

	UPROPERTY()
	TArray<FTestLine> TestLines;

	// Drawing API objects for actual rendering
	UPROPERTY()
	class UScriptableToolPointSet* PointSetComponent = nullptr;

	UPROPERTY()
	class UScriptableToolLineSet* LineSetComponent = nullptr;

	// Runtime state tracking
	bool bIsDrawingAPIActive = false;
};