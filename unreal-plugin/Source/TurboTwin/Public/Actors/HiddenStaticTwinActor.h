// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "TwinActor.h"
#include "HiddenStaticTwinActor.generated.h"

/**
 * @brief Generic twin actor for Static twins that should occupy a world location
 * but render no mesh, marker, or icon.
 *
 * Intended use: DTDL models whose twins need a real position (for camera fly-to,
 * relationship cascades, navigate_to_twin, etc.) but whose placeholder sphere/icon
 * from the default Static twin class would be visual noise. Map such models to
 * this class via `UTurboTwinSettings::ModelClassFallbacks` or the DTDL
 * `$turboTwin.ueClass` extension.
 *
 * Hides the inherited `ActorUI` component on BeginPlay via
 * `SetActorHiddenInGame(true)` — which `ATwinActor` already propagates to any
 * attached child actors (e.g. USD mesh instances).
 */
UCLASS(Blueprintable, BlueprintType)
class TURBOTWIN_API AHiddenStaticTwinActor : public ATwinActor
{
	GENERATED_BODY()

public:
	AHiddenStaticTwinActor();

protected:
	//~ Begin AActor Interface
	virtual void BeginPlay() override;
	//~ End AActor Interface
};
