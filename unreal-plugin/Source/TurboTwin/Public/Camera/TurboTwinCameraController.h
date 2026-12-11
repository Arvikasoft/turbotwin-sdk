// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "InputActionValue.h"
#include "Highlight/TwinHighlightSubsystem.h"
#include "ToolsFrameworkPlayerController.h"
#include "TurboTwinCameraController.generated.h"

class UInputMappingContext;
class UInputAction;
class UCommandTestWidget;
class UTurboTwinCameraFlightComponent;
class UTurboTwinCameraOrbitBaseComponent;
class UTurboTwinCameraEarthOrbitComponent;
class UTurboTwinCameraActorOrbitComponent;
class UTurboTwinCameraFreeOrbitComponent;
class ATurboTwinFirstPersonPawn;
class ATwinActor;

UENUM(BlueprintType)
enum class ETurboTwinCameraMode : uint8
{
	/** Free-look drone controls (WASD + mouse). */
	FreeLook,
	/** Automated fly-to in progress — input disabled. */
	FlyTo,
	/** Orbit around Earth center (RMB+mouse orbits, scroll zooms). */
	EarthOrbit,
	/** Orbit around a target actor (RMB+mouse orbits, scroll zooms). */
	ActorOrbit,
	/** Orbit around an arbitrary point in the world (cursor-raycast pivot, MMB pan, scroll zoom). */
	FreeOrbit,
	/** Grounded first-person walking pawn — gravity, jump, capsule collision. */
	FirstPerson
};

/**
 * @brief Player controller for the TurboTwin camera system.
 *
 * Manages camera modes (FreeLook, FlyTo, EarthOrbit, ActorOrbit),
 * Enhanced Input bindings for WASD movement, mouse look (RMB held),
 * Q/E vertical, and scroll speed. Wraps TurboTwinCameraFlightComponent
 * for automated camera flights.
 *
 * In orbit modes, RMB+mouse rotates the orbit and scroll changes distance.
 * WASD and Q/E are disabled during orbit.
 *
 * Step/tour logic is the consuming project's responsibility — subclass
 * this controller or listen to OnFlightComplete to add project-specific
 * camera behavior.
 */
UCLASS()
class TURBOTWIN_API ATurboTwinCameraController : public AToolsFrameworkPlayerController
{
	GENERATED_BODY()

public:
	ATurboTwinCameraController();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void SetupInputComponent() override;
	virtual void UpdateRotation(float DeltaTime) override;

	//~ Begin Camera Mode API

