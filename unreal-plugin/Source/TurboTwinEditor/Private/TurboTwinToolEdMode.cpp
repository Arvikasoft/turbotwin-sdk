// Copyright 2026 Arvikasoft.

#include "TurboTwinToolEdMode.h"
#include "TurboTwinToolsFrameworkSubsystem.h"
#include "Tools/TwinInteractionTool.h"

// Define the mode ID
const FEditorModeID UTurboTwinToolEdMode::EM_TurboTwinToolMode(TEXT("EM_TurboTwinToolMode"));

UTurboTwinToolEdMode::UTurboTwinToolEdMode()
{
	// Set mode info
	Info = FEditorModeInfo(
		EM_TurboTwinToolMode,
		NSLOCTEXT("TurboTwinToolEdMode", "DisplayName", "TurboTwinTool"),
		FSlateIcon(),
		true,  // Visible in toolbar
		1000   // High priority
	);
}

void UTurboTwinToolEdMode::Enter()
{
	UE_LOG(LogTemp, Log, TEXT("TurboTwinToolEdMode::Enter()"));

	// Call parent Enter() to set up context objects, viewport widgets, etc.
	Super::Enter();

	// Get the TurboTwin subsystem
	UTurboTwinToolsFrameworkSubsystem* TurboTwinSubsystem =
		Cast<UTurboTwinToolsFrameworkSubsystem>(GetToolsFrameworkSubsystem());

	if (!TurboTwinSubsystem)
	{
		UE_LOG(LogTemp, Warning, TEXT("TurboTwinToolEdMode: Failed to get TurboTwinToolsFrameworkSubsystem"));
		return;
	}

	// TODO: Register the programmatic version if we have not already combined both the tools classes into one class.
	// Register and start the C++ TwinInteractionTool as the main tool
	TurboTwinSubsystem->RegisterAndStartMainToolScriptable(
		UTwinInteractionTool::StaticClass(),
		TEXT("TwinInteractionTool")
	);

	UE_LOG(LogTemp, Log, TEXT("TurboTwinToolEdMode: Started TwinInteractionTool"));
}