// Copyright 2026 Arvikasoft.

#include "Camera/TurboTwinCameraController.h"
#include "Camera/TurboTwinCameraPawn.h"
#include "Camera/TurboTwinCameraFlightComponent.h"
#include "Camera/TurboTwinCameraOrbitBaseComponent.h"
#include "Camera/TurboTwinCameraEarthOrbitComponent.h"
#include "Camera/TurboTwinCameraActorOrbitComponent.h"
#include "Camera/TurboTwinCameraFreeOrbitComponent.h"
#include "Camera/TurboTwinFirstPersonPawn.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "ProjectSettings/TurboTwinSettings.h"
#include "TurboTwinSubsystem.h"
#include "TwinActor.h"
#include "GeoreferencingFunctionLib.h"
#include "Highlight/TwinHighlightSubsystem.h"
#include "Components/Geospatial/GeoVisualComponent.h"
#include "Components/Geospatial/GeoVisualActor.h"
#include "Kismet/GameplayStatics.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputMappingContext.h"
#include "InputAction.h"
#include "InputModifiers.h"
#include "Handlers/CommandTestWidget.h"
#include "Framework/Application/SlateApplication.h"
#include "Engine/GameViewportClient.h"
#include "Widgets/SOverlay.h"
#include "DrawDebugHelpers.h"
#include "UI/TurboTwinUIVisibilitySubsystem.h"
#include "UI/TurboTwinSystemMenuSubsystem.h"
#include "Camera/CameraComponent.h"


ATurboTwinCameraController::ATurboTwinCameraController()
{
	// Create Enhanced Input assets programmatically
	MoveAction = CreateDefaultSubobject<UInputAction>(TEXT("IA_Move"));
	MoveAction->ValueType = EInputActionValueType::Axis2D;

	LookAction = CreateDefaultSubobject<UInputAction>(TEXT("IA_Look"));
	LookAction->ValueType = EInputActionValueType::Axis2D;

	VerticalMoveAction = CreateDefaultSubobject<UInputAction>(TEXT("IA_VerticalMove"));
	VerticalMoveAction->ValueType = EInputActionValueType::Axis1D;

	SpeedChangeAction = CreateDefaultSubobject<UInputAction>(TEXT("IA_SpeedChange"));
	SpeedChangeAction->ValueType = EInputActionValueType::Axis1D;

	SpeedUpAction = CreateDefaultSubobject<UInputAction>(TEXT("IA_SpeedUp"));
	SpeedUpAction->ValueType = EInputActionValueType::Boolean;

	SpeedDownAction = CreateDefaultSubobject<UInputAction>(TEXT("IA_SpeedDown"));
	SpeedDownAction->ValueType = EInputActionValueType::Boolean;

	RightMouseAction = CreateDefaultSubobject<UInputAction>(TEXT("IA_RightMouse"));
	RightMouseAction->ValueType = EInputActionValueType::Boolean;

	MiddleMouseAction = CreateDefaultSubobject<UInputAction>(TEXT("IA_MiddleMouse"));
	MiddleMouseAction->ValueType = EInputActionValueType::Boolean;

	JumpAction = CreateDefaultSubobject<UInputAction>(TEXT("IA_Jump"));
	JumpAction->ValueType = EInputActionValueType::Boolean;

	TestTraceAction = CreateDefaultSubobject<UInputAction>(TEXT("IA_TestTrace"));
	TestTraceAction->ValueType = EInputActionValueType::Boolean;

	// Create mapping context and bind keys
	CameraMappingContext = CreateDefaultSubobject<UInputMappingContext>(TEXT("IMC_Camera"));

	// --- Move (WASD) ---
	// W = forward (+Y in Axis2D)
	{
		FEnhancedActionKeyMapping& Mapping = CameraMappingContext->MapKey(MoveAction, EKeys::W);
		UInputModifierSwizzleAxis* Swizzle = NewObject<UInputModifierSwizzleAxis>(CameraMappingContext);
		Swizzle->Order = EInputAxisSwizzle::YXZ;
		Mapping.Modifiers.Add(Swizzle);
	}
	// S = backward (-Y)
	{
		FEnhancedActionKeyMapping& Mapping = CameraMappingContext->MapKey(MoveAction, EKeys::S);
		UInputModifierSwizzleAxis* Swizzle = NewObject<UInputModifierSwizzleAxis>(CameraMappingContext);
		Swizzle->Order = EInputAxisSwizzle::YXZ;
		Mapping.Modifiers.Add(Swizzle);
		UInputModifierNegate* Negate = NewObject<UInputModifierNegate>(CameraMappingContext);
		Mapping.Modifiers.Add(Negate);
	}
	// D = right (+X)
	{
		CameraMappingContext->MapKey(MoveAction, EKeys::D);
	}
	// A = left (-X)
	{
		FEnhancedActionKeyMapping& Mapping = CameraMappingContext->MapKey(MoveAction, EKeys::A);
		UInputModifierNegate* Negate = NewObject<UInputModifierNegate>(CameraMappingContext);
		Mapping.Modifiers.Add(Negate);
	}

	// --- Move (Arrow keys — alias of WASD, fed into the same IA_Move action) ---
	// Up = forward (+Y)
	{
		FEnhancedActionKeyMapping& Mapping = CameraMappingContext->MapKey(MoveAction, EKeys::Up);
		UInputModifierSwizzleAxis* Swizzle = NewObject<UInputModifierSwizzleAxis>(CameraMappingContext);
		Swizzle->Order = EInputAxisSwizzle::YXZ;
		Mapping.Modifiers.Add(Swizzle);
	}
	// Down = backward (-Y)
	{
		FEnhancedActionKeyMapping& Mapping = CameraMappingContext->MapKey(MoveAction, EKeys::Down);
		UInputModifierSwizzleAxis* Swizzle = NewObject<UInputModifierSwizzleAxis>(CameraMappingContext);
		Swizzle->Order = EInputAxisSwizzle::YXZ;
		Mapping.Modifiers.Add(Swizzle);
		UInputModifierNegate* Negate = NewObject<UInputModifierNegate>(CameraMappingContext);
		Mapping.Modifiers.Add(Negate);
	}
	// Right = right (+X)
	{
		CameraMappingContext->MapKey(MoveAction, EKeys::Right);
	}
	// Left = left (-X)
	{
		FEnhancedActionKeyMapping& Mapping = CameraMappingContext->MapKey(MoveAction, EKeys::Left);
		UInputModifierNegate* Negate = NewObject<UInputModifierNegate>(CameraMappingContext);
		Mapping.Modifiers.Add(Negate);
	}

	// --- Look (Mouse XY) ---
	{
		CameraMappingContext->MapKey(LookAction, EKeys::Mouse2D);
	}

	// --- Vertical Move (Q/E) ---
	// E = up (+1)
	{
		CameraMappingContext->MapKey(VerticalMoveAction, EKeys::E);
	}
	// Q = down (-1)
	{
		FEnhancedActionKeyMapping& Mapping = CameraMappingContext->MapKey(VerticalMoveAction, EKeys::Q);
		UInputModifierNegate* Negate = NewObject<UInputModifierNegate>(CameraMappingContext);
		Mapping.Modifiers.Add(Negate);
	}

	// --- Vertical Move (PageUp/PageDown — alias of E/Q, fed into the same IA_VerticalMove action) ---
	// PageUp = up (+1)
	{
		CameraMappingContext->MapKey(VerticalMoveAction, EKeys::PageUp);
	}
	// PageDown = down (-1)
	{
		FEnhancedActionKeyMapping& Mapping = CameraMappingContext->MapKey(VerticalMoveAction, EKeys::PageDown);
		UInputModifierNegate* Negate = NewObject<UInputModifierNegate>(CameraMappingContext);
		Mapping.Modifiers.Add(Negate);
	}

	// --- Scroll Wheel (movement in FreeLook, zoom in orbit, speed change with Shift) ---
	{
		CameraMappingContext->MapKey(SpeedChangeAction, EKeys::MouseWheelAxis);
	}

	// --- Speed Up/Down (+/- keys) ---
	{
		CameraMappingContext->MapKey(SpeedUpAction, EKeys::Equals);    // +/= key (top row)
		CameraMappingContext->MapKey(SpeedDownAction, EKeys::Hyphen);  // -/_ key (top row)
	}

	// --- Right Mouse Button ---
	{
		CameraMappingContext->MapKey(RightMouseAction, EKeys::RightMouseButton);
	}

	// --- Middle Mouse Button (FreeOrbit re-pivot on press, pan on drag) ---
	{
		CameraMappingContext->MapKey(MiddleMouseAction, EKeys::MiddleMouseButton);
	}

	// --- Y key (debug: dual-channel line trace from camera-forward) ---
	{
		CameraMappingContext->MapKey(TestTraceAction, EKeys::Y);
	}

	// --- Spacebar (FirstPerson jump) ---
	{
		CameraMappingContext->MapKey(JumpAction, EKeys::SpaceBar);
	}

	// --- Toggle Command Test (C key) ---
	ToggleCommandTestAction = CreateDefaultSubobject<UInputAction>(TEXT("IA_ToggleCommandTest"));
	ToggleCommandTestAction->ValueType = EInputActionValueType::Boolean;
	CameraMappingContext->MapKey(ToggleCommandTestAction, EKeys::C);

	// --- Exit Orbit (Escape key) ---
	ExitOrbitAction = CreateDefaultSubobject<UInputAction>(TEXT("IA_ExitOrbit"));
	ExitOrbitAction->ValueType = EInputActionValueType::Boolean;
	CameraMappingContext->MapKey(ExitOrbitAction, EKeys::Escape);

	// --- Open the system menu (Escape, when nothing else has a use for it) ---
	OpenMenuAction = CreateDefaultSubobject<UInputAction>(TEXT("IA_OpenMenu"));
	OpenMenuAction->ValueType = EInputActionValueType::Boolean;
	CameraMappingContext->MapKey(OpenMenuAction, EKeys::Escape);

	// --- Toggle UI (H key) ---
	ToggleUIAction = CreateDefaultSubobject<UInputAction>(TEXT("IA_ToggleUI"));
	ToggleUIAction->ValueType = EInputActionValueType::Boolean;
	CameraMappingContext->MapKey(ToggleUIAction, EKeys::H);
}

