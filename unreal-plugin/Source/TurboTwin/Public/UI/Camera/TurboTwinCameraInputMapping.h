// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Components/Widget.h"
#include "Camera/TurboTwinCameraController.h"  // ETurboTwinCameraMode + OnCameraModeChanged
#include "UI/Styles/TurboTwinTheme.h"
#include "TurboTwinCameraInputMapping.generated.h"

class SVerticalBox;
class STextBlock;

/**
 * Read-only camera controls cheat-sheet (content only).
 *
 * Renders a list of Action -> Keys rows for the *currently active* camera mode
 * (FreeLook, FreeOrbit, EarthOrbit, ActorOrbit, FirstPerson) and re-populates
 * automatically when the mode changes, by subscribing to
 * ATurboTwinCameraController::OnCameraModeChanged. The rows come from
 * UTurboTwinControlsWidget::GetCameraControlRows, shared with the system menu's Controls page.
 *
 * This is just the cheat-sheet content — no toggle button or frame of its own.
 * It is designed to be embedded (e.g. inside UTurboTwinCameraPanelWidget, which owns
 * the collapse toggle and border) or dropped into any HUD container.
 *
 * Inherits UWidget (not UUserWidget) to match the sibling camera widgets and avoid the
 * SObjectWidget GC-teardown crash when a slate widget is held outside UMG's lifecycle.
 */
UCLASS()
class TURBOTWIN_API UTurboTwinCameraInputMappingWidget : public UWidget
{
    GENERATED_BODY()

public:
    //~ UWidget
    virtual TSharedRef<SWidget> RebuildWidget() override;
    virtual void ReleaseSlateResources(bool bReleaseChildren) override;
    //~ End

    /** Push new label/key colors and immediately refresh the rows. */
    void SetColors(const FLinearColor& InLabelColor, const FLinearColor& InKeyColor);

    /** Human-readable mode name, e.g. "Free Look". Also the Controls page's tab labels. */
    static FString ModeToString(ETurboTwinCameraMode Mode);

    /** Color for the action-name labels (e.g. "Move", "Look around"). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance")
    FLinearColor LabelColor = FLinearColor::White;

    /** Color for the key/binding text (e.g. "W / A / S / D"). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance")
    FLinearColor KeyColor = FLinearColor(FColor(0x32, 0x89, 0xEE)); // PrimaryLight default

private:
    /** Rebuild the cheat-sheet rows + heading for the current camera mode. */
    void RefreshControls();

    /** OnCameraModeChanged callback — refreshes the rows for the new mode. */
    UFUNCTION()
    void HandleCameraModeChanged(ETurboTwinCameraMode OldMode, ETurboTwinCameraMode NewMode);

    /** Resolve the local player's camera controller via the play world. Null if unavailable. */
    ATurboTwinCameraController* ResolveCameraController() const;

    TSharedPtr<SVerticalBox> ControlsList;
    TSharedPtr<STextBlock> ModeHeading;
};
