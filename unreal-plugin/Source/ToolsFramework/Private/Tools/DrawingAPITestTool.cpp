// Copyright 2026 Arvikasoft.

#include "Tools/DrawingAPITestTool.h"
#include "Engine/Engine.h"
#include "ToolContextInterfaces.h"
#include "InteractiveToolManager.h"
#include "ToolBuilderUtil.h"
#include "BaseBehaviors/ClickDragBehavior.h"
#include "Engine/World.h"
#include "Drawing/ScriptableToolPointSet.h"
#include "Drawing/ScriptableToolLineSet.h"
#include "Drawing/ScriptableToolPoint.h"
#include "Drawing/ScriptableToolLine.h"

// Note: Tool building is now handled by URuntimeScriptableToolBuilder

void UDrawingAPITestTool::Setup()
{
	Super::Setup();

	UE_LOG(LogTemp, Warning, TEXT("DrawingAPITestTool::Setup() - Initializing Drawing API test tool"));

	// Add click behavior to capture mouse clicks for adding test points
	UClickDragInputBehavior* ClickBehavior = NewObject<UClickDragInputBehavior>();
	ClickBehavior->Initialize(this);
	ClickBehavior->SetDefaultPriority(FInputCapturePriority(FInputCapturePriority::DEFAULT_TOOL_PRIORITY));
	AddInputBehavior(ClickBehavior);

	// Initialize Drawing API objects using AddPointSet and AddLineSet
	PointSetComponent = AddPointSet();
	LineSetComponent = AddLineSet();

	if (PointSetComponent)
	{
		UE_LOG(LogTemp, Warning, TEXT("DrawingAPITestTool::Setup() - Successfully created PointSet component"));
	}
	else
	{
		UE_LOG(LogTemp, Error, TEXT("DrawingAPITestTool::Setup() - Failed to create PointSet component"));
	}

	if (LineSetComponent)
	{
		UE_LOG(LogTemp, Warning, TEXT("DrawingAPITestTool::Setup() - Successfully created LineSet component"));
	}
	else
	{
		UE_LOG(LogTemp, Error, TEXT("DrawingAPITestTool::Setup() - Failed to create LineSet component"));
	}

	// Clear any existing data
	TestPoints.Empty();
	TestLines.Empty();

	// Add some default test points to demonstrate the system
	AddTestPoint(FVector(0, 0, 100), FLinearColor::Red);
	AddTestPoint(FVector(100, 0, 100), FLinearColor::Green);
	AddTestPoint(FVector(0, 100, 100), FLinearColor::Blue);

	// Add some default test lines
	AddTestLine(FVector(0, 0, 100), FVector(100, 0, 100), FLinearColor::Yellow);
	AddTestLine(FVector(100, 0, 100), FVector(0, 100, 100), FLinearColor(0.0f, 1.0f, 1.0f, 1.0f)); // Cyan
	AddTestLine(FVector(0, 100, 100), FVector(0, 0, 100), FLinearColor(1.0f, 0.0f, 1.0f, 1.0f)); // Magenta

	bIsDrawingAPIActive = true;

	UE_LOG(LogTemp, Warning, TEXT("DrawingAPITestTool::Setup() - Setup complete with %d points and %d lines"),
		TestPoints.Num(), TestLines.Num());
}


void UDrawingAPITestTool::AddTestPoint(FVector Location, FLinearColor Color)
{
	FTestPoint NewPoint(Location, Color);
	TestPoints.Add(NewPoint);

	// Use Drawing API to actually render the point
	if (PointSetComponent)
	{
		// Add a new point to the Drawing API point set
		UScriptableToolPoint* NewScriptablePoint = PointSetComponent->AddPoint();
		if (NewScriptablePoint)
		{
			NewScriptablePoint->SetPointPosition(Location);
			NewScriptablePoint->SetPointColor(FColor(Color.R * 255, Color.G * 255, Color.B * 255, Color.A * 255));
			NewScriptablePoint->SetPointSize(NewPoint.Size);

			UE_LOG(LogTemp, Warning, TEXT("DrawingAPITestTool::AddTestPoint - Added point to Drawing API at %s (Total: %d)"),
				*Location.ToString(), TestPoints.Num());
		}
		else
		{
			UE_LOG(LogTemp, Error, TEXT("DrawingAPITestTool::AddTestPoint - Failed to create ScriptableToolPoint"));
		}
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("DrawingAPITestTool::AddTestPoint - No PointSetComponent available, point added to data only"));
	}

	// Show notification
	if (GEngine)
	{
		FString Message = FString::Printf(TEXT("Added Point %d: %s"),
			TestPoints.Num() - 1, *Location.ToString());
		GEngine->AddOnScreenDebugMessage(-1, 2.0f, FColor::Green, Message);
	}
}

