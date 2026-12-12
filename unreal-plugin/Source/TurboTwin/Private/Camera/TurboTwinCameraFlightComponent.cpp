// Copyright 2026 Arvikasoft.

#include "Camera/TurboTwinCameraFlightComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "TurboTwinSubsystem.h"
#include "TwinActor.h"
#include "GeoreferencingFunctionLib.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/Engine.h"
#include "CollisionQueryParams.h"
#include "Engine/World.h"
#include "DrawDebugHelpers.h"
#include "HAL/IConsoleManager.h"
#include "EngineUtils.h"
#include "GameFramework/Volume.h"

static TAutoConsoleVariable<bool> CVarFlightDebug(
	TEXT("tt.Camera.FlightDebug"),
	false,
	TEXT("Draw the fly-to obstacle-avoidance traces and path (same as bShowDebugTraces on the flight component)."));

/** Shortest-path rotation blend using quaternion slerp. Avoids the ±180° yaw
 *  discontinuity that FMath::Lerp(FRotator) causes with component-wise interpolation. */
static FRotator SlerpRotator(const FRotator& A, const FRotator& B, float Alpha)
{
	return FQuat::Slerp(A.Quaternion(), B.Quaternion(), Alpha).Rotator();
}

/** The point StopDistance back from Centre against the horizontal approach direction, raised by
 *  ViewPitch (0 = level with Centre, 45 = looking down from 45° above, -30 = from below). */
static FVector StandoffFrom(const FVector& Centre, const FVector& HorizontalDir, float StopDistance, float ViewPitch)
{
	const float PitchRad = FMath::DegreesToRadians(FMath::Clamp(ViewPitch, -89.0f, 89.0f));
	return Centre - HorizontalDir * (StopDistance * FMath::Cos(PitchRad)) + FVector(0.0, 0.0, StopDistance * FMath::Sin(PitchRad));
}

/** Horizontal unit direction from From toward Centre; straight above it there is no approach yaw,
 *  so any side (forward) beats parking inside the mesh. */
static FVector HorizontalApproachDir(const FVector& From, const FVector& Centre)
{
	const FVector Dir = FVector(Centre.X - From.X, Centre.Y - From.Y, 0.0).GetSafeNormal();
	return Dir.IsNearlyZero() ? FVector::ForwardVector : Dir;
}

/** Ease-out E(t) on [0,1] with E(0)=0, E(1)=1, E'(1)=0 and an adjustable initial slope S=E'(0).
 *  S=2 reproduces the default quadratic ease-out 1-(1-t)^2; lowering S starts slower. Used to carry
 *  the approach's exit speed into the moving-target follow leg so the handoff doesn't jump. */
static float EaseOutWithInitialSlope(float T, float S)
{
	return (S - 2.0f) * T * T * T + (3.0f - 2.0f * S) * T * T + S * T;
}

UTurboTwinCameraFlightComponent::UTurboTwinCameraFlightComponent()
{
	// Drive the flight from a component tick in TG_PrePhysics, enabled only while a flight is live.
	// The old per-frame timer ran after the spring arm's TG_PostPhysics tick, so SetControlRotation
	// reached the camera the frame after SetActorLocation moved it — a sub-frame focus wobble on
	// fast turns. Ticking before physics lands position and rotation on the same frame.
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void UTurboTwinCameraFlightComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (bFlightActive)
	{
		UpdateFlight(DeltaTime);
	}
}

void UTurboTwinCameraFlightComponent::BeginFlightTick()
{
	bFlightActive = true;
	// Fresh velocity baseline for this flight: no previous sample yet, and the position ease starts
	// at the default quadratic ease-out until a moving-target handoff lowers it to the exit speed.
	bHasPrevFlightSample = false;
	FollowEaseSlope = 2.0f;
	SetComponentTickEnabled(true);
}

void UTurboTwinCameraFlightComponent::EndFlightTick()
{
	bFlightActive = false;
	SetComponentTickEnabled(false);
}

void UTurboTwinCameraFlightComponent::FlyToLocation(FVector Target, FRotator LookRotation, float InDuration)
{
	APawn* Pawn = Cast<APawn>(GetOwner());
	if (!Pawn)
	{
		return;
	}

	APlayerController* PC = Cast<APlayerController>(Pawn->GetController());
	if (!PC)
	{
		return;
	}

	bRotationOnly = false;
	bHasLookAtTarget = false;
	bConstantLookAt = false;
	bTrackMovingTarget = false;
	bDeferMovingTarget = false;
	bFollowPathTangent = false; // a plain fly-to is not a path fly-through
	FlyTargetTwin.Reset();
	LookAtTargetTwin.Reset();
	// Default focus behavior: steer toward the destination for the whole flight (RInterpTo per
	// tick while it has line of sight, travel direction while blocked), exactly like FlyToTwin's
	// focus feel. Without this, plain location flights freeze the start rotation for the first
	// 40% and only then slerp to LookRotation, which reads as the camera ignoring the target.
	// Callers that want different framing (FlyToTwin's twin focus, FlyToLocationWithLookAt's
	// explicit look-at) override or clear this after this call returns; LookRotation remains the
	// fallback end rotation for the no-focus paths.
	bHasFocusTarget = true;
	FocusTargetLocation = Target;
	FocusTargetActor.Reset();
	OwnerPawn = Pawn;
	OwnerController = PC;
	StartLocation = Pawn->GetActorLocation();
	TargetLocation = Target;
	StartRotation = PC->GetControlRotation();
	TargetRotation = LookRotation;
	ElapsedTime = 0.0f;
	// New flight: re-capture the terrain-floor volume ignore list, dest-underground state
	// and smoothing on the first floor tick (FlyToLocation is the single entry point for
	// every flight that runs the floor — FlyAlongPath/LookAtTarget both skip it).
	bFloorStateInitialized = false;
	// New flight: re-seed the focus-LOS debounce from this flight's first tick.
	bFocusVisibilitySeeded = false;
	FocusVisibilityFlipTimer = 0.0f;

	// Calculate flight duration
	float Distance = FVector::Dist(StartLocation, TargetLocation);
	if (InDuration <= 0.0f)
	{
		// Auto-calculate duration based on distance
		// Use logarithmic scaling for large geo-referenced worlds
		// Base: 1 second minimum, then log-scaled for distance
		if (Distance < 1000.0f)
		{
			Duration = 0.5f; // Very short distance
		}
		else
		{
			// Log-based duration: feels natural for both short and long distances
			// log10(1000) = 3, log10(100000) = 5, log10(1000000) = 6
			float LogDist = FMath::Loge(Distance / 1000.0f) + 1.0f;
			Duration = FMath::Clamp(LogDist, 0.5f, 5.0f);
		}
	}
	else
	{
		// Use the exact duration provided by the caller
		Duration = InDuration;
	}

	UWorld* World = Pawn->GetWorld();
	if (!World)
	{
		// No world — snap directly
		Pawn->SetActorLocation(Target);
		PC->SetControlRotation(LookRotation);
		OnFlightComplete.Broadcast();
		return;
	}

	// Ref-counted: take the input-ignore only when no flight already holds it, release it once.
	// Keyed off bHoldsInput (not "a flight is active") so a LookAt — which takes no hold — doesn't
	// make this FlyTo skip the hold, and a LookAt completion never releases a hold it never took.
	if (!bHoldsInput)
	{
		// Disable player input during flight to prevent interference
		PC->SetIgnoreLookInput(true);
		PC->SetIgnoreMoveInput(true);
		bHoldsInput = true;
	}

	// Probe for obstacles and build avoidance spline if needed
	if (bAvoidObstacles)
	{
		ComputeAvoidancePath(StartLocation, TargetLocation);
	}
	else
	{
		bUsingSplinePath = false;
	}

	BeginFlightTick();
}

void UTurboTwinCameraFlightComponent::FlyToGeoCoordinate(double Lat, double Lon, double Elevation, float InDuration)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		if (GEngine)
		{
			World = GEngine->GetCurrentPlayWorld();
		}
	}

	if (!World)
	{
		UE_LOG(LogTemp, Warning, TEXT("TurboTwinCameraFlightComponent::FlyToGeoCoordinate - No world available"));
		return;
	}

	// Convert geo coordinates to Unreal using WorldContext-based API
	FGeographicCoordinates GeoCoord;
	GeoCoord.Longitude = Lon;
	GeoCoord.Latitude = Lat;
	GeoCoord.Altitude = Elevation;

	FVector UnrealTarget = UCoordinateConversionLibrary::GeoToUnreal(this, GeoCoord);

	// Calculate look-at rotation from current location toward the target
	APawn* Pawn = Cast<APawn>(GetOwner());
	if (!Pawn)
	{
		return;
	}

	FVector CurrentLocation = Pawn->GetActorLocation();
	FVector Direction = (UnrealTarget - CurrentLocation).GetSafeNormal();
	FRotator LookRotation = Direction.IsNearlyZero() ? Pawn->GetActorRotation() : Direction.Rotation();

	FlyToLocation(UnrealTarget, LookRotation, InDuration);
}

