// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "ModuleBindings/Types/TmpHighlightStateType.g.h"
#include "TwinHighlightSubsystem.generated.h"

DECLARE_MULTICAST_DELEGATE_TwoParams(FOnHighlightEvent, int32 /*Handle*/, const FString& /*TwinId*/);

class ATwinActor;
class AGeoVisualActor;
class UDefaultIconWidget;
class UMeshComponent;
class UWidgetComponent;

/** @brief Visual rendering mode for a highlight (local only, not tied to DB schema). */
UENUM(BlueprintType)
enum class ETwinHighlightMode : uint8
{
	TwinMarker,  // Highlight marker icon + visual model mesh overlay
	Area,        // Highlight polygon geo actors on the twin
	Route,       // Highlight linestring geo actors on the twin
	Region,      // Highlight a sub-region (prim path) of ANOTHER twin's visual model
	Geo          // Highlight named geo properties of any geometry, label them, dim the twin's other geo
};

/** @brief Parameters for creating a highlight. */
USTRUCT(BlueprintType)
struct FHighlightParams
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highlight")
	FLinearColor Color = FLinearColor::Red;

	/** Duration in milliseconds (0 = indefinite). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highlight", meta = (ClampMin = "0"))
	int32 DurationMs = 5000;

	/** Whether the highlight should pulse. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highlight")
	bool bPulse = true;

	/** Pulse frequency in Hz. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highlight", meta = (ClampMin = "0.1", EditCondition = "bPulse"))
	float PulseFrequencyHz = 1.5f;

	/** Overlay intensity multiplier (higher = brighter overlay on meshes). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highlight", meta = (ClampMin = "0.0"))
	float Intensity = 2.0f;

	/** Overlay opacity multiplier (higher = more opaque overlay on meshes). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highlight", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Opacity = 0.5f;

	/** Fresnel power for edge glow effect (lower = wider glow, higher = tighter edge-only glow). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highlight", meta = (ClampMin = "0.1"))
	float FresnelPower = 3.0f;

	/** Whether route/area highlights should render through objects (depth test disabled). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highlight")
	bool bRenderThroughObjects = true;

	/** Optional message associated with the highlight. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highlight")
	FString Message;

	/**
	 * When true, this highlight is treated as a visual companion (e.g. the
	 * selection-driven auto-highlight) and will NOT fire OnHighlightCreated /
	 * OnHighlightCleared. Set this to avoid double-applying cascade rules when
	 * the same trigger twin will also fire a Select-trigger cascade through the
	 * tools subsystem's OnSelectionModified broadcast.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Highlight")
	bool bSuppressCascade = false;
};

/** @brief Tracking state for an active highlight (local only, not persisted). */
USTRUCT()
struct FActiveHighlight
{
	GENERATED_BODY()

	uint64 HighlightId = 0;
	FString ElementId;
	ETwinHighlightMode Mode = ETwinHighlightMode::TwinMarker;
	FHighlightParams Params;
	float StartTime = 0.0f;
	FTimerHandle ClearTimerHandle;
	TWeakObjectPtr<ATwinActor> CachedTwinActor;
	TArray<TWeakObjectPtr<AGeoVisualActor>> CachedGeoActors;
	/** Mesh components that had their CustomDepth stencil set for this highlight; tracked so we can clear on remove. */
	TArray<TWeakObjectPtr<UMeshComponent>> CachedHighlightedMeshes;
	/** Geo mode: property names to highlight (empty = every geo property of the twin). */
	TArray<FName> GeoPropertyNames;
	/** Geo mode: the twin's other geo actors, dimmed while this highlight lasts. */
	TArray<TWeakObjectPtr<AGeoVisualActor>> DimmedGeoActors;
	/** Geo mode: screen-space name labels, one per highlighted geo actor. */
	TArray<TWeakObjectPtr<UWidgetComponent>> GeoLabels;
};

