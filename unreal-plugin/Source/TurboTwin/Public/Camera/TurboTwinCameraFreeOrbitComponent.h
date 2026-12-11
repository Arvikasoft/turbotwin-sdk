// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Camera/TurboTwinCameraOrbitBaseComponent.h"
#include "TurboTwinCameraFreeOrbitComponent.generated.h"

class ATwinActor;

/**
 * @brief Orbit camera component that orbits around an arbitrary point in the world.
 *
 * Unlike EarthOrbit (orbits Earth center) or ActorOrbit (orbits a target actor),
 * FreeOrbit owns its own pivot point. The pivot is set by tracing camera-forward
 * (plus down/up fallbacks) onto the configured TerrainTraceChannel when the mode
 * activates or when MMB is released; if all rays miss, a fallback pivot at
 * FallbackDepth in front of the camera is used. The pivot can be panned via
 * AddPanInput() (MMB drag).
 *
 * The visual pivot indicator is a UWidgetComponent on ATurboTwinCameraPawn
 * (PivotMarkerWidget) set to EWidgetSpace::Screen — the base orbit class pins
 * the pawn at the orbit center each tick, so the marker is automatically at
 * the pivot. FreeOrbit just toggles its visibility on Activate/Deactivate.
 *
 * Starts inactive. Call Activate() to begin orbiting, Deactivate() to stop.
 */
UCLASS(ClassGroup = (Camera), meta = (BlueprintSpawnableComponent))
class TURBOTWIN_API UTurboTwinCameraFreeOrbitComponent : public UTurboTwinCameraOrbitBaseComponent
{
	GENERATED_BODY()

public:
	UTurboTwinCameraFreeOrbitComponent();

	/** Activate the orbit camera. Sets pivot from camera-forward trace (with fallback), then delegates to base. */
	virtual void Activate(bool bReset = false) override;

	/** Deactivate the orbit camera. Hides the pivot marker widget. */
	virtual void Deactivate() override;

	/** Per-frame: drives the eased grab-pan catch-up while a pan is active. */
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/**
	 * Trace camera-forward / down / up against the configured TerrainTraceChannel
	 * (with multi-strategy fallback for Cesium tile bodies). Pick the closest hit
	 * as the new pivot. If all rays miss, fall back to FallbackDepth in front of
	 * the camera.
	 *
	 * @return True if a terrain hit was found, false if fallback was used.
	 */
	UFUNCTION(BlueprintCallable, Category = "Camera|Free Orbit")
	bool SetPivotFromCursor();

	/** Set pivot directly to a world location (e.g. for scripted entry). */
	UFUNCTION(BlueprintCallable, Category = "Camera|Free Orbit")
	void SetOrbitPivot(const FVector& NewPivot);

	/**
	 * Camera-forward trace on ECC_Visibility (not TerrainTraceChannel — twins are
	 * configured to be ignored by terrain so the pivot lands on the ground beneath
	 * them) + attach-parent walk to the owning TwinActor. Used by the controller's
	 * pan-input mode-switch (gated on UTurboTwinSettings::bEnableOrbitPanModeSwitch)
	 * to decide whether MMB release should snap into ActorOrbit on the hit twin or
	 * keep the FreeOrbit pivot, and by GetSnapCandidateUnderCursor() at hover
	 * frequency (no logging, so no log spam).
	 *
	 * @param OutTwin Set to the hit TwinActor on success, nullptr otherwise.
	 * @return True if a TwinActor was hit.
	 */
	bool FindTwinUnderCursor(ATwinActor*& OutTwin) const;

	/**
	 * Translate the pivot across the ground: yaw-only horizontal axes, then the pivot
	 * height is re-snapped to the terrain below (eased, TerrainTraceChannel). Bound by
	 * the controller's WASD pan handler. Delta in 2D input units; scaled internally by
	 * TargetDistance and PanSensitivity for consistent feel at any zoom level.
	 */
	void AddPanInput(const FVector2D& Delta);

	/** Show/hide the pivot dot marker. Note: re-shown automatically on the next Activate(). */
	void SetPivotMarkerVisible(bool bVisible);

	/** True if the pivot dot marker is currently visible. */
	bool IsPivotMarkerVisible() const;

	//~ Begin Anchored grab-pan (Google-Earth style) - keeps the grabbed world point under the cursor.

	/** Begin an MMB grab-pan: records the world point under the cursor and the Earth sphere it rides. */
	void BeginPan();

	/** Per-frame eased grab-pan update (catch-up lag + max per-pan distance cap). */
	void UpdatePanToCursor(float DeltaTime);