void UTurboTwinCameraFlightComponent::FlyToTwin(const FString& TwinId, float InDuration, float StopDistance, bool bLookAtDestination, float ViewPitch)
{
	UTurboTwinSubsystem* TwinSubsystem = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr;
	if (!TwinSubsystem)
	{
		UE_LOG(LogTemp, Warning, TEXT("TurboTwinCameraFlightComponent::FlyToTwin - TurboTwinSubsystem not available"));
		return;
	}

	ATwinActor* TwinActor = nullptr;
	if (!TwinSubsystem->GetTwinActorInSceneById(TwinId, TwinActor) || !TwinActor)
	{
		UE_LOG(LogTemp, Warning, TEXT("TurboTwinCameraFlightComponent::FlyToTwin - Twin '%s' not found in scene"), *TwinId);
		return;
	}

	APawn* Pawn = Cast<APawn>(GetOwner());
	if (!Pawn)
	{
		return;
	}

	// Frame the twin's GEOMETRY, not its pivot. For assets authored relative to a shared USD
	// scene root the pivot sits at that root while the meshes are displaced across the level, so
	// flying to the pivot parks the camera on empty ground far from what the user clicked.
	// Falls back to the actor location when no visual model has loaded.
	FVector TwinLocation = TwinActor->GetGeometryCentreWorldLocation();
	FVector CurrentLocation = Pawn->GetActorLocation();
	StopDistance = ResolveTwinStopDistance(*TwinActor, StopDistance);

	// Helper: compute camera destination from an approach direction
	auto ComputeDestination = [&](const FVector& Dir) -> FVector
	{
		return StandoffFrom(TwinLocation, Dir, StopDistance, ViewPitch);
	};

	// Helper: check if camera position has clear line of sight to twin
	// The twin's meshes live in actors attached to it (USD instances, payloads). The trace ends at
	// their centre, so unless they are ignored it hits the twin itself and every side reads as
	// blocked.
	TArray<AActor*> TwinParts;
	TwinActor->GetAttachedActors(TwinParts, /*bResetArray=*/true, /*bRecursivelyIncludeAttachedActors=*/true);
	UWorld* World = Pawn->GetWorld();
	auto IsClearLineOfSight = [&](const FVector& CamPos) -> bool
	{
		if (!World) return true; // No world = assume clear
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(CameraFocusValidation), true);
		Params.AddIgnoredActor(GetOwner());
		Params.AddIgnoredActor(TwinActor);
		Params.AddIgnoredActors(TwinParts);
		return !World->LineTraceSingleByChannel(Hit, CamPos, TwinLocation, ECC_Visibility, Params);
	};

	// Primary direction: from camera toward twin (existing behavior)
	FVector HorizontalDir = (TwinLocation - CurrentLocation);
	HorizontalDir.Z = 0.0f;
	HorizontalDir = HorizontalDir.GetSafeNormal();

	// Check if camera is closer than StopDistance (will need to move backward)
	float CurrentDistance = FVector::Dist(CurrentLocation, TwinLocation);
	bool bMovingBackward = (StopDistance > 0.0f && CurrentDistance < StopDistance);

	// Check if camera is already looking at the twin (within 45 degrees)
	bool bAlreadyLookingAtTwin = false;
	APlayerController* PC = Cast<APlayerController>(Pawn->GetController());
	if (PC && bMovingBackward)
	{
		FVector CameraForward = PC->GetControlRotation().Vector();
		FVector DirToTwin = (TwinLocation - CurrentLocation).GetSafeNormal();
		float DotProduct = FVector::DotProduct(CameraForward, DirToTwin);
		// cos(45°) ≈ 0.707, so if dot > 0.707, angle < 45°
		bAlreadyLookingAtTwin = (DotProduct > 0.707f);
		UE_LOG(LogTemp, Log, TEXT("FlyToTwin: Camera forward dot twin dir = %.2f, bAlreadyLookingAtTwin=%d"),
			DotProduct, bAlreadyLookingAtTwin ? 1 : 0);
	}

	FVector Destination = TwinLocation;
	if (StopDistance > 0.0f && !HorizontalDir.IsNearlyZero())
	{
		Destination = ComputeDestination(HorizontalDir);

		// Validate: check if destination has clear line of sight to twin
		if (!IsClearLineOfSight(Destination))
		{
			// Try the approach directions nearest the camera's own first, so a blocked near
			// side lands on the closest clear side (a fixed East-first compass order parked
			// the camera on the far side of the twin).
			static const float YawOffsets[7] = { 45.0f, -45.0f, 90.0f, -90.0f, 135.0f, -135.0f, 180.0f };

			const FVector PrimaryDir = HorizontalDir;
			bool bFoundClear = false;
			for (const float Offset : YawOffsets)
			{
				const FVector Dir = PrimaryDir.RotateAngleAxis(Offset, FVector::UpVector);
				FVector CandidateDest = ComputeDestination(Dir);
				if (IsClearLineOfSight(CandidateDest))
				{
					Destination = CandidateDest;
					HorizontalDir = Dir;
					bFoundClear = true;
					UE_LOG(LogTemp, Log, TEXT("FlyToTwin: Found clear approach direction %s for twin '%s'"),
						*Dir.ToString(), *TwinId);
					break;
				}
			}

			if (!bFoundClear)
			{
				UE_LOG(LogTemp, Warning, TEXT("FlyToTwin: No clear direction found for twin '%s', using original (obstacle avoidance will handle)"),
					*TwinId);
			}
		}
	}

	// Compute look rotation: face the twin if requested, otherwise face the travel direction
	FRotator LookRotation;
	if (bLookAtDestination)
	{
		FVector LookDir = (TwinLocation - Destination).GetSafeNormal();
		if (LookDir.IsNearlyZero())
		{
			// Camera at same position as twin - look in the approach direction with downward pitch
			LookDir = HorizontalDir.IsNearlyZero() ? FVector::ForwardVector : HorizontalDir;
			LookRotation = LookDir.Rotation();
			LookRotation.Pitch = -30.0f; // Look slightly down
		}
		else
		{
			LookRotation = LookDir.Rotation();
		}
		UE_LOG(LogTemp, Log, TEXT("FlyToTwin: bLookAtDestination=true, LookDir=%s, LookRotation=%s, TwinLoc=%s, Dest=%s, bMovingBackward=%d"),
			*LookDir.ToString(), *LookRotation.ToString(), *TwinLocation.ToString(), *Destination.ToString(), bMovingBackward ? 1 : 0);
	}
	else
	{
		FVector TravelDir = (Destination - CurrentLocation).GetSafeNormal();
		LookRotation = TravelDir.IsNearlyZero() ? Pawn->GetActorRotation() : TravelDir.Rotation();
		UE_LOG(LogTemp, Log, TEXT("FlyToTwin: bLookAtDestination=false, using travel direction"));
	}

	// When moving backward AND camera is already looking at the twin, keep looking at the twin
	// during the entire flight - no rotation blending, just always face the target
	if (bMovingBackward && bAlreadyLookingAtTwin && bLookAtDestination)
	{
		UE_LOG(LogTemp, Log, TEXT("FlyToTwin: Moving backward while already facing twin - constant look-at"));

		// Use the final look-at rotation (from destination to twin) as target
		FlyToLocation(Destination, LookRotation, InDuration);

		// Enable constant look-at: camera always faces the twin directly (no blending).
		// The default destination focus FlyToLocation just set would aim at the standoff point
		// instead of the twin, so clear it: constant look-at owns the rotation here.
		bHasFocusTarget = false;
		FocusTargetActor.Reset();
		bHasLookAtTarget = true;
		bConstantLookAt = true;
		LookAtTargetLocation = TwinLocation;
		LookAtTargetTwin = TwinActor;
	}
	else
	{
		FlyToLocation(Destination, LookRotation, InDuration);

		// Enable dynamic focus: look at twin when LOS is clear
		if (bLookAtDestination)
		{
			bHasFocusTarget = true;
			FocusTargetLocation = TwinLocation;
			FocusTargetActor = TwinActor;
		}
	}

	if (bLookAtDestination)
	{
		DeferMovingTargetTracking(*TwinActor, HorizontalDir, StopDistance, ViewPitch); // the (possibly LOS-adjusted) approach direction
	}
}

void UTurboTwinCameraFlightComponent::DeferMovingTargetTracking(ATwinActor& Twin, const FVector& ApproachDir, float StopDistance, float ViewPitch)
{
	// Moving-target tracking: if this twin can move (mobile/dynamic), keep re-deriving the
	// flight destination from its live location so the camera converges on where the truck
	// actually is — not the frozen spot it occupied at request time. Static twins don't move,
	// so they're skipped (and keep obstacle-avoidance splines).
	//
	// Tracking has to drop the avoidance spline (a baked path can't follow a moving target),
	// so DON'T engage it up front — that made the whole flight a straight Lerp that clipped
	// through terrain. Instead DEFER it: keep the terrain-following spline (already built by
	// FlyToLocation -> ComputeAvoidancePath) for the long approach, and let UpdateFlight hand
	// off to live tracking once the camera closes on the twin ("keep the path until we get
	// close, then drop it and follow").
	if (StopDistance <= 0.0f || ApproachDir.IsNearlyZero() || Twin.GetLocationMode() == ETTcLocationModeType::Static)
	{
		return;
	}
	FlyTargetTwin = &Twin;
	FocusTargetActor = &Twin;               // UpdateFlight focuses the live twin: keep it out of the LOS trace
	FlyTargetApproachDir = ApproachDir;
	FlyTargetStopDistance = StopDistance;
	FlyTargetViewPitch = ViewPitch;
	bDeferMovingTarget = true;              // ride the spline first; hand off near the twin
	bTrackMovingTarget = false;
	UE_LOG(LogTemp, Log, TEXT("CameraFlight: mobile twin '%s' — terrain-following approach, deferred live tracking (handoff at x%.1f stop dist)"),
		*Twin.GetTwinId(), MovingTargetHandoffDistanceFactor);
}

void UTurboTwinCameraFlightComponent::FlyToLocationWithLookAt(FVector FlyTarget, FVector InLookAtTarget, float InDuration, float InLookAtBlendStart)
{
	APawn* Pawn = Cast<APawn>(GetOwner());
	if (!Pawn)
	{
		return;
	}

	FVector CurrentLocation = Pawn->GetActorLocation();
	FVector TravelDir = (FlyTarget - CurrentLocation).GetSafeNormal();
	FRotator TravelRotation = TravelDir.IsNearlyZero() ? Pawn->GetActorRotation() : TravelDir.Rotation();

	// Store look-at state before calling FlyToLocation (which resets bHasLookAtTarget)
	FVector StoredLookAtTarget = InLookAtTarget;
	float StoredBlendStart = FMath::Clamp(InLookAtBlendStart, 0.0f, 1.0f);

	// Use travel direction as the initial/target rotation — the look-at blend overrides this during flight
	FlyToLocation(FlyTarget, TravelRotation, InDuration);

	// Set look-at state after FlyToLocation (which clears bHasLookAtTarget). Before the blend
	// point this is a normal fly-to: keep the destination focus FlyToLocation just set, and the
	// look-at block in UpdateFlight takes over at LookAtBlendStart. Clearing the focus here froze
	// the start rotation for the first 40%, so the camera could fly backwards or sideways.
	// Blend 1.0 ("look on arrival") keeps the no-focus slerp so the final view is reached smoothly.
	if (StoredBlendStart >= 1.0f)
	{
		bHasFocusTarget = false;
		FocusTargetActor.Reset();
	}
	bHasLookAtTarget = true;
	LookAtTargetLocation = StoredLookAtTarget;
	LookAtBlendStart = StoredBlendStart;

	// Compute the final rotation (facing look-at target from the destination)
	FVector LookDir = (StoredLookAtTarget - FlyTarget).GetSafeNormal();
	if (!LookDir.IsNearlyZero())
	{
		TargetRotation = LookDir.Rotation();
	}
}

