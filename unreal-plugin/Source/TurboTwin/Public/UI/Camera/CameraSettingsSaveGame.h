// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "CameraSettingsSaveGame.generated.h"

/**
 * @brief Per-user overlay for the camera-panel tunables of UTurboTwinSettings.
 *
 * The project defaults stay in UTurboTwinSettings (C++ defaults + DefaultGame.ini).
 * When the user tweaks a slider in the camera panel, the whole tunable set is
 * snapshotted into this SaveGame slot instead of being written back into
 * DefaultGame.ini (which risked committing one user's personal values for
 * everyone). UTurboTwinSubsystem owns the load/apply/save lifecycle (mirrors the
 * UMarkerDisplaySaveGame pattern): the overlay is applied onto the in-memory
 * UTurboTwinSettings on game/PIE world init and the project defaults are restored
 * on EndPIE so an editor Project Settings save cannot bake personal values in.
 *
 * The UPROPERTY list below is the single source of truth for which fields
 * persist: CopyTunables() copies by reflection, so adding a slider to the camera
 * panel only requires declaring its field here. Field defaults match the
 * UTurboTwinSettings baselines but are irrelevant in practice: the slot is only
 * ever written as a full snapshot of the settings object.
 */
UCLASS()
class TURBOTWIN_API UCameraSettingsSaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	/**
	 * Copy every UPROPERTY declared on this class between Dst and Src by name
	 * (one side is a UCameraSettingsSaveGame, the other a UTurboTwinSettings;
	 * either direction works). Logs and skips a field if the counterpart class
	 * has no same-named, same-typed property.
	 */
	static void CopyTunables(UObject& Dst, const UObject& Src);

	// FreeLook (Move Speed also feeds the scroll-zoom step; Look Sensitivity is shared with FirstPerson)
	UPROPERTY() float FreeLookBaseMoveSpeed = 2400.0f;
	UPROPERTY() float FreeLookMouseSensitivity = 1.0f;
	UPROPERTY() float FreeLookScrollMoveScale = 0.5f;

	// EarthOrbit
	UPROPERTY() float EarthOrbitInputSensitivity = 1.0f;
	UPROPERTY() float EarthOrbitZoomSensitivity = 0.15f;
	UPROPERTY() float EarthOrbitPositionInterpSpeed = 3.0f;

	// ActorOrbit
	UPROPERTY() float ActorOrbitInputSensitivity = 1.0f;
	UPROPERTY() float ActorOrbitZoomSensitivity = 0.15f;
	UPROPERTY() float ActorOrbitPositionInterpSpeed = 3.0f;

	// FreeOrbit
	UPROPERTY() float FreeOrbitPanSensitivity = 1.0f;
	UPROPERTY() float FreeOrbitInputSensitivity = 1.0f;
	UPROPERTY() float FreeOrbitZoomSensitivity = 0.15f;
	UPROPERTY() float FreeOrbitPositionInterpSpeed = 3.0f;
	UPROPERTY() bool bShowFreeOrbitPivotMarker = true;

	// FirstPerson
	UPROPERTY() float FirstPersonWalkSpeed = 1200.0f;
	UPROPERTY() float FirstPersonGravityScale = 2.5f;
};
