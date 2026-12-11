// Copyright 2026 Arvikasoft.

#include "ToolsFrameworkPlayerController.h"
#include "ToolsFrameworkSubsystem.h"
#include "Engine/World.h"

AToolsFrameworkPlayerController::AToolsFrameworkPlayerController()
{
	// Cache default sensitivity values
	CachedYawScale = 2.5f;
	CachedPitchScale = -2.5f;
	CachedRollScale = 0.0f;
}

void AToolsFrameworkPlayerController::ProcessPlayerInput(const float DeltaTime, const bool bGamePaused)
{
	// Check if Interactive Tools Framework is capturing mouse input
	UToolsFrameworkSubsystem* ToolsSystem = UToolsFrameworkSubsystem::GetForWorld(GetWorld());

	// The right button is left to the camera: it turns the camera, and a tool that listens to it
	// (a right-click on a twin) tells a click from a drag by itself. Holding the mouse for that
	// click must not stop the turning.
	if (ToolsSystem && ToolsSystem->IsCapturingMouse() && !IsInputKeyDown(EKeys::RightMouseButton))
	{
		// Tool is actively capturing mouse (e.g., dragging a gizmo)
		// Block camera rotation input, but allow keyboard movement (WASD)

		// Temporarily disable look input by zeroing the scales
		float OriginalYawScale = InputYawScale_DEPRECATED;
		float OriginalPitchScale = InputPitchScale_DEPRECATED;
		float OriginalRollScale = InputRollScale_DEPRECATED;

		InputYawScale_DEPRECATED = 0.0f;
		InputPitchScale_DEPRECATED = 0.0f;
		InputRollScale_DEPRECATED = 0.0f;

		// Process all other input (movement, actions, etc.)
		Super::ProcessPlayerInput(DeltaTime, bGamePaused);

		// Restore scales for next frame
		InputYawScale_DEPRECATED = OriginalYawScale;
		InputPitchScale_DEPRECATED = OriginalPitchScale;
		InputRollScale_DEPRECATED = OriginalRollScale;
	}
	else
	{
		// No tool is capturing - normal input processing
		Super::ProcessPlayerInput(DeltaTime, bGamePaused);
	}
}

void AToolsFrameworkPlayerController::OnPossess(APawn* aPawn)
{
	Super::OnPossess(aPawn);

	bShowMouseCursor = true;
}
