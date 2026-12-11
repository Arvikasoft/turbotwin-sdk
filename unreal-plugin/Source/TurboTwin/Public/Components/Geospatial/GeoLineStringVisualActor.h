// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Components/Geospatial/GeoVisualActor.h"
#include "GeoLineStringVisualActor.generated.h"

class USplineComponent;
class USplineMeshComponent;
class UMaterialInstanceDynamic;

/**
 * @brief Visualizes GeoLineString geospatial properties as spline mesh chains.
 *
 * Uses a USplineComponent to define the path and USplineMeshComponent segments
 * between consecutive points. An emissive material makes lines visible at distance.
 */
UCLASS()
class TURBOTWIN_API AGeoLineStringVisualActor : public AGeoVisualActor
{
	GENERATED_BODY()

public:
	AGeoLineStringVisualActor();

	/** Radius of the spline mesh tube in Unreal units. If <= 0, uses Geospatial > Line Radius (RouteHighlightThickness) from project settings. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Geospatial|LineString")
	float TubeRadius = 0.0f;

	virtual void SetHighlight(bool bEnable, const FLinearColor& HighlightColor = FLinearColor::White, float PulseAlpha = 1.0f) override;

	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Swap between the on-top line material and its depth-tested twin
	 *  (UTurboTwinSettings::GeoLineDepthTestedMaterial). */
	virtual void SetDepthTested(bool bInDepthTested) override;

	/** Brighten the line while the cursor is over it (marker-hover parity). */
	void SetHovered(bool bInHovered);

	/**
	 * Closest visible geo line under the cursor ray. Tested against the drawn path
	 * with a tolerance matching M_Cable's on-screen width (mesh radius + WPO
	 * widening), so no collision is needed and far lines stay pickable.
	 * @param OutRayDistance Distance from RayOrigin to the closest point (depth sort).
	 * @return The line, or nullptr if the ray passes no line.
	 */
	static AGeoLineStringVisualActor* FindHoveredLine(const UWorld* World, const FVector& RayOrigin,
		const FVector& RayDir, const FVector& CamLoc, float& OutRayDistance);

	/**
	 * The line string's original waypoints in world space -- one per source
	 * coordinate (the spline control points, not the subdivided render path).
	 * A closed line's first point comes again at the end, closing the loop.
	 * Handy for driving a camera flight (FlyAlongPath) along this twin's line.
	 */
	TArray<FVector> GetWaypointsWorld() const;

	/**
	 * In-place update: reconciles the existing spline-mesh segment pool instead of
	 * the base class's destroy-everything-then-rebuild, so a changed line string does
	 * not churn thousands of components. Falls back to the base reset on a type change.
	 */
	virtual void UpdateFromValue(const FTTcGeospatialValueType& Value) override;

	/** Midpoint along the drawn path. */
	virtual FVector GetLabelAnchor() const override;

	/**
	 * The spline tangent at each point: Catmull-Rom (half the vector between the
	 * neighbours, what ESplinePointType::Curve computes), shortened to the shorter
	 * of the two segments at the point. A short segment next to a long one, as in
	 * any thinned GIS line, then cannot overshoot and loop; evenly spaced points
	 * keep the Catmull-Rom curve. The 3D viewer and the web map smooth the same way.
	 * @param bClosed Wrap the neighbours, for a line that loops.
	 */
	static TArray<FVector> ClampedCurveTangents(const TArray<FVector>& Points, bool bClosed);

protected:
	virtual void BuildVisualization(const FTTcGeospatialValueType& Value) override;
	virtual void ClearVisualization() override;
	virtual void ApplyVisualizationColor() override;

private:
	/** Create LineMaterial from the material for the current bDepthTested and read its authored baselines. */
	void CreateLineMaterial();

	/** SetDepthTested state. Off = drawn on top of everything. */
	bool bDepthTested = false;

	/** Push Color/EmissiveStrength/ScreenScale for the current state (highlighted > normal/hovered, dimmed). */
	void RefreshLineParams();

	/** The line material's authored EmissiveStrength; highlight and hover scale it. */
	float DefaultEmissiveStrength = 1.0f;

	/** Last highlight pulse (0..1). */
	float HighlightPulse = 0.0f;

	/** Cursor is over the line (SetHovered). */
	bool bHovered = false;

	/** Drawn path in world space (segment endpoints), for FindHoveredLine. */
	TArray<FVector> PathPointsWS;

	/** Built tube radius and the material's ScreenScale, for the pick tolerance. */
	float BuiltRadius = 0.0f;
	float ScreenScale = 0.0f;

	/** Build spline mesh chain for a single line string. */
	void BuildLineString(const FTTcGeoLineStringType& LineString);

	UPROPERTY(VisibleAnywhere, Category = "Geospatial|LineString")
	TObjectPtr<USplineComponent> SplineComp;

	UPROPERTY()
	TArray<TObjectPtr<USplineMeshComponent>> SplineMeshSegments;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> LineMaterial;
};
