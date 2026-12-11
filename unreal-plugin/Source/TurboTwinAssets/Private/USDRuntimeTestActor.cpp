// Copyright 2026 Arvikasoft.

#include "USDRuntimeTestActor.h"
#include "USDStageFunctionLibrary.h"
#include "AsyncLoadUSDMeshes.h"
#include "TwinAssetActor.h"

AUSDRuntimeTestActor::AUSDRuntimeTestActor()
{
	PrimaryActorTick.bCanEverTick = false;

	// Create a root component so the actor has a transform
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
}

void AUSDRuntimeTestActor::BeginPlay()
{
	Super::BeginPlay();

	if (bLoadOnBeginPlay && !USDFilePath.IsEmpty())
	{
		if (bUseSharedMeshInstancing)
		{
			// Async shared mesh path
			UE_LOG(LogTemp, Log, TEXT("USDRuntimeTestActor: Loading USD file (shared mesh mode): %s"), *USDFilePath);

			FTurboTwinUSDSettings Settings;
			Settings.CollisionType = ECollisionTraceFlag::CTF_UseSimpleAndComplex;

			UAsyncLoadUSDMeshes* AsyncAction = UAsyncLoadUSDMeshes::LoadUSDMeshes(this, USDFilePath, Settings);
			if (AsyncAction)
			{
				AsyncAction->OnSuccess.AddDynamic(this, &AUSDRuntimeTestActor::OnMeshesLoaded);
				AsyncAction->OnFailure.AddDynamic(this, &AUSDRuntimeTestActor::OnMeshesLoaded);
				AsyncAction->Activate();
			}
		}
		else
		{
			// Direct sync path (original behavior)
			LoadUSD();
		}
	}
}

AActor* AUSDRuntimeTestActor::LoadUSD()
{
	if (USDFilePath.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("USDRuntimeTestActor: No USD file path specified"));
		return nullptr;
	}

	UE_LOG(LogTemp, Log, TEXT("USDRuntimeTestActor: Loading USD file: %s"), *USDFilePath);

	FTurboTwinUSDSettings Settings;
	Settings.CollisionType = ECollisionTraceFlag::CTF_UseSimpleAndComplex;

	FTransform SpawnTransform = GetActorTransform();
	SpawnTransform.SetScale3D(FVector(Scale));

	LoadedStageActor = UUSDStageFunctionLibrary::LoadUSDStage(
		this,
		USDFilePath,
		Settings,
		SpawnTransform
	);

	if (LoadedStageActor)
	{
		UE_LOG(LogTemp, Log, TEXT("USDRuntimeTestActor: Successfully loaded USD stage"));

		// Attach the stage actor to this actor so they move together
		LoadedStageActor->AttachToActor(this, FAttachmentTransformRules::KeepWorldTransform);
	}
	else
	{
		UE_LOG(LogTemp, Error, TEXT("USDRuntimeTestActor: Failed to load USD file"));
	}

	return LoadedStageActor;
}

void AUSDRuntimeTestActor::OnMeshesLoaded(bool bSuccess, const FUSDMeshData& MeshData)
{
	if (!bSuccess)
	{
		UE_LOG(LogTemp, Error, TEXT("USDRuntimeTestActor: Shared mesh load failed for: %s"), *USDFilePath);
		return;
	}

	UE_LOG(LogTemp, Log, TEXT("USDRuntimeTestActor: Shared mesh load succeeded (%d meshes), spawning %d instances"),
		MeshData.MeshEntries.Num(), NumInstances);

	const FVector BaseLocation = GetActorLocation();
	const FRotator BaseRotation = GetActorRotation();

	for (int32 i = 0; i < NumInstances; ++i)
	{
		// Space instances along the actor's right vector
		const FVector Offset = BaseRotation.RotateVector(FVector(0.f, i * InstanceSpacing, 0.f));
		FTransform InstanceTransform;
		InstanceTransform.SetLocation(BaseLocation + Offset);
		InstanceTransform.SetRotation(BaseRotation.Quaternion());
		InstanceTransform.SetScale3D(FVector(Scale));

		ATwinAssetActor* Instance = ATwinAssetActor::SpawnInstance(this, MeshData, InstanceTransform);
		if (Instance)
		{
			SpawnedInstances.Add(Instance);
		}
	}

	UE_LOG(LogTemp, Log, TEXT("USDRuntimeTestActor: Spawned %d shared mesh instances"), SpawnedInstances.Num());
}