void UTurboTwinCameraFlightComponent::FlyAlongPath(const TArray<FVector>& Waypoints, float InDuration)
{
	APawn* Pawn = Cast<APawn>(GetOwner());
	if (!Pawn)
	{
		return;
	}
	APlayerController* PC = Cast<APlayerController>(Pawn->GetController());
	if (!PC)
	{
		return;
	}

	// Degrade gracefully: nothing to fly, or a single point = a plain fly-to.
	if (Waypoints.Num() == 0)
	{
		return;
	}
	if (Waypoints.Num() == 1)
	{
		const FVector Dir = (Waypoints[0] - Pawn->GetActorLocation()).GetSafeNormal();
		const FRotator Look = Dir.IsNearlyZero() ? PC->GetControlRotation() : Dir.Rotation();
		FlyToLocation(Waypoints[0], Look, InDuration);
		return;
	}

	// FlyAlongPath drives its own continuous tangent look — clear every other
	// framing mode so a leftover focus/look-at target doesn't fight it.
	bRotationOnly = false;
	bHasFocusTarget = false;
	FocusTargetActor.Reset();
	bHasLookAtTarget = false;
	bConstantLookAt = false;
	bTrackMovingTarget = false;
	bDeferMovingTarget = false;
	FlyTargetTwin.Reset();
	bFollowPathTangent = true;

	OwnerPawn = Pawn;
	OwnerController = PC;
	ElapsedTime = 0.0f;

	// Build the flight spline straight through the authored waypoints. No terrain
	// avoidance/snap: an authored path may run underground (a drift/decline), and
	// snapping it to the surface would break that — matches the web/Bevy verb.
	// Control points = the camera's CURRENT position (so it flies ONTO the path instead
	// of teleporting to Waypoints[0] on frame 1) followed by the authored waypoints,
	// skipping any point coincident with the previous one (a duplicate InVal would break
	// the curve).
	TArray<FVector> Pts;
	Pts.Reserve(Waypoints.Num() + 1);
	Pts.Add(Pawn->GetActorLocation());
	for (const FVector& W : Waypoints)
	{
		if (!W.Equals(Pts.Last(), 1.0f))
		{
			Pts.Add(W);
		}
	}
	if (Pts.Num() < 2)
	{
		// Camera is already on the only distinct waypoint — nothing to fly through.
		const FVector Dir = (Waypoints.Last() - Pawn->GetActorLocation()).GetSafeNormal();
		bFollowPathTangent = false;
		FlyToLocation(Waypoints.Last(), Dir.IsNearlyZero() ? PC->GetControlRotation() : Dir.Rotation(), InDuration);
		return;
	}
	const int32 N = Pts.Num();

	FlightSpline.Reset();
	FlightSpline.Points.SetNum(N);
	// Chord-length parameterization: InVal proportional to cumulative distance along the
	// polyline, not a uniform i/(N-1). Uniform spacing over unevenly-spaced waypoints
	// makes the Catmull-Rom (CIM_CurveAuto) overshoot; chord-length keeps it well-behaved.
	TArray<float> Cum;
	Cum.SetNumZeroed(N);
	for (int32 i = 1; i < N; ++i)
	{
		Cum[i] = Cum[i - 1] + FVector::Dist(Pts[i - 1], Pts[i]);
	}
	const float TotalLen = Cum[N - 1];
	for (int32 i = 0; i < N; ++i)
	{
		FlightSpline.Points[i].InVal = (TotalLen > KINDA_SMALL_NUMBER)
			? Cum[i] / TotalLen
			: static_cast<float>(i) / static_cast<float>(N - 1);
		FlightSpline.Points[i].OutVal = Pts[i];
		FlightSpline.Points[i].InterpMode = CIM_CurveAuto; // smooth Catmull-Rom-style curve
	}
	FlightSpline.AutoSetTangents();
	BuildArcLengthLUT();
	bUsingSplinePath = true;

	StartLocation = Pts[0];          // the camera's current position (lead-in start)
	TargetLocation = Pts[N - 1];     // the last authored waypoint
	StartRotation = PC->GetControlRotation();

	// Final rotation = horizon-leveled tangent at the end of the path.
	FVector EndTangent = FlightSpline.EvalDerivative(1.0f, FVector::ZeroVector);
	EndTangent.Z = 0.0f;
	TargetRotation = EndTangent.IsNearlyZero() ? StartRotation : EndTangent.GetSafeNormal().Rotation();

	// Whole-path duration at constant speed. When unset, derive from the full polyline
	// length (incl. the lead-in) at ~30 m/s cruise (3000 uu/s), clamped 1..180 s.
	if (InDuration <= 0.0f)
	{
		Duration = FMath::Clamp(TotalLen / 3000.0f, 1.0f, 180.0f);
	}
	else
	{
		Duration = InDuration;
	}

	UWorld* World = Pawn->GetWorld();
	if (!World)
	{
		// No world — snap to the end of the path.
		Pawn->SetActorLocation(TargetLocation);
		PC->SetControlRotation(TargetRotation);
		bUsingSplinePath = false;
		bFollowPathTangent = false;
		FlightSpline.Reset();
		ArcLengthLUT.Empty();
		OnFlightComplete.Broadcast();
		return;
	}

	// Ref-counted input ignore: take it only when no flight already holds it (see FlyToLocation).
	if (!bHoldsInput)
	{
		PC->SetIgnoreLookInput(true);
		PC->SetIgnoreMoveInput(true);
		bHoldsInput = true;
	}

	UE_LOG(LogTemp, Log, TEXT("CameraFlight: FlyAlongPath %d waypoints over %.1fs"), Waypoints.Num(), Duration);

	BeginFlightTick();
}

void UTurboTwinCameraFlightComponent::FlyToTwinLookAtTwin(const FString& FlyTwinId, const FString& LookAtTwinId, float InDuration, float InLookAtBlendStart, float StopDistance, bool bLookAtDestination, float ViewPitch)
{
	UTurboTwinSubsystem* TwinSubsystem = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr;
	if (!TwinSubsystem)
	{
		UE_LOG(LogTemp, Warning, TEXT("TurboTwinCameraFlightComponent::FlyToTwinLookAtTwin - TurboTwinSubsystem not available"));
		return;
	}

	ATwinActor* FlyTwinActor = nullptr;
	if (!TwinSubsystem->GetTwinActorInSceneById(FlyTwinId, FlyTwinActor) || !FlyTwinActor)
	{
		UE_LOG(LogTemp, Warning, TEXT("TurboTwinCameraFlightComponent::FlyToTwinLookAtTwin - Fly twin '%s' not found"), *FlyTwinId);
		return;
	}

	ATwinActor* LookAtTwinActor = nullptr;
	if (!TwinSubsystem->GetTwinActorInSceneById(LookAtTwinId, LookAtTwinActor) || !LookAtTwinActor)
	{
		UE_LOG(LogTemp, Warning, TEXT("TurboTwinCameraFlightComponent::FlyToTwinLookAtTwin - LookAt twin '%s' not found"), *LookAtTwinId);
		return;
	}

	FlyToTwinWithLookAt(*FlyTwinActor, LookAtTwinActor->GetGeometryCentreWorldLocation(), LookAtTwinActor, InDuration, InLookAtBlendStart, StopDistance, ViewPitch);
}

void UTurboTwinCameraFlightComponent::FlyToTwinLookAtLocation(const FString& FlyTwinId, double LookAtLat, double LookAtLon, double LookAtElevation, float InDuration, float InLookAtBlendStart, float StopDistance, bool bLookAtDestination, float ViewPitch)
{
	UTurboTwinSubsystem* TwinSubsystem = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr;
	if (!TwinSubsystem)
	{
		UE_LOG(LogTemp, Warning, TEXT("TurboTwinCameraFlightComponent::FlyToTwinLookAtLocation - TurboTwinSubsystem not available"));
		return;
	}

	ATwinActor* FlyTwinActor = nullptr;
	if (!TwinSubsystem->GetTwinActorInSceneById(FlyTwinId, FlyTwinActor) || !FlyTwinActor)
	{
		UE_LOG(LogTemp, Warning, TEXT("TurboTwinCameraFlightComponent::FlyToTwinLookAtLocation - Fly twin '%s' not found"), *FlyTwinId);
		return;
	}

	// Convert look-at geo coordinate to Unreal
	FGeographicCoordinates GeoCoord;
	GeoCoord.Longitude = LookAtLon;
	GeoCoord.Latitude = LookAtLat;
	GeoCoord.Altitude = LookAtElevation;
	FVector LookAtUnreal = UCoordinateConversionLibrary::GeoToUnreal(this, GeoCoord);

	FlyToTwinWithLookAt(*FlyTwinActor, LookAtUnreal, nullptr, InDuration, InLookAtBlendStart, StopDistance, ViewPitch);
}

void UTurboTwinCameraFlightComponent::FlyToTwinWithLookAt(ATwinActor& FlyTwin, const FVector& LookAt, ATwinActor* LookAtTwin, float InDuration, float InLookAtBlendStart, float StopDistance, float ViewPitch)
{
	const APawn* Pawn = Cast<APawn>(GetOwner());
	if (!Pawn)
	{
		return;
	}

	const FVector Centre = FlyTwin.GetGeometryCentreWorldLocation();
	const FVector ApproachDir = HorizontalApproachDir(Pawn->GetActorLocation(), Centre);
	StopDistance = ResolveTwinStopDistance(FlyTwin, StopDistance);
	FlyToLocationWithLookAt(StandoffFrom(Centre, ApproachDir, StopDistance, ViewPitch), LookAt, InDuration, InLookAtBlendStart);

	// Either twin may be moving: UpdateFlight steers at the look twin's live centre and, for a
	// mobile fly twin, converges on where it is at arrival rather than where it was at request time.
	LookAtTargetTwin = LookAtTwin;
	DeferMovingTargetTracking(FlyTwin, ApproachDir, StopDistance, ViewPitch);
}

