// Copyright 2026 Arvikasoft.

#include "Actors/MarkerActor.h"
#include "Components/WidgetComponent.h"

AMarkerActor::AMarkerActor()
{
	ActorUI = CreateDefaultSubobject<UWidgetComponent>(TEXT("ActorUI"));
	ActorUI->SetDrawSize(FVector2D(50.f, 50.f));
	// Screen space in the BASE class. The engine default is
	// World space, which gives every twin a DrawSize-sized collision box on the "UI"
	// profile (overlaps WorldDynamic, overlap events on). Only ATTwinActor switched
	// to Screen, so the ~9k location-less twins on the 10k project (plain ATwinActor,
	// all spawned at the same point) each overlapped every other one at FinishSpawning:
	// 9k BeginComponentOverlap calls and 3.7 s per spawn, O(n³) over the load. Screen
	// space has no body at all; overlap events stay off in case a subclass flips back.
	ActorUI->SetWidgetSpace(EWidgetSpace::Screen);
	ActorUI->SetGenerateOverlapEvents(false);
	// A class-less screen-space widget component never stops ticking on its own (it
	// only self-disables in World space). Start disabled; SetWidget() re-enables the
	// tick when the cluster manager attaches an icon, ReleaseIconWidget disables it.
	ActorUI->PrimaryComponentTick.bStartWithTickEnabled = false;
}

FVector AMarkerActor::GetStableMarkerWorldLocation() const
{
	// Rebuild the marker anchor from the actor transform + the cached resting offset rather
	// than reading ActorUI->GetComponentLocation(): the icon-cluster manager repositions the
	// live ActorUI component (SetWorldLocation / render transforms) into screen/camera space
	// when icons cluster, which would otherwise drag relationship-line endpoints off the twin.
	// The actor itself never moves under clustering, so this stays put, and it still follows
	// a marker that physically relocates.
	return GetActorTransform().TransformPositionNoScale(MarkerRestRelativeLocation);
}