	/** Broadcast when the camera mode changes. Parameters: OldMode, NewMode. */
	DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnCameraModeChanged, ETurboTwinCameraMode, OldMode, ETurboTwinCameraMode, NewMode);

	UPROPERTY(BlueprintAssignable, Category = "Camera")
	FOnCameraModeChanged OnCameraModeChanged;

	/** Broadcast whenever the user's own navigation input actually moves the camera: WASD, vertical
	 *  move, mouse look (RMB held, or always in FirstPerson) and orbit drag / zoom. Not fired while
	 *  navigation is locked or a flight is in progress, and never for a programmatic move. Lets a
	 *  consumer tell "the user took the camera" from "something flew the camera". */
	DECLARE_MULTICAST_DELEGATE(FOnManualNavigation);
	FOnManualNavigation OnManualNavigation;

	/** Set the camera mode. Activates/deactivates orbit components on the pawn. */
	UFUNCTION(BlueprintCallable, Category = "Camera")
	void SetTurboTwinCameraMode(ETurboTwinCameraMode NewMode);

	/** Get the current camera mode. */
	UFUNCTION(BlueprintPure, Category = "Camera")
	ETurboTwinCameraMode GetTurboTwinCameraMode() const { return CurrentCameraMode; }

	/** Record that a remote command (an orientation step, a guide) just changed the mode, not the
	 *  user. The HUD's camera mode indicator flashes for a few seconds afterwards. */
	void NotifyCameraModeCommanded() { LastCommandedModeChangeSeconds = FPlatformTime::Seconds(); }

	/** Seconds since the last commanded mode change; very large when there has been none. */
	double GetSecondsSinceCommandedModeChange() const { return FPlatformTime::Seconds() - LastCommandedModeChangeSeconds; }

	/** Cancel any active flight or orbit and return to FreeLook. */
	UFUNCTION(BlueprintCallable, Category = "Camera")
	void ForceReturnToFreeLook();

	/**
	 * Lock/unlock direct user navigation input: WASD, mouse look, Q/E vertical,
	 * scroll, speed keys, RMB/MMB mode gestures, jump, and Esc orbit exit.
	 * Programmatic camera moves (FlyToTwin, FlyToLocation, orbit entry, agent
	 * commands via UPlayerCommandDispatcher) are NOT affected: they call the
	 * flight/orbit APIs directly and bypass the input handlers this gates.
	 * Used by consuming projects during guided playback (e.g. a guided tour locks
	 * the trainee while the orientation agent is presenting a step).
	 */
	UFUNCTION(BlueprintCallable, Category = "Camera")
	void SetUserNavigationLocked(bool bLocked);

	/** True while direct user navigation input is locked (see SetUserNavigationLocked). */
	UFUNCTION(BlueprintPure, Category = "Camera")
	bool IsUserNavigationLocked() const { return bUserNavigationLocked; }

	/**
	 * Whether camera commands sent by another player or an agent (UPlayerCommandDispatcher:
	 * fly-to, look-at, orbit, follow, stop) may drive this camera right now. Override to let
	 * the user opt out of being driven; the user's own flights (Focus button, F, double-click)
	 * never consult this, so they keep working while remote control is refused.
	 */
	virtual bool AcceptsRemoteCameraCommands() const { return true; }

	//~ End Camera Mode API

	//~ Begin Orbit Mode API

	/** Enter Earth orbit mode. Camera orbits around Earth center. */
	UFUNCTION(BlueprintCallable, Category = "Camera|Orbit")
	void EnterEarthOrbitMode();

	/** Enter actor orbit mode. Camera orbits around the specified target actor. */
	UFUNCTION(BlueprintCallable, Category = "Camera|Orbit")
	void EnterActorOrbitMode(AActor* Target);

	/**
	 * Enter actor orbit mode with explicit parameters.
	 * @param Target Actor to orbit around.
	 * @param Distance Orbit distance in cm (0 = use default from settings).
	 * @param Pitch Initial pitch angle in degrees (positive = above).
	 * @param AutoRotateSpeed Auto-rotation in deg/sec (0 = manual only).
	 * @param Duration Cinematic duration in seconds (0 = indefinite).
	 */
	UFUNCTION(BlueprintCallable, Category = "Camera|Orbit")
	void EnterActorOrbitModeWithParams(AActor* Target, float Distance = 0.0f, float Pitch = 30.0f, float AutoRotateSpeed = 0.0f, float Duration = 0.0f);

	/**
	 * Fly to a twin (via FlyToTwin — subclass-overridable for project-specific framing),
	 * then enter actor orbit around it on arrival. The orbit component reconstructs its
	 * starting yaw/pitch/distance from the landed camera position, so callers that want
	 * framing driven by a DTDL property (e.g. a `radius`) should override
	 * FlyToTwin and leave StopDistance/Pitch at their defaults here.
	 * @param TwinId Twin ID to orbit around (looked up in UTurboTwinSubsystem).
	 * @param FlyDuration Flight duration in seconds (0 = auto-calculate).
	 * @param StopDistance Orbit distance in cm (0 = let FlyToTwin decide; cinematic callers pass an explicit value).
	 * @param Pitch Initial pitch override in degrees (0 = inherit landed pitch; non-zero = smooth interpolate to this angle after landing).
	 * @param AutoRotateSpeed Auto-rotation in deg/sec (0 = manual only).
	 * @param OrbitDuration Cinematic duration in seconds (0 = indefinite).
	 */
	UFUNCTION(BlueprintCallable, Category = "Camera|Orbit")
	void FlyToTwinThenOrbit(const FString& TwinId, float FlyDuration = 0.0f, float StopDistance = 0.0f, float Pitch = 0.0f, float AutoRotateSpeed = 0.0f, float OrbitDuration = 0.0f);

	/** Exit orbit mode and return to FreeLook. */
	UFUNCTION(BlueprintCallable, Category = "Camera|Orbit")
	void ExitOrbitMode();

	/**
	 * Enter free orbit mode. Camera orbits around an arbitrary world point set by
	 * the cursor raycast (or a fallback if the cursor doesn't hit terrain). Pivot
	 * can be re-set via MMB click and slid via MMB drag.
	 */
	UFUNCTION(BlueprintCallable, Category = "Camera|Orbit")
	void EnterFreeOrbitMode();

	//~ End Orbit Mode API

	//~ Begin FlyTo API

	/** Fly the camera to a world-space location, steering toward the destination while it has
	 *  line of sight (travel direction while blocked); LookRotation is only a fallback end
	 *  rotation. Duration: 0=auto-calculate based on distance. */
	UFUNCTION(BlueprintCallable, Category = "Camera|Flight")
	void FlyToLocation(FVector Target, FRotator LookRotation, float Duration = 0.0f);

	/** Fly the camera to a digital twin. ViewPitch: 0=level, 45=above, -30=below. Duration: 0=auto-calculate based on distance. */
	UFUNCTION(BlueprintCallable, Category = "Camera|Flight")
	virtual void FlyToTwin(const FString& TwinId, float Duration = 0.0f, float StopDistance = 0.0f, bool bLookAtDestination = true, float ViewPitch = 0.0f);

	/** Fly to a WGS84 geo-coordinate. Duration: 0=auto-calculate based on distance. */
	UFUNCTION(BlueprintCallable, Category = "Camera|Flight")
	void FlyToGeoCoordinate(double Lat, double Lon, double Elevation, float Duration = 0.0f);

	/** Fly to a world location and land looking at LookAtTarget (world), terrain-following
	 *  like FlyToLocation. Unlike FlyToLocation (which focuses the destination and so ends
	 *  staring at it), the arrival look is the look-at — e.g. a point on the horizon for a
	 *  level landing. LookAtBlendStart (0..1) is when the look-at engages during the flight. */
	UFUNCTION(BlueprintCallable, Category = "Camera|Flight")
	void FlyToLocationWithLookAt(FVector Target, FVector LookAtTarget, float Duration = 2.0f, float LookAtBlendStart = 0.0f);

	/** Fly the camera smoothly through an ordered list of world-space waypoints (a spline
	 *  fly-through), facing the horizon-leveled direction of travel. Duration <= 0 derives
	 *  from the path length. Mirrors the viewer flyAlongPath verb. */
	UFUNCTION(BlueprintCallable, Category = "Camera|Flight")
	void FlyAlongPath(const TArray<FVector>& Waypoints, float Duration = 0.0f);

	//~ End FlyTo API

	//~ Begin LookAt API

	/** Rotate the camera to face a digital twin without moving. */
	UFUNCTION(BlueprintCallable, Category = "Camera|LookAt")
	void LookAtTwin(const FString& TwinId, float Duration = 0.5f);

	/** Rotate the camera to face a WGS84 geo-coordinate without moving. */
	UFUNCTION(BlueprintCallable, Category = "Camera|LookAt")
	void LookAtLocation(double Lat, double Lon, double Elevation, float Duration = 0.5f);

	//~ End LookAt API

	//~ Begin FlyAndLookAt API

	/** Fly to a twin while rotating to face a different twin. LookAtBlendStart: 0=immediate, 1=on arrival. */
	UFUNCTION(BlueprintCallable, Category = "Camera|Flight")
	virtual void FlyToTwinLookAtTwin(const FString& FlyTwinId, const FString& LookAtTwinId, float Duration = 2.0f, float LookAtBlendStart = 0.0f, float StopDistance = 0.0f, float ViewPitch = 0.0f);

	/** Fly to a twin while rotating to face a geo-coordinate. LookAtBlendStart: 0=immediate, 1=on arrival. */
	UFUNCTION(BlueprintCallable, Category = "Camera|Flight")
	virtual void FlyToTwinLookAtLocation(const FString& FlyTwinId, double LookAtLat, double LookAtLon, double LookAtElevation, float Duration = 2.0f, float LookAtBlendStart = 0.0f, float StopDistance = 0.0f, float ViewPitch = 0.0f);

	//~ End FlyAndLookAt API

	//~ Begin Teleport API

	/** Instantly teleport the camera to a world-space location. */
	UFUNCTION(BlueprintCallable, Category = "Camera|Teleport")
	void TeleportToLocation(FVector Target, FRotator LookRotation);

	/** Instantly teleport the camera to a digital twin. */
	UFUNCTION(BlueprintCallable, Category = "Camera|Teleport")
	void TeleportToTwin(const FString& TwinId);

	/** Instantly teleport to a WGS84 geo-coordinate. */
	UFUNCTION(BlueprintCallable, Category = "Camera|Teleport")
	void TeleportToGeoCoordinate(double Lat, double Lon, double Elevation);

	//~ End Teleport API

	/**
	 * Single source of truth for "what would a FreeOrbit MMB release snap to right now?".
	 * Returns the TwinActor an immediate release would snap into ActorOrbit on, or nullptr
	 * if a release would NOT snap. Applies every gate the release uses, with no side effects:
	 *   - current mode is FreeOrbit
	 *   - bEnableOrbitPanModeSwitch is on
	 *   - the pivot marker is visible
	 *   - the crosshair trace hits a TwinActor with a non-empty TwinId
	 *   - the hit twin is NOT the just-unlocked twin (roundtrip gate — a release on it
	 *     hovers out instead of snapping)
	 * Both HandleMiddleMouseReleased (to perform the snap) and the FreeOrbit hover-snap
	 * highlight (to decide what to cue) call this, so the cue can never disagree with the snap.
	 */
	ATwinActor* GetSnapCandidateUnderCursor() const;

	//~ FreeLook movement parameters (defaults read from UTurboTwinSettings via LoadSettingsDefaults,
	//  overridable per-instance in Blueprint class defaults).

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Movement")
	float BaseMoveSpeed = 1000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Movement")
	float MouseSensitivity = 1.0f;

	/** Distance per scroll tick = BaseMoveSpeed * CurrentSpeedMultiplier * ScrollMoveScale. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Movement", meta = (ClampMin = "0.01"))
	float ScrollMoveScale = 0.5f;

	/** Lower bound for CurrentSpeedMultiplier. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Movement", meta = (ClampMin = "0.001"))
	float MinSpeedMultiplier = 0.1f;

	/** Upper bound for CurrentSpeedMultiplier. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Movement", meta = (ClampMin = "1.0"))
	float MaxSpeedMultiplier = 10.0f;

	/** Geometric factor applied per +/- key press (or scroll tick). E.g. 1.2 = +20% per press. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Movement", meta = (ClampMin = "1.001"))
	float SpeedAdjustFactor = 1.2f;

	//~ Begin Editor Debug (read-only runtime state)

	/** Current camera mode (read-only, use SetTurboTwinCameraMode to change). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera|Debug")
	ETurboTwinCameraMode CurrentCameraMode = ETurboTwinCameraMode::FreeLook;

	/** FPlatformTime::Seconds() of the last NotifyCameraModeCommanded; far in the past until one arrives. */
	double LastCommandedModeChangeSeconds = -1.0e9;

	/** Current speed multiplier applied to WASD movement. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera|Debug")
	float CurrentSpeedMultiplier = 1.0f;

	/** Whether RMB is currently held. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera|Debug")
	bool bRightMouseHeld = false;

	/** Whether MMB is currently held (used to gate FreeOrbit pan input). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera|Debug")
	bool bMiddleMouseHeld = false;

	/** Whether direct user navigation input is locked (read-only, use SetUserNavigationLocked). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera|Debug")
	bool bUserNavigationLocked = false;

	//~ End Editor Debug

	//~ Begin Editor Mode Switches (CallInEditor buttons)

	/** Switch to FreeLook mode. */
	UFUNCTION(CallInEditor, Category = "Camera|Mode Switch")
	void EditorSwitchToFreeLook();

	/** Switch to Earth Orbit mode. */
	UFUNCTION(CallInEditor, Category = "Camera|Mode Switch")
	void EditorSwitchToEarthOrbit();

	/** Switch to Actor Orbit mode, orbiting EditorActorOrbitTarget. */
	UFUNCTION(CallInEditor, Category = "Camera|Mode Switch")
	void EditorSwitchToActorOrbit();

	/** Target actor for the EditorSwitchToActorOrbit button. Pick an actor in the scene. */
	UPROPERTY(EditAnywhere, Category = "Camera|Mode Switch")
	TSoftObjectPtr<AActor> EditorActorOrbitTarget;

	/** Switch to Free Orbit mode. Pivot is set from the cursor raycast on activation. */
	UFUNCTION(CallInEditor, Category = "Camera|Mode Switch")
	void EditorSwitchToFreeOrbit();

	//~ End Editor Mode Switches

	//~ Begin Editor Test (shared parameters + CallInEditor buttons)

	/** Twin ID used by flight and highlight test buttons. */
	UPROPERTY(EditAnywhere, Category = "Camera|Editor Test")
	FString EditorTwinId;

	// --- Flight Test ---

	/** Fly to EditorFlyToTargetLocation. */
	UFUNCTION(CallInEditor, Category = "Camera|Editor Test|Flight")
	void EditorFlyToTarget();

	/** Fly to EditorTwinId twin (with obstacle avoidance). */
	UFUNCTION(CallInEditor, Category = "Camera|Editor Test|Flight")
	void EditorFlyToTwin();

	/** Fly to EditorFlyToTargetLocation with obstacle avoidance disabled. */
	UFUNCTION(CallInEditor, Category = "Camera|Editor Test|Flight")
	void EditorFlyToTargetNoAvoidance();

	/** Cancel the current flight. */
	UFUNCTION(CallInEditor, Category = "Camera|Editor Test|Flight")
	void EditorCancelFlight();

	/** World-space target for EditorFlyToTarget. */
	UPROPERTY(EditAnywhere, Category = "Camera|Editor Test|Flight")
	FVector EditorFlyToTargetLocation = FVector::ZeroVector;

	/** Duration for editor test flights. */
	UPROPERTY(EditAnywhere, Category = "Camera|Editor Test|Flight", meta = (ClampMin = "0.1"))
	float EditorFlyToDuration = 3.0f;

	/** Stop distance for EditorFlyToTwin (0 = fly to exact location). */
	UPROPERTY(EditAnywhere, Category = "Camera|Editor Test|Flight", meta = (ClampMin = "0"))
	float EditorFlyToTwinStopDistance = 500.0f;

	/** View pitch angle for EditorFlyToTwin (0=level, 45=above, -30=below). */
	UPROPERTY(EditAnywhere, Category = "Camera|Editor Test|Flight", meta = (ClampMin = "-89", ClampMax = "89"))
	float EditorFlyToTwinViewPitch = 30.0f;

	// --- LookAt Test ---

	/** Rotate camera to face EditorTwinId twin without moving. */
	UFUNCTION(CallInEditor, Category = "Camera|Editor Test|LookAt")
	void EditorLookAtTwin();

	/** Rotate camera to face EditorFlyToTargetLocation without moving. */
	UFUNCTION(CallInEditor, Category = "Camera|Editor Test|LookAt")
	void EditorLookAtTarget();

	/** Duration for editor LookAt tests. */
	UPROPERTY(EditAnywhere, Category = "Camera|Editor Test|LookAt", meta = (ClampMin = "0.05"))
	float EditorLookAtDuration = 0.5f;

	// --- FlyAndLookAt Test ---

	/** Fly to EditorTwinId while looking at EditorLookAtTwinId. */
	UFUNCTION(CallInEditor, Category = "Camera|Editor Test|FlyAndLookAt")
	void EditorFlyToTwinLookAtTwin();

	/** Twin ID to look at during FlyAndLookAt (separate from EditorTwinId which is the fly target). */
	UPROPERTY(EditAnywhere, Category = "Camera|Editor Test|FlyAndLookAt")
	FString EditorLookAtTwinId;

	/** When to start blending toward the look-at target (0=immediately, 1=on arrival). */
	UPROPERTY(EditAnywhere, Category = "Camera|Editor Test|FlyAndLookAt", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float EditorLookAtBlendStart = 0.0f;

	// --- Highlight Test ---

	/** Highlight the twin marker (icon + mesh overlay). Uses EditorTwinId. */
	UFUNCTION(CallInEditor, Category = "Camera|Editor Test|Highlight")
	void EditorHighlightTwin();

	/** Highlight area (polygon geo) on the twin. Uses EditorTwinId. */
	UFUNCTION(CallInEditor, Category = "Camera|Editor Test|Highlight")
	void EditorHighlightArea();

	/** Highlight route (linestring geo) on the twin. Uses EditorTwinId. */
	UFUNCTION(CallInEditor, Category = "Camera|Editor Test|Highlight")
	void EditorHighlightRoute();

	/** Clear all active highlights. */
	UFUNCTION(CallInEditor, Category = "Camera|Editor Test|Highlight")
	void EditorClearAllHighlights();

	/** Highlight parameters (color, duration, pulse, intensity, opacity, fresnel). */
	UPROPERTY(EditAnywhere, Category = "Camera|Editor Test|Highlight")
	FHighlightParams EditorHighlightParams;

	// --- Cinematic Orbit Test ---

	/** Start cinematic orbit around EditorActorOrbitTarget with configured parameters. */
	UFUNCTION(CallInEditor, Category = "Camera|Editor Test|Cinematic Orbit")
	void EditorStartCinematicOrbit();

	/** Stop cinematic orbit and return to FreeLook. */
	UFUNCTION(CallInEditor, Category = "Camera|Editor Test|Cinematic Orbit")
	void EditorStopCinematicOrbit();

	/** Orbit distance (cm). 0 = use default from project settings. */
	UPROPERTY(EditAnywhere, Category = "Camera|Editor Test|Cinematic Orbit", meta = (ClampMin = "0"))
	float EditorCinematicOrbitDistance = 0.0f;

	/** Orbit pitch angle (degrees). Positive = camera above target. */
	UPROPERTY(EditAnywhere, Category = "Camera|Editor Test|Cinematic Orbit", meta = (ClampMin = "-89", ClampMax = "89"))
	float EditorCinematicOrbitPitch = 30.0f;

	/** Auto-rotation speed (degrees/sec). Positive = clockwise from above. */
	UPROPERTY(EditAnywhere, Category = "Camera|Editor Test|Cinematic Orbit")
	float EditorCinematicOrbitRotateSpeed = 20.0f;

	/** Duration in seconds. 0 = indefinite (stop manually). */
	UPROPERTY(EditAnywhere, Category = "Camera|Editor Test|Cinematic Orbit", meta = (ClampMin = "0"))
	float EditorCinematicOrbitDuration = 10.0f;

	// --- Geospatial Test ---

	/** Build and show geospatial visualizations for EditorTwinId (polygons, lines, points). */
	UFUNCTION(CallInEditor, Category = "Camera|Editor Test|Geospatial")
	void EditorShowGeo();

	/** Hide geospatial visualizations for EditorTwinId (keeps data, toggles visibility). */
	UFUNCTION(CallInEditor, Category = "Camera|Editor Test|Geospatial")
	void EditorHideGeo();

	/** Destroy geospatial visualizations for EditorTwinId (removes actors, can rebuild with Show). */
	UFUNCTION(CallInEditor, Category = "Camera|Editor Test|Geospatial")
	void EditorRemoveGeo();

	//~ End Editor Test

private:
	//~ Begin Input Handling

	void HandleMove(const FInputActionValue& Value);
	void HandleLook(const FInputActionValue& Value);
	void HandleVerticalMove(const FInputActionValue& Value);
	void HandleScrollWheel(const FInputActionValue& Value);
	void HandleSpeedUp();
	void HandleSpeedDown();
	void HandleRightMousePressed(const FInputActionValue& Value);
	void HandleRightMouseReleased(const FInputActionValue& Value);
	void HandleMiddleMousePressed(const FInputActionValue& Value);
	void HandleMiddleMouseReleased(const FInputActionValue& Value);
	void HandleJumpPressed();
	void HandleJumpReleased();
	void HandleExitOrbit();

	/** Escape: open the system menu when no other Escape consumer is busy (UTurboTwinSystemMenuSubsystem::OpenFromEscape). */
	void HandleOpenMenu();

	/** H-key: toggle visibility of all registered TurboTwin viewport UI (for clean video recording). */
	void HandleToggleUI();

	/** Y-key debug: fires line traces on Visibility + TerrainTraceChannel from camera-forward and logs/draws results. FreeLook only. */
	void HandleTestTrace();

	/** Shared logic for speed multiplier adjustment. */
	void AdjustSpeed(float Direction);

	//~ End Input Handling

	/** Returns true if the current mode is an orbit mode. */
	bool IsInOrbitMode() const;

	/** Called when the FlightComponent finishes a flight. */
	UFUNCTION()
	void OnFlightComplete();

	/** Restore the pre-FlyTo mode after a flight that never armed or was abandoned, dropping any
	 *  queued follow-up (orbit / first-person) so it can't hijack the next flight. */
	void AbortFlightMode();

	/** After requesting a flight, detect the flight component's silent validation failures (it
	 *  returns early without broadcasting) and restore the previous mode so input isn't left
	 *  disabled with no way out. */
	void UnwindIfFlightDidNotArm();

	/** Called when a cinematic orbit's duration expires. */
	UFUNCTION()
	void OnCinematicOrbitComplete();

	UTurboTwinCameraFlightComponent* GetFlightComponent() const;
	UTurboTwinCameraEarthOrbitComponent* GetEarthOrbitComponent() const;
	UTurboTwinCameraActorOrbitComponent* GetActorOrbitComponent() const;
	UTurboTwinCameraFreeOrbitComponent* GetFreeOrbitComponent() const;

	/** Returns the active orbit component (earth, actor, or free), or nullptr if not in orbit mode. */
	UTurboTwinCameraOrbitBaseComponent* GetActiveOrbitComponent() const;

	//~ Begin FirstPerson mode helpers

	/** Lazy-spawn the FirstPerson pawn on first entry; returns the cached instance on subsequent calls. */
	ATurboTwinFirstPersonPawn* GetOrSpawnFirstPersonPawn();

	/** Fly to the FirstPerson pawn, snap to surface under current view, hide+lock the cursor. */
	void EnterFirstPersonMode();

	/** Fly from the current camera position to the target location, then enter FirstPerson mode on arrival. */
	void FlyToFirstPerson(float FlyDuration, const FRotator& LookRotation, const FVector& EndLoc);

	/** Re-possess the regular camera pawn, copy view pose back, restore cursor. */
	void ExitFirstPersonMode();

	/** First-person ACharacter pawn — spawned on first FirstPerson entry, kept across re-entries, destroyed on EndPlay. */
	UPROPERTY()
	TObjectPtr<ATurboTwinFirstPersonPawn> FirstPersonPawn;

	ATurboTwinFirstPersonPawn* PendingFirstPersonTarget = nullptr; // used to defer EnterFirstPersonMode until after a FlyTo finishes landing at the target location

	/** Camera pawn we possessed before swapping to FirstPerson — re-possessed on exit. */
	TWeakObjectPtr<APawn> CachedCameraPawn;

	//~ End FirstPerson mode helpers

	ETurboTwinCameraMode PreviousActiveMode = ETurboTwinCameraMode::FreeLook;

	/**
	 * Twin we unlocked from on MMB press in ActorOrbit; consumed by the matching
	 * release to skip the snap-back if the cursor never left that actor. Without
	 * this gate, an MMB tap in ActorOrbit would cycle Actor->Free->Actor in one
	 * frame because the trace would still hit the same twin on release.
	 * Only used when UTurboTwinSettings::bEnableOrbitPanModeSwitch is true.
	 */
	TWeakObjectPtr<ATwinActor> LastUnlockedTwin;

	//~ Begin Pending Orbit (set by FlyToTwinThenOrbit, consumed by OnFlightComplete)
	TWeakObjectPtr<AActor> PendingOrbitTarget;
	float PendingOrbitDistance = 0.0f;
	float PendingOrbitPitch = 0.0f;
	float PendingOrbitAutoRotateSpeed = 0.0f;
	float PendingOrbitDuration = 0.0f;
	//~ End Pending Orbit

	//~ Begin Enhanced Input Assets (created programmatically)

	UPROPERTY()
	TObjectPtr<UInputMappingContext> CameraMappingContext;

	UPROPERTY()
	TObjectPtr<UInputAction> MoveAction;

	UPROPERTY()
	TObjectPtr<UInputAction> LookAction;

	UPROPERTY()
	TObjectPtr<UInputAction> VerticalMoveAction;

	UPROPERTY()
	TObjectPtr<UInputAction> SpeedChangeAction;

	UPROPERTY()
	TObjectPtr<UInputAction> SpeedUpAction;

	UPROPERTY()
	TObjectPtr<UInputAction> SpeedDownAction;

	UPROPERTY()
	TObjectPtr<UInputAction> RightMouseAction;

	UPROPERTY()
	TObjectPtr<UInputAction> MiddleMouseAction;

	/** Space — FirstPerson jump. */
	UPROPERTY()
	TObjectPtr<UInputAction> JumpAction;

	/** Y-key debug action: fires Visibility + TerrainTrace line traces from camera-forward. */
	UPROPERTY()
	TObjectPtr<UInputAction> TestTraceAction;

	UPROPERTY()
	TObjectPtr<UInputAction> ToggleCommandTestAction;

	UPROPERTY()
	TObjectPtr<UInputAction> ExitOrbitAction;

	/** Escape: open the system menu. Shares the key with ExitOrbitAction. */
	UPROPERTY()
	TObjectPtr<UInputAction> OpenMenuAction;

	/** H-key: toggle all TurboTwin viewport UI on/off. */
	UPROPERTY()
	TObjectPtr<UInputAction> ToggleUIAction;

	//~ End Enhanced Input Assets

	//~ Begin Command Test Widget (C key toggle)

	void HandleToggleCommandTest();

	/** Toggle the command test widget overlay. */
	void ToggleCommandTestWidget();

	UPROPERTY()
	TObjectPtr<UCommandTestWidget> CommandTestWidget;

	TSharedPtr<SWidget> CommandTestOverlay;

	//~ End Command Test Widget
};
