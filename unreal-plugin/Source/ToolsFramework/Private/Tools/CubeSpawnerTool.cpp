// Copyright 2026 Arvikasoft.

#include "Tools/CubeSpawnerTool.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "ToolContextInterfaces.h"
#include "InteractiveToolManager.h"
#include "BaseBehaviors/ClickDragBehavior.h"
#include "DrawDebugHelpers.h"

// Implementation of FSpawnActorChange methods
void FSpawnActorChange::Apply(UObject* Object)
{
	if (!World)
	{
		UE_LOG(LogTemp, Error, TEXT("[Change Apply] World is null - cannot respawn cube"));
		return;
	}

	if (!IsValid(World))
	{
		UE_LOG(LogTemp, Error, TEXT("[Change Apply] World is invalid - cannot respawn cube"));
		return;
	}

	if (bWasSpawned)
	{
		// This was a spawn action - recreate the actor
		if (ActorClass)
		{
			UE_LOG(LogTemp, Warning, TEXT("[Change Apply] Attempting to respawn cube %s at %s"), *ActorLabel, *SpawnTransform.GetLocation().ToString());

			FActorSpawnParameters SpawnParams;
			SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			AActor* NewActor = World->SpawnActor(ActorClass, &SpawnTransform, SpawnParams);
			if (NewActor)
			{
				SpawnedActor = NewActor;
#if WITH_EDITOR
				NewActor->SetActorLabel(ActorLabel);
#endif
				SetupSpawnedCube(NewActor);

				// Update tool tracking if tool is still valid
				if (UCubeSpawnerTool* Tool = OwnerTool.Get())
				{
					if (AStaticMeshActor* MeshActor = Cast<AStaticMeshActor>(NewActor))
					{
						MeshActor->SetMobility(EComponentMobility::Movable);
						Tool->AddCubeToTracking(MeshActor);
					}
				}

				UE_LOG(LogTemp, Warning, TEXT("[Change Apply] Successfully respawned cube: %s at %s"), *ActorLabel, *NewActor->GetActorLocation().ToString());
			}
			else
			{
				UE_LOG(LogTemp, Error, TEXT("[Change Apply] Failed to spawn actor for cube: %s"), *ActorLabel);
			}
		}
	}
	else
	{
		// This was a destroy action - destroy the actor
		if (AActor* ActorPtr = SpawnedActor.Get())
		{
			// Update tool tracking if tool is still valid
			if (UCubeSpawnerTool* Tool = OwnerTool.Get())
			{
				if (AStaticMeshActor* MeshActor = Cast<AStaticMeshActor>(ActorPtr))
				{
					Tool->RemoveCubeFromTracking(MeshActor);
				}
			}

			// TODO: Can't use GetActorLabel in packaged builds, need to store label separately or don't
			//UE_LOG(LogTemp, Log, TEXT("[Change Apply] Destroying cube: %s"), *ActorPtr->GetActorLabel());
			ActorPtr->Destroy();
			SpawnedActor = nullptr;
		}
	}
}

void FSpawnActorChange::Revert(UObject* Object)
{
	if (!World)
	{
		return;
	}

	if (bWasSpawned)
	{
		// This was a spawn action - destroy the actor to undo the spawn
		if (AActor* ActorPtr = SpawnedActor.Get())
		{
			// Update tool tracking if tool is still valid
			if (UCubeSpawnerTool* Tool = OwnerTool.Get())
			{
				if (AStaticMeshActor* MeshActor = Cast<AStaticMeshActor>(ActorPtr))
				{
					Tool->RemoveCubeFromTracking(MeshActor);
				}
			}

			//UE_LOG(LogTemp, Log, TEXT("[Change Revert] Undoing spawn, destroying cube: %s"), *ActorPtr->GetActorLabel());
			ActorPtr->Destroy();
			SpawnedActor = nullptr;
		}
	}
	else
	{
		// This was a destroy action - recreate the actor to undo the destroy
		if (ActorClass)
		{
			FActorSpawnParameters SpawnParams;
			SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			AActor* NewActor = World->SpawnActor(ActorClass, &SpawnTransform, SpawnParams);
			if (NewActor)
			{
				SpawnedActor = NewActor;
#if WITH_EDITOR
				NewActor->SetActorLabel(ActorLabel);
#endif
				SetupSpawnedCube(NewActor);

				// Update tool tracking if tool is still valid
				if (UCubeSpawnerTool* Tool = OwnerTool.Get())
				{
					if (AStaticMeshActor* MeshActor = Cast<AStaticMeshActor>(NewActor))
					{
						MeshActor->SetMobility(EComponentMobility::Movable);
						Tool->AddCubeToTracking(MeshActor);
					}
				}

				UE_LOG(LogTemp, Log, TEXT("[Change Revert] Undoing destroy, respawned cube: %s"), *ActorLabel);
			}
		}
	}
}

