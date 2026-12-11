// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Math/InterpCurve.h"
#include "TurboTwinCameraFlightComponent.generated.h"

class ATwinActor;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnFlightComplete);

/**
 * @brief Timer-based interpolation component for smooth camera flights.
 *
 * Provides FlyToLocation, FlyToGeoCoordinate, and FlyToTwin methods that
 * smoothly interpolate the owning pawn's position and the controller's
 * rotation using ease-out cubic easing.
 */
UCLASS(ClassGroup = (Camera), meta = (BlueprintSpawnableComponent))
class TURBOTWIN_API UTurboTwinCameraFlightComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTurboTwinCameraFlightComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/**
	 * @brief Fly the camera to a world-space location, steering toward the destination.
	 *
	 * Default rotation behavior: the camera looks at the destination for the whole flight while
	 * it has line of sight, and faces the travel direction while blocked (same feel as
	 * FlyToTwin's focus). The explicit look-at variants (FlyToLocationWithLookAt,
	 * FlyToTwinLookAt*) replace this default with their own framing.
	 *
	 * @param Target World-space destination.
	 * @param LookRotation Fallback end rotation; only applied when the destination steering
	 *        never engages (e.g. degenerate zero-length flights).
	 * @param InDuration Flight duration in seconds. 0 = auto-calculate based on distance.
	 */
	UFUNCTION(BlueprintCallable, Category = "Camera|Flight")
	void FlyToLocation(FVector Target, FRotator LookRotation, float InDuration = 0.0f);

	/**
	 * @brief Fly to a WGS84 geo-coordinate, converting to Unreal world space.
	 * @param Lat Latitude in degrees.
	 * @param Lon Longitude in degrees.
	 * @param Elevation Elevation in meters.
	 * @param InDuration Flight duration in seconds. 0 = auto-calculate based on distance.
	 */
	UFUNCTION(BlueprintCallable, Category = "Camera|Flight")
	void FlyToGeoCoordinate(double Lat, double Lon, double Elevation, float InDuration = 0.0f);

	/**
	 * @brief Fly to a digital twin actor's location.
	 * @param TwinId The unique twin identifier.
	 * @param InDuration Flight duration in seconds. 0 = auto-calculate based on distance.
	 * @param StopDistance If > 0, stop this many units away from the twin instead of flying to its exact location.
	 * @param bLookAtDestination If true, the camera faces the destination at the end of the flight. If false, faces the travel direction.
	 * @param ViewPitch Pitch angle in degrees for the camera's end position relative to the twin.
	 *        0 = level with the twin, 45 = looking down from 45° above, -30 = looking up from below.
	 *        Only used when StopDistance > 0. The approach direction (yaw) comes from the current camera position.
	 */
	UFUNCTION(BlueprintCallable, Category = "Camera|Flight")
	void FlyToTwin(const FString& TwinId, float InDuration = 0.0f, float StopDistance = 0.0f, bool bLookAtDestination = true, float ViewPitch = 0.0f);

	/**
	 * @brief Rotate the camera to face a world-space target without moving.
	 * @param Target World-space position to look at.
	 * @param InDuration Rotation duration in seconds.
	 */
	UFUNCTION(BlueprintCallable, Category = "Camera|LookAt")
	void LookAtTarget(FVector Target, float InDuration = 0.5f);

	/**
	 * @brief Rotate the camera to face a digital twin without moving.
	 * @param TwinId The unique twin identifier.
	 * @param InDuration Rotation duration in seconds.
	 */
	UFUNCTION(BlueprintCallable, Category = "Camera|LookAt")
	void LookAtTwin(const FString& TwinId, float InDuration = 0.5f);

	/**
	 * @brief Rotate the camera to face a WGS84 geo-coordinate without moving.
	 * @param Lat Latitude in degrees.
	 * @param Lon Longitude in degrees.
	 * @param Elevation Elevation in meters.
	 * @param InDuration Rotation duration in seconds.
	 */
	UFUNCTION(BlueprintCallable, Category = "Camera|LookAt")
	void LookAtGeoCoordinate(double Lat, double Lon, double Elevation, float InDuration = 0.5f);

	/**
	 * @brief Fly to a world-space location while rotating to face a separate look-at target.
	 * @param FlyTarget World-space destination for the camera.
	 * @param InLookAtTarget World-space position to face during/after the flight.
	 * @param InDuration Flight duration in seconds.
	 * @param InLookAtBlendStart When to start rotating toward the look-at target (0.0 = immediately, 1.0 = on arrival).
	 */
	UFUNCTION(BlueprintCallable, Category = "Camera|Flight")
	void FlyToLocationWithLookAt(FVector FlyTarget, FVector InLookAtTarget, float InDuration = 2.0f, float InLookAtBlendStart = 0.0f);

	/**
	 * @brief Fly to a twin while rotating to face a different twin.
	 * @param FlyTwinId Twin to fly to.
	 * @param LookAtTwinId Twin to face during/after the flight.
	 * @param InDuration Flight duration in seconds.
	 * @param InLookAtBlendStart When to start the look-at blend (0.0–1.0).
	 * @param StopDistance Stop this many units away from the fly target.
	 * @param bLookAtDestination If true, initial rotation faces the fly destination (before blend starts).
	 * @param ViewPitch Pitch angle for stop distance positioning.
	 */
	UFUNCTION(BlueprintCallable, Category = "Camera|Flight")
	void FlyToTwinLookAtTwin(const FString& FlyTwinId, const FString& LookAtTwinId, float InDuration = 2.0f, float InLookAtBlendStart = 0.0f, float StopDistance = 0.0f, bool bLookAtDestination = true, float ViewPitch = 0.0f);

	/**
	 * @brief Fly to a twin while rotating to face a geo-coordinate.
	 * @param FlyTwinId Twin to fly to.
	 * @param LookAtLat Latitude of the look-at target.
	 * @param LookAtLon Longitude of the look-at target.
	 * @param LookAtElevation Elevation of the look-at target.
	 * @param InDuration Flight duration in seconds.
	 * @param InLookAtBlendStart When to start the look-at blend (0.0–1.0).
	 * @param StopDistance Stop this many units away from the fly target.
	 * @param bLookAtDestination If true, initial rotation faces the fly destination (before blend starts).
	 * @param ViewPitch Pitch angle for stop distance positioning.
	 */
	UFUNCTION(BlueprintCallable, Category = "Camera|Flight")
	void FlyToTwinLookAtLocation(const FString& FlyTwinId, double LookAtLat, double LookAtLon, double LookAtElevation, float InDuration = 2.0f, float InLookAtBlendStart = 0.0f, float StopDistance = 0.0f, bool bLookAtDestination = true, float ViewPitch = 0.0f);

	/**
	 * @brief Where a camera stands to frame a twin: StopDistance back from its geometry centre,
	 *        on the side facing From, raised by ViewPitch.
	 * @param StopDistance 0 = derive it from the twin's bounds (BoundsFallbackStopDistanceMultiplier),
	 *        so the camera is never placed inside the mesh.
	 */
	FVector GetTwinStandoffLocation(const ATwinActor& Twin, const FVector& From, float StopDistance = 0.0f, float ViewPitch = 0.0f) const;

	/**
	 * @brief Fly the camera through an ordered list of world-space waypoints — a
	 *        smooth spline fly-through (Catmull-Rom), constant arc-length speed,
	 *        facing the horizon-leveled direction of travel the whole way.
	 *
	 * The path is NOT terrain-snapped or obstacle-avoided: an authored path may
	 * run underground (e.g. a drift/decline), matching the web/Bevy flyAlongPath.
	 * 0 or 1 waypoints degrade gracefully (no-op / plain fly-to). Mirrors the
	 * viewer `flyAlongPath` verb; the trainee-runtime command wiring is separate.
	 *
	 * @param Waypoints Ordered world-space points to fly through (>= 2 for a path).
	 * @param InDuration Whole-path duration in seconds; <= 0 derives from length.
	 */
	UFUNCTION(BlueprintCallable, Category = "Camera|Flight")
	void FlyAlongPath(const TArray<FVector>& Waypoints, float InDuration = 0.0f);

	/** Drop the "steer toward the destination" default that FlyToLocation just set, so the
	 *  flight blends StartRotation to LookRotation instead. For flights whose destination is
	 *  not something to look at (the drop to the ground when entering walk mode). */
	void ClearFocusTarget() { bHasFocusTarget = false; }

	/** Cancel the current flight without broadcasting OnFlightComplete. */
	UFUNCTION(BlueprintCallable, Category = "Camera|Flight")
	void CancelFlight();

	/** Returns true if a flight is currently in progress. */
	UFUNCTION(BlueprintPure, Category = "Camera|Flight")
	bool IsFlying() const;

	/** Broadcast when a flight completes (not called on cancel). */
	UPROPERTY(BlueprintAssignable, Category = "Camera|Flight")
	FOnFlightComplete OnFlightComplete;

	/** Whether to probe for obstacles and arc over them. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Flight")
	bool bAvoidObstacles = true;

	/** Extra clearance above detected geometry (Unreal units). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Flight", meta = (ClampMin = "0"))
	float ObstacleClearance = 1000.0f;

	/**
	 * Per-tick anti-penetration floor during flight. The baked avoidance spline
	 * linearly interpolates clearance between waypoints, so over a CONVEX summit it
	 * cuts the corner and the camera clips the peak (mirror of the Bevy fix). When
	 * on, UpdateFlight re-clamps the camera Z above the LIVE ground under it each
	 * tick by TerrainFloorClearance, faded to zero at the endpoints so a low
	 * destination framing is still reached, and skipped for a destination that
	 * sits below its own surface (a tunnel). No-op if the down-trace misses (the
	 * custom terrain mesh has no collision — see the "Down[] no hit" logs).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Flight")
	bool bEnableTerrainFloor = true;

	/** Clearance the per-tick terrain floor keeps above live ground (Unreal units). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Flight", meta = (ClampMin = "0", EditCondition = "bEnableTerrainFloor"))
	float TerrainFloorClearance = 1500.0f;

	/** Fraction of the flight at each end over which the terrain floor fades in/out. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Flight", meta = (ClampMin = "0.0", ClampMax = "0.5", EditCondition = "bEnableTerrainFloor"))
	float TerrainFloorEdgeFraction = 0.12f;

	/**
	 * How fast the per-tick terrain floor eases toward the live ground height, as an
	 * exponential approach rate (1/seconds; higher = snappier, lower = smoother). Damps
	 * the frame-to-frame jumps the raw down-trace produces as Cesium tile LODs swap and
	 * triangle facets change under the camera. 0 freezes the floor at its first sample.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Flight", meta = (ClampMin = "0.0", EditCondition = "bEnableTerrainFloor"))
	float TerrainFloorSmoothingSpeed = 8.0f;

	/**
	 * Debounce window (seconds) for the focus line-of-sight test during a flight. A
	 * grazing LOS trace near an obstacle edge flips frame-to-frame; the visible and
	 * blocked rotation branches aim at different targets (the focus vs. the travel
	 * direction) in the first 40% of the flight, so an un-debounced flip wobbles the
	 * camera. The LOS state is only adopted after the raw trace holds it this long.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Flight", meta = (ClampMin = "0.0"))
	float FocusVisibilityDebounceTime = 0.1f;

	/**
	 * Upper bound (seconds) on the per-tick delta the flight integrates. The request
	 * frame runs ComputeAvoidancePath synchronously and a mid-flight streaming hitch
	 * spikes the frame time the same way; since the ease-out is fastest at the start, an
	 * un-clamped delta lurches the camera. The engine already caps frame time at
	 * MaxUndilatedFrameTime (0.4s); this tightens it for the flight. 1/30s ≈ 0.0333.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Flight", meta = (ClampMin = "0.0083"))
	float MaxFlightFrameDelta = 0.0333f;

	/** Distance in Unreal units between obstacle probe samples along the flight path. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Flight", meta = (ClampMin = "100"))
	float PathSampleInterval = 300.0f;

	/** Minimum number of probe samples regardless of distance. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Flight", meta = (ClampMin = "3", ClampMax = "256"))
	int32 MinPathSamples = 8;

	/** Maximum number of probe samples regardless of distance. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Flight", meta = (ClampMin = "3", ClampMax = "256"))
	int32 MaxPathSamples = 256;

	/** Collision channel used for obstacle line traces. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Flight")
	TEnumAsByte<ECollisionChannel> TraceChannel = ECC_Visibility;

	/** Show debug trace visualizations during obstacle avoidance computation. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Flight|Debug")
	bool bShowDebugTraces = false;

	/** Duration in seconds for debug trace visualization lines. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Flight|Debug", meta = (ClampMin = "0.1", EditCondition = "bShowDebugTraces"))
	float DebugTraceDuration = 60.0f;

	/** Use smooth Catmull-Rom curves instead of linear segments for avoidance splines. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Flight")
	bool bUseSmoothCurves = true;

	/** Camera looks this fraction ahead on the spline path (0.0-0.5). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Flight", meta = (ClampMin = "0.0", ClampMax = "0.5"))
	float LookAheadFraction = 0.15f;

	/**
	 * Multiplier applied to a twin's visual-model bounding radius to derive a StopDistance
	 * when a flight or teleport to a twin has no StopDistance (e.g. the DTDL "radius" property
	 * hasn't synced yet). Prevents the camera from flying to the twin's bare origin and the orbit
	 * handoff from framing inside the mesh. Higher = camera frames the twin from further away.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Flight", meta = (ClampMin = "0.1"))
	float BoundsFallbackStopDistanceMultiplier = 2.5f;

	/**
	 * When flying to a moving (dynamic) twin, the camera rides the terrain-following
	 * avoidance spline for the approach and only hands off to live moving-target
	 * tracking once it closes to this multiple of the stop distance. Tracking has to
	 * drop the spline (a baked path can't follow a moving target), so deferring the
	 * handoff keeps the camera hugging the ground during the long approach instead of
	 * cutting a straight line through terrain. Larger = hand off earlier / further out.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Flight", meta = (ClampMin = "1.0"))
	float MovingTargetHandoffDistanceFactor = 2.0f;

	/**
	 * Duration (seconds) of the live-tracking "follow" leg after the moving-target
	 * handoff — the camera eases from the handoff point onto the twin's current
	 * position over this time. Kept short so the follow feels like an arrival, not a
	 * second flight.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Flight", meta = (ClampMin = "0.1"))
	float MovingTargetFollowDuration = 1.5f;

private:
	/** Advance the flight interpolation by one frame. Driven from TickComponent in TG_PrePhysics
	 *  so SetControlRotation lands before the spring arm consumes it at TG_PostPhysics the same
	 *  frame; the old timer ran after PostPhysics, so the rotation reached the camera a frame late. */
	void UpdateFlight(float InDeltaTime);

	/** Enable/disable the per-frame flight tick; bFlightActive gates TickComponent and backs IsFlying. */
	void BeginFlightTick();
	void EndFlightTick();

	/** Probe the direct path for obstacles and build a spline if needed. */
	void ComputeAvoidancePath(const FVector& Start, const FVector& End);

	/** StopDistance if > 0, else the twin's bounding radius x BoundsFallbackStopDistanceMultiplier
	 *  (0 when no model bounds exist yet). */
	float ResolveTwinStopDistance(const ATwinActor& Twin, float StopDistance) const;

	/** FlyToTwinLookAtTwin / FlyToTwinLookAtLocation: stand off from FlyTwin while turning to
	 *  LookAt, re-read from LookAtTwin's live centre each tick when given. */
	void FlyToTwinWithLookAt(ATwinActor& FlyTwin, const FVector& LookAt, ATwinActor* LookAtTwin, float InDuration, float InLookAtBlendStart, float StopDistance, float ViewPitch);

	/** Arm deferred live tracking of a mobile/dynamic twin for the flight just started (no-op for a
	 *  static twin or a zero StopDistance). */
	void DeferMovingTargetTracking(ATwinActor& Twin, const FVector& ApproachDir, float StopDistance, float ViewPitch);

	/**
	 * Straight-down multi-channel trace for the ground height under a world point
	 * (same channel/complex+simple/object-type cascade the avoidance probe uses).
	 * Returns false when nothing is hit (e.g. no-collision terrain). Used by the
	 * per-tick terrain floor in UpdateFlight.
	 */
	bool TraceGroundBelow(const FVector& Location, float& OutGroundZ) const;

	/** Validate that a curved spline doesn't dip below required terrain heights. */
	bool ValidateCurvedSpline(const TArray<float>& RequiredZ, const FVector& Start, const FVector& End) const;

	/** Build arc-length look-up table for constant-speed spline traversal. */
	void BuildArcLengthLUT();

	/** Map a normalized distance [0,1] to the spline parameter via the LUT. */
	float EvalArcLengthLUT(float NormalizedDistance) const;

	FVector StartLocation;
	FVector TargetLocation;
	FRotator StartRotation;
	FRotator TargetRotation;
	float ElapsedTime = 0.0f;
	float Duration = 2.0f;

	// True while a flight is in progress. Replaces the old flight timer: gates the TG_PrePhysics
	// TickComponent and backs IsFlying(). Set by BeginFlightTick, cleared by EndFlightTick.
	bool bFlightActive = false;
	// True while THIS flight holds the ref-counted player-input ignore. Separate from bFlightActive
	// because a LookAt flight takes no hold: take on the hold, release once, so a LookAt neither
	// releases a hold it never took nor makes a FlyTo started during it skip the hold.
	bool bHoldsInput = false;
	TWeakObjectPtr<APawn> OwnerPawn;
	TWeakObjectPtr<APlayerController> OwnerController;

	// Follow-leg velocity continuity: the camera's position the previous frame, used to
	// measure its recent speed so the moving-target handoff can open the follow leg at that speed
	// rather than jumping to the ease-out's fast start. FollowEaseSlope is that ease's initial
	// slope (2.0 = the default quadratic ease-out; the handoff lowers it to the exit speed).
	FVector PrevFlightLocation = FVector::ZeroVector;
	bool bHasPrevFlightSample = false;
	float FollowEaseSlope = 2.0f;

	// When true, UpdateFlight only interpolates rotation (no position change).
	bool bRotationOnly = false;

	// FlyAndLookAt state: blend rotation toward a separate look-at target during flight.
	bool bHasLookAtTarget = false;
	FVector LookAtTargetLocation;
	TWeakObjectPtr<ATwinActor> LookAtTargetTwin; // when set, LookAtTargetLocation follows its live geometry centre
	float LookAtBlendStart = 0.0f; // 0.0 = start immediately, 1.0 = on arrival

	// When true, camera always looks directly at the target without any blending (for backward movement)
	bool bConstantLookAt = false;

	// Dynamic focus: look at twin when LOS is clear
	FVector FocusTargetLocation;
	TWeakObjectPtr<AActor> FocusTargetActor;
	bool bHasFocusTarget = false;

	// Moving-target tracking: for mobile/dynamic twins, re-derive the flight destination from
	// the twin's live location each tick so the camera converges on where it actually is now,
	// instead of the frozen spot it occupied when the flight was requested. Static twins skip
	// this (their location never changes) and keep the obstacle-avoidance spline.
	TWeakObjectPtr<AActor> FlyTargetTwin;
	FVector FlyTargetApproachDir = FVector::ZeroVector;
	float FlyTargetStopDistance = 0.0f;
	float FlyTargetViewPitch = 0.0f;
	bool bTrackMovingTarget = false;

	// Deferred moving-target handoff: while true, a dynamic-twin flight is still
	// riding the terrain-following avoidance spline toward the twin's approximate
	// position. UpdateFlight flips this to bTrackMovingTarget (dropping the spline)
	// once the camera closes to MovingTargetHandoffDistanceFactor * stop distance.
	bool bDeferMovingTarget = false;

	// Obstacle-avoidance spline state
	bool bUsingSplinePath = false;
	FInterpCurveVector FlightSpline;
	TArray<float> ArcLengthLUT;

	// FlyAlongPath: while true, the camera continuously faces the horizon-leveled
	// spline tangent (direction of travel), and the terrain anti-penetration floor
	// is skipped so an authored underground path is flown as-authored.
	bool bFollowPathTangent = false;

	// --- Terrain-floor per-flight state (see UpdateFlight + TraceGroundBelow) ---------
	// Volume brushes (PCG/RVT/trigger) carry blocking collision whose top face sits far
	// above the ground and poisons the down-probe — the same hazard ComputeAvoidancePath
	// already dodges. Captured ONCE per flight (not re-iterated per trace) so the per-tick
	// floor doesn't walk every AVolume in the level each frame.
	TArray<TWeakObjectPtr<AActor>> FloorIgnoredVolumes;

	// Whether the destination sits below its own surface (a tunnel), computed ONCE at the
	// first floor tick — TargetLocation is fixed for the flight, so re-tracing it every
	// tick was wasted work. When true the floor is disabled (clamping would trap the
	// camera above the tunnel roof).
	bool bFloorDestUnderground = false;

	// Low-pass state for the floor height: the raw down-trace jumps as Cesium tile LODs
	// swap and facets change, so the clamp eases toward the live ground instead of
	// snapping. Invalidated whenever the trace misses so a stale value isn't carried
	// across a gap.
	float FloorSmoothedGroundZ = 0.0f;
	bool bFloorSmoothingValid = false;

	// Guards the one-time per-flight init of the three fields above; reset in FlyToLocation
	// (the single entry point for all floor-using flights).
	bool bFloorStateInitialized = false;

	// --- Focus LOS debounce (see UpdateFlight) ----------------------------------------
	// The rotation logic drives off a debounced copy of the per-tick focus LOS trace, so
	// a grazing trace that flips every frame can't alternate the aim target and wobble
	// the camera. bFocusVisibleLatched is the state the rotation uses; it adopts the raw
	// trace result only after that result has disagreed for FocusVisibilityDebounceTime
	// (tracked in FocusVisibilityFlipTimer), and is seeded from the first tick of a
	// flight (bFocusVisibilitySeeded) to avoid a startup delay. Reset in FlyToLocation.
	bool bFocusVisibleLatched = false;
	bool bFocusVisibilitySeeded = false;
	float FocusVisibilityFlipTimer = 0.0f;
};
