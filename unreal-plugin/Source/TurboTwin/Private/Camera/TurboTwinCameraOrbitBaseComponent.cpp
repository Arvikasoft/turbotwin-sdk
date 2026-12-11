// Copyright 2026 Arvikasoft.

#include "Camera/TurboTwinCameraOrbitBaseComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"

UTurboTwinCameraOrbitBaseComponent::UTurboTwinCameraOrbitBaseComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void UTurboTwinCameraOrbitBaseComponent::BeginPlay()
{
	Super::BeginPlay();

	LoadSettingsDefaults();
}

void UTurboTwinCameraOrbitBaseComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (!IsActive())
	{
		return;
	}

	FVector Center;
	if (!GetOrbitCenter(Center))
	{
		return;
	}

	APawn* Pawn = Cast<APawn>(GetOwner());
	USpringArmComponent* Arm = GetSpringArm();
	if (!Pawn || !Arm)
	{
		return;
	}

	APlayerController* PC = Cast<APlayerController>(Pawn->GetController());
	if (!PC)
	{
		return;
	}

	// Keep pawn at orbit center (handles moving targets like actor orbit)
	Pawn->SetActorLocation(Center);

	// Auto-rotate: continuously advance target yaw
	if (AutoRotateSpeed != 0.0f)
	{
		TargetYaw += AutoRotateSpeed * DeltaTime;

		// Keep yaw in a bounded range to prevent float precision loss during long orbits.
		// Wrap both current and target together so the interpolation delta is preserved.
		if (FMath::Abs(TargetYaw) > 360.0f)
		{
			float Wrap = FMath::Fmod(TargetYaw, 360.0f);
			float Delta = Wrap - TargetYaw;
			TargetYaw = Wrap;
			CurrentYaw += Delta;
		}
	}

	// Cinematic timer: count down and auto-stop when expired
	if (bCinematicOrbitActive && CinematicTimeRemaining > 0.0f)
	{
		CinematicTimeRemaining -= DeltaTime;
		if (CinematicTimeRemaining <= 0.0f)
		{
			StopCinematicOrbit();
			OnCinematicOrbitComplete.Broadcast();
			return;
		}
	}

	if (bClampPitch)
	{
		// Clamp target pitch defensively before interpolation to prevent oscillation
		// (interp toward out-of-bounds target -> clamp -> interp back -> clamp loop)
		TargetPitch = FMath::Clamp(TargetPitch, MinPitchAngle, MaxPitchAngle);
	}
	else if (FMath::Abs(TargetPitch) > 360.0f)
	{
		// Wrap pitch like yaw to prevent float precision loss during long unbounded rotations.
		// Apply the same delta to CurrentPitch so the interpolation gap is preserved.
		const float Wrap = FMath::Fmod(TargetPitch, 360.0f);
		const float Delta = Wrap - TargetPitch;
		TargetPitch = Wrap;
		CurrentPitch += Delta;
	}

	// Smooth interpolation toward targets
	CurrentYaw = FMath::FInterpTo(CurrentYaw, TargetYaw, DeltaTime, PositionInterpSpeed);
	CurrentPitch = FMath::FInterpTo(CurrentPitch, TargetPitch, DeltaTime, PositionInterpSpeed);

	// Smooth zoom
	Arm->TargetArmLength = FMath::FInterpTo(Arm->TargetArmLength, TargetDistance, DeltaTime, PositionInterpSpeed);
	CurrentDistance = Arm->TargetArmLength;

	// Set control rotation from yaw/pitch — the spring arm follows this to orbit the camera
	PC->SetControlRotation(ComputeControlRotationFromOrbit());
}

