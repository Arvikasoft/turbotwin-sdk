// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Modules/ModuleManager.h"

/**
 * Editor-only module for ToolsFramework
 * Contains editor mode and other editor-specific functionality
 */
class FToolsFrameworkEditorModule : public IModuleInterface
{
public:
	/** IModuleInterface implementation */
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;
};
