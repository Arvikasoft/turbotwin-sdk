// Copyright 2026 Arvikasoft.

#include "Tools/TriangleSetTestTool.h"
#include "Engine/Engine.h"
#include "ToolContextInterfaces.h"
#include "InteractiveToolManager.h"
#include "BaseBehaviors/ClickDragBehavior.h"
#include "Engine/World.h"
#include "Drawing/ScriptableToolTriangleSet.h"
#include "Drawing/ScriptableToolTriangle.h"

void UTriangleSetTestTool::Setup()
{
	Super::Setup();

	UE_LOG(LogTemp, Warning, TEXT("TriangleSetTestTool::Setup() - Initializing TriangleSet API test tool"));

	// Add click behavior to create triangles at clicked locations
	UClickDragInputBehavior* ClickBehavior = NewObject<UClickDragInputBehavior>();
	ClickBehavior->Initialize(this);
	ClickBehavior->SetDefaultPriority(FInputCapturePriority(FInputCapturePriority::DEFAULT_TOOL_PRIORITY));
	AddInputBehavior(ClickBehavior);

	// Initialize TriangleSet using AddTriangleSet
	TriangleSetComponent = AddTriangleSet();

	if (TriangleSetComponent)
	{
		UE_LOG(LogTemp, Warning, TEXT("TriangleSetTestTool::Setup() - Successfully created TriangleSet component"));
	}
	else
	{
		UE_LOG(LogTemp, Error, TEXT("TriangleSetTestTool::Setup() - Failed to create TriangleSet component"));
	}

	// Create some default test geometry
	CreateTestMesh();

	UE_LOG(LogTemp, Warning, TEXT("TriangleSetTestTool::Setup() - Setup complete"));

	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 5.0f, FColor::Green,
			TEXT("TriangleSet Test Tool Activated! Click to add triangles."));
	}
}

void UTriangleSetTestTool::AddTestTriangle(FVector V1, FVector V2, FVector V3, FLinearColor Color)
{
	if (!TriangleSetComponent)
	{
		UE_LOG(LogTemp, Error, TEXT("TriangleSetTestTool::AddTestTriangle - No TriangleSet component"));
		return;
	}

	// Add a new triangle to the set
	UScriptableToolTriangle* NewTriangle = TriangleSetComponent->AddTriangle();
	if (NewTriangle)
	{
		// Set triangle vertices
		NewTriangle->SetTrianglePoints(V1, V2, V3);

		// Set triangle color
		FColor TriangleColor = FColor(Color.R * 255, Color.G * 255, Color.B * 255, Color.A * 255);
		NewTriangle->SetTriangleColors(TriangleColor, TriangleColor, TriangleColor);

		// Calculate and set normals
		FVector Edge1 = V2 - V1;
		FVector Edge2 = V3 - V1;
		FVector Normal = FVector::CrossProduct(Edge1, Edge2).GetSafeNormal();
		NewTriangle->SetTriangleNormals(Normal, Normal, Normal);

		TriangleCount++;

		UE_LOG(LogTemp, Log, TEXT("TriangleSetTestTool::AddTestTriangle - Added triangle #%d (V1:%s V2:%s V3:%s)"),
			TriangleCount, *V1.ToString(), *V2.ToString(), *V3.ToString());

		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 2.0f, FColor(TriangleColor),
				FString::Printf(TEXT("Added Triangle #%d"), TriangleCount));
		}
	}
	else
	{
		UE_LOG(LogTemp, Error, TEXT("TriangleSetTestTool::AddTestTriangle - Failed to create triangle"));
	}
}

