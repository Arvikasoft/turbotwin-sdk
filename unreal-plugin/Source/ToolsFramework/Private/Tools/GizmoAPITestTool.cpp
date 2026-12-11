// Copyright 2026 Arvikasoft.

#include "Tools/GizmoAPITestTool.h"
#include "Engine/Engine.h"
#include "ToolContextInterfaces.h"
#include "InteractiveToolManager.h"
#include "BaseBehaviors/ClickDragBehavior.h"
#include "Engine/World.h"

void UGizmoAPITestTool::Setup()
{
	Super::Setup();

	UE_LOG(LogTemp, Warning, TEXT("GizmoAPITestTool::Setup() - Initializing Gizmo API test tool"));

	// Add click behavior to create gizmos at clicked locations
	UClickDragInputBehavior* ClickBehavior = NewObject<UClickDragInputBehavior>();
	ClickBehavior->Initialize(this);
	ClickBehavior->SetDefaultPriority(FInputCapturePriority(FInputCapturePriority::DEFAULT_TOOL_PRIORITY));
	AddInputBehavior(ClickBehavior);

	// Create a default gizmo at origin to demonstrate API
	CreateTestGizmo(FVector(0, 0, 100), TEXT("DefaultGizmo"));

	UE_LOG(LogTemp, Warning, TEXT("GizmoAPITestTool::Setup() - Setup complete"));
}

void UGizmoAPITestTool::CreateTestGizmo(FVector Location, FString GizmoName)
{
	if (ActiveGizmoNames.Contains(GizmoName))
	{
		UE_LOG(LogTemp, Warning, TEXT("GizmoAPITestTool::CreateTestGizmo - Gizmo '%s' already exists"), *GizmoName);
		return;
	}

	// Configure gizmo options
	FScriptableToolGizmoOptions GizmoOptions;
	GizmoOptions.GizmoMode = EScriptableToolGizmoMode::Combined;
	GizmoOptions.CoordSystem = EScriptableToolGizmoCoordinateSystem::World;
	GizmoOptions.bSnapTranslation = true;
	GizmoOptions.bSnapRotation = true;
	GizmoOptions.bRepositionable = false;
	GizmoOptions.bAllowNegativeScaling = true;

	// Create transform at specified location
	FTransform InitialTransform = FTransform(FRotator::ZeroRotator, Location, FVector(1.0f));

	// Create the gizmo using Scriptable Tools API
	EToolsFrameworkOutcomePins Outcome;
	CreateTRSGizmo(GizmoName, InitialTransform, GizmoOptions, Outcome);

	if (Outcome == EToolsFrameworkOutcomePins::Success)
	{
		ActiveGizmoNames.Add(GizmoName);
		GizmoVisibilityState.Add(GizmoName, true);

		UE_LOG(LogTemp, Warning, TEXT("GizmoAPITestTool::CreateTestGizmo - Created gizmo '%s' at %s (Total: %d)"),
			*GizmoName, *Location.ToString(), ActiveGizmoNames.Num());

		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 3.0f, FColor::Green,
				FString::Printf(TEXT("Created Gizmo '%s' at %s"), *GizmoName, *Location.ToString()));
		}
	}
	else
	{
		UE_LOG(LogTemp, Error, TEXT("GizmoAPITestTool::CreateTestGizmo - Failed to create gizmo '%s'"), *GizmoName);
	}
}

void UGizmoAPITestTool::DestroyTestGizmo(FString GizmoName)
{
	if (!ActiveGizmoNames.Contains(GizmoName))
	{
		UE_LOG(LogTemp, Warning, TEXT("GizmoAPITestTool::DestroyTestGizmo - Gizmo '%s' not found"), *GizmoName);
		return;
	}

	EToolsFrameworkOutcomePins Outcome;
	DestroyTRSGizmo(GizmoName, Outcome);

	if (Outcome == EToolsFrameworkOutcomePins::Success)
	{
		ActiveGizmoNames.Remove(GizmoName);
		GizmoVisibilityState.Remove(GizmoName);

		UE_LOG(LogTemp, Warning, TEXT("GizmoAPITestTool::DestroyTestGizmo - Destroyed gizmo '%s' (Remaining: %d)"),
			*GizmoName, ActiveGizmoNames.Num());

		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 3.0f, FColor::Red,
				FString::Printf(TEXT("Destroyed Gizmo '%s'"), *GizmoName));
		}
	}
	else
	{
		UE_LOG(LogTemp, Error, TEXT("GizmoAPITestTool::DestroyTestGizmo - Failed to destroy gizmo '%s'"), *GizmoName);
	}
}

