// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "BaseTools/ScriptableModularBehaviorTool.h"
#include "OverlayWidgetTool.generated.h"

class UUserWidget;

/**
 * Simple modular behavior tool that spawns a UMG overlay in the viewport when clicked.
 * Blueprint subclasses can provide the concrete widget class and optional behavior customisation.
 */
UCLASS(Blueprintable)
class TOOLSFRAMEWORK_API UOverlayWidgetTool : public UScriptableModularBehaviorTool
{
	GENERATED_BODY()

public:
	virtual void Setup() override;
	virtual void Shutdown(EToolShutdownType ShutdownType) override;

protected:
	/** Widget class to create and present as a viewport overlay */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Overlay", meta = (AllowAbstract = false))
	TSubclassOf<UUserWidget> OverlayWidgetClass;

	/** If true, wraps the overlay in a draggable slate container (matches ScriptableTools editor behavior) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Overlay")
	bool bMakeOverlayDraggable = true;

	/** Cached widget instance so we can keep it alive while the tool is active */
	UPROPERTY(Transient)
	TObjectPtr<UUserWidget> OverlayWidgetInstance = nullptr;

protected:
	UFUNCTION()
	FInputRayHit HandleClickHitTest(FInputDeviceRay ClickPos, EScriptableToolMouseButton MouseButton) const;

	UFUNCTION()
	void HandleClick(FInputDeviceRay ClickPos, FScriptableToolModifierStates Modifiers, EScriptableToolMouseButton MouseButton);

	void EnsureOverlayWidget();
	void ClearOverlayWidget();
};

