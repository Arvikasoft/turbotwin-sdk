// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Components/Geospatial/GeoVisualActor.h"
#include "ModuleBindings/Types/TTcGeoPositionType.g.h"
#include "GeoPolygonVisualActor.generated.h"

class AGeoLineStringVisualActor;

/**
 * @brief Visualizes GeoPolygon / GeoMultiPolygon properties as outlines.
 *
 * Every ring (holes included) is drawn as a closed line, one AGeoLineStringVisualActor
 * each, with no fill: the same look as the web viewer. Colour, dim, highlight,
 * depth test and visibility set on this actor are passed on to the ring lines.
 */
UCLASS()
class TURBOTWIN_API AGeoPolygonVisualActor : public AGeoVisualActor
{
	GENERATED_BODY()

public:
	virtual void SetHighlight(bool bEnable, const FLinearColor& HighlightColor = FLinearColor::White, float PulseAlpha = 1.0f) override;
	virtual void SetDimmed(bool bDim) override;
	virtual void SetDepthTested(bool bInDepthTested) override;
	virtual void SetActorHiddenInGame(bool bNewHidden) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Centroid of the first polygon's exterior ring. */
	virtual FVector GetLabelAnchor() const override;

protected:
	virtual void BuildVisualization(const FTTcGeospatialValueType& Value) override;
	virtual void ClearVisualization() override;
	virtual void ApplyVisualizationColor() override;

private:
	/** Spawn the line actor for one ring, closing it when the data does not. */
	void AddRing(const TArray<FTTcGeoPositionType>& Positions);

	/** One line actor per ring. */
	UPROPERTY()
	TArray<TObjectPtr<AGeoLineStringVisualActor>> RingActors;

	FVector LabelAnchor = FVector::ZeroVector;
	bool bDepthTested = false;
};