void ATurboTwinCameraController::BeginPlay()
{
	Super::BeginPlay();

	// Pull FreeLook movement defaults from project settings (matches the orbit components'
	// LoadSettingsDefaults pattern — fields stay overridable per-instance in Blueprint
	// class defaults, but unset instances inherit the ini values).
	if (const UTurboTwinSettings* Settings = UTurboTwinSettings::Get())
	{
		BaseMoveSpeed = Settings->FreeLookBaseMoveSpeed;
		MouseSensitivity = Settings->FreeLookMouseSensitivity;
		ScrollMoveScale = Settings->FreeLookScrollMoveScale;
		MinSpeedMultiplier = Settings->FreeLookMinSpeedMultiplier;
		MaxSpeedMultiplier = Settings->FreeLookMaxSpeedMultiplier;
		SpeedAdjustFactor = Settings->FreeLookSpeedAdjustFactor;
	}

	// Register the mapping context
	if (UEnhancedInputLocalPlayerSubsystem* InputSubsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer()))
	{
		InputSubsystem->AddMappingContext(CameraMappingContext, 0);
	}

	// Bind to FlightComponent's OnFlightComplete
	if (UTurboTwinCameraFlightComponent* FC = GetFlightComponent())
	{
		FC->OnFlightComplete.AddDynamic(this, &ATurboTwinCameraController::OnFlightComplete);
	}

	// Bind to orbit components' OnCinematicOrbitComplete so we return to FreeLook when duration expires
	if (UTurboTwinCameraEarthOrbitComponent* EarthOrbit = GetEarthOrbitComponent())
	{
		EarthOrbit->OnCinematicOrbitComplete.AddDynamic(this, &ATurboTwinCameraController::OnCinematicOrbitComplete);
	}
	if (UTurboTwinCameraActorOrbitComponent* ActorOrbit = GetActorOrbitComponent())
	{
		ActorOrbit->OnCinematicOrbitComplete.AddDynamic(this, &ATurboTwinCameraController::OnCinematicOrbitComplete);
	}

	// Start with cursor visible and game+UI input
	bShowMouseCursor = true;
	FInputModeGameAndUI InputMode;
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	// UE defaults bHideCursorDuringCapture=true, which hides AND freezes the OS cursor
	// while a mouse button is held. The ToolsFramework gizmo reads GetCursorPos() every
	// tick, so a frozen cursor = zero drag delta = the gizmo won't move on left-click
	// (and the cursor visibly disappears on every click). Keep it visible and live.
	InputMode.SetHideCursorDuringCapture(false);
	SetInputMode(InputMode);

	// Apply default camera mode from project settings
	if (const UTurboTwinSettings* Settings = UTurboTwinSettings::Get())
	{
		if (Settings->DefaultCameraMode != ETurboTwinCameraMode::FreeLook)
		{
			SetTurboTwinCameraMode(Settings->DefaultCameraMode);
		}
	}
}

void ATurboTwinCameraController::SetupInputComponent()
{
	Super::SetupInputComponent();

	UEnhancedInputComponent* EIC = Cast<UEnhancedInputComponent>(InputComponent);
	if (!EIC)
	{
		return;
	}

	EIC->BindAction(MoveAction, ETriggerEvent::Triggered, this, &ATurboTwinCameraController::HandleMove);
	EIC->BindAction(LookAction, ETriggerEvent::Triggered, this, &ATurboTwinCameraController::HandleLook);
	EIC->BindAction(VerticalMoveAction, ETriggerEvent::Triggered, this, &ATurboTwinCameraController::HandleVerticalMove);
	EIC->BindAction(SpeedChangeAction, ETriggerEvent::Triggered, this, &ATurboTwinCameraController::HandleScrollWheel);
	EIC->BindAction(SpeedUpAction, ETriggerEvent::Started, this, &ATurboTwinCameraController::HandleSpeedUp);
	EIC->BindAction(SpeedDownAction, ETriggerEvent::Started, this, &ATurboTwinCameraController::HandleSpeedDown);
	EIC->BindAction(RightMouseAction, ETriggerEvent::Started, this, &ATurboTwinCameraController::HandleRightMousePressed);
	EIC->BindAction(RightMouseAction, ETriggerEvent::Completed, this, &ATurboTwinCameraController::HandleRightMouseReleased);
	EIC->BindAction(MiddleMouseAction, ETriggerEvent::Started, this, &ATurboTwinCameraController::HandleMiddleMousePressed);
	EIC->BindAction(MiddleMouseAction, ETriggerEvent::Completed, this, &ATurboTwinCameraController::HandleMiddleMouseReleased);
	EIC->BindAction(JumpAction, ETriggerEvent::Started, this, &ATurboTwinCameraController::HandleJumpPressed);
	EIC->BindAction(JumpAction, ETriggerEvent::Completed, this, &ATurboTwinCameraController::HandleJumpReleased);
	//EIC->BindAction(TestTraceAction, ETriggerEvent::Started, this, &ATurboTwinCameraController::HandleTestTrace);
	EIC->BindAction(ToggleCommandTestAction, ETriggerEvent::Started, this, &ATurboTwinCameraController::HandleToggleCommandTest);
	// Ahead of ExitOrbitAction: delegates of one component fire in binding order, and the
	// menu must judge the camera mode before an orbit exit changes it.
	EIC->BindAction(OpenMenuAction, ETriggerEvent::Started, this, &ATurboTwinCameraController::HandleOpenMenu);
	EIC->BindAction(ExitOrbitAction, ETriggerEvent::Started, this, &ATurboTwinCameraController::HandleExitOrbit);
	EIC->BindAction(ToggleUIAction, ETriggerEvent::Started, this, &ATurboTwinCameraController::HandleToggleUI);
}

void ATurboTwinCameraController::UpdateRotation(float DeltaTime)
{
	if (IsInOrbitMode())
	{
		// In orbit mode, the orbit component manages control rotation directly via
		// SetControlRotation in its tick. Skip default PlayerController rotation
		// processing (which reads/clamps/writes control rotation) to prevent interference.
		return;
	}
	Super::UpdateRotation(DeltaTime);
}

void ATurboTwinCameraController::SetTurboTwinCameraMode(ETurboTwinCameraMode NewMode)
{
	if (CurrentCameraMode == NewMode)
	{
		return;
	}

	const ETurboTwinCameraMode OldMode = CurrentCameraMode;

	// FirstPerson uses a different pawn class (ACharacter subclass) than the camera pawn.
	// Possession swap happens here, before/after the standard orbit-component activation
	// flow so the camera pawn is in a neutral state when we leave / return to it.
	if (NewMode == ETurboTwinCameraMode::FirstPerson)
	{
		EnterFirstPersonMode();
		CurrentCameraMode = NewMode;
		OnCameraModeChanged.Broadcast(OldMode, NewMode);
		return;
	}
	if (OldMode == ETurboTwinCameraMode::FirstPerson)
	{
		ExitFirstPersonMode();
		// Fall through to standard activation so the new (non-FirstPerson) mode is applied
		// to the just-re-possessed camera pawn.
	}

	// Notify the camera pawn to activate/deactivate orbit components.
	bool bActivationSucceeded = true;
	if (ATurboTwinCameraPawn* CamPawn = Cast<ATurboTwinCameraPawn>(GetPawn()))
	{
		bActivationSucceeded = CamPawn->ActivateCameraMode(NewMode);
	}

	if (!bActivationSucceeded)
	{
		UE_LOG(LogTemp, Warning, TEXT("ATurboTwinCameraController::SetTurboTwinCameraMode - Failed to activate %s, staying in %s"),
			*UEnum::GetValueAsString(NewMode), *UEnum::GetValueAsString(OldMode));
		// Re-activate the old mode on the pawn (it was deactivated during the attempt)
		if (ATurboTwinCameraPawn* CamPawn = Cast<ATurboTwinCameraPawn>(GetPawn()))
		{
			CamPawn->ActivateCameraMode(OldMode);
		}
		return;
	}

	CurrentCameraMode = NewMode;
	OnCameraModeChanged.Broadcast(OldMode, NewMode);
}

void ATurboTwinCameraController::EnterEarthOrbitMode()
{
	SetTurboTwinCameraMode(ETurboTwinCameraMode::EarthOrbit);
}

void ATurboTwinCameraController::EnterActorOrbitMode(AActor* Target)
{
	if (!Target)
	{
		UE_LOG(LogTemp, Warning, TEXT("ATurboTwinCameraController::EnterActorOrbitMode - Target is null."));
		return;
	}

	// Set the orbit target on the component before activating the mode
	if (UTurboTwinCameraActorOrbitComponent* ActorOrbit = GetActorOrbitComponent())
	{
		ActorOrbit->SetOrbitTarget(Target);
	}

	SetTurboTwinCameraMode(ETurboTwinCameraMode::ActorOrbit);
}

void ATurboTwinCameraController::EnterActorOrbitModeWithParams(AActor* Target, float Distance, float Pitch, float AutoRotateSpeedParam, float Duration)
{
	if (!Target)
	{
		UE_LOG(LogTemp, Warning, TEXT("ATurboTwinCameraController::EnterActorOrbitModeWithParams - Target is null."));
		return;
	}

	UTurboTwinCameraActorOrbitComponent* ActorOrbit = GetActorOrbitComponent();
	if (!ActorOrbit)
	{
		return;
	}

	ActorOrbit->SetOrbitTarget(Target);

	// Activate orbit first — Activate() computes initial state from current camera position
	SetTurboTwinCameraMode(ETurboTwinCameraMode::ActorOrbit);

	// Override distance/pitch AFTER activation so they become smooth interpolation targets.
	// A value of 0.0f means "inherit whatever Activate() derived from the landed camera position" —
	// important for the non-cinematic path where the fly-to already landed the camera at the right pose.
	if (Distance > 0.0f)
	{
		ActorOrbit->TargetDistance = FMath::Clamp(Distance, ActorOrbit->MinDistance, ActorOrbit->MaxDistance);
	}

	if (Pitch != 0.0f)
	{
		ActorOrbit->TargetPitch = FMath::Clamp(Pitch, ActorOrbit->MinPitchAngle, ActorOrbit->MaxPitchAngle);
	}

	// Apply auto-rotate and cinematic timer after activation
	if (AutoRotateSpeedParam != 0.0f)
	{
		ActorOrbit->SetAutoRotateSpeed(AutoRotateSpeedParam);
	}
	if (Duration > 0.0f || AutoRotateSpeedParam != 0.0f)
	{
		ActorOrbit->StartCinematicOrbit(Duration);
	}
}

void ATurboTwinCameraController::ExitOrbitMode()
{
	if (IsInOrbitMode())
	{
		SetTurboTwinCameraMode(ETurboTwinCameraMode::FreeLook);
	}
}

