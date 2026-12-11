// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Components/Geospatial/GeoVisualActor.h"
#include "GeoPointVisualActor.generated.h"

class UStaticMeshComponent;
class UMaterialInstanceDynamic;

/**
 * @brief Visualizes GeoPoint geospatial properties as sphere markers.
 *
 * Spawns a small UStaticMeshComponent sphere at each point position
 * with a colored UMaterialInstanceDynamic.
 */
UCLASS()
class TURBOTWIN_API AGeoPointVisualActor : public AGeoVisualActor
{
	GENERATED_BODY()

public:
	AGeoPointVisualActor();

	/** Marker sphere radius in Unreal units. If <= 0, uses GeoPointRadius from project settings. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Geospatial|Point")
	float MarkerRadius = 0.0f;

	virtual void SetHighlight(bool bEnable, const FLinearColor& HighlightColor = FLinearColor::White, float PulseAlpha = 1.0f) override;

protected:
	virtual void BuildVisualization(const FTTcGeospatialValueType& Value) override;
	virtual void ClearVisualization() override;
	virtual void ApplyVisualizationColor() override;

private:
	/** Build a sphere marker at a single position. */
	void BuildPointMarker(const FTTcGeoPositionType& Position);

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> MarkerMeshes;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> MarkerMaterial;

	/** Marker scale at its normal radius; a highlight scales from it. */
	float BuiltMeshScale = 1.0f;
};