float UTurboTwinCameraFlightComponent::ResolveTwinStopDistance(const ATwinActor& Twin, float StopDistance) const
{
	if (StopDistance > 0.0f)
	{
		return StopDistance;
	}

	// No StopDistance was resolved upstream: fall back to the twin's visual-model bounding box
	// instead of centering on the twin. A consumer may resolve StopDistance from the twin's DTDL
	// "radius" property, but that syncs asynchronously from the Spacetime tables and may not be
	// populated on the first focus after connect (or the DTDL has none) — in which case
	// StopDistance arrives as 0 and the camera ends inside the mesh. The bounding box is available
	// as soon as the mesh is in the scene, independent of Spacetime sync. Shares one bounds definition
	// with GetGeometryCentreWorldLocation, so the radius and the point it is measured around can
	// never disagree.
	const FBox MeshBounds = Twin.GetGeometryWorldBounds();
	const float BoundingRadius = MeshBounds.IsValid ? static_cast<float>(MeshBounds.GetExtent().Size()) : 0.0f;
	if (BoundingRadius > KINDA_SMALL_NUMBER)
	{
		StopDistance = BoundingRadius * BoundsFallbackStopDistanceMultiplier;
		UE_LOG(LogTemp, Log, TEXT("CameraFlight: No StopDistance for twin '%s': derived %.1f from model bounding radius %.1f (x%.2f)"),
			*Twin.GetTwinId(), StopDistance, BoundingRadius, BoundsFallbackStopDistanceMultiplier);
		return StopDistance;
	}

	// Bounds fallback could not produce a usable distance either. This is the silent failure that
	// frames the camera from inside the mesh: log it so the root cause (visual model not spawned
	// yet, or zero-extent bounds) is visible in the runtime log.
	UE_LOG(LogTemp, Warning, TEXT("CameraFlight: No StopDistance and no usable model bounds for twin '%s' (visual model %s); centering on twin origin, framing may end up inside the mesh."),
		*Twin.GetTwinId(), Twin.GetVisualModelActor() ? TEXT("present but zero-extent bounds") : TEXT("not loaded yet"));
	return 0.0f;
}

FVector UTurboTwinCameraFlightComponent::GetTwinStandoffLocation(const ATwinActor& Twin, const FVector& From, float StopDistance, float ViewPitch) const
{
	const FVector Centre = Twin.GetGeometryCentreWorldLocation();
	return StandoffFrom(Centre, HorizontalApproachDir(From, Centre), ResolveTwinStopDistance(Twin, StopDistance), ViewPitch);
}

void UTurboTwinCameraFlightComponent::LookAtTarget(FVector Target, float InDuration)
{
	APawn* Pawn = Cast<APawn>(GetOwner());
	if (!Pawn)
	{
		return;
	}

	APlayerController* PC = Cast<APlayerController>(Pawn->GetController());
	if (!PC)
	{
		return;
	}

	FVector CurrentLocation = Pawn->GetActorLocation();
	FVector Direction = (Target - CurrentLocation).GetSafeNormal();
	if (Direction.IsNearlyZero())
	{
		return;
	}

	bRotationOnly = true;
	// Clear flags a previous flight may have left behind: a stale focus target would skip the
	// final rotation snap on completion, and a stale constant look-at would override the slerp.
	bHasFocusTarget = false;
	FocusTargetActor.Reset();
	bHasLookAtTarget = false;
	bConstantLookAt = false;
	bFollowPathTangent = false;
	// A LookAt is rotation-only; clear moving-target state a previous flight may have left so a
	// direct (Blueprint) LookAt during one doesn't keep re-deriving a destination from the twin.
	bTrackMovingTarget = false;
	bDeferMovingTarget = false;
	FlyTargetTwin.Reset();
	OwnerPawn = Pawn;
	OwnerController = PC;
	StartLocation = CurrentLocation;
	TargetLocation = CurrentLocation; // No position change
	StartRotation = PC->GetControlRotation();
	TargetRotation = Direction.Rotation();
	ElapsedTime = 0.0f;
	Duration = FMath::Max(InDuration, 0.05f);
	bUsingSplinePath = false;

	UWorld* World = Pawn->GetWorld();
	if (!World)
	{
		PC->SetControlRotation(TargetRotation);
		OnFlightComplete.Broadcast();
		return;
	}

	BeginFlightTick();
}

void UTurboTwinCameraFlightComponent::LookAtTwin(const FString& TwinId, float InDuration)
{
	UTurboTwinSubsystem* TwinSubsystem = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr;
	if (!TwinSubsystem)
	{
		UE_LOG(LogTemp, Warning, TEXT("TurboTwinCameraFlightComponent::LookAtTwin - TurboTwinSubsystem not available"));
		return;
	}

	ATwinActor* TwinActor = nullptr;
	if (!TwinSubsystem->GetTwinActorInSceneById(TwinId, TwinActor) || !TwinActor)
	{
		UE_LOG(LogTemp, Warning, TEXT("TurboTwinCameraFlightComponent::LookAtTwin - Twin '%s' not found in scene"), *TwinId);
		return;
	}

	// Look at the geometry, not the pivot — otherwise the camera turns toward empty ground for
	// twins whose meshes are authored relative to a shared scene root.
	LookAtTarget(TwinActor->GetGeometryCentreWorldLocation(), InDuration);
}

void UTurboTwinCameraFlightComponent::LookAtGeoCoordinate(double Lat, double Lon, double Elevation, float InDuration)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		if (GEngine)
		{
			World = GEngine->GetCurrentPlayWorld();
		}
	}

	if (!World)
	{
		UE_LOG(LogTemp, Warning, TEXT("TurboTwinCameraFlightComponent::LookAtGeoCoordinate - No world available"));
		return;
	}

	FGeographicCoordinates GeoCoord;
	GeoCoord.Longitude = Lon;
	GeoCoord.Latitude = Lat;
	GeoCoord.Altitude = Elevation;

	FVector UnrealTarget = UCoordinateConversionLibrary::GeoToUnreal(this, GeoCoord);
	LookAtTarget(UnrealTarget, InDuration);
}

void UTurboTwinCameraFlightComponent::CancelFlight()
{
	// Re-enable player input only if THIS flight held it (ref-counted; a LookAt holds nothing, and
	// an idle cancel must not release someone else's hold).
	APlayerController* Controller = OwnerController.Get();
	if (Controller && bHoldsInput)
	{
		Controller->SetIgnoreLookInput(false);
		Controller->SetIgnoreMoveInput(false);
	}
	bHoldsInput = false;

	EndFlightTick();
	bRotationOnly = false;
	bHasLookAtTarget = false;
	bUsingSplinePath = false;
	bFollowPathTangent = false;
	FlightSpline.Reset();
	ArcLengthLUT.Empty();
	bTrackMovingTarget = false;
	bDeferMovingTarget = false;
	FlyTargetTwin.Reset();
}

bool UTurboTwinCameraFlightComponent::IsFlying() const
{
	return bFlightActive;
}

