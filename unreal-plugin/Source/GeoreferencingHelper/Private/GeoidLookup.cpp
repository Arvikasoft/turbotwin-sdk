// Copyright 2026 Arvikasoft.

#include "GeoidLookup.h"

namespace
{
	constexpr int32 GeoidRows = 181;
	constexpr int32 GeoidCols = 360;

	// A 1° grid (65,160 values). A site that needs sub-metre agreement with
	// ECEF content takes the 30' grid; the lookup stays the same.
	const int16 GeoidGridDecimetres[GeoidRows * GeoidCols] = {
#include "GeoidEgm96Grid.g.inl"
	};

	double GeoidNode(int32 Row, int32 Col)
	{
		return GeoidGridDecimetres[Row * GeoidCols + Col % GeoidCols] / 10.0;
	}
}

double GeoreferencingHelper::GeoidUndulationMeters(double LatitudeDeg, double LongitudeDeg)
{
	const double Y = 90.0 - FMath::Clamp(LatitudeDeg, -90.0, 90.0);
	double X = FMath::Fmod(LongitudeDeg, 360.0);
	if (X < 0.0)
	{
		X += 360.0;
	}
	const int32 Row = FMath::Min(FMath::FloorToInt32(Y), GeoidRows - 2);
	const int32 Col = FMath::Min(FMath::FloorToInt32(X), GeoidCols - 1);
	const double Fy = Y - Row;
	const double Fx = X - Col;
	const double Top = GeoidNode(Row, Col) * (1.0 - Fx) + GeoidNode(Row, Col + 1) * Fx;
	const double Bottom = GeoidNode(Row + 1, Col) * (1.0 - Fx) + GeoidNode(Row + 1, Col + 1) * Fx;
	return Top * (1.0 - Fy) + Bottom * Fy;
}
