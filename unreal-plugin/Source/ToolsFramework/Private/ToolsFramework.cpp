// Copyright 2026 Arvikasoft.

#include "ToolsFramework.h"

DEFINE_LOG_CATEGORY(ToolsFramework);

#define LOCTEXT_NAMESPACE "FToolsFramework"

void FToolsFramework::StartupModule()
{
	UE_LOG(LogTemp, Warning, TEXT("[ToolsFramework] Module startup - ToolsFramework module has been loaded"));

	// ToolsFramework stays generic - no default mode setting
	// Subclasses (like UTurboTwinToolEdMode) will set themselves as default
}

void FToolsFramework::ShutdownModule()
{
	UE_LOG(LogTemp, Warning, TEXT("[ToolsFramework] Module shutdown - ToolsFramework module has been unloaded"));

	// NOTE: Don't try to restore default mode here - the Level Editor has already shut down
	// The default mode will automatically be restored on next Editor startup
}

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FToolsFramework, ToolsFramework)