// Copyright 2026 Arvikasoft.

#include "Camera/TurboTwinCameraPawn.h"
#include "Camera/TurboTwinCameraFlightComponent.h"
#include "Camera/TurboTwinCameraEarthOrbitComponent.h"
#include "Camera/TurboTwinCameraActorOrbitComponent.h"
#include "Camera/TurboTwinCameraFreeOrbitComponent.h"
#include "Camera/TurboTwinCameraController.h"
#include "Camera/OrbitPivotMarkerWidget.h"
#include "Camera/CameraComponent.h"
#include "Components/WidgetComponent.h"
#include "GameFramework/SpringArmComponent.h"

ATurboTwinCameraPawn::ATurboTwinCameraPawn()
{
	PrimaryActorTick.bCanEverTick = false;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	// Spring arm: length 0 for FreeLook, orbit components set length > 0 for orbit modes
	CameraArm = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraArm"));
	CameraArm->SetupAttachment(SceneRoot);
	CameraArm->TargetArmLength = 0.0f;
	CameraArm->bUsePawnControlRotation = true;
	CameraArm->bDoCollisionTest = false;
	CameraArm->bEnableCameraLag = false;
	CameraArm->bEnableCameraRotationLag = false;

	ViewCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("ViewCamera"));
	ViewCamera->SetupAttachment(CameraArm, USpringArmComponent::SocketName);

	FlightComponent = CreateDefaultSubobject<UTurboTwinCameraFlightComponent>(TEXT("FlightComponent"));

	EarthOrbitComponent = CreateDefaultSubobject<UTurboTwinCameraEarthOrbitComponent>(TEXT("EarthOrbitComponent"));
	ActorOrbitComponent = CreateDefaultSubobject<UTurboTwinCameraActorOrbitComponent>(TEXT("ActorOrbitComponent"));
	FreeOrbitComponent = CreateDefaultSubobject<UTurboTwinCameraFreeOrbitComponent>(TEXT("FreeOrbitComponent"));

	// FreeOrbit pivot marker — UWidgetComponent in EWidgetSpace::Screen so the marker
	// keeps a true constant pixel size at any orbit zoom (same mechanism twin icons
	// use). The base orbit component pins the pawn's location to the orbit center
	// each tick, so attaching to the scene root puts the widget at the pivot with no
	// per-frame sync. Hidden by default; FreeOrbit::Activate flips it on.
	PivotMarkerWidgetClass = UOrbitPivotMarkerWidget::StaticClass();

	PivotMarkerWidget = CreateDefaultSubobject<UWidgetComponent>(TEXT("PivotMarkerWidget"));
	PivotMarkerWidget->SetupAttachment(SceneRoot);
	PivotMarkerWidget->SetWidgetClass(PivotMarkerWidgetClass);
	PivotMarkerWidget->SetWidgetSpace(EWidgetSpace::Screen);
	PivotMarkerWidget->SetDrawAtDesiredSize(false);
	PivotMarkerWidget->SetDrawSize(FVector2D(8.0f, 8.0f));
	PivotMarkerWidget->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PivotMarkerWidget->SetGenerateOverlapEvents(false);
	PivotMarkerWidget->SetCastShadow(false);
	PivotMarkerWidget->SetVisibility(false);    // hidden until FreeOrbit::Activate flips it on

	AutoPossessPlayer = EAutoReceiveInput::Player0;
}

bool ATurboTwinCameraPawn::ActivateCameraMode(ETurboTwinCameraMode NewMode)
{
	// Deactivate all orbit components (Deactivate handles pawn repositioning and arm reset)
	if (EarthOrbitComponent && EarthOrbitComponent->IsActive())
	{
		EarthOrbitComponent->Deactivate();
	}
	if (ActorOrbitComponent && ActorOrbitComponent->IsActive())
	{
		ActorOrbitComponent->Deactivate();
	}
	if (FreeOrbitComponent && FreeOrbitComponent->IsActive())
	{
		FreeOrbitComponent->Deactivate();
	}

	auto PlayerCtor = Cast<ATurboTwinCameraController>(GetController());

	if (PlayerCtor)
	{
		PlayerCtor->CurrentMouseCursor = EMouseCursor::Default;
	}

	// Activate the appropriate orbit component
	switch (NewMode)
	{
	case ETurboTwinCameraMode::EarthOrbit:
		if (EarthOrbitComponent)
		{
			if (PlayerCtor)
			{
				PlayerCtor->CurrentMouseCursor = EMouseCursor::GrabHand;
			}

			EarthOrbitComponent->Activate();
			if (!EarthOrbitComponent->IsActive())
			{
				return false;
			}
		}
		
		break;

	case ETurboTwinCameraMode::ActorOrbit:
		if (ActorOrbitComponent)
		{
			if (PlayerCtor)
			{
				PlayerCtor->CurrentMouseCursor = EMouseCursor::GrabHand;
			}

			ActorOrbitComponent->Activate();
			if (!ActorOrbitComponent->IsActive())
			{
				return false;
			}
		}
		break;

	case ETurboTwinCameraMode::FreeOrbit:
		if (FreeOrbitComponent)
		{
			if (PlayerCtor)
			{
				PlayerCtor->CurrentMouseCursor = EMouseCursor::GrabHand;
			}

			FreeOrbitComponent->Activate();
			if (!FreeOrbitComponent->IsActive())
			{
				return false;
			}
		}
		break;

	case ETurboTwinCameraMode::FreeLook:
	case ETurboTwinCameraMode::FlyTo:
	default:
		break;
	}

	return true;
}
