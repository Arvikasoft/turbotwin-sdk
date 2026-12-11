// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Layout/Visibility.h"
#include "Components/SlateWrapperTypes.h"
#include "TurboTwinUIVisibilitySubsystem.generated.h"

class SWidget;
class UUserWidget;

/**
 * @brief Toggles visibility of all registered viewport UI widgets.
 *
 * Lets the user hide every TurboTwin and consumer-project UI element with one
 * action (default hotkey: H, console command: TurboTwin.ToggleUI). Useful for
 * recording clean video without UI clutter.
 *
 * Each UI owner (HUD, GameMode) registers its viewport overlays once. Toggling
 * snapshots each widget's current visibility before hiding, then restores it on
 * show, so widgets that were already collapsed (e.g. an admin panel that's not
 * open) stay collapsed when UI is brought back.
 *
 * Two independent reasons hide the set: the user's toggle (H) and a hold
 * (SetUIHeld, the bootstrap menu while no site is usable). The hold wins: while
 * held the toggle is ignored, so H cannot reveal the HUD under the project selector,
 * and releasing the hold shows the UI only if the user has not hidden it.
 */
UCLASS()
class TURBOTWIN_API UTurboTwinUIVisibilitySubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/** Register a Slate viewport container (typically the SOverlay or SConstraintCanvas added to the viewport). Safe to call with an invalid pointer. */
	void RegisterViewportWidget(TSharedPtr<SWidget> Container);

	/** Stop tracking a previously registered Slate container. Call before resetting/removing the container. */
	void UnregisterViewportWidget(TSharedPtr<SWidget> Container);

	/** Register a UMG widget (used for UUserWidgets added directly via AddToViewport). */
	void RegisterUserWidget(UUserWidget* Widget);

	/** Stop tracking a UMG widget. */
	void UnregisterUserWidget(UUserWidget* Widget);

	/** Show or hide all registered UI. Idempotent. */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|UI")
	void SetUIVisible(bool bVisible);

	/** Flip the user's visibility state. Ignored while held. */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|UI")
	void ToggleUIVisible();

	/** Hold every registered widget hidden regardless of the user's toggle, or release the hold. Idempotent. */
	void SetUIHeld(bool bHeld);
	bool IsUIHeld() const { return bUIHeld; }

	/**
	 * While hidden, collapse again every registered widget its owner has made visible
	 * directly (for example on session join), keeping that visibility for the next show.
	 * No-op while visible. An owner collapsing an already hidden widget is not seen.
	 */
	void ReapplyHide();

	/** The user's toggle state. See IsUIShown for what is on screen. */
	UFUNCTION(BlueprintPure, Category = "TurboTwin|UI")
	bool IsUIVisible() const { return bUIVisible; }

	/** Whether the registered widgets are on screen: visible by the user and not held. */
	bool IsUIShown() const { return bUIVisible && !bUIHeld; }

	DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnUIVisibilityChanged, bool, bVisible);

	/** Broadcasts after SetUIVisible flips the user's flag. A hold does not broadcast. */
	UPROPERTY(BlueprintAssignable, Category = "TurboTwin|UI|Events")
	FOnUIVisibilityChanged OnUIVisibilityChanged;

private:
	/** Collapse or restore the registered widgets to match IsUIShown. */
	void ApplyShown();

	bool bUIVisible = true;
	bool bUIHeld = false;
	/** Whether ApplyShown last collapsed the widgets (the snapshots are live). */
	bool bHiddenApplied = false;

	struct FRegisteredSlate
	{
		TWeakPtr<SWidget> Widget;
		EVisibility VisibilityBeforeHide = EVisibility::SelfHitTestInvisible;
	};
	TArray<FRegisteredSlate> RegisteredSlate;

	struct FRegisteredUMG
	{
		TWeakObjectPtr<UUserWidget> Widget;
		ESlateVisibility VisibilityBeforeHide = ESlateVisibility::SelfHitTestInvisible;
	};
	TArray<FRegisteredUMG> RegisteredUMG;
};