void ATurboTwinCameraController::EnterFreeOrbitMode()
{
	SetTurboTwinCameraMode(ETurboTwinCameraMode::FreeOrbit);
}

void ATurboTwinCameraController::FlyToTwinThenOrbit(const FString& TwinId, float FlyDuration, float StopDistance, float Pitch, float AutoRotateSpeed, float OrbitDuration)
{
	UTurboTwinSubsystem* TwinSubsystem = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr;
	if (!TwinSubsystem)
	{
		UE_LOG(LogTemp, Warning, TEXT("ATurboTwinCameraController::FlyToTwinThenOrbit - TurboTwinSubsystem not available."));
		return;
	}

	ATwinActor* TwinActor = nullptr;
	if (!TwinSubsystem->GetTwinActorInSceneById(TwinId, TwinActor) || !TwinActor)
	{
		UE_LOG(LogTemp, Warning, TEXT("ATurboTwinCameraController::FlyToTwinThenOrbit - Twin '%s' not found in scene."), *TwinId);
		return;
	}

	// Stash orbit state for OnFlightComplete to consume. StopDistance and Pitch are passed
	// through verbatim: 0 means "let FlyToTwin / the orbit component decide", non-zero means
	// "cinematic override — smooth-interpolate to this value after landing".
	PendingOrbitTarget = TwinActor;
	PendingOrbitDistance = StopDistance;
	PendingOrbitPitch = Pitch;
	PendingOrbitAutoRotateSpeed = AutoRotateSpeed;
	PendingOrbitDuration = OrbitDuration;

	// Delegate the fly-to to FlyToTwin (virtual — a consumer's controller subclass
	// can resolve StopDistance from a DTDL `radius` property here). The orbit component's
	// Activate() will reconstruct starting yaw/pitch/distance from wherever the flight lands.
	FlyToTwin(TwinId, FlyDuration, StopDistance, /*bLookAtDestination=*/true, Pitch);
}

void ATurboTwinCameraController::FlyToFirstPerson(float FlyDuration, const FRotator& LookRotation, const FVector& EndLoc)
{
	// Stash the walk pawn for OnFlightComplete to possess once the camera has landed.
	PendingFirstPersonTarget = GetOrSpawnFirstPersonPawn();

	FlyToLocation(EndLoc, LookRotation, FlyDuration);

	// The destination is the ground straight below the camera. The default "look at the
	// destination" steering would pitch the view straight down for the whole drop, so turn
	// it off: the view blends from where it is to LookRotation instead.
	if (UTurboTwinCameraFlightComponent* FC = GetFlightComponent())
	{
		FC->ClearFocusTarget();
	}
}

void ATurboTwinCameraController::FlyToLocation(FVector Target, FRotator LookRotation, float Duration)
{
	// FlyTo always returns to FreeLook — an explicit navigation breaks orbit/follow
	PreviousActiveMode = ETurboTwinCameraMode::FreeLook;

	SetTurboTwinCameraMode(ETurboTwinCameraMode::FlyTo);

	if (UTurboTwinCameraFlightComponent* FC = GetFlightComponent())
	{
		if (FC->IsFlying())
		{
			FC->CancelFlight();
		}
		FC->FlyToLocation(Target, LookRotation, Duration);
	}
	UnwindIfFlightDidNotArm();
}

void ATurboTwinCameraController::FlyToLocationWithLookAt(FVector Target, FVector LookAtTarget, float Duration, float LookAtBlendStart)
{
	// FlyTo always returns to FreeLook — an explicit navigation breaks orbit/follow
	PreviousActiveMode = ETurboTwinCameraMode::FreeLook;

	SetTurboTwinCameraMode(ETurboTwinCameraMode::FlyTo);

	if (UTurboTwinCameraFlightComponent* FC = GetFlightComponent())
	{
		if (FC->IsFlying())
		{
			FC->CancelFlight();
		}
		FC->FlyToLocationWithLookAt(Target, LookAtTarget, Duration, LookAtBlendStart);
	}
	UnwindIfFlightDidNotArm();
}

void ATurboTwinCameraController::FlyAlongPath(const TArray<FVector>& Waypoints, float Duration)
{
	// A path fly-through is an explicit navigation — return to FreeLook after, like FlyTo.
	PreviousActiveMode = ETurboTwinCameraMode::FreeLook;

	SetTurboTwinCameraMode(ETurboTwinCameraMode::FlyTo);

	if (UTurboTwinCameraFlightComponent* FC = GetFlightComponent())
	{
		if (FC->IsFlying())
		{
			FC->CancelFlight();
		}
		FC->FlyAlongPath(Waypoints, Duration);
	}
	UnwindIfFlightDidNotArm();
}

void ATurboTwinCameraController::FlyToTwin(const FString& TwinId, float Duration, float StopDistance, bool bLookAtDestination, float ViewPitch)
{
	PreviousActiveMode = ETurboTwinCameraMode::FreeLook;

	SetTurboTwinCameraMode(ETurboTwinCameraMode::FlyTo);

	if (UTurboTwinCameraFlightComponent* FC = GetFlightComponent())
	{
		if (FC->IsFlying())
		{
			FC->CancelFlight();
		}
		FC->FlyToTwin(TwinId, Duration, StopDistance, bLookAtDestination, ViewPitch);
	}
	UnwindIfFlightDidNotArm();
}

void ATurboTwinCameraController::FlyToGeoCoordinate(double Lat, double Lon, double Elevation, float Duration)
{
	PreviousActiveMode = ETurboTwinCameraMode::FreeLook;

	SetTurboTwinCameraMode(ETurboTwinCameraMode::FlyTo);

	if (UTurboTwinCameraFlightComponent* FC = GetFlightComponent())
	{
		if (FC->IsFlying())
		{
			FC->CancelFlight();
		}
		FC->FlyToGeoCoordinate(Lat, Lon, Elevation, Duration);
	}
	UnwindIfFlightDidNotArm();
}

void ATurboTwinCameraController::TeleportToLocation(FVector Target, FRotator LookRotation)
{
	// Cancel any in-progress flight
	if (UTurboTwinCameraFlightComponent* FC = GetFlightComponent())
	{
		if (FC->IsFlying())
		{
			FC->CancelFlight();
		}
	}

	// FreeLook first: leaving FirstPerson re-possesses the camera pawn, so moving the
	// pawn before the switch moved the walking character and left the camera behind.
	SetTurboTwinCameraMode(ETurboTwinCameraMode::FreeLook);

	// Instantly move the pawn
	APawn* ControlledPawn = GetPawn();
	if (ControlledPawn)
	{
		ControlledPawn->SetActorLocation(Target);
	}

	// Set the look rotation
	SetControlRotation(LookRotation);
}

void ATurboTwinCameraController::TeleportToTwin(const FString& TwinId)
{
	UTurboTwinSubsystem* TwinSubsystem = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr;
	if (!TwinSubsystem)
	{
		UE_LOG(LogTemp, Warning, TEXT("TurboTwinCameraController::TeleportToTwin - TurboTwinSubsystem not available"));
		return;
	}

	ATwinActor* TwinActor = nullptr;
	if (!TwinSubsystem->GetTwinActorInSceneById(TwinId, TwinActor) || !TwinActor)
	{
		UE_LOG(LogTemp, Warning, TEXT("TurboTwinCameraController::TeleportToTwin - Twin '%s' not found in scene"), *TwinId);
		return;
	}

	APawn* ControlledPawn = GetPawn();
	if (!ControlledPawn)
	{
		return;
	}

	// Stand outside the mesh facing its geometry centre, not on the pivot: the pivot can sit far
	// from the meshes (assets authored relative to a shared scene root). The standoff only reads
	// the flight settings, so a pawn without a flight component uses the defaults.
	const UTurboTwinCameraFlightComponent* FC = GetFlightComponent();
	if (!FC)
	{
		FC = GetDefault<UTurboTwinCameraFlightComponent>();
	}
	const FVector Destination = FC->GetTwinStandoffLocation(*TwinActor, ControlledPawn->GetActorLocation());
	const FVector Direction = (TwinActor->GetGeometryCentreWorldLocation() - Destination).GetSafeNormal();
	const FRotator LookRotation = Direction.IsNearlyZero() ? ControlledPawn->GetActorRotation() : Direction.Rotation();

	TeleportToLocation(Destination, LookRotation);
}

void ATurboTwinCameraController::TeleportToGeoCoordinate(double Lat, double Lon, double Elevation)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		UE_LOG(LogTemp, Warning, TEXT("TurboTwinCameraController::TeleportToGeoCoordinate - No world available"));
		return;
	}

	// Convert geo coordinates to Unreal using WorldContext-based API
	FGeographicCoordinates GeoCoord;
	GeoCoord.Longitude = Lon;
	GeoCoord.Latitude = Lat;
	GeoCoord.Altitude = Elevation;

	FVector UnrealTarget = UCoordinateConversionLibrary::GeoToUnreal(this, GeoCoord);

	APawn* ControlledPawn = GetPawn();
	if (!ControlledPawn)
	{
		return;
	}

	FVector CurrentLocation = ControlledPawn->GetActorLocation();
	FVector Direction = (UnrealTarget - CurrentLocation).GetSafeNormal();
	FRotator LookRotation = Direction.IsNearlyZero() ? ControlledPawn->GetActorRotation() : Direction.Rotation();

	TeleportToLocation(UnrealTarget, LookRotation);
}

//~ Begin Input Handlers

