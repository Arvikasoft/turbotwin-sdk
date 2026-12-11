// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "ToolContextInterfaces.h"
#include "SceneView.h"

/**
 * Hands one frame's drawing context to tools. Nothing is owned: the caller's draw interface and scene view
 * only need to outlive the Render/DrawHUD call. The draw interface is null for HUD-only passes.
 */
class FToolsFrameworkRenderImpl : public IToolsContextRenderAPI
{
public:
	FToolsFrameworkRenderImpl(FPrimitiveDrawInterface* InDrawInterface, const FSceneView* InView, const FViewCameraState& InCamera)
		: DrawInterface(InDrawInterface), View(InView), Camera(InCamera)
	{
	}

	virtual FPrimitiveDrawInterface* GetPrimitiveDrawInterface() override { return DrawInterface; }
	virtual const FSceneView* GetSceneView() override { return View; }
	virtual FViewCameraState GetCameraState() override { return Camera; }
	virtual EViewInteractionState GetViewInteractionState() override { return EViewInteractionState::Focused; }

private:
	FPrimitiveDrawInterface* DrawInterface;
	const FSceneView* View;
	FViewCameraState Camera;
};
