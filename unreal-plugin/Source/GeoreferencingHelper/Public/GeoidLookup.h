// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"

namespace GeoreferencingHelper
{
	/**
	 * Geoid undulation N in metres (geoid above the WGS84 ellipsoid) at a latitude and
	 * longitude in degrees: ellipsoidal height h = sea-level height H + N.
	 *
	 * Project heights (the origin, twin rows, surfaces) are sea-level; ECEF content
	 * (Cesium terrain, Google 3D Tiles) is ellipsoidal. N is what separates them.
	 *
	 * EGM96 at 1°, bilinear: the same grid and maths as the web viewer, so both clients
	 * agree. About 0.5 m RMS against the 5' grid worldwide, several metres at some
	 * steep mountain sites.
	 */
	GEOREFERENCINGHELPER_API double GeoidUndulationMeters(double LatitudeDeg, double LongitudeDeg);
}