void ATurboTwinCameraController::HandleMove(const FInputActionValue& Value)
{
	if (bUserNavigationLocked || CurrentCameraMode == ETurboTwinCameraMode::FlyTo)
	{
		return;
	}

	const FVector2D Input = Value.Get<FVector2D>();
	APawn* ControlledPawn = GetPawn();
	if (!ControlledPawn)
	{
		return;
	}
	if (!Input.IsNearlyZero())
	{
		OnManualNavigation.Broadcast();
	}

	const FRotator ControlRot = GetControlRotation();
	const FRotator YawRot(0.0f, ControlRot.Yaw, 0.0f);
	const FVector Forward = FRotationMatrix(YawRot).GetUnitAxis(EAxis::X);
	const FVector Right = FRotationMatrix(YawRot).GetUnitAxis(EAxis::Y);

	if (CurrentCameraMode == ETurboTwinCameraMode::FirstPerson)
	{
		// Route through Character's movement component so gravity, ground collision,
		// step-up, and slope handling apply. Magnitude is normalized by the engine.
		if (ACharacter* Char = Cast<ACharacter>(ControlledPawn))
		{
			Char->AddMovementInput(Forward, Input.Y);
			Char->AddMovementInput(Right, Input.X);
		}
		return;
	}

	if (!bMiddleMouseHeld && CurrentCameraMode == ETurboTwinCameraMode::FreeOrbit)
	{
		if (UTurboTwinCameraFreeOrbitComponent* FreeOrbit = GetFreeOrbitComponent())
		{
			FreeOrbit->AddPanInput(Input * -1.0);
		}
		return;
	}

	if (IsInOrbitMode())
	{
		// Orbit: route to orbit component which manages its own yaw/pitch
		// (avoids world-axis rolling that controller rotation causes on spherical orbits)
		if (UTurboTwinCameraOrbitBaseComponent* Orbit = GetActiveOrbitComponent())
		{
			Orbit->AddYawInput(-Input.X * MouseSensitivity);
			Orbit->AddPitchInput(Input.Y * MouseSensitivity);
		}
		return;
	}

	// FreeLook: direct world-space translation scaled by speed multiplier.
	const float DeltaTime = GetWorld()->GetDeltaSeconds();
	const float Speed = BaseMoveSpeed * CurrentSpeedMultiplier * DeltaTime;
	const FVector Movement = (Forward * Input.Y + Right * Input.X) * Speed;
	ControlledPawn->AddActorWorldOffset(Movement, true);
}

void ATurboTwinCameraController::HandleLook(const FInputActionValue& Value)
{
	if (bUserNavigationLocked || CurrentCameraMode == ETurboTwinCameraMode::FlyTo)
	{
		return;
	}

	const FVector2D Input = Value.Get<FVector2D>();

	// FreeOrbit pan: MMB drag translates the orbit pivot along the camera plane.
	// Checked first so MMB-pan wins over RMB-orbit when both are held.
	if (bMiddleMouseHeld && CurrentCameraMode == ETurboTwinCameraMode::FreeOrbit)
	{
		// MMB grab-pan is driven per-frame from UTurboTwinCameraFreeOrbitComponent::TickComponent
		// (so it keeps easing / settling after the mouse stops), not from this mouse-move handler.
		// Fall through is fine — RMB orbit can still fire if the user holds both.
	}

	if (!bRightMouseHeld)
	{
		return;
	}
	if (!Input.IsNearlyZero())
	{
		OnManualNavigation.Broadcast();
	}

	if (IsInOrbitMode())
	{
		// Orbit: route to orbit component which manages its own yaw/pitch
		// (avoids world-axis rolling that controller rotation causes on spherical orbits)
		if (UTurboTwinCameraOrbitBaseComponent* Orbit = GetActiveOrbitComponent())
		{
			Orbit->AddYawInput(Input.X * MouseSensitivity);
			Orbit->AddPitchInput(-Input.Y * MouseSensitivity);
		}
	}
	else
	{
		// FreeLook: direct controller rotation
		AddYawInput(Input.X * MouseSensitivity);
		AddPitchInput(-Input.Y * MouseSensitivity);
	}
}

void ATurboTwinCameraController::HandleVerticalMove(const FInputActionValue& Value)
{
	// FirstPerson uses gravity + jump for vertical motion — no E/Q/PageUp/PageDown flying.
	if (bUserNavigationLocked
		|| CurrentCameraMode == ETurboTwinCameraMode::FlyTo
		|| CurrentCameraMode == ETurboTwinCameraMode::FirstPerson)
	{
		return;
	}

	float Input = Value.Get<float>();
	APawn* ControlledPawn = GetPawn();
	if (!ControlledPawn)
	{
		return;
	}

	float DeltaTime = GetWorld()->GetDeltaSeconds();
	if (!FMath::IsNearlyZero(Input))
	{
		OnManualNavigation.Broadcast();
	}

	if (IsInOrbitMode())
	{
		// Orbit: zoom in/out
		if (UTurboTwinCameraOrbitBaseComponent* Orbit = GetActiveOrbitComponent())
		{
			Orbit->AddZoomInput(-Input * CurrentSpeedMultiplier * DeltaTime);
		}

		return;
	}
	
	float Speed = BaseMoveSpeed * CurrentSpeedMultiplier * DeltaTime;

	FVector Movement = FVector::UpVector * Input * Speed;
	ControlledPawn->AddActorWorldOffset(Movement, true);
}

void ATurboTwinCameraController::HandleScrollWheel(const FInputActionValue& Value)
{
	float Input = Value.Get<float>();

	if (bUserNavigationLocked || CurrentCameraMode == ETurboTwinCameraMode::FlyTo)
	{
		return;
	}

	// Shift+Scroll = speed change (all modes)
	if (IsInputKeyDown(EKeys::LeftShift) || IsInputKeyDown(EKeys::RightShift))
	{
		AdjustSpeed(Input);
		return;
	}

	// FirstPerson: scroll wheel only adjusts walk speed (no fly-toward-cursor on a
	// grounded character). Translates straight to AdjustSpeed; the new multiplier
	// is applied by Character->AddMovementInput in HandleMove via MaxWalkSpeed.
	if (CurrentCameraMode == ETurboTwinCameraMode::FirstPerson)
	{
		AdjustSpeed(Input);
		return;
	}

	if (IsInOrbitMode())
	{
		// Orbit: zoom in/out
		if (UTurboTwinCameraOrbitBaseComponent* Orbit = GetActiveOrbitComponent())
		{
			Orbit->AddZoomInput(-Input);
		}
	}
	else
	{
		// FreeLook: move forward/backward along yaw direction
		APawn* ControlledPawn = GetPawn();
		if (!ControlledPawn)
		{
			return;
		}

		FVector Forward = FVector::ZeroVector;

		if (bRightMouseHeld)
		{
			FRotator ControlRot = GetControlRotation();
			FRotator YawRot(0.0f, ControlRot.Yaw, 0.0f);
			Forward = FRotationMatrix(YawRot).GetUnitAxis(EAxis::X);
		}
		else
		{	// we are now moving towards the mouse position in the world.
			FVector WorldLocation, WorldDirection;
			if (DeprojectMousePositionToWorld(WorldLocation, WorldDirection))
			{
				Forward = WorldDirection;
			}
		}

		float Distance = BaseMoveSpeed * CurrentSpeedMultiplier * ScrollMoveScale * Input;
		ControlledPawn->AddActorWorldOffset(Forward * Distance, true);
	}
}

void ATurboTwinCameraController::HandleSpeedUp()
{
	if (bUserNavigationLocked)
	{
		return;
	}
	AdjustSpeed(1.0f);
}

void ATurboTwinCameraController::HandleSpeedDown()
{
	if (bUserNavigationLocked)
	{
		return;
	}
	AdjustSpeed(-1.0f);
}

void ATurboTwinCameraController::AdjustSpeed(float Direction)
{
	if (Direction > 0.0f)
	{
		CurrentSpeedMultiplier = FMath::Clamp(CurrentSpeedMultiplier * SpeedAdjustFactor, MinSpeedMultiplier, MaxSpeedMultiplier);
	}
	else if (Direction < 0.0f)
	{
		CurrentSpeedMultiplier = FMath::Clamp(CurrentSpeedMultiplier / SpeedAdjustFactor, MinSpeedMultiplier, MaxSpeedMultiplier);
	}

	// FirstPerson: push the multiplier into the character's walk speed. FreeLook reads
	// the multiplier inline in HandleMove, so no extra work needed there.
	if (CurrentCameraMode == ETurboTwinCameraMode::FirstPerson)
	{
		if (ACharacter* Char = Cast<ACharacter>(GetPawn()))
		{
			if (UCharacterMovementComponent* CMC = Char->GetCharacterMovement())
			{
				float BaseWalkSpeed = 600.0f;
				if (const UTurboTwinSettings* Settings = UTurboTwinSettings::Get())
				{
					BaseWalkSpeed = Settings->FirstPersonWalkSpeed;
				}
				CMC->MaxWalkSpeed = BaseWalkSpeed * CurrentSpeedMultiplier;
			}
		}
	}
}

void ATurboTwinCameraController::HandleRightMousePressed(const FInputActionValue& Value)
{
	if (bUserNavigationLocked)
	{
		return;
	}

// Mutually exclusive with MMB-pan in FreeOrbit: if the user is mid-pan, ignore the
	// rotate request entirely. Press is dropped, so the matching Released handler will
	// also early-out (since bRightMouseHeld stays false).
	if (CurrentCameraMode == ETurboTwinCameraMode::FreeOrbit && bMiddleMouseHeld)
	{
		return;
	}

	bShowMouseCursor = false;

	if (IsInOrbitMode())
	{
		CurrentMouseCursor = EMouseCursor::CardinalCross;
		bShowMouseCursor = true;
	}

	bRightMouseHeld = true;

	// Switch to GameOnly so Mouse2D deltas reach Enhanced Input instead of the cursor
	FInputModeGameOnly GameOnlyMode;
	SetInputMode(GameOnlyMode);
}

void ATurboTwinCameraController::HandleRightMouseReleased(const FInputActionValue& Value)
{
	if (!bRightMouseHeld)
	{
		// Press was locked out by MMB-pan — release is a no-op too.
		return;
	}

	bRightMouseHeld = false;
	bShowMouseCursor = true;

	if (!IsInOrbitMode())
	{
		CurrentMouseCursor = EMouseCursor::Default;
	}

	// Return to GameAndUI so cursor works for UI interaction
	FInputModeGameAndUI GameAndUIMode;
	GameAndUIMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	GameAndUIMode.SetHideCursorDuringCapture(false); // keep cursor visible + live during click-drag (gizmo)
	SetInputMode(GameAndUIMode);
}

