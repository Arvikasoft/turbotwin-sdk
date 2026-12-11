// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Components/Widget.h"
#include "Camera/TurboTwinCameraController.h"
#include "UI/Styles/TurboTwinTheme.h"
#include "TurboTwinCameraModeWidget.generated.h"

class SHorizontalBox;
class SCheckBox;

/**
 * @brief In-viewport icon toggle buttons for switching camera modes at runtime.
 *
 * Shows the user-selectable camera modes (FreeLook / FreeOrbit / Walk) as
 * three themed icon toggle buttons. Subscribes to
 * ATurboTwinCameraController::OnCameraModeChanged so the buttons stay in sync when
 * external code changes the mode without going through the widget.
 *
 * ActorOrbit is intentionally omitted: it requires a target actor and is normally
 * entered via twin selection rather than UI.
 *
 * Inherits UWidget (not UUserWidget) to avoid the SObjectWidget GC-teardown crash
 * when a slate widget is held outside UMG's own lifecycle.
 */
UCLASS()
class TURBOTWIN_API UTurboTwinCameraModeWidget : public UWidget
{
	GENERATED_BODY()

public:
	UTurboTwinCameraModeWidget(const FObjectInitializer& ObjectInitializer);

	/** Apply a theme — rebuilds the button styles; safe to call before or after RebuildWidget. */
	void SetTheme(const FTurboTwinTheme& InTheme);

protected:
	//~ Begin UWidget interface
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;
	//~ End UWidget interface

private:
	UFUNCTION()
	void HandleCameraModeChanged(ETurboTwinCameraMode OldMode, ETurboTwinCameraMode NewMode);

	/** Sync the toggle button states to match a given mode. */
	void SyncSelectionToMode(ETurboTwinCameraMode Mode);

	/** Build the per-button FCheckBoxStyle from the current theme. */
	FCheckBoxStyle MakeToggleStyle() const;

	/** Resolve the local player's camera controller via the outer / play world. */
	ATurboTwinCameraController* ResolveCameraController() const;

	static FString ModeToString(ETurboTwinCameraMode Mode);

	// ---- Theme ----
	FTurboTwinTheme Theme;
	/** True once SetTheme gave this widget its own theme; until then it takes UTurboTwinThemeLibrary's. */
	bool bHasOwnTheme = false;
	FCheckBoxStyle  ToggleStyle;

	// ---- Slate refs ----
	TSharedPtr<SHorizontalBox> ButtonRow;
	TSharedPtr<SCheckBox>      FreeLookButton;
	TSharedPtr<SCheckBox>      FreeOrbitButton;
	TSharedPtr<SCheckBox>      WalkButton;

	/** Guard against re-entrant change events (HandleCameraModeChanged → SyncSelection → OnSelectionChanged → SetMode → ...). */
	bool bSyncingSelection = false;
};
