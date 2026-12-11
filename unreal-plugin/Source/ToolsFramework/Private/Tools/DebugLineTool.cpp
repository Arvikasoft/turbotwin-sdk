// Copyright 2026 Arvikasoft.

#include "Tools/DebugLineTool.h"
#include "Engine/Engine.h"
#include "ToolContextInterfaces.h"
#include "InteractiveToolManager.h"
#include "ToolBuilderUtil.h"
#include "BaseBehaviors/ClickDragBehavior.h"
#include "BaseBehaviors/MouseHoverBehavior.h"
#include "Engine/World.h"
#include "DrawDebugHelpers.h"

// Forward declaration for runtime render context
class FToolsFrameworkRuntimeRenderImpl;

UInteractiveTool* UDebugLineToolBuilder::BuildTool(const FToolBuilderState& SceneState) const
{
	UDebugLineTool* NewTool = NewObject<UDebugLineTool>(SceneState.ToolManager);
	return NewTool;
}

void UDebugLineTool::Setup()
{
	Super::Setup();
	
	UE_LOG(LogTemp, Warning, TEXT("DebugLineTool::Setup() - Tool is being initialized"));
	
	// Add click behavior to capture mouse clicks
	UClickDragInputBehavior* ClickBehavior = NewObject<UClickDragInputBehavior>();
	ClickBehavior->Initialize(this);
	ClickBehavior->SetDefaultPriority(FInputCapturePriority(FInputCapturePriority::DEFAULT_TOOL_PRIORITY));
	AddInputBehavior(ClickBehavior);
	
	// Add hover behavior for debugging
	UMouseHoverBehavior* HoverBehavior = NewObject<UMouseHoverBehavior>();
	HoverBehavior->Initialize(this);
	AddInputBehavior(HoverBehavior);
	
	ClickPoints.Empty();
	
	UE_LOG(LogTemp, Warning, TEXT("DebugLineTool::Setup() - Tool setup complete"));
}

void UDebugLineTool::Render(IToolsContextRenderAPI* RenderAPI)
{
	if (!RenderAPI)
	{
		UE_LOG(LogTemp, Error, TEXT("DebugLineTool::Render - No RenderAPI provided to tool!"));
		return;
	}
	
	FPrimitiveDrawInterface* PDI = RenderAPI->GetPrimitiveDrawInterface();
	
	// Log every 120 frames to avoid spam
	static int32 FrameCounter = 0;
	FrameCounter++;
	if (FrameCounter % 120 == 0)
	{
		const TCHAR* RenderMode = PDI ? TEXT("PDI") : TEXT("Runtime Debug");
		UE_LOG(LogTemp, Warning, TEXT("DebugLineTool::Render - Rendering %d points (Frame %d) using %s"), 
			ClickPoints.Num(), FrameCounter, RenderMode);
	}
	
	if (PDI)
	{
		// Use PDI for immediate-mode rendering (Editor, PIE with editor viewport)
		RenderWithPDI(PDI);
	}
	else
	{
		// Use runtime debug drawing (PIE, packaged games)
		RenderWithDebugDrawing(RenderAPI);
	}
}

void UDebugLineTool::RenderWithPDI(FPrimitiveDrawInterface* PDI)
{
	// Draw debug lines between clicked points
	for (int32 i = 0; i < ClickPoints.Num() - 1; i++)
	{
		PDI->DrawLine(ClickPoints[i], ClickPoints[i + 1], FLinearColor::Red, SDPG_Foreground, 2.0f);
	}
	
	// Draw wireframe spheres at click points
	for (int32 i = 0; i < ClickPoints.Num(); i++)
	{
		const FVector& Point = ClickPoints[i];
		FLinearColor Color = (i == ClickPoints.Num() - 1) ? FLinearColor::Green : FLinearColor::Yellow;
		DrawWireSphere(PDI, Point, Color, 50.0f, 12, SDPG_Foreground, 1.0f);
	}
	
	// Draw coordinate axes at world origin
	PDI->DrawLine(FVector::ZeroVector, FVector(100, 0, 0), FLinearColor::Blue, SDPG_Foreground, 3.0f);
	PDI->DrawLine(FVector::ZeroVector, FVector(0, 100, 0), FLinearColor::Green, SDPG_Foreground, 3.0f);
	PDI->DrawLine(FVector::ZeroVector, FVector(0, 0, 100), FLinearColor::Red, SDPG_Foreground, 3.0f);
}

