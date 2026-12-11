// Copyright 2026 Arvikasoft.


#include "Tools/TwinInteractionInterface.h"
#include "TurboTwinSubsystem.h"
#include "TwinActor.h"
#include "Engine/Engine.h"

// Add default functionality here for any ITwinInteractionInterface functions that are not pure virtual.

bool ITwinInteractionInterface::Interact()
{
	return true;
}

void ITwinInteractionInterface::TwinIconClicked(AActor* TwinActorRef, bool bSelected)
{
}

void ITwinInteractionInterface::TwinIconRightClicked(AActor* TwinActorRef)
{
}

void ITwinInteractionInterface::TwinPickedById(const FString& TwinId)
{
	// Default: tools that only know actors (e.g. AddRelationshipTool) get the
	// usual icon click; an actor-less twin is simply not pickable for them.
	ATwinActor* TwinActor = nullptr;
	if (UTurboTwinSubsystem* TwinSub = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr)
	{
		TwinSub->GetTwinActorInSceneById(TwinId, TwinActor);
	}
	if (TwinActor)
	{
		TwinIconClicked(TwinActor, false);
	}
}