bool FSpawnActorChange::HasExpired(UObject* Object) const
{
	// For spawn actions, expired if we lost the world
	// For destroy actions, expired if we lost the world
	return !IsValid(World);
}

void FSpawnActorChange::SetupSpawnedCube(AActor* Actor)
{
	if (AStaticMeshActor* MeshActor = Cast<AStaticMeshActor>(Actor))
	{
		UE_LOG(LogTemp, Log, TEXT("[SetupSpawnedCube] Setting up cube actor: %s"), *Actor->GetName());

		MeshActor->SetMobility(EComponentMobility::Movable);

		UStaticMesh* CubeMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		if (CubeMesh && MeshActor->GetStaticMeshComponent())
		{
			MeshActor->GetStaticMeshComponent()->SetStaticMesh(CubeMesh);

			UMaterialInterface* DefaultMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
			if (DefaultMaterial)
			{
				MeshActor->GetStaticMeshComponent()->SetMaterial(0, DefaultMaterial);
			}

			MeshActor->SetActorScale3D(FVector(0.5f, 0.5f, 0.5f));

			UE_LOG(LogTemp, Log, TEXT("[SetupSpawnedCube] Successfully configured cube: %s with mesh and material"), *Actor->GetName());
		}
		else
		{
			UE_LOG(LogTemp, Error, TEXT("[SetupSpawnedCube] Failed to setup cube - missing mesh or component"));
		}
	}
	else
	{
		UE_LOG(LogTemp, Error, TEXT("[SetupSpawnedCube] Actor is not a StaticMeshActor"));
	}
}

UInteractiveTool* UCubeSpawnerToolBuilder::BuildTool(const FToolBuilderState& SceneState) const
{
	UCubeSpawnerTool* NewTool = NewObject<UCubeSpawnerTool>(SceneState.ToolManager);
	return NewTool;
}

void UCubeSpawnerTool::Setup()
{
	Super::Setup();

	UE_LOG(LogTemp, Warning, TEXT("CubeSpawnerTool::Setup() - Initializing transactional cube spawning tool"));

	// Add LEFT click behavior for spawning cubes
	UClickDragInputBehavior* LeftClickBehavior = NewObject<UClickDragInputBehavior>();
	LeftClickBehavior->Initialize(this);
	LeftClickBehavior->SetUseLeftMouseButton();
	LeftClickBehavior->SetDefaultPriority(FInputCapturePriority(FInputCapturePriority::DEFAULT_TOOL_PRIORITY));
	AddInputBehavior(LeftClickBehavior);

	// Add RIGHT click behavior for moving to origin
	ULocalClickDragInputBehavior* RightClickBehavior = NewObject<ULocalClickDragInputBehavior>();
	RightClickBehavior->SetUseRightMouseButton();
	RightClickBehavior->SetDefaultPriority(FInputCapturePriority(FInputCapturePriority::DEFAULT_TOOL_PRIORITY));
	RightClickBehavior->CanBeginClickDragFunc = [](const FInputDeviceRay&) { return FInputRayHit(0.0f); };
	RightClickBehavior->OnClickPressFunc = [this](const FInputDeviceRay& PressPos)
		{
			FVector WorldPos = ProjectClickToWorld(PressPos);
			AStaticMeshActor* ClickedCube = FindCubeAtLocation(WorldPos);
			if (ClickedCube)
			{
				MoveCubeToOrigin(ClickedCube);
			}
			else
			{
				UE_LOG(LogTemp, Warning, TEXT("No cube found at clicked location for Move to Origin"));
			}
		};
	RightClickBehavior->Initialize();
	AddInputBehavior(RightClickBehavior);

	// Add MIDDLE click behavior for destroying cubes
	ULocalClickDragInputBehavior* MiddleClickBehavior = NewObject<ULocalClickDragInputBehavior>();
	MiddleClickBehavior->SetUseMiddleMouseButton();
	MiddleClickBehavior->SetDefaultPriority(FInputCapturePriority(FInputCapturePriority::DEFAULT_TOOL_PRIORITY));
	MiddleClickBehavior->CanBeginClickDragFunc = [](const FInputDeviceRay&) { return FInputRayHit(0.0f); };
	MiddleClickBehavior->OnClickPressFunc = [this](const FInputDeviceRay& PressPos)
		{
			FVector WorldPos = ProjectClickToWorld(PressPos);
			AStaticMeshActor* ClickedCube = FindCubeAtLocation(WorldPos);
			if (ClickedCube)
			{
				DestroyCube(ClickedCube);
			}
			else
			{
				UE_LOG(LogTemp, Warning, TEXT("No cube found at clicked location for Destroy"));
			}
		};
	MiddleClickBehavior->Initialize();
	AddInputBehavior(MiddleClickBehavior);

	// Clear spawned cubes tracking
	SpawnedCubes.Empty();
	ActionCounter = 0;

	UE_LOG(LogTemp, Warning, TEXT("CubeSpawnerTool::Setup() - Tool ready. Left Click: Spawn Cube, Right Click: Move to Origin, Middle Click: Destroy"));

	// Show usage instructions
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 10.0f, FColor::Cyan,
			TEXT("Cube Spawner Tool Active!\nLeft Click: Spawn Cube\nRight Click: Move to Origin\nMiddle Click: Destroy Cube"));
	}
}