void UDebugLineTool::RenderWithDebugDrawing(IToolsContextRenderAPI* RenderAPI)
{
	// Use global world for debug drawing
	UWorld* World = GWorld;
	if (!World)
	{
		UE_LOG(LogTemp, Warning, TEXT("DebugLineTool::RenderWithDebugDrawing - No world available for debug drawing"));
		return;
	}
	
	// Use direct debug drawing calls
	// Draw lines between clicked points
	for (int32 i = 0; i < ClickPoints.Num() - 1; i++)
	{
		::DrawDebugLine(World, ClickPoints[i], ClickPoints[i + 1], FColor::Red, false, -1.0f, 0, 2.0f);
	}
	
	// Draw spheres at click points
	for (int32 i = 0; i < ClickPoints.Num(); i++)
	{
		const FVector& Point = ClickPoints[i];
		FColor Color = (i == ClickPoints.Num() - 1) ? FColor::Green : FColor::Yellow;
		::DrawDebugSphere(World, Point, 50.0f, 12, Color, false, -1.0f, 0, 1.0f);
	}
	
	// Draw coordinate axes at world origin
	::DrawDebugLine(World, FVector::ZeroVector, FVector(100, 0, 0), FColor::Blue, false, -1.0f, 0, 3.0f);
	::DrawDebugLine(World, FVector::ZeroVector, FVector(0, 100, 0), FColor::Green, false, -1.0f, 0, 3.0f);
	::DrawDebugLine(World, FVector::ZeroVector, FVector(0, 0, 100), FColor::Red, false, -1.0f, 0, 3.0f);
	
	UE_LOG(LogTemp, VeryVerbose, TEXT("DebugLineTool: Drew %d points using runtime debug drawing"), ClickPoints.Num());
}

FInputRayHit UDebugLineTool::CanBeginClickDragSequence(const FInputDeviceRay& PressPos)
{
	// Accept all clicks
	return FInputRayHit(0.0f);
}

void UDebugLineTool::OnClickPress(const FInputDeviceRay& PressPos)
{
	GetToolManager()->BeginUndoTransaction(NSLOCTEXT("DebugLineTool", "AddPoint", "Add Debug Point"));

	// Project the click ray to find world position
	FVector WorldPos = PressPos.WorldRay.Origin + PressPos.WorldRay.Direction * 1000.0f;
	
	// Add some randomization to make points more interesting
	WorldPos += FVector(FMath::RandRange(-50.0f, 50.0f), FMath::RandRange(-50.0f, 50.0f), 0);
	
	ClickPoints.Add(WorldPos);
	
	GetToolManager()->EndUndoTransaction();

	UE_LOG(LogTemp, Warning, TEXT("DebugLineTool::OnClickPress - Added point %d at %s"), 
		ClickPoints.Num() - 1, *WorldPos.ToString());
	
	// Force a viewport redraw
	GetToolManager()->PostInvalidation();
	
	// Show in-editor notification if possible
	if (GEngine)
	{
		FString Message = FString::Printf(TEXT("Debug Point %d Added: %s"), 
			ClickPoints.Num() - 1, *WorldPos.ToString());
		GEngine->AddOnScreenDebugMessage(-1, 3.0f, FColor::Green, Message);
	}
}

FInputRayHit UDebugLineTool::BeginHoverSequenceHitTest(const FInputDeviceRay& PressPos)
{
	// Accept hover anywhere
	return FInputRayHit(0.0f);
}