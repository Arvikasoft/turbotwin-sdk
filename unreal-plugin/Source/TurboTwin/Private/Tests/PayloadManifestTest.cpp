// Copyright 2026 Arvikasoft.

// A pak manifest that holds only payload Blueprints (no meshes, no point clouds) must
// resolve to valid mesh data, or the cache drops it before the spawner's payload-only
// branch runs (UTwinVisualModelComponent::SpawnCookedVisualInstance).

#include "CookedManifestMeshData.h"
#include "CookedUsdManifest.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPayloadOnlyManifestTest, "TurboTwin.Assets.PayloadOnlyManifest",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPayloadOnlyManifestTest::RunTest(const FString& Parameters)
{
	UCookedUsdManifest* Empty = NewObject<UCookedUsdManifest>();
	TestFalse(TEXT("an empty manifest is invalid"), TurboTwinCookedManifest::ToMeshData(*Empty).bIsValid);

	// ToMeshData passes class refs through without loading them, so any class does here.
	UCookedUsdManifest* PayloadOnly = NewObject<UCookedUsdManifest>();
	PayloadOnly->PayloadActorClasses.Add(TSoftClassPtr<AActor>(AActor::StaticClass()));
	const FUSDMeshData Data = TurboTwinCookedManifest::ToMeshData(*PayloadOnly);
	TestTrue(TEXT("a manifest holding only a payload class is valid"), Data.bIsValid);
	TestEqual(TEXT("it hands the payload class over"), Data.PayloadActorClasses.Num(), 1);
	TestEqual(TEXT("and no meshes"), Data.MeshEntries.Num() + Data.SkeletalMeshEntries.Num() + Data.PointClouds.Num(), 0);
	return true;
}

#endif
