// Copyright 2026 Arvikasoft.

#include "Camera/TurboTwinCameraEarthOrbitComponent.h"
#include "ProjectSettings/TurboTwinSettings.h"
#include "GeoreferencingFunctionLib.h"

void UTurboTwinCameraEarthOrbitComponent::LoadSettingsDefaults()
{
	if (const UTurboTwinSettings* Settings = UTurboTwinSettings::Get())
	{
		DefaultDistance = Settings->EarthOrbitDefaultDistance;
		MinDistance = Settings->EarthOrbitMinDistance;
		MaxDistance = Settings->EarthOrbitMaxDistance;
		PositionInterpSpeed = Settings->EarthOrbitPositionInterpSpeed;
		InputSensitivity = Settings->EarthOrbitInputSensitivity;
		ZoomSensitivity = Settings->EarthOrbitZoomSensitivity;
	}
}

void UTurboTwinCameraEarthOrbitComponent::Activate(bool bReset)
{
	ComputeEarthCenter();
	if (!bEarthCenterValid)
	{
		UE_LOG(LogTemp, Warning, TEXT("UTurboTwinCameraEarthOrbitComponent::Activate - Could not compute Earth center. Is GeoReferencingSystem or CesiumGeoreference in the scene?"));
		return;
	}

	Super::Activate(bReset);
}

float UTurboTwinCameraEarthOrbitComponent::GetRotationInputScale() const
{
	// Rotation at a fixed angular rate sweeps the same arc of surface no matter how close the
	// camera is, so near the ground it races. Scale by altitude above the surface relative to
	// the default altitude: 1.0 at DefaultDistance and beyond, shrinking linearly on the way in.
	constexpr float EarthRadiusCm = 637813700.0f; // WGS84 semi-major axis
	const float DefaultAltitude = FMath::Max(DefaultDistance - EarthRadiusCm, 1.0f);
	const float Altitude = TargetDistance - EarthRadiusCm;
	return FMath::Clamp(Altitude / DefaultAltitude, 0.001f, 1.0f);
}

bool UTurboTwinCameraEarthOrbitComponent::GetOrbitCenter(FVector& OutCenter) const
{
	if (!bEarthCenterValid)
	{
		return false;
	}
	OutCenter = EarthCenterLocation;
	return true;
}

void UTurboTwinCameraEarthOrbitComponent::ComputeEarthCenter()
{
	// Earth center is ECEF (0,0,0), converted through the scene's georeference so it
	// matches Cesium's rendering frame exactly. (0,0,0) is a valid answer: a true-origin
	// georeference puts the Unreal origin at the Earth's center.
	bEarthCenterValid = UCoordinateConversionLibrary::GetEarthCenter(GetOwner(), EarthCenterLocation);
}
