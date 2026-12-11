// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "InteractiveToolBuilder.h"
#include "BaseTools/ScriptableModularBehaviorTool.h"
#include "BaseBehaviors/ClickDragBehavior.h"
#include "RenderAndHudTestTool.generated.h"

USTRUCT()
struct FTestRenderLine
{
	GENERATED_BODY()

	UPROPERTY()
	FVector Start = FVector::ZeroVector;

	UPROPERTY()
	FVector End = FVector::ZeroVector;

	UPROPERTY()
	FLinearColor Color = FLinearColor::White;

	UPROPERTY()
	float Thickness = 1.0f;

	FTestRenderLine() = default;
	FTestRenderLine(const FVector& InStart, const FVector& InEnd, const FLinearColor& InColor, float InThickness = 1.0f)
		: Start(InStart), End(InEnd), Color(InColor), Thickness(InThickness) {
	}
};

USTRUCT()
struct FTestHudText
{
	GENERATED_BODY()

	UPROPERTY()
	FVector Location = FVector::ZeroVector;

	UPROPERTY()
	FString Text = TEXT("");

	UPROPERTY()
	FLinearColor Color = FLinearColor::White;

	FTestHudText() = default;
	FTestHudText(const FVector& InLocation, const FString& InText, const FLinearColor& InColor)
		: Location(InLocation), Text(InText), Color(InColor) {
	}
};

/**
 * Test tool to demonstrate and validate Scriptable Tools Render API and HUD API
 * Render API: DrawLine, DrawRectWidthHeightXY
 * HUD API: DrawTextAtLocation, DrawTextArrayAtLocation, GetCanvasLocation
 *
 * This tool properly uses Epic's Blueprint event pattern (OnScriptRender, OnScriptDrawHUD)
 * implemented in C++ to demonstrate the correct way to use Scriptable Tools rendering APIs
 */
UCLASS()
class TOOLSFRAMEWORK_API URenderAndHudTestTool : public UScriptableModularBehaviorTool, public IClickDragBehaviorTarget
{
	GENERATED_BODY()

public:
	virtual void Setup() override;
	virtual void OnTick(float DeltaTime) override;
	virtual void Render(IToolsContextRenderAPI* RenderAPI) override;
	virtual void DrawHUD(FCanvas* Canvas, IToolsContextRenderAPI* RenderAPI) override;
	virtual bool HasCancel() const override { return true; }
	virtual bool HasAccept() const override { return true; }
	virtual bool CanAccept() const override { return true; }

public:

	// Blueprint callable functions for testing
	UFUNCTION(BlueprintCallable, Category = "Render API Test")
	void AddTestRenderLine(FVector Start, FVector End, FLinearColor Color = FLinearColor::White, float Thickness = 1.0f);

	UFUNCTION(BlueprintCallable, Category = "Render API Test")
	void AddTestHudText(FVector Location, FString Text, FLinearColor Color = FLinearColor::White);

	UFUNCTION(BlueprintCallable, Category = "Render API Test")
	void ClearRenderLines();

	UFUNCTION(BlueprintCallable, Category = "Render API Test")
	void ClearHudTexts();

	UFUNCTION(BlueprintCallable, Category = "Render API Test")
	int32 GetRenderLineCount() const { return RenderLines.Num(); }

	UFUNCTION(BlueprintCallable, Category = "Render API Test")
	int32 GetHudTextCount() const { return HudTexts.Num(); }

protected:
	// IClickDragBehaviorTarget interface
	virtual FInputRayHit CanBeginClickDragSequence(const FInputDeviceRay& PressPos) override;
	virtual void OnClickPress(const FInputDeviceRay& PressPos) override;
	virtual void OnClickDrag(const FInputDeviceRay& DragPos) override;
	virtual void OnClickRelease(const FInputDeviceRay& ReleasePos) override;
	virtual void OnTerminateDragSequence() override {}

private:

	UPROPERTY()
	TArray<FTestRenderLine> RenderLines;

	UPROPERTY()
	TArray<FTestHudText> HudTexts;

	// LineSet for runtime-compatible rendering
	UPROPERTY()
	class UScriptableToolLineSet* LineSetComponent = nullptr;

	UPROPERTY()
	FVector CurrentDragStart = FVector::ZeroVector;

	UPROPERTY()
	FVector CurrentDragEnd = FVector::ZeroVector;

	bool bIsDragging = false;
	int32 FrameCounter = 0;
};
