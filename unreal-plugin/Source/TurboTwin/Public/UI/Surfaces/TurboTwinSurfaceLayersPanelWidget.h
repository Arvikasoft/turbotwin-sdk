// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Components/Widget.h"
#include "UI/Styles/TurboTwinTheme.h"
#include "TurboTwinSurfaceLayersPanelWidget.generated.h"

class AActor;
class SVerticalBox;
class UTurboTwinSurfaceSubsystem;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnSurfaceLayersDialogClosed);

/**
 * @brief Show/hide the project's terrain surfaces, in THIS Unreal session only.
 *
 * Same chrome as the Marker and Camera panels — draggable rounded panel, themed
 * background, absolute close button, eye toggles — so the rail reads as one set
 * of controls rather than three different dialects.
 *
 * **Nothing here writes to the database.** Each row calls
 * `UTurboTwinSurfaceSubsystem::SetLocalVisible`, never
 * `set_project_surface_state`: `enabled` is shared project state, and flipping
 * it would change the scene for every viewer in every renderer. The row stays
 * the default and the override layers on top, session-scoped.
 */
UCLASS()
class TURBOTWIN_API UTurboTwinSurfaceLayersPanelWidget : public UWidget
{
	GENERATED_BODY()

public:
	UTurboTwinSurfaceLayersPanelWidget(const FObjectInitializer& ObjectInitializer);

	//~ Begin UWidget interface
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void SynchronizeProperties() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;
	//~ End UWidget interface

	UFUNCTION(BlueprintCallable, Category = "UI")
	void SetTheme(const FTurboTwinTheme& InTheme);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance")
	FTurboTwinTheme Theme;
	/** True once SetTheme gave this widget its own theme; until then it takes UTurboTwinThemeLibrary's. */
	bool bHasOwnTheme = false;

	UPROPERTY(BlueprintAssignable, Category = "UI")
	FOnSurfaceLayersDialogClosed OnClosed;

private:
	void UpdateStyles();
	FReply HandleClose();

	/** Rebuild the row list from the subsystem. Cheap; called on open and after
	 *  each toggle, and polled from the row-count check in Tick's stead. */
	void RebuildRows();

	/** One of three copies of this helper: the camera and marker panels each have
	 *  their own private one, as no shared UI helper holds it yet. Keep the
	 *  three in step.
	 *  @param ToolTip Replaces the generic surface tooltip on the eye and the label when set. */
	TSharedRef<SWidget> MakeEyeToggleRow(const FText& Label, bool bVisible, bool bRowEnabled, TFunction<void(bool)> OnChanged, const FText& ToolTip = FText::GetEmpty());

	UTurboTwinSurfaceSubsystem* ResolveSubsystem() const;

	/** The Cesium tileset this panel offers as the base layer, or null when
	 *  Cesium is not compiled in / the level has none. */
	AActor* ResolveGroundTileset() const;

	TSharedPtr<SVerticalBox> RowsColumn;

	FSlateBrush PanelBrush;
	FSlateBrush LayersBrush;
	FSlateBrush TerrainBrush;
	FSlateBrush DividerBrush;
	FButtonStyle CloseButtonStyle;
	FCheckBoxStyle ToggleButtonStyle;

	/** Row count at last rebuild — surfaces stream in after the panel opens
	 *  (subscription, then renditions), so the list has to notice. */
	int32 LastRowCount = -1;
};
