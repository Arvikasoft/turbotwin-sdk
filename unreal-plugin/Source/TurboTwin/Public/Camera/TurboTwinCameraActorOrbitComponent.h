// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Camera/TurboTwinCameraOrbitBaseComponent.h"
#include "TurboTwinCameraActorOrbitComponent.generated.h"

/**
 * @brief Orbit camera component that orbits around any target actor.
 *
 * Receives yaw/pitch/zoom input from the camera controller and positions
 * the owning pawn on a spherical orbit around the target actor's location.
 *
 * Starts inactive. Call SetOrbitTarget() then Activate() to begin orbiting.
 */
UCLASS(ClassGroup = (Camera), meta = (BlueprintSpawnableComponent))
class TURBOTWIN_API UTurboTwinCameraActorOrbitComponent : public UTurboTwinCameraOrbitBaseComponent
{
	GENERATED_BODY()

public:
	/** Set the actor to orbit around. */
	UFUNCTION(BlueprintCallable, Category = "Camera|Actor Orbit")
	void SetOrbitTarget(AActor* InTarget);

	/** Get the current orbit target actor. */
	UFUNCTION(BlueprintPure, Category = "Camera|Actor Orbit")
	AActor* GetOrbitTarget() const { return OrbitTarget.Get(); }

	/** Activate the orbit camera. Requires a valid orbit target. */
	virtual void Activate(bool bReset = false) override;

protected:
	//~ UTurboTwinCameraOrbitBaseComponent interface
	virtual bool GetOrbitCenter(FVector& OutCenter) const override;
	virtual void LoadSettingsDefaults() override;
	//~ End UTurboTwinCameraOrbitBaseComponent interface

private:
	TWeakObjectPtr<AActor> OrbitTarget;
};
