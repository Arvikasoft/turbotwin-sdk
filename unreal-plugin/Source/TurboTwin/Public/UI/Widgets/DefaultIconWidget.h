// Copyright 2026 Arvikasoft.
// Converted from: /TurboTwin/Blueprints/UI/Widgets/Temp/WBP_DefaultIcon

#pragma once

#include "CoreMinimal.h"
#include "Widgets/TwinIconWidget.h"
#include "Styling/SlateBrush.h"
#include "StructsEnums/UIStructsEnums.h"
#include "Clustering/TwinIconClusterTypes.h"
#include "Engine/Texture2D.h"
#include "ModuleBindings/Types/TTcLocationModeType.g.h"
#include "DefaultIconWidget.generated.h"

DECLARE_DELEGATE_OneParam(FOnClusterHovered, int32 /*ClusterIndex*/);
DECLARE_DELEGATE(FOnClusterUnhovered);

/** Info for a single selection border ring on an icon. */
struct FSelectionRingInfo
{
	uint64 PresenceId = 0;
	FLinearColor Color = FLinearColor::White;
	bool bIsLocalPlayer = false;
};

class UButton;
class UOverlay;
class UBorder;
class UImage;
class UTextBlock;
class UTooltipWidget;
class UTurboTwinThumbnailSubsystem;
enum class EThumbnailShape : uint8;

/**
 * Default twin icon widget with visual states.
 * Inherits from UTwinIconWidget and provides customizable appearance
 * based on file tree change state.
 *
 * Converted from: /TurboTwin/Blueprints/UI/Widgets/Temp/WBP_DefaultIcon
 */
UCLASS(BlueprintType, Blueprintable)
class TURBOTWIN_API UDefaultIconWidget : public UTwinIconWidget
{
	GENERATED_BODY()

public:
	UDefaultIconWidget(const FObjectInitializer& ObjectInitializer);