void UTriangleSetTestTool::AddTestQuad(FVector Center, float Size, FLinearColor Color)
{
	if (!TriangleSetComponent)
	{
		UE_LOG(LogTemp, Error, TEXT("TriangleSetTestTool::AddTestQuad - No TriangleSet component"));
		return;
	}

	// Add a new quad to the set
	UScriptableToolQuad* NewQuad = TriangleSetComponent->AddQuad();
	if (NewQuad)
	{
		// Create quad vertices (a square centered at Center)
		float HalfSize = Size * 0.5f;
		FVector A = Center + FVector(-HalfSize, -HalfSize, 0);
		FVector B = Center + FVector(HalfSize, -HalfSize, 0);
		FVector C = Center + FVector(HalfSize, HalfSize, 0);
		FVector D = Center + FVector(-HalfSize, HalfSize, 0);

		NewQuad->SetQuadPoints(A, B, C, D);

		// Set quad color
		FColor QuadColor = FColor(Color.R * 255, Color.G * 255, Color.B * 255, Color.A * 255);
		NewQuad->SetQuadColors(QuadColor, QuadColor, QuadColor, QuadColor);

		// Set up normal (facing up)
		FVector Normal = FVector::UpVector;
		NewQuad->SetQuadNormals(Normal, Normal, Normal, Normal);

		// Set UVs
		NewQuad->SetQuadUVs(FVector2D(0, 0), FVector2D(1, 0), FVector2D(1, 1), FVector2D(0, 1));

		TriangleCount += 2; // A quad is 2 triangles

		UE_LOG(LogTemp, Log, TEXT("TriangleSetTestTool::AddTestQuad - Added quad at %s (size:%.1f)"),
			*Center.ToString(), Size);

		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 2.0f, FColor(QuadColor),
				FString::Printf(TEXT("Added Quad at %s"), *Center.ToString()));
		}
	}
	else
	{
		UE_LOG(LogTemp, Error, TEXT("TriangleSetTestTool::AddTestQuad - Failed to create quad"));
	}
}

void UTriangleSetTestTool::CreateTestMesh()
{
	// Create a pyramid shape as test geometry
	FVector Apex(0, 0, 200);
	FVector Base1(-100, -100, 100);
	FVector Base2(100, -100, 100);
	FVector Base3(100, 100, 100);
	FVector Base4(-100, 100, 100);

	// Add 4 triangular faces
	AddTestTriangle(Apex, Base1, Base2, FLinearColor::Red);
	AddTestTriangle(Apex, Base2, Base3, FLinearColor::Green);
	AddTestTriangle(Apex, Base3, Base4, FLinearColor::Blue);
	AddTestTriangle(Apex, Base4, Base1, FLinearColor::Yellow);

	// Add base quad
	AddTestQuad(FVector(0, 0, 100), 200.0f, FLinearColor(1.0f, 0.5f, 0.0f, 1.0f)); // Orange

	UE_LOG(LogTemp, Warning, TEXT("TriangleSetTestTool::CreateTestMesh - Created test pyramid with %d triangles"),
		TriangleCount);
}

void UTriangleSetTestTool::ClearAllTriangles()
{
	if (!TriangleSetComponent)
	{
		UE_LOG(LogTemp, Warning, TEXT("TriangleSetTestTool::ClearAllTriangles - No TriangleSet component"));
		return;
	}

	int32 PreviousCount = TriangleCount;
	TriangleSetComponent->RemoveAllFaces();
	TriangleCount = 0;

	UE_LOG(LogTemp, Warning, TEXT("TriangleSetTestTool::ClearAllTriangles - Cleared %d triangles"), PreviousCount);

	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 2.0f, FColor::Red,
			FString::Printf(TEXT("Cleared %d triangles"), PreviousCount));
	}
}

FInputRayHit UTriangleSetTestTool::CanBeginClickDragSequence(const FInputDeviceRay& PressPos)
{
	return FInputRayHit(0.0f);
}

void UTriangleSetTestTool::OnClickPress(const FInputDeviceRay& PressPos)
{
	GetToolManager()->BeginUndoTransaction(NSLOCTEXT("TriangleSetTestTool", "AddTriangle", "Add Test Triangle"));

	// Project the click ray to find world position
	FVector WorldPos = PressPos.WorldRay.Origin + PressPos.WorldRay.Direction * 1000.0f;

	// Create a random triangle around the clicked point
	float TriSize = 50.0f;
	FVector V1 = WorldPos + FVector(0, 0, TriSize);
	FVector V2 = WorldPos + FVector(TriSize * 0.866f, -TriSize * 0.5f, 0);
	FVector V3 = WorldPos + FVector(-TriSize * 0.866f, -TriSize * 0.5f, 0);

	// Random color
	FLinearColor RandomColor = FLinearColor::MakeRandomColor();

	AddTestTriangle(V1, V2, V3, RandomColor);

	GetToolManager()->EndUndoTransaction();
}
