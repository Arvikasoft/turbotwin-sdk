// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "InteractiveToolBuilder.h"
#include "InteractiveTool.h"
#include "BaseBehaviors/ClickDragBehavior.h"
#include "Engine/StaticMeshActor.h"
#include "ToolContextInterfaces.h"
#include "InteractiveToolChange.h"
#include "EngineUtils.h"
#include "CubeSpawnerTool.generated.h"

/**
 * Custom FToolCommandChange for spawning/destroying actors
 * Uses actual spawn/destroy instead of hide/show for proper cube spawner behavior
 * TODO: This doesn't work for destroy actions. We need a seperate change type for that.
 */
 // Forward declaration
class UCubeSpawnerTool;

class TOOLSFRAMEWORK_API FSpawnActorChange : public FToolCommandChange
{
public:
	UWorld* World = nullptr;
	TSubclassOf<AActor> ActorClass;
	FTransform SpawnTransform;
	FString ActorLabel;
	TWeakObjectPtr<AActor> SpawnedActor; // Only valid while actor exists
	TWeakObjectPtr<UCubeSpawnerTool> OwnerTool; // Reference to the tool for tracking updates
	bool bWasSpawned = true; // true = spawn action, false = destroy action

	// Constructor for spawn action
	FSpawnActorChange(UWorld* InWorld, TSubclassOf<AActor> InClass, const FTransform& InTransform, const FString& InLabel, UCubeSpawnerTool* InOwnerTool = nullptr)
		: World(InWorld), ActorClass(InClass), SpawnTransform(InTransform), ActorLabel(InLabel), OwnerTool(InOwnerTool), bWasSpawned(true) {
	}

	// Constructor for destroy action
	FSpawnActorChange(AActor* ActorToDestroy, UCubeSpawnerTool* InOwnerTool = nullptr)
		: OwnerTool(InOwnerTool), bWasSpawned(false)
	{
		if (ActorToDestroy)
		{
			World = ActorToDestroy->GetWorld();
			ActorClass = ActorToDestroy->GetClass();
			SpawnTransform = ActorToDestroy->GetActorTransform();
#if WITH_EDITOR
			ActorLabel = ActorToDestroy->GetActorLabel(); // NO need to check world type as this'll be available for PIE.
#else
			ActorLabel = ActorToDestroy->GetName();
#endif
			SpawnedActor = ActorToDestroy;
		}
	}

	virtual void Apply(UObject* Object) override;
	virtual void Revert(UObject* Object) override;
	virtual bool HasExpired(UObject* Object) const override;
	virtual FString ToString() const override { return TEXT("FSpawnActorChange"); }

private:
	void SetupSpawnedCube(AActor* Actor);
};

/**
 * Custom FToolCommandChange for Cube tracking for editor only
 * This is needed because the SpawnActorChange does not account for tracking of tools in editor mode.
 */

class FCubeTrackingChange : public FToolCommandChange
{
public:
	TWeakObjectPtr<UCubeSpawnerTool> OwnerTool;
	TWeakObjectPtr<AStaticMeshActor> CubeActor;

	FCubeTrackingChange(UCubeSpawnerTool* Tool, AStaticMeshActor* Cube)
		: OwnerTool(Tool)
		, CubeActor(Cube)
	{
	}

	virtual FString ToString() const override
	{
		return TEXT("Update Cube Tracking");
	}

	// On REDO: Add to tracking
	virtual void Apply(UObject* Object) override;

	// On UNDO: Remove from tracking
	virtual void Revert(UObject* Object) override;
};

/**
 * Custom FToolCommandChange for moving actors
 * Stores the old and new transforms to support undo/redo in runtime
 * Uses the actor's label to find it after respawn, allowing the move to persist
 * even if the actor is destroyed and re-spawned between undo/redo operations
 */
class TOOLSFRAMEWORK_API FMoveActorChange : public FToolCommandChange
{
public:
	FTransform OldTransform;
	FTransform NewTransform;
	FString ActorLabel; // Stable identifier to find actor after respawn
	TWeakObjectPtr<UWorld> World; // Need world to search for actor

	FMoveActorChange(AActor* InActor, const FTransform& InOldTransform, const FTransform& InNewTransform)
		: OldTransform(InOldTransform), NewTransform(InNewTransform)
	{
		if (InActor)
		{
#if WITH_EDITOR
			ActorLabel = InActor->GetActorLabel(); // NO need to check world type as this'll be available for PIE.
#else
			ActorLabel = InActor->GetName();
#endif
			World = InActor->GetWorld();
		}
	}

	virtual void Apply(UObject* Object) override
	{
		AActor* Actor = Cast<AActor>(Object);

		// If the passed object is invalid, try to find the actor by label in the world
		if (!IsValid(Actor) && World.IsValid())
		{
			Actor = FindActorByLabel(World.Get(), ActorLabel);
			if (Actor)
			{
				UE_LOG(LogTemp, Warning, TEXT("[FMoveActorChange::Apply] Found actor by label after respawn: %s"), *ActorLabel);
			}
		}

		if (Actor)
		{
			Actor->SetActorTransform(NewTransform);
			UE_LOG(LogTemp, Log, TEXT("[FMoveActorChange::Apply] Moved actor %s to %s"),
				*Actor->GetName(), *NewTransform.GetLocation().ToString());
		}
		else
		{
			UE_LOG(LogTemp, Warning, TEXT("[FMoveActorChange::Apply] Could not find actor with label: %s"), *ActorLabel);
		}
	}

