// Copyright 2026 Arvikasoft.

#include "AsyncLoadUSDMeshes.h"
#include "USDMeshCache.h"
#include "USDStageFunctionLibrary.h"
#include "Engine/Engine.h"

UAsyncLoadUSDMeshes* UAsyncLoadUSDMeshes::LoadUSDMeshes(
	UObject* InWorldContext,
	const FString& InFilePath,
	const FTurboTwinUSDSettings& InSettings)
{
	UAsyncLoadUSDMeshes* Action = NewObject<UAsyncLoadUSDMeshes>();
	Action->WorldContext = InWorldContext;
	Action->FilePath = InFilePath;
	Action->Settings = InSettings;
	Action->RegisterWithGameInstance(InWorldContext);
	return Action;
}

void UAsyncLoadUSDMeshes::Activate()
{
	// Prevent GC during async operation
	AddToRoot();

	// Resolve the file path
	const FString ResolvedPath = UUSDStageFunctionLibrary::ResolveFilePath(FilePath);

	UUSDMeshCache* MeshCache = GEngine->GetEngineSubsystem<UUSDMeshCache>();
	if (!MeshCache)
	{
		UE_LOG(LogTemp, Error, TEXT("[AsyncLoadUSDMeshes] USDMeshCache subsystem not available"));
		OnLoadComplete(false, FUSDMeshData());
		return;
	}

	// Register our callback (handles already-cached case too)
	MeshCache->RegisterLoadCallback(ResolvedPath,
		FOnMeshCacheLoadComplete::CreateUObject(this, &UAsyncLoadUSDMeshes::OnLoadComplete));

	// If already cached, the callback was deferred to next tick — we're done
	if (MeshCache->IsCached(ResolvedPath))
	{
		return;
	}

	// If already loading, we just registered our callback above — wait for it
	if (MeshCache->IsLoading(ResolvedPath))
	{
		return;
	}

	// Start a new load
	if (!MeshCache->BeginLoad(WorldContext.Get(), ResolvedPath, Settings))
	{
		UE_LOG(LogTemp, Error, TEXT("[AsyncLoadUSDMeshes] Failed to begin load for: %s"), *ResolvedPath);
		OnLoadComplete(false, FUSDMeshData());
	}
}

void UAsyncLoadUSDMeshes::OnLoadComplete(bool bSuccess, const FUSDMeshData& MeshData)
{
	if (bCompleted)
	{
		return;
	}
	bCompleted = true;

	if (bSuccess)
	{
		OnSuccess.Broadcast(true, MeshData);
	}
	else
	{
		OnFailure.Broadcast(false, MeshData);
	}

	// Allow GC now that we're done
	RemoveFromRoot();
}