/**
 * @brief World subsystem that manages visual highlighting of twins and their geo actors.
 *
 * Provides an API for highlighting twins (marker icon + mesh overlay), areas (polygon geo),
 * and routes (linestring geo). Supports synchronized pulsing and auto-clear via duration.
 * Can also process HighlightState rows from SpacetimeDB for future agent integration.
 */
UCLASS()
class TURBOTWIN_API UTwinHighlightSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	// USubsystem interface
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	// UTickableWorldSubsystem interface
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/**
	 * Point @p InOutMeshes at the mesh components @p VisualModelActor has now, and clear the
	 * highlight stencil on any that left. Re-run every tick, since a tileset streams tiles in and
	 * out and a visual model can reload while a highlight is active.
	 */
	static void RefreshHighlightedMeshes(const AActor& VisualModelActor, TArray<TWeakObjectPtr<UMeshComponent>>& InOutMeshes);

	/**
	 * Highlight a twin (marker icon + visual model mesh overlay).
	 * @param TwinId The twin to highlight
	 * @param Params Highlight parameters (color, duration, pulse, intensity, etc.)
	 * @return Handle ID for manual clear, or -1 on failure
	 */
	int32 HighlightTwin(const FString& TwinId, const FHighlightParams& Params = FHighlightParams());

	/**
	 * Highlight a sub-region of ANOTHER twin's cooked visual model. For
	 * location-less twins that are physically part of a larger model (mapped via
	 * UTurboTwinSettings::TwinVisualRegions, e.g. ISS modules inside the single
	 * ISS_stationary model). Resolves the model twin's visual model actor, selects
	 * the mesh components whose deepest matching region segment is this twin's, and
	 * applies the same pulse/stencil overlay as HighlightTwin.
	 * @param ComponentTwinId  The location-less twin (must have a TwinVisualRegions entry)
	 * @param Params           Highlight parameters (color, duration, pulse, etc.)
	 * @param OutRegionBounds  Optional: world-space bounds of the highlighted region (for camera framing)
	 * @return Handle ID for manual clear, or -1 on failure (no mapping / no model / no matching meshes)
	 */
	int32 HighlightTwinRegion(const FString& ComponentTwinId, const FHighlightParams& Params = FHighlightParams(), FBox* OutRegionBounds = nullptr);

	/**
	 * Highlight area(s) (polygon geo actors) on a twin.
	 * @param TwinId The twin whose polygon geo actors to highlight
	 * @param Params Highlight parameters (color, duration, pulse, intensity, etc.)
	 * @return Handle ID for manual clear, or -1 on failure
	 */
	int32 HighlightArea(const FString& TwinId, const FHighlightParams& Params = FHighlightParams());

	/**
	 * Highlight route(s) (linestring geo actors) on a twin.
	 * @param TwinId The twin whose linestring geo actors to highlight
	 * @param Params Highlight parameters (color, duration, pulse, intensity, etc.)
	 * @return Handle ID for manual clear, or -1 on failure
	 */
	int32 HighlightRoute(const FString& TwinId, const FHighlightParams& Params = FHighlightParams());

	/**
	 * Highlight a twin's geo properties, whatever their geometry (polygon, line string, point).
	 * Highlighted shapes are emphasised (thicker line, area outline, bigger point) and labelled
	 * with Params.Message, or the property's display name when the message is empty. The
	 * twin's other geo shapes dim while the highlight lasts. If the geo shapes are not built
	 * yet, the highlight waits for them (until its duration ends).
	 * @param TwinId The twin whose geo properties to highlight
	 * @param PropertyNames Geo property names to highlight; empty = all of the twin's geo properties
	 * @param Params Highlight parameters (color, duration, pulse, message, etc.)
	 * @return Handle ID for manual clear, or -1 if the twin is not in the scene
	 */
	int32 HighlightGeo(const FString& TwinId, const TArray<FString>& PropertyNames, const FHighlightParams& Params = FHighlightParams());

	/**
	 * Process a HighlightState row from SpacetimeDB (for future wiring).
	 * Parses Color string to FLinearColor, determines mode from ElementType,
	 * and calls the appropriate Highlight method.
	 * @param HighlightState The DB row to apply
	 * @return Handle ID for manual clear, or -1 on failure
	 */
	int32 ApplyHighlightFromDB(const FTmpHighlightStateType& HighlightState);

	/** Clear a specific highlight by handle. */
	void ClearHighlight(int32 HighlightHandle);

	/** Clear all active highlights. */
	void ClearAllHighlights();

	/** Check if a twin currently has any active highlight. */
	bool IsTwinHighlighted(const FString& TwinId) const;

	bool HasActiveHighlights() const { return ActiveHighlights.Num() > 0; }

	/** Fired after a new highlight is created. */
	FOnHighlightEvent OnHighlightCreated;

	/** Fired before a highlight is cleared. */
	FOnHighlightEvent OnHighlightCleared;

