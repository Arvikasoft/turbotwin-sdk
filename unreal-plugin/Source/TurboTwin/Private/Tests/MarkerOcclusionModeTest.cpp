// Copyright 2026 Arvikasoft.

#include "UI/Markers/MarkerDisplaySaveGame.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMarkerOcclusionModeTest, "TurboTwin.Markers.OcclusionMode",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FMarkerOcclusionModeTest::RunTest(const FString& Parameters)
{
	// A fresh install (no save slot) keeps the struct default.
	TestTrue(TEXT("default is All"), FMarkerDisplayState().OcclusionMode == EMarkerOcclusionMode::All);

	// A save from before the three-way mode carries only the old bool, and that
	// user keeps what they had: off = Nothing, on = Everything.
	UMarkerDisplaySaveGame* Old = NewObject<UMarkerDisplaySaveGame>();
	TestTrue(TEXT("old save, culling off -> None"), Old->ResolveOcclusionMode() == EMarkerOcclusionMode::None);
	Old->bOcclusionCullingEnabled = true;
	TestTrue(TEXT("old save, culling on -> All"), Old->ResolveOcclusionMode() == EMarkerOcclusionMode::All);

	// A new save states its mode, and the stale bool no longer counts.
	Old->bHasOcclusionMode = true;
	Old->OcclusionMode = EMarkerOcclusionMode::Terrain;
	TestTrue(TEXT("new save wins over the old bool"), Old->ResolveOcclusionMode() == EMarkerOcclusionMode::Terrain);

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
