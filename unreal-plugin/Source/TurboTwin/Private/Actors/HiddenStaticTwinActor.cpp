// Copyright 2026 Arvikasoft.

#include "Actors/HiddenStaticTwinActor.h"
#include "Components/WidgetComponent.h"

AHiddenStaticTwinActor::AHiddenStaticTwinActor()
{
	// Override base ATwinActor's tick setup — this actor has no runtime behaviour.
	PrimaryActorTick.bCanEverTick = false;
	PrimaryActorTick.bStartWithTickEnabled = false;

	// Mute the inherited UI component at construction time so that nothing
	// ever renders or ticks for it, regardless of later visibility toggles.
	if (ActorUI)
	{
		ActorUI->SetVisibility(false);
		ActorUI->SetHiddenInGame(true);
		ActorUI->SetComponentTickEnabled(false);
		ActorUI->PrimaryComponentTick.bCanEverTick = false;
	}
}

void AHiddenStaticTwinActor::BeginPlay()
{
	Super::BeginPlay();

	// Belt-and-braces: also flip the actor-level hidden flag. This makes IsHidden() return
	// true, which the icon clustering system uses to skip twins (see TwinIconClusterManager
	// line "if (Twin->IsHidden()) continue;") — so these actors never participate in
	// clustering with other visible twins. ATwinActor::SetActorHiddenInGame also propagates
	// to any attached child actors (e.g. USD mesh instances).
	SetActorHiddenInGame(true);
}
