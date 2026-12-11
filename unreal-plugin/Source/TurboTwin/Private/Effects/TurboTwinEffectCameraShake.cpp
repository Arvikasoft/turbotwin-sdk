// Copyright 2026 Arvikasoft.

#include "Effects/TurboTwinEffectCameraShake.h"
#include "Shakes/PerlinNoiseCameraShakePattern.h"

UTurboTwinEffectCameraShake::UTurboTwinEffectCameraShake(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UPerlinNoiseCameraShakePattern>(TEXT("RootShakePattern")))
{
	// One feel for every effect, set by eye. A per-effect feel (frequency, location
	// vs rotation) would need new fields in the effect definition.
	if (UPerlinNoiseCameraShakePattern* Pattern = Cast<UPerlinNoiseCameraShakePattern>(GetRootShakePattern()))
	{
		Pattern->LocationAmplitudeMultiplier = 3.f;   // cm at strength 1
		Pattern->LocationFrequencyMultiplier = 10.f;
		Pattern->RotationAmplitudeMultiplier = 1.f;   // degrees at strength 1
		Pattern->RotationFrequencyMultiplier = 10.f;
		Pattern->BlendInTime = 0.05f;
		Pattern->BlendOutTime = 0.4f;
	}
}