void UCubeSpawnerTool::Shutdown(EToolShutdownType ShutdownType)
{
	UE_LOG(LogTemp, Warning, TEXT("CubeSpawnerTool::Shutdown() - Tool shutting down, spawned %d cubes total"), SpawnedCubes.Num());


	if (ShutdownType == EToolShutdownType::Cancel)
	{
		for (auto& Cube : SpawnedCubes)
		{
			if (Cube.IsValid())
			{
				Cube.Get()->Destroy();
			}
		}
	}

	// Clean up weak pointers
	SpawnedCubes.Empty();

	Super::Shutdown(ShutdownType);
}

void UCubeSpawnerTool::Render(IToolsContextRenderAPI* RenderAPI)
{
	if (!RenderAPI)
	{
		return;
	}

	// Clean up invalid weak pointers
	SpawnedCubes.RemoveAll([](const TWeakObjectPtr<AStaticMeshActor>& WeakPtr)
		{
			return !WeakPtr.IsValid();
		});

	// Draw debug info for spawned cubes
	UWorld* World = GetToolManager()->GetContextQueriesAPI()->GetCurrentEditingWorld();
	if (World)
	{
		for (const TWeakObjectPtr<AStaticMeshActor>& WeakCube : SpawnedCubes)
		{
			if (AStaticMeshActor* Cube = WeakCube.Get())
			{
				FVector CubeLocation = Cube->GetActorLocation();

				// Draw a wireframe box around each cube
				::DrawDebugBox(World, CubeLocation, FVector(60, 60, 60), FColor::Green, false, -1.0f, 0, 2.0f);

				// Draw text label
				::DrawDebugString(World, CubeLocation + FVector(0, 0, 120),
					FString::Printf(TEXT("Cube at %s"), *CubeLocation.ToString()),
					nullptr, FColor::White, -1.0f);
			}
		}
	}

	// Log periodically for debugging
	static int32 FrameCounter = 0;
	FrameCounter++;
	if (FrameCounter % 300 == 0)
	{
		UE_LOG(LogTemp, VeryVerbose, TEXT("CubeSpawnerTool::Render - Managing %d valid cubes"), SpawnedCubes.Num());
	}
}

FInputRayHit UCubeSpawnerTool::CanBeginClickDragSequence(const FInputDeviceRay& PressPos)
{
	// Accept all clicks
	return FInputRayHit(0.0f);
}

void UCubeSpawnerTool::OnClickPress(const FInputDeviceRay& PressPos)
{
	FVector WorldPos = ProjectClickToWorld(PressPos);
	ActionCounter++;

	// For simplicity, always spawn cube on left click
	// TODO: Add proper mouse button detection if needed
	SpawnCubeAtLocation(WorldPos);
}