	virtual void Revert(UObject* Object) override
	{
		AActor* Actor = Cast<AActor>(Object);

		// If the passed object is invalid, try to find the actor by label in the world
		if (!IsValid(Actor) && World.IsValid())
		{
			Actor = FindActorByLabel(World.Get(), ActorLabel);
			if (Actor)
			{
				UE_LOG(LogTemp, Warning, TEXT("[FMoveActorChange::Revert] Found actor by label after respawn: %s"), *ActorLabel);
			}
		}

		if (Actor)
		{
			Actor->SetActorTransform(OldTransform);
			UE_LOG(LogTemp, Log, TEXT("[FMoveActorChange::Revert] Moved actor %s back to %s"),
				*Actor->GetName(), *OldTransform.GetLocation().ToString());
		}
		else
		{
			UE_LOG(LogTemp, Warning, TEXT("[FMoveActorChange::Revert] Could not find actor with label: %s"), *ActorLabel);
		}
	}

	virtual bool HasExpired(UObject* Object) const override
	{
		// Try to find the actor - if we can't find it, the change has expired
		if (IsValid(Object))
		{
			return false; // Object is valid, not expired
		}

		if (World.IsValid())
		{
			AActor* Actor = FindActorByLabel(World.Get(), ActorLabel);
			return (Actor == nullptr); // Expired if we can't find it
		}

		return true; // No world, consider expired
	}

private:
	// Helper function to find an actor by its label in the world
	static AActor* FindActorByLabel(UWorld* InWorld, const FString& Label)
	{
		if (!InWorld)
		{
			return nullptr;
		}

		for (TActorIterator<AActor> It(InWorld); It; ++It)
		{
			AActor* Actor = *It;

			FString ActorLabel;
#if WITH_EDITOR
			ActorLabel = Actor->GetActorLabel();
#else
			ActorLabel = Actor->GetName();
#endif
			if (Actor && ActorLabel == Label)
			{
				return Actor;
			}
		}
		return nullptr;
	}

	virtual FString ToString() const override { return TEXT("FMoveActorChange"); }
};

UCLASS()
class TOOLSFRAMEWORK_API UCubeSpawnerToolBuilder : public UInteractiveToolBuilder
{
	GENERATED_BODY()

public:
	virtual bool CanBuildTool(const FToolBuilderState& SceneState) const override { return true; }
	virtual UInteractiveTool* BuildTool(const FToolBuilderState& SceneState) const override;
};

/**
 * Tool that demonstrates proper undo/redo functionality by spawning cube actors.
 *
 * Actions:
 * - Left Click: Spawn cube at clicked location
 *
 * All actions are fully transactional and support undo/redo.
 * Additional features like move/destroy can be added later.
 */
UCLASS()
class TOOLSFRAMEWORK_API UCubeSpawnerTool : public UInteractiveTool, public IClickDragBehaviorTarget
{
	GENERATED_BODY()

public:
	virtual void Setup() override;
	virtual void Shutdown(EToolShutdownType ShutdownType) override;
	virtual void Render(IToolsContextRenderAPI* RenderAPI) override;
	virtual bool HasCancel() const override { return true; }
	virtual bool HasAccept() const override { return true; }
	virtual bool CanAccept() const override { return true; }

protected:
	// IClickDragBehaviorTarget interface
	virtual FInputRayHit CanBeginClickDragSequence(const FInputDeviceRay& PressPos) override;
	virtual void OnClickPress(const FInputDeviceRay& PressPos) override;
	virtual void OnClickDrag(const FInputDeviceRay& DragPos) override {}
	virtual void OnClickRelease(const FInputDeviceRay& ReleasePos) override {}
	virtual void OnTerminateDragSequence() override {}

	// Tool action methods
	void SpawnCubeAtLocation(const FVector& Location);
	void MoveCubeToOrigin(AStaticMeshActor* CubeActor);
	void DestroyCube(AStaticMeshActor* CubeActor);

	// Helper methods
	AStaticMeshActor* FindCubeAtLocation(const FVector& Location, float Tolerance = 100.0f);
	FVector ProjectClickToWorld(const FInputDeviceRay& ClickRay);

public:
	// Tracking methods for undo/redo (public so FSpawnActorChange can access them)
	void AddCubeToTracking(AStaticMeshActor* CubeActor);
	void RemoveCubeFromTracking(AStaticMeshActor* CubeActor);

protected:

private:
	// Track spawned cubes for management (not for undo/redo - that's handled by UWorld)
	UPROPERTY()
	TArray<TWeakObjectPtr<AStaticMeshActor>> SpawnedCubes;

	// Action counter for transaction naming
	int32 ActionCounter = 0;
};