private:
	/** Create and register a highlight entry. Returns handle or -1. */
	int32 CreateHighlight(const FString& TwinId, ETwinHighlightMode Mode, const FHighlightParams& Params,
		const TArray<FName>& GeoPropertyNames = TArray<FName>());

	/** Resolve and cache the twin actor for a highlight entry. */
	bool ResolveTwinActor(FActiveHighlight& Highlight);

	/**
	 * Resolve the model mesh components belonging to a component twin's region,
	 * using deepest-segment matching over all configured TwinVisualRegions so
	 * nested modules don't over-select their children. Returns false if the twin
	 * has no mapping, the model twin/actor isn't found, or nothing matches.
	 */
	bool ResolveRegionMeshes(const FString& ComponentTwinId,
		TArray<TWeakObjectPtr<UMeshComponent>>& OutMeshes, FBox& OutWorldBounds) const;

	/**
	 * Resolve and cache geo actors matching the highlight mode.
	 * @param bAllowBuild Geo mode: build the twin's pending geo shapes when a requested one is missing
	 */
	void ResolveGeoActors(FActiveHighlight& Highlight, bool bAllowBuild = false);

	/** Geo mode, once its actors resolved: dim the twin's other geo actors and add the labels. */
	void BeginGeoHighlight(FActiveHighlight& Highlight);

	/** Apply the initial highlight visual to a freshly-created highlight. */
	void ApplyHighlightVisuals(FActiveHighlight& Highlight, float PulseAlpha);

	/** Apply twin marker highlight (icon widget + visual model overlay). */
	void ApplyTwinMarkerHighlight(FActiveHighlight& Highlight, float PulseAlpha);

	/**
	 * Push pulse params to the global PP_TwinHighlight material and write the given
	 * CustomDepth stencil value on the meshes. Used by the TwinMarker and Region
	 * paths. StencilValue carries bit 1 (highlight) and optionally bit 0 (selection
	 * outline) so a highlight on an already-selected twin keeps its outline.
	 */
	void PushHighlightToPostProcess(const FHighlightParams& Params,
		const TArray<TWeakObjectPtr<UMeshComponent>>& Meshes, float PulseAlpha, uint8 StencilValue);

	/** Remove highlight visuals and restore original state. */
	void RemoveHighlightVisuals(FActiveHighlight& Highlight);

	/** Schedule auto-clear timer for a highlight with a duration. */
	void ScheduleAutoClear(int32 Handle, float DurationSeconds);

	/** Get the icon widget from a twin actor (cast to UDefaultIconWidget). */
	UDefaultIconWidget* GetIconWidget(ATwinActor* TwinActor) const;

	/** Active highlights keyed by handle ID. */
	TMap<int32, FActiveHighlight> ActiveHighlights;

	/** Next available handle ID. */
	int32 NextHandle = 1;

	/** Accumulated time for shared pulse computation. */
	float AccumulatedTime = 0.0f;
};
