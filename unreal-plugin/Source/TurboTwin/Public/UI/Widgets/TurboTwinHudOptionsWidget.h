// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Components/Widget.h"
#include "UI/Styles/TurboTwinTheme.h"
#include "TurboTwinHudOptionsWidget.generated.h"

class SButton;
class SBox;
class STextBlock;
class SVerticalBox;
class SBorder;
class UTurboTwinHudTriggerButtonWidget;
class UTurboTwinSurfaceLayersPanelWidget;
class UTurboTwinSavedViewsPanelWidget;

/**
 * Collapsible HUD rail toggled by a hamburger icon button. Seven triggers: Search, Bug
 * Report, Camera Controls, Saved views, Markers, Layers and Menu. The host binds Bug
 * Report, Camera Controls and Markers; Search, Saved views, Layers and Menu are wired
 * here in the plugin.
 * While collapsed, a translucent quick button under the hamburger shows the current
 * camera mode; clicking it opens the rail with the camera panel (the webclient's
 * camera mode shortcut).
 */
UCLASS()
class TURBOTWIN_API UTurboTwinHudOptionsWidget : public UWidget
{
	GENERATED_BODY()

public:
	UTurboTwinHudOptionsWidget(const FObjectInitializer& ObjectInitializer);

	//~ Begin UWidget interface
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void SynchronizeProperties() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;
	//~ End UWidget interface

	/** Initialize the trigger widgets. */
	void InitializeMenu();

	/** Update whether a specific trigger's panel is currently open. */
	void SetBugReportActive(bool bActive);
	void SetCameraControlsActive(bool bActive);
	void SetMarkersActive(bool bActive);
	void SetLayersActive(bool bActive);

	/** Show/hide the Terrain & Surfaces panel. Owned HERE, not by the host HUD:
	 *  the panel is entirely plugin-side (reads UTurboTwinSurfaceSubsystem,
	 *  writes nothing), so unlike bug-report/camera/markers it has no reason to
	 *  route through a host game mode. A host game mode typically builds this
	 *  rail and binds only its own three triggers, so a host-bound layers
	 *  button drew but did nothing. Self-wiring makes every project that
	 *  shows the rail get the panel for free. */
	void ToggleLayersPanel();

	/** Closes the Terrain & Surfaces panel if open (idempotent). */
	void CloseLayersPanel();

	/** Show/hide the Saved views panel. Plugin-side like Layers, so every host rail gets it. */
	void ToggleSavedViewsPanel();

	/** Closes the Saved views panel if open (idempotent). */
	void CloseSavedViewsPanel();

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

	/** Public access to the trigger widgets so the HUD can bind to their OnClicked delegates. */
	UPROPERTY(Transient)
	TObjectPtr<UTurboTwinHudTriggerButtonWidget> BugReportTrigger;

	UPROPERTY(Transient)
	TObjectPtr<UTurboTwinHudTriggerButtonWidget> CameraTrigger;

	UPROPERTY(Transient)
	TObjectPtr<UTurboTwinHudTriggerButtonWidget> MarkerTrigger;

	/** Terrain-surface visibility. Local to this client — see SSurfaceLayersWidget. */
	UPROPERTY(Transient)
	TObjectPtr<UTurboTwinHudTriggerButtonWidget> LayersTrigger;

	/** The project's saved views (UTurboTwinSavedViewsPanelWidget). Self-wired like Layers. */
	UPROPERTY(Transient)
	TObjectPtr<UTurboTwinHudTriggerButtonWidget> SavedViewsTrigger;

	/** Global twin search (name or id) over every registered twin. Self-wired like Layers. */
	UPROPERTY(Transient)
	TObjectPtr<UTurboTwinHudTriggerButtonWidget> SearchTrigger;

	/** The system menu (UTurboTwinSystemMenuSubsystem). Self-wired like Layers. */
	UPROPERTY(Transient)
	TObjectPtr<UTurboTwinHudTriggerButtonWidget> MenuTrigger;

	/** Show/hide the twin search panel. */
	void ToggleSearchPanel();

	/** Closes the twin search panel if open (idempotent). */
	void CloseSearchPanel();

	/** Only one rail panel may be open at a time. Called by a trigger button just
	 *  before it broadcasts its click. The camera/marker panels are owned by the
	 *  host (ATurboTwinHUD, or a host game mode), so we shut them the only
	 *  host-agnostic way there is: re-broadcast their trigger, which the host
	 *  handles as the toggle-off click. Bug report is deliberately left alone —
	 *  it's a form, closing it would drop a draft. */
	void CloseOtherPanels(UTurboTwinHudTriggerButtonWidget* Keep);


private:
	/** Update internal styles from the current theme */
	void UpdateStyles();

	/** Expand/collapse the menu. */
	FReply HandleToggle();

	/** Quick camera button: expands the rail and opens the camera panel. */
	FReply HandleCameraQuickClicked();

	/** Vocabulary icon for the current camera mode, or null when there is no TurboTwin camera controller. */
	const FSlateBrush* GetCameraModeIcon() const;

	/** Bound to LayersTrigger->OnClicked in InitializeMenu. */
	UFUNCTION()
	void HandleLayersTriggerClicked();

	UFUNCTION()
	void HandleLayersPanelClosed();

	UFUNCTION()
	void HandleSavedViewsTriggerClicked();

	UFUNCTION()
	void HandleSavedViewsPanelClosed();

	UFUNCTION()
	void HandleSearchTriggerClicked();

	UFUNCTION()
	void HandleMenuTriggerClicked();

	/** The live twin search panel, while open. */
	TSharedPtr<SWidget> SearchPanelContainer;

	UPROPERTY(Transient)
	TObjectPtr<class UClusterExpandedGridWidget> SearchPanelWidget;

	/** The live Terrain & Surfaces panel, while open. */
	TSharedPtr<SWidget> LayersPanelContainer;

	UPROPERTY(Transient)
	TObjectPtr<UTurboTwinSurfaceLayersPanelWidget> LayersPanelWidget;

	/** The live Saved views panel, while open. */
	TSharedPtr<SWidget> SavedViewsPanelContainer;

	UPROPERTY(Transient)
	TObjectPtr<UTurboTwinSavedViewsPanelWidget> SavedViewsPanelWidget;

	TSharedPtr<SBorder> RootBorder;
	TSharedPtr<SButton> HamburgerButton;
	TSharedPtr<SButton> CameraQuickButton;
	TSharedPtr<SBox> CollapsibleContent;
	TSharedPtr<SVerticalBox> ContentColumn;

	/** Brush for the hamburger icon. */
	FSlateBrush HamburgerBrush;

	/** Style for the hamburger button in its default state. */
	FButtonStyle CollapsedButtonStyle;

	/** Style for the hamburger button when the menu is open (Normal state matches Pressed). */
	FButtonStyle ExpandedButtonStyle;

	/** Translucent round style for the quick camera button. */
	FButtonStyle CameraQuickButtonStyle;

	/** Brush for the menu background. */
	FSlateBrush MenuBrush;

	/** Brush for the outer 1px outline. */
	FSlateBrush OuterOutlineBrush;

	bool bExpanded = false;
};