void UCubeSpawnerTool::SpawnCubeAtLocation(const FVector& Location)
{
	UWorld* World = GetToolManager()->GetContextQueriesAPI()->GetCurrentEditingWorld();
	if (!World)
	{
		UE_LOG(LogTemp, Error, TEXT("CubeSpawnerTool::SpawnCubeAtLocation - No world available"));
		return;
	}

	// Begin transaction for undo/redo
	FText TransactionName = FText::FromString(FString::Printf(TEXT("Spawn Cube %d"), ActionCounter));
	GetToolManager()->BeginUndoTransaction(TransactionName);

	// Create spawn parameters
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	SpawnParams.bDeferConstruction = false;

	// Spawn the static mesh actor
	AStaticMeshActor* NewCube = World->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), Location, FRotator::ZeroRotator, SpawnParams);

	if (NewCube)
	{
		// Set a descriptive name
		FString CubeLabel = FString::Printf(TEXT("SpawnedCube_%d"), ActionCounter);
#if WITH_EDITOR
		NewCube->SetActorLabel(CubeLabel);
#else
		//		NewCube->Rename(*CubeLabel); // TODO: Can use this but it has side effects
#endif

		// Setup the cube (this will be duplicated by SetupSpawnedCube, but needed for initial spawn)
		NewCube->SetMobility(EComponentMobility::Movable);
		UStaticMesh* CubeMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		if (CubeMesh)
		{
			UStaticMeshComponent* MeshComponent = NewCube->GetStaticMeshComponent();
			if (MeshComponent)
			{
				MeshComponent->SetStaticMesh(CubeMesh);
				UMaterialInterface* DefaultMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
				if (DefaultMaterial)
				{
					MeshComponent->SetMaterial(0, DefaultMaterial);
				}
				NewCube->SetActorScale3D(FVector(0.5f, 0.5f, 0.5f));
			}
		}

		// Add to tracking array
		SpawnedCubes.Add(NewCube);

		// Create change record for undo/redo (works with both Editor and SceneHistory)
		FTransform CubeTransform = NewCube->GetActorTransform();

		UE_LOG(LogTemp, Warning, TEXT("CubeSpawnerTool::SpawnCubeAtLocation - About to call AppendChange"));

#if WITH_EDITOR
		// Use runtime check: GEditor transactions for strictly Editor worlds, SceneHistory for PIE/Game
		if (GEditor && NewCube->GetWorld()->WorldType == EWorldType::Editor)
		{
			// Editor: Use automatic binary serialization
			//NewCube->Modify();
			TUniquePtr<FCubeTrackingChange> TrackingChange = MakeUnique<FCubeTrackingChange>(this, NewCube);
			GetToolManager()->GetContextTransactionsAPI()->AppendChange(NewCube, MoveTemp(TrackingChange), TransactionName);
		}
		else
		{
			TUniquePtr<FSpawnActorChange> SpawnChange = MakeUnique<FSpawnActorChange>(World, AStaticMeshActor::StaticClass(), CubeTransform, CubeLabel, this);
			SpawnChange->SpawnedActor = NewCube; // Store reference to the just-spawned actor
			GetToolManager()->GetContextTransactionsAPI()->AppendChange(NewCube, MoveTemp(SpawnChange), TransactionName);
		}
#else
		// Runtime: Use custom change for undo/redo
		TUniquePtr<FSpawnActorChange> SpawnChange = MakeUnique<FSpawnActorChange>(World, AStaticMeshActor::StaticClass(), CubeTransform, CubeLabel, this);
		SpawnChange->SpawnedActor = NewCube; // Store reference to the just-spawned actor
		GetToolManager()->GetContextTransactionsAPI()->AppendChange(NewCube, MoveTemp(SpawnChange), TransactionName);
#endif


		UE_LOG(LogTemp, Warning, TEXT("CubeSpawnerTool::SpawnCubeAtLocation - AppendChange call completed"));

		UE_LOG(LogTemp, Warning, TEXT("CubeSpawnerTool::SpawnCubeAtLocation - Spawned cube %d at %s"),
			ActionCounter, *Location.ToString());

		// Show notification
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 3.0f, FColor::Green,
				FString::Printf(TEXT("Spawned Cube %d at %s"), ActionCounter, *Location.ToString()));
		}
	}
	else
	{
		UE_LOG(LogTemp, Error, TEXT("CubeSpawnerTool::SpawnCubeAtLocation - Failed to spawn cube"));
	}

	// End transaction
	GetToolManager()->EndUndoTransaction();
}

