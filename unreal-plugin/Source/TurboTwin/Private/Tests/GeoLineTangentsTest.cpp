// Copyright 2026 Arvikasoft.

#include "Components/Geospatial/GeoLineStringVisualActor.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGeoLineTangentsTest, "TurboTwin.Geospatial.LineTangents",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FGeoLineTangentsTest::RunTest(const FString& Parameters)
{
	// A long straight, then a short turn (a thinned GIS line). The Catmull-Rom tangent
	// at the corner is half the long leg, 500 m, so the curve looped past the 10 m segment.
	const TArray<FVector> Corner = {
		FVector(0, 0, 0), FVector(100000, 0, 0), FVector(100000, 1000, 0), FVector(100000, 2000, 0)};
	const TArray<FVector> T = AGeoLineStringVisualActor::ClampedCurveTangents(Corner, false);
	TestEqual(TEXT("one tangent per point"), T.Num(), 4);
	if (T.Num() == 4)
	{
		TestTrue(TEXT("corner tangent no longer than the short segment"), T[1].Size() <= 1000.0 + 1e-6);
		TestTrue(TEXT("corner tangent keeps the Catmull-Rom direction"),
			T[1].GetSafeNormal().Equals((Corner[2] - Corner[0]).GetSafeNormal(), 1e-9));
		// An open end has one segment: half of it, as the spline's own Curve tangent.
		TestTrue(TEXT("open end unchanged"), T[0].Equals(FVector(50000, 0, 0), 1e-6));
	}

	// Evenly spaced points keep the Catmull-Rom curve, so a hand-drawn path looks the same.
	const TArray<FVector> Even = {FVector(0, 0, 0), FVector(1000, 600, 0), FVector(2000, 0, 0), FVector(3000, 600, 0)};
	const TArray<FVector> E = AGeoLineStringVisualActor::ClampedCurveTangents(Even, false);
	TestTrue(TEXT("even spacing unchanged"), E.Num() == 4 && E[1].Equals(0.5 * (Even[2] - Even[0]), 1e-6));

	// A closed line wraps: the first point's neighbours are the last and the second.
	const TArray<FVector> Square = {FVector(0, 0, 0), FVector(1000, 0, 0), FVector(1000, 1000, 0), FVector(0, 1000, 0)};
	const TArray<FVector> S = AGeoLineStringVisualActor::ClampedCurveTangents(Square, true);
	TestTrue(TEXT("closed seam wraps"), S.Num() == 4 && S[0].Equals(0.5 * (Square[1] - Square[3]), 1e-6));

	TestEqual(TEXT("no points, no tangents"), AGeoLineStringVisualActor::ClampedCurveTangents({}, false).Num(), 0);
	return true;
}

#endif
