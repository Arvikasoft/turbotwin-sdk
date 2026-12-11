// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TurboTwinCameraOrbitBaseComponent.generated.h"

/**
 * @brief Abstract base class for orbit camera components using a Spring Arm.
 *
 * When activated, moves the owning pawn to the orbit center and uses the pawn's
 * USpringArmComponent for camera distance. The component manages its own yaw/pitch
 * state to correctly orbit around spherical bodies (avoiding the world-axis rolling
 * problem with controller rotation). Each tick it computes the control rotation
 * from yaw/pitch and sets it directly, so the spring arm positions the camera correctly.
 *
 * Subclasses only need to implement GetOrbitCenter() to define what the camera
 * orbits around.
 *
 * Starts inactive. Call Activate() to begin orbiting, Deactivate() to stop.
 */
UCLASS(Abstract, ClassGroup = (Camera))
class TURBOTWIN_API UTurboTwinCameraOrbitBaseComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTurboTwinCameraOrbitBaseComponent();

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Activate the orbit camera. Moves pawn to orbit center, sets spring arm distance. */
	virtual void Activate(bool bReset = false) override;

	/** Deactivate the orbit camera. Moves pawn to camera position, resets spring arm. */
	virtual void Deactivate() override;

	/** Add yaw input (horizontal orbit rotation). */
	void AddYawInput(float Value);

	/** Add pitch input (vertical orbit rotation). */
	void AddPitchInput(float Value);

	/** Add zoom input (change orbit distance). Positive = zoom out. */
	void AddZoomInput(float Value);

	/**
	 * Start auto-rotating at the given speed. Use 0 to stop.
	 * @param DegreesPerSecond Rotation speed (positive = clockwise when viewed from above).
	 */
	void SetAutoRotateSpeed(float DegreesPerSecond);

	/** Get the current auto-rotate speed. */
	float GetAutoRotateSpeed() const { return AutoRotateSpeed; }

	/**
	 * Start a cinematic orbit that auto-stops after a duration.
	 * @param Duration Seconds to orbit before auto-stopping. 0 = indefinite (manual stop only).
	 */
	void StartCinematicOrbit(float Duration = 0.0f);

	/** Stop cinematic orbit (clears auto-rotate and timer). */
	void StopCinematicOrbit();

	/** Whether a cinematic orbit is currently active. */
	bool IsCinematicOrbitActive() const { return bCinematicOrbitActive; }

	/** Broadcast when a timed cinematic orbit completes its duration. */
	DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnCinematicOrbitComplete);

	UPROPERTY(BlueprintAssignable, Category = "Camera|Orbit")
	FOnCinematicOrbitComplete OnCinematicOrbitComplete;

	//~ Orbit Parameters (defaults read from settings via LoadSettingsDefaults, overridable per-instance)

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Orbit")
	float DefaultDistance = 1500000000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Orbit")
	float MinDistance = 700000000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Orbit")
	float MaxDistance = 5000000000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Orbit")
	float PositionInterpSpeed = 3.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Orbit")
	float InputSensitivity = 1.0f;

	/** Exponential zoom rate — fraction per input unit. One input unit scales distance by exp(+/-ZoomSensitivity). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Orbit")
	float ZoomSensitivity = 0.15f;

	/** Minimum pitch angle in degrees (negative = look up / camera below horizon). Clamp to prevent camera going underground. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Orbit", meta = (ClampMin = "-89", ClampMax = "89"))
	float MinPitchAngle = -89.0f;

	/** Maximum pitch angle in degrees (positive = look down / camera above). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Orbit", meta = (ClampMin = "-89", ClampMax = "89"))
	float MaxPitchAngle = 89.0f;

	/**
	 * When true, pitch is clamped to [MinPitchAngle, MaxPitchAngle]. When false, pitch is
	 * unbounded so the camera can do a full 360-degree spin over the orbit target. The
	 * camera will appear inverted briefly when crossing the poles since roll stays at 0.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Orbit")
	bool bClampPitch = true;

	//~ Begin Debug State (read-only, visible in editor details panel at runtime)

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera|Orbit|Debug", meta = (DisplayName = "Current Yaw"))
	float CurrentYaw = 0.0f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera|Orbit|Debug", meta = (DisplayName = "Current Pitch"))
	float CurrentPitch = 0.0f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera|Orbit|Debug", meta = (DisplayName = "Current Distance"))
	float CurrentDistance = 0.0f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera|Orbit|Debug", meta = (DisplayName = "Target Yaw"))
	float TargetYaw = 0.0f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera|Orbit|Debug", meta = (DisplayName = "Target Pitch"))
	float TargetPitch = 0.0f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera|Orbit|Debug", meta = (DisplayName = "Target Distance"))
	float TargetDistance = 0.0f;

	//~ End Debug State

protected:
	/**
	 * Get the current orbit center position.
	 * @param OutCenter Receives the orbit center in world space.
	 * @return True if the center is valid and orbiting should proceed.
	 */
	virtual bool GetOrbitCenter(FVector& OutCenter) const PURE_VIRTUAL(UTurboTwinCameraOrbitBaseComponent::GetOrbitCenter, return false;);

	/** Override in subclasses to read specific settings (called from BeginPlay). */
	virtual void LoadSettingsDefaults();

	/**
	 * Multiplier applied to yaw/pitch input on top of InputSensitivity. Subclasses override to
	 * scale rotation with zoom (e.g. Earth orbit slows down as the camera nears the surface).
	 */
	virtual float GetRotationInputScale() const { return 1.0f; }

private:
	/** Compute the control rotation that makes the spring arm place the camera at the correct orbit position. */
	FRotator ComputeControlRotationFromOrbit() const;

	/** Find the USpringArmComponent on the owning actor. */
	class USpringArmComponent* GetSpringArm() const;

	/** Auto-rotation speed in degrees per second. 0 = no auto-rotation. */
	float AutoRotateSpeed = 0.0f;

	/** Whether a cinematic orbit sequence is active. */
	bool bCinematicOrbitActive = false;

	/** Remaining time for cinematic orbit (<=0 means indefinite). */
	float CinematicTimeRemaining = 0.0f;
};
