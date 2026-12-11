// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ModuleBindings/Types/TTcGeoPositionType.g.h"
#include "ModuleBindings/Types/TTcGeospatialValueType.g.h"
#include "GeoVisualActor.generated.h"

/**
 * @brief Abstract base actor for geospatial shape visualization.
 *
 * Spawned and managed by UGeoVisualComponent. Each instance visualizes
 * one geospatial property (Point, LineString, Polygon, etc.).
 * Subclasses implement BuildVisualization() to create the appropriate
 * rendering primitives.
 *
 * Coordinate conversion uses UCoordinateConversionLibrary to transform
 * WGS84 (lon/lat/height) into Unreal world coordinates via the scene's
 * CesiumGeoreference.
 */
UCLASS(Abstract)
class TURBOTWIN_API AGeoVisualActor : public AActor
{
	GENERATED_BODY()

public:
	AGeoVisualActor();

	/**
	 * Initialize this actor with its owning twin and property context.
	 * @param InTwinId The twin this visualization belongs to
	 * @param InPropertyName The geospatial property name
	 */
	void Initialize(const FString& InTwinId, FName InPropertyName);

	/**
	 * Rebuild visualization from the given geospatial value.
	 * Base implementation clears existing primitives and recreates them; a subclass
	 * may override to update its primitives in place (see AGeoLineStringVisualActor).
	 * @param Value The geospatial value to visualize
	 */
	virtual void UpdateFromValue(const FTTcGeospatialValueType& Value);

	/** Get the property name this actor visualizes. */
	FName GetPropertyName() const { return PropertyName; }

	/** Get the twin ID this actor belongs to. */
	const FString& GetTwinId() const { return TwinId; }

	/**
	 * Set highlight state on this geo actor's visual primitives.
	 * Base implementation is a no-op — subclasses override to modulate materials.
	 * @param bEnable Whether to enable or disable the highlight
	 * @param HighlightColor The color to use for the highlight
	 * @param PulseAlpha Pulse intensity (0..1), modulated by the highlight subsystem
	 */
	virtual void SetHighlight(bool bEnable, const FLinearColor& HighlightColor = FLinearColor::White, float PulseAlpha = 1.0f);

	/** Whether this actor is currently highlighted. */
	bool IsHighlighted() const { return bIsHighlighted; }

	/**
	 * Dim this shape (another shape of the same twin is highlighted). Reference counted, so
	 * overlapping highlights each pass true once and false once. A highlighted shape ignores it.
	 */
	virtual void SetDimmed(bool bDim);

	/** Hide the shape behind geometry in front of it (true) or draw it on top (false).
	 *  Only lines (and polygon outlines) draw on top; points are always depth tested. */
	virtual void SetDepthTested(bool bInDepthTested) {}

	/** World point a highlight label is drawn at (line midpoint, polygon centroid, point centre). */
	virtual FVector GetLabelAnchor() const { return GetActorLocation(); }

	/** Size a highlighted shape is drawn at, relative to normal (line width, point radius). */
	static constexpr float HighlightEmphasisScale = 2.0f;

	/** Brightness / opacity of a dimmed shape, relative to normal. */
	static constexpr float DimmedFactor = 0.3f;

	/**
	 * Tint with the owning twin's model colour, or use the project's
	 * Geospatial > Geo Default Color when unset. Keeps the default alpha.
	 * Applies immediately to built primitives; no rebuild needed.
	 */
	void SetModelColor(const TOptional<FLinearColor>& Color);

	/** Current shape colour (the model colour, or the default). */
	const FLinearColor& GetVisualizationColor() const { return VisualizationColor; }

protected:
	/** Whether a highlight is currently active. */
	bool bIsHighlighted = false;

	/** Current highlight color (set by SetHighlight). */
	FLinearColor CurrentHighlightColor;

	/** Outstanding SetDimmed(true) calls. */
	int32 DimCount = 0;

	/** DimmedFactor while dimmed and not highlighted, else 1. Subclasses scale their normal look by it. */
	float GetDimFactor() const { return (DimCount > 0 && !bIsHighlighted) ? DimmedFactor : 1.0f; }

	/**
	 * Convert a GeoPosition (lon/lat/alt) to Unreal world coordinates.
	 * Uses CesiumGeoreference via UCoordinateConversionLibrary.
	 * @param Position The WGS84 position to convert
	 * @return Unreal world location
	 */
	FVector ConvertPosition(const FTTcGeoPositionType& Position) const;

	/**
	 * Subclass override: build the rendering primitives from the geospatial value.
	 * Called by UpdateFromValue() after clearing previous state.
	 * @param Value The geospatial value to visualize
	 */
	virtual void BuildVisualization(const FTTcGeospatialValueType& Value) PURE_VIRTUAL(AGeoVisualActor::BuildVisualization, );

	/** Subclass override: push VisualizationColor to already-built primitives. Must tolerate "not built". */
	virtual void ApplyVisualizationColor() {}

	/** Subclass override: clear all rendering primitives. */
	virtual void ClearVisualization() PURE_VIRTUAL(AGeoVisualActor::ClearVisualization, );

	/** Current visualization color. Set on spawn via SetModelColor (project Geospatial settings). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Geospatial")
	FLinearColor VisualizationColor = FLinearColor(0.0f, 0.6f, 1.0f, 0.5f);

	/** The twin ID this visualization belongs to. */
	UPROPERTY(VisibleAnywhere, Category = "Geospatial")
	FString TwinId;

	/** The property name being visualized. */
	UPROPERTY(VisibleAnywhere, Category = "Geospatial")
	FName PropertyName;

	/** Root scene component. */
	UPROPERTY(VisibleAnywhere, Category = "Geospatial")
	TObjectPtr<USceneComponent> SceneRoot;
};
