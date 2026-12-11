// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraShakeBase.h"
#include "TurboTwinEffectCameraShake.generated.h"

/**
 * @brief The one camera shake every effect plays: Perlin noise on the camera's location and
 * rotation (EngineCameras).
 *
 * An effect definition gives each play its strength (the shake's scale) and its duration (the
 * play's duration override), so no shake class is made per effect. At strength 1 the camera
 * moves about 3 cm and turns about 1 degree, ten times a second.
 */
UCLASS()
class TURBOTWIN_API UTurboTwinEffectCameraShake : public UCameraShakeBase
{
	GENERATED_BODY()

public:
	UTurboTwinEffectCameraShake(const FObjectInitializer& ObjectInitializer);
};
