// Copyright 2026 Arvikasoft.

#include "Camera/TurboTwinCameraFreeOrbitComponent.h"
#include "Camera/TurboTwinCameraPawn.h"
#include "Camera/TurboTwinCameraController.h"
#include "ProjectSettings/TurboTwinSettings.h"
#include "TwinActor.h"
#include "Tools/TwinInteractionInterface.h"
#include "Highlight/TwinHighlightSubsystem.h"
#include "Components/WidgetComponent.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "Engine/World.h"
#include "CollisionQueryParams.h"
#include "Math/RotationMatrix.h"
#include "GeoreferencingFunctionLib.h"

namespace
{
	// Near intersection of a ray (origin O, unit dir D) with a sphere (center C, radius R).
	// Double precision throughout - Earth radius (~6.4e8 cm) destroys the float significand.
	bool RaySphereNearHit(const FVector& O, const FVector& D, const FVector& C, double R, FVector& Out)
	{
		const FVector L = C - O;
		const double Tca = FVector::DotProduct(L, D);
		const double D2  = FVector::DotProduct(L, L) - Tca * Tca;
		const double R2  = R * R;
		if (D2 > R2) { return false; }
		const double Thc = FMath::Sqrt(R2 - D2);
		double T = Tca - Thc;            // near hit (front face)
		if (T < 0.0) { T = Tca + Thc; }  // origin inside / near behind -> far hit
		if (T < 0.0) { return false; }   // sphere entirely behind the ray
		Out = O + D * T;
		return true;
	}

	// Intersection of a ray with a plane (point P, unit normal N). False if parallel or behind.
	bool RayPlaneHit(const FVector& O, const FVector& D, const FVector& P, const FVector& N, FVector& Out)
	{
		const double Denom = FVector::DotProduct(D, N);
		if (FMath::Abs(Denom) < 1e-8) { return false; }
		const double T = FVector::DotProduct(P - O, N) / Denom;
		if (T < 0.0) { return false; }
		Out = O + D * T;
		return true;
	}
}

UTurboTwinCameraFreeOrbitComponent::UTurboTwinCameraFreeOrbitComponent()
{
	// Tick is driven by the base orbit component (yaw/pitch/distance interpolation).
	// We don't need our own tick since the marker visibility is set in Activate/Deactivate
	// and the pawn moves to the pivot automatically via the base class.
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void UTurboTwinCameraFreeOrbitComponent::LoadSettingsDefaults()
{
	if (const UTurboTwinSettings* Settings = UTurboTwinSettings::Get())
	{
		DefaultDistance = Settings->FreeOrbitDefaultDistance;
		MinDistance = Settings->FreeOrbitMinDistance;
		MaxDistance = Settings->FreeOrbitMaxDistance;
		PositionInterpSpeed = Settings->FreeOrbitPositionInterpSpeed;
		InputSensitivity = Settings->FreeOrbitInputSensitivity;
		ZoomSensitivity = Settings->FreeOrbitZoomSensitivity;
		MinPitchAngle = Settings->FreeOrbitMinPitchAngle;
		MaxPitchAngle = Settings->FreeOrbitMaxPitchAngle;

		FallbackDepth = Settings->FreeOrbitFallbackDepth;
		PanSensitivity = Settings->FreeOrbitPanSensitivity;
		MaxTraceDistance = Settings->FreeOrbitMaxTraceDistance;
	}
}

void UTurboTwinCameraFreeOrbitComponent::Activate(bool bReset)
{
	// Resolve a pivot before delegating to Super — the base Activate calls GetOrbitCenter
	// to position the pawn and compute initial yaw/pitch/distance, so the pivot must be
	// initialized first.
	SetPivotFromCursor();

	if (!bPivotInitialized)
	{
		// SetPivotFromCursor always sets one (cursor or fallback), but guard anyway.
		UE_LOG(LogTemp, Warning, TEXT("UTurboTwinCameraFreeOrbitComponent::Activate - Failed to initialize pivot."));
		return;
	}

	Super::Activate(bReset);

	// After successful activation, show the pivot marker billboard on the pawn - but honor the
	// persisted user preference (toggled via the camera panel) so it doesn't reset to visible
	// on every FreeOrbit entry.
	if (IsActive())
	{
		bool bShowMarker = true;
		if (const UTurboTwinSettings* Settings = UTurboTwinSettings::Get())
		{
			bShowMarker = Settings->bShowFreeOrbitPivotMarker;
		}
		SetPivotMarkerVisible(bShowMarker);
	}
}

void UTurboTwinCameraFreeOrbitComponent::Deactivate()
{
	// Drop the hover-snap indicator before we stop ticking — leaving FreeOrbit (including
	// the snap into ActorOrbit) must not leave a stray highlight on the candidate twin.
	ClearHoverHighlight();
	SetPivotMarkerVisible(false);
	Super::Deactivate();
}

void UTurboTwinCameraFreeOrbitComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	// Drive the eased grab-pan here (not from the mouse-move handler) so the camera keeps
	// catching up to the cursor and settles for a few frames after the cursor stops moving.
	if (bPanActive)
	{
		UpdatePanToCursor(DeltaTime);
	}

	// Throttle the hover-snap highlight trace — it's a complex (per-triangle) trace against
	// USD meshes, far too heavy to run every frame. ~15 Hz is plenty for a mouse-follow cue.
	constexpr float HoverTraceInterval = 0.066f;
	HoverTraceAccumulator += DeltaTime;
	if (HoverTraceAccumulator >= HoverTraceInterval)
	{
		HoverTraceAccumulator = 0.0f;
		UpdateHoverHighlight();
	}
}