void ATurboTwinCameraController::HandleMiddleMousePressed(const FInputActionValue& Value)
{
	if (bUserNavigationLocked)
	{
		return;
	}

// Mutually exclusive with RMB-rotate in FreeOrbit: if the user is mid-orbit, ignore
	// the pan request. Press is dropped, so Released will also early-out and skip the
	// pivot trace (which would otherwise snap the orbit center mid-rotation).
	if (CurrentCameraMode == ETurboTwinCameraMode::FreeOrbit && bRightMouseHeld)
	{
		return;
	}

	// When panning we show the GrabHandClosed
	if (IsInOrbitMode())
	{
		CurrentMouseCursor = EMouseCursor::GrabHandClosed;
	}

	// Pan-input mode switch (opt-in via UTurboTwinSettings::bEnableOrbitPanModeSwitch):
	// in ActorOrbit, MMB press unlocks into FreeOrbit. The FreeOrbit pivot is set to the
	// current orbit target's world location so the camera keeps looking at the same point
	// — "unlock", not "teleport".
	const UTurboTwinSettings* Settings = UTurboTwinSettings::Get();
	const bool bSwitchEnabled = Settings && Settings->bEnableOrbitPanModeSwitch;
	UE_LOG(LogTemp, Log, TEXT("[OrbitPanSwitch] MMB Pressed: mode=%s, settingEnabled=%s, RMB=%s"),
		*UEnum::GetValueAsString(CurrentCameraMode),
		bSwitchEnabled ? TEXT("ON") : TEXT("OFF"),
		bRightMouseHeld ? TEXT("held") : TEXT("free"));

	if (bSwitchEnabled && CurrentCameraMode == ETurboTwinCameraMode::ActorOrbit)
	{
		if (UTurboTwinCameraActorOrbitComponent* AO = GetActorOrbitComponent())
		{
			AActor* Target = AO->GetOrbitTarget();
			// The pawn is pinned to the live orbit centre every tick (orbit base TickComponent),
			// so it IS the point ActorOrbit orbits. For a USD-authored twin that centre is the
			// geometry centre, which can sit kilometres from the actor's own pivot at the shared
			// scene root — reading Target->GetActorLocation() here handed FreeOrbit a pivot near
			// the world origin and teleported the camera on the next tick. Read before
			// SetTurboTwinCameraMode, which moves the pawn to the camera on deactivate.
			const APawn* OrbitPawn = GetPawn();
			const FVector TargetLoc = OrbitPawn
				? OrbitPawn->GetActorLocation()
				: (Target ? Target->GetActorLocation() : FVector::ZeroVector);
			// Remember the unlocked twin so the matching MMB release can skip snap-back
			// if the cursor is still on it (cast may be null for non-Twin orbit targets,
			// which is fine — the release-side comparison just won't match anything).
			LastUnlockedTwin = Cast<ATwinActor>(Target);

			UE_LOG(LogTemp, Log, TEXT("[OrbitPanSwitch] Press: ActorOrbit -> FreeOrbit. Target=%s TargetLoc=%s"),
				*GetNameSafe(Target), *TargetLoc.ToString());

			SetTurboTwinCameraMode(ETurboTwinCameraMode::FreeOrbit);
			if (UTurboTwinCameraFreeOrbitComponent* FO = GetFreeOrbitComponent())
			{
				FO->SetOrbitPivot(TargetLoc);
			}
		}
	}
	else
	{
		// No mode switch on this press — clear any stale unlock memory so a later release
		// in FreeOrbit doesn't accidentally suppress a legitimate snap.
		LastUnlockedTwin = nullptr;
	}

	// MMB press only flips the pan gate — no trace yet. The user pans freely while held,
	// and on release we run the trace and snap the pivot to where the camera ends up
	// looking. This way the trace sees the post-pan camera position, which is what the
	// user expects when they let go.
	bMiddleMouseHeld = true;

	// Anchored grab-pan: record the grabbed point + Earth sphere now (covers the just-unlocked
	// ActorOrbit -> FreeOrbit case too, since CurrentCameraMode is FreeOrbit by here).
	if (CurrentCameraMode == ETurboTwinCameraMode::FreeOrbit)
	{
		if (UTurboTwinCameraFreeOrbitComponent* FreeOrbit = GetFreeOrbitComponent())
		{
			FreeOrbit->BeginPan();
		}
	}
}

void ATurboTwinCameraController::HandleMiddleMouseReleased(const FInputActionValue& Value)
{
	CurrentMouseCursor = EMouseCursor::Default;

	if (!bMiddleMouseHeld)
	{
		// Press was locked out by RMB-rotate — release is a no-op (no trace, no snap).
		return;
	}

	bMiddleMouseHeld = false;

	if (CurrentCameraMode != ETurboTwinCameraMode::FreeOrbit)
	{
		return;
	}

	if (IsInOrbitMode())
	{
		CurrentMouseCursor = EMouseCursor::GrabHand;
	}

	UTurboTwinCameraFreeOrbitComponent* FreeOrbit = GetFreeOrbitComponent();
	if (!FreeOrbit)
	{
		return;
	}

	FreeOrbit->EndPan();

	CurrentMouseCursor = EMouseCursor::GrabHand;

	// Pan-input mode switch: snap FreeOrbit -> ActorOrbit when a release should snap.
	// GetSnapCandidateUnderCursor() is the single source of truth — it applies every gate
	// (feature flag, pivot-marker visibility, twin-under-crosshair, non-empty id, and the
	// roundtrip gate). The hover highlight asks the SAME method what to cue, so the cue and
	// the snap can never disagree. Read the candidate BEFORE clearing LastUnlockedTwin,
	// since the roundtrip gate it applies depends on that value.
	ATwinActor* SnapTwin = GetSnapCandidateUnderCursor();

	// The roundtrip gate is exactly one release wide — consume it now, regardless of outcome.
	LastUnlockedTwin = nullptr;

	if (SnapTwin)
	{
		const FString TwinId = SnapTwin->GetTwinId();
		UE_LOG(LogTemp, Log, TEXT("[OrbitPanSwitch] Release: snapping to twin '%s' via FlyToTwinThenOrbit"), *TwinId);
		FlyToTwinThenOrbit(TwinId);
		return;
	}

	// No snap (feature off, marker hidden, no twin, empty id, or roundtrip-gated): re-anchor
	// the FreeOrbit pivot onto whatever surface the camera now looks at (camera-forward trace).
	UE_LOG(LogTemp, Log, TEXT("[OrbitPanSwitch] Release: no snap candidate — re-pivoting in FreeOrbit"));
	FreeOrbit->SetPivotFromCursor();
}

ATwinActor* ATurboTwinCameraController::GetSnapCandidateUnderCursor() const
{
	// What would an immediate FreeOrbit MMB release snap to? Returns nullptr if nothing.
	if (CurrentCameraMode != ETurboTwinCameraMode::FreeOrbit)
	{
		return nullptr;
	}

	const UTurboTwinSettings* Settings = UTurboTwinSettings::Get();
	if (!Settings || !Settings->bEnableOrbitPanModeSwitch)
	{
		return nullptr;
	}

	UTurboTwinCameraFreeOrbitComponent* FreeOrbit = GetFreeOrbitComponent();
	if (!FreeOrbit || !FreeOrbit->IsPivotMarkerVisible())
	{
		return nullptr;
	}

	ATwinActor* HitTwin = nullptr;
	if (!FreeOrbit->FindTwinUnderCursor(HitTwin) || !HitTwin)
	{
		return nullptr;
	}

	// Roundtrip gate: the just-unlocked twin doesn't snap on its first release — a release on
	// it hovers out instead. (An MMB tap in ActorOrbit unlocks to FreeOrbit with the cursor
	// still centered on that twin; without this it would immediately snap back, a no-op cycle.)
	if (HitTwin == LastUnlockedTwin.Get())
	{
		return nullptr;
	}

	if (HitTwin->GetTwinId().IsEmpty())
	{
		return nullptr;
	}

	return HitTwin;
}

void ATurboTwinCameraController::HandleTestTrace()
{
	// Debug-only: only fires in FreeLook so it doesn't interfere with orbit modes.
	if (CurrentCameraMode != ETurboTwinCameraMode::FreeLook)
	{
		UE_LOG(LogTemp, Log, TEXT("[TestTrace] Ignored — only active in FreeLook (current mode = %s)"),
			*UEnum::GetValueAsString(CurrentCameraMode));
		return;
	}

	APawn* ControlledPawn = GetPawn();
	UWorld* World = GetWorld();
	if (!ControlledPawn || !World)
	{
		UE_LOG(LogTemp, Warning, TEXT("[TestTrace] No pawn (%d) or world (%d) — aborting"),
			ControlledPawn != nullptr, World != nullptr);
		return;
	}

	const FVector  Origin = ControlledPawn->GetActorLocation();
	const FRotator ControlRot = GetControlRotation();
	const FVector  Forward = ControlRot.Vector();
	constexpr float Length = 100000000.0f; // 1000 km — overkill on purpose so distance is never the issue
	const FVector  End = Origin + Forward * Length;

	const ECollisionChannel TerrainChannel = UTurboTwinSettings::Get()
		? UTurboTwinSettings::Get()->TerrainTraceChannel.GetValue()
		: ECC_Visibility;

	UE_LOG(LogTemp, Log, TEXT("[TestTrace] === Y pressed === origin=(%.1f, %.1f, %.1f) forward=(%.3f, %.3f, %.3f) length=%.0f"),
		Origin.X, Origin.Y, Origin.Z, Forward.X, Forward.Y, Forward.Z, Length);
	UE_LOG(LogTemp, Log, TEXT("[TestTrace]   Visibility channel = %d, TerrainTrace channel = %d %s"),
		(int32)ECC_Visibility, (int32)TerrainChannel,
		(TerrainChannel == ECC_Visibility ? TEXT("(same as Visibility — no custom Terrain channel configured)") : TEXT("")));

	FCollisionQueryParams ComplexParams(SCENE_QUERY_STAT(TestTrace), /*bTraceComplex=*/true, ControlledPawn);
	FCollisionQueryParams SimpleParams(SCENE_QUERY_STAT(TestTrace), /*bTraceComplex=*/false, ControlledPawn);

	auto RunAndLog = [&](const TCHAR* Label, ECollisionChannel Channel, const FCollisionQueryParams& Params, FColor LineColor) -> bool
		{
			FHitResult Hit;
			const bool bHit = World->LineTraceSingleByChannel(Hit, Origin, End, Channel, Params);
			if (bHit)
			{
				UE_LOG(LogTemp, Log, TEXT("[TestTrace]   %-20s HIT actor='%s' comp='%s' loc=(%.1f, %.1f, %.1f) dist=%.1f"),
					Label, *GetNameSafe(Hit.GetActor()), *GetNameSafe(Hit.GetComponent()),
					Hit.ImpactPoint.X, Hit.ImpactPoint.Y, Hit.ImpactPoint.Z, Hit.Distance);
				DrawDebugLine(World, Origin, Hit.Location, LineColor, false, 10.0f, 0, 4.0f);
				DrawDebugSphere(World, Hit.Location, 50.0f, 16, LineColor, false, 10.0f, 0, 4.0f);
			}
			else
			{
				UE_LOG(LogTemp, Warning, TEXT("[TestTrace]   %-20s MISS"), Label);
				// Draw a shorter visualization line so we can still see direction (full 1000km line is uselessly long)
				DrawDebugLine(World, Origin, Origin + Forward * 50000.0f, LineColor, false, 10.0f, 0, 1.0f);
			}
			return bHit;
		};

	// Origin marker so we can see where the trace started.
	DrawDebugSphere(World, Origin, 30.0f, 12, FColor::Cyan, false, 10.0f, 0, 3.0f);
	DrawDebugDirectionalArrow(World, Origin, Origin + Forward * 500.0f, 120.0f, FColor::Magenta, false, 10.0f, 0, 6.0f);

	// 4 traces — Visibility + TerrainTrace, each with complex and simple collision.
	// Color-coded so the line tells you which trace produced it.
	RunAndLog(TEXT("Visibility/complex"), ECC_Visibility, ComplexParams, FColor::White);
	RunAndLog(TEXT("Visibility/simple"), ECC_Visibility, SimpleParams, FColor(200, 200, 200));
	RunAndLog(TEXT("TerrainTrace/complex"), TerrainChannel, ComplexParams, FColor::Green);
	RunAndLog(TEXT("TerrainTrace/simple"), TerrainChannel, SimpleParams, FColor(0, 180, 0));

	UE_LOG(LogTemp, Log, TEXT("[TestTrace] === END ==="));
}