void UDrawingAPITestTool::AddTestLine(FVector Start, FVector End, FLinearColor Color)
{
	FTestLine NewLine(Start, End, Color);
	TestLines.Add(NewLine);

	// Use Drawing API to actually render the line
	if (LineSetComponent)
	{
		// Add a new line to the Drawing API line set
		UScriptableToolLine* NewScriptableLine = LineSetComponent->AddLine();
		if (NewScriptableLine)
		{
			NewScriptableLine->SetLineEndPoints(Start, End);
			NewScriptableLine->SetLineColor(FColor(Color.R * 255, Color.G * 255, Color.B * 255, Color.A * 255));
			NewScriptableLine->SetLineThickness(NewLine.Thickness);

			UE_LOG(LogTemp, Warning, TEXT("DrawingAPITestTool::AddTestLine - Added line to Drawing API from %s to %s (Total: %d)"),
				*Start.ToString(), *End.ToString(), TestLines.Num());
		}
		else
		{
			UE_LOG(LogTemp, Error, TEXT("DrawingAPITestTool::AddTestLine - Failed to create ScriptableToolLine"));
		}
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("DrawingAPITestTool::AddTestLine - No LineSetComponent available, line added to data only"));
	}

	// Show notification
	if (GEngine)
	{
		FString Message = FString::Printf(TEXT("Added Line %d: %s -> %s"),
			TestLines.Num() - 1, *Start.ToString(), *End.ToString());
		GEngine->AddOnScreenDebugMessage(-1, 2.0f, FColor::Blue, Message);
	}
}

void UDrawingAPITestTool::ClearAllPoints()
{
	int32 PreviousCount = TestPoints.Num();
	TestPoints.Empty();

	// Clear points from Drawing API
	if (PointSetComponent)
	{
		PointSetComponent->RemoveAllPoints();
		UE_LOG(LogTemp, Warning, TEXT("DrawingAPITestTool::ClearAllPoints - Cleared %d points from Drawing API"), PreviousCount);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("DrawingAPITestTool::ClearAllPoints - Cleared %d points from data only"), PreviousCount);
	}

	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 2.0f, FColor::Red,
			FString::Printf(TEXT("Cleared %d points"), PreviousCount));
	}
}

void UDrawingAPITestTool::ClearAllLines()
{
	int32 PreviousCount = TestLines.Num();
	TestLines.Empty();

	// Clear lines from Drawing API
	if (LineSetComponent)
	{
		LineSetComponent->RemoveAllLines();
		UE_LOG(LogTemp, Warning, TEXT("DrawingAPITestTool::ClearAllLines - Cleared %d lines from Drawing API"), PreviousCount);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("DrawingAPITestTool::ClearAllLines - Cleared %d lines from data only"), PreviousCount);
	}

	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 2.0f, FColor::Red,
			FString::Printf(TEXT("Cleared %d lines"), PreviousCount));
	}
}

bool UDrawingAPITestTool::IsRenderingActive() const
{
	return bIsDrawingAPIActive && (PointSetComponent != nullptr || LineSetComponent != nullptr);
}

FInputRayHit UDrawingAPITestTool::CanBeginClickDragSequence(const FInputDeviceRay& PressPos)
{
	return FInputRayHit(0.0f);
}

void UDrawingAPITestTool::OnClickPress(const FInputDeviceRay& PressPos)
{
	GetToolManager()->BeginUndoTransaction(NSLOCTEXT("DrawingAPITestTool", "AddTestLineTransaction", "Add Test Line"));

	// Project the click ray to find world position
	FVector WorldPos = PressPos.WorldRay.Origin + PressPos.WorldRay.Direction * 1000.0f;

	// Add some variation to make it more interesting
	WorldPos += FVector(FMath::RandRange(-25.0f, 25.0f), FMath::RandRange(-25.0f, 25.0f), 0);

	// Randomly choose a color
	FLinearColor RandomColor = FLinearColor::MakeRandomColor();

	// Add the point
	AddTestPoint(WorldPos, RandomColor);

	// If we have more than one point, add a line to the previous point
	if (TestPoints.Num() > 1)
	{
		const FTestPoint& PreviousPoint = TestPoints[TestPoints.Num() - 2];
		AddTestLine(PreviousPoint.Location, WorldPos, FLinearColor::White);
	}

	GetToolManager()->EndUndoTransaction();
}