void UTurboTwinCameraOrbitBaseComponent::Activate(bool bReset)
{
	FVector Center;
	if (!GetOrbitCenter(Center))
	{
		UE_LOG(LogTemp, Warning, TEXT("%s::Activate - Could not get orbit center."), *GetClass()->GetName());
		return;
	}

	APawn* Pawn = Cast<APawn>(GetOwner());
	USpringArmComponent* Arm = GetSpringArm();
	if (!Pawn || !Arm)
	{
		UE_LOG(LogTemp, Warning, TEXT("%s::Activate - No pawn or spring arm."), *GetClass()->GetName());
		return;
	}

	APlayerController* PC = Cast<APlayerController>(Pawn->GetController());
	if (!PC)
	{
		return;
	}

	// Compute initial orbit from current camera position relative to orbit center
	FVector CameraLocation = Pawn->GetActorLocation();
	FVector Offset = CameraLocation - Center;
	float DistToCenter = Offset.Size();

	if (DistToCenter > KINDA_SMALL_NUMBER)
	{
		// Camera is away from center — orbit from current direction
		FVector NormOffset = Offset / DistToCenter;
		const float ComputedPitch = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(NormOffset.Z, -1.0f, 1.0f)));
		CurrentPitch = bClampPitch ? FMath::Clamp(ComputedPitch, MinPitchAngle, MaxPitchAngle) : ComputedPitch;
		CurrentYaw = FMath::RadiansToDegrees(FMath::Atan2(NormOffset.Y, NormOffset.X));
		// The landed distance is authoritative: a radius-aware FlyToTwin (e.g. a consumer's
		// DTDL `radius` override) may place the camera well inside MinDistance or beyond
		// MaxDistance, and clamping here would teleport the camera away from the just-flown
		// pose. MinDistance/MaxDistance are user-zoom limits (see AddZoomInput), not
		// authoritative state bounds.
		TargetDistance = DistToCenter;
	}
	else
	{
		// Camera is at center — use defaults
		CurrentPitch = 0.0f;
		CurrentYaw = 0.0f;
		TargetDistance = DefaultDistance;
	}

	TargetYaw = CurrentYaw;
	TargetPitch = CurrentPitch;

	// Move pawn to orbit center
	Pawn->SetActorLocation(Center);

	// Set spring arm distance (snap immediately, no interpolation on activation)
	Arm->TargetArmLength = TargetDistance;
	CurrentDistance = TargetDistance;

	// Set control rotation so camera faces the orbit center
	PC->SetControlRotation(ComputeControlRotationFromOrbit());

	// Ensure spring arm ticks after this component so it reads the latest control rotation.
	// Note: this reprioritisation only takes effect starting next frame, which is why we
	// also need the explicit TickComponent() call below.
	Arm->AddTickPrerequisiteComponent(this);

	// Force the spring arm to recompute its cached socket transform THIS frame. Without
	// this, the spring arm's internal RelativeSocketLocation is still based on the old
	// TargetArmLength (0 in FreeLook), so the camera renders at the pawn location — now
	// the twin origin — for exactly one frame before the arm's own scheduled tick catches
	// up. That's the "flicker to twin origin" visible when handing off from flight to orbit.
	// USpringArmComponent::UpdateDesiredArmLocation is protected, but TickComponent is
	// public and calls it internally with the component's current settings. Passing 0.0f
	// delta + a null tick function is safe: the base UActorComponent::TickComponent is
	// empty, and USpringArmComponent never dereferences ThisTickFunction.
	Arm->TickComponent(0.0f, LEVELTICK_All, nullptr);

	UE_LOG(LogTemp, Log, TEXT("%s::Activate - Center=(%.1f, %.1f, %.1f) Distance=%.1f [%.1f-%.1f] Yaw=%.1f Pitch=%.1f"),
		*GetClass()->GetName(), Center.X, Center.Y, Center.Z,
		TargetDistance, MinDistance, MaxDistance, CurrentYaw, CurrentPitch);

	Super::Activate(bReset);
	SetComponentTickEnabled(true);
}

void UTurboTwinCameraOrbitBaseComponent::Deactivate()
{
	APawn* Pawn = Cast<APawn>(GetOwner());
	USpringArmComponent* Arm = GetSpringArm();

	if (Pawn && Arm && Arm->TargetArmLength > 0.0f)
	{
		APlayerController* PC = Cast<APlayerController>(Pawn->GetController());
		if (PC)
		{
			// Move pawn to where the camera currently is (end of spring arm).
			// Spring arm places camera at: PawnPos - Forward * ArmLength
			FVector Forward = PC->GetControlRotation().Vector();
			FVector CameraPos = Pawn->GetActorLocation() - Forward * Arm->TargetArmLength;
			Pawn->SetActorLocation(CameraPos);
		}

		// Remove tick prerequisite and reset spring arm for FreeLook
		Arm->RemoveTickPrerequisiteComponent(this);
		Arm->TargetArmLength = 0.0f;
	}

	// Clear cinematic state on deactivation
	if (bCinematicOrbitActive)
	{
		StopCinematicOrbit();
	}

	Super::Deactivate();
	SetComponentTickEnabled(false);
}

