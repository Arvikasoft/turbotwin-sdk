// Copyright 2026 Arvikasoft.

#include "TurboTwinListenerLibrary.h"
#include "STDBSubscriptionManager.h"
#include "Engine/Engine.h"

namespace
{
	/** Resolves the engine subsystem that owns the listener registry. */
	USTDBSubscriptionManager* GetTurboTwinSubscriptionManager()
	{
		return GEngine ? GEngine->GetEngineSubsystem<USTDBSubscriptionManager>() : nullptr;
	}
}

void UTurboTwinListenerLibrary::RegisterTwinListener(UObject* Listener, const FString& TwinId, bool bReplayCurrentState)
{
	USTDBSubscriptionManager* Manager = GetTurboTwinSubscriptionManager();
	if (!Manager)
	{
		UE_LOG(LogTemp, Warning, TEXT("RegisterTwinListener: TurboTwin subscription manager is unavailable, '%s' was not registered for TwinId '%s'"),
			Listener ? *Listener->GetName() : TEXT("null"), *TwinId);
		return;
	}

	Manager->RegisterExternalTwinListener(Listener, TwinId, bReplayCurrentState);
}

void UTurboTwinListenerLibrary::UnregisterTwinListener(UObject* Listener)
{
	USTDBSubscriptionManager* Manager = GetTurboTwinSubscriptionManager();
	if (!Manager)
	{
		// Nothing to unregister from: the subsystem (and with it the whole registry) is gone.
		return;
	}

	Manager->UnregisterExternalTwinListener(Listener);
}
