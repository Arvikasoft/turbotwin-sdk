// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "TurboTwinEffectDefinition.generated.h"

class UNiagaraSystem;
class USoundBase;

/**
 * @brief A one-off effect that a PlayEffect command names: particles, a sound and a camera
 * shake, each optional.
 *
 * Each effect is a data asset of this class, made in the content browser (Miscellaneous >
 * Data Asset). EffectName is the effect's id and its primary asset id, so the Asset Manager
 * finds a definition by name and always cooks it, wherever it lives under /Game or the
 * plugin's content (registration: the plugin's Config/Game.ini). Played by
 * UTurboTwinEffectSubsystem.
 */
UCLASS()
class TURBOTWIN_API UTurboTwinEffectDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	/** Primary asset type of every effect definition. */
	static const FPrimaryAssetType AssetType;

	/**
	 * The effect's id, as orientation scripts send it (for example DustBurst). It is separate
	 * from the asset's file name and matched without regard to case. Scripts store it, so
	 * renaming it makes every script that uses the old name play nothing.
	 */
	UPROPERTY(EditAnywhere, Category = "Effect")
	FName EffectName;

	/** Particles spawned at the place or on the twin. Each command parameter sets the float user parameter of the same name. */
	UPROPERTY(EditAnywhere, Category = "Effect")
	TObjectPtr<UNiagaraSystem> Particles;

	/** Sound played at the place or on the twin, or 2D when the command has neither. Give it attenuation to make it 3D. */
	UPROPERTY(EditAnywhere, Category = "Effect")
	TObjectPtr<USoundBase> Sound;

	/** Strength of the shake on the local player's camera. 0 = no shake, 1 = a light rumble. */
	UPROPERTY(EditAnywhere, Category = "Effect|Camera Shake", meta = (ClampMin = "0"))
	float ShakeStrength = 0.f;

	/** How long the shake lasts, in seconds. */
	UPROPERTY(EditAnywhere, Category = "Effect|Camera Shake", meta = (ClampMin = "0.1", Units = "s"))
	float ShakeDuration = 1.f;

	/** The effect means nothing without a place or a twin: a command with neither plays nothing. */
	UPROPERTY(EditAnywhere, Category = "Effect")
	bool bNeedsPlace = false;

	/** TurboTwinEffect:EffectName. Invalid while EffectName is empty, which keeps the definition out of the Asset Manager. */
	virtual FPrimaryAssetId GetPrimaryAssetId() const override;
};
