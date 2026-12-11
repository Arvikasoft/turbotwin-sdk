// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"

#include "Tools/DefaultEdMode.h"
#include "ToolsFrameworkEdMode.generated.h"

class UScriptableToolViewportWidgetAPI;

/**
 * Custom Editor Mode that allows our ToolsFramework to receive input events
 *
 * This mode acts as a bridge between the Editor's input system and our
 * ToolsFrameworkSubsystem, ensuring tools work in this mode only.
 */

UCLASS(Transient)
class TOOLSFRAMEWORKEDITOR_API UToolsFrameworkEdMode : public UEdModeDefault
{
	GENERATED_BODY()

public:
	const static FEditorModeID EM_ToolsFrameworkMode;

	UToolsFrameworkEdMode();

	// FEdMode interface
	virtual void Enter() override;
	virtual void Exit() override;
	virtual bool InputKey(FEditorViewportClient* ViewportClient, FViewport* Viewport, FKey Key, EInputEvent Event) override;
	virtual bool MouseMove(FEditorViewportClient* ViewportClient, FViewport* Viewport, int32 x, int32 y) override;
	virtual bool CapturedMouseMove(FEditorViewportClient* InViewportClient, FViewport* InViewport, int32 InMouseX, int32 InMouseY) override;
	virtual bool UsesToolkits() const override { return false; }
	virtual void Tick(FEditorViewportClient* ViewportClient, float DeltaTime) override;
	virtual void Render(const FSceneView* View, FViewport* Viewport, FPrimitiveDrawInterface* PDI) override;
	virtual void DrawHUD(FEditorViewportClient* ViewportClient, FViewport* Viewport, const FSceneView* View, FCanvas* Canvas) override;
	virtual bool ShouldDrawWidget() const override;

protected:
	/** Get the ToolsFramework subsystem for the current world */
	class UToolsFrameworkSubsystem* GetToolsFrameworkSubsystem() const;

	FDelegateHandle BlueprintPreCompileHandle;

	/** Check if we should handle input (only when tools are active) */
	bool IsToolActive() const;

private:
	/** Registered in the tool manager's context store on Enter, removed on Exit. */
	TWeakObjectPtr<UScriptableToolViewportWidgetAPI> ViewportWidgetAPI;
};