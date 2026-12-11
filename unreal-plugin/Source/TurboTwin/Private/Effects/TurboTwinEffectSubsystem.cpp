// Copyright 2026 Arvikasoft.

#include "Effects/TurboTwinEffectSubsystem.h"
#include "Effects/TurboTwinEffectCameraShake.h"
#include "Effects/TurboTwinEffectDefinition.h"
#include "Camera/CameraModifier_CameraShake.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GeoreferencingFunctionLib.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Sound/SoundAttenuation.h"
#include "STDBFunctionLibrary.h"
#include "TurboTwinSubsystem.h"
#include "TwinActor.h"

DEFINE_LOG_CATEGORY_STATIC(LogTurboTwinEffects, Log, All);

bool UTurboTwinEffectSubsystem::PlayEffect(const FString& EffectName, const FString& TwinId, const TOptional<FGeographicCoordinates>& Geo, const TMap<FString, float>& Params)
{
	// The module refuses only a blank name, so 'DustBurst ' arrives as sent. Every definition's
	// name is in the name table once the Asset Manager has scanned it, so FNAME_Find misses only
	// names no definition has, and a stream of made-up names cannot grow the table.
	const FString Trimmed = EffectName.TrimStartAndEnd();
	const FName Name(*Trimmed, FNAME_Find);
	UAssetManager* AssetManager = UAssetManager::GetIfInitialized();
	const FPrimaryAssetId Id(UTurboTwinEffectDefinition::AssetType, Name);
	if (Name.IsNone() || !AssetManager || !AssetManager->GetPrimaryAssetPath(Id).IsValid())
	{
		UE_LOG(LogTurboTwinEffects, Warning, TEXT("PlayEffect: no effect definition named '%s' in this app, nothing plays"), *Trimmed);
		return false;
	}

	// The Asset Manager keeps the definition (and its particles and sound) loaded after the
	// first play, so a later play starts at once.
	AssetManager->LoadPrimaryAsset(Id, TArray<FName>(), FStreamableDelegate::CreateWeakLambda(this, [this, Id, TwinId, Geo, Params]()
	{
		const UTurboTwinEffectDefinition* Definition = UAssetManager::Get().GetPrimaryAssetObject<UTurboTwinEffectDefinition>(Id);
		if (!Definition)
		{
			UE_LOG(LogTurboTwinEffects, Warning, TEXT("PlayEffect: effect definition '%s' failed to load"), *Id.PrimaryAssetName.ToString());
			return;
		}
		PlayDefinition(*Definition, ResolvePlace(TwinId, Geo), Params);
	}));
	return true;
}

FTurboTwinEffectPlay UTurboTwinEffectSubsystem::PlayDefinition(const UTurboTwinEffectDefinition& Definition, const FTurboTwinEffectPlace& Place, const TMap<FString, float>& Params)
{
	FTurboTwinEffectPlay Play;
	UWorld* World = GetWorld();
	if (!World)
	{
		return Play;
	}

	USceneComponent* AttachTo = Place.AttachTo.IsValid() ? Place.AttachTo->GetRootComponent() : nullptr;
	const bool bHasPlace = AttachTo || Place.Location.IsSet();
	if (!bHasPlace && Definition.bNeedsPlace)
	{
		UE_LOG(LogTurboTwinEffects, Warning, TEXT("PlayEffect: '%s' needs a place or a twin and got neither, nothing plays"), *Definition.EffectName.ToString());
		return Play;
	}

	APlayerController* PC = World->GetFirstPlayerController();
	APlayerCameraManager* Camera = PC ? PC->PlayerCameraManager.Get() : nullptr;
	// Without a place, the particles play where the viewer is.
	const FVector Where = Place.Location.IsSet() ? Place.Location.GetValue()
		: AttachTo ? AttachTo->GetComponentLocation()
		: Camera ? Camera->GetCameraLocation() : FVector::ZeroVector;

	if (Definition.Particles)
	{
		// Spawned inactive, so the user parameters are in place for the first frame.
		Play.Particles = AttachTo
			? UNiagaraFunctionLibrary::SpawnSystemAttached(Definition.Particles, AttachTo, NAME_None, Where, FRotator::ZeroRotator,
				EAttachLocation::KeepWorldPosition, /*bAutoDestroy=*/true, /*bAutoActivate=*/false)
			: UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, Definition.Particles, Where, FRotator::ZeroRotator, FVector(1.f),
				/*bAutoDestroy=*/true, /*bAutoActivate=*/false);
		if (Play.Particles)
		{
			ApplyUserParameters(*Play.Particles, Params);
			Play.Particles->Activate();
		}
	}

	const float Volume = SoundVolume(Params);
	if (Definition.Sound)
	{
		Play.Sound = AttachTo ? UGameplayStatics::SpawnSoundAttached(Definition.Sound, AttachTo, NAME_None, Where, EAttachLocation::KeepWorldPosition,
				/*bStopWhenAttachedToDestroyed=*/false, Volume)
			: bHasPlace ? UGameplayStatics::SpawnSoundAtLocation(World, Definition.Sound, Where, FRotator::ZeroRotator, Volume)
			: UGameplayStatics::SpawnSound2D(World, Definition.Sound, Volume);

		// A louder sound also carries further. Sound falls off roughly as 1/distance, so a
		// sound Volume times louder reaches the same level at Volume times the distance: this
		// play's attenuation (the asset's, left unchanged) gets its distances scaled. The mixer
		// caps loudness at 4; the distance is not capped, so a large Volume mostly means
		// "heard further". A 2D sound has no attenuation.
		if (Play.Sound && bHasPlace && Volume != 1.f)
		{
			if (const FSoundAttenuationSettings* Attenuation = Play.Sound->GetAttenuationSettingsToApply())
			{
				FSoundAttenuationSettings Scaled = *Attenuation;
				ScaleAttenuationDistances(Scaled, Volume);
				Play.Sound->AdjustAttenuation(Scaled);
			}
		}
	}

	if (Definition.ShakeStrength > 0.f && Camera)
	{
		FAddCameraShakeParams ShakeParams(Definition.ShakeStrength);
		// A pattern duration of 0 or less shakes forever: a definition built in code skips the editor's clamp.
		ShakeParams.DurationOverride = FMath::Max(Definition.ShakeDuration, 0.1f);
		Play.Shake = Camera->StartCameraShake(UTurboTwinEffectCameraShake::StaticClass(), ShakeParams);
	}

	UE_LOG(LogTurboTwinEffects, Log, TEXT("PlayEffect: '%s' %s (particles %s, sound %s, shake %s)"),
		*Definition.EffectName.ToString(),
		AttachTo ? *FString::Printf(TEXT("on %s"), *Place.AttachTo->GetName()) : bHasPlace ? TEXT("at a place") : TEXT("with no place"),
		Play.Particles ? TEXT("yes") : TEXT("no"),
		!Play.Sound ? TEXT("no") : Volume == 1.f ? TEXT("yes") : *FString::Printf(TEXT("yes at volume %.2f"), Volume),
		Play.Shake ? TEXT("yes") : TEXT("no"));
	return Play;
}

