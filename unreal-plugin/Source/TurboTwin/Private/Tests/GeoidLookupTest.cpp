// Copyright 2026 Arvikasoft.

#include "GeoidLookup.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGeoidLookupTest, "TurboTwin.Geo.GeoidUndulation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FGeoidLookupTest::RunTest(const FString& Parameters)
{
	using GeoreferencingHelper::GeoidUndulationMeters;

	// NGA's published EGM96 check values (F477 INTPT/OUTINTPT), longitude in 0..360:
	// the same points the web viewer's geoid test uses.
	const double Points[][3] = {
		{ 38.6281550, 269.7791550, -31.628 },
		{ -14.6212170, 305.0211140, -2.969 },
		{ 46.8743190, 102.4487290, -43.575 },
		{ -23.6174460, 133.8747120, 15.871 },
		{ 38.6254730, 359.9995000, 50.066 },
		{ -0.4667440, 0.0023000, 17.329 },
	};
	for (const double* P : Points)
	{
		const double Got = GeoidUndulationMeters(P[0], P[1]);
		TestTrue(FString::Printf(TEXT("N at (%f, %f) = %f, expected %f"), P[0], P[1], Got, P[2]),
			FMath::Abs(Got - P[2]) < 0.5);
		// The same point with a -180..180 longitude.
		TestTrue(TEXT("longitude wraps"), FMath::Abs(GeoidUndulationMeters(P[0], P[1] - 360.0) - Got) < 1e-9);
	}

	// A grid node in Arizona sits about 30 m below the ellipsoid (EGM96 15': -29.66 m).
	TestTrue(TEXT("Arizona node"), FMath::Abs(GeoidUndulationMeters(32.0, -111.0) + 29.66) < 0.5);

	// Poles and the antimeridian stay inside the grid.
	TestTrue(TEXT("north pole"), FMath::Abs(GeoidUndulationMeters(90.0, 0.0) - 13.6) < 0.2);
	TestTrue(TEXT("south pole"), FMath::Abs(GeoidUndulationMeters(-90.0, 123.0) + 29.5) < 0.2);
	TestTrue(TEXT("antimeridian"), FMath::Abs(GeoidUndulationMeters(10.0, 180.0) - GeoidUndulationMeters(10.0, -180.0)) < 1e-9);

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
