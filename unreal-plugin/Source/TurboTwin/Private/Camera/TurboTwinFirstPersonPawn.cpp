// Copyright 2026 Arvikasoft.

#include "Camera/TurboTwinFirstPersonPawn.h"
#include "ProjectSettings/TurboTwinSettings.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"

ATurboTwinFirstPersonPawn::ATurboTwinFirstPersonPawn()
{
	// Apply settings defaults at construction so the CDO matches the project settings
	// (BeginPlay re-applies them in case a property was changed after CDO creation —
	// belt + suspenders since the settings UPROPERTY entries are Config-driven).
	const UTurboTwinSettings* Settings = UTurboTwinSettings::Get();

	if (UCapsuleComponent* Capsule = GetCapsuleComponent())
	{
		const float HalfHeight = Settings ? Settings->FirstPersonCapsuleHalfHeight : 88.0f;
		const float Radius     = Settings ? Settings->FirstPersonCapsuleRadius     : 34.0f;
		Capsule->InitCapsuleSize(Radius, HalfHeight);

		// Never let another PAWN body-block the walker. A host game's user-presence avatars
		// use the engine 'Pawn' profile, and the LOCAL user's avatar tracks the local view —
		// so entering walk mode drops this capsule straight inside its own avatar's collision
		// and the character is pinned: floor NOT-walkable, acceleration stays 0, and only a
		// jump breaks it out. Remote avatars would do the same on contact. Terrain is
		// unaffected — ground surfaces are WorldStatic, which this still blocks.
		Capsule->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	}

	if (UCharacterMovementComponent* CMC = GetCharacterMovement())
	{
		CMC->MaxWalkSpeed  = Settings ? Settings->FirstPersonWalkSpeed       : 600.0f;
		CMC->JumpZVelocity = Settings ? Settings->FirstPersonJumpVelocity    : 600.0f;
		CMC->GravityScale  = Settings ? Settings->FirstPersonGravityScale    : 2.5f;
		CMC->bOrientRotationToMovement = false;  // body yaw follows controller yaw, not movement direction
	}

	// Body turns with controller yaw; pitch stays on camera so mouse-up looks up.
	bUseControllerRotationYaw   = true;
	bUseControllerRotationPitch = false;
	bUseControllerRotationRoll  = false;

	// Eye-height camera attached to the capsule. No spring arm in first-person.
	ViewCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("ViewCamera"));
	ViewCamera->SetupAttachment(GetCapsuleComponent());
	const float EyeOffset = Settings ? Settings->FirstPersonEyeHeightOffset : 64.0f;
	ViewCamera->SetRelativeLocation(FVector(0.0f, 0.0f, EyeOffset));
	ViewCamera->bUsePawnControlRotation = true;  // mouse pitch on the camera

	// Possessed manually by ATurboTwinCameraController on mode switch — don't auto-possess.
	AutoPossessPlayer = EAutoReceiveInput::Disabled;
}

void ATurboTwinFirstPersonPawn::BeginPlay()
{
	Super::BeginPlay();

	// Re-apply settings live in case the CDO snapshot is stale (settings changed in ini
	// after CDO was constructed). Cheap, idempotent.
	if (const UTurboTwinSettings* Settings = UTurboTwinSettings::Get())
	{
		if (UCapsuleComponent* Capsule = GetCapsuleComponent())
		{
			Capsule->SetCapsuleSize(Settings->FirstPersonCapsuleRadius, Settings->FirstPersonCapsuleHalfHeight);
			Capsule->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore); // see the constructor's note
		}
		if (UCharacterMovementComponent* CMC = GetCharacterMovement())
		{
			CMC->MaxWalkSpeed  = Settings->FirstPersonWalkSpeed;
			CMC->JumpZVelocity = Settings->FirstPersonJumpVelocity;
			CMC->GravityScale   = Settings->FirstPersonGravityScale;
		}
		if (ViewCamera)
		{
			ViewCamera->SetRelativeLocation(FVector(0.0f, 0.0f, Settings->FirstPersonEyeHeightOffset));
		}
	}
}