bool UTurboTwinCameraFreeOrbitComponent::GetOrbitCenter(FVector& OutCenter) const
{
	if (!bPivotInitialized)
	{
		return false;
	}
	OutCenter = OrbitPivot;
	return true;
}

void UTurboTwinCameraFreeOrbitComponent::SetOrbitPivot(const FVector& NewPivot)
{
	// While orbiting, moving the pivot must not move the camera. Reconstruct the current
	// camera position from the live orbit state (the exact inverse of what the base tick
	// applies) and re-anchor onto NewPivot. Without this the base tick pins the pawn to
	// NewPivot while keeping the old yaw/pitch/distance, teleporting the camera by however
	// far the pivot moved.
	if (IsActive() && bPivotInitialized)
	{
		const FVector CameraWorldPos =
			OrbitPivot + FRotator(CurrentPitch, CurrentYaw, 0.0f).Vector() * CurrentDistance;
		OrbitPivot = NewPivot;
		ReanchorOrbitToCamera(CameraWorldPos, NewPivot);
		return;
	}

	OrbitPivot = NewPivot;
	bPivotInitialized = true;
}

// (TickComponent is no longer overridden — UWidgetComponent's EWidgetSpace::Screen
//  mode handles constant pixel size in the renderer, so we don't need per-tick scale
//  math anymore.)

void UTurboTwinCameraFreeOrbitComponent::SetPivotMarkerVisible(bool bVisible)
{
	if (ATurboTwinCameraPawn* CamPawn = Cast<ATurboTwinCameraPawn>(GetOwner()))
	{
		if (UWidgetComponent* Marker = CamPawn->PivotMarkerWidget)
		{
			Marker->SetVisibility(bVisible);
		}
	}
}

bool UTurboTwinCameraFreeOrbitComponent::IsPivotMarkerVisible() const
{
	if (const ATurboTwinCameraPawn* CamPawn = Cast<ATurboTwinCameraPawn>(GetOwner()))
	{
		if (const UWidgetComponent* Marker = CamPawn->PivotMarkerWidget)
		{
			return Marker->IsVisible();
		}
	}
	return false;
}

bool UTurboTwinCameraFreeOrbitComponent::SetPivotFromCursor()
{
	APawn* ControlledPawn = Cast<APawn>(GetOwner());
	if (!ControlledPawn) { return false; }

	APlayerController* PC = Cast<APlayerController>(ControlledPawn->GetController());
	UWorld* World = GetWorld();
	if (!PC || !World) { return false; }

	const ECollisionChannel TraceChannel = UTurboTwinSettings::Get()
		? UTurboTwinSettings::Get()->TerrainTraceChannel.GetValue()
		: ECC_Visibility;

	// Use the *actual* rendering camera transform, not pawn location. In orbit modes the
	// spring arm puts the camera at pawn - control_forward * arm_length, i.e. pawn is the
	// orbit center, not where the camera is. Tracing from pawn position in control-forward
	// direction goes past the orbit center into the void *behind* the orbit — which is why
	// every trace after a pan was missing. GetPlayerViewPoint gives the real camera pose.
	FVector  Origin;
	FRotator ViewRot;
	PC->GetPlayerViewPoint(Origin, ViewRot);
	const FVector Forward = ViewRot.Vector();
	const FVector End     = Origin + Forward * MaxTraceDistance;

	// Single line trace, simple collision, on the configured terrain channel.
	FCollisionQueryParams Params(SCENE_QUERY_STAT(FreeOrbitPivot), /*bTraceComplex=*/false, ControlledPawn);
	FHitResult Hit;
	const bool bHit = World->LineTraceSingleByChannel(Hit, Origin, End, TraceChannel, Params);

	// On a miss, park the pivot straight ahead at the CURRENT arm length so the re-anchor
	// below computes the same distance back and the camera does not move at all. Using
	// FallbackDepth while already orbiting rewrote the arm length to a fixed setting value
	// on every missed trace (e.g. an MMB release aimed at the sky). Not yet orbiting -> no
	// arm length to retain, so FallbackDepth still applies.
	const float MissDepth = (IsActive() && CurrentDistance > KINDA_SMALL_NUMBER)
		? CurrentDistance
		: FallbackDepth;
	const FVector NewPivot = bHit ? Hit.Location : (Origin + Forward * MissDepth);
	OrbitPivot = NewPivot;
	bPivotInitialized = true;

	// While already orbiting, recompute spherical coords + spring-arm length so the
	// camera stays exactly where it is in the world while the pivot moves to NewPivot.
	// On the very first activation IsActive() is still false here — leave the orbit
	// state alone so Super::Activate (called right after this) can compute it from the
	// pawn's pre-orbit position.
	if (IsActive())
	{
		ReanchorOrbitToCamera(Origin, NewPivot);
	}
	return bHit;
}

bool UTurboTwinCameraFreeOrbitComponent::FindTwinUnderCursor(ATwinActor*& OutTwin) const
{
	OutTwin = nullptr;

	APawn* ControlledPawn = Cast<APawn>(GetOwner());
	if (!ControlledPawn)
	{
		return false;
	}

	APlayerController* PC = Cast<APlayerController>(ControlledPawn->GetController());
	UWorld* World = GetWorld();
	if (!PC || !World)
	{
		return false;
	}

	// Mirror UTwinSelectionToolBase::PerformTwinRaycast — same channel (ECC_Visibility),
	// same bTraceComplex=true (USD mesh details need per-triangle hit), and same
	// attach-parent walk via UTwinInteractionInterface (raycast hits the USD mesh
	// instance child actor, the twin owner is up the chain).
	FVector Origin;
	FRotator ViewRot;
	PC->GetPlayerViewPoint(Origin, ViewRot);
	const FVector End = Origin + ViewRot.Vector() * MaxTraceDistance;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(FreeOrbitTwinUnderCursor),
		/*bTraceComplex=*/true, ControlledPawn);
	FHitResult Hit;
	if (!World->LineTraceSingleByChannel(Hit, Origin, End, ECC_Visibility, Params))
	{
		return false;
	}

	// Walk up the attachment hierarchy looking for an actor that implements
	// UTwinInteractionInterface — that's where the TwinActor lives.
	AActor* HitActor = Hit.GetActor();
	while (HitActor && !HitActor->Implements<UTwinInteractionInterface>())
	{
		HitActor = HitActor->GetAttachParentActor();
	}

	OutTwin = Cast<ATwinActor>(HitActor);
	return OutTwin != nullptr;
}

