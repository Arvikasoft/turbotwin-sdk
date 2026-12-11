// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "TurboTwinListenerLibrary.generated.h"

/**
 * @brief The Blueprint front door to the TurboTwin listener system.
 *
 * Any Blueprint (actor, widget, or plain object) that implements the TurboTwin Listener
 * interface can bind itself to one twin with a single node, without placing a subsystem
 * getter and without a C++ class to supply the filter:
 *
 *     Register Twin Listener (Listener = self, Twin Id = "truck-01")
 *     Unregister Twin Listener (Listener = self)      // in EndPlay / Destruct
 *
 * The TwinId travels with the registration instead of being asked back from the interface
 * (ITurboTwinListener::GetSubscriptionFilter / GetListenerTwinId are plain C++ virtuals that
 * Blueprints cannot override). Everything else is unchanged: the listener lands in the same
 * unified registry as RegisterToTwin, so property, telemetry, transform, metadata, and
 * relationship events reach it through the same dispatch path as every C++ listener.
 *
 * These are thin wrappers over USTDBSubscriptionManager (RegisterExternalTwinListener /
 * UnregisterExternalTwinListener); C++ callers may use the subsystem directly, and both
 * routes end up in the same registry so there is exactly one registration path.
 */
UCLASS(meta = (DisplayName = "TurboTwin Listener Library"))
class STDBINTEGRATION_API UTurboTwinListenerLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * @brief Starts sending one twin's live updates to this listener.
	 *
	 * The listener must implement the TurboTwin Listener interface (Class Settings ->
	 * Interfaces -> TurboTwin Listener); if it does not, the call logs a warning and does
	 * nothing. Registering the same listener again with a different TwinId moves it: it stops
	 * hearing the old twin, and only that. Registrations the same object made through the other
	 * Register nodes (all twins, by model type) are untouched by a move.
	 *
	 * @param Listener            The object that receives the events. Defaults to self in Blueprint.
	 * @param TwinId              The twin to listen to. Must not be empty.
	 * @param bReplayCurrentState When true (the default), the twin's current property values are
	 *                            delivered to the listener right after registration, so a listener
	 *                            that joins late still shows the correct state. Turn this off for
	 *                            listeners that treat a first event as "something just changed"
	 *                            (for example one that plays a sound on every change). Telemetry
	 *                            is a stream, not state, and is never replayed. If the twin's data
	 *                            has not arrived yet there is nothing to replay, and the listener
	 *                            receives the values as ordinary events the moment they land, so
	 *                            either way it ends up with the correct state.
	 */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Twins",
		meta = (DisplayName = "Register Twin Listener", DefaultToSelf = "Listener",
			Keywords = "turbotwin twin listener register subscribe bind listen property telemetry transform blueprint"))
	static void RegisterTwinListener(UObject* Listener, const FString& TwinId, bool bReplayCurrentState = true);

	/**
	 * @brief Stops sending twin updates to this listener.
	 *
	 * Removes every registration the listener holds (including ones made through the subsystem's
	 * other Register nodes). Call it from EndPlay or Destruct. Forgetting to call it is not fatal:
	 * a destroyed listener's entries are dropped the next time an event is dispatched.
	 *
	 * @param Listener The object to unregister. Defaults to self in Blueprint.
	 */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Twins",
		meta = (DisplayName = "Unregister Twin Listener", DefaultToSelf = "Listener",
			Keywords = "turbotwin twin listener unregister unsubscribe stop remove blueprint"))
	static void UnregisterTwinListener(UObject* Listener);
};
