// Copyright 2026 Arvikasoft.

#include "Camera/TurboTwinCameraActorOrbitComponent.h"
#include "ProjectSettings/TurboTwinSettings.h"
#include "TwinActor.h"

void UTurboTwinCameraActorOrbitComponent::LoadSettingsDefaults()
{
	if (const UTurboTwinSettings* Settings = UTurboTwinSettings::Get())
	{
		DefaultDistance = Settings->ActorOrbitDefaultDistance;
		MinDistance = Settings->ActorOrbitMinDistance;
		MaxDistance = Settings->ActorOrbitMaxDistance;
		PositionInterpSpeed = Settings->ActorOrbitPositionInterpSpeed;
		InputSensitivity = Settings->ActorOrbitInputSensitivity;
		ZoomSensitivity = Settings->ActorOrbitZoomSensitivity;
		MinPitchAngle = Settings->ActorOrbitMinPitchAngle;
		MaxPitchAngle = Settings->ActorOrbitMaxPitchAngle;
		bClampPitch = Settings->bActorOrbitClampPitch;
	}
}

void UTurboTwinCameraActorOrbitComponent::SetOrbitTarget(AActor* InTarget)
{
	OrbitTarget = InTarget;
}

void UTurboTwinCameraActorOrbitComponent::Activate(bool bReset)
{
	if (!OrbitTarget.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("UTurboTwinCameraActorOrbitComponent::Activate - No valid orbit target set."));
		return;
	}

	Super::Activate(bReset);
}

bool UTurboTwinCameraActorOrbitComponent::GetOrbitCenter(FVector& OutCenter) const
{
	AActor* Target = OrbitTarget.Get();
	if (!Target)
	{
		UE_LOG(LogTemp, Warning, TEXT("UTurboTwinCameraActorOrbitComponent - Orbit target lost."));
		return false;
	}

	// Orbit a twin around its GEOMETRY, not its pivot. For assets authored relative to a shared
	// USD scene root the pivot sits at that root while the meshes are elsewhere, so a
	// pivot-centred orbit would swing around empty ground. Non-twin targets keep using their
	// own actor location, and a twin with no visual model loaded falls back to the same.
	if (const ATwinActor* TwinTarget = Cast<ATwinActor>(Target))
	{
		OutCenter = TwinTarget->GetGeometryCentreWorldLocation();
		return true;
	}

	OutCenter = Target->GetActorLocation();
	return true;
}