void UTurboTwinCameraFlightComponent::UpdateFlight(float InDeltaTime)
{
	APawn* Pawn = OwnerPawn.Get();
	APlayerController* Controller = OwnerController.Get();

	if (!Pawn || !Controller)
	{
		// Lost references — abort, giving back the input this flight held (if it took one).
		if (Controller && bHoldsInput)
		{
			Controller->SetIgnoreLookInput(false);
			Controller->SetIgnoreMoveInput(false);
		}
		bHoldsInput = false;
		EndFlightTick();
		return;
	}

	// Clamp the delta the flight integrates: the first tick after a FlyTo ran ComputeAvoidancePath
	// synchronously (so that frame's delta reflects the cost), and a mid-flight streaming hitch
	// spikes it the same way. The ease-out is fastest at Alpha=0, so an un-clamped delta lurches
	// the camera; the clamp also steadies the RInterpTo rotation and the terrain-floor smoothing,
	// which read DeltaTime below.
	const float DeltaTime = FMath::Min(InDeltaTime, MaxFlightFrameDelta);
	ElapsedTime += DeltaTime;

	// Track the camera's recent speed (from the position the flight set last frame) so the
	// moving-target handoff below can start the follow leg at that speed instead of jumping.
	const FVector FlightPosNow = Pawn->GetActorLocation();
	float LastFlightSpeed = 0.0f;
	if (bHasPrevFlightSample && DeltaTime > KINDA_SMALL_NUMBER)
	{
		LastFlightSpeed = FVector::Dist(FlightPosNow, PrevFlightLocation) / DeltaTime;
	}
	PrevFlightLocation = FlightPosNow;
	bHasPrevFlightSample = true;

	// Deferred moving-target handoff: while approaching a dynamic twin the camera rides the
	// terrain-following avoidance spline. Keep aiming at the twin's live position during that
	// approach, and once the camera closes to MovingTargetHandoffDistanceFactor * stop distance
	// (or the scripted approach is nearly done, as a safety net for a fast-fleeing target),
	// drop the spline and switch to live tracking so it converges on where the twin is NOW.
	if (bDeferMovingTarget && FlyTargetTwin.IsValid())
	{
		const AActor* FlyTarget = FlyTargetTwin.Get();
		const ATwinActor* FlyTwin = Cast<const ATwinActor>(FlyTarget);
		const FVector TwinNow = FlyTwin ? FlyTwin->GetGeometryCentreWorldLocation() : FlyTarget->GetActorLocation();

		// Keep looking at the twin's live position even during the spline approach.
		FocusTargetLocation = TwinNow;

		const FVector CamNow = Pawn->GetActorLocation();
		const float DistToTwin = FVector::Dist(CamNow, TwinNow);
		const float HandoffDist = FlyTargetStopDistance * FMath::Max(MovingTargetHandoffDistanceFactor, 1.0f);
		const float ApproachAlpha = (Duration > KINDA_SMALL_NUMBER) ? FMath::Clamp(ElapsedTime / Duration, 0.0f, 1.0f) : 1.0f;

		if (DistToTwin <= HandoffDist || ApproachAlpha >= 0.85f)
		{
			bDeferMovingTarget = false;
			bTrackMovingTarget = true;
			bUsingSplinePath = false;               // live tracking can't ride a baked spline
			FlightSpline.Reset();
			ArcLengthLUT.Empty();
			// Re-baseline the lerp so the follow leg eases from the CURRENT camera position (and
			// rotation) to the live target instead of snapping back onto the old (spline) timeline.
			StartLocation = CamNow;
			StartRotation = Controller->GetControlRotation();
			ElapsedTime = 0.0f;
			Duration = FMath::Max(MovingTargetFollowDuration, 0.1f);
			// Start the follow leg at the approach's exit speed, not the ease-out's fast peak: pick the
			// cubic ease-out's initial slope so its opening speed matches LastFlightSpeed, clamped to
			// [0, 2] (2 = the default quadratic ease-out, so the handoff only ever starts slower).
			const FVector FollowTarget = StandoffFrom(TwinNow, FlyTargetApproachDir, FlyTargetStopDistance, FlyTargetViewPitch);
			const float FollowDist = FVector::Dist(CamNow, FollowTarget);
			FollowEaseSlope = (FollowDist > KINDA_SMALL_NUMBER)
				? FMath::Clamp(LastFlightSpeed * Duration / FollowDist, 0.0f, 2.0f)
				: 2.0f;
			// Alpha restarts at 0, so move a FlyAndLookAt blend point onto the follow leg: one the
			// approach already passed stays engaged instead of swinging back to the fly twin.
			if (bHasLookAtTarget && LookAtBlendStart < 1.0f)
			{
				LookAtBlendStart = FMath::Max(0.0f, (LookAtBlendStart - ApproachAlpha) / FMath::Max(1.0f - ApproachAlpha, KINDA_SMALL_NUMBER));
			}
			UE_LOG(LogTemp, Log, TEXT("CameraFlight: moving-target handoff at dist=%.0f (radius=%.0f) — live tracking engaged"),
				DistToTwin, HandoffDist);
		}
	}

	// Moving-target tracking: re-derive the destination (and focus) from the twin's live
	// position so the flight converges on where it is NOW, not where it was at request time.
	// The approach direction is kept fixed so the standoff follows the twin without swinging.
	if (bTrackMovingTarget && FlyTargetTwin.IsValid())
	{
		// FlyTargetTwin is a generic AActor (the flight API accepts non-twin targets), so only
		// twins get the geometry-centred point; anything else keeps its actor location.
		const AActor* FlyTarget = FlyTargetTwin.Get();
		const ATwinActor* FlyTwin = Cast<const ATwinActor>(FlyTarget);
		const FVector TwinNow = FlyTwin ? FlyTwin->GetGeometryCentreWorldLocation() : FlyTarget->GetActorLocation();
		TargetLocation = StandoffFrom(TwinNow, FlyTargetApproachDir, FlyTargetStopDistance, FlyTargetViewPitch);
		FocusTargetLocation = TwinNow;
	}

	// Look-at target: a twin is faced where it is now, and the flight ends on the view from the
	// (possibly live) destination toward it.
	if (bHasLookAtTarget)
	{
		if (const ATwinActor* LookTwin = LookAtTargetTwin.Get())
		{
			LookAtTargetLocation = LookTwin->GetGeometryCentreWorldLocation();
		}
		const FVector FinalLookDir = (LookAtTargetLocation - TargetLocation).GetSafeNormal();
		if (!FinalLookDir.IsNearlyZero())
		{
			TargetRotation = FinalLookDir.Rotation();
		}
	}

	// Cinematic easing: responsive start, smooth deceleration at the end
	float Alpha = FMath::Clamp(ElapsedTime / Duration, 0.0f, 1.0f);


	// Quadratic ease-out: fast start, gentle slow-down at end
	// Formula: 1 - (1 - t)^2
	float EasedAlpha = 1.0f - FMath::Pow(1.0f - Alpha, 2.0f);

	// Rotation: same easing but slightly ahead so camera turns early
	float RotationT = FMath::Min(Alpha * 1.2f, 1.0f);
	float RotationAlpha = 1.0f - FMath::Pow(1.0f - RotationT, 2.0f);

	FVector NewLocation = FVector::Zero();
	// Interpolate location (skip for rotation-only LookAt)
	if (!bRotationOnly)
	{
		if (bUsingSplinePath)
		{
			// FlyAlongPath travels at constant arc-length speed (linear time -> arc length
			// via the LUT), as documented; the avoidance spline keeps the ease-out so it
			// still decelerates into the destination.
			const float SplineInput = bFollowPathTangent ? Alpha : EasedAlpha;
			float SplineParam = EvalArcLengthLUT(SplineInput);
			NewLocation = FlightSpline.Eval(SplineParam, FVector::ZeroVector);
		}
		else
		{
			// FollowEaseSlope is 2.0 for every normal lerp (identical to EasedAlpha's quadratic
			// ease-out); the moving-target handoff lowers it so the follow leg opens at the
			// approach's exit speed instead of the ease-out's fast peak.
			const float LerpEased = EaseOutWithInitialSlope(Alpha, FollowEaseSlope);
			NewLocation = FMath::Lerp(StartLocation, TargetLocation, LerpEased);
		}

		// Per-tick anti-penetration floor (mirror of the Bevy fix). The baked
		// avoidance spline linearly interpolates clearance between waypoints, so
		// over a convex summit it cuts the corner and the camera clips the peak
		// ("clips at the top passing over, fine climbing up"). Re-clamp Z above the
		// LIVE ground under the camera by TerrainFloorClearance, faded to zero at
		// the endpoints (so a low destination framing is still reached), and
		// skipped when the destination sits below its own surface (a tunnel, where
		// a floor would trap the camera above the roof). No-op if the down-trace
		// misses (no-collision terrain — the ComputeAvoidancePath "Down[] no hit"
		// logs then say so, and the fix must be terrain collision, not this code).
		// Skipped for FlyAlongPath: an authored path is flown as-authored (it may
		// run underground), so clamping it up would break the intended route.
		if (bEnableTerrainFloor && !bFollowPathTangent)
		{
			// One-time per-flight capture. TargetLocation is fixed for the flight (a
			// moving-target follow only re-derives a surface standoff point, never a
			// tunnel), so the dest-underground probe and the AVolume ignore list are
			// computed once here instead of every tick.
			if (!bFloorStateInitialized)
			{
				FloorIgnoredVolumes.Reset();
				if (UWorld* World = GetWorld())
				{
					for (TActorIterator<AVolume> It(World); It; ++It)
					{
						FloorIgnoredVolumes.Add(*It);
					}
				}
				// TraceGroundBelow reads FloorIgnoredVolumes, so populate it first.
				float DestGroundZ = 0.0f;
				bFloorDestUnderground =
					TraceGroundBelow(TargetLocation, DestGroundZ) && (TargetLocation.Z < DestGroundZ);
				bFloorSmoothingValid = false;
				bFloorStateInitialized = true;
			}

			float GroundZ = 0.0f;
			if (!bFloorDestUnderground && TraceGroundBelow(NewLocation, GroundZ))
			{
				// Ease the floor toward the live ground rather than snapping to it: the
				// raw trace jumps as Cesium tile LODs swap and facets change under the
				// camera, which otherwise jolts the clamp frame-to-frame.
				if (!bFloorSmoothingValid)
				{
					FloorSmoothedGroundZ = GroundZ;
					bFloorSmoothingValid = true;
				}
				else
				{
					const float LerpAlpha = FMath::Clamp((1.0f / 60.0f) * TerrainFloorSmoothingSpeed, 0.0f, 1.0f);
					FloorSmoothedGroundZ = FMath::Lerp(FloorSmoothedGroundZ, GroundZ, LerpAlpha);
				}

				const float EdgeFrac = FMath::Max(TerrainFloorEdgeFraction, KINDA_SMALL_NUMBER);
				const float Edge = FMath::Clamp(FMath::Min(Alpha, 1.0f - Alpha) / EdgeFrac, 0.0f, 1.0f);
				const float FloorZ = FloorSmoothedGroundZ + TerrainFloorClearance * Edge;
				if (NewLocation.Z < FloorZ)
				{
					NewLocation.Z = FloorZ;
				}
			}
			else
			{
				// Trace missed (or dest is underground): re-seed the smoothing next time
				// ground is found so a stale height isn't lerped across the gap.
				bFloorSmoothingValid = false;
			}
		}

		Pawn->SetActorLocation(NewLocation);
	}

	// Dynamic focus: check LOS to target and look at it when visible
	bool bFocusTargetVisible = false;
	FVector CurrentCamPos = bRotationOnly ? StartLocation : NewLocation;

	if (bHasFocusTarget && !bRotationOnly)
	{
		UWorld* World = Pawn->GetWorld();
		if (World)
		{
			FHitResult Hit;
			FCollisionQueryParams Params(SCENE_QUERY_STAT(CameraLOSCheck), true);
			Params.AddIgnoredActor(GetOwner());
			if (FocusTargetActor.IsValid())
			{
				Params.AddIgnoredActor(FocusTargetActor.Get());
				// Also ignore all actors attached to the target
				TArray<AActor*> AttachedActors;
				FocusTargetActor->GetAttachedActors(AttachedActors, true);
				for (AActor* Attached : AttachedActors)
				{
					Params.AddIgnoredActor(Attached);
				}
			}
			bFocusTargetVisible = !World->LineTraceSingleByChannel(Hit, CurrentCamPos, FocusTargetLocation, ECC_Visibility, Params);
		}
	}

	// Debounce the LOS result before the rotation logic consumes it. A grazing trace near
	// an obstacle edge flips bFocusTargetVisible frame-to-frame, and while Alpha < 0.4 the
	// visible and blocked branches below aim at different targets (focus vs. travel
	// direction), so an un-debounced flip alternates the RInterpTo target every frame and
	// wobbles the camera. Adopt a new state only once the raw trace has held it for
	// FocusVisibilityDebounceTime; seed it on the flight's first tick to avoid a delay.
	if (!bFocusVisibilitySeeded)
	{
		bFocusVisibleLatched = bFocusTargetVisible;
		FocusVisibilityFlipTimer = 0.0f;
		bFocusVisibilitySeeded = true;
	}
	else if (bFocusTargetVisible == bFocusVisibleLatched)
	{
		FocusVisibilityFlipTimer = 0.0f;
	}
	else
	{
		FocusVisibilityFlipTimer += DeltaTime;
		if (FocusVisibilityFlipTimer >= FocusVisibilityDebounceTime)
		{
			bFocusVisibleLatched = bFocusTargetVisible;
			FocusVisibilityFlipTimer = 0.0f;
		}
	}

	// Interpolate rotation
	FRotator NewRotation;
	if (bFollowPathTangent && !bRotationOnly)
	{
		// FlyAlongPath: continuously face the HORIZON-LEVELED direction of travel
		// (the spline tangent with its vertical component removed), so the camera
		// looks along the route without pitching up/down the slope. Matches the
		// web/Bevy flyAlongPath framing and the stop camera's level horizon.
		const float SplineParam = EvalArcLengthLUT(Alpha); // Matches the constant-speed position sampling
		FVector Tangent = FlightSpline.EvalDerivative(SplineParam, FVector::ZeroVector);
		Tangent.Z = 0.0f;
		if (!Tangent.IsNearlyZero())
		{
			const FRotator LevelRot = Tangent.GetSafeNormal().Rotation();
			NewRotation = FMath::RInterpTo(Controller->GetControlRotation(), LevelRot, DeltaTime, 6.0f);
		}
		else
		{
			NewRotation = Controller->GetControlRotation();
		}
	}
	else if (Alpha < 1.0f && !bRotationOnly)
	{
		if (bFocusVisibleLatched)
		{
			// LOS is clear: smoothly look at the twin
			FVector LookDir = (FocusTargetLocation - CurrentCamPos).GetSafeNormal();
			if (!LookDir.IsNearlyZero())
			{
				FRotator FocusRotation = LookDir.Rotation();
				NewRotation = FMath::RInterpTo(Controller->GetControlRotation(), FocusRotation, DeltaTime, 3.0f);
			}
			else
			{
				NewRotation = Controller->GetControlRotation();
			}
		}
		else if (bHasFocusTarget)
		{
			// LOS blocked: follow path direction, then rotate toward twin at 40%
			FVector LookAtDir = (FocusTargetLocation - CurrentCamPos).GetSafeNormal();
			FRotator FocusRotation = LookAtDir.IsNearlyZero() ? Controller->GetControlRotation() : LookAtDir.Rotation();

			if (Alpha < 0.4f)
			{
				// First 40%: follow travel direction using spline tangent
				FVector TravelDir;
				if (bUsingSplinePath)
				{
					// Use spline derivative (tangent) for travel direction - avoids issues with arc peaks
					float SplineParam = EvalArcLengthLUT(EasedAlpha);
					TravelDir = FlightSpline.EvalDerivative(SplineParam, FVector::ZeroVector).GetSafeNormal();
				}
				else
				{
					TravelDir = (TargetLocation - CurrentCamPos).GetSafeNormal();
				}

				FRotator TravelRotation = TravelDir.IsNearlyZero() ? Controller->GetControlRotation() : TravelDir.Rotation();
				NewRotation = FMath::RInterpTo(Controller->GetControlRotation(), TravelRotation, DeltaTime, 3.0f);
			}
			else
			{
				// 40% to 100%: smoothly rotate toward the twin
				NewRotation = FMath::RInterpTo(Controller->GetControlRotation(), FocusRotation, DeltaTime, 3.0f);
			}
		}
		else if (Alpha < 0.4f)
		{
			// First 40%: keep start rotation
			NewRotation = StartRotation;
		}
		else
		{
			// 40% to 100%: smoothly rotate from start to target
			float RotBlend = (Alpha - 0.4f) / 0.6f;
			float EasedRotBlend = FMath::SmoothStep(0.0f, 1.0f, RotBlend);
			NewRotation = SlerpRotator(StartRotation, TargetRotation, EasedRotBlend);
		}
	}
	else if (bHasFocusTarget && !bRotationOnly)
	{
		// Flight complete with focus target: smoothly look at the twin
		FVector LookDir = (FocusTargetLocation - CurrentCamPos).GetSafeNormal();
		if (!LookDir.IsNearlyZero())
		{
			FRotator FocusRotation = LookDir.Rotation();
			NewRotation = FMath::RInterpTo(Controller->GetControlRotation(), FocusRotation, DeltaTime, 3.0f);
		}
		else
		{
			NewRotation = Controller->GetControlRotation();
		}
	}
	else
	{
		// Rotation-only or no focus target: use rotation-specific alpha
		NewRotation = SlerpRotator(StartRotation, TargetRotation, RotationAlpha);
	}

	// Constant look-at: always face the target with smooth interpolation (for backward movement)
	if (bConstantLookAt && bHasLookAtTarget)
	{
		FVector CurrentPos = bRotationOnly ? StartLocation : NewLocation;
		FVector LookDir = (LookAtTargetLocation - CurrentPos).GetSafeNormal();
		if (!LookDir.IsNearlyZero())
		{
			FRotator TargetLookAt = LookDir.Rotation();
			// Smooth interpolation toward look-at target (4.0 = interpolation speed, lower = smoother)
			NewRotation = FMath::RInterpTo(Controller->GetControlRotation(), TargetLookAt, DeltaTime, 4.0f);
		}
	}
	// FlyAndLookAt: rotate toward look-at target when blend point is reached
	else if (bHasLookAtTarget && LookAtBlendStart < 1.0f)
	{
		// Compute look-at rotation from the current interpolated position
		FVector CurrentPos = bRotationOnly ? StartLocation : NewLocation;
		FVector LookDir = (LookAtTargetLocation - CurrentPos).GetSafeNormal();
		if (!LookDir.IsNearlyZero())
		{
			FRotator LookAtRotation = LookDir.Rotation();

			if (Alpha >= LookAtBlendStart)
			{
				// Quick rotation over 1.5 seconds using RInterpTo (speed 4.0)
				NewRotation = FMath::RInterpTo(Controller->GetControlRotation(), LookAtRotation, DeltaTime, 4.0f);
			}
		}
	}

	Controller->SetControlRotation(NewRotation);

	// Complete when we've reached the target
	if (Alpha >= 1.0f)
	{
		if (!bRotationOnly)
		{
			Pawn->SetActorLocation(TargetLocation);
		}

		// Set final rotation: skip if we have a focus target (RInterpTo already smoothed it),
		// except for FlyAndLookAt, whose final view is the look-at rotation, not the focus.
		if (!bHasFocusTarget || bHasLookAtTarget)
		{
			Controller->SetControlRotation(TargetRotation);
		}

		// Re-enable player input, only if this flight held it (a LookAt completion holds nothing).
		if (bHoldsInput)
		{
			Controller->SetIgnoreLookInput(false);
			Controller->SetIgnoreMoveInput(false);
			bHoldsInput = false;
		}

		EndFlightTick();
		bUsingSplinePath = false;
		bFollowPathTangent = false;
		FlightSpline.Reset();
		ArcLengthLUT.Empty();
		bTrackMovingTarget = false;
		bDeferMovingTarget = false;
		FlyTargetTwin.Reset();

		OnFlightComplete.Broadcast();
	}
}

