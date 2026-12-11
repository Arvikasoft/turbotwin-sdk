// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Components/Widget.h"
#include "UI/Styles/TurboTwinTheme.h"
#include "TurboTwinMarkerPanelWidget.generated.h"

class SButton;
class SBox;
class STextBlock;
class SVerticalBox;
class UTurboTwinSubsystem;

/**
 * Collapsible runtime panel for the twin-marker display controls (hide all, hide
 * labels, geospatial shapes, distance scale, occlusion culling). A deliberately plain debug UI: it
 * mirrors UTurboTwinCameraPanelWidget's structure and is intended as a working
 * start for a UI developer to restyle. All behaviour lives in
 * UTurboTwinSubsystem's marker setters; this widget is pure view and reads its
 * initial state from GetMarkerDisplayState().
 *
 * Inherits UWidget (not UUserWidget) to match the sibling camera widgets and
 * avoid the SObjectWidget GC-teardown crash when a Slate widget is held outside
 * UMG's lifecycle.
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnMarkerDialogClosed);

UCLASS()
class TURBOTWIN_API UTurboTwinMarkerPanelWidget : public UWidget
{
	GENERATED_BODY()

public:
	//~ Begin UWidget interface
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;
	//~ End UWidget interface

	/** Apply a new theme to the widget */
	UFUNCTION(BlueprintCallable, Category = "UI")
	void SetTheme(const FTurboTwinTheme& InTheme);

	/** DEBUG: Apply a temporary green theme for testing */
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "UI|Debug")
	void DebugSetGreenTheme();

	/** The current theme settings for this widget. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance")
	FTurboTwinTheme Theme;
	/** True once SetTheme gave this widget its own theme; until then it takes UTurboTwinThemeLibrary's. */
	bool bHasOwnTheme = false;

	/** Delegate fired when the close button is clicked. */
	UPROPERTY(BlueprintAssignable, Category = "UI")
	FOnMarkerDialogClosed OnClosed;

protected:
	//~ Begin UWidget interface
	virtual void SynchronizeProperties() override;
	//~ End UWidget interface

private:
	/** Fire the closed delegate. */
	FReply HandleClose();
	/** (Re)populate the controls column from the current marker-display state. */
	void RebuildControls();

	/** Reset every marker control to its default (everything shown, scale 1.0, markers hidden behind everything). */
	FReply HandleReset();

	/** Update internal styles from the current theme */
	void UpdateStyles();

	/** Build one labelled row with an eye icon toggle. Clicking text or icon toggles. */
	TSharedRef<SWidget> MakeEyeToggleRow(const FText& Label, bool bVisible, bool bRowEnabled, TFunction<void(bool)> OnChanged);

	/** Build one labelled slider row. Value is shown/edited in [Min, Max]; OnChanged gets the real value. */
	TSharedRef<SWidget> MakeSliderRow(const FText& Label, float Min, float Max, float Current, TFunction<void(float)> OnChanged);

	UTurboTwinSubsystem* ResolveSubsystem() const;

	/** Styles for the buttons. Stored as members to prevent stack-pointer crash. */
	FButtonStyle PrimaryButtonStyle;
	FButtonStyle SecondaryButtonStyle;
	FButtonStyle CloseButtonStyle;

	/** Style for the eye toggles. Stored as member to prevent stack-pointer crash. */
	FCheckBoxStyle ToggleButtonStyle;

	/** Style for the distance scale slider. Stored as member to prevent stack-pointer crash. */
	FSliderStyle SliderStyle;

	/** Brush for the main panel background. */
	FSlateBrush PanelBrush;

	TSharedPtr<SVerticalBox> ControlsColumn;
};