void UTurboTwinCameraOrbitBaseComponent::AddYawInput(float Value)
{
	TargetYaw += Value * InputSensitivity * GetRotationInputScale();
}

void UTurboTwinCameraOrbitBaseComponent::AddPitchInput(float Value)
{
	const float NewPitch = TargetPitch + Value * InputSensitivity * GetRotationInputScale();
	TargetPitch = bClampPitch ? FMath::Clamp(NewPitch, MinPitchAngle, MaxPitchAngle) : NewPitch;
}

void UTurboTwinCameraOrbitBaseComponent::AddZoomInput(float Value)
{
	// Exponential zoom: each input unit scales TargetDistance by a fixed percentage,
	// so "one notch" feels the same whether you're at 10 m from a twin or 10 km out
	// in Earth orbit. Positive Value grows distance (zoom out), negative shrinks it
	// (zoom in). ZoomSensitivity is the per-unit exponent — e.g. 0.15 means one input
	// unit is ~+16% zoom out (exp(0.15)) or ~-14% zoom in (exp(-0.15)).
	//
	// Allow the orbit to start outside [MinDistance, MaxDistance] — the fly-to landing
	// distance is authoritative (see Activate()). In that case, zoom input must only be
	// allowed in the direction that moves TargetDistance *toward* the valid range;
	// pushing further away would snap-clamp back and feel like a teleport.
	const float Proposed = TargetDistance * FMath::Exp(Value * ZoomSensitivity);

	if (TargetDistance < MinDistance)
	{
		// Already too close — only honor zoom-out (Value > 0), cap at MinDistance.
		if (Value > 0.0f)
		{
			TargetDistance = FMath::Min(Proposed, MinDistance);
		}
	}
	else if (TargetDistance > MaxDistance)
	{
		// Already too far — only honor zoom-in (Value < 0), cap at MaxDistance.
		if (Value < 0.0f)
		{
			TargetDistance = FMath::Max(Proposed, MaxDistance);
		}
	}
	else
	{
		TargetDistance = FMath::Clamp(Proposed, MinDistance, MaxDistance);
	}
}

void UTurboTwinCameraOrbitBaseComponent::SetAutoRotateSpeed(float DegreesPerSecond)
{
	AutoRotateSpeed = DegreesPerSecond;
}

void UTurboTwinCameraOrbitBaseComponent::StartCinematicOrbit(float Duration)
{
	bCinematicOrbitActive = true;
	CinematicTimeRemaining = Duration;
}

void UTurboTwinCameraOrbitBaseComponent::StopCinematicOrbit()
{
	bCinematicOrbitActive = false;
	CinematicTimeRemaining = 0.0f;
	AutoRotateSpeed = 0.0f;
}

void UTurboTwinCameraOrbitBaseComponent::LoadSettingsDefaults()
{
	// Base implementation does nothing. Subclasses override to read their specific settings.
}

FRotator UTurboTwinCameraOrbitBaseComponent::ComputeControlRotationFromOrbit() const
{
	// Direct mapping from orbit spherical coordinates to control rotation.
	// The spring arm places the camera at: PawnPos - ControlRot.Vector() * ArmLength
	// So the control rotation must face from camera toward orbit center (= opposite of offset).
	// Orbit yaw 0° = camera at +X → control rotation faces -X → yaw = 180°
	// Orbit pitch positive = camera above → control rotation looks down → pitch negative
	// Using direct math avoids atan2 discontinuities that cause jumps at angle boundaries.
	return FRotator(-CurrentPitch, CurrentYaw + 180.0f, 0.0f);
}

USpringArmComponent* UTurboTwinCameraOrbitBaseComponent::GetSpringArm() const
{
	if (AActor* Owner = GetOwner())
	{
		return Owner->FindComponentByClass<USpringArmComponent>();
	}
	return nullptr;
}
