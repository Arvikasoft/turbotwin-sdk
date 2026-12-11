// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "MarkerDisplayState.generated.h"

/**
 * What hides a twin marker that sits behind it ("Hide markers behind" in the marker
 * panel). Same three values as the web viewer's TagOcclusionMode (none / terrain / all).
 */
UENUM(BlueprintType)
enum class EMarkerOcclusionMode : uint8
{
	/** Markers always draw on top. */
	None UMETA(DisplayName = "Nothing"),
	/** Only ground (whatever blocks UTurboTwinSettings::TerrainTraceChannel) hides a marker. */
	Terrain,
	/** Anything that blocks the Visibility channel hides a marker. */
	All UMETA(DisplayName = "Everything"),
};

/**
 * Runtime user preferences for how twin markers (the on-screen icon widgets) are
 * displayed. Owned durably by UTurboTwinSubsystem (so it survives session/PIE
 * recreate) and applied to the per-session UTwinIconClusterManager.
 */
USTRUCT(BlueprintType)
struct FMarkerDisplayState
{
	GENERATED_BODY()

	/** Hide every marker icon regardless of clustering/distance. */
	UPROPERTY(BlueprintReadOnly, Category = "TurboTwin|Markers")
	bool bHideAllMarkers = false;

	/** Hide the name/text labels on markers (icons still shown). */
	UPROPERTY(BlueprintReadOnly, Category = "TurboTwin|Markers")
	bool bHideLabels = false;

	/** Multiplier on the close/far distance thresholds that drive marker sizing. 1.0 = default. */
	UPROPERTY(BlueprintReadOnly, Category = "TurboTwin|Markers")
	float DistanceScale = 1.0f;

	/** What hides a marker that sits behind it. Everything by default (the web viewer defaults to Terrain). */
	UPROPERTY(BlueprintReadOnly, Category = "TurboTwin|Markers")
	EMarkerOcclusionMode OcclusionMode = EMarkerOcclusionMode::All;

	/** Hide every twin's geospatial property shapes (roads, areas, points). */
	UPROPERTY(BlueprintReadOnly, Category = "TurboTwin|Markers")
	bool bHideGeospatial = false;
};
