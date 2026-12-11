// Copyright 2026 Arvikasoft.

#include "Tools/RenderAndHudTestTool.h"
#include "Engine/Engine.h"
#include "ToolContextInterfaces.h"
#include "InteractiveToolManager.h"
#include "BaseBehaviors/ClickDragBehavior.h"
#include "Engine/World.h"
#include "Engine/Canvas.h"
#include "SceneManagement.h"
#include "Drawing/ScriptableToolLineSet.h"
#include "Drawing/ScriptableToolLine.h"
#include "DrawDebugHelpers.h"

void URenderAndHudTestTool::Setup()
{
	Super::Setup();

	UE_LOG(LogTemp, Warning, TEXT("RenderAndHudTestTool::Setup() - Initializing Render API and HUD API test tool"));

	// Add click-drag behavior to draw lines by dragging
	UClickDragInputBehavior* ClickBehavior = NewObject<UClickDragInputBehavior>();
	ClickBehavior->Initialize(this);
	ClickBehavior->SetDefaultPriority(FInputCapturePriority(FInputCapturePriority::DEFAULT_TOOL_PRIORITY));
	AddInputBehavior(ClickBehavior);

	// Initialize LineSet for persistent line rendering (runtime-compatible)
	LineSetComponent = AddLineSet();
	if (LineSetComponent)
	{
		UE_LOG(LogTemp, Warning, TEXT("RenderAndHudTestTool::Setup() - Successfully created LineSet component"));
	}
	else
	{
		UE_LOG(LogTemp, Error, TEXT("RenderAndHudTestTool::Setup() - Failed to create LineSet component"));
	}

	// Add some default test geometry
	AddTestRenderLine(FVector(0, 0, 100), FVector(100, 0, 100), FLinearColor::Red, 2.0f);
	AddTestRenderLine(FVector(100, 0, 100), FVector(100, 100, 100), FLinearColor::Green, 2.0f);
	AddTestRenderLine(FVector(100, 100, 100), FVector(0, 100, 100), FLinearColor::Blue, 2.0f);
	AddTestRenderLine(FVector(0, 100, 100), FVector(0, 0, 100), FLinearColor::Yellow, 2.0f);

	// Add some test HUD text
	AddTestHudText(FVector(0, 0, 100), TEXT("Origin Corner"), FLinearColor::White);
	AddTestHudText(FVector(100, 100, 100), TEXT("Far Corner"), FLinearColor(0.0f, 1.0f, 1.0f, 1.0f)); // Cyan

	UE_LOG(LogTemp, Warning, TEXT("RenderAndHudTestTool::Setup() - Setup complete with %d lines and %d texts"),
		RenderLines.Num(), HudTexts.Num());

	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 5.0f, FColor::Green,
			TEXT("Render & HUD Test Tool Activated! Drag to draw lines."));
	}
}

void URenderAndHudTestTool::OnTick(float DeltaTime)
{
	Super::OnTick(DeltaTime);
	FrameCounter++;
}

void URenderAndHudTestTool::Render(IToolsContextRenderAPI* RenderAPI)
{
	// Call Super first - this sets up RenderHelper and calls OnScriptRender Blueprint event
	Super::Render(RenderAPI);

	// Now use Epic's RenderHelper API directly in C++
	// Since OnScriptRender is a BlueprintImplementableEvent (not BlueprintNativeEvent),
	// we can't override it in C++. Instead, we manually use the RenderHelper after Super::Render()

	//if (RenderHelper)
	//{
	//	// Draw transient geometry using Epic's official Render API
	//	// Persistent lines are handled by LineSet component

	//	// Draw current drag line if dragging (transient preview)
	//	if (bIsDragging)
	//	{
	//		RenderHelper->DrawLine(CurrentDragStart, CurrentDragEnd, FLinearColor::White, 5.0f, 0.0f, true);
	//	}

	//	// Draw rotating rectangle demo using Epic's DrawRectWidthHeightXY API
	//	float Angle = FMath::DegreesToRadians(FrameCounter * 0.5f);
	//	FTransform RectTransform(FRotator(0, Angle * 180.0f / PI, 0), FVector(0, 0, 150), FVector(1, 1, 1));

	//	// Use Epic's official DrawRectWidthHeightXY API (NOT manual PDI drawing!)
	//	RenderHelper->DrawRectWidthHeightXY(
	//		RectTransform,
	//		100.0,  // Width
	//		50.0,   // Height
	//		FLinearColor(0.5f, 1.0f, 0.5f, 1.0f),  // Color
	//		2.0f,   // LineThickness
	//		0.0f,   // DepthBias
	//		true,   // bDepthTested
	//		true    // bCentered
	//	);
	//}
}

