// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "TurboTwinFirstPersonPawn.generated.h"

class UCameraComponent;

/**
 * @brief Grounded first-person walking pawn used by ETurboTwinCameraMode::FirstPerson.
 *
 * Subclass of ACharacter so the engine's UCharacterMovementComponent and UCapsuleComponent
 * provide gravity, ground collision, slope handling, step-up, and jump for free. The
 * camera component is attached at eye height on the capsule (no spring arm — first-person
 * view is from inside the capsule).
 *
 * Controller (ATurboTwinCameraController) Possess()es this pawn on entering FirstPerson
 * and Possess()es the regular ATurboTwinCameraPawn back on exit. WASD/arrow movement is
 * routed through Character->AddMovementInput so the movement component handles physics;
 * mouse look uses the standard PlayerController control rotation with bUseControllerRotationYaw
 * making the body turn with yaw while pitch stays on the camera.
 *
 * Defaults are pulled from UTurboTwinSettings on BeginPlay.
 */
UCLASS()
class TURBOTWIN_API ATurboTwinFirstPersonPawn : public ACharacter
{
	GENERATED_BODY()

public:
	ATurboTwinFirstPersonPawn();

	virtual void BeginPlay() override;

	/** First-person camera attached to the capsule at eye height. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	TObjectPtr<UCameraComponent> ViewCamera;
};
