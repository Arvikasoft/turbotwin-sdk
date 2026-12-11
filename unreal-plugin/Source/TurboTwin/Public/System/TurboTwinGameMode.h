// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameMode.h"
#include "TurboTwinGameMode.generated.h"

class UTurboTwinSubsystem;
class UWidget;

/**
 * Minimal game mode for TurboTwin application.
 * Only shows the login dialog on BeginPlay for development purposes.
 * All session management is handled by UTurboTwinSubsystem.
 */
UCLASS()
class TURBOTWIN_API ATurboTwinGameMode : public AGameMode
{
	GENERATED_BODY()

public:
	  ATurboTwinGameMode();
public:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

protected:
	/** Adds the live-session strip, with the player list under it, to the upper-left of the viewport. */
	void ShowConnectionStatus();

private:
	/** Reference to the spawned login widget. */
	UPROPERTY()
	TObjectPtr<UWidget> LoginWidget;

	/** Upper-left "session | role | Disconnect" strip. Shows itself once a session is live. */
	UPROPERTY()
	TObjectPtr<UWidget> ConnectionStatusWidget;

	/** Who is in the current multiplayer room, stacked under the strip. */
	UPROPERTY()
	TObjectPtr<UWidget> PlayerListWidget;

	/** The aligned overlay actually handed to the viewport, kept so EndPlay can remove it. */
	TSharedPtr<SWidget> ConnectionStatusContainer;
};
