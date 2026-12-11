// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Modules/ModuleManager.h"


/**
 * The public interface to this TurboTwin module.
 */
class FTurboTwinModule : public IModuleInterface
{

public:

	/** IModuleInterface implementation */
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;

private:
	FDelegateHandle PostEngineInitHandle;
};