void UTurboTwinCameraFreeOrbitComponent::UpdateHoverHighlight()
{
	// Cue ONLY while an MMB pan is actually in progress. The highlight is a live "release now
	// -> snap here" preview, so it must exist only during the pan: not when idle, not while
	// orbiting (RMB), and not after the MMB is released. Without this, any building that merely
	// passes under the crosshair — e.g. one sitting between the camera and the orbit pivot
	// while you orbit — would light up even though no snap is possible.
	if (!bPanActive)
	{
		ClearHoverHighlight();
		return;
	}

	// Cue ONLY the twin a release would actually snap to right now. We don't recompute the
	// gates here — we ask the controller's single source of truth (GetSnapCandidateUnderCursor),
	// the exact same call HandleMiddleMouseReleased uses to perform the snap. So the highlight
	// is, by construction, the snap target: feature-flag off, marker hidden, no twin under the
	// crosshair, or roundtrip-gated (the just-unlocked twin) all return nullptr -> no cue.
	const APawn* OwnerPawn = Cast<APawn>(GetOwner());
	const ATurboTwinCameraController* CC = OwnerPawn
		? Cast<ATurboTwinCameraController>(OwnerPawn->GetController())
		: nullptr;
	ATwinActor* SnapTwin = CC ? CC->GetSnapCandidateUnderCursor() : nullptr;

	// GetSnapCandidateUnderCursor already guarantees a non-empty TwinId.
	const FString NewId = SnapTwin ? SnapTwin->GetTwinId() : FString();

	if (NewId == HoveredTwinId)
	{
		// Same candidate as last trace — the subsystem already drives its pulse, nothing to do.
		return;
	}

	// Candidate changed: tear down the previous indicator first so we never stack handles.
	ClearHoverHighlight();

	if (NewId.IsEmpty())
	{
		return;
	}

	HoveredTwinId = NewId;

	UWorld* World = GetWorld();
	UTwinHighlightSubsystem* HS = World ? World->GetSubsystem<UTwinHighlightSubsystem>() : nullptr;
	if (!HS)
	{
		return;
	}

	// If the twin is already highlighted by another source (selection, agent, cascade),
	// don't add a competing highlight: the two would fight over the shared post-process
	// params and our clear would stomp the other's CustomDepth stencil. Remember the id
	// (handle stays -1) so we don't re-evaluate every trace, and leave that highlight be.
	if (HS->IsTwinHighlighted(NewId))
	{
		HoverHighlightHandle = -1;
		return;
	}

	// A transient, cyan hover cue — distinct from the red selection outline. Indefinite
	// duration (we clear it on hover-out / deactivate) and cascade-suppressed so a mouse
	// sweep across the scene doesn't fire relationship cascades.
	FHighlightParams HoverParams;
	HoverParams.Color = FLinearColor(0.15f, 0.85f, 1.0f);
	HoverParams.DurationMs = 0;
	HoverParams.bPulse = true;
	HoverParams.PulseFrequencyHz = 0.7f; // slow, calm breathe — not a fast strobe
	HoverParams.Intensity = 2.0f;
	HoverParams.Opacity = 0.45f;
	HoverParams.bSuppressCascade = true;
	HoverHighlightHandle = HS->HighlightTwin(NewId, HoverParams);
}

void UTurboTwinCameraFreeOrbitComponent::ClearHoverHighlight()
{
	if (HoverHighlightHandle != -1)
	{
		if (UWorld* World = GetWorld())
		{
			if (UTwinHighlightSubsystem* HS = World->GetSubsystem<UTwinHighlightSubsystem>())
			{
				HS->ClearHighlight(HoverHighlightHandle);
			}
		}
		HoverHighlightHandle = -1;
	}
	HoveredTwinId.Reset();
}

void UTurboTwinCameraFreeOrbitComponent::ReanchorOrbitToCamera(const FVector& CameraWorldPos, const FVector& NewPivot)
{
	// Convert (CameraWorldPos relative to NewPivot) into spherical coordinates and write
	// them to the base class's Current/Target Yaw/Pitch/Distance. The base TickComponent
	// will then place the camera back at CameraWorldPos via:
	//     camera_world = pawn(=NewPivot) + Offset.normalized × arm_length
	// (the spring arm extends in -control_forward, and control_forward = -Offset.normalized
	// for our control rotation formula, so the math works out to the original camera pos).
	//
	// Snap the spring-arm length immediately so the camera doesn't slide during the
	// per-tick FInterpTo on Arm->TargetArmLength.
	const FVector Offset = CameraWorldPos - NewPivot;
	const float NewDist = Offset.Size();
	if (NewDist <= KINDA_SMALL_NUMBER)
	{
		return;
	}

	const FVector NormOffset = Offset / NewDist;
	const float NewPitch = FMath::Clamp(
		FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(NormOffset.Z, -1.0f, 1.0f))),
		MinPitchAngle, MaxPitchAngle);
	const float NewYaw = FMath::RadiansToDegrees(FMath::Atan2(NormOffset.Y, NormOffset.X));

	CurrentYaw = TargetYaw = NewYaw;
	CurrentPitch = TargetPitch = NewPitch;
	CurrentDistance = TargetDistance = NewDist;

	if (AActor* Owner = GetOwner())
	{
		if (USpringArmComponent* Arm = Owner->FindComponentByClass<USpringArmComponent>())
		{
			Arm->TargetArmLength = NewDist;
		}
	}
}

