// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "ModuleBindings/Types/TmpPlayerCommandEventType.g.h"
#include "PlayerCommandDispatcher.generated.h"

class USTDBMultiplayerSubsystem;

/**
 * @brief World subsystem that dispatches player command events to highlight and camera systems.
 *
 * Listens to USTDBMultiplayerSubsystem::OnPlayerCommandReceived and routes commands
 * to UTwinHighlightSubsystem (HighlightTwin, HighlightGeo), ATurboTwinCameraController
 * (FlyToTwin, FlyToLocation) and UTurboTwinEffectSubsystem (PlayEffect).
 */
UCLASS()
class TURBOTWIN_API UPlayerCommandDispatcher : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override { return true; }

private:
	UFUNCTION()
	void HandlePlayerCommand(const FTmpPlayerCommandEventType& Cmd);

	UFUNCTION()
	void HandlePresenceReady(int64 InPresenceId);

	/** Stops everything the left session's commands started (camera, highlights, transparency). */
	UFUNCTION()
	void HandleSessionLeft();

	bool bBound = false;

	/** Highlight handles and faded twins created by commands, released on session leave. */
	TArray<int32> CommandHighlightHandles;
	TSet<FString> CommandTransparentTwins;
};