float UTurboTwinEffectSubsystem::SoundVolume(const TMap<FString, float>& Params)
{
	for (const TPair<FString, float>& Param : Params)
	{
		if (Param.Key.TrimStartAndEnd().Equals(TEXT("Volume"), ESearchCase::IgnoreCase))
		{
			return FMath::Max(Param.Value, 0.f);
		}
	}
	return 1.f;
}

void UTurboTwinEffectSubsystem::ScaleAttenuationDistances(FSoundAttenuationSettings& Settings, float Factor)
{
	Settings.AttenuationShapeExtents *= Factor;
	Settings.FalloffDistance *= Factor;
	Settings.ConeOffset *= Factor;
	Settings.ConeSphereRadius *= Factor;
	Settings.ConeSphereFalloffDistance *= Factor;
}

int32 UTurboTwinEffectSubsystem::ApplyUserParameters(UNiagaraComponent& Particles, const TMap<FString, float>& Params)
{
	int32 Applied = 0;
	for (const TPair<FString, float>& Param : Params)
	{
		// Looked up, never added (see PlayEffect). The user parameter store resolves "Name" to
		// "User.Name"; the type is part of the match.
		const FString Trimmed = Param.Key.TrimStartAndEnd();
		const FName Name(*Trimmed, FNAME_Find);
		if (!Name.IsNone() && Particles.GetOverrideParameters().FindParameterOffset(FNiagaraVariableBase(FNiagaraTypeDefinition::GetFloatDef(), Name)))
		{
			Particles.SetVariableFloat(Name, Param.Value);
			++Applied;
		}
		else
		{
			UE_LOG(LogTurboTwinEffects, Verbose, TEXT("PlayEffect: %s has no float user parameter '%s', ignored"),
				*GetNameSafe(Particles.GetAsset()), *Trimmed);
		}
	}
	return Applied;
}

FTurboTwinEffectPlace UTurboTwinEffectSubsystem::ResolvePlace(const FString& TwinId, const TOptional<FGeographicCoordinates>& Geo) const
{
	FTurboTwinEffectPlace Place;
	if (!TwinId.IsEmpty())
	{
		UTurboTwinSubsystem* TwinSub = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr;
		ATwinActor* TwinActor = nullptr;
		// A hidden actor (no location mode, or a dynamic twin before its first position) would
		// hide the particles with it and sit at its spawn point: treat it as not in the scene.
		if (TwinSub && TwinSub->GetTwinActorInSceneById(TwinId, TwinActor) && TwinActor && !TwinActor->IsHidden())
		{
			// Its geometry centre: a twin's pivot can sit far from its meshes.
			Place.AttachTo = TwinActor;
			Place.Location = TwinActor->GetGeometryCentreWorldLocation();
			return Place;
		}

		// Not spawned in this app: its stored location (X = latitude, Y = longitude, Z = elevation; zero = none).
		const FVector Stored = USTDBFunctionLibrary::GetTwinMetadataLocation(TwinId);
		if (!Stored.IsZero())
		{
			FGeographicCoordinates TwinGeo;
			TwinGeo.Latitude = Stored.X;
			TwinGeo.Longitude = Stored.Y;
			TwinGeo.Altitude = Stored.Z;
			Place.Location = UCoordinateConversionLibrary::GeoToUnreal(this, TwinGeo);
			return Place;
		}
		UE_LOG(LogTurboTwinEffects, Warning, TEXT("PlayEffect: twin '%s' is not shown in the scene and has no stored location"), *TwinId);
	}

	if (Geo.IsSet())
	{
		Place.Location = UCoordinateConversionLibrary::GeoToUnreal(this, Geo.GetValue());
	}
	return Place;
}