bool UTurboTwinCameraFlightComponent::TraceGroundBelow(const FVector& Location, float& OutGroundZ) const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	// Same start/reach as the avoidance down-probe: well above any site terrain,
	// deep below it.
	const FVector TraceStart = Location + FVector(0.0f, 0.0f, 50000.0f);
	const FVector TraceEnd = Location - FVector(0.0f, 0.0f, 100000.0f);

	FCollisionQueryParams Complex(SCENE_QUERY_STAT(CameraFlightFloor), /*bTraceComplex=*/true);
	Complex.AddIgnoredActor(GetOwner());
	FCollisionQueryParams Simple(SCENE_QUERY_STAT(CameraFlightFloor), /*bTraceComplex=*/false);
	Simple.AddIgnoredActor(GetOwner());
	// Ignore volume brushes, exactly as ComputeAvoidancePath does: their blocking top
	// face sits far above the ground and otherwise poisons this down-probe (a volume over
	// the camera reads as the "ground", jumping the floor to the volume lid). The list is
	// captured once per flight (FloorIgnoredVolumes) so this stays O(ignored), not a walk
	// of every volume in the level, each tick.
	for (const TWeakObjectPtr<AActor>& Vol : FloorIgnoredVolumes)
	{
		if (AActor* V = Vol.Get())
		{
			Complex.AddIgnoredActor(V);
			Simple.AddIgnoredActor(V);
		}
	}

	FHitResult Hit;
	// Mirror the ComputeAvoidancePath MultiTrace cascade: configured channel
	// (complex then simple), WorldStatic, then object types — Cesium/collision
	// bodies respond inconsistently by LOD/streaming state.
	if (World->LineTraceSingleByChannel(Hit, TraceStart, TraceEnd, TraceChannel, Complex)
		|| World->LineTraceSingleByChannel(Hit, TraceStart, TraceEnd, TraceChannel, Simple)
		|| (TraceChannel != ECC_WorldStatic
			&& World->LineTraceSingleByChannel(Hit, TraceStart, TraceEnd, ECC_WorldStatic, Complex)))
	{
		OutGroundZ = Hit.ImpactPoint.Z;
		return true;
	}

	// Object-type fallback restricted to WorldStatic: the floor is terrain, not movable
	// twins. WorldDynamic/PhysicsBody (trucks, other twins) were catching the camera on a
	// vehicle roof — ComputeAvoidancePath still avoids those, but a ground floor must not.
	FCollisionObjectQueryParams ObjParams;
	ObjParams.AddObjectTypesToQuery(ECC_WorldStatic);
	if (World->LineTraceSingleByObjectType(Hit, TraceStart, TraceEnd, ObjParams, Complex)
		|| World->LineTraceSingleByObjectType(Hit, TraceStart, TraceEnd, ObjParams, Simple))
	{
		OutGroundZ = Hit.ImpactPoint.Z;
		return true;
	}
	return false;
}