void ATurboTwinCameraController::HandleExitOrbit()
{
	// While user navigation is locked (guided playback), Esc must not cancel an
	// agent-driven flight or orbit.
	if (bUserNavigationLocked)
	{
		return;
	}
	ForceReturnToFreeLook();
}

void ATurboTwinCameraController::HandleOpenMenu()
{
	if (UTurboTwinSystemMenuSubsystem* Menu = ULocalPlayer::GetSubsystem<UTurboTwinSystemMenuSubsystem>(GetLocalPlayer()))
	{
		Menu->OpenFromEscape();
	}
}

void ATurboTwinCameraController::HandleToggleUI()
{
	if (UWorld* World = GetWorld())
	{
		if (UTurboTwinUIVisibilitySubsystem* UIVis = World->GetSubsystem<UTurboTwinUIVisibilitySubsystem>())
		{
			UIVis->ToggleUIVisible();
		}
	}
}

void ATurboTwinCameraController::ForceReturnToFreeLook()
{
	// Clear any pending fly-to-then-orbit / first-person so OnFlightComplete can't enter orbit or
	// possess a stashed pawn when a later flight finishes.
	PendingOrbitTarget.Reset();
	PendingFirstPersonTarget = nullptr;

	// Cancel by flight state, not mode: a flight started on the component directly never enters FlyTo.
	if (UTurboTwinCameraFlightComponent* FC = GetFlightComponent())
	{
		if (FC->IsFlying())
		{
			FC->CancelFlight();
		}
	}

	SetTurboTwinCameraMode(ETurboTwinCameraMode::FreeLook);
}

void ATurboTwinCameraController::SetUserNavigationLocked(bool bLocked)
{
	if (bUserNavigationLocked == bLocked)
	{
		return;
	}
	bUserNavigationLocked = bLocked;
	UE_LOG(LogTemp, Log, TEXT("TurboTwinCameraController: user navigation %s."), bLocked ? TEXT("LOCKED") : TEXT("unlocked"));
}

//~ End Input Handlers

bool ATurboTwinCameraController::IsInOrbitMode() const
{
	return CurrentCameraMode == ETurboTwinCameraMode::EarthOrbit
		|| CurrentCameraMode == ETurboTwinCameraMode::ActorOrbit
		|| CurrentCameraMode == ETurboTwinCameraMode::FreeOrbit;
}

void ATurboTwinCameraController::OnFlightComplete()
{
	// If a pending orbit was queued by FlyToTwinThenOrbit, enter orbit now
	if (PendingOrbitTarget.IsValid())
	{
		AActor* Target = PendingOrbitTarget.Get();
		float Distance = PendingOrbitDistance;
		float Pitch = PendingOrbitPitch;
		float AutoRotate = PendingOrbitAutoRotateSpeed;
		float Duration = PendingOrbitDuration;
		PendingOrbitTarget.Reset();

		EnterActorOrbitModeWithParams(Target, Distance, Pitch, AutoRotate, Duration);
		bShowMouseCursor = true;
		return;
	}

	if (PendingFirstPersonTarget)
	{
		Possess(PendingFirstPersonTarget);
		PendingFirstPersonTarget = nullptr;
		return;
	}

	// Return to the mode we were in before FlyTo
	SetTurboTwinCameraMode(PreviousActiveMode);
	bShowMouseCursor = true;
}

void ATurboTwinCameraController::AbortFlightMode()
{
	// A flight was requested but never armed (the flight component failed validation), or was
	// otherwise abandoned. Drop any queued follow-up so a stale target can't hijack the next
	// flight, and return to the pre-FlyTo mode — mirrors OnFlightComplete's plain path.
	PendingOrbitTarget.Reset();
	PendingFirstPersonTarget = nullptr;
	SetTurboTwinCameraMode(PreviousActiveMode);
	bShowMouseCursor = true;
}

void ATurboTwinCameraController::UnwindIfFlightDidNotArm()
{
	// The controller enters FlyTo before the flight component validates the request. The
	// component returns early without broadcasting when the target twin has not spawned, there are
	// no waypoints, there is no player controller, and so on — so OnFlightComplete never fires and
	// the camera is stranded in FlyTo with move/look input disabled (and Esc is suppressed during
	// locked playback). An armed flight always leaves a running timer, and an instant completion has
	// already restored the mode synchronously; so if we are still in FlyTo with nothing flying, the
	// request silently failed — unwind.
	if (CurrentCameraMode != ETurboTwinCameraMode::FlyTo)
	{
		return;
	}
	const UTurboTwinCameraFlightComponent* FC = GetFlightComponent();
	if (!FC || !FC->IsFlying())
	{
		AbortFlightMode();
	}
}

void ATurboTwinCameraController::OnCinematicOrbitComplete()
{
	ExitOrbitMode();
}

void ATurboTwinCameraController::HandleJumpPressed()
{
	if (bUserNavigationLocked || CurrentCameraMode != ETurboTwinCameraMode::FirstPerson)
	{
		return;
	}
	if (ACharacter* Char = Cast<ACharacter>(GetPawn()))
	{
		Char->Jump();
	}
}

void ATurboTwinCameraController::HandleJumpReleased()
{
	// StopJumping always safe to call — no-op if not currently jumping. Releasing space
	// during the rise caps the jump height (Character variable jump).
	if (ACharacter* Char = Cast<ACharacter>(GetPawn()))
	{
		Char->StopJumping();
	}
}

