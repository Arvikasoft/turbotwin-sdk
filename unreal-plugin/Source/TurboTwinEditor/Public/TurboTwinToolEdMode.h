// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "ToolsFrameworkEdMode.h"
#include "TurboTwinToolEdMode.generated.h"

/**
 * TurboTwin-specific EdMode that extends ToolsFrameworkEdMode
 *
 * Automatically starts TwinInteractionTool when the mode enters.
 * This keeps the base ToolsFrameworkEdMode generic while adding
 * project-specific tool initialization logic.
 */
UCLASS(Transient)
class TURBOTWINEDITOR_API UTurboTwinToolEdMode : public UToolsFrameworkEdMode
{
	GENERATED_BODY()

public:
	// New mode ID for TurboTwin
	const static FEditorModeID EM_TurboTwinToolMode;

	UTurboTwinToolEdMode();

	// Override Enter to start TwinInteractionTool
	virtual void Enter() override;

	// Exit is inherited from base class (already cancels tools)
};