void UTurboTwinCameraFlightComponent::ComputeAvoidancePath(const FVector& Start, const FVector& End)
{
	bUsingSplinePath = false;
	FlightSpline.Reset();
	ArcLengthLUT.Empty();

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const bool bDebug = bShowDebugTraces || CVarFlightDebug.GetValueOnGameThread();
	const float FlightDistance = FVector::Dist(Start, End);
	UE_LOG(LogTemp, Log, TEXT("CameraFlight: ComputeAvoidancePath - Distance=%.0f, Start=%s, End=%s"),
		FlightDistance, *Start.ToString(), *End.ToString());

	// Skip avoidance for short flights
	if (FlightDistance < 500.0f)
	{
		UE_LOG(LogTemp, Log, TEXT("CameraFlight: Skipping avoidance - flight too short (%.0f < 500)"), FlightDistance);
		return;
	}

	// Quick check: if direct path is clear, no spline needed
	FHitResult QuickHit;
	FCollisionQueryParams ComplexTraceParams(SCENE_QUERY_STAT(CameraFlightAvoidance), /*bTraceComplex=*/true);
	ComplexTraceParams.AddIgnoredActor(GetOwner());
	FCollisionQueryParams SimpleTraceParams(SCENE_QUERY_STAT(CameraFlightAvoidance), /*bTraceComplex=*/false);
	SimpleTraceParams.AddIgnoredActor(GetOwner());
	// Volumes (PCG, RVT, triggers) can carry blocking brush collision. Their top face sits far above
	// the ground, so it poisoned both the down-probes and the cover check below.
	for (TActorIterator<AVolume> It(World); It; ++It)
	{
		ComplexTraceParams.AddIgnoredActor(*It);
		SimpleTraceParams.AddIgnoredActor(*It);
	}

	// Multi-channel trace helper — tries configured channel, WorldStatic, then object types.
	// Uses both complex and simple traces to reliably detect Cesium 3D Tiles terrain
	// (Cesium generates collision bodies that may only respond to one trace mode depending
	// on the tile LOD and streaming state).
	auto MultiTrace = [&](FHitResult& OutHit, const FVector& TraceStart, const FVector& TraceEnd, bool bSimpleFallback = true) -> bool
	{
		// 1. Configured trace channel with complex collision (default ECC_Visibility)
		if (World->LineTraceSingleByChannel(OutHit, TraceStart, TraceEnd, TraceChannel, ComplexTraceParams))
		{
			return true;
		}
		// 2. Same channel with simple collision — Cesium tiles may use simple-only at some LODs
		if (bSimpleFallback && World->LineTraceSingleByChannel(OutHit, TraceStart, TraceEnd, TraceChannel, SimpleTraceParams))
		{
			return true;
		}
		// 3. WorldStatic — catches static geometry that Visibility misses
		if (TraceChannel != ECC_WorldStatic)
		{
			if (World->LineTraceSingleByChannel(OutHit, TraceStart, TraceEnd, ECC_WorldStatic, ComplexTraceParams))
			{
				return true;
			}
		}
		// 4. Object type query — WorldStatic + WorldDynamic + PhysicsBody
		FCollisionObjectQueryParams ObjParams;
		ObjParams.AddObjectTypesToQuery(ECC_WorldStatic);
		ObjParams.AddObjectTypesToQuery(ECC_WorldDynamic);
		ObjParams.AddObjectTypesToQuery(ECC_PhysicsBody);
		if (World->LineTraceSingleByObjectType(OutHit, TraceStart, TraceEnd, ObjParams, ComplexTraceParams))
		{
			return true;
		}
		// 5. Object type with simple collision — final fallback
		if (bSimpleFallback && World->LineTraceSingleByObjectType(OutHit, TraceStart, TraceEnd, ObjParams, SimpleTraceParams))
		{
			return true;
		}
		return false;
	};

	if (!MultiTrace(QuickHit, Start, End))
	{
		UE_LOG(LogTemp, Log, TEXT("CameraFlight: Direct path is clear - no avoidance needed"));
		if (bDebug)
		{
			DrawDebugLine(World, Start, End, FColor::Green, false, DebugTraceDuration, 0, 4.0f);
		}
		return;
	}
	if (bDebug)
	{
		DrawDebugLine(World, Start, QuickHit.ImpactPoint, FColor::Red, false, DebugTraceDuration, 0, 4.0f);
		DrawDebugPoint(World, QuickHit.ImpactPoint, 20.0f, FColor::Red, false, DebugTraceDuration);
	}
	UE_LOG(LogTemp, Log, TEXT("CameraFlight: Direct path BLOCKED by '%s' at %s (channel=%d)"),
		*GetNameSafe(QuickHit.GetActor()), *QuickHit.ImpactPoint.ToString(), (int32)TraceChannel.GetValue());

	// The path below is a heightfield model: each sample is lifted above the TOPMOST surface at
	// its XY. A covered endpoint (an underground twin, or the camera inside a tunnel) breaks it:
	// the endpoint sample gets lifted to the terrain above it, so the flight rides the surface
	// and then drops through the ground at the end. Fly those direct instead.
	// Complex collision only: imported USD meshes get a simple box around their whole extent
	// (a site-wide model can be kilometres wide), and its top face reads as cover over open ground.
	// Anything overhead (roof, conveyor, tree) also counts as cover and flies direct. A direct
	// flight can pass through a building; telling terrain from structure would avoid that.
	auto IsCovered = [&](const FVector& P, const TCHAR* Label) -> bool
	{
		FHitResult CoverHit;
		const FVector Above = P + FVector(0, 0, 50000.0f);
		const bool bCovered = MultiTrace(CoverHit, Above, P, /*bSimpleFallback=*/false);
		if (bDebug)
		{
			DrawDebugLine(World, Above, bCovered ? CoverHit.ImpactPoint : P, bCovered ? FColor::Magenta : FColor::Cyan, false, DebugTraceDuration, 0, 4.0f);
			if (bCovered)
			{
				DrawDebugPoint(World, CoverHit.ImpactPoint, 20.0f, FColor::Magenta, false, DebugTraceDuration);
			}
		}
		if (bCovered)
		{
			UE_LOG(LogTemp, Log, TEXT("CameraFlight: %s %s is covered by '%s' (component '%s') at Z=%.0f, %.0f above it"),
				Label, *P.ToString(), *GetNameSafe(CoverHit.GetActor()), *GetNameSafe(CoverHit.GetComponent()),
				CoverHit.ImpactPoint.Z, CoverHit.ImpactPoint.Z - P.Z);
		}
		return bCovered;
	};
	const bool bStartCovered = IsCovered(Start, TEXT("Start"));
	const bool bEndCovered = IsCovered(End, TEXT("End"));
	if (bStartCovered || bEndCovered)
	{
		UE_LOG(LogTemp, Log, TEXT("CameraFlight: Start or End is under cover (underground) - flying direct, no terrain following"));
		return;
	}

	// Compute sample count from distance: one sample per PathSampleInterval units, clamped
	const int32 N = FMath::Clamp(
		FMath::CeilToInt32(FlightDistance / FMath::Max(PathSampleInterval, 1.0f)) + 1,
		FMath::Max(MinPathSamples, 3),
		FMath::Max(MaxPathSamples, 3));
	UE_LOG(LogTemp, Log, TEXT("CameraFlight: Using %d samples (interval=%.0f, distance=%.0f)"),
		N, PathSampleInterval, FlightDistance);
	TArray<FVector> SamplePoints;
	SamplePoints.SetNum(N);
	TArray<float> RequiredZ;
	RequiredZ.SetNum(N);

	for (int32 i = 0; i < N; ++i)
	{
		float T = static_cast<float>(i) / static_cast<float>(N - 1);
		SamplePoints[i] = FMath::Lerp(Start, End, T);
		RequiredZ[i] = SamplePoints[i].Z;
	}

	// Downward traces: find ground/obstacle height below each sample
	for (int32 i = 0; i < N; ++i)
	{
		FHitResult DownHit;
		FVector TraceStart = SamplePoints[i] + FVector(0, 0, 50000.0f);
		FVector TraceEnd = SamplePoints[i] - FVector(0, 0, 100000.0f);

		if (MultiTrace(DownHit, TraceStart, TraceEnd))
		{
			float GroundClearance = DownHit.ImpactPoint.Z + ObstacleClearance;
			RequiredZ[i] = FMath::Max(RequiredZ[i], GroundClearance);
			if (bDebug)
			{
				DrawDebugLine(World, SamplePoints[i], DownHit.ImpactPoint, FColor::Yellow, false, DebugTraceDuration, 0, 2.0f);
				DrawDebugPoint(World, DownHit.ImpactPoint, 12.0f, FColor::Orange, false, DebugTraceDuration);
			}
			UE_LOG(LogTemp, Verbose, TEXT("CameraFlight: Down[%d] hit '%s' at Z=%.0f, RequiredZ=%.0f"),
				i, *GetNameSafe(DownHit.GetActor()), DownHit.ImpactPoint.Z, RequiredZ[i]);
		}
		else
		{
			UE_LOG(LogTemp, Verbose, TEXT("CameraFlight: Down[%d] no hit"), i);
		}
	}

	// Raise each sample point above ground using the downward probe data
	for (int32 i = 0; i < N; ++i)
	{
		SamplePoints[i].Z = FMath::Max(SamplePoints[i].Z, RequiredZ[i]);
	}

	// Pin the endpoints back to the true Start/End. The down-probe lifts every sample to the
	// terrain top + ObstacleClearance, but the flight must begin exactly at the camera and
	// land on the requested target — not a clearance-raised point floating above it (which
	// made the camera hop up on departure and stop short of a ground-level target). The
	// IsCovered guard above already proved both endpoints are open-air, so they are safe to
	// fly through un-raised; only the intermediate samples keep their terrain lift. Reset
	// RequiredZ to match so the reachability graph and curved-spline validation agree.
	SamplePoints[0] = Start;
	RequiredZ[0] = Start.Z;
	SamplePoints[N - 1] = End;
	RequiredZ[N - 1] = End.Z;

	// --- Geometric clearance check ---
	// A straight line from sample A to sample B is valid only if the line stays
	// above RequiredZ at every intermediate sample point. This is reliable even
	// when Cesium tile collision is inconsistent for long diagonal traces.
	auto IsSegmentClear = [&](int32 IdxA, int32 IdxB) -> bool
	{
		const FVector& A = SamplePoints[IdxA];
		const FVector& B = SamplePoints[IdxB];
		int32 Lo = FMath::Min(IdxA, IdxB);
		int32 Hi = FMath::Max(IdxA, IdxB);

		for (int32 j = Lo + 1; j < Hi; ++j)
		{
			// Compute Z of the straight line A→B at sample j's position along the path
			float T = static_cast<float>(j - Lo) / static_cast<float>(Hi - Lo);
			float LineZ = FMath::Lerp(A.Z, B.Z, T);
			if (LineZ < RequiredZ[j])
			{
				return false; // line goes below ground at this sample
			}
		}
		return true;
	};

	// --- Build minimal waypoint path (End → Start) ---
	// From End, find the furthest sample toward Start that we can reach
	// without the line dipping below terrain. Repeat until we reach Start.

	TArray<int32> Waypoints;
	Waypoints.Add(N - 1); // start from End

	int32 Current = N - 1;

	while (Current > 0)
	{
		// Try to reach Start directly, then work backward to find the furthest reachable
		int32 Furthest = Current - 1; // fallback: next sample toward start
		for (int32 Candidate = 0; Candidate < Current - 1; ++Candidate)
		{
			if (IsSegmentClear(Current, Candidate))
			{
				Furthest = Candidate;
				break; // found the furthest reachable (closest to Start)
			}
		}

		UE_LOG(LogTemp, Verbose, TEXT("CameraFlight: From [%d] can reach [%d] (skipping %d samples)"),
			Current, Furthest, Current - Furthest - 1);

		Waypoints.Add(Furthest);
		Current = Furthest;
	}

	// Ensure Start is in the list
	if (Waypoints.Last() != 0)
	{
		Waypoints.Add(0);
	}

	// Waypoints are in reverse order (End → Start), reverse to (Start → End)
	Algo::Reverse(Waypoints);

	UE_LOG(LogTemp, Log, TEXT("CameraFlight: Built path with %d waypoints (before reduction)"), Waypoints.Num());

	// --- Reduce path: greedy forward reach ---
	// For each waypoint, try to reach the furthest later waypoint directly.
	// If the straight line clears all intermediate ground heights, remove the middle waypoints.
	{
		TArray<int32> Reduced;
		Reduced.Add(Waypoints[0]); // Start

		int32 i = 0;
		while (i < Waypoints.Num() - 1)
		{
			// Try to reach the furthest waypoint from current
			int32 Furthest = i + 1; // fallback: next waypoint
			for (int32 j = Waypoints.Num() - 1; j > i + 1; --j)
			{
				if (IsSegmentClear(Waypoints[i], Waypoints[j]))
				{
					Furthest = j;
					break;
				}
			}

			if (Furthest > i + 1)
			{
				UE_LOG(LogTemp, Verbose, TEXT("CameraFlight: Reduce skip WP[%d]->[%d], removing %d intermediate"),
					Waypoints[i], Waypoints[Furthest], Furthest - i - 1);
				if (bDebug)
				{
					DrawDebugLine(World, SamplePoints[Waypoints[i]], SamplePoints[Waypoints[Furthest]],
						FColor::Blue, false, DebugTraceDuration, 0, 5.0f);
				}
			}

			Reduced.Add(Waypoints[Furthest]);
			i = Furthest;
		}

		Waypoints = Reduced;
	}

	UE_LOG(LogTemp, Log, TEXT("CameraFlight: Final path: %d waypoints"), Waypoints.Num());

	// If only Start and End remain, no spline needed (direct lerp)
	if (Waypoints.Num() <= 2)
	{
		UE_LOG(LogTemp, Log, TEXT("CameraFlight: Path reduced to direct line - no spline needed"));
		return;
	}

	// Build the spline directly from waypoints
	const int32 WPCount = Waypoints.Num();

	if (bDebug)
	{
		for (int32 i = 0; i < WPCount; ++i)
		{
			DrawDebugSphere(World, SamplePoints[Waypoints[i]], 80.0f, 8, FColor::Green, false, DebugTraceDuration, 0, 3.0f);
		}
	}

	// Log final waypoints
	for (int32 i = 0; i < WPCount; ++i)
	{
		UE_LOG(LogTemp, Log, TEXT("CameraFlight: FinalWP[%d] = sample[%d] = %s"),
			i, Waypoints[i], *SamplePoints[Waypoints[i]].ToString());
	}

	// Determine interpolation mode: try curved first, fall back to linear if validation fails
	EInterpCurveMode SplineMode = bUseSmoothCurves ? CIM_CurveAuto : CIM_Linear;

	FlightSpline.Points.SetNum(WPCount);
	// Chord-length parameterization: InVal proportional to the cumulative distance between the
	// kept waypoints, not a uniform i/(WPCount-1). The reduction pass above leaves waypoints
	// unevenly spaced (one long clear leg next to a cluster of avoidance turns), and uniform
	// spacing makes the CIM_CurveAuto spline overshoot on the long segments. Mirrors the
	// FlyAlongPath spline.
	TArray<float> Cum;
	Cum.SetNumZeroed(WPCount);
	for (int32 i = 1; i < WPCount; ++i)
	{
		Cum[i] = Cum[i - 1] + FVector::Dist(SamplePoints[Waypoints[i - 1]], SamplePoints[Waypoints[i]]);
	}
	const float TotalLen = Cum[WPCount - 1];
	for (int32 i = 0; i < WPCount; ++i)
	{
		FlightSpline.Points[i].InVal = (TotalLen > KINDA_SMALL_NUMBER)
			? Cum[i] / TotalLen
			: static_cast<float>(i) / static_cast<float>(WPCount - 1);
		FlightSpline.Points[i].OutVal = SamplePoints[Waypoints[i]];
		FlightSpline.Points[i].InterpMode = SplineMode;
	}
	// CIM_CurveAuto tangents are not recomputed inside Eval — they must be set explicitly
	// whenever the points change, or every tangent stays at its default zero and the "curve"
	// collapses toward the straight control polygon (defeating the smoothing).
	if (SplineMode == CIM_CurveAuto)
	{
		FlightSpline.AutoSetTangents();
	}

	BuildArcLengthLUT();

	// If using curves, validate the spline doesn't dip below terrain
	if (SplineMode == CIM_CurveAuto && !ValidateCurvedSpline(RequiredZ, Start, End))
	{
		UE_LOG(LogTemp, Log, TEXT("CameraFlight: Curved spline failed validation — falling back to linear"));
		for (int32 i = 0; i < WPCount; ++i)
		{
			FlightSpline.Points[i].InterpMode = CIM_Linear;
		}
		BuildArcLengthLUT();
		SplineMode = CIM_Linear;
	}

	bUsingSplinePath = true;

	// Debug visualization — use 100 samples for curves to capture detail
	if (bDebug)
	{
		const int32 DebugSamples = 100;
		FVector Prev = FlightSpline.Eval(0.0f, FVector::ZeroVector);
		for (int32 i = 1; i <= DebugSamples; ++i)
		{
			float T = static_cast<float>(i) / static_cast<float>(DebugSamples);
			FVector Curr = FlightSpline.Eval(T, FVector::ZeroVector);
			DrawDebugLine(World, Prev, Curr, FColor::Green, false, DebugTraceDuration, 0, 5.0f);
			Prev = Curr;
		}
	}
	UE_LOG(LogTemp, Log, TEXT("CameraFlight: Spline path active with %d waypoints (%s)!"),
		WPCount, SplineMode == CIM_CurveAuto ? TEXT("curved") : TEXT("linear"));
}

