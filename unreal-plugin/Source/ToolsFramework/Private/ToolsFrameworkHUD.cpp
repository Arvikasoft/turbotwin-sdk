// Copyright 2026 Arvikasoft.

#include "ToolsFrameworkHUD.h"
#include "ToolsFrameworkSubsystem.h"
#include "ToolsFrameworkRenderAPI.h"
#include "InteractiveToolManager.h"
#include "ScriptableInteractiveTool.h"
#include "ToolContextInterfaces.h"
#include "Engine/Canvas.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "SceneView.h"

AToolsFrameworkHUD::AToolsFrameworkHUD()
{
	PrimaryActorTick.bCanEverTick = false;
}

void AToolsFrameworkHUD::DrawHUD()
{
	Super::DrawHUD();

	EnsureSubsystemReference();

	if (!ToolsSubsystem)
	{
		return;
	}

	if (!ToolsSubsystem->ToolsContext || !ToolsSubsystem->ToolsContext->ToolManager)
	{
		return;
	}

	UInteractiveToolManager* ToolManager = ToolsSubsystem->ToolsContext->ToolManager;

	// Get the active tool
	UInteractiveTool* ActiveTool = ToolManager->GetActiveTool(EToolSide::Left);
	if (!ActiveTool)
	{
		return;
	}

	// Check if it's a ScriptableInteractiveTool that supports DrawHUD
	UScriptableInteractiveTool* ScriptableTool = Cast<UScriptableInteractiveTool>(ActiveTool);
	if (!ScriptableTool)
	{
		return;
	}

	// Create RenderAPI for HUD drawing
	// We need to get a SceneView for world-to-pixel transformations
	const FSceneView* SceneView = nullptr;
	UWorld* World = GetWorld();
	if (World)
	{
		APlayerController* PC = World->GetFirstPlayerController();
		if (PC && PC->GetLocalPlayer())
		{
			// Get viewport for SceneView calculation
			ULocalPlayer* LocalPlayer = PC->GetLocalPlayer();
			if (LocalPlayer && LocalPlayer->ViewportClient && LocalPlayer->ViewportClient->Viewport)
			{
				// Create a temporary SceneView for this HUD draw call
				FSceneViewFamilyContext ViewFamily(FSceneViewFamily::ConstructionValues(
					LocalPlayer->ViewportClient->Viewport,
					World->Scene,
					LocalPlayer->ViewportClient->EngineShowFlags)
					.SetRealtimeUpdate(true));

				FVector ViewLocation;
				FRotator ViewRotation;
				PC->GetPlayerViewPoint(ViewLocation, ViewRotation);

				SceneView = LocalPlayer->CalcSceneView(&ViewFamily, ViewLocation, ViewRotation, LocalPlayer->ViewportClient->Viewport);
			}
		}
	}

	if (!SceneView)
	{
		UE_LOG(LogTemp, Warning, TEXT("ToolsFrameworkHUD::DrawHUD - Could not create SceneView"));
		return;
	}

	// Create RenderAPI with null PDI (HUD doesn't use PDI)
	FViewCameraState CameraState;
	CameraState.Position = SceneView->ViewLocation;
	CameraState.Orientation = SceneView->ViewRotation.Quaternion();
	CameraState.HorizontalFOVDegrees = SceneView->FOV;
	CameraState.AspectRatio = SceneView->UnscaledViewRect.Width() / (float)FMath::Max(1, SceneView->UnscaledViewRect.Height());
	CameraState.bIsOrthographic = false;
	CameraState.bIsVR = false;

	FToolsFrameworkRenderImpl RenderAPI(nullptr, SceneView, CameraState);

	// Get the underlying FCanvas from UCanvas
	FCanvas* FCanvasPtr = Canvas ? Canvas->Canvas : nullptr;
	if (!FCanvasPtr)
	{
		UE_LOG(LogTemp, Warning, TEXT("ToolsFrameworkHUD::DrawHUD - Canvas->Canvas is null"));
		return;
	}

	// Call the tool's DrawHUD method
	ScriptableTool->DrawHUD(FCanvasPtr, &RenderAPI);
}

void AToolsFrameworkHUD::EnsureSubsystemReference()
{
	if (!ToolsSubsystem)
	{
		UWorld* World = GetWorld();
		if (World)
		{
			ToolsSubsystem = World->GetSubsystem<UToolsFrameworkSubsystem>();
		}
	}
}
