// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Components/Widget.h"
#include "Camera/TurboTwinCameraController.h"  // ETurboTwinCameraMode
#include "UI/Styles/TurboTwinTheme.h"
#include "TurboTwinCameraPanelWidget.generated.h"

class SButton;
class SBox;
class SVerticalBox;
class STextBlock;
class UTurboTwinCameraModeWidget;
class UTurboTwinCameraInputMappingWidget;
class ATurboTwinCameraPawn;

/**
 * Unified, collapsible camera panel for TurboTwin HUDs.
 *
 * Composes (does not reimplement):
 *   - UTurboTwinCameraModeWidget          — the mode dropdown (top)
 *   - UTurboTwinCameraInputMappingWidget  — the read-only controls cheat-sheet (right)
 * and builds a per-mode settings column (left) of sliders bound to UTurboTwinSettings.
 *
 * Collapsed by default to a single toggle button (drop top-right). Expanding shows the
 * mode dropdown, the per-mode sliders, and the controls cheat-sheet.
 *
 * Sliders are live + persistent: dragging applies the value to the running camera
 * (controller for FreeLook; the pawn's orbit components for orbit modes) AND writes it
 * onto the in-memory UTurboTwinSettings; on release the change is saved to the per-user
 * UCameraSettingsSaveGame slot (never to DefaultGame.ini, so personal tweaks cannot be
 * committed). "Reset" restores baseline defaults for the current mode.
 *
 * Inherits UWidget (not UUserWidget) to match the sibling camera widgets and avoid the
 * SObjectWidget GC-teardown crash when a slate widget is held outside UMG's lifecycle.
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnCameraDialogClosed);

UCLASS()
class TURBOTWIN_API UTurboTwinCameraPanelWidget : public UWidget
{
    GENERATED_BODY()

public:
    //~ UWidget
    virtual TSharedRef<SWidget> RebuildWidget() override;
    virtual void ReleaseSlateResources(bool bReleaseChildren) override;
    virtual void SynchronizeProperties() override;
    //~ End

    /** Refresh the settings column (e.g. when camera mode changes). */
    void RefreshSettings();

    /** Apply a new theme to the widget. */
    UFUNCTION(BlueprintCallable, Category = "UI")
    void SetTheme(const FTurboTwinTheme& InTheme);

    /** The current theme settings for this widget. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance")
    FTurboTwinTheme Theme;
    /** True once SetTheme gave this widget its own theme; until then it takes UTurboTwinThemeLibrary's. */
    bool bHasOwnTheme = false;

    /** Delegate fired when the close button is clicked. */
    UPROPERTY(BlueprintAssignable, Category = "UI")
    FOnCameraDialogClosed OnClosed;

private:
    /** Fire the closed delegate. */
    FReply HandleClose();
    /** Rebuild the left settings column for the current camera mode. */
    void RebuildSettingsColumn();

    /** Reset the current camera mode's params to their baseline defaults (live + saved). */
    FReply ResetModeToBaseline();

    /** Rebuild all cached styles from the current theme. */
    void UpdateStyles();

    /** Build one labelled slider row. Value is shown/edited in [Min, Max]; OnChanged gets the real value.
     *  DisplayScale/DisplaySuffix only affect the value label (e.g. 0.01 + " m/s" to show cm/s as m/s). */
    TSharedRef<SWidget> MakeSliderRow(const FString& Label, float Min, float Max, float Current, TFunction<void(float)> OnChanged, float DisplayScale = 1.0f, const FString& DisplaySuffix = FString());

    /** Build an eye-icon toggle row (matches the marker settings panel style). */
    TSharedRef<SWidget> MakeEyeToggleRow(const FText& Label, bool bVisible, TFunction<void(bool)> OnChanged);

    /** Persist the camera tunables to the per-user SaveGame slot (called on slider release / reset). */
    void SaveSettings();

    /** OnCameraModeChanged callback — rebuilds the settings column (the cheat-sheet self-updates). */
    UFUNCTION()
    void HandleCameraModeChanged(ETurboTwinCameraMode OldMode, ETurboTwinCameraMode NewMode);

    ATurboTwinCameraController* ResolveController() const;
    ATurboTwinCameraPawn* ResolvePawn() const;

    /** Style for the close button. Stored as member to prevent stack-pointer crash. */
    FButtonStyle CloseButtonStyle;

    /** Style for secondary action buttons (e.g. Reset). */
    FButtonStyle SecondaryButtonStyle;

    /** Invisible checkbox style for eye-icon toggles. */
    FCheckBoxStyle ToggleButtonStyle;

    /** Style for sliders. */
    FSliderStyle SliderStyle;

    /** Brush for the main panel background. */
    FSlateBrush PanelBrush;

    UPROPERTY()
    TObjectPtr<UTurboTwinCameraModeWidget> ModeWidget;

    UPROPERTY()
    TObjectPtr<UTurboTwinCameraInputMappingWidget> ControlsWidget;

    TSharedPtr<SVerticalBox> SettingsColumn;
    TSharedPtr<SVerticalBox> MainContentBox;
};