ATurboTwinFirstPersonPawn* ATurboTwinCameraController::GetOrSpawnFirstPersonPawn()
{
	if (FirstPersonPawn)
	{
		return FirstPersonPawn;
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Params.ObjectFlags |= RF_Transient;
	FirstPersonPawn = World->SpawnActor<ATurboTwinFirstPersonPawn>(
		ATurboTwinFirstPersonPawn::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Params);
	return FirstPersonPawn;
}

void ATurboTwinCameraController::EnterFirstPersonMode()
{
	ATurboTwinFirstPersonPawn* FPPawn = GetOrSpawnFirstPersonPawn();
	if (!FPPawn)
	{
		UE_LOG(LogTemp, Warning, TEXT("EnterFirstPersonMode: failed to spawn FirstPersonPawn"));
		return;
	}

	// Cache the camera pawn so ExitFirstPersonMode can re-possess it.
	APawn* CurrentPawn = GetPawn();
	if (CurrentPawn)
	{
		CachedCameraPawn = CurrentPawn;
		// Park the camera pawn in a neutral state — drop any active orbit components.
		if (ATurboTwinCameraPawn* CamPawn = Cast<ATurboTwinCameraPawn>(CurrentPawn))
		{
			CamPawn->ActivateCameraMode(ETurboTwinCameraMode::FreeLook);
		}
	}

	// Snap the FP pawn to the current view location, then trace down to find something
	// to stand on so the character does not start mid-air.
	FVector  CameraLoc;
	FRotator CameraRot;
	GetPlayerViewPoint(CameraLoc, CameraRot);

	FVector  SpawnLoc = CameraLoc;
	const UCapsuleComponent* Capsule = FPPawn->GetCapsuleComponent();
	if (UWorld* World = GetWorld(); World && Capsule)
	{
		// Trace as the capsule itself (its channel, its responses), so the snap lands on
		// exactly what the walker stands on: ground surfaces and twin models, and never
		// another pawn (the local user's avatar sits right at the camera). Not
		// TerrainTraceChannel: twin models ignore it, so a scanned tunnel floor would be missed.
		FCollisionQueryParams Params(SCENE_QUERY_STAT(FirstPersonSpawnSnap), /*bTraceComplex=*/false);
		FCollisionResponseParams ResponseParams;
		Capsule->InitSweepCollisionParams(Params, ResponseParams);
		const ECollisionChannel TraceChan = Capsule->GetCollisionObjectType();
		Params.AddIgnoredActor(FPPawn);
		if (CachedCameraPawn.IsValid())
		{
			Params.AddIgnoredActor(CachedCameraPawn.Get());
		}
		FHitResult Hit;
		const FVector TraceEnd = CameraLoc + FVector(0.0f, 0.0f, -1000000.0f); // 10 km down
		if (World->LineTraceSingleByChannel(Hit, CameraLoc, TraceEnd, TraceChan, Params, ResponseParams))
		{
			SpawnLoc = Hit.ImpactPoint + FVector(0.0f, 0.0f, Capsule->GetUnscaledCapsuleHalfHeight() + 2.0f); // 2cm clearance
		}
	}

	FPPawn->SetActorLocation(SpawnLoc);
	// Keep the view rotation through the drop: the walker lands looking where the user was looking.
	FlyToFirstPerson(1.0f, CameraRot, SpawnLoc);
	FPPawn->SetActorRotation(FRotator(0.0f, CameraRot.Yaw, 0.0f)); // body rotates on yaw only

	SetControlRotation(CameraRot); // keep pitch+yaw on the controller (camera uses bUsePawnControlRotation)

	// Sync walk speed to the runtime multiplier so the multiplier set in FreeLook (via
	// scroll / +/- keys) carries over to FirstPerson too.
	if (UCharacterMovementComponent* CMC = FPPawn->GetCharacterMovement())
	{
		float BaseWalkSpeed = 600.0f;
		if (const UTurboTwinSettings* Settings = UTurboTwinSettings::Get())
		{
			BaseWalkSpeed = Settings->FirstPersonWalkSpeed;
		}
		CMC->MaxWalkSpeed = BaseWalkSpeed * CurrentSpeedMultiplier;
	}

	// Look is RMB-hold like FreeLook (HandleLook): keep the GameAndUI input mode and visible
	// cursor. GameOnly here turned every mouse move into look until the first click.
}

void ATurboTwinCameraController::ExitFirstPersonMode()
{
	APawn* FPPawn = GetPawn();
	PendingFirstPersonTarget = nullptr;

	// Capture the current view pose so the camera pawn picks up where the FP camera was.
	FVector  ViewLoc = FPPawn ? FPPawn->GetActorLocation() : FVector::ZeroVector;
	FRotator ViewRot = GetControlRotation();
	if (PlayerCameraManager)
	{
		ViewLoc = PlayerCameraManager->GetCameraLocation();
		ViewRot = PlayerCameraManager->GetCameraRotation();
	}

	// Re-possess the camera pawn (cached on entry) and place it at the FP camera pose.
	if (APawn* CamPawn = CachedCameraPawn.Get())
	{
		Possess(CamPawn);
		CamPawn->SetActorLocation(ViewLoc);
		SetControlRotation(ViewRot);
	}
	CachedCameraPawn.Reset();

	// Restore cursor + GameAndUI input.
	bShowMouseCursor = true;
	FInputModeGameAndUI GameAndUI;
	GameAndUI.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	GameAndUI.SetHideCursorDuringCapture(false); // keep cursor visible + live during click-drag (gizmo)
	SetInputMode(GameAndUI);
}

UTurboTwinCameraFlightComponent* ATurboTwinCameraController::GetFlightComponent() const
{
	if (ATurboTwinCameraPawn* CamPawn = Cast<ATurboTwinCameraPawn>(GetPawn()))
	{
		return CamPawn->FlightComponent;
	}
	return nullptr;
}

UTurboTwinCameraEarthOrbitComponent* ATurboTwinCameraController::GetEarthOrbitComponent() const
{
	if (ATurboTwinCameraPawn* CamPawn = Cast<ATurboTwinCameraPawn>(GetPawn()))
	{
		return CamPawn->EarthOrbitComponent;
	}
	return nullptr;
}

UTurboTwinCameraActorOrbitComponent* ATurboTwinCameraController::GetActorOrbitComponent() const
{
	if (ATurboTwinCameraPawn* CamPawn = Cast<ATurboTwinCameraPawn>(GetPawn()))
	{
		return CamPawn->ActorOrbitComponent;
	}
	return nullptr;
}

UTurboTwinCameraFreeOrbitComponent* ATurboTwinCameraController::GetFreeOrbitComponent() const
{
	if (ATurboTwinCameraPawn* CamPawn = Cast<ATurboTwinCameraPawn>(GetPawn()))
	{
		return CamPawn->FreeOrbitComponent;
	}
	return nullptr;
}

UTurboTwinCameraOrbitBaseComponent* ATurboTwinCameraController::GetActiveOrbitComponent() const
{
	if (CurrentCameraMode == ETurboTwinCameraMode::EarthOrbit)
	{
		return GetEarthOrbitComponent();
	}
	if (CurrentCameraMode == ETurboTwinCameraMode::ActorOrbit)
	{
		return GetActorOrbitComponent();
	}
	if (CurrentCameraMode == ETurboTwinCameraMode::FreeOrbit)
	{
		return GetFreeOrbitComponent();
	}
	return nullptr;
}

//~ Begin Editor Mode Switches

void ATurboTwinCameraController::EditorSwitchToFreeLook()
{
	SetTurboTwinCameraMode(ETurboTwinCameraMode::FreeLook);
}

void ATurboTwinCameraController::EditorSwitchToEarthOrbit()
{
	EnterEarthOrbitMode();
}

void ATurboTwinCameraController::EditorSwitchToActorOrbit()
{
	AActor* Target = EditorActorOrbitTarget.Get();
	if (!Target)
	{
		UE_LOG(LogTemp, Warning, TEXT("ATurboTwinCameraController::EditorSwitchToActorOrbit - Set EditorActorOrbitTarget first."));
		return;
	}
	EnterActorOrbitMode(Target);
}

void ATurboTwinCameraController::EditorSwitchToFreeOrbit()
{
	EnterFreeOrbitMode();
}

//~ End Editor Mode Switches

//~ Begin Editor Flight Test

void ATurboTwinCameraController::EditorFlyToTarget()
{
	if (EditorFlyToTargetLocation.IsNearlyZero())
	{
		UE_LOG(LogTemp, Warning, TEXT("ATurboTwinCameraController::EditorFlyToTarget - Set EditorFlyToTargetLocation first."));
		return;
	}

	APawn* ControlledPawn = GetPawn();
	if (!ControlledPawn)
	{
		return;
	}

	FVector Direction = (EditorFlyToTargetLocation - ControlledPawn->GetActorLocation()).GetSafeNormal();
	FRotator LookRotation = Direction.IsNearlyZero() ? GetControlRotation() : Direction.Rotation();
	FlyToLocation(EditorFlyToTargetLocation, LookRotation, EditorFlyToDuration);
}

void ATurboTwinCameraController::EditorFlyToTargetNoAvoidance()
{
	if (UTurboTwinCameraFlightComponent* FC = GetFlightComponent())
	{
		bool bOriginal = FC->bAvoidObstacles;
		FC->bAvoidObstacles = false;
		EditorFlyToTarget();
		// Restore after ComputeAvoidancePath has already run (it runs synchronously in FlyToLocation)
		FC->bAvoidObstacles = bOriginal;
	}
}

void ATurboTwinCameraController::EditorCancelFlight()
{
	if (UTurboTwinCameraFlightComponent* FC = GetFlightComponent())
	{
		FC->CancelFlight();
	}
	SetTurboTwinCameraMode(ETurboTwinCameraMode::FreeLook);
}

//~ End Editor Flight Test

void ATurboTwinCameraController::EditorFlyToTwin()
{
	if (EditorTwinId.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("ATurboTwinCameraController::EditorFlyToTwin - Set EditorTwinId first."));
		return;
	}
	FlyToTwin(EditorTwinId, EditorFlyToDuration, EditorFlyToTwinStopDistance, true, EditorFlyToTwinViewPitch);
}

//~ Begin Editor LookAt Test

void ATurboTwinCameraController::LookAtTwin(const FString& TwinId, float Duration)
{
	// Enter FlyTo mode (disables input during rotation)
	PreviousActiveMode = ETurboTwinCameraMode::FreeLook;

	SetTurboTwinCameraMode(ETurboTwinCameraMode::FlyTo);

	if (UTurboTwinCameraFlightComponent* FC = GetFlightComponent())
	{
		if (FC->IsFlying())
		{
			FC->CancelFlight();
		}
		FC->LookAtTwin(TwinId, Duration);
	}
	UnwindIfFlightDidNotArm();
}

void ATurboTwinCameraController::LookAtLocation(double Lat, double Lon, double Elevation, float Duration)
{
	PreviousActiveMode = ETurboTwinCameraMode::FreeLook;

	SetTurboTwinCameraMode(ETurboTwinCameraMode::FlyTo);

	if (UTurboTwinCameraFlightComponent* FC = GetFlightComponent())
	{
		if (FC->IsFlying())
		{
			FC->CancelFlight();
		}
		FC->LookAtGeoCoordinate(Lat, Lon, Elevation, Duration);
	}
	UnwindIfFlightDidNotArm();
}

void ATurboTwinCameraController::EditorLookAtTwin()
{
	if (EditorTwinId.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("ATurboTwinCameraController::EditorLookAtTwin - Set EditorTwinId first."));
		return;
	}
	LookAtTwin(EditorTwinId, EditorLookAtDuration);
}

void ATurboTwinCameraController::EditorLookAtTarget()
{
	if (EditorFlyToTargetLocation.IsNearlyZero())
	{
		UE_LOG(LogTemp, Warning, TEXT("ATurboTwinCameraController::EditorLookAtTarget - Set EditorFlyToTargetLocation first."));
		return;
	}

	PreviousActiveMode = ETurboTwinCameraMode::FreeLook;

	SetTurboTwinCameraMode(ETurboTwinCameraMode::FlyTo);

	if (UTurboTwinCameraFlightComponent* FC = GetFlightComponent())
	{
		if (FC->IsFlying())
		{
			FC->CancelFlight();
		}
		FC->LookAtTarget(EditorFlyToTargetLocation, EditorLookAtDuration);
	}
	UnwindIfFlightDidNotArm();
}

//~ End Editor LookAt Test

//~ Begin FlyAndLookAt

void ATurboTwinCameraController::FlyToTwinLookAtTwin(const FString& FlyTwinId, const FString& LookAtTwinId, float Duration, float LookAtBlendStart, float StopDistance, float ViewPitch)
{
	PreviousActiveMode = ETurboTwinCameraMode::FreeLook;

	SetTurboTwinCameraMode(ETurboTwinCameraMode::FlyTo);

	if (UTurboTwinCameraFlightComponent* FC = GetFlightComponent())
	{
		if (FC->IsFlying())
		{
			FC->CancelFlight();
		}
		FC->FlyToTwinLookAtTwin(FlyTwinId, LookAtTwinId, Duration, LookAtBlendStart, StopDistance, true, ViewPitch);
	}
	UnwindIfFlightDidNotArm();
}

void ATurboTwinCameraController::FlyToTwinLookAtLocation(const FString& FlyTwinId, double LookAtLat, double LookAtLon, double LookAtElevation, float Duration, float LookAtBlendStart, float StopDistance, float ViewPitch)
{
	PreviousActiveMode = ETurboTwinCameraMode::FreeLook;

	SetTurboTwinCameraMode(ETurboTwinCameraMode::FlyTo);

	if (UTurboTwinCameraFlightComponent* FC = GetFlightComponent())
	{
		if (FC->IsFlying())
		{
			FC->CancelFlight();
		}
		FC->FlyToTwinLookAtLocation(FlyTwinId, LookAtLat, LookAtLon, LookAtElevation, Duration, LookAtBlendStart, StopDistance, true, ViewPitch);
	}
	UnwindIfFlightDidNotArm();
}

void ATurboTwinCameraController::EditorFlyToTwinLookAtTwin()
{
	if (EditorTwinId.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("ATurboTwinCameraController::EditorFlyToTwinLookAtTwin - Set EditorTwinId first."));
		return;
	}
	if (EditorLookAtTwinId.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("ATurboTwinCameraController::EditorFlyToTwinLookAtTwin - Set EditorLookAtTwinId first."));
		return;
	}
	FlyToTwinLookAtTwin(EditorTwinId, EditorLookAtTwinId, EditorFlyToDuration, EditorLookAtBlendStart, EditorFlyToTwinStopDistance, EditorFlyToTwinViewPitch);
}

