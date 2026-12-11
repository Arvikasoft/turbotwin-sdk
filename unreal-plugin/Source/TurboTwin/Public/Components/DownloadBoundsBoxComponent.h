// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DownloadBoundsBoxComponent.generated.h"

class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class UTextRenderComponent;
class UTurboTwinAssetMountSubsystem;

/**
 * @brief Download bounds box for any actor: the translucent AABB shown while an
 *        asset-module pak waits, downloads, unpacks and loads, plus a "NN%" label.
 *
 * The one implementation for twins (UTwinVisualModelComponent) and surfaces
 * (ASurfaceActor, footprint only). Drives the fill material
 * (UTurboTwinSettings::DownloadBoundsMaterial) with:
 *  - BoxColor             model colour
 *  - Progress             download fraction; pulses while the size is unknown and
 *                         through the unpack tail (what the original material reads)
 *  - FillMinZ/FillHeight  world-Z span the fill maps onto
 *  - Stage                0 waiting, 1 downloading, 2 unpacking, 3 not loaded,
 *                         4 loaded (dissolving)
 *  - Highlight            1 while the asset's load-bar segment is hovered
 *  - Dissolve             0 -> 1 over DissolveSeconds once the model is in
 *  - Fade                 1 visible, 0 hidden: a not-loaded box fades out after
 *                         FailedHoldSeconds and back in while its load-bar segment
 *                         is hovered or its twin is selected
 * Parameters the material doesn't declare are ignored, and FinishLoaded only
 * dissolves when the material has a Dissolve parameter (otherwise it hides at once).
 */
UCLASS(ClassGroup=(TurboTwin))
class TURBOTWIN_API UDownloadBoundsBoxComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	/** Not loaded: fully visible this long, then fade out; fade back in on hover / selection.
	 *  Public: the load bar holds itself for the same window so its failed segments stay hoverable. */
	static constexpr float FailedHoldSeconds = 10.0f;

	UDownloadBoundsBoxComponent();

	/**
	 * @brief Show (or re-spec) the box for @p InAssetId's load.
	 *
	 * Creates (or re-uses) the engine-cube mesh + fill MID + progress text,
	 * attached to the owner's root: bounds are owner-relative centimeters, so the
	 * owner's own transform places the box. Without a fill material (or a cooked
	 * engine cube) it falls back to a DrawDebugBox wireframe (no-op in Shipping).
	 * Clears the waiting / failed / placeholder state.
	 *
	 * @param BoundsMinCm      Owner-relative AABB min, centimeters (already scaled).
	 * @param BoundsMaxCm      Owner-relative AABB max, centimeters (already scaled).
	 * @param InAssetId        asset_module Asset.asset_id whose progress drives the box.
	 * @param InColor          Model colour (the material's BoxColor).
	 * @param bInFootprintOnly Flatten to a thin slab on the bounds floor: marks the
	 *                         area without a volume (landscape surfaces).
	 */
	void Show(const FVector& BoundsMinCm, const FVector& BoundsMaxCm, int64 InAssetId, const FLinearColor& InColor,
		bool bInFootprintOnly = false);

	/** Queued, download not started: waiting look, no % label. Show() clears it. */
	void SetWaiting(bool bInWaiting) { bWaiting = bInWaiting; }

	/** The bounds given to Show are a placeholder: re-read the asset's real bounds
	 *  (times @p Scale) on a throttle and snap to them once they sync. */
	void SetPlaceholderBounds(const FVector& Scale);

	/** The colour isn't final yet (e.g. the twin's DTMI row hasn't synced): called
	 *  on a throttle until it returns true, then BoxColor is updated. */
	void SetColorResolver(TFunction<bool(FLinearColor&)> InResolver);

	/** The load terminally failed: the box shows the "not loaded" look for
	 *  FailedHoldSeconds, then fades out. It fades back in while the asset's
	 *  load-bar segment is hovered or the owning twin is selected. */
	void MarkFailed();

	/** The real model is in: dissolve out (if the material supports it), then hide. */
	void FinishLoaded();

	/** Tear the visuals down and stop ticking. Safe to call repeatedly. */
	void Hide();

	/** True from Show until Hide, including while dissolving. */
	bool IsShowing() const { return AssetId >= 0; }

	/**
	 * @brief Set the fill material's stage parameters. The one place their names
	 *        live: the in-game box and ADownloadBoxPreviewActor both go through it.
	 *
	 * @param Stage      0 waiting, 1 downloading, 2 unpacking, 3 not loaded, 4 loaded.
	 * @param Progress   Fill fraction (see the class comment for its pulse semantics).
	 * @param Dissolve   0..1 while the loaded box dissolves out.
	 * @param Highlight  1 while the asset's load-bar segment is hovered.
	 * @param FillMinZ   World Z of the box floor.
	 * @param FillHeight World-Z height the fill maps across.
	 * @param Fade       1 visible, 0 hidden (the not-loaded box after its hold).
	 */
	static void ApplyMaterialParams(UMaterialInstanceDynamic* MID, float Stage, float Progress, float Dissolve,
		float Highlight, float FillMinZ, float FillHeight, float Fade = 1.f);

	/** Half-height of the footprint-only slab (surfaces), centimeters. */
	static constexpr double FootprintHalfHeightCm = 15.0;

protected:
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void OnUnregister() override;

private:
	static constexpr float DissolveSeconds = 1.0f;
	static constexpr float RetrySeconds = 0.5f;
	static constexpr float FailedFadeOutSeconds = 1.0f;
	static constexpr float FailedFadeInSeconds = 0.25f;

	UTurboTwinAssetMountSubsystem* GetMountSubsystem() const;
	void SetBounds(const FVector& BoundsMinCm, const FVector& BoundsMaxCm);
	/** Center / half-extent actually drawn: footprint mode flattens Z onto the floor. */
	void GetDrawnBox(FVector& OutCenter, FVector& OutHalfExtent) const;
	void ApplyTransform();

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> BoxComp;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> BoxMID;

	UPROPERTY(Transient)
	TObjectPtr<UTextRenderComponent> TextComp;

	/** Asset whose GetDownloadProgress drives the box. -1 while hidden. */
	int64 AssetId = -1;

	/** Box center / half-extent, owner-relative centimeters (full volume). */
	FVector Center = FVector::ZeroVector;
	FVector HalfExtent = FVector::ZeroVector;

	bool bFootprintOnly = false;
	bool bWaiting = false;
	bool bFailed = false;
	/** No fill material / cube: draw a DrawDebugBox wireframe instead. */
	bool bDebugBox = false;
	bool bPlaceholder = false;
	FVector PlaceholderScale = FVector::OneVector;
	TFunction<bool(FLinearColor&)> ColorResolver;
	float RetryAccumSec = 0.f;
	/** Dissolve progress 0..1 once FinishLoaded ran; < 0 while not dissolving. */
	float DissolveT = -1.f;
	/** Seconds since MarkFailed. */
	float FailedSec = 0.f;
	/** Current Fade, 0..1. Also toggles BoxComp visibility at 0, so a material
	 *  without a Fade parameter still hides (it pops instead of fading). */
	float FadeAlpha = 1.f;
};
