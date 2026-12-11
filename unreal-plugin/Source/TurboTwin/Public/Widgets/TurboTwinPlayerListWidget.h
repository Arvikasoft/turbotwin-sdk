// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Components/Widget.h"
#include "TurboTwinPlayerListWidget.generated.h"

class SVerticalBox;
class USTDBMultiplayerSubsystem;

/**
 * @brief The people in the current multiplayer room: you, then the others by name,
 * each with their avatar colour.
 *
 * Reads USTDBMultiplayerSubsystem and rebuilds on OnRemotePlayerListChanged. Collapsed
 * until presence is ready. Like UTurboTwinConnectionStatusWidget it has no placement
 * opinion: whoever creates it decides where it goes.
 */
UCLASS(BlueprintType)
class TURBOTWIN_API UTurboTwinPlayerListWidget : public UWidget
{
	GENERATED_BODY()

public:
	//~ Begin UWidget Interface
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;
	//~ End UWidget Interface

private:
	UFUNCTION()
	void HandlePlayersChanged();

	UFUNCTION()
	void HandlePresenceReady(int64 PresenceId);

	static USTDBMultiplayerSubsystem* GetMultiplayer();

	void RebuildRows();

	TSharedPtr<SVerticalBox> Rows;
};
