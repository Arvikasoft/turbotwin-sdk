// Copyright 2026 Arvikasoft.

#include "Payload/TwinPayloadActor.h"

#include "TwinActor.h"
#include "TurboTwinListenerLibrary.h"

FString ATwinPayloadActor::GetListenerTwinId() const
{
	return Twin ? Twin->GetTwinId() : FString();
}

void ATwinPayloadActor::AttachToTwin(ATwinActor* InTwin, AActor* InMeshInstanceActor)
{
	Twin = InTwin;
	MeshInstanceActor = InMeshInstanceActor;

	if (Twin && !Twin->GetTwinId().IsEmpty())
	{
		// Replay on: a payload spawns AFTER the twin's state arrived (the pak
		// mount is what triggered the spawn), so without replay its property
		// handlers would stay silent until the next live change.
		UTurboTwinListenerLibrary::RegisterTwinListener(this, Twin->GetTwinId(), /*bReplayCurrentState=*/true);
	}
	else
	{
		UE_LOG(LogTemp, Warning,
			TEXT("[TwinPayloadActor] %s attached without a valid twin — listener not registered (self-contained logic still runs)."),
			*GetName());
	}

	OnAttachedToTwin(InTwin, InMeshInstanceActor);
}

void ATwinPayloadActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UTurboTwinListenerLibrary::UnregisterTwinListener(this);
	Super::EndPlay(EndPlayReason);
}
