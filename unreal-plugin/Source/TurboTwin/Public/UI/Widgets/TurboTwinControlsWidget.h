// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Components/Widget.h"
#include "Camera/TurboTwinCameraController.h"  // ETurboTwinCameraMode + OnCameraModeChanged
#include "UI/Styles/TurboTwinTheme.h"
#include "TurboTwinControlsWidget.generated.h"

class SVerticalBox;

/**
 * @brief The Controls page of the system menu: read only Action and Keys rows.
 *
 * A tab per camera mode (the camera's current mode preselected and followed through
 * OnCameraModeChanged), the selected mode's rows, then an "In every mode" section.
 * The row text lives in the two static tables below, which the camera panel's cheat
 * sheet (UTurboTwinCameraInputMappingWidget) reads too. Developer and debug shortcuts are
 * never listed. No rebinding.
 */
UCLASS()
class TURBOTWIN_API UTurboTwinControlsWidget : public UWidget
{
	GENERATED_BODY()

public:
	/** Action -> Keys rows of one camera mode. FlyTo gets a single "controls disabled" row. */
	static TArray<TPair<FString, FString>> GetCameraControlRows(ETurboTwinCameraMode Mode);

	/** Action -> Keys rows that work the same in every camera mode. */
	static TArray<TPair<FString, FString>> GetGeneralControlRows();

	//~ Begin UWidget interface
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;
	//~ End UWidget interface

	/** Follow this camera's mode and preselect its current one. Called on every menu open,
	 *  so a controller replaced by a map travel is picked up. Null just unbinds. */
	void BindCamera(ATurboTwinCameraController* Camera);

	/** Colors of the tabs and rows (PrimaryMain is the selected tab's outline). Read when the page is built. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance")
	FTurboTwinTheme Theme;

private:
	UFUNCTION()
	void HandleCameraModeChanged(ETurboTwinCameraMode OldMode, ETurboTwinCameraMode NewMode);

	void SelectMode(ETurboTwinCameraMode Mode);
	void RefreshModeRows();
	void AddRows(const TSharedRef<SVerticalBox>& Box, const TArray<TPair<FString, FString>>& Rows);

	TWeakObjectPtr<ATurboTwinCameraController> BoundCamera;
	ETurboTwinCameraMode SelectedMode = ETurboTwinCameraMode::FreeLook;
	TSharedPtr<SVerticalBox> ModeRows;

	FSlateBrush SelectedTabBrush;
	FSlateBrush DividerBrush;
	FButtonStyle TabButtonStyle;
};
