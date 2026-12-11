// Copyright 2026 Arvikasoft.

#include "USDStageFunctionLibrary.h"
#include "Misc/Paths.h"

#if WITH_USD_SUPPORT
#include "USDStageActor.h"
#include "Engine/World.h"
#endif

AActor* UUSDStageFunctionLibrary::LoadUSDStage(
	UObject* WorldContext,
	const FString& FilePath,
	const FTurboTwinUSDSettings& Settings,
	const FTransform& Transform)
{
#if WITH_USD_SUPPORT
	if (!WorldContext)
	{
		UE_LOG(LogTemp, Error, TEXT("[TurboTwinAssets] LoadUSDStage: WorldContext is null"));
		return nullptr;
	}

	UWorld* World = GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::LogAndReturnNull);
	if (!World)
	{
		UE_LOG(LogTemp, Error, TEXT("[TurboTwinAssets] LoadUSDStage: Could not get world from context"));
		return nullptr;
	}

	// Resolve file path
	const FString ResolvedPath = ResolveFilePath(FilePath);
	if (!FPaths::FileExists(ResolvedPath))
	{
		UE_LOG(LogTemp, Error, TEXT("[TurboTwinAssets] LoadUSDStage: File not found: %s (resolved from: %s)"), *ResolvedPath, *FilePath);
		return nullptr;
	}

	UE_LOG(LogTemp, Log, TEXT("[TurboTwinAssets] Loading USD stage: %s"), *ResolvedPath);

	// Spawn the UsdStageActor
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	AUsdStageActor* StageActor = World->SpawnActor<AUsdStageActor>(
		AUsdStageActor::StaticClass(),
		Transform,
		SpawnParams);

	if (!StageActor)
	{
		UE_LOG(LogTemp, Error, TEXT("[TurboTwinAssets] LoadUSDStage: Failed to spawn UsdStageActor"));
		return nullptr;
	}

	// AUsdStageActor's root component defaults to Static mobility, which prevents
	// transform propagation to children. Set to Movable BEFORE SetRootLayer() so
	// all USD-generated child components inherit Movable and follow attachment movement.
	if (USceneComponent* Root = StageActor->GetRootComponent())
	{
		Root->SetMobility(EComponentMobility::Movable);
	}

	// Configure stage actor properties via setter methods
	// These must be called after spawn to properly trigger the USD pipeline
	StageActor->SetKindsToCollapse(Settings.KindsToCollapse);
	StageActor->SetUsePrimKindsForCollapsing(Settings.bUsePrimKindsForCollapsing);

	// SetRootLayer triggers the USD translation pipeline (stage open + translate)
	StageActor->SetRootLayer(ResolvedPath);

	UE_LOG(LogTemp, Log, TEXT("[TurboTwinAssets] USD stage loaded successfully: %s"), *ResolvedPath);
	return StageActor;
#else
	UE_LOG(LogTemp, Warning, TEXT("[TurboTwinAssets] LoadUSDStage: USD plugin is not available. Install the USDImporter plugin to enable USD support."));
	return nullptr;
#endif
}

FString UUSDStageFunctionLibrary::ResolveFilePath(const FString& FilePath)
{
	// Already absolute
	if (FPaths::IsRelative(FilePath) == false)
	{
		return FilePath;
	}

	// Try project-relative first (e.g., "Content/Models/ISS.usdz")
	FString ProjectRelative = FPaths::Combine(FPaths::ProjectDir(), FilePath);
	FPaths::NormalizeFilename(ProjectRelative);
	if (FPaths::FileExists(ProjectRelative))
	{
		return FPaths::ConvertRelativePathToFull(ProjectRelative);
	}

	// Try content-relative (e.g., "Models/ISS.usdz" -> "<ProjectDir>/Content/Models/ISS.usdz")
	FString ContentRelative = FPaths::Combine(FPaths::ProjectContentDir(), FilePath);
	FPaths::NormalizeFilename(ContentRelative);
	if (FPaths::FileExists(ContentRelative))
	{
		return FPaths::ConvertRelativePathToFull(ContentRelative);
	}

	// Return the original path resolved against project dir as a fallback
	return FPaths::ConvertRelativePathToFull(ProjectRelative);
}
