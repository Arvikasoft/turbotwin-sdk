// Copyright 2026 Arvikasoft.

// Every cooked pak imports the manifest class by this exact path, and a packaged game resolves it
// without CoreRedirects. A rename or move of these types must fail here, not in a customer's app.
// Why: script import paths are a wire contract between a cooked pak and the game.

#include "CookedUsdManifest.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCookedManifestContractTest, "TurboTwin.Assets.CookedManifestContract",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FCookedManifestContractTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("manifest class path"), UCookedUsdManifest::StaticClass()->GetPathName(), FString(TEXT("/Script/TurboTwinUSD.CookedUsdManifest")));
	TestEqual(TEXT("prim entry struct path"), FCookedUsdPrimEntry::StaticStruct()->GetPathName(), FString(TEXT("/Script/TurboTwinUSD.CookedUsdPrimEntry")));
	TestEqual(TEXT("skeletal entry struct path"), FCookedSkeletalPrimEntry::StaticStruct()->GetPathName(), FString(TEXT("/Script/TurboTwinUSD.CookedSkeletalPrimEntry")));
	TestEqual(TEXT("DoF entry struct path"), FCookedDofEntry::StaticStruct()->GetPathName(), FString(TEXT("/Script/TurboTwinUSD.CookedDofEntry")));
	return true;
}

#endif