void UTurboTwinCameraFreeOrbitComponent::AddPanInput(const FVector2D& Delta)
{
	if (!bPivotInitialized || Delta.IsNearlyZero())
	{
		return;
	}

	// WASD pan moves the pivot ACROSS the ground, not in the camera plane. Camera-plane
	// panning (the old camera right/up axes) drove the pivot below the surface whenever the
	// camera was pitched down, leaving the pinned pawn underground where it could not trip
	// ground triggers (e.g. the orientation step marker). Use yaw-only horizontal axes from
	// the camera's own rotation (not the control rotation) so W/S always slide the pivot
	// along the view direction over the terrain regardless of pitch.
	ATurboTwinCameraPawn* CamPawn = Cast<ATurboTwinCameraPawn>(GetOwner());
	UCameraComponent* Camera = CamPawn ? CamPawn->ViewCamera.Get() : nullptr;
	if (!Camera)
	{
		return;
	}

	const FRotator YawRot(0.0f, Camera->GetComponentRotation().Yaw, 0.0f);
	const FVector Forward = FRotationMatrix(YawRot).GetUnitAxis(EAxis::X);
	const FVector Right   = FRotationMatrix(YawRot).GetUnitAxis(EAxis::Y);

	// Scale pan by current orbit distance so pan feels equally fast at any zoom level
	// (a 1-pixel mouse move covers more world distance when zoomed out).
	const float WorldScale = TargetDistance * 0.01f * PanSensitivity;

	// Input delta convention: +X = left, +Y = down (matches the old Mouse2D wiring).
	OrbitPivot += Right * (-Delta.X) * WorldScale;
	OrbitPivot += Forward * (-Delta.Y) * WorldScale;

	// Follow the terrain: re-snap the pivot height to the surface under the new position.
	SnapPivotToTerrain();
}

void UTurboTwinCameraFreeOrbitComponent::SnapPivotToTerrain()
{
	UWorld* World = GetWorld();
	AActor* Owner = GetOwner();
	if (!World || !Owner)
	{
		return;
	}

	const ECollisionChannel TraceChannel = UTurboTwinSettings::Get()
		? UTurboTwinSettings::Get()->TerrainTraceChannel.GetValue()
		: ECC_Visibility;

	// Vertical window around the pivot: generous enough to catch pit floors and hilltops
	// while panning (and to heal a pivot that is already stuck under the surface), bounded
	// so we never trace into Earth-radius territory.
	constexpr float SnapRangeCm = 1000000.0f; // +/- 10 km
	FCollisionQueryParams Params(SCENE_QUERY_STAT(FreeOrbitPanSnap), /*bTraceComplex=*/false, Owner);
	FHitResult Hit;
	if (!World->LineTraceSingleByChannel(Hit,
		OrbitPivot + FVector(0.0f, 0.0f, SnapRangeCm),
		OrbitPivot - FVector(0.0f, 0.0f, SnapRangeCm),
		TraceChannel, Params))
	{
		// Panned over a void (no terrain in range): keep the current height.
		return;
	}

	// Ease toward the surface height instead of hard-snapping. The base orbit component
	// pins the pawn to the pivot with a raw SetActorLocation each tick, so a hard snap
	// would pop the camera when the pan crosses a cliff or building edge.
	const float DeltaTime = World->GetDeltaSeconds();
	OrbitPivot.Z = FMath::FInterpTo(OrbitPivot.Z, Hit.Location.Z, DeltaTime, PositionInterpSpeed);
}