void UCubeSpawnerTool::MoveCubeToOrigin(AStaticMeshActor* CubeActor)
{
	if (!CubeActor)
	{
		UE_LOG(LogTemp, Warning, TEXT("CubeSpawnerTool::MoveCubeToOrigin - No cube actor provided"));
		return;
	}

	FTransform OldTransform = CubeActor->GetActorTransform();
	FTransform NewTransform = OldTransform;
	NewTransform.SetLocation(FVector::ZeroVector);

	// Begin transaction for undo/redo
	FText TransactionName = FText::FromString(FString::Printf(TEXT("Move Cube %d to Origin"), ActionCounter));
	GetToolManager()->BeginUndoTransaction(TransactionName);

#if WITH_EDITOR
	// Use runtime check: GEditor transactions for strictly Editor worlds, SceneHistory for PIE/Game
	if (GEditor && CubeActor->GetWorld()->WorldType == EWorldType::Editor)
	{
		// NOTE: Here we can use either of the two methods below for Editor undo/redo.
		// The first uses the built-in transaction system via Modify().
		// The second uses our custom change system, which also works in runtime.
		
		// Editor: Use automatic binary serialization
		CubeActor->Modify();
		CubeActor->SetActorLocation(FVector::ZeroVector);
		
		//TUniquePtr<FMoveActorChange> MoveChange = MakeUnique<FMoveActorChange>(CubeActor, OldTransform, NewTransform);
		//GetToolManager()->GetContextTransactionsAPI()->AppendChange(CubeActor, MoveTemp(MoveChange), TransactionName);
	}
	else
	{
		// Runtime: Use custom change for undo/redo
		CubeActor->SetActorLocation(FVector::ZeroVector);
		TUniquePtr<FMoveActorChange> MoveChange = MakeUnique<FMoveActorChange>(CubeActor, OldTransform, NewTransform);
		GetToolManager()->GetContextTransactionsAPI()->AppendChange(CubeActor, MoveTemp(MoveChange), TransactionName);
	}
#else
	// Runtime: Use custom change for undo/redo
	CubeActor->SetActorLocation(FVector::ZeroVector);
	TUniquePtr<FMoveActorChange> MoveChange = MakeUnique<FMoveActorChange>(CubeActor, OldTransform, NewTransform);
	GetToolManager()->GetContextTransactionsAPI()->AppendChange(CubeActor, MoveTemp(MoveChange), TransactionName);
#endif

	// End transaction
	GetToolManager()->EndUndoTransaction();

	UE_LOG(LogTemp, Warning, TEXT("CubeSpawnerTool::MoveCubeToOrigin - Moved cube from %s to origin"),
		*OldTransform.GetLocation().ToString());

	// Show notification
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 3.0f, FColor::Yellow,
			FString::Printf(TEXT("Moved cube to origin from %s"), *OldTransform.GetLocation().ToString()));
	}

	ActionCounter++;
}

void UCubeSpawnerTool::DestroyCube(AStaticMeshActor* CubeActor)
{
	if (!CubeActor)
	{
		UE_LOG(LogTemp, Warning, TEXT("CubeSpawnerTool::DestroyCube - No cube actor provided"));
		return;
	}

	FVector CubeLocation = CubeActor->GetActorLocation();
	UWorld* World = CubeActor->GetWorld();
	if (!World)
	{
		UE_LOG(LogTemp, Error, TEXT("CubeSpawnerTool::DestroyCube - No world available"));
		return;
	}

	// Begin transaction for undo/redo
	FText TransactionName = FText::FromString(FString::Printf(TEXT("Destroy Cube %d"), ActionCounter));
	GetToolManager()->BeginUndoTransaction(TransactionName);

	// Create change record for undo/redo (works with both Editor and SceneHistory)
	TUniquePtr<FSpawnActorChange> DestroyChange = MakeUnique<FSpawnActorChange>(CubeActor, this);
	DestroyChange->bWasSpawned = false;
	GetToolManager()->GetContextTransactionsAPI()->AppendChange(CubeActor, MoveTemp(DestroyChange), TransactionName);

	// Actually destroy the actor (undo will recreate it)
	CubeActor->Destroy();

	// Remove from tracking array
	SpawnedCubes.RemoveAll([CubeActor](const TWeakObjectPtr<AStaticMeshActor>& WeakPtr)
		{
			return WeakPtr.Get() == CubeActor;
		});

	// End transaction
	GetToolManager()->EndUndoTransaction();

	UE_LOG(LogTemp, Warning, TEXT("CubeSpawnerTool::DestroyCube - Destroyed cube at %s"),
		*CubeLocation.ToString());

	// Show notification
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 3.0f, FColor::Red,
			FString::Printf(TEXT("Destroyed cube at %s"), *CubeLocation.ToString()));
	}

	ActionCounter++;
}

