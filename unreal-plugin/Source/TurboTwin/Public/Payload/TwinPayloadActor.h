// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TurboTwinListener.h"
#include "TwinPayloadActor.generated.h"

class ATwinActor;

/** How a payload relates to the twin's mesh instance actor. */
UENUM(BlueprintType)
enum class ETwinPayloadVisualHandling : uint8
{
	/** Payload spawns NEXT TO the mesh instance actor and may drive its
	 *  per-prim components (GetMeshComponentsByPrimPath). v1 behavior. */
	AlongsideMesh,

	/** Payload owns the visual structure itself. NOT IMPLEMENTED — the
	 *  spawner logs and falls back to AlongsideMesh, so old clients meeting
	 *  future paks degrade predictably instead of double-rendering. */
	ReplacesMesh
};

/**
 * @brief Base class for executable pak content: Blueprint actors cooked into
 *        an OnDemand asset pak and spawned attached to the twin, next to the
 *        mesh instance actor ("pak as prefab").
 *
 * Authors derive a Blueprint from this class inside the asset's import folder
 * (/Game/TurboTwinImports/{slug}_{id}/). Export detects it, writes it into
 * the manifest's PayloadActorClasses, and the runtime spawns it when the twin
 * spawns and destroys it before the pak refcount releases.
 *
 * Data contract: the existing twin listener system. This class implements
 * ITurboTwinListener in C++ (supplying the twin's id — a pure-Blueprint
 * implementer cannot, those are plain C++ virtuals) and auto-registers with
 * initial-state replay on attach, so the Blueprint just overrides the typed
 * On{Type}PropertyChanged / OnTelemetry*Received events it cares about.
 * A fully self-contained payload (e.g. proximity spline lights) overrides
 * nothing and still works: spawn, run own logic, despawn with the twin.
 *
 * SECURITY: a payload-bearing pak is CODE. Publishing one is a code-deploy
 * privilege; the spawner gates on policy + IsChildOf(ATwinPayloadActor) +
 * the enforced `payload=true` asset metadata marker (the trust model).
 */
UCLASS(Abstract, Blueprintable, BlueprintType)
class TURBOTWIN_API ATwinPayloadActor : public AActor, public ITurboTwinListener
{
	GENERATED_BODY()

public:
	/** v1 spawns AlongsideMesh only; ReplacesMesh is a forward-compat stub. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "TurboTwin|Payload")
	ETwinPayloadVisualHandling VisualHandling = ETwinPayloadVisualHandling::AlongsideMesh;

	/** Authored local-space bounds in CENTIMETERS, read off the CDO by the
	 *  export when the pak has no meshes to measure (payload-only paks feed
	 *  the LOD selector through the .bounds.json sidecar). Ignored when the
	 *  manifest has mesh entries. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "TurboTwin|Payload")
	FBox Bounds = FBox(ForceInit);

	/** The twin this payload is attached to. Pull access to ATwinActor's
	 *  BlueprintCallable surface (GetTwinVelocity, properties, ...). */
	UPROPERTY(BlueprintReadOnly, Category = "TurboTwin|Payload")
	TObjectPtr<ATwinActor> Twin;

	/** The twin's mesh instance actor (ATwinAssetActor; cast in the
	 *  graph for GetMeshComponentsByPrimPath / SetMaterialOverrideByName).
	 *  Null for payload-only paks — the payload IS the visual then. */
	UPROPERTY(BlueprintReadOnly, Category = "TurboTwin|Payload")
	TObjectPtr<AActor> MeshInstanceActor;

	/**
	 * Spawner entry point (called once, right after spawn+attach): stores the
	 * references, registers this payload as a twin listener WITH initial-state
	 * replay, then fires OnAttachedToTwin. Authors never touch registration.
	 */
	void AttachToTwin(ATwinActor* InTwin, AActor* InMeshInstanceActor);

	/** The "you're wired up" moment: references set, listener registered,
	 *  replay of current property state already delivered (or in flight),
	 *  prim components addressable through MeshInstanceActor. */
	UFUNCTION(BlueprintImplementableEvent, Category = "TurboTwin|Payload")
	void OnAttachedToTwin(ATwinActor* InTwin, AActor* InMeshInstanceActor);

	//~ ITurboTwinListener: a payload always tracks exactly its own twin.
	virtual FString GetListenerTwinId() const override;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
};
