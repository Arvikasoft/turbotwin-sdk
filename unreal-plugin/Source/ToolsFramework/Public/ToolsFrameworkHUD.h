// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "ToolsFrameworkHUD.generated.h"

class UToolsFrameworkSubsystem;

/**
 * Custom HUD class for ToolsFramework that enables DrawHUD() calls on active tools in runtime.
 *
 * This HUD acts as a bridge between the engine's HUD rendering pipeline and the ToolsFramework,
 * allowing ScriptableTools to render HUD elements in runtime (non-editor) contexts.
 *
 * Usage:
 * - Set this as your GameMode's HUD class
 * - Or implement the same code in DrawHUD of any HUD that you'll be using like we did with TurboTwinHUd in TurboTwin project.
 * - Or spawn and assign it to PlayerController->MyHUD
 */
UCLASS()
class TOOLSFRAMEWORK_API AToolsFrameworkHUD : public AHUD
{
	GENERATED_BODY()

public:
	AToolsFrameworkHUD();

	//~ Begin AHUD Interface
	virtual void DrawHUD() override;
	//~ End AHUD Interface

protected:
	/** Cached reference to ToolsFramework subsystem */
	UPROPERTY(Transient)
	TObjectPtr<UToolsFrameworkSubsystem> ToolsSubsystem;

	/** Initialize subsystem reference if needed */
	void EnsureSubsystemReference();
};
