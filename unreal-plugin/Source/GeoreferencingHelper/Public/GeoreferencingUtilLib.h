// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "GeographicCoordinates.h"
#include "GeoTypes.h"  // EGeoreferencingMode lives in TurboTwinCommon (all platforms)
#include "GeoreferencingUtilLib.generated.h"


UENUM(BlueprintType)
enum class EPointWindingOrder : uint8
{
	Clockwise					UMETA(DisplayName = "Clockwise"),
	Counterclockwise			UMETA(DisplayName = "Counterclockwise")
};
