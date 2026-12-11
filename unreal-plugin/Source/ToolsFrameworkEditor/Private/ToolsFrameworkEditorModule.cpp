// Copyright 2026 Arvikasoft.

#include "ToolsFrameworkEditorModule.h"
#include "Modules/ModuleManager.h"

#define LOCTEXT_NAMESPACE "FToolsFrameworkEditorModule"

void FToolsFrameworkEditorModule::StartupModule()
{
	// This code will execute after your module is loaded into memory; the exact timing is specified in the .uproject file per-module
	UE_LOG(LogTemp, Log, TEXT("ToolsFrameworkEditor module started"));
}

void FToolsFrameworkEditorModule::ShutdownModule()
{
	// This function may be called during shutdown to clean up your module.  For modules that support dynamic reloading,
	// we call this function before unloading the module.
	UE_LOG(LogTemp, Log, TEXT("ToolsFrameworkEditor module shutdown"));
}

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FToolsFrameworkEditorModule, ToolsFrameworkEditor)
