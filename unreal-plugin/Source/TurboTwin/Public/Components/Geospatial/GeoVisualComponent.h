// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ModuleBindings/Types/TTcGeospatialValueType.g.h"
#include "GeoVisualComponent.generated.h"

class AGeoVisualActor;

/**
 * @brief Manager component that handles geospatial visualization for a twin actor.
 *
 * Dynamically added to ATwinActor when the first geospatial property is received,
 * and builds each shape as soon as its value arrives (always-on, Bevy parity).
 * Selecting the twin re-tints its shapes with the model colour (the marker's
 * colour) and rebuilds them. Shapes are placed at the data's altitude (no terrain
 * snapping), so they also work for airborne paths.
 * UTurboTwinSubsystem's "Geospatial" marker setting hides them all.
 *
 * Manages a TMap of AGeoVisualActor subclass instances, one per property name.
 * Follows the same lazy-init pattern as UTwinVisualModelComponent.
 */
UCLASS(ClassGroup=(TurboTwin), meta=(BlueprintSpawnableComponent))
class TURBOTWIN_API UGeoVisualComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UGeoVisualComponent();

	/**
	 * Store a geospatial property value for deferred visualization.
	 * If visualizations are already built, updates immediately.
	 * @param PropertyName The name of the geospatial property
	 * @param Value The geospatial value to visualize
	 */
	void HandleGeospatialProperty(FName PropertyName, const FTTcGeospatialValueType& Value);

	/**
	 * Build visualization actors for all stored geospatial properties.
	 * Called when the twin is selected (CesiumGeoreference is ready by then).
	 * Safe to call multiple times — rebuilds if data changed, no-ops otherwise.
	 */
	void BuildVisualizations();

	/** Whether visualizations have been built at least once. */
	bool HasBuiltVisualizations() const { return bHasBuilt; }

	/** Get the map of spawned geo visualization actors (property name -> actor). */
	const TMap<FName, TObjectPtr<AGeoVisualActor>>& GetGeoActors() const { return GeoActors; }

	/** Remove the visualization for a specific property. */
	void RemoveVisualization(FName PropertyName);

	/** Remove all geospatial visualizations. */
	void RemoveAllVisualizations();

	/** Re-apply hidden state (hidden when the global geospatial toggle is off or the twin
	 *  is hidden) and whether shapes hide behind geometry (the marker occlusion setting). */
	void RefreshVisibility();

	/** Deprecated no-op: geo shapes never snap to terrain (they use the data's altitude).
	 *  Kept so existing consumers that set it still compile. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Geospatial",
		meta = (DeprecatedProperty, DeprecationMessage = "No-op: geo shapes no longer snap to terrain."))
	bool bSkipTerrainSnapping = false;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** Helper: get TwinId from owning ATwinActor. */
	FString GetOwnerTwinId() const;

	/** Spawn the appropriate AGeoVisualActor subclass for the given value type. */
	AGeoVisualActor* SpawnGeoActor(FName PropertyName, const FTTcGeospatialValueType& Value);

	/** The twin's model colour (FModelColor, same as its marker), if its DTMI is cached. */
	TOptional<FLinearColor> ResolveModelColor() const;

	/** Hidden when the global geospatial toggle is off or the owning twin is hidden. */
	bool ShouldHide() const;

	/** Shapes hide behind geometry when markers hide behind everything (EMarkerOcclusionMode::All). */
	bool ShouldDepthTest() const;

	/** Pending geospatial values (stored until BuildVisualizations is called). */
	TMap<FName, FTTcGeospatialValueType> PendingValues;

	/** Map of property name -> spawned geo visualization actor. */
	UPROPERTY()
	TMap<FName, TObjectPtr<AGeoVisualActor>> GeoActors;

	/** Whether BuildVisualizations has been called at least once. */
	bool bHasBuilt = false;
};