	/** Brush for not selected state */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "DefaultIcon")
	FSlateBrush NotSelectedBrush;

	/** Brush for selected state */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "DefaultIcon")
	FSlateBrush SelectedBrush;

	/** Color when highlighted */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "DefaultIcon")
	FLinearColor TwinStateColorHighlighted = FLinearColor(0.0f, 0.0f, 0.0f, 0.0f);

	/** Color when not highlighted */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "DefaultIcon")
	FLinearColor TwinStateColorNotHighlighted = FLinearColor(0.0f, 0.0f, 0.0f, 0.0f);

	/** Color when pressed */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "DefaultIcon")
	FLinearColor TwinStateColorPressed = FLinearColor(0.0f, 0.0f, 0.0f, 0.0f);

	/** Tooltip widget reference */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "DefaultIcon")
	TObjectPtr<UTooltipWidget> Tooltip;

	/** Row visual data */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "DefaultIcon")
	FFileTreeChangeVisualRow RowVisual;

	/** Initialize style from file tree change state */
	UFUNCTION(BlueprintCallable, Category = "DefaultIcon")
	void InitStyle(EFileTreeChange FileState);

	/** Set custom tooltip text */
	UFUNCTION(BlueprintCallable, Category = "DefaultIcon")
	void SetIconTooltipText(FText CustomTooltipText);

	/**
	 * @brief Twin-label tooltip: "<display name>\n<twin id>" when they differ,
	 * just the name otherwise. The single writer of the icon tooltip on the
	 * name-fetched path — callers broadcast OnTwinNameFetched instead of
	 * setting the tooltip themselves (a direct SetIconTooltipText would be
	 * clobbered by this handler).
	 */
	UFUNCTION(BlueprintCallable, Category = "DefaultIcon")
	void HandleTwinNameForTooltip(FText NewName);

	/** Set the disabled visual state (grey out the icon) */
	UFUNCTION(BlueprintCallable, Category = "DefaultIcon")
	void SetDisabledVisual(bool bDisabled);

	/** Set detail level for distance-adaptive scaling. Controls sub-element visibility. */
	void SetDetailLevel(ETwinIconDetailLevel NewLevel);

	/** Force-apply a detail level, even if already at that level. Used to restore colors after spiderfy. */
	void ForceDetailLevel(ETwinIconDetailLevel NewLevel);

	/** Set the colors used for each detail level. */
	void SetDetailLevelColors(const FLinearColor& InFarColor, const FLinearColor& InMidColor, const FLinearColor& InCloseColor);

	/** Set the color used for the selection highlight. */
	void SetSelectedColor(const FLinearColor& InSelectedColor);

	/**
	 * Tint the CenterDisk fill with a per-model color derived from the DTMI,
	 * matching the webclient graph view's `generateColorForModel`. Ring color
	 * is left untouched and continues to track the detail-level settings.
	 * Pass an empty string to clear the override.
	 */
	UFUNCTION(BlueprintCallable, Category = "DefaultIcon")
	void SetDtmi(const FString& Dtmi);

	/** Recompute the model colour for the current DTMI: a model added or removed moves the rank hues. */
	void RefreshModelColor();

	/**
	 * Re-attempt thumbnail resolution now that this twin's visual model has
	 * resolved its asset.
	 *
	 * The asset id is what the thumbnail actually hangs off, and it is only known
	 * once UTwinVisualModelComponent has run its binding ladder — which happens
	 * after the marker widget is set up. ATwinActor calls this from
	 * OnVisualModelLoaded so the thumbnail does not have to wait for the next
	 * camera-driven detail-level change. No-op once a thumbnail is applied.
	 */
	UFUNCTION(BlueprintCallable, Category = "DefaultIcon")
	void RefreshThumbnail();

	/**
	 * @brief Show the hollow pin for a twin with no visual asset: a ring in the marker
	 * colour around a dark see-through centre with a small dot, the Bevy viewer's
	 * `tt-noasset` marker. A thumbnail or a cluster badge wins over it. Painted in
	 * NativePaint over the hidden CenterDisk, so every colour path (detail level, DTMI,
	 * hover, press, disabled) keeps working through the CenterDisk colour.
	 */
	void SetNoVisualAsset(bool bInNoVisualAsset);

	/**
	 * Shape the CenterDisk by location mode, matching the webclient map
	 * encoding: Static = circle (default), Dynamic = flat-top hexagon, None
	 * = diamond (square rotated 45 degrees). The Ring keeps its existing
	 * circular shape. Safe to call before or after BuildWidgetTree.
	 */
	UFUNCTION(BlueprintCallable, Category = "DefaultIcon")
	void SetLocationMode(ETTcLocationModeType InLocationMode);

	/**
	 * Set agent highlight state (separate visual layer from selection).
	 * Shows CenterDisk_Highlighted with agent color, modulated by PulseAlpha.
	 * @param bEnable Whether to enable or disable the agent highlight
	 * @param Color The agent highlight color
	 * @param PulseAlpha Pulse intensity (0..1)
	 */
	void SetAgentHighlight(bool bEnable, const FLinearColor& Color = FLinearColor::White, float PulseAlpha = 1.0f);

	/** Whether the icon is currently in the disabled visual state */
	UPROPERTY(BlueprintReadOnly, Category = "DefaultIcon")
	bool bIsDisabledVisual = false;

	/**
	 * Show or hide the cluster count badge overlay.
	 * @param Count Number of twins in the cluster. Pass <= 1 to hide the badge.
	 * @param ClusterIndex The cluster index for hover delegate forwarding (INDEX_NONE to clear).
	 */
	void SetClusterBadge(int32 Count, int32 ClusterIndex = INDEX_NONE);

	/** Delegate fired when this icon is clicked while acting as cluster representative. */
	FOnClusterHovered OnClusterRepresentativeClicked;

	/** Delegate fired when this icon is hovered while acting as cluster representative. */
	FOnClusterHovered OnClusterRepresentativeHovered;

	/** Delegate fired when this icon is unhovered while acting as cluster representative. */
	FOnClusterUnhovered OnClusterRepresentativeUnhovered;

	/** Callbacks for spiderfy member hover tracking. Set by cluster manager when fanning out. */
	TFunction<void()> OnSpiderfyMemberHovered;
	TFunction<void()> OnSpiderfyMemberUnhovered;

	/** When set, a click on this icon (not as a cluster representative) calls this instead of
	 *  toggling the selection and notifying the twin tools. For markers that are not twins
	 *  (globe project pins), which own their selection. */
	TFunction<void()> OnMarkerClicked;

	/** True when this marker is currently showing a model thumbnail (so it is
	    eligible for hover-enlarge). Public wrapper the cluster manager polls each
	    frame to decide hover sizing, independent of (unreliable) Slate hover events. */
	bool IsThumbnailEligible() const { return ShouldShowThumbnail() && !bFixedMarkerIcon; }

	/**
	 * @brief Show a fixed icon texture in the CenterDisk, for markers that are not twins
	 * (globe project pins), which have no model thumbnail to resolve.
	 *
	 * The icon draws through the thumbnail path (every detail level, replaced by the colored
	 * shape and count badge while the marker represents a cluster) but is not eligible for
	 * the hover enlargement. Do not combine with SetDtmi or SetLocationMode, which drop it.
	 * @param InIcon The icon, or null to go back to the plain colored shape.
	 */
	void SetMarkerIcon(UTexture2D* InIcon);

	/** Set multiplayer selection border rings around the icon. */
	void SetSelectionBorders(const TArray<FSelectionRingInfo>& Rings);

	/** Remove all selection border rings. */
	void ClearSelectionBorders();

	/**
	 * Global suppression of the marker name labels, driven by the user "hide
	 * labels" control. When true, NativePaint skips the label pill on every
	 * icon regardless of detail level. Process-global (not per-instance) and
	 * NOT reset by PIE teardown, so it must be re-seeded from persisted state
	 * on each cluster-manager Initialize.
	 */
	static bool bGlobalLabelsSuppressed;

	/** Opacity of this icon's name label (pill and text), 1 by default. Separate from the
	 *  widget's render opacity, which the cluster animations own. The globe selector dims
	 *  the labels of unselected project pins with it. Call RefreshLabelVisibility after a change. */
	float LabelOpacity = 1.0f;

	/**
	 * Force a repaint so a change to bGlobalLabelsSuppressed takes effect on this
	 * icon. Wraps the protected UUserWidget::Invalidate (callable here because this
	 * is a subclass) so the cluster manager can trigger it externally.
	 */
	void RefreshLabelVisibility();

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativePreConstruct() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

