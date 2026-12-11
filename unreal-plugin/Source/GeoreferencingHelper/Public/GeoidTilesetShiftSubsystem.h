// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "GeoidTilesetShiftSubsystem.generated.h"

/**
 * @brief Moves the world's Cesium tilesets so their ground meets sea-level heights.
 *
 * Project heights (the origin, twin rows, surfaces, orientation steps) are sea-level.
 * Cesium terrain and Google 3D Tiles are ellipsoidal: at a point their ground sits
 * N metres away from where a sea-level height puts it (N = the geoid undulation,
 * GeoreferencingHelper::GeoidUndulationMeters). This subsystem moves every
 * ACesium3DTileset by -N along the local up at the georeference origin, which is what
 * the web viewer does at its ECEF anchor. GeoToUnreal / UnrealToGeo stay untouched
 * and then speak the same heights as the web viewer.
 *
 * The shift is re-applied, always as an absolute value, when the world starts, when
 * the Cesium georeference changes (a project connect or switch sets its origin), and
 * when a tileset or a level is added.
 *
 * A Cesium API that reads heights straight from tile data (height sampling, globe
 * anchors) still returns ellipsoidal values, N away from everything else.
 *
 * A tileset tagged `TurboTwin.ProjectDatum` is left alone: it is already in
 * sea-level heights. Does nothing when Cesium is not compiled in or not enabled.
 */
UCLASS()
class GEOREFERENCINGHELPER_API UGeoidTilesetShiftSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/** Tag that exempts a tileset from the shift. */
	static const FName ProjectDatumTag;

	virtual void PostInitialize() override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	/** Recompute the shift from the georeference origin and apply it to every tileset. */
	void Refresh();

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	UFUNCTION()
	void HandleGeoreferenceUpdated();

	void HandleActorSpawned(AActor* Actor);
	void HandleLevelAdded(ULevel* Level, UWorld* World);

	/** The georeference whose update event is bound (an ACesiumGeoreference). */
	TWeakObjectPtr<AActor> BoundGeoreference;
	FDelegateHandle ActorSpawnedHandle;
	FDelegateHandle LevelAddedHandle;
};