	/** End the grab-pan. */
	void EndPan();

	//~ End Anchored grab-pan

	//~ FreeOrbit-specific parameters (defaults pulled from UTurboTwinSettings via LoadSettingsDefaults)

	/** Pivot depth (cm) used when the trace rays all miss. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Free Orbit", meta = (ClampMin = "1.0"))
	float FallbackDepth = 50000.0f;

	/** Pan sensitivity multiplier — how fast the pivot slides per input unit. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Free Orbit", meta = (ClampMin = "0.0"))
	float PanSensitivity = 1.0f;

	/**
	 * Maximum trace distance (cm) for the camera-forward pivot ray. Long enough to
	 * hit terrain even when zoomed way out, but bounded so we don't trace into
	 * Earth-radius territory.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Free Orbit", meta = (ClampMin = "1000.0"))
	float MaxTraceDistance = 100000000.0f;

protected:
	//~ UTurboTwinCameraOrbitBaseComponent interface
	virtual bool GetOrbitCenter(FVector& OutCenter) const override;
	virtual void LoadSettingsDefaults() override;
	//~ End UTurboTwinCameraOrbitBaseComponent interface

private:
	/**
	 * Recompute orbit yaw/pitch/distance + spring-arm length so the camera stays at
	 * CameraWorldPos when the orbit center moves to NewPivot. Used by SetPivotFromCursor
	 * when re-pivoting after a pan, to avoid the camera "snapping" because the new
	 * pivot is closer/farther than the old one (e.g. panning up a mountain where the
	 * trace hits closer ground).
	 */
	void ReanchorOrbitToCamera(const FVector& CameraWorldPos, const FVector& NewPivot);

	/**
	 * Re-snap the pivot height to the terrain surface vertically above/below it
	 * (TerrainTraceChannel, +/- 10 km window). Eased via PositionInterpSpeed so
	 * crossing a cliff or building edge does not pop the camera. No-op when no
	 * surface is in range (keeps the current height over voids).
	 */
	void SnapPivotToTerrain();

	//~ Begin Hover-snap highlight
	// While FreeOrbit is active, highlight the twin under the crosshair so the user can
	// see which actor an MMB release would snap into ActorOrbit. Gated on the same
	// conditions as that snap (bEnableOrbitPanModeSwitch + visible pivot marker).

	/** Throttled per-frame: trace for the twin under the crosshair and (re)apply the hover highlight. */
	void UpdateHoverHighlight();

	/** Clear the hover-snap highlight this component owns (if any) and forget the hovered twin. */
	void ClearHoverHighlight();

	/** TwinId currently shown as the hover-snap candidate; empty when nothing is hovered. */
	FString HoveredTwinId;

	/**
	 * Highlight handle owned by the hover indicator. -1 when none is active — also used
	 * when the hovered twin is already highlighted by another source (selection/agent),
	 * in which case we leave that highlight alone but still remember HoveredTwinId.
	 */
	int32 HoverHighlightHandle = -1;

	/** Seconds accumulated toward the next hover trace; the complex twin trace is too heavy to run every frame. */
	float HoverTraceAccumulator = 0.0f;
	//~ End Hover-snap highlight

	/** Current pivot in world space. Read by GetOrbitCenter, updated by SetPivot* / AddPanInput. */
	FVector OrbitPivot = FVector::ZeroVector;

	/** True after the first pivot is set; GetOrbitCenter returns false until then. */
	bool bPivotInitialized = false;

	//~ Begin Anchored grab-pan state (set in BeginPan, consumed by UpdatePanToCursor)

	/** World point grabbed at MMB-press; kept under the cursor for the duration of the pan. */
	FVector PanGrabPoint = FVector::ZeroVector;

	/** Orbit pivot at MMB-press; the per-pan max-distance cap is measured from here. */
	FVector PivotAtPanStart = FVector::ZeroVector;

	/** Earth center in Unreal space (ECEF origin via CesiumGeoreference); valid only when bPanUseSphere. */
	FVector PanEarthCenter = FVector::ZeroVector;

	/** Radius of the sphere the grabbed point rides: |PanGrabPoint - PanEarthCenter|. Double - Earth radius overflows float. */
	double PanSphereRadius = 0.0;

	/** True while an MMB grab-pan is in progress. */
	bool bPanActive = false;

	/** True if panning rides the Earth sphere; false falls back to a horizontal plane at the grab point (no georeference). */
	bool bPanUseSphere = false;

	//~ End Anchored grab-pan state
};