private:
	void BuildWidgetTree();
	void ConfigureButtonStyle();
	void InitializeBrushDefaults();

	/** Apply visual row data to the icon */
	void ApplyRowVisual(const FFileTreeChangeVisualRow& Visual);

	/** Build key-value pairs from the twin's hero (T1) properties. Returns empty array if none. */
	TArray<TPair<FString, FString>> BuildHeroProperties() const;

	/** Compute state colors from IconColor */
	void ComputeStateColors(const FLinearColor& IconColor);

	/** Returns DTMI-tinted bg color (with BaseColor's alpha preserved) when a
	    DTMI override is set, otherwise BaseColor unchanged. Used to compose
	    per-model fill on top of the existing detail-level fade. */
	FLinearColor ColorizeWithDtmi(const FLinearColor& BaseColor) const;

	/** Apply CurrentLocationMode's brush + rotation to CenterDisk. Idempotent;
	    no-op if CenterDisk is null. Called from BuildWidgetTree (so a
	    SetLocationMode that landed before Slate construction is honored) and
	    from SetLocationMode (after the class brushes are rebuilt). */
	void ApplyLocationModeVisuals();

	// ── Asset thumbnail ─────────────────────────────────────────────────────
	/** Resolve the thumbnail URL for this marker and request the texture, if not
	    already obtained/requested. Cheap + idempotent; called from SetDtmi
	    (prefetch), from RefreshThumbnail (visual model resolved) and on each
	    detail-level change (retry once the asset subscription has arrived).

	    Resolution is ASSET-FIRST — the thumbnail belongs to the asset the twin
	    actually loaded (GetResolvedVisualAssetId), which honours the full
	    twin-binding -> model-binding ladder. The DTMI join is only a fallback for
	    twins with no asset-module visual; on its own it misses every
	    per-twin-bound twin. */
	void EnsureThumbnailRequested();

	/** asset_module `Asset.asset_id` this twin's visual model resolved to, or -1
	    when there is no parent twin actor, no visual model component, or the
	    visual is unresolved / disk-sourced. */
	int64 GetResolvedVisualAssetId() const;

	/** Ready callback from the thumbnail subsystem. Stores the texture and
	    refreshes the CenterDisk. Ignores stale results (model or shape changed). */
	void HandleThumbnailReady(bool bSuccess, UTexture2D* Texture, FString Url, EThumbnailShape Shape);

	/** True when a decoded thumbnail exists AND the current detail level shows it
	    (Mid/Close). Far always shows the colored dot. */
	bool ShouldShowThumbnail() const;

	/** Build the CenterDisk brush that renders the thumbnail (upright rounded
	    square; exact per-shape clipping is deferred). */
	FSlateBrush MakeThumbnailBrush() const;

	/** Single authority for the thumbnail-vs-shape CenterDisk appearance. A no-op
	    unless a thumbnail is (or was) applied, so it is safe to call after any
	    event that re-sets the CenterDisk brush/color. */
	void RefreshCenterDiskAppearance();

	/** Resolve the thumbnail subsystem via the owning GameInstance, or nullptr. */
	UTurboTwinThumbnailSubsystem* GetThumbnailSubsystem() const;

	/** Handle button clicked */
	UFUNCTION()
	void HandleIconButtonClicked();

	/** Handle button hovered */
	UFUNCTION()
	void HandleIconButtonHovered();

	/** Handle button unhovered */
	UFUNCTION()
	void HandleIconButtonUnhovered();

	/** Handle button pressed */
	UFUNCTION()
	void HandleIconButtonPressed();

	/** Handle button released */
	UFUNCTION()
	void HandleIconButtonReleased();

	/** Handle OnSelectRequested delegate from parent class */
	UFUNCTION()
	void HandleOnSelectRequested(bool bInSelected);

	/** Sync IsSelected state with the global tools subsystem selection */
	void HandleSceneSelectionChanged(class UTurboTwinToolsFrameworkSubsystem* Subsystem);

	/** Update TwinId label when twin name becomes available */
	UFUNCTION()
	void HandleTwinNameFetched(FText NewName);

	/** Set selected state - changes brush and shows highlight */
	void SetSelected(bool bInSelected);

	// Widget references (names match blueprint widget tree exactly)
	UPROPERTY()
	TObjectPtr<UButton> Icon_Button;

	UPROPERTY()
	TObjectPtr<UOverlay> Overlay_0;

	UPROPERTY()
	TObjectPtr<UBorder> Ring;

	UPROPERTY()
	TObjectPtr<UImage> Image_129;

	UPROPERTY()
	TObjectPtr<UImage> CenterDisk_Highlighted;

	UPROPERTY()
	TObjectPtr<UImage> CenterDisk;

	/** TwinId label displayed above the marker at Mid/Close distance. */
	UPROPERTY()
	TObjectPtr<UTextBlock> TwinIdLabel;

	/** Count badge text overlay (visible when acting as cluster representative). */
	UPROPERTY()
	TObjectPtr<UTextBlock> ClusterCountText;

	/** Number of twins in the cluster when acting as representative. */
	int32 ClusterMemberCount = 0;

	/** Whether this icon is currently the visible representative for a cluster. */
	bool bIsClusterRepresentative = false;

	/** Cluster index when acting as representative, INDEX_NONE otherwise. */
	int32 RepresentativeClusterIndex = INDEX_NONE;

	bool bWidgetTreeBuilt = false;

	/** Whether the label pill + text should be drawn in NativePaint (set by detail level). */
	bool bLabelVisible = false;

	/** Current detail level for distance-adaptive scaling. */
	ETwinIconDetailLevel CurrentDetailLevel = ETwinIconDetailLevel::Far;

	/** Colors for each detail level (configurable via SetDetailLevelColors). */
	FLinearColor FarColor = FLinearColor(0.144128f, 0.630757f, 0.337164f, 0.15f);
	FLinearColor MidColor = FLinearColor(0.144128f, 0.630757f, 0.337164f, 0.5f);
	FLinearColor CloseColor = FLinearColor(0.144128f, 0.630757f, 0.337164f, 1.0f);

	/** Color for selection highlight (configurable via SetSelectedColor). */
	FLinearColor SelectedColor = FLinearColor(0.250006f, 1.0f, 0.0f, 1.0f);

	/** When true, CenterDisk fill uses DtmiBgColor (with the detail-level alpha
	    preserved) instead of FarColor/MidColor/CloseColor. Ring is unaffected. */
	bool bHasDtmiColor = false;

	/** DTMI-derived bg color from `FModelColor::Generate`. Alpha is applied
	    per-call from the active detail-level color so distance fade still works. */
	FLinearColor DtmiBgColor = FLinearColor::White;

	/** Current location-mode-driven shape for CenterDisk. Default Static =
	    circle so the existing visuals are unchanged until SetLocationMode is
	    called. */
	ETTcLocationModeType CurrentLocationMode = ETTcLocationModeType::Static;

	/** Whether the agent highlight is currently active (separate from selection). */
	bool bAgentHighlightActive = false;

	/** Label text color — set to local player's selection color when selected. */
	FLinearColor LabelTextColor = FLinearColor::White;

	/** Selection border ring images (outermost first). */
	UPROPERTY()
	TArray<TObjectPtr<UImage>> SelectionRingImages;

	/** Handle for global selection modified delegate */
	FDelegateHandle SceneSelectionChangedHandle;

	// Texture references - MUST be UPROPERTY to prevent garbage collection
	// These are used by FSlateBrush which only holds weak references
	UPROPERTY()
	TObjectPtr<UTexture2D> GradientLinearSharpTexture;

	UPROPERTY()
	TObjectPtr<UTexture2D> GradientDiagonalWhiteTexture;

	UPROPERTY()
	TObjectPtr<UDataTable> FileTreeChangeDataTable;

	// ── Model thumbnail state ───────────────────────────────────────────────
	/** Decoded model thumbnail shown in CenterDisk at Mid/Close. UPROPERTY-rooted
	    (the thumbnail subsystem also holds a strong ref; FSlateBrush is weak). */
	UPROPERTY()
	TObjectPtr<UTexture2D> ThumbnailTexture = nullptr;

	/** DTMI the thumbnail is being resolved for (set in SetDtmi). */
	FString ThumbnailDtmi;

	/** URL currently requested — dedups requests and guards against stale callbacks. */
	FString RequestedThumbnailUrl;

	/** Shape requested alongside RequestedThumbnailUrl — guards against a stale-shape
	    texture arriving after the location mode changed. */
	EThumbnailShape RequestedThumbnailShape{};

	/** Whether CenterDisk currently shows the thumbnail brush (drives restore-to-shape). */
	bool bThumbnailApplied = false;

	/** True while ThumbnailTexture holds a SetMarkerIcon icon rather than a model thumbnail. */
	bool bFixedMarkerIcon = false;

	/** The twin has no visual asset (SetNoVisualAsset). */
	bool bNoVisualAsset = false;

	/** The hollow pin is drawn right now: no visual asset, no thumbnail, not a cluster badge. */
	bool ShowsHollowPin() const { return bNoVisualAsset && !ShouldShowThumbnail() && !bIsClusterRepresentative; }

	/** Paint the hollow pin over CenterDisk's geometry in its colour. Returns the next free layer. */
	int32 PaintHollowPin(FSlateWindowElementList& OutDrawElements, int32 LayerId) const;
};