void URenderAndHudTestTool::DrawHUD(FCanvas* Canvas, IToolsContextRenderAPI* RenderAPI)
{
	Super::DrawHUD(Canvas, RenderAPI);

	// RenderHelper and DrawHUDHelper are Blueprint-only APIs - their internal state is protected
	// Use direct C++ FCanvas rendering instead
	if (!Canvas || !RenderAPI)
		return;

	const FSceneView* View = RenderAPI->GetSceneView();
	if (!View)
		return;

	// Draw all stored HUD texts at their 3D world positions
	for (const FTestHudText& HudText : HudTexts)
	{
		FVector2D ScreenPos;
		if (View->WorldToPixel(HudText.Location, ScreenPos))
		{
			FCanvasTextItem TextItem(
				ScreenPos,
				FText::FromString(HudText.Text),
				GEngine->GetMediumFont(),
				HudText.Color
			);
			TextItem.EnableShadow(FLinearColor::Black);
			Canvas->DrawItem(TextItem);
		}
	}

	// Draw tool info in top-left corner
	FVector2D InfoPos(10, 10);
	TArray<FString> InfoLines;
	InfoLines.Add(TEXT("Render & HUD Test Tool"));
	InfoLines.Add(FString::Printf(TEXT("Render Lines: %d"), RenderLines.Num()));
	InfoLines.Add(FString::Printf(TEXT("HUD Texts: %d"), HudTexts.Num()));
	InfoLines.Add(FString::Printf(TEXT("Frame: %d"), FrameCounter));

	float YOffset = 0;
	for (const FString& Line : InfoLines)
	{
		FCanvasTextItem TextItem(
			FVector2D(InfoPos.X, InfoPos.Y + YOffset),
			FText::FromString(Line),
			GEngine->GetSmallFont(),
			FLinearColor::Green
		);
		TextItem.EnableShadow(FLinearColor::Black);
		Canvas->DrawItem(TextItem);
		YOffset += 20.0f;
	}

	// Draw current drag info if dragging
	if (bIsDragging)
	{
		float DragDistance = FVector::Distance(CurrentDragStart, CurrentDragEnd);
		FString DragInfo = FString::Printf(TEXT("Dragging... Distance: %.1f"), DragDistance);

		FCanvasTextItem DragTextItem(
			FVector2D(InfoPos.X, InfoPos.Y + YOffset),
			FText::FromString(DragInfo),
			GEngine->GetMediumFont(),
			FLinearColor::Yellow
		);
		DragTextItem.EnableShadow(FLinearColor::Black);
		Canvas->DrawItem(DragTextItem);
	}
}

void URenderAndHudTestTool::AddTestRenderLine(FVector Start, FVector End, FLinearColor Color, float Thickness)
{
	FTestRenderLine NewLine(Start, End, Color, Thickness);
	RenderLines.Add(NewLine);

	// Use LineSet API for persistent line rendering (runtime-compatible)
	if (LineSetComponent)
	{
		UScriptableToolLine* NewScriptableLine = LineSetComponent->AddLine();
		if (NewScriptableLine)
		{
			NewScriptableLine->SetLineEndPoints(Start, End);
			NewScriptableLine->SetLineColor(FColor(Color.R * 255, Color.G * 255, Color.B * 255, Color.A * 255));
			NewScriptableLine->SetLineThickness(Thickness);

			UE_LOG(LogTemp, Log, TEXT("RenderAndHudTestTool::AddTestRenderLine - Added line #%d to LineSet from %s to %s"),
				RenderLines.Num(), *Start.ToString(), *End.ToString());
		}
		else
		{
			UE_LOG(LogTemp, Error, TEXT("RenderAndHudTestTool::AddTestRenderLine - Failed to create ScriptableToolLine"));
		}
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("RenderAndHudTestTool::AddTestRenderLine - No LineSet component, line added to data only"));
	}

	if (GEngine && !bIsDragging) // Don't spam during drag
	{
		GEngine->AddOnScreenDebugMessage(-1, 2.0f, FColor::Cyan,
			FString::Printf(TEXT("Added Render Line #%d"), RenderLines.Num()));
	}
}

