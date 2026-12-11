// Copyright 2026 Arvikasoft.

// One-off effects (PlayEffect) played from a definition built in code: where the particles go,
// the shake, the Niagara user parameters, and the two cases that play nothing.
// Run with a renderer (-RenderOffscreen, not -NullRHI): Niagara spawns nothing when the app cannot render.

#include "Effects/TurboTwinEffectDefinition.h"
#include "Effects/TurboTwinEffectSubsystem.h"
#include "Components/SceneComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "Misc/AutomationTest.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "NiagaraTypes.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	/** A definition like the ones made in the editor, built from engine content. */
	UTurboTwinEffectDefinition* MakeTestDefinition(bool bNeedsPlace)
	{
		UTurboTwinEffectDefinition* Definition = NewObject<UTurboTwinEffectDefinition>();
		Definition->EffectName = TEXT("CodeBuiltTestEffect");
		Definition->Particles = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Niagara/DefaultAssets/Templates/Systems/RadialBurst.RadialBurst"));
		Definition->Sound = LoadObject<USoundBase>(nullptr, TEXT("/Engine/EngineSounds/1kSineTonePing.1kSineTonePing"));
		Definition->ShakeStrength = 1.f;
		Definition->ShakeDuration = 0.5f;
		Definition->bNeedsPlace = bNeedsPlace;
		return Definition;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEffectPlayDefinitionTest, "TurboTwin.Effects.PlayDefinition",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FEffectPlayDefinitionTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, /*bInformEngineOfWorld=*/false);
	// Without it a spawned actor skips PostInitializeComponents: the controller gets no camera manager.
	World->InitializeActorsForPlay(FURL());
	World->SpawnActor<APlayerController>(); // the local player whose camera shakes
	UTurboTwinEffectSubsystem* Effects = World->GetSubsystem<UTurboTwinEffectSubsystem>();
	if (!TestNotNull(TEXT("the world has the effect subsystem"), Effects))
	{
		World->DestroyWorld(false);
		return false;
	}

	UTurboTwinEffectDefinition* Definition = MakeTestDefinition(/*bNeedsPlace=*/true);
	TestNotNull(TEXT("the engine's RadialBurst system loads"), Definition->Particles.Get());

	// At a place.
	FTurboTwinEffectPlace AtPlace;
	AtPlace.Location = FVector(100.0, 200.0, 300.0);
	const FTurboTwinEffectPlay Placed = Effects->PlayDefinition(*Definition, AtPlace, {});
	if (TestNotNull(TEXT("the particles spawn at a place"), Placed.Particles))
	{
		TestEqual(TEXT("they spawn at the place"), Placed.Particles->GetComponentLocation(), AtPlace.Location.GetValue());
		TestTrue(TEXT("they are active"), Placed.Particles->IsActive());
	}
	TestNotNull(TEXT("the shake starts on the local camera"), Placed.Shake);

	// On a twin's actor: attached, starting at the given point.
	AActor* Twin = World->SpawnActor<AActor>();
	USceneComponent* Root = NewObject<USceneComponent>(Twin);
	Twin->SetRootComponent(Root);
	Root->RegisterComponent();
	FTurboTwinEffectPlace OnTwin;
	OnTwin.AttachTo = Twin;
	OnTwin.Location = FVector(10.0, 0.0, 50.0);
	const FTurboTwinEffectPlay Attached = Effects->PlayDefinition(*Definition, OnTwin, {});
	if (TestNotNull(TEXT("the particles spawn on a twin"), Attached.Particles))
	{
		TestEqual(TEXT("they are attached to the twin"), Attached.Particles->GetAttachParent(), Root);
		TestEqual(TEXT("they start at the given point"), Attached.Particles->GetComponentLocation(), OnTwin.Location.GetValue());
	}

	// A definition that needs a place, with none.
	AddExpectedMessage(TEXT("needs a place or a twin and got neither"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1, /*IsRegex=*/false);
	const FTurboTwinEffectPlay Nowhere = Effects->PlayDefinition(*Definition, FTurboTwinEffectPlace(), {});
	TestTrue(TEXT("nothing plays without a place"), !Nowhere.Particles && !Nowhere.Sound && !Nowhere.Shake);

	// One that does not need a place: the shake still plays.
	const FTurboTwinEffectPlay Anywhere = Effects->PlayDefinition(*MakeTestDefinition(/*bNeedsPlace=*/false), FTurboTwinEffectPlace(), {});
	TestNotNull(TEXT("an effect that needs no place shakes without one"), Anywhere.Shake);

	World->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEffectLookupTest, "TurboTwin.Effects.Lookup",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FEffectLookupTest::RunTest(const FString& Parameters)
{
	// The plugin's Config/Game.ini registers the type, so definitions are found by name and always cooked.
	FPrimaryAssetTypeInfo TypeInfo;
	if (TestTrue(TEXT("the Asset Manager knows the effect type"), UAssetManager::Get().GetPrimaryAssetTypeInfo(UTurboTwinEffectDefinition::AssetType, TypeInfo)))
	{
		TestEqual(TEXT("effect definitions are always cooked"), TypeInfo.Rules.CookRule, EPrimaryAssetCookRule::AlwaysCook);
	}

	UWorld* World = UWorld::CreateWorld(EWorldType::Game, /*bInformEngineOfWorld=*/false);
	UTurboTwinEffectSubsystem* Effects = World->GetSubsystem<UTurboTwinEffectSubsystem>();
	if (TestNotNull(TEXT("the world has the effect subsystem"), Effects))
	{
		// The quoted name in the warning is the trimmed one.
		AddExpectedMessage(TEXT("no effect definition named 'NoSuchEffect'"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1, /*IsRegex=*/false);
		TestFalse(TEXT("an unknown name plays nothing"), Effects->PlayEffect(TEXT(" NoSuchEffect "), FString(), {}, {}));
		TestTrue(TEXT("an unknown name is not added to the name table"), FName(TEXT("NoSuchEffect"), FNAME_Find).IsNone());
	}
	World->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEffectUserParametersTest, "TurboTwin.Effects.UserParameters",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FEffectUserParametersTest::RunTest(const FString& Parameters)
{
	UNiagaraSystem* System = NewObject<UNiagaraSystem>();
	System->GetExposedParameters().AddParameter(FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(), TEXT("User.Strength")), true);
	System->GetExposedParameters().AddParameter(FNiagaraVariable(FNiagaraTypeDefinition::GetIntDef(), TEXT("User.Count")), true);
	UNiagaraComponent* Particles = NewObject<UNiagaraComponent>();
	Particles->SetAsset(System);

	const TMap<FString, float> Params = { { TEXT(" Strength "), 2.5f }, { TEXT("NoSuchParameterAnywhere"), 1.f }, { TEXT("Count"), 3.f } };
	TestEqual(TEXT("only the float user parameter the system has is set, its name trimmed"), UTurboTwinEffectSubsystem::ApplyUserParameters(*Particles, Params), 1);

	const FNiagaraVariable Strength(FNiagaraTypeDefinition::GetFloatDef(), TEXT("User.Strength"));
	TestEqual(TEXT("it holds the sent value"), Particles->GetOverrideParameters().GetParameterValue<float>(Strength), 2.5f);
	TestTrue(TEXT("an unknown name is not added to the name table"), FName(TEXT("NoSuchParameterAnywhere"), FNAME_Find).IsNone());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEffectSoundVolumeTest, "TurboTwin.Effects.SoundVolume",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FEffectSoundVolumeTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("no Volume parameter plays the sound as authored"), UTurboTwinEffectSubsystem::SoundVolume({ { TEXT("Scale"), 2.f } }), 1.f);
	TestEqual(TEXT("Volume scales the sound, its name trimmed and case ignored"), UTurboTwinEffectSubsystem::SoundVolume({ { TEXT(" volume "), 0.5f } }), 0.5f);
	TestEqual(TEXT("a negative Volume is silent, not an error"), UTurboTwinEffectSubsystem::SoundVolume({ { TEXT("Volume"), -2.f } }), 0.f);

	// A louder sound carries further: Volume scales the attenuation's distances.
	FSoundAttenuationSettings Attenuation;
	Attenuation.AttenuationShapeExtents = FVector(500.0, 0.0, 0.0); // a sphere's inner radius, cm
	Attenuation.FalloffDistance = 5000.f;
	UTurboTwinEffectSubsystem::ScaleAttenuationDistances(Attenuation, 2.f);
	TestEqual(TEXT("Volume 2 doubles the inner radius"), Attenuation.AttenuationShapeExtents.X, 1000.0);
	TestEqual(TEXT("Volume 2 doubles the falloff distance"), Attenuation.FalloffDistance, 10000.f);
	return true;
}

#endif
