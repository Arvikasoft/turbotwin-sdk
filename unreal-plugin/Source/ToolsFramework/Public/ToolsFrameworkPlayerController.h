// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "ToolsFrameworkPlayerController.generated.h"

/**
 * UToolsFrameworkPlayerController - A PlayerController that integrates with the Interactive Tools Framework
 *
 * This controller blocks camera rotation input when the Tools Framework is actively capturing
 * mouse input (e.g., when dragging a gizmo or using a tool behavior), while still allowing
 * keyboard movement (WASD) and other inputs. Not while the right mouse button is held: it
 * turns the camera, even when a tool captures it for a right-click.
 *
 * Usage:
 * - Set this as your default PlayerController in Project Settings
 * - Or spawn it programmatically for specific game modes
 */
UCLASS()
class TOOLSFRAMEWORK_API AToolsFrameworkPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AToolsFrameworkPlayerController();

	/**
	 * Override to check if tools are capturing mouse before processing camera rotation.
	 * Allows keyboard movement (WASD) to continue even when tools are active.
	 */
	virtual void ProcessPlayerInput(const float DeltaTime, const bool bGamePaused) override;

protected:
	virtual void OnPossess(APawn* aPawn) override;

protected:
	/** Cached look sensitivity values to restore after blocking */
	float CachedYawScale;
	float CachedPitchScale;
	float CachedRollScale;
};