//~ End FlyAndLookAt

//~ Begin Editor Highlight Test

void ATurboTwinCameraController::EditorHighlightTwin()
{
	if (EditorTwinId.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("ATurboTwinCameraController::EditorHighlightTwin - Set EditorTwinId first."));
		return;
	}

	UWorld* World = GetWorld();
	if (!World) return;

	UTwinHighlightSubsystem* HS = World->GetSubsystem<UTwinHighlightSubsystem>();
	if (!HS) return;

	int32 Handle = HS->HighlightTwin(EditorTwinId, EditorHighlightParams);
	UE_LOG(LogTemp, Log, TEXT("EditorHighlightTwin - Handle: %d"), Handle);
}

void ATurboTwinCameraController::EditorHighlightArea()
{
	if (EditorTwinId.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("ATurboTwinCameraController::EditorHighlightArea - Set EditorTwinId first."));
		return;
	}

	UWorld* World = GetWorld();
	if (!World) return;

	UTwinHighlightSubsystem* HS = World->GetSubsystem<UTwinHighlightSubsystem>();
	if (!HS) return;

	int32 Handle = HS->HighlightArea(EditorTwinId, EditorHighlightParams);
	UE_LOG(LogTemp, Log, TEXT("EditorHighlightArea - Handle: %d"), Handle);
}

void ATurboTwinCameraController::EditorHighlightRoute()
{
	if (EditorTwinId.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("ATurboTwinCameraController::EditorHighlightRoute - Set EditorTwinId first."));
		return;
	}

	UWorld* World = GetWorld();
	if (!World) return;

	UTwinHighlightSubsystem* HS = World->GetSubsystem<UTwinHighlightSubsystem>();
	if (!HS) return;

	int32 Handle = HS->HighlightRoute(EditorTwinId, EditorHighlightParams);
	UE_LOG(LogTemp, Log, TEXT("EditorHighlightRoute - Handle: %d"), Handle);
}

void ATurboTwinCameraController::EditorClearAllHighlights()
{
	UWorld* World = GetWorld();
	if (!World) return;

	UTwinHighlightSubsystem* HS = World->GetSubsystem<UTwinHighlightSubsystem>();
	if (!HS) return;

	HS->ClearAllHighlights();
	UE_LOG(LogTemp, Log, TEXT("EditorClearAllHighlights - All highlights cleared."));
}

//~ End Editor Highlight Test

//~ Begin Editor Cinematic Orbit Test

void ATurboTwinCameraController::EditorStartCinematicOrbit()
{
	ATwinActor* TwinTarget = Cast<ATwinActor>(EditorActorOrbitTarget.Get());
	if (!TwinTarget)
	{
		UE_LOG(LogTemp, Warning, TEXT("ATurboTwinCameraController::EditorStartCinematicOrbit - Set EditorActorOrbitTarget to an ATwinActor first."));
		return;
	}

	FlyToTwinThenOrbit(TwinTarget->TwinId, /*FlyDuration=*/0.0f, EditorCinematicOrbitDistance, EditorCinematicOrbitPitch, EditorCinematicOrbitRotateSpeed, EditorCinematicOrbitDuration);
	UE_LOG(LogTemp, Log, TEXT("EditorStartCinematicOrbit - Twin=%s Distance=%.0f Pitch=%.1f Speed=%.1f Duration=%.1f"),
		*TwinTarget->TwinId, EditorCinematicOrbitDistance, EditorCinematicOrbitPitch, EditorCinematicOrbitRotateSpeed, EditorCinematicOrbitDuration);
}

void ATurboTwinCameraController::EditorStopCinematicOrbit()
{
	ExitOrbitMode();
	UE_LOG(LogTemp, Log, TEXT("EditorStopCinematicOrbit - Exited orbit mode."));
}

//~ End Editor Cinematic Orbit Test

//~ Begin Editor Geospatial Test

void ATurboTwinCameraController::EditorShowGeo()
{
	if (EditorTwinId.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("ATurboTwinCameraController::EditorShowGeo - Set EditorTwinId first."));
		return;
	}

	UTurboTwinSubsystem* TwinSubsystem = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr;
	if (!TwinSubsystem) return;

	ATwinActor* TwinActor = nullptr;
	if (!TwinSubsystem->GetTwinActorInSceneById(EditorTwinId, TwinActor) || !TwinActor)
	{
		UE_LOG(LogTemp, Warning, TEXT("EditorShowGeo - Twin '%s' not found in scene"), *EditorTwinId);
		return;
	}

	UGeoVisualComponent* GeoComp = TwinActor->FindComponentByClass<UGeoVisualComponent>();
	if (!GeoComp)
	{
		UE_LOG(LogTemp, Warning, TEXT("EditorShowGeo - Twin '%s' has no GeoVisualComponent"), *EditorTwinId);
		return;
	}

	// Build if not yet built, otherwise show existing actors
	if (!GeoComp->HasBuiltVisualizations())
	{
		GeoComp->BuildVisualizations();
		UE_LOG(LogTemp, Log, TEXT("EditorShowGeo - Built geo visualizations for '%s'"), *EditorTwinId);
	}
	else
	{
		for (const auto& Pair : GeoComp->GetGeoActors())
		{
			if (Pair.Value)
			{
				Pair.Value->SetActorHiddenInGame(false);
			}
		}
		UE_LOG(LogTemp, Log, TEXT("EditorShowGeo - Showed geo actors for '%s'"), *EditorTwinId);
	}
}

void ATurboTwinCameraController::EditorHideGeo()
{
	if (EditorTwinId.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("ATurboTwinCameraController::EditorHideGeo - Set EditorTwinId first."));
		return;
	}

	UTurboTwinSubsystem* TwinSubsystem = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr;
	if (!TwinSubsystem) return;

	ATwinActor* TwinActor = nullptr;
	if (!TwinSubsystem->GetTwinActorInSceneById(EditorTwinId, TwinActor) || !TwinActor)
	{
		UE_LOG(LogTemp, Warning, TEXT("EditorHideGeo - Twin '%s' not found in scene"), *EditorTwinId);
		return;
	}

	UGeoVisualComponent* GeoComp = TwinActor->FindComponentByClass<UGeoVisualComponent>();
	if (!GeoComp)
	{
		UE_LOG(LogTemp, Warning, TEXT("EditorHideGeo - Twin '%s' has no GeoVisualComponent"), *EditorTwinId);
		return;
	}

	for (const auto& Pair : GeoComp->GetGeoActors())
	{
		if (Pair.Value)
		{
			Pair.Value->SetActorHiddenInGame(true);
		}
	}
	UE_LOG(LogTemp, Log, TEXT("EditorHideGeo - Hid geo actors for '%s'"), *EditorTwinId);
}

void ATurboTwinCameraController::EditorRemoveGeo()
{
	if (EditorTwinId.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("ATurboTwinCameraController::EditorRemoveGeo - Set EditorTwinId first."));
		return;
	}

	UTurboTwinSubsystem* TwinSubsystem = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr;
	if (!TwinSubsystem) return;

	ATwinActor* TwinActor = nullptr;
	if (!TwinSubsystem->GetTwinActorInSceneById(EditorTwinId, TwinActor) || !TwinActor)
	{
		UE_LOG(LogTemp, Warning, TEXT("EditorRemoveGeo - Twin '%s' not found in scene"), *EditorTwinId);
		return;
	}

	UGeoVisualComponent* GeoComp = TwinActor->FindComponentByClass<UGeoVisualComponent>();
	if (!GeoComp)
	{
		UE_LOG(LogTemp, Warning, TEXT("EditorRemoveGeo - Twin '%s' has no GeoVisualComponent"), *EditorTwinId);
		return;
	}

	GeoComp->RemoveAllVisualizations();
	UE_LOG(LogTemp, Log, TEXT("EditorRemoveGeo - Removed all geo visualizations for '%s'"), *EditorTwinId);
}

//~ End Editor Geospatial Test

// =============================================================================
// Command Test Widget (C key toggle)
// =============================================================================

void ATurboTwinCameraController::HandleToggleCommandTest()
{
	// Guard against text focus — don't toggle if user is typing in a text field
	if (FSlateApplication::IsInitialized())
	{
		TSharedPtr<SWidget> FocusedWidget = FSlateApplication::Get().GetUserFocusedWidget(0);
		if (FocusedWidget.IsValid())
		{
			FString WidgetType = FocusedWidget->GetType().ToString();
			if (WidgetType.Contains(TEXT("EditableText")))
			{
				return;
			}
		}
	}

	ToggleCommandTestWidget();
}

void ATurboTwinCameraController::ToggleCommandTestWidget()
{
	// Lazy-create on first toggle
	if (!CommandTestOverlay.IsValid())
	{
		UWorld* World = GetWorld();
		if (!World) return;

		UGameViewportClient* GVC = World->GetGameViewport();
		if (!GVC) return;

		CommandTestWidget = NewObject<UCommandTestWidget>(this);
		if (!CommandTestWidget) return;

		TSharedRef<SWidget> Slate = CommandTestWidget->TakeWidget();

		SAssignNew(CommandTestOverlay, SOverlay)
			+ SOverlay::Slot()
			.HAlign(HAlign_Right)
			.VAlign(VAlign_Center)
			.Padding(FMargin(0, 0, 20, 0))
			[
				Slate
			];

		CommandTestOverlay->SetVisibility(EVisibility::Collapsed);
		GVC->AddViewportWidgetContent(CommandTestOverlay.ToSharedRef());
	}

	// Toggle visibility
	const bool bCurrentlyVisible = CommandTestOverlay->GetVisibility() != EVisibility::Collapsed;
	CommandTestOverlay->SetVisibility(bCurrentlyVisible ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible);
}

void ATurboTwinCameraController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// The overlay lives in the game viewport, which outlives this controller.
	// Its Slate bindings capture the UCommandTestWidget raw, and that widget is
	// collected with us, so a left-behind overlay paints from freed memory.
	if (CommandTestOverlay.IsValid())
	{
		if (UGameViewportClient* GVC = GetWorld() ? GetWorld()->GetGameViewport() : nullptr)
		{
			GVC->RemoveViewportWidgetContent(CommandTestOverlay.ToSharedRef());
		}
		CommandTestOverlay.Reset();
	}
	CommandTestWidget = nullptr;

	Super::EndPlay(EndPlayReason);
}
