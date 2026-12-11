// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "GeographicCoordinates.h"
#include "Subsystems/WorldSubsystem.h"
#include "TurboTwinEffectSubsystem.generated.h"

class AActor;
class UAudioComponent;
class UCameraShakeBase;
class UNiagaraComponent;
class UTurboTwinEffectDefinition;
struct FSoundAttenuationSettings;

/** @brief Where an effect plays: on an actor, at a world location, or nowhere (no place). */
struct FTurboTwinEffectPlace
{
	/** Actor the particles and sound attach to (a twin's actor), or null. */
	TWeakObjectPtr<AActor> AttachTo;
	/** World location: the place itself, or where on AttachTo the effect starts. Unset = no place. */
	TOptional<FVector> Location;
};

/** @brief What one play started. A null member is a part the definition does not have, or one that did not start. */
struct FTurboTwinEffectPlay
{
	UNiagaraComponent* Particles = nullptr;
	UAudioComponent* Sound = nullptr;
	UCameraShakeBase* Shake = nullptr;
};

/**
 * @brief Plays one-off effects (UTurboTwinEffectDefinition) by name: the PlayEffect command.
 *
 * Finds the definition through the Asset Manager, loads it asynchronously, then spawns its
 * particles and sound at the place or attached to the twin's actor and plays its shake on
 * the local player's camera. Nothing is kept: a one-off ends itself and is never replayed.
 */
UCLASS()
class TURBOTWIN_API UTurboTwinEffectSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/**
	 * @brief Plays the effect a PlayEffect command names.
	 *
	 * Names come from the network: they are trimmed, and only looked up in the name table,
	 * never added to it.
	 * @param EffectName The definition's EffectName.
	 * @param TwinId Twin the effect attaches to, or empty. A twin with no visible actor in the scene plays at its stored location.
	 * @param Geo The place, used when there is no twin (altitude in metres).
	 * @param Params Niagara float user parameters by name; names the system does not have are ignored.
	 *        `Volume` also scales the sound (see SoundVolume).
	 * @return false when no definition has this name (logged as a warning). Nothing plays then.
	 */
	bool PlayEffect(const FString& EffectName, const FString& TwinId, const TOptional<FGeographicCoordinates>& Geo, const TMap<FString, float>& Params);

	/**
	 * @brief Plays a loaded definition now (also one built in code).
	 *
	 * Particles and sound go to Place, attached when it has an actor. Without a place the
	 * sound plays 2D and the particles at the camera, unless the definition needs a place;
	 * then nothing plays.
	 */
	FTurboTwinEffectPlay PlayDefinition(const UTurboTwinEffectDefinition& Definition, const FTurboTwinEffectPlace& Place, const TMap<FString, float>& Params);

	/**
	 * @brief Sets each float user parameter of Particles that Params names (names trimmed).
	 * Call it once the system is loaded: a name is only looked up in the name table, and the
	 * system's own parameter names enter it when the system loads.
	 * @return How many it set.
	 */
	static int32 ApplyUserParameters(UNiagaraComponent& Particles, const TMap<FString, float>& Params);

	/**
	 * @brief The sound's volume multiplier: the `Volume` parameter (name trimmed, case ignored),
	 * 1 when Params has none, never below 0 (0 is silent). A sound at a place or on a twin also
	 * carries Volume times as far (see ScaleAttenuationDistances).
	 */
	static float SoundVolume(const TMap<FString, float>& Params);

	/**
	 * @brief Multiplies every distance of an attenuation by Factor: the shape's extents (a
	 * sphere's inner radius), the falloff distance and the cone's distances.
	 */
	static void ScaleAttenuationDistances(FSoundAttenuationSettings& Settings, float Factor);

private:
	/** The twin's visible actor, else the twin's stored location, else Geo, else no place. */
	FTurboTwinEffectPlace ResolvePlace(const FString& TwinId, const TOptional<FGeographicCoordinates>& Geo) const;
};