AStaticMeshActor* UCubeSpawnerTool::FindCubeAtLocation(const FVector& Location, float Tolerance)
{
	for (const TWeakObjectPtr<AStaticMeshActor>& WeakCube : SpawnedCubes)
	{
		if (AStaticMeshActor* Cube = WeakCube.Get())
		{
			if (FVector::Dist(Cube->GetActorLocation(), Location) <= Tolerance)
			{
				return Cube;
			}
		}
	}
	return nullptr;
}

FVector UCubeSpawnerTool::ProjectClickToWorld(const FInputDeviceRay& ClickRay)
{
	UWorld* World = GetToolManager()->GetContextQueriesAPI()->GetCurrentEditingWorld();
	if (!World)
	{
		// Fallback: just project the ray
		return ClickRay.WorldRay.Origin + ClickRay.WorldRay.Direction * 1000.0f;
	}

	// Perform a raycast to find where the click actually hits the world
	FHitResult HitResult;
	FVector RayStart = ClickRay.WorldRay.Origin;
	FVector RayEnd = RayStart + (ClickRay.WorldRay.Direction * 100000.0f); // Very long ray

	// Raycast against visible geometry
	FCollisionQueryParams QueryParams;
	QueryParams.bTraceComplex = false; // Use simple collision for performance
	//QueryParams.AddIgnoredActors(SpawnedCubes.Get); // Ignore our own cubes

	bool bHit = World->LineTraceSingleByChannel(
		HitResult,
		RayStart,
		RayEnd,
		ECC_Visibility, // Trace against visible objects
		QueryParams
	);

	if (bHit)
	{
		// Hit something! Use the hit location but offset it up slightly
		FVector HitLocation = HitResult.Location;
		HitLocation.Z += 50.0f; // Spawn 50 units above the hit point
		return HitLocation;
	}
	else
	{
		// No hit - project to a horizontal plane at Z=0
		// Find where the ray intersects the ground plane (Z = 0)
		if (FMath::Abs(ClickRay.WorldRay.Direction.Z) > 0.0001f)
		{
			// Calculate intersection with Z=0 plane
			float T = (0.0f - RayStart.Z) / ClickRay.WorldRay.Direction.Z;
			if (T > 0.0f)
			{
				FVector PlaneHit = RayStart + (ClickRay.WorldRay.Direction * T);
				PlaneHit.Z = 50.0f; // Spawn at height 50
				return PlaneHit;
			}
		}

		// Fallback: project ray to fixed distance
		FVector WorldPos = RayStart + ClickRay.WorldRay.Direction * 1000.0f;
		WorldPos.Z = 50.0f;
		return WorldPos;
	}
}

void UCubeSpawnerTool::AddCubeToTracking(AStaticMeshActor* CubeActor)
{
	if (CubeActor && !SpawnedCubes.ContainsByPredicate([CubeActor](const TWeakObjectPtr<AStaticMeshActor>& WeakPtr)
		{
			return WeakPtr.Get() == CubeActor;
		}))
	{
		SpawnedCubes.Add(CubeActor);
		//UE_LOG(LogTemp, Log, TEXT("CubeSpawnerTool::AddCubeToTracking - Added cube: %s"), *CubeActor->GetActorLabel());
	}
}

void UCubeSpawnerTool::RemoveCubeFromTracking(AStaticMeshActor* CubeActor)
{
	if (CubeActor)
	{
		int32 RemovedCount = SpawnedCubes.RemoveAll([CubeActor](const TWeakObjectPtr<AStaticMeshActor>& WeakPtr)
			{
				return WeakPtr.Get() == CubeActor;
			});

		if (RemovedCount > 0)
		{
			//UE_LOG(LogTemp, Log, TEXT("CubeSpawnerTool::RemoveCubeFromTracking - Removed cube: %s"), *CubeActor->GetActorLabel());
		}
	}
}

void FCubeTrackingChange::Apply(UObject* Object)
{
	if (OwnerTool.IsValid() && CubeActor.IsValid())
	{
		OwnerTool.Get()->AddCubeToTracking(CubeActor.Get());
		UE_LOG(LogTemp, Log, TEXT("Redo: Added cube to tracking"));
	}
}

void FCubeTrackingChange::Revert(UObject* Object)
{
	if (OwnerTool.IsValid() && CubeActor.IsValid())
	{
		OwnerTool.Get()->RemoveCubeFromTracking(CubeActor.Get());
		UE_LOG(LogTemp, Log, TEXT("Undo: Removed cube from tracking"));
	}
}