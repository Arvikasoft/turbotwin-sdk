// Copyright 2026 Arvikasoft.

// The runtime glb/gltf loader's pure rules (TurboTwinGltf). The import itself needs a real
// file and a packaged build for its materials, so it is checked by hand.

#include "System/TurboTwinGltf.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGltfFormatTest, "TurboTwin.Assets.Gltf.IsFormat",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FGltfFormatTest::RunTest(const FString& Parameters)
{
	TestTrue(TEXT("glb"), TurboTwinGltf::IsFormat(TEXT("glb")));
	TestTrue(TEXT("gltf"), TurboTwinGltf::IsFormat(TEXT("gltf")));
	TestTrue(TEXT("case-insensitive"), TurboTwinGltf::IsFormat(TEXT("GLB")));
	TestFalse(TEXT("pak"), TurboTwinGltf::IsFormat(TEXT("pak")));
	TestFalse(TEXT("laz"), TurboTwinGltf::IsFormat(TEXT("laz")));
	TestFalse(TEXT("no leading dot"), TurboTwinGltf::IsFormat(TEXT(".glb")));
	TestFalse(TEXT("empty"), TurboTwinGltf::IsFormat(FString()));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGltfFileSizeTest, "TurboTwin.Assets.Gltf.FileSizeCap",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FGltfFileSizeTest::RunTest(const FString& Parameters)
{
	const int64 Limit = 512LL * 1024 * 1024;
	TestTrue(TEXT("a file of exactly 512 MB imports"), TurboTwinGltf::IsFileSizeAllowed(Limit));
	TestTrue(TEXT("one byte under imports"), TurboTwinGltf::IsFileSizeAllowed(Limit - 1));
	TestFalse(TEXT("one byte over 512 MB does not"), TurboTwinGltf::IsFileSizeAllowed(Limit + 1));
	TestFalse(TEXT("2 GB does not"), TurboTwinGltf::IsFileSizeAllowed(4 * Limit));
	TestTrue(TEXT("an unknown size (an older row) still loads"), TurboTwinGltf::IsFileSizeAllowed(0));
	return true;
}

#endif