void UGizmoAPITestTool::ToggleGizmoVisibility(FString GizmoName)
{
	if (!ActiveGizmoNames.Contains(GizmoName))
	{
		UE_LOG(LogTemp, Warning, TEXT("GizmoAPITestTool::ToggleGizmoVisibility - Gizmo '%s' not found"), *GizmoName);
		return;
	}

	bool* CurrentVisibility = GizmoVisibilityState.Find(GizmoName);
	bool NewVisibility = CurrentVisibility ? !(*CurrentVisibility) : false;

	SetGizmoVisible(GizmoName, NewVisibility);
	GizmoVisibilityState.Add(GizmoName, NewVisibility);

	UE_LOG(LogTemp, Warning, TEXT("GizmoAPITestTool::ToggleGizmoVisibility - Set gizmo '%s' visibility to %s"),
		*GizmoName, NewVisibility ? TEXT("Visible") : TEXT("Hidden"));

	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 2.0f, NewVisibility ? FColor::Green : FColor::Yellow,
			FString::Printf(TEXT("Gizmo '%s' %s"), *GizmoName, NewVisibility ? TEXT("Shown") : TEXT("Hidden")));
	}
}

void UGizmoAPITestTool::MoveGizmoToOrigin(FString GizmoName)
{
	if (!ActiveGizmoNames.Contains(GizmoName))
	{
		UE_LOG(LogTemp, Warning, TEXT("GizmoAPITestTool::MoveGizmoToOrigin - Gizmo '%s' not found"), *GizmoName);
		return;
	}

	FTransform OriginTransform = FTransform(FRotator::ZeroRotator, FVector(0, 0, 100), FVector(1.0f));
	SetGizmoTransform(GizmoName, OriginTransform, true); // true = undoable

	UE_LOG(LogTemp, Warning, TEXT("GizmoAPITestTool::MoveGizmoToOrigin - Moved gizmo '%s' to origin"), *GizmoName);

	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 2.0f, FColor::Cyan,
			FString::Printf(TEXT("Moved Gizmo '%s' to Origin"), *GizmoName));
	}
}

FTransform UGizmoAPITestTool::GetTestGizmoTransform(FString GizmoName)
{
	if (!ActiveGizmoNames.Contains(GizmoName))
	{
		UE_LOG(LogTemp, Warning, TEXT("GizmoAPITestTool::GetTestGizmoTransform - Gizmo '%s' not found"), *GizmoName);
		return FTransform::Identity;
	}

	FTransform CurrentTransform = GetGizmoTransform(GizmoName);

	UE_LOG(LogTemp, Log, TEXT("GizmoAPITestTool::GetTestGizmoTransform - Gizmo '%s' transform: %s"),
		*GizmoName, *CurrentTransform.ToString());

	return CurrentTransform;
}

FInputRayHit UGizmoAPITestTool::CanBeginClickDragSequence(const FInputDeviceRay& PressPos)
{
	return FInputRayHit(0.0f);
}

void UGizmoAPITestTool::OnClickPress(const FInputDeviceRay& PressPos)
{
	//GetToolManager()->BeginUndoTransaction(NSLOCTEXT("GizmoAPITestTool", "CreateGizmo", "Create Test Gizmo"));

	// Project the click ray to find world position
	FVector WorldPos = PressPos.WorldRay.Origin + PressPos.WorldRay.Direction * 1000.0f;

	// Create a gizmo at the clicked location
	FString NewGizmoName = FString::Printf(TEXT("Gizmo_%d"), GizmoCounter++);
	CreateTestGizmo(WorldPos, NewGizmoName);

	//GetToolManager()->EndUndoTransaction();
}
