// Copyright 2026 Arvikasoft.

#include "System/TurboTwinSurfaceSubsystem.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSurfaceFootprintRingsTest, "TurboTwin.Surfaces.FootprintRings",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FSurfaceFootprintRingsTest::RunTest(const FString& Parameters)
{
	// The webclient's draw tool writes exactly this: a closed CCW ring, [lon, lat].
	TArray<TArray<FVector2D>> Rings;
	TestTrue(TEXT("Polygon parses"), UTurboTwinSurfaceSubsystem::ParseFootprintRings(
		TEXT(R"({"type":"Polygon","coordinates":[[[-156.76,67.26],[-156.75,67.26],[-156.75,67.27],[-156.76,67.27],[-156.76,67.26]]]})"),
		Rings));
	TestEqual(TEXT("one ring"), Rings.Num(), 1);
	if (Rings.Num() == 1)
	{
		TestEqual(TEXT("closing point dropped"), Rings[0].Num(), 4);
		TestTrue(TEXT("X is longitude"), Rings[0][0] == FVector2D(-156.76, 67.26));
	}

	// A hole is ignored: a Cesium polygon is one ring, the exterior is the cut.
	Rings.Reset();
	TestTrue(TEXT("Polygon with hole parses"), UTurboTwinSurfaceSubsystem::ParseFootprintRings(
		TEXT(R"({"type":"Polygon","coordinates":[[[0,0],[4,0],[4,4],[0,4],[0,0]],[[1,1],[2,1],[2,2],[1,1]]]})"),
		Rings));
	TestEqual(TEXT("hole ignored"), Rings.Num(), 1);

	// MultiPolygon: one ring per part, appended after what is already there.
	TestTrue(TEXT("MultiPolygon parses"), UTurboTwinSurfaceSubsystem::ParseFootprintRings(
		TEXT(R"({"type":"MultiPolygon","coordinates":[[[[0,0],[1,0],[1,1],[0,0]]],[[[5,5],[6,5],[6,6],[5,5]]]]})"),
		Rings));
	TestEqual(TEXT("appends both parts"), Rings.Num(), 3);

	// Nothing usable: no ring may reach Cesium.
	Rings.Reset();
	TestFalse(TEXT("not JSON"), UTurboTwinSurfaceSubsystem::ParseFootprintRings(TEXT("not json"), Rings));
	TestFalse(TEXT("Point"), UTurboTwinSurfaceSubsystem::ParseFootprintRings(
		TEXT(R"({"type":"Point","coordinates":[0,0]})"), Rings));
	TestFalse(TEXT("two-point ring"), UTurboTwinSurfaceSubsystem::ParseFootprintRings(
		TEXT(R"({"type":"Polygon","coordinates":[[[0,0],[1,1],[0,0]]]})"), Rings));
	TestEqual(TEXT("nothing appended"), Rings.Num(), 0);

	return true;
}

#endif
