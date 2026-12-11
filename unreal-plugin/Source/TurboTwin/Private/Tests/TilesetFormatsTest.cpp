// Copyright 2026 Arvikasoft.

#include "System/AssetMountSubsystem.h"
#include "System/TurboTwinTileset.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTilesetFormatsTest, "TurboTwin.Runtime.TilesetFormats",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FTilesetFormatsTest::RunTest(const FString& Parameters)
{
	TestTrue(TEXT("the format name matches in any case"), TurboTwinTileset::IsFormat(TEXT("3DTiles")));
	TestFalse(TEXT("a pak is not a tileset"), TurboTwinTileset::IsFormat(TEXT("pak")));

	// The compiled order is pinned in RenditionChoiceTest.cpp ("compiled default order").
	TestTrue(TEXT("a tileset loads exactly when Cesium for Unreal is there"),
		UTurboTwinAssetMountSubsystem::CanLoadRendition(TEXT("3dtiles")) == TurboTwinTileset::IsAvailable());
	// glb and gltf load at runtime through Interchange since 31cf6753b (TurboTwinGltf).
	TestTrue(TEXT("a glb loads through the runtime glTF loader"), UTurboTwinAssetMountSubsystem::CanLoadRendition(TEXT("glb")));

	return true;
}

#endif
