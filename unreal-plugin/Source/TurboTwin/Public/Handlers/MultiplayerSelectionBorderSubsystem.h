// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "UI/Widgets/DefaultIconWidget.h"
#include "MultiplayerSelectionBorderSubsystem.generated.h"

class USTDBMultiplayerSubsystem;
class UTurboTwinSubsystem;
class UTwinIconClusterManager;
class ATwinActor;

/**
 * Bridges multiplayer player_focus data to visual selection border rings on twin icons.
 *
 * Subscribes to player focus changes from USTDBMultiplayerSubsystem and cluster
 * recomputation from UTwinIconClusterManager, then applies colored concentric
 * border rings to DefaultIconWidgets showing which players have which twins selected.
 */
UCLASS()
class TURBOTWIN_API UMultiplayerSelectionBorderSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override { return true; }

private:
	/** Bind to MP subsystem and cluster manager delegates. */
	void BindDelegates();

	/** Unbind all delegates. */
	void UnbindDelegates();

	/** Called when any player's focus/selection changes. */
	UFUNCTION()
	void HandleFocusChanged();

	/** Called when clusters are recomputed. */
	void HandleClustersRecomputed();

	/** Called when MP session disconnects. */
	UFUNCTION()
	void HandleMultiplayerDisconnected();

	/** Rebuild TwinIdToRings from scratch and apply to all icons. */
	void RefreshAllBorders();

	/** Apply rings to a specific twin actor's icon widget. */
	void ApplyBordersToTwin(ATwinActor* TwinActor, const TArray<FSelectionRingInfo>& Rings);

	/** Clear borders from a specific twin actor's icon widget. */
	void ClearBordersFromTwin(ATwinActor* TwinActor);

	/** Clear all borders from all twin icons. */
	void ClearAllBorders();

	/** Derived state: which rings to show on each twin. */
	TMap<FString, TArray<FSelectionRingInfo>> TwinIdToRings;

	/** Representatives that currently have aggregated rings (for cleanup tracking). */
	TSet<ATwinActor*> ActiveRepresentatives;

	/** Cached pointers. */
	UPROPERTY()
	TObjectPtr<USTDBMultiplayerSubsystem> MpSubsystem;

	TWeakObjectPtr<UTurboTwinSubsystem> TurboTwinSub;
	TWeakObjectPtr<UTwinIconClusterManager> ClusterMgr;

	FDelegateHandle ClustersRecomputedHandle;

	bool bDelegatesBound = false;
};