void URenderAndHudTestTool::AddTestHudText(FVector Location, FString Text, FLinearColor Color)
{
	FTestHudText NewText(Location, Text, Color);
	HudTexts.Add(NewText);

	UE_LOG(LogTemp, Log, TEXT("RenderAndHudTestTool::AddTestHudText - Added text '%s' at %s"),
		*Text, *Location.ToString());

	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 2.0f, FColor::Yellow,
			FString::Printf(TEXT("Added HUD Text #%d: %s"), HudTexts.Num(), *Text));
	}
}

void URenderAndHudTestTool::ClearRenderLines()
{
	int32 PreviousCount = RenderLines.Num();
	RenderLines.Empty();

	// Clear LineSet for runtime
	if (LineSetComponent)
	{
		LineSetComponent->RemoveAllLines();
		UE_LOG(LogTemp, Warning, TEXT("RenderAndHudTestTool::ClearRenderLines - Cleared %d lines from LineSet"), PreviousCount);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("RenderAndHudTestTool::ClearRenderLines - Cleared %d lines from data only"), PreviousCount);
	}

	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 2.0f, FColor::Red,
			FString::Printf(TEXT("Cleared %d render lines"), PreviousCount));
	}
}

void URenderAndHudTestTool::ClearHudTexts()
{
	int32 PreviousCount = HudTexts.Num();
	HudTexts.Empty();

	UE_LOG(LogTemp, Warning, TEXT("RenderAndHudTestTool::ClearHudTexts - Cleared %d texts"), PreviousCount);

	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 2.0f, FColor::Red,
			FString::Printf(TEXT("Cleared %d HUD texts"), PreviousCount));
	}
}

FInputRayHit URenderAndHudTestTool::CanBeginClickDragSequence(const FInputDeviceRay& PressPos)
{
	return FInputRayHit(0.0f);
}

void URenderAndHudTestTool::OnClickPress(const FInputDeviceRay& PressPos)
{
	GetToolManager()->BeginUndoTransaction(NSLOCTEXT("RenderAndHudTestTool", "DrawLine", "Draw Render Line"));

	bIsDragging = true;
	CurrentDragStart = PressPos.WorldRay.Origin + PressPos.WorldRay.Direction * 1000.0f;
	CurrentDragEnd = CurrentDragStart;
}

void URenderAndHudTestTool::OnClickDrag(const FInputDeviceRay& DragPos)
{
	CurrentDragEnd = DragPos.WorldRay.Origin + DragPos.WorldRay.Direction * 1000.0f;
	// Drag preview line will be drawn in Render()
}

void URenderAndHudTestTool::OnClickRelease(const FInputDeviceRay& ReleasePos)
{
	bIsDragging = false;
	CurrentDragEnd = ReleasePos.WorldRay.Origin + ReleasePos.WorldRay.Direction * 1000.0f;

	// Create permanent line from drag
	FLinearColor RandomColor = FLinearColor::MakeRandomColor();
	AddTestRenderLine(CurrentDragStart, CurrentDragEnd, RandomColor, 3.0f);

	// Add text label at midpoint
	FVector MidPoint = (CurrentDragStart + CurrentDragEnd) * 0.5f;
	FString Label = FString::Printf(TEXT("Line %d"), RenderLines.Num());
	AddTestHudText(MidPoint, Label, RandomColor);

	UE_LOG(LogTemp, Log, TEXT("RenderAndHudTestTool::OnClickRelease - Created line from %s to %s"),
		*CurrentDragStart.ToString(), *CurrentDragEnd.ToString());

	GetToolManager()->EndUndoTransaction();
}