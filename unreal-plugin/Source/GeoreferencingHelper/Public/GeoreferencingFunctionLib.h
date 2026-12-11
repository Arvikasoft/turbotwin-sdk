// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "GeoreferencingUtilLib.h"
#include "GeoReferencingSystem.h"
#include "GeographicCoordinates.h"
#include "Engine/EngineTypes.h"
#include "GeoreferencingFunctionLib.generated.h"

// Forward declarations
#if CESIUM_INSTALLED
class ACesiumGeoreference;
#endif

/**
 * @brief Library for geo-referencing coordinate conversions and system setup.
 * Handles both Unreal's native GeoReferencingSystem and Cesium (when available).
 *
 * The preferred API uses WorldContext-based functions that automatically route
 * to the correct georeferencing system based on project settings.
 */
UCLASS()
class GEOREFERENCINGHELPER_API UCoordinateConversionLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()

public:

    //~ Begin Core Coordinate Conversion API (Preferred)

    /**
     * @brief Convert geographic coordinates to Unreal world position.
     * Internally routes to Cesium or GeoReferencingSystem based on project settings.
     *
     * @param WorldContextObject Object used to get the world context.
     * @param Coordinates Geographic coordinates (Longitude, Latitude, Altitude).
     * @return Unreal world position, or FVector::ZeroVector if no georeferencing system available.
     */
    UFUNCTION(BlueprintPure, Category = "Coordinate Conversion",
              meta = (WorldContext = "WorldContextObject"))
    static FVector GeoToUnreal(const UObject* WorldContextObject,
                               const FGeographicCoordinates& Coordinates);

    /**
     * @brief Convert Unreal world position to geographic coordinates.
     * Internally routes to Cesium or GeoReferencingSystem based on project settings.
     *
     * @param WorldContextObject Object used to get the world context.
     * @param UnrealPosition Unreal world position.
     * @return Geographic coordinates, or default coordinates if no georeferencing system available.
     */
    UFUNCTION(BlueprintPure, Category = "Coordinate Conversion",
              meta = (WorldContext = "WorldContextObject"))
    static FGeographicCoordinates UnrealToGeo(const UObject* WorldContextObject,
                                               const FVector& UnrealPosition);

    /**
     * @brief Convert ECEF (Earth-Centered, Earth-Fixed) position to Unreal coordinates.
     * Internally routes to Cesium or GeoReferencingSystem based on project settings.
     *
     * @param WorldContextObject Object used to get the world context.
     * @param ECEFPosition ECEF position in meters.
     * @return Unreal world position, or FVector::ZeroVector if no georeferencing system available.
     */
    UFUNCTION(BlueprintPure, Category = "Coordinate Conversion",
              meta = (WorldContext = "WorldContextObject"))
    static FVector ECEFToUnreal(const UObject* WorldContextObject,
                                const FVector& ECEFPosition);

    /**
     * @brief The Earth's center (ECEF origin) in Unreal world space.
     * Unlike ECEFToUnreal's zero sentinel, this tells a georeference whose origin IS the
     * Earth's center (a true-origin Cesium georeference: the center is legitimately (0,0,0))
     * apart from no georeference at all.
     *
     * @param WorldContextObject Object used to get the world context.
     * @param OutCenter The Earth's center in Unreal world space.
     * @return False when the world has no georeference.
     */
    static bool GetEarthCenter(const UObject* WorldContextObject, FVector& OutCenter);

    /**
     * @brief Convert Unreal world position to ECEF (Earth-Centered, Earth-Fixed) coordinates.
     * Internally routes to Cesium or GeoReferencingSystem based on project settings.
     *
     * @param WorldContextObject Object used to get the world context.
     * @param UnrealPosition Unreal world position.
     * @return ECEF position in meters, or FVector::ZeroVector if no georeferencing system available.
     */
    UFUNCTION(BlueprintPure, Category = "Coordinate Conversion",
              meta = (WorldContext = "WorldContextObject"))
    static FVector UnrealToECEF(const UObject* WorldContextObject,
                                const FVector& UnrealPosition);

    /**
     * @brief Convert a geographic orientation (heading/pitch/roll) to an Unreal world rotator.
     *
     * Heading follows the CesiumJS convention: degrees clockwise from geographic north.
     * This function properly accounts for the relationship between the local ENU frame
     * at the given geographic position and the Unreal world coordinate system.
     *
     * @param WorldContextObject Object used to get the world context.
     * @param Coordinates Geographic coordinates where the orientation applies.
     * @param Heading Heading in degrees clockwise from north (0=North, 90=East, 180=South).
     * @param Pitch Pitch in degrees (positive = nose up).
     * @param Roll Roll in degrees (positive = right wing down).
     * @return Unreal world rotator, or FRotator(Pitch, Heading, Roll) as fallback.
     */
    UFUNCTION(BlueprintPure, Category = "Coordinate Conversion",
              meta = (WorldContext = "WorldContextObject"))
    static FRotator GeoOrientationToUnreal(const UObject* WorldContextObject,
                                            const FGeographicCoordinates& Coordinates,
                                            float Heading, float Pitch = 0.0f, float Roll = 0.0f);

    //~ End Core Coordinate Conversion API

    //~ Begin Geo-Referencing System Setup

    /**
     * Configures the GeoReferencingSystem actor in the scene with the specified origin coordinates.
     * Sets up the coordinate reference system (EPSG:4979), planet shape, and origin location.
     *
     * @param World The world context to find the GeoReferencingSystem actor.
     * @param Latitude Origin latitude in degrees.
     * @param Longitude Origin longitude in degrees.
     * @param Altitude Origin altitude in meters.
     * @return True if the GeoReferencingSystem was configured successfully; false otherwise.
     */
    UFUNCTION(BlueprintCallable, Category = "Geo-Referencing|Setup")
    static bool SetupGeoReferencingOrigin(UWorld* World, double Latitude, double Longitude, double Altitude);

    /**
     * Configures the CesiumGeoreference actor in the scene with the specified origin coordinates.
     * This function only works when Cesium is installed; otherwise returns false.
     *
     * @param World The world context to find the CesiumGeoreference actor.
     * @param Latitude Origin latitude in degrees.
     * @param Longitude Origin longitude in degrees.
     * @param Altitude Origin altitude in meters.
     * @return True if Cesium is installed and georeference was configured; false otherwise.
     */
    UFUNCTION(BlueprintCallable, Category = "Geo-Referencing|Setup")
    static bool SetupCesiumGeoreferenceOrigin(UWorld* World, double Latitude, double Longitude, double Altitude);

    /**
     * Configures both GeoReferencingSystem and CesiumGeoreference (if available) with the specified origin.
     * This is the recommended function to call for complete geo-referencing setup.
     *
     * @param World The world context to find the geo-referencing actors.
     * @param Latitude Origin latitude in degrees.
     * @param Longitude Origin longitude in degrees.
     * @param Altitude Origin altitude in meters.
     * @return True if at least GeoReferencingSystem was configured successfully.
     */
    UFUNCTION(BlueprintCallable, Category = "Geo-Referencing|Setup")
    static bool SetupAllGeoReferencingOrigins(UWorld* World, double Latitude, double Longitude, double Altitude);

    /**
     * Checks if Cesium geo-referencing is available in this build.
     * @return True if Cesium is installed and enabled; false otherwise.
     */
    UFUNCTION(BlueprintPure, Category = "Geo-Referencing|Setup")
    static bool IsCesiumGeoReferencingAvailable();

    /**
     * @brief Find the Cesium3DTileset acting as the world's ground.
     *
     * Exists because the tileset usually cannot be referenced from where it is
     * needed: UI widgets and runtime-spawned actors have no edit-time actor pin
     * anyone could fill in.
     *
     * Lives here rather than in the caller so that Cesium types stay inside
     * GeoreferencingHelper — a caller gets a plain AActor* and links no Cesium.
     *
     * @param WorldContextObject Any object in the target world.
     * @param TilesetNameOrTag   Matched against the actor's tags, then its name.
     *                           Pass None to accept the first tileset found —
     *                           correct when the level carries only world
     *                           terrain, wrong when it also carries building
     *                           tilesets that must not be treated as ground.
     *                           A tileset from SpawnLocalFrameTileset is never
     *                           returned.
     * @return                   The tileset actor, or null — including when this
     *                           build does not link Cesium at all.
     */
    UFUNCTION(BlueprintCallable, Category = "Geo-Referencing|Setup",
              meta = (WorldContext = "WorldContextObject"))
    static AActor* FindGroundTileset(UObject* WorldContextObject, FName TilesetNameOrTag);

    /**
     * @brief Apply a graphics tier (0 Low .. 3 Epic) to every Cesium3DTileset in the world.
     *
     * Sets screen-space error, cache bytes, simultaneous tile loads and preloading, which
     * the tileset reads on its next tick. Never touches a setter that rebuilds the tileset.
     * A tileset from SpawnLocalFrameTileset gets a quarter of the tier's cache bytes and of
     * its simultaneous tile loads (at least 2).
     * Lives here so Cesium types stay inside GeoreferencingHelper. No-op without Cesium.
     *
     * @param bLevelLoad True right after a world initialises: also sets each raster
     *                   overlay's MaximumTextureSize (its setter re-adds the overlay and
     *                   re-downloads the imagery, so never on a live change) and applies
     *                   the latest tier to tilesets spawned into this world later.
     */
    static void ApplyCesiumTier(UWorld* World, int32 Level, bool bLevelLoad);

    /**
     * @brief Cut exactly these footprints out of the world's Cesium tilesets.
     *
     * Spawns one CesiumCartographicPolygon per ring and makes them the WHOLE polygon
     * list of every tileset's clipping overlay (a UCesiumPolygonRasterOverlay on the
     * "Clipping" layer, not inverted), then refreshes it — the overlay reads its
     * polygons only when it is added. Whatever the level put in that list is dropped:
     * the caller owns the cut from the first call on. The polygons from the previous
     * call are destroyed. An empty array closes every hole.
     *
     * Overlays on other layers or inverted ones are another effect and left alone,
     * and the level must already have the clipping overlay: nothing is created.
     * Lives here so Cesium types stay inside GeoreferencingHelper. No-op without Cesium.
     *
     * @param Rings One exterior ring per polygon, WGS84 degrees: X = longitude,
     *              Y = latitude, not closed (no repeated first point).
     * @return      Number of clipping overlays updated; 0 when there is no Cesium
     *              georeference or no clipping overlay in the world.
     */
    static int32 SetTerrainClipFootprints(UWorld* World, const TArray<TArray<FVector2D>>& Rings);

    /**
     * @brief Spawn a Cesium3DTileset that streams Url and draws in the frame of AttachParent.
     *
     * Tileset metres (x east, y north, z up) land on the parent as Unreal (100x, -100y, 100z) cm,
     * then RelativeTransform. The tileset is not placed on the globe: it uses a private georeference
     * at "true origin", so its actor transform is its whole placement and it follows the parent.
     * Lives here so Cesium types stay inside GeoreferencingHelper.
     *
     * @param RequestHeaders   Sent with every request of the tileset.
     * @param CollisionProfile None = a click target only (every channel ignored, Visibility blocked).
     * @param BlockedChannel   Blocked on top of the profile; ECC_MAX = none.
     * @return The tileset actor, owned by the caller, who destroys it. Null without Cesium.
     */
    static AActor* SpawnLocalFrameTileset(AActor* AttachParent, const FTransform& RelativeTransform, const FString& Url,
        const TMap<FString, FString>& RequestHeaders, FName CollisionProfile = NAME_None, ECollisionChannel BlockedChannel = ECC_MAX);

    /**
     * @brief Makes the world's layer tilesets equal the wanted set: one from-URL Cesium
     *        tileset per entry, on the level's Cesium georeference.
     *
     * Spawns what is missing and destroys what is no longer wanted. A changed URL is a
     * destroy and a respawn. The actors carry the state (a tag and their URL), so a call
     * with the same map does nothing. Hand-placed tilesets of the level are never touched.
     * Does nothing without Cesium, and spawns nothing in a level without a Cesium georeference.
     *
     * @param UrlByLayerId     Layer id (any stable text, such as a selection id) to tileset.json URL.
     * @param HeadersByLayerId Request headers of the layers that need them, sent with every request of that tileset.
     */
    static void SyncWorldLayerTilesets(UWorld* World, const TMap<FString, FString>& UrlByLayerId,
        const TMap<FString, TMap<FString, FString>>& HeadersByLayerId = {});

    /**
     * @brief Drapes one imagery layer over the level's ground tileset, or removes it.
     *
     * The ground is the first Cesium tileset of the level that is neither a layer tileset
     * of SyncWorldLayerTilesets nor an asset's tileset. The imagery takes the first free
     * of the material layers Overlay0 to Overlay2, so a level's own overlay stays. A call
     * with the same values does nothing. Does nothing without Cesium.
     *
     * @param XyzTemplateUrl Tile URL with `{z}`, `{x}` and `{y}` (row 0 in the north, as map
     *                       tile services count). Empty removes the imagery.
     * @param MaxZoom        Deepest level the service has. 0 keeps Cesium's default.
     */
    static void SyncWorldLayerImagery(UWorld* World, const FString& XyzTemplateUrl, int32 MaxZoom);

    /**
     * @brief Shows these attribution texts on screen, next to the credits Cesium shows for
     *        its own tilesets (the level's default Cesium credit system).
     *
     * The texts replace those of the last call, in any world. A call with the same texts
     * does nothing, an empty list removes them. Does nothing without Cesium.
     *
     * @param Texts Plain text, one credit each.
     */
    static void SyncWorldLayerCredits(UWorld* World, const TArray<FString>& Texts);

    /**
     * @brief Load progress of a tileset from SpawnLocalFrameTileset.
     * @return 0..100: 0 until its root has loaded, 100 once nothing in the current view is still loading.
     *         -1 when its root failed to load, for any other actor, and without Cesium.
     */
    static float GetTilesetLoadProgress(const AActor* Tileset);

    //~ End Geo-Referencing System Setup

    //~ Begin Helper Functions

    /**
     * @brief Convert FGeographicCoordinates to FVector (Longitude, Latitude, Altitude).
     * @param GeoCoordinates Geographic coordinates to convert.
     * @return FVector with X=Longitude, Y=Latitude, Z=Altitude.
     */
    UFUNCTION(BlueprintPure, Category = "Coordinate Conversion")
    static FVector GeoToVector(const FGeographicCoordinates& GeoCoordinates);

    /**
     * @brief Convert FVector to FGeographicCoordinates.
     * @param Coordinates Vector with X=Longitude, Y=Latitude, Z=Altitude.
     * @return FGeographicCoordinates.
     */
    UFUNCTION(BlueprintPure, Category = "Coordinate Conversion")
    static FGeographicCoordinates VectorToGeo(const FVector& Coordinates);

    //~ End Helper Functions

private:

    /**
     * @brief Internal helper to resolve which georeferencing provider to use.
     * Validates settings and logs warnings/errors as appropriate.
     *
     * @param WorldContextObject Object used to get the world context.
     * @param OutGeoRefSystem Output: GeoReferencingSystem actor if found.
     * @param OutCesiumAvailable Output: True if Cesium is available and actor found.
     * @return The resolved georeferencing mode after validation.
     */
    static EGeoreferencingMode ResolveGeorefProvider(
        const UObject* WorldContextObject,
        AGeoReferencingSystem*& OutGeoRefSystem,
        bool& OutCesiumAvailable);

public:
#if CESIUM_INSTALLED
public:
    // Public: UGeoidTilesetShiftSubsystem resolves the level's georeference through it.
    /**
     * @brief Get the level's CesiumGeoreference actor. The private georeference of the
     * local-frame tilesets (SpawnLocalFrameTileset) is never returned.
     * @param WorldContextObject Object used to get the world context.
     * @return CesiumGeoreference actor or nullptr if not found.
     */
    static ACesiumGeoreference* GetCesiumGeoreference(const UObject* WorldContextObject);
#endif
};