void UTurboTwinCameraFreeOrbitComponent::BeginPan()
{
	bPanActive = false;

	APawn* Pawn = Cast<APawn>(GetOwner());
	APlayerController* PC = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
	UWorld* World = GetWorld();
	if (!PC || !World) { return; }

	float MX, MY;
	if (!PC->GetMousePosition(MX, MY)) { return; }

	FVector RayOrigin, RayDir;
	if (!PC->DeprojectScreenPositionToWorld(MX, MY, RayOrigin, RayDir)) { return; }
	RayDir = RayDir.GetSafeNormal();

	// Grab the visible surface under the cursor (building or terrain) on Visibility.
	FCollisionQueryParams Params(SCENE_QUERY_STAT(FreeOrbitPanGrab), /*bTraceComplex=*/false, Pawn);
	FHitResult Hit;
	const FVector End = RayOrigin + RayDir * MaxTraceDistance;
	const bool bHit = World->LineTraceSingleByChannel(Hit, RayOrigin, End, ECC_Visibility, Params);
	PanGrabPoint = bHit ? Hit.Location : (RayOrigin + RayDir * FallbackDepth);

	// Sphere the grabbed point rides: center = ECEF origin via the scene's CesiumGeoreference
	// (same source EarthOrbit uses); radius = grabbed point's distance from it, so the sphere
	// passes exactly through the grab. No georeference -> fall back to a horizontal plane.
	bPanUseSphere   = UCoordinateConversionLibrary::GetEarthCenter(GetOwner(), PanEarthCenter);
	PanSphereRadius = bPanUseSphere ? FVector::Dist(PanGrabPoint, PanEarthCenter) : 0.0;

	// Anchor for the per-pan distance cap: one drag can't move the pivot more than a bounded
	// multiple of the orbit distance away from here.
	PivotAtPanStart = OrbitPivot;

	bPanActive = true;
}

void UTurboTwinCameraFreeOrbitComponent::UpdatePanToCursor(float DeltaTime)
{
	if (!bPanActive || !bPivotInitialized) { return; }

	APawn* Pawn = Cast<APawn>(GetOwner());
	APlayerController* PC = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
	if (!PC) { return; }

	float MX, MY;
	if (!PC->GetMousePosition(MX, MY)) { return; }

	FVector O, D;
	if (!PC->DeprojectScreenPositionToWorld(MX, MY, O, D)) { return; }
	D = D.GetSafeNormal();

	// Where the cursor ray currently meets the surface the grabbed point rides on.
	FVector PCurr;
	const bool bGot = bPanUseSphere
		? RaySphereNearHit(O, D, PanEarthCenter, PanSphereRadius, PCurr)
		: RayPlaneHit(O, D, PanGrabPoint, FVector::UpVector, PCurr);
	if (!bGot) { return; }  // cursor dragged off the surface - hold position this frame

	// Anchored translation: move the orbit so the grabbed point lands back under the cursor (the
	// pawn is pinned at OrbitPivot and the camera offset is constant during a pan, so translating
	// OrbitPivot translates the camera identically).
	//
	// (1) CATCH-UP LAG: apply only a frame-rate-independent fraction toward the anchor each frame,
	//     so the world follows the cursor with a slight lag and settles after the cursor stops.
	constexpr double PanLagSpeed = 12.0;
	const double Alpha = 1.0 - FMath::Exp(-PanLagSpeed * static_cast<double>(DeltaTime));
	FVector NewPivot = OrbitPivot + (PanGrabPoint - PCurr) * Alpha;

	// (2) MAX PER-PAN DISTANCE: a single drag can't move the pivot farther than a bounded multiple
	//     of the orbit distance from where the grab started. Caps shallow-angle flings (the
	//     anchored translation otherwise covers ~1/sin(angle) of world distance per pixel near
	//     grazing, e.g. 1000 km at a low angle) and keeps the pivot from wandering far off the
	//     curved surface. Release MMB and re-grab to pan further.
	constexpr double PanMaxDistanceFactor = 8.0;
	const double MaxPan = PanMaxDistanceFactor * static_cast<double>(TargetDistance);
	const FVector FromStart = NewPivot - PivotAtPanStart;
	const double DistFromStart = FromStart.Size();
	if (MaxPan > 0.0 && DistFromStart > MaxPan)
	{
		NewPivot = PivotAtPanStart + FromStart * (MaxPan / DistFromStart);
	}

	OrbitPivot = NewPivot;
}

void UTurboTwinCameraFreeOrbitComponent::EndPan()
{
	bPanActive = false;
	// Pan over -> drop the snap preview immediately (no 1-tick lag). The release handler
	// decides snap-or-re-pivot next; if it snaps, Deactivate() also clears, which is harmless.
	ClearHoverHighlight();
}
