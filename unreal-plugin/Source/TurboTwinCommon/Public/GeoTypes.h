// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "GeoTypes.generated.h"

/**
 * Specifies which georeferencing system to use for coordinate conversions.
 * Configure in Project Settings > Plugins > TurboTwin > Georeferencing.
 *
 * Defined in TurboTwinCommon (not GeoreferencingHelper) so it's available
 * on all platforms.
 */
UENUM(BlueprintType)
enum class EGeoreferencingMode : uint8
{
	/** Automatically detect: tries Cesium first, falls back to GeoReferencingSystem. */
	AutoDetect       UMETA(DisplayName = "Auto Detect"),

	/** Force Cesium georeferencing only. Errors if Cesium is not installed or CesiumGeoreference actor not found. */
	UseCesium        UMETA(DisplayName = "Use Cesium"),

	/** Force Epic's GeoReferencingSystem only. Errors if GeoReferencingSystem actor not found. */
	UseGeoRefSystem  UMETA(DisplayName = "Use GeoReferencingSystem")
};
