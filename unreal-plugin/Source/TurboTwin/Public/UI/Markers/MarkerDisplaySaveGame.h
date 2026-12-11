// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "UI/Markers/MarkerDisplayState.h"
#include "MarkerDisplaySaveGame.generated.h"

/**
 * Persists the user's marker-display preferences between sessions. Saved to a
 * named slot via UGameplayStatics, loaded by UTurboTwinSubsystem on startup.
 * Mirrors the field set of FMarkerDisplayState.
 */
UCLASS()
class TURBOTWIN_API UMarkerDisplaySaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	/** Hide every marker icon. */
	UPROPERTY()
	bool bHideAllMarkers = false;

	/** Hide name/text labels on markers. */
	UPROPERTY()
	bool bHideLabels = false;

	/** Multiplier on the close/far distance thresholds. */
	UPROPERTY()
	float DistanceScale = 1.0f;

	/**
	 * Legacy on/off occlusion flag, read only. A save written before OcclusionMode
	 * existed carries just this, and ResolveOcclusionMode maps it (true = All,
	 * false = None) so those users keep what they had. Never written any more.
	 */
	UPROPERTY()
	bool bOcclusionCullingEnabled = false;

	/** True in every save that carries OcclusionMode. */
	UPROPERTY()
	bool bHasOcclusionMode = false;

	/** What hides a marker behind it. Only meaningful when bHasOcclusionMode. */
	UPROPERTY()
	EMarkerOcclusionMode OcclusionMode = EMarkerOcclusionMode::All;

	/** The occlusion mode this save stands for, old or new format. */
	EMarkerOcclusionMode ResolveOcclusionMode() const
	{
		if (bHasOcclusionMode) { return OcclusionMode; }
		return bOcclusionCullingEnabled ? EMarkerOcclusionMode::All : EMarkerOcclusionMode::None;
	}

	/** Hide twins' geospatial property shapes. */
	UPROPERTY()
	bool bHideGeospatial = false;
};