bool UTurboTwinCameraFlightComponent::ValidateCurvedSpline(const TArray<float>& RequiredZ, const FVector& Start, const FVector& End) const
{
	const int32 ValidationSamples = 100;
	const FVector2D StartXY(Start.X, Start.Y);
	const FVector2D DirXY = FVector2D(End.X - Start.X, End.Y - Start.Y);
	const float DirLenSq = DirXY.SizeSquared();
	const int32 N = RequiredZ.Num();

	if (N < 2 || DirLenSq < KINDA_SMALL_NUMBER)
	{
		return true;
	}

	for (int32 i = 0; i <= ValidationSamples; ++i)
	{
		float SplineT = static_cast<float>(i) / static_cast<float>(ValidationSamples);
		FVector SplinePos = FlightSpline.Eval(SplineT, FVector::ZeroVector);

		// Project spline XY onto Start→End line to get parametric T
		FVector2D PosXY(SplinePos.X, SplinePos.Y);
		float ProjT = FMath::Clamp(FVector2D::DotProduct(PosXY - StartXY, DirXY) / DirLenSq, 0.0f, 1.0f);

		// Interpolate RequiredZ at ProjT
		float IndexF = ProjT * static_cast<float>(N - 1);
		int32 Lo = FMath::Clamp(FMath::FloorToInt32(IndexF), 0, N - 1);
		int32 Hi = FMath::Clamp(Lo + 1, 0, N - 1);
		float Frac = IndexF - static_cast<float>(Lo);
		float InterpolatedZ = FMath::Lerp(RequiredZ[Lo], RequiredZ[Hi], Frac);

		if (SplinePos.Z < InterpolatedZ)
		{
			UE_LOG(LogTemp, Log, TEXT("CameraFlight: Curved spline dips below terrain at T=%.2f (Z=%.0f < RequiredZ=%.0f)"),
				SplineT, SplinePos.Z, InterpolatedZ);
			return false;
		}
	}

	return true;
}

void UTurboTwinCameraFlightComponent::BuildArcLengthLUT()
{
	// Scale resolution with the number of control points so paths with many waypoints
	// still get enough bins per segment — a fixed 100 is only ~2 bins/segment at 50
	// points, which visibly wobbles the speed. ~24 per point, floored at 100.
	const int32 Steps = FMath::Clamp(FlightSpline.Points.Num() * 24, 100, 4096);
	ArcLengthLUT.SetNum(Steps + 1);
	ArcLengthLUT[0] = 0.0f;

	FVector Prev = FlightSpline.Eval(0.0f, FVector::ZeroVector);
	for (int32 i = 1; i <= Steps; ++i)
	{
		float T = static_cast<float>(i) / static_cast<float>(Steps);
		FVector Curr = FlightSpline.Eval(T, FVector::ZeroVector);
		ArcLengthLUT[i] = ArcLengthLUT[i - 1] + FVector::Dist(Prev, Curr);
		Prev = Curr;
	}

	// Normalize to [0,1]
	float TotalLength = ArcLengthLUT[Steps];
	if (TotalLength > KINDA_SMALL_NUMBER)
	{
		for (int32 i = 1; i <= Steps; ++i)
		{
			ArcLengthLUT[i] /= TotalLength;
		}
	}
}

float UTurboTwinCameraFlightComponent::EvalArcLengthLUT(float NormalizedDistance) const
{
	if (ArcLengthLUT.Num() < 2)
	{
		return NormalizedDistance;
	}

	const int32 Steps = ArcLengthLUT.Num() - 1;
	NormalizedDistance = FMath::Clamp(NormalizedDistance, 0.0f, 1.0f);

	// Binary search for the segment containing NormalizedDistance
	int32 Low = 0;
	int32 High = Steps;
	while (Low < High - 1)
	{
		int32 Mid = (Low + High) / 2;
		if (ArcLengthLUT[Mid] < NormalizedDistance)
		{
			Low = Mid;
		}
		else
		{
			High = Mid;
		}
	}

	// Lerp within the found segment
	float SegLen = ArcLengthLUT[High] - ArcLengthLUT[Low];
	float Frac = (SegLen > KINDA_SMALL_NUMBER)
		? (NormalizedDistance - ArcLengthLUT[Low]) / SegLen
		: 0.0f;

	float LowT = static_cast<float>(Low) / static_cast<float>(Steps);
	float HighT = static_cast<float>(High) / static_cast<float>(Steps);
	return FMath::Lerp(LowT, HighT, Frac);
}
