// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Camera/TurboTwinCameraOrbitBaseComponent.h"
#include "TurboTwinCameraEarthOrbitComponent.generated.h"

/**
 * @brief Orbit camera component that orbits around Earth's center.
 *
 * Auto-discovers a geo-referencing system to compute the Earth center in Unreal
 * world space. Supports both Unreal's native AGeoReferencingSystem and
 * CesiumGeoreference (via the GeoreferencingHelper plugin).
 *
 * Uses a Spring Arm for orbit distance. Controller rotation naturally orbits
 * the camera around the Earth center.
 *
 * Starts inactive. Call Activate() to begin orbiting, Deactivate() to stop.
 */
UCLASS(ClassGroup = (Camera), meta = (BlueprintSpawnableComponent))
class TURBOTWIN_API UTurboTwinCameraEarthOrbitComponent : public UTurboTwinCameraOrbitBaseComponent
{
	GENERATED_BODY()

public:
	/** Activate the orbit camera. Computes Earth center, then delegates to base. */
	virtual void Activate(bool bReset = false) override;

protected:
	//~ UTurboTwinCameraOrbitBaseComponent interface
	virtual bool GetOrbitCenter(FVector& OutCenter) const override;
	virtual void LoadSettingsDefaults() override;
	virtual float GetRotationInputScale() const override;
	//~ End UTurboTwinCameraOrbitBaseComponent interface

private:
	/** Compute the Earth center in Unreal world space using GeoReferencingSystem or CesiumGeoreference. */
	void ComputeEarthCenter();

	FVector EarthCenterLocation = FVector::ZeroVector;
	bool bEarthCenterValid = false;
};
