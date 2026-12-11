// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "TurboTwinCameraPawn.generated.h"

class UCameraComponent;
class USpringArmComponent;
class UWidgetComponent;
class UUserWidget;
class UTurboTwinCameraFlightComponent;
class UTurboTwinCameraEarthOrbitComponent;
class UTurboTwinCameraActorOrbitComponent;
class UTurboTwinCameraFreeOrbitComponent;
enum class ETurboTwinCameraMode : uint8;

/**
 * @brief Minimal camera pawn for TurboTwin drone-style camera.
 *
 * Contains a scene root, a spring arm (for orbit distance), a camera component,
 * a TurboTwinCameraFlightComponent for smooth interpolated flights,
 * and orbit camera components for Earth and actor orbiting.
 * All input handling is in the TurboTwinCameraController — this pawn has no input.
 */
UCLASS()
class TURBOTWIN_API ATurboTwinCameraPawn : public APawn
{
	GENERATED_BODY()

public:
	ATurboTwinCameraPawn();

	/**
	 * Activate the given camera mode. Deactivates all orbit components,
	 * then activates the appropriate one. Toggles bUsePawnControlRotation.
	 * @return True if the mode was successfully activated. False if orbit activation failed.
	 */
	bool ActivateCameraMode(ETurboTwinCameraMode NewMode);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	TObjectPtr<USpringArmComponent> CameraArm;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	TObjectPtr<UCameraComponent> ViewCamera;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	TObjectPtr<UTurboTwinCameraFlightComponent> FlightComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	TObjectPtr<UTurboTwinCameraEarthOrbitComponent> EarthOrbitComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	TObjectPtr<UTurboTwinCameraActorOrbitComponent> ActorOrbitComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	TObjectPtr<UTurboTwinCameraFreeOrbitComponent> FreeOrbitComponent;

	/**
	 * Screen-space widget shown at the FreeOrbit pivot. The pawn's location IS the
	 * orbit center while a base-orbit component is active (see
	 * UTurboTwinCameraOrbitBaseComponent::TickComponent), so attaching the marker to
	 * the scene root puts it exactly at the pivot with no extra bookkeeping. Hidden
	 * in non-orbit modes; FreeOrbit toggles visibility on Activate/Deactivate.
	 *
	 * Uses UWidgetComponent set to EWidgetSpace::Screen — the same mechanism twin
	 * icons use — so the dot keeps a true constant pixel size at any orbit zoom.
	 * (UMaterialBillboardComponent's bSizeIsInScreenSpace mode still depends on
	 * world-distance projection math and visibly grows when the camera is kilometres
	 * out from the pivot, so we don't use it here.)
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	TObjectPtr<UWidgetComponent> PivotMarkerWidget;

	/**
	 * UMG widget class painted by PivotMarkerWidget. Defaults to
	 * UOrbitPivotMarkerWidget (a small circular dot). Override here per-instance,
	 * or via a project subclass, to change the marker's look.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
	TSubclassOf<UUserWidget> PivotMarkerWidgetClass;
};
