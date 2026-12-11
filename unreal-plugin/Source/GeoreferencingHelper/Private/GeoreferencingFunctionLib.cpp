// Copyright 2026 Arvikasoft.

#include "GeoreferencingFunctionLib.h"
#include "GeoidTilesetShiftSubsystem.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/DeveloperSettings.h"
#include "Handlers/LogHandler.h"

#if CESIUM_INSTALLED
#include "CesiumGeoreference.h"
#include "Cesium3DTileset.h"
#include "CesiumRasterOverlay.h"
#include "CesiumPolygonRasterOverlay.h"
#include "CesiumUrlTemplateRasterOverlay.h"
#include "CesiumCreditSystem.h"
#include <CesiumUtility/CreditSystem.h>
#include "CesiumCartographicPolygon.h"
#include "EngineUtils.h"
#endif

DEFINE_LOG_CATEGORY_STATIC(LogGeoreferencing, Log, All);

namespace
{
	/**
	 * @brief Helper to get EGeoreferencingMode from TurboTwinSettings without compile-time dependency.
	 * Uses UObject reflection to dynamically access the GeoreferencingMode property.
	 * @return The configured georeferencing mode, or AutoDetect if settings not found.
	 */
	EGeoreferencingMode GetGeoreferencingModeFromSettings()
	{
		// Find the UTurboTwinSettings CDO using reflection
		static UClass* SettingsClass = nullptr;
		static FProperty* ModeProperty = nullptr;
		static bool bCachedLookup = false;

		if (!bCachedLookup)
		{
			bCachedLookup = true;
			SettingsClass = FindObject<UClass>(nullptr, TEXT("/Script/TurboTwin.TurboTwinSettings"));
			if (SettingsClass)
			{
				ModeProperty = SettingsClass->FindPropertyByName(TEXT("GeoreferencingMode"));
			}
		}

		if (SettingsClass && ModeProperty)
		{
			const UObject* CDO = SettingsClass->GetDefaultObject();
			if (CDO)
			{
				uint8 ModeValue = 0;
				ModeProperty->GetValue_InContainer(CDO, &ModeValue);
				return static_cast<EGeoreferencingMode>(ModeValue);
			}
		}

		// Default to AutoDetect if settings not found
		return EGeoreferencingMode::AutoDetect;
	}

	/**
	 * @brief Read UTurboTwinSettings::EffectiveSceneYawOffsetDegrees via reflection
	 * (avoids a circular module dependency — mirrors GetGeoreferencingModeFromSettings
	 * above). The Effective variant is the ini value overlaid with the project's
	 * ue_project_config row from SpacetimeDB when set there.
	 * @return the effective per-project scene-yaw correction in degrees, or 0.
	 */
	double GetSceneYawOffsetFromSettings()
	{
		static UClass* SettingsClass = nullptr;
		static FProperty* YawProperty = nullptr;
		static bool bCachedLookup = false;

		if (!bCachedLookup)
		{
			bCachedLookup = true;
			SettingsClass = FindObject<UClass>(nullptr, TEXT("/Script/TurboTwin.TurboTwinSettings"));
			if (SettingsClass)
			{
				YawProperty = SettingsClass->FindPropertyByName(TEXT("EffectiveSceneYawOffsetDegrees"));
			}
		}

		if (SettingsClass && YawProperty)
		{
			const UObject* CDO = SettingsClass->GetDefaultObject();
			if (CDO)
			{
				double Value = 0.0;
				YawProperty->GetValue_InContainer(CDO, &Value);
				return Value;
			}
		}

		return 0.0;
	}

	// NOTE: the scene-yaw is deliberately applied to ORIENTATIONS ONLY, never to
	// positions. The correction exists because a cooked pak's mesh is authored in
	// East-South-Up (UE X = USD x = East, UE Y = USD z = South, UE Z = USD y = Up —
	// which is Cesium's own frame), while GeoOrientationToUnreal applies
	// `ESU yaw = Heading - 90`; the offset cancels that spin. Twin POSITIONS come
	// from lat/lon and are already correct, so rotating them about the georeference
	// origin is wrong: it is a no-op only for twins pinned exactly at that origin,
	// and it displaces every twin with a distinct geolocation by up to 1.41x its
	// distance from it (a site twin observed ~1.1 km out was thrown ~1.5 km). It
	// also broke GeoToUnreal/UnrealToGeo round-tripping, since UnrealToGeo never
	// applied the inverse.

	/** @brief Compose the project scene-yaw onto an engine rotation (yaw about up/Z). */
	FRotator ApplyProjectSceneYawRot(const FRotator& Rotation)
	{
		const double Yaw = GetSceneYawOffsetFromSettings();
		return FMath::IsNearlyZero(Yaw) ? Rotation : (FRotator(0.0, Yaw, 0.0).Quaternion() * Rotation.Quaternion()).Rotator();
	}
}

namespace GeoreferencingHelper
{
    extern bool IsCesiumEnabled;
}

//~ Begin Private Helpers

EGeoreferencingMode UCoordinateConversionLibrary::ResolveGeorefProvider(
    const UObject* WorldContextObject,
    AGeoReferencingSystem*& OutGeoRefSystem,
    bool& OutCesiumAvailable)
{
    OutGeoRefSystem = nullptr;
    OutCesiumAvailable = false;

    if (!WorldContextObject)
    {
        return EGeoreferencingMode::AutoDetect;
    }

    UWorld* World = WorldContextObject->GetWorld();
    if (!World)
    {
        return EGeoreferencingMode::AutoDetect;
    }

    // Get settings via dynamic lookup to avoid circular module dependency
    EGeoreferencingMode Mode = GetGeoreferencingModeFromSettings();

    // Find GeoReferencingSystem actor
    // NOTE: Use GetActorOfClass instead of GetGeoReferencingSystem to avoid Unreal's internal error logging
    OutGeoRefSystem = Cast<AGeoReferencingSystem>(
        UGameplayStatics::GetActorOfClass(static_cast<const UObject*>(World), AGeoReferencingSystem::StaticClass()));

    // Find Cesium actor (if available)
    // NOTE: GetCesiumGeoreference never auto-spawns (unlike Cesium's GetDefaultGeoreference)
#if CESIUM_INSTALLED
    OutCesiumAvailable = (GetCesiumGeoreference(World) != nullptr);
#endif

    // Warning: both present
    if (OutCesiumAvailable && OutGeoRefSystem)
    {
        const TCHAR* SelectedSystem = TEXT("Auto");
        switch (Mode)
        {
        case EGeoreferencingMode::UseCesium:
            SelectedSystem = TEXT("Cesium");
            break;
        case EGeoreferencingMode::UseGeoRefSystem:
            SelectedSystem = TEXT("GeoReferencingSystem");
            break;
        case EGeoreferencingMode::AutoDetect:
        default:
            SelectedSystem = TEXT("Cesium (auto)");
            break;
        }
        Handlers::LogHandler::AddMessageToLog((TEXT("Both Cesium and GeoReferencingSystem detected in scene.Using % s."), SelectedSystem), ELogMessageType::Warning);
    }

    // Validate based on mode
    switch (Mode)
    {
    case EGeoreferencingMode::UseCesium:
#if !CESIUM_INSTALLED
        UE_LOG(LogGeoreferencing, Error, TEXT("Cesium plugin is not installed. Change Georeferencing Mode in Project Settings or install Cesium."));
#else
        if (!GeoreferencingHelper::IsCesiumEnabled)
        {
            Handlers::LogHandler::AddMessageToLog(TEXT("Cesium runtime is not enabled."), ELogMessageType::Error);
            
        }
        else if (!OutCesiumAvailable)
        {
            Handlers::LogHandler::AddMessageToLog(TEXT("CesiumGeoreference actor not found.Please add one to your world to configure your geo referencing system in[TurboTwin project settings]."), ELogMessageType::Error);
        }
#endif
        break;

    case EGeoreferencingMode::UseGeoRefSystem:
        if (!OutGeoRefSystem)
        {
            Handlers::LogHandler::AddMessageToLog(TEXT("GeoReferencingSystem actor not found. Please add one to your world to configure your geo referencing system in [TurboTwin project settings]."), ELogMessageType::Error);
        }
        break;

    case EGeoreferencingMode::AutoDetect:
    default:
        if (!OutCesiumAvailable && !OutGeoRefSystem)
        {
            // Incase plugin is enabled but not compiled
            if (GeoreferencingHelper::IsCesiumEnabled)
            {
                Handlers::LogHandler::AddMessageToLog(TEXT("If you have enabled Cesium/Georef plugin in the project Please Compile from Source!"), ELogMessageType::Error);
            }
            else
            {
                Handlers::LogHandler::AddMessageToLog(TEXT("No georeferencing system available. Please add one to your world to configure your geo referencing system in [TurboTwin project settings]."), ELogMessageType::Error);
            }
        }
        break;
    }

    return Mode;
}

#if CESIUM_INSTALLED
namespace
{
    /** Tag of a tileset from SpawnLocalFrameTileset: an asset's tiles, never the world's ground. */
    const FName LocalFrameTilesetTag(TEXT("TurboTwin.LocalFrameTileset"));

    /** Tag of the private "true origin" georeference that those tilesets use. It is not the level's georeference. */
    const FName LocalFrameGeoreferenceTag(TEXT("TurboTwin.LocalFrameGeoreference"));

    /** First tag of a tileset from SyncWorldLayerTilesets. Its second tag is the layer id. */
    const FName WorldLayerTilesetTag(TEXT("TurboTwin.WorldLayerTileset"));

    /** Component tag of the overlay from SyncWorldLayerImagery. */
    const FName WorldLayerImageryTag(TEXT("TurboTwin.WorldLayerImagery"));

    /** A URL for the log: a provider key rides in the query string. */
    FString UrlForLog(const FString& Url)
    {
        int32 QueryAt = INDEX_NONE;
        return Url.FindChar(TEXT('?'), QueryAt) ? Url.Left(QueryAt) + TEXT("?...") : Url;
    }
}

ACesiumGeoreference* UCoordinateConversionLibrary::GetCesiumGeoreference(const UObject* WorldContextObject)
{
    if (!WorldContextObject || !GeoreferencingHelper::IsCesiumEnabled)
    {
        return nullptr;
    }
    // NOTE: An own search instead of GetDefaultGeoreference to avoid auto-spawning
    UWorld* World = WorldContextObject->GetWorld();
    if (!World)
    {
        return nullptr;
    }
    // The private georeference of the local-frame tilesets is skipped: it places nothing on the
    // globe. Without the skip, a level that has only Epic's geo-referencing system would switch
    // to the Cesium provider, with a true-origin georeference, when the first asset tileset
    // spawns, and every twin would move.
    for (TActorIterator<ACesiumGeoreference> It(World); It; ++It)
    {
        if (!It->ActorHasTag(LocalFrameGeoreferenceTag))
        {
            return *It;
        }
    }
    return nullptr;
}
#endif

//~ End Private Helpers

//~ Begin Core Coordinate Conversion API

FVector UCoordinateConversionLibrary::GeoToUnreal(
    const UObject* WorldContextObject,
    const FGeographicCoordinates& Coordinates)
{
    AGeoReferencingSystem* GeoRefSystem = nullptr;
    bool bCesiumAvailable = false;
    EGeoreferencingMode Mode = ResolveGeorefProvider(WorldContextObject, GeoRefSystem, bCesiumAvailable);

    FVector Result = FVector::ZeroVector;

    switch (Mode)
    {
    case EGeoreferencingMode::UseCesium:
#if CESIUM_INSTALLED
        if (bCesiumAvailable)
        {
            ACesiumGeoreference* CesiumGeoRef = GetCesiumGeoreference(WorldContextObject);
            if (CesiumGeoRef)
            {
                FVector LocalPos = CesiumGeoRef->TransformLongitudeLatitudeHeightPositionToUnreal(
                    FVector(Coordinates.Longitude, Coordinates.Latitude, Coordinates.Altitude));
                Result = CesiumGeoRef->GetActorTransform().TransformPosition(LocalPos);
            }
        }
#endif
        break;

    case EGeoreferencingMode::UseGeoRefSystem:
        if (GeoRefSystem)
        {
            GeoRefSystem->GeographicToEngine(Coordinates, Result);
        }
        break;

    case EGeoreferencingMode::AutoDetect:
    default:
        // Try Cesium first, then GeoRefSystem
#if CESIUM_INSTALLED
        if (bCesiumAvailable)
        {
            ACesiumGeoreference* CesiumGeoRef = GetCesiumGeoreference(WorldContextObject);
            if (CesiumGeoRef)
            {
                FVector LocalPos = CesiumGeoRef->TransformLongitudeLatitudeHeightPositionToUnreal(
                    FVector(Coordinates.Longitude, Coordinates.Latitude, Coordinates.Altitude));
                return CesiumGeoRef->GetActorTransform().TransformPosition(LocalPos);
            }
        }
#endif
        if (GeoRefSystem)
        {
            GeoRefSystem->GeographicToEngine(Coordinates, Result);
        }
        break;
    }

    // No scene-yaw here: UTurboTwinSettings::EffectiveSceneYawOffsetDegrees is an ORIENTATION
    // correction only (see the note above ApplyProjectSceneYawRot). Positions derived
    // from lat/lon are already in the correct frame.
    return Result;
}

FRotator UCoordinateConversionLibrary::GeoOrientationToUnreal(
    const UObject* WorldContextObject,
    const FGeographicCoordinates& Coordinates,
    float Heading, float Pitch, float Roll)
{
    AGeoReferencingSystem* GeoRefSystem = nullptr;
    bool bCesiumAvailable = false;
    EGeoreferencingMode Mode = ResolveGeorefProvider(WorldContextObject, GeoRefSystem, bCesiumAvailable);

    // Helper lambda: convert heading/pitch/roll to Unreal rotator using ENU vectors in engine space
    auto ConvertViaENU = [&](const FVector& East, const FVector& North, const FVector& Up) -> FRotator
    {
        // Heading: degrees clockwise from North.  0=N, 90=E, 180=S, 270=W
        const float HeadingRad = FMath::DegreesToRadians(Heading);
        const FVector Forward = North * FMath::Cos(HeadingRad) + East * FMath::Sin(HeadingRad);

        // Build rotation from forward + up (pitch/roll are usually 0 for static twins)
        FRotator Result = FRotationMatrix::MakeFromXZ(Forward, Up).Rotator();

        // Apply pitch and roll as local-space adjustments
        if (!FMath::IsNearlyZero(Pitch) || !FMath::IsNearlyZero(Roll))
        {
            const FQuat BaseQuat = Result.Quaternion();
            const FRotator LocalPitchRoll(Pitch, 0.0f, Roll);
            const FQuat PitchRollQuat = LocalPitchRoll.Quaternion();
            Result = (BaseQuat * PitchRollQuat).Rotator();
        }

        return Result;
    };

    // Try Cesium first
#if CESIUM_INSTALLED
    if ((Mode == EGeoreferencingMode::UseCesium || Mode == EGeoreferencingMode::AutoDetect) && bCesiumAvailable)
    {
        ACesiumGeoreference* CesiumGeoRef = GetCesiumGeoreference(WorldContextObject);
        if (CesiumGeoRef)
        {
            // Get the Unreal local position (in CesiumGeoreference local space)
            FVector LocalPos = CesiumGeoRef->TransformLongitudeLatitudeHeightPositionToUnreal(
                FVector(Coordinates.Longitude, Coordinates.Latitude, Coordinates.Altitude));

            // Convert heading to East-South-Up rotator.
            // ESU: X=East, Y=South, Z=Up. FRotator Yaw 0 = +X (East).
            // Heading 0 (North) = facing -Y in ESU = Yaw -90
            // Formula: ESU_Yaw = Heading - 90
            FRotator ESURotator(Pitch, Heading - 90.0f, Roll);
            FRotator LocalRotator = CesiumGeoRef->TransformEastSouthUpRotatorToUnreal(ESURotator, LocalPos);

            // Transform from CesiumGeoreference local space to world space
            FQuat WorldQuat = CesiumGeoRef->GetActorTransform().GetRotation() * FQuat(LocalRotator);
            return ApplyProjectSceneYawRot(WorldQuat.Rotator());
        }
    }
#endif

    // GeoRefSystem path: use ENU vectors at the geographic location
    if ((Mode == EGeoreferencingMode::UseGeoRefSystem || Mode == EGeoreferencingMode::AutoDetect) && GeoRefSystem)
    {
        // Get engine-space position first
        FVector EnginePos;
        GeoRefSystem->GeographicToEngine(Coordinates, EnginePos);

        FVector East, North, Up;
        GeoRefSystem->GetENUVectorsAtEngineLocation(EnginePos, East, North, Up);
        return ApplyProjectSceneYawRot(ConvertViaENU(East, North, Up));
    }

    // Fallback: pass-through (assumes Unreal yaw ≈ heading, may be wrong)
    UE_LOG(LogGeoreferencing, Warning, TEXT("GeoOrientationToUnreal: No georeferencing system available, using raw heading as yaw"));
    return ApplyProjectSceneYawRot(FRotator(Pitch, Heading, Roll));
}

FGeographicCoordinates UCoordinateConversionLibrary::UnrealToGeo(
    const UObject* WorldContextObject,
    const FVector& UnrealPosition)
{
    AGeoReferencingSystem* GeoRefSystem = nullptr;
    bool bCesiumAvailable = false;
    EGeoreferencingMode Mode = ResolveGeorefProvider(WorldContextObject, GeoRefSystem, bCesiumAvailable);

    switch (Mode)
    {
    case EGeoreferencingMode::UseCesium:
#if CESIUM_INSTALLED
        if (bCesiumAvailable)
        {
            ACesiumGeoreference* CesiumGeoRef = GetCesiumGeoreference(WorldContextObject);
            if (CesiumGeoRef)
            {
                // Transform from world to local space first
                FVector LocalPos = CesiumGeoRef->GetActorTransform().InverseTransformPosition(UnrealPosition);
                FVector LLH = CesiumGeoRef->TransformUnrealPositionToLongitudeLatitudeHeight(LocalPos);
                return FGeographicCoordinates(LLH.X, LLH.Y, LLH.Z);
            }
        }
#endif
        return FGeographicCoordinates();

    case EGeoreferencingMode::UseGeoRefSystem:
        if (GeoRefSystem)
        {
            FGeographicCoordinates Result;
            GeoRefSystem->EngineToGeographic(UnrealPosition, Result);
            return Result;
        }
        return FGeographicCoordinates();

    case EGeoreferencingMode::AutoDetect:
    default:
        // Try Cesium first, then GeoRefSystem
#if CESIUM_INSTALLED
        if (bCesiumAvailable)
        {
            ACesiumGeoreference* CesiumGeoRef = GetCesiumGeoreference(WorldContextObject);
            if (CesiumGeoRef)
            {
                FVector LocalPos = CesiumGeoRef->GetActorTransform().InverseTransformPosition(UnrealPosition);
                FVector LLH = CesiumGeoRef->TransformUnrealPositionToLongitudeLatitudeHeight(LocalPos);
                return FGeographicCoordinates(LLH.X, LLH.Y, LLH.Z);
            }
        }
#endif
        if (GeoRefSystem)
        {
            FGeographicCoordinates Result;
            GeoRefSystem->EngineToGeographic(UnrealPosition, Result);
            return Result;
        }
        return FGeographicCoordinates();
    }
}

FVector UCoordinateConversionLibrary::ECEFToUnreal(
    const UObject* WorldContextObject,
    const FVector& ECEFPosition)
{
    AGeoReferencingSystem* GeoRefSystem = nullptr;
    bool bCesiumAvailable = false;
    EGeoreferencingMode Mode = ResolveGeorefProvider(WorldContextObject, GeoRefSystem, bCesiumAvailable);

    switch (Mode)
    {
    case EGeoreferencingMode::UseCesium:
#if CESIUM_INSTALLED
        if (bCesiumAvailable)
        {
            ACesiumGeoreference* CesiumGeoRef = GetCesiumGeoreference(WorldContextObject);
            if (CesiumGeoRef)
            {
                FVector LocalPos = CesiumGeoRef->TransformEarthCenteredEarthFixedPositionToUnreal(ECEFPosition);
                return CesiumGeoRef->GetActorTransform().TransformPosition(LocalPos);
            }
        }
#endif
        return FVector::ZeroVector;

    case EGeoreferencingMode::UseGeoRefSystem:
        if (GeoRefSystem)
        {
            FVector Result;
            GeoRefSystem->ECEFToEngine(ECEFPosition, Result);
            return Result;
        }
        return FVector::ZeroVector;

    case EGeoreferencingMode::AutoDetect:
    default:
#if CESIUM_INSTALLED
        if (bCesiumAvailable)
        {
            ACesiumGeoreference* CesiumGeoRef = GetCesiumGeoreference(WorldContextObject);
            if (CesiumGeoRef)
            {
                FVector LocalPos = CesiumGeoRef->TransformEarthCenteredEarthFixedPositionToUnreal(ECEFPosition);
                return CesiumGeoRef->GetActorTransform().TransformPosition(LocalPos);
            }
        }
#endif
        if (GeoRefSystem)
        {
            FVector Result;
            GeoRefSystem->ECEFToEngine(ECEFPosition, Result);
            return Result;
        }
        return FVector::ZeroVector;
    }
}

bool UCoordinateConversionLibrary::GetEarthCenter(const UObject* WorldContextObject, FVector& OutCenter)
{
    OutCenter = ECEFToUnreal(WorldContextObject, FVector::ZeroVector);
    if (!OutCenter.IsZero())
    {
        return true;
    }
    // (0,0,0) is either "no georeference" or a georeference whose origin is the Earth's
    // center. A point on the equator (WGS84 semi-major axis, metres) tells them apart: it
    // converts to zero only when nothing converts at all.
    return !ECEFToUnreal(WorldContextObject, FVector(6378137.0, 0.0, 0.0)).IsZero();
}

FVector UCoordinateConversionLibrary::UnrealToECEF(
    const UObject* WorldContextObject,
    const FVector& UnrealPosition)
{
    AGeoReferencingSystem* GeoRefSystem = nullptr;
    bool bCesiumAvailable = false;
    EGeoreferencingMode Mode = ResolveGeorefProvider(WorldContextObject, GeoRefSystem, bCesiumAvailable);

    switch (Mode)
    {
    case EGeoreferencingMode::UseCesium:
#if CESIUM_INSTALLED
        if (bCesiumAvailable)
        {
            ACesiumGeoreference* CesiumGeoRef = GetCesiumGeoreference(WorldContextObject);
            if (CesiumGeoRef)
            {
                FVector LocalPos = CesiumGeoRef->GetActorTransform().InverseTransformPosition(UnrealPosition);
                return CesiumGeoRef->TransformUnrealPositionToEarthCenteredEarthFixed(LocalPos);
            }
        }
#endif
        return FVector::ZeroVector;

    case EGeoreferencingMode::UseGeoRefSystem:
        if (GeoRefSystem)
        {
            FVector Result;
            GeoRefSystem->EngineToECEF(UnrealPosition, Result);
            return Result;
        }
        return FVector::ZeroVector;

    case EGeoreferencingMode::AutoDetect:
    default:
#if CESIUM_INSTALLED
        if (bCesiumAvailable)
        {
            ACesiumGeoreference* CesiumGeoRef = GetCesiumGeoreference(WorldContextObject);
            if (CesiumGeoRef)
            {
                FVector LocalPos = CesiumGeoRef->GetActorTransform().InverseTransformPosition(UnrealPosition);
                return CesiumGeoRef->TransformUnrealPositionToEarthCenteredEarthFixed(LocalPos);
            }
        }
#endif
        if (GeoRefSystem)
        {
            FVector Result;
            GeoRefSystem->EngineToECEF(UnrealPosition, Result);
            return Result;
        }
        return FVector::ZeroVector;
    }
}

//~ End Core Coordinate Conversion API

//~ Begin Geo-Referencing System Setup

bool UCoordinateConversionLibrary::SetupGeoReferencingOrigin(UWorld* World, double Latitude, double Longitude, double Altitude)
{
    if (!World)
    {
        UE_LOG(LogGeoreferencing, Error, TEXT("SetupGeoReferencingOrigin: World is null!"));
        return false;
    }

    // Find the GeoReferencingSystem actor in the scene
    AActor* GeoActorRef = UGameplayStatics::GetActorOfClass(static_cast<const UObject*>(World), AGeoReferencingSystem::StaticClass());
    AGeoReferencingSystem* GeoRefSystem = Cast<AGeoReferencingSystem>(GeoActorRef);

    if (!GeoRefSystem)
    {
        UE_LOG(LogGeoreferencing, Warning, TEXT("SetupGeoReferencingOrigin: No GeoReferencingSystem actor found in scene!"));
        return false;
    }

    // Configure the geo-referencing system with standard settings
    GeoRefSystem->GeographicCRS = FString(TEXT("EPSG:4979"));
    GeoRefSystem->PlanetShape = EPlanetShape::RoundPlanet;
    GeoRefSystem->bOriginLocationInProjectedCRS = false;
    GeoRefSystem->bOriginAtPlanetCenter = false;
    GeoRefSystem->OriginLatitude = Latitude;
    GeoRefSystem->OriginLongitude = Longitude;
    GeoRefSystem->OriginAltitude = Altitude;
    GeoRefSystem->ApplySettings();

    UE_LOG(LogGeoreferencing, Log, TEXT("SetupGeoReferencingOrigin: Configured with Lat=%f, Long=%f, Alt=%f"),
        Latitude, Longitude, Altitude);

    return true;
}

bool UCoordinateConversionLibrary::SetupCesiumGeoreferenceOrigin(UWorld* World, double Latitude, double Longitude, double Altitude)
{
#if CESIUM_INSTALLED
    if (!World)
    {
        UE_LOG(LogGeoreferencing, Error, TEXT("SetupCesiumGeoreferenceOrigin: World is null!"));
        return false;
    }

    if (!GeoreferencingHelper::IsCesiumEnabled)
    {
        UE_LOG(LogGeoreferencing, Warning, TEXT("SetupCesiumGeoreferenceOrigin: Cesium is not enabled at runtime!"));
        return false;
    }

    // Find the CesiumGeoreference actor in the scene
    ACesiumGeoreference* CesiumGeoRef = GetCesiumGeoreference(World);

    if (!CesiumGeoRef)
    {
        UE_LOG(LogGeoreferencing, Warning, TEXT("SetupCesiumGeoreferenceOrigin: No CesiumGeoreference actor found in scene!"));
        return false;
    }

    // Configure the Cesium georeference origin
    CesiumGeoRef->SetOriginLatitude(Latitude);
    CesiumGeoRef->SetOriginLongitude(Longitude);
    CesiumGeoRef->SetOriginHeight(Altitude);

    UE_LOG(LogGeoreferencing, Log, TEXT("SetupCesiumGeoreferenceOrigin: Cesium configured with Lat=%f, Long=%f, Alt=%f"),
        Latitude, Longitude, Altitude);

    return true;
#else
    UE_LOG(LogGeoreferencing, Warning, TEXT("SetupCesiumGeoreferenceOrigin: Cesium is not installed in this build!"));
    return false;
#endif
}

bool UCoordinateConversionLibrary::SetupAllGeoReferencingOrigins(UWorld* World, double Latitude, double Longitude, double Altitude)
{
    // Setup the Unreal GeoReferencingSystem (required)
    bool bGeoRefSuccess = SetupGeoReferencingOrigin(World, Latitude, Longitude, Altitude);

    // Setup Cesium if available (optional)
    bool bCesiumSuccess = SetupCesiumGeoreferenceOrigin(World, Latitude, Longitude, Altitude);

    // A level with no georeference of either kind: every twin would land on the world origin.
    // Spawn the Unreal one so a level needs no setup. Game worlds only (the editor world would
    // get an unsaved actor in the user's level), and never next to a Cesium georeference,
    // which stays the only origin of a Cesium level.
    if (!bGeoRefSuccess && !bCesiumSuccess && World && World->IsGameWorld())
    {
        FActorSpawnParameters SpawnParams;
        SpawnParams.ObjectFlags |= RF_Transient;
        if (World->SpawnActor<AGeoReferencingSystem>(SpawnParams))
        {
            UE_LOG(LogGeoreferencing, Log, TEXT("SetupAllGeoReferencingOrigins: the level has no georeferencing actor, spawned a GeoReferencingSystem"));
            bGeoRefSuccess = SetupGeoReferencingOrigin(World, Latitude, Longitude, Altitude);
        }
    }

    if (bGeoRefSuccess && bCesiumSuccess)
    {
        UE_LOG(LogGeoreferencing, Log, TEXT("SetupAllGeoReferencingOrigins: Both GeoReferencingSystem and Cesium configured"));
    }
    else if (bCesiumSuccess)
    {
        UE_LOG(LogGeoreferencing, Log, TEXT("SetupAllGeoReferencingOrigins: Cesium configured (no GeoReferencingSystem actor in this scene)"));
    }
    else if (bGeoRefSuccess)
    {
        UE_LOG(LogGeoreferencing, Log, TEXT("SetupAllGeoReferencingOrigins: GeoReferencingSystem configured (Cesium not available)"));
    }

    // Either backend is a usable origin. Returning only bGeoRefSuccess meant a
    // Cesium-only scene (no GeoReferencingSystem actor in the level) reported
    // failure even though Cesium had just been configured correctly, which left
    // bGeoReferencingConfigured false and bDeferGeoRefToFirstTwin permanently
    // armed: every spawned twin then re-anchored the Cesium origin to its own
    // coordinates and converted to roughly world origin, so all static twins
    // piled up in one place (113 re-anchors in one editor session).
    return bGeoRefSuccess || bCesiumSuccess;
}

bool UCoordinateConversionLibrary::IsCesiumGeoReferencingAvailable()
{
#if CESIUM_INSTALLED
    return GeoreferencingHelper::IsCesiumEnabled;
#else
    return false;
#endif
}

AActor* UCoordinateConversionLibrary::FindGroundTileset(UObject* WorldContextObject, FName TilesetNameOrTag)
{
#if !CESIUM_INSTALLED
    (void)WorldContextObject; (void)TilesetNameOrTag;
    return nullptr;
#else
    if (!GeoreferencingHelper::IsCesiumEnabled)
    {
        return nullptr;
    }

    UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr;
    if (!World)
    {
        return nullptr;
    }

    ACesium3DTileset* FirstFound = nullptr;
    for (TActorIterator<ACesium3DTileset> It(World); It; ++It)
    {
        ACesium3DTileset* Tileset = *It;
        // A local-frame tileset draws one asset's tiles: it is never the world's ground.
        if (!IsValid(Tileset) || Tileset->ActorHasTag(LocalFrameTilesetTag))
        {
            continue;
        }
        if (!TilesetNameOrTag.IsNone() &&
            (Tileset->ActorHasTag(TilesetNameOrTag) || Tileset->GetFName() == TilesetNameOrTag))
        {
            return Tileset;
        }
        if (!FirstFound)
        {
            FirstFound = Tileset;
        }
    }

    // Asked for a specific one and did not get it: say so rather than silently
    // handing back a different tileset that happened to be first.
    if (!TilesetNameOrTag.IsNone())
    {
        UE_LOG(LogGeoreferencing, Warning,
            TEXT("FindGroundTileset: no tileset tagged or named '%s'; falling back to '%s'."),
            *TilesetNameOrTag.ToString(),
            FirstFound ? *FirstFound->GetName() : TEXT("<none in world>"));
    }
    return FirstFound;
#endif
}

#if CESIUM_INSTALLED
namespace
{
    /** Tier of the latest ApplyCesiumTier call, for tilesets spawned after it. */
    int32 GCesiumTierLevel = 2;

    void ApplyCesiumTierToTileset(ACesium3DTileset& Tileset, int32 Level, bool bLevelLoad)
    {
        static constexpr double ScreenSpaceError[] = { 48.0, 24.0, 16.0, 12.0 };
        static constexpr int64 CachedMegabytes[] = { 128, 256, 512, 1024 };
        static constexpr int32 SimultaneousLoads[] = { 8, 12, 20, 20 };

        // updateTilesetOptionsFromProperties copies all of these into the native options
        // on the next tick, without a reload.
        Tileset.SetMaximumScreenSpaceError(ScreenSpaceError[Level]);
        // Cesium budgets its cache per tileset, and there is one local-frame tileset
        // per tiled twin, so each gets a quarter of the tier value. Upgrade: one budget shared
        // by all local-frame tilesets.
        const int64 TierCachedBytes = CachedMegabytes[Level] * 1024 * 1024;
        Tileset.MaximumCachedBytes = Tileset.ActorHasTag(LocalFrameTilesetTag) ? TierCachedBytes / 4 : TierCachedBytes;
        // Every tile request of every local-frame tileset holds one of the engine's
        // HTTP request slots while it waits, so each gets a quarter of the tier value, at
        // least 2. Upgrade: one budget shared by all local-frame tilesets.
        Tileset.MaximumSimultaneousTileLoads = Tileset.ActorHasTag(LocalFrameTilesetTag) ? FMath::Max(SimultaneousLoads[Level] / 4, 2) : SimultaneousLoads[Level];
        Tileset.PreloadAncestors = Level >= 2;
        Tileset.PreloadSiblings = Level >= 2;

        if (bLevelLoad)
        {
            const int32 TextureSize = Level == 0 ? 1024 : 2048;
            TInlineComponentArray<UCesiumRasterOverlay*> Overlays(&Tileset);
            for (UCesiumRasterOverlay* Overlay : Overlays)
            {
                // The setter always calls Refresh() (remove and re-add), so skip an unchanged value.
                if (Overlay && Overlay->GetMaximumTextureSize() != TextureSize)
                {
                    Overlay->SetMaximumTextureSize(TextureSize);
                }
            }
        }
    }
}
#endif

void UCoordinateConversionLibrary::ApplyCesiumTier(UWorld* World, int32 Level, bool bLevelLoad)
{
#if !CESIUM_INSTALLED
    (void)World; (void)Level; (void)bLevelLoad;
#else
    if (!World || !GeoreferencingHelper::IsCesiumEnabled)
    {
        return;
    }

    GCesiumTierLevel = FMath::Clamp(Level, 0, 3);
    int32 Count = 0;
    for (TActorIterator<ACesium3DTileset> It(World); It; ++It)
    {
        ApplyCesiumTierToTileset(**It, GCesiumTierLevel, bLevelLoad);
        ++Count;
    }

    if (bLevelLoad)
    {
        // Tilesets spawned later (payload paks) have loaded no imagery yet, so they take
        // the overlay texture size as well. The handler dies with the world.
        World->AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateLambda([](AActor* Actor)
        {
            if (ACesium3DTileset* Tileset = Cast<ACesium3DTileset>(Actor))
            {
                ApplyCesiumTierToTileset(*Tileset, GCesiumTierLevel, true);
            }
        }));
    }

    UE_LOG(LogGeoreferencing, Log, TEXT("ApplyCesiumTier: level %d on %d tileset(s) in %s%s"),
        GCesiumTierLevel, Count, *World->GetName(), bLevelLoad ? TEXT(" (level load)") : TEXT(""));
#endif
}

int32 UCoordinateConversionLibrary::SetTerrainClipFootprints(UWorld* World, const TArray<TArray<FVector2D>>& Rings)
{
#if !CESIUM_INSTALLED
    (void)World; (void)Rings;
    return 0;
#else
    // Checked first because a polygon's globe anchor otherwise resolves the default
    // georeference, which SPAWNS one into a world that has none.
    if (!World || !GeoreferencingHelper::IsCesiumEnabled || !GetCesiumGeoreference(World))
    {
        return 0;
    }

    static const FName TerrainClipTag(TEXT("TurboTwin.TerrainClipFootprint"));

    TArray<ACesiumCartographicPolygon*> Previous;
    for (TActorIterator<ACesiumCartographicPolygon> It(World); It; ++It)
    {
        if (It->ActorHasTag(TerrainClipTag))
        {
            Previous.Add(*It);
        }
    }

    TArray<TSoftObjectPtr<ACesiumCartographicPolygon>> Polygons;
    for (const TArray<FVector2D>& Ring : Rings)
    {
        if (Ring.Num() < 3)
        {
            continue;
        }
        TArray<FVector> Points;
        Points.Reserve(Ring.Num());
        for (const FVector2D& LonLat : Ring)
        {
            Points.Emplace(LonLat.X, LonLat.Y, 0.0); // height is irrelevant: the cut is a lon/lat raster
        }

        FActorSpawnParameters Params;
        Params.ObjectFlags |= RF_Transient;
        ACesiumCartographicPolygon* Polygon = World->SpawnActor<ACesiumCartographicPolygon>(Params);
        if (!Polygon)
        {
            continue;
        }
        Polygon->Tags.Add(TerrainClipTag);
        Polygon->SetPolygonPoints(ECesiumCoordinateReferenceSystem::LongitudeLatitudeHeight, Points);
        Polygons.Emplace(Polygon);
    }

    int32 Overlays = 0;
    for (TActorIterator<ACesium3DTileset> It(World); It; ++It)
    {
        TInlineComponentArray<UCesiumPolygonRasterOverlay*> Candidates(*It);
        for (UCesiumPolygonRasterOverlay* Overlay : Candidates)
        {
            if (!Overlay || Overlay->InvertSelection || Overlay->MaterialLayerKey != TEXT("Clipping"))
            {
                continue;
            }
            Overlay->Polygons = Polygons;
            // Remove and re-add: the native overlay copied its polygons when it was
            // added. The tileset keeps its loaded tiles; only the clip raster is rebuilt.
            Overlay->Refresh();
            ++Overlays;
        }
    }

    // After the refresh, so no overlay still points at them.
    for (ACesiumCartographicPolygon* Old : Previous)
    {
        Old->Destroy();
    }

    if (Overlays == 0 && Polygons.Num() > 0)
    {
        UE_LOG(LogGeoreferencing, Warning,
            TEXT("SetTerrainClipFootprints: %d footprint(s) but no tileset in %s has a clipping overlay (Cesium Polygon Raster Overlay, layer 'Clipping') — nothing is cut."),
            Polygons.Num(), *World->GetName());
    }
    return Overlays;
#endif
}

#if CESIUM_INSTALLED
namespace
{
    /** Local-frame tilesets whose root failed to load. Game thread only. */
    TSet<TWeakObjectPtr<const AActor>> GFailedLocalFrameTilesets;

    /** True once the lambda below is bound to Cesium's load-failure delegate. */
    bool GLocalFrameLoadFailureBound = false;

    /**
     * @brief Record every local-frame tileset whose root fails to load, for GetTilesetLoadProgress.
     * Cesium broadcasts on the game thread, for a root that got a non-2xx answer or bad JSON.
     */
    void BindLocalFrameLoadFailure()
    {
        if (GLocalFrameLoadFailureBound)
        {
            return;
        }
        GLocalFrameLoadFailureBound = true;

        // Bound once and never unbound (process lifetime); it only touches the set
        // above, a global that lives as long as the process.
        OnCesium3DTilesetLoadFailure.AddLambda([](const FCesium3DTilesetLoadFailureDetails& Details)
        {
            const ACesium3DTileset* Failed = Details.Tileset.Get();
            if (!Failed || !Failed->ActorHasTag(LocalFrameTilesetTag))
            {
                return;
            }
            for (auto It = GFailedLocalFrameTilesets.CreateIterator(); It; ++It)
            {
                if (!It->IsValid())
                {
                    It.RemoveCurrent();
                }
            }
            GFailedLocalFrameTilesets.Add(TWeakObjectPtr<const AActor>(Failed));
        });
    }

    /**
     * @brief The world's private georeference for local-frame tilesets, spawned on first use.
     *
     * "True origin" makes tileset-to-Unreal a pure axis flip and scale with no translation, so a
     * tileset's actor transform is its whole placement. Cesium never picks this actor as its
     * default georeference: it carries neither the default tag nor the default name (Cesium 2.31.0
     * looks up by tag, then by name; its header also names "any in the persistent level", so
     * re-read GetDefaultGeoreference on a Cesium bump). One per
     * world; it dies with the world.
     */
    ACesiumGeoreference* FindOrSpawnLocalFrameGeoreference(UWorld* World)
    {
        for (TActorIterator<ACesiumGeoreference> It(World); It; ++It)
        {
            if (It->ActorHasTag(LocalFrameGeoreferenceTag))
            {
                return *It;
            }
        }

        FActorSpawnParameters Params;
        Params.ObjectFlags |= RF_Transient;
        Params.OverrideLevel = World->PersistentLevel;
        // Tagged before any spawn handler runs, so nothing takes it for the level's georeference.
        Params.CustomPreSpawnInitialization = [](AActor* Actor)
        {
            Actor->Tags.Add(LocalFrameGeoreferenceTag);
        };
        ACesiumGeoreference* Frame = World->SpawnActor<ACesiumGeoreference>(Params);
        if (!Frame)
        {
            return nullptr;
        }
        Frame->SetOriginPlacement(EOriginPlacement::TrueOrigin);
        return Frame;
    }
}
#endif

AActor* UCoordinateConversionLibrary::SpawnLocalFrameTileset(AActor* AttachParent, const FTransform& RelativeTransform, const FString& Url,
    const TMap<FString, FString>& RequestHeaders, FName CollisionProfile, ECollisionChannel BlockedChannel)
{
#if !CESIUM_INSTALLED
    (void)AttachParent; (void)RelativeTransform; (void)Url; (void)RequestHeaders; (void)CollisionProfile; (void)BlockedChannel;
    return nullptr;
#else
    UWorld* World = AttachParent ? AttachParent->GetWorld() : nullptr;
    if (!World || !GeoreferencingHelper::IsCesiumEnabled)
    {
        return nullptr;
    }

    // Before the spawn, so a missing georeference leaves no half-spawned actor behind.
    ACesiumGeoreference* Frame = FindOrSpawnLocalFrameGeoreference(World);
    if (!Frame)
    {
        return nullptr;
    }

    BindLocalFrameLoadFailure();

    FActorSpawnParameters Params;
    Params.Owner = AttachParent;
    Params.ObjectFlags |= RF_Transient; // the request headers sit in an editable property: never saved
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    Params.bDeferConstruction = true;
    // The georeference is set before the root gets its transform: that move makes the tileset
    // resolve its georeference, and with none set Cesium spawns its default one into the world.
    // The tag goes on here too, so every spawn handler already sees a local-frame tileset.
    // It is placed by its parent's transform, in the project's sea-level heights, so the
    // geoid shift (which moves world tilesets to the project datum) must leave it alone.
    Params.CustomPreSpawnInitialization = [Frame](AActor* Actor)
    {
        Actor->Tags.Add(LocalFrameTilesetTag);
        Actor->Tags.Add(UGeoidTilesetShiftSubsystem::ProjectDatumTag);
        CastChecked<ACesium3DTileset>(Actor)->SetGeoreference(Frame);
    };
    ACesium3DTileset* Tileset = World->SpawnActor<ACesium3DTileset>(ACesium3DTileset::StaticClass(), FTransform::Identity, Params);
    if (!Tileset)
    {
        return nullptr;
    }

    // Construction is deferred because it loads the tileset at once, from the default source.
    Tileset->SetTilesetSource(ETilesetSource::FromUrl);
    Tileset->SetUrl(Url);
    Tileset->SetRequestHeaders(RequestHeaders);
    Tileset->EnableFogCulling = false; // the camera is near the tileset frame's zero, not on a globe
    if (CollisionProfile.IsNone())
    {
        Tileset->BodyInstance.SetResponseToAllChannels(ECR_Ignore);
        Tileset->BodyInstance.SetResponseToChannel(ECC_Visibility, ECR_Block);
    }
    else
    {
        Tileset->BodyInstance.SetCollisionProfileName(CollisionProfile);
    }
    if (BlockedChannel != ECC_MAX)
    {
        Tileset->BodyInstance.SetResponseToChannel(BlockedChannel, ECR_Block);
    }
    Tileset->FinishSpawning(FTransform::Identity); // OnConstruction loads the tileset, now with the right source
    // The tier's spawn handler exists only where a tier was applied (never in the editor), so the
    // local-frame caps are set here too. With no tier applied the rest equals Cesium's defaults.
    ApplyCesiumTierToTileset(*Tileset, GCesiumTierLevel, /*bLevelLoad=*/false);
    // An unattached tileset would draw at the world origin, not in the parent's frame.
    if (!Tileset->AttachToActor(AttachParent, FAttachmentTransformRules::SnapToTargetNotIncludingScale))
    {
        UE_LOG(LogGeoreferencing, Warning, TEXT("SpawnLocalFrameTileset: could not attach the tileset to '%s'."), *AttachParent->GetName());
        Tileset->Destroy();
        return nullptr;
    }
    Tileset->SetActorRelativeTransform(RelativeTransform);
    return Tileset;
#endif
}

float UCoordinateConversionLibrary::GetTilesetLoadProgress(const AActor* Tileset)
{
#if !CESIUM_INSTALLED
    (void)Tileset;
    return -1.f;
#else
    if (!GeoreferencingHelper::IsCesiumEnabled)
    {
        return -1.f;
    }
    const ACesium3DTileset* CesiumTileset = Cast<const ACesium3DTileset>(Tileset);
    if (!CesiumTileset || GFailedLocalFrameTilesets.Contains(TWeakObjectPtr<const AActor>(Tileset)))
    {
        return -1.f;
    }
    return CesiumTileset->GetLoadProgress();
#endif
}

void UCoordinateConversionLibrary::SyncWorldLayerTilesets(UWorld* World, const TMap<FString, FString>& UrlByLayerId,
    const TMap<FString, TMap<FString, FString>>& HeadersByLayerId)
{
#if !CESIUM_INSTALLED
    (void)World; (void)UrlByLayerId; (void)HeadersByLayerId;
#else
    if (!World || !GeoreferencingHelper::IsCesiumEnabled)
    {
        return;
    }

    TMap<FString, FString> Missing = UrlByLayerId;
    TArray<ACesium3DTileset*> Stale;
    for (TActorIterator<ACesium3DTileset> It(World); It; ++It)
    {
        ACesium3DTileset* Tileset = *It;
        if (!IsValid(Tileset) || !Tileset->ActorHasTag(WorldLayerTilesetTag))
        {
            continue;
        }
        const FString LayerId = Tileset->Tags.Num() > 1 ? Tileset->Tags[1].ToString() : FString();
        const FString* WantedUrl = Missing.Find(LayerId);
        if (WantedUrl && *WantedUrl == Tileset->GetUrl())
        {
            Missing.Remove(LayerId);
        }
        else
        {
            Stale.Add(Tileset); // not wanted any more, or its URL changed (respawned below)
        }
    }
    for (ACesium3DTileset* Tileset : Stale)
    {
        UE_LOG(LogGeoreferencing, Log, TEXT("World layers: removing tileset '%s'."), *UrlForLog(Tileset->GetUrl()));
        Tileset->Destroy();
    }
    if (Missing.IsEmpty())
    {
        return;
    }

    // The level's own georeference only: with none set, Cesium spawns its default one into the world.
    ACesiumGeoreference* Georeference = GetCesiumGeoreference(World);
    if (!Georeference)
    {
        UE_LOG(LogGeoreferencing, Warning,
            TEXT("World layers: '%s' has no Cesium georeference, %d layer tileset(s) not shown."), *World->GetName(), Missing.Num());
        return;
    }

    for (const TPair<FString, FString>& Layer : Missing)
    {
        FActorSpawnParameters Params;
        Params.ObjectFlags |= RF_Transient; // follows the project's rows: never saved with a level
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        Params.bDeferConstruction = true; // construction loads the tileset at once, from the default source
        const FName LayerIdTag(*Layer.Key);
        Params.CustomPreSpawnInitialization = [Georeference, LayerIdTag](AActor* Actor)
        {
            Actor->Tags.Add(WorldLayerTilesetTag);
            Actor->Tags.Add(LayerIdTag);
            CastChecked<ACesium3DTileset>(Actor)->SetGeoreference(Georeference);
        };
        ACesium3DTileset* Tileset = World->SpawnActor<ACesium3DTileset>(ACesium3DTileset::StaticClass(), FTransform::Identity, Params);
        if (!Tileset)
        {
            continue;
        }
        Tileset->SetTilesetSource(ETilesetSource::FromUrl);
        Tileset->SetUrl(Layer.Value);
        if (const TMap<FString, FString>* Headers = HeadersByLayerId.Find(Layer.Key))
        {
            Tileset->SetRequestHeaders(*Headers);
        }
        Tileset->FinishSpawning(FTransform::Identity);
        ApplyCesiumTierToTileset(*Tileset, GCesiumTierLevel, /*bLevelLoad=*/false);
        UE_LOG(LogGeoreferencing, Log, TEXT("World layers: showing tileset '%s' (layer %s)."), *UrlForLog(Layer.Value), *Layer.Key);
    }
#endif
}

void UCoordinateConversionLibrary::SyncWorldLayerImagery(UWorld* World, const FString& XyzTemplateUrl, int32 MaxZoom)
{
#if !CESIUM_INSTALLED
    (void)World; (void)XyzTemplateUrl; (void)MaxZoom;
#else
    if (!World || !GeoreferencingHelper::IsCesiumEnabled)
    {
        return;
    }

    // Cesium counts {y} from the south, map tile services from the north.
    const FString TemplateUrl = XyzTemplateUrl.Replace(TEXT("{y}"), TEXT("{reverseY}"), ESearchCase::CaseSensitive);
    const int32 MaximumLevel = MaxZoom > 0 ? MaxZoom : GetDefault<UCesiumUrlTemplateRasterOverlay>()->MaximumLevel;

    ACesium3DTileset* Ground = nullptr;
    TArray<UCesiumUrlTemplateRasterOverlay*> Stale;
    bool bShown = false;
    for (TActorIterator<ACesium3DTileset> It(World); It; ++It)
    {
        ACesium3DTileset* Tileset = *It;
        if (!IsValid(Tileset))
        {
            continue;
        }
        const bool bGround = !Ground && !Tileset->ActorHasTag(LocalFrameTilesetTag) && !Tileset->ActorHasTag(WorldLayerTilesetTag);
        if (bGround)
        {
            Ground = Tileset;
        }
        TInlineComponentArray<UCesiumUrlTemplateRasterOverlay*> Overlays(Tileset);
        for (UCesiumUrlTemplateRasterOverlay* Overlay : Overlays)
        {
            if (!Overlay->ComponentHasTag(WorldLayerImageryTag))
            {
                continue;
            }
            if (bGround && !bShown && !TemplateUrl.IsEmpty() && Overlay->TemplateUrl == TemplateUrl && Overlay->MaximumLevel == MaximumLevel)
            {
                bShown = true;
            }
            else
            {
                Stale.Add(Overlay); // not wanted any more, changed (added again below), or on a tileset that is not the ground now
            }
        }
    }
    for (UCesiumUrlTemplateRasterOverlay* Overlay : Stale)
    {
        UE_LOG(LogGeoreferencing, Log, TEXT("World layers: removing imagery '%s'."), *UrlForLog(Overlay->TemplateUrl));
        if (AActor* Owner = Overlay->GetOwner())
        {
            Owner->RemoveInstanceComponent(Overlay);
        }
        Overlay->DestroyComponent(); // takes it off the tileset
    }
    if (bShown || TemplateUrl.IsEmpty())
    {
        return;
    }
    if (!Ground)
    {
        UE_LOG(LogGeoreferencing, Warning, TEXT("World layers: '%s' has no ground tileset, the imagery layer is not shown."), *World->GetName());
        return;
    }

    // The level's own overlays keep their material layer: take the first free one.
    TSet<FString> UsedKeys;
    TInlineComponentArray<UCesiumRasterOverlay*> GroundOverlays(Ground);
    for (const UCesiumRasterOverlay* Overlay : GroundOverlays)
    {
        if (!Stale.Contains(Overlay))
        {
            UsedKeys.Add(Overlay->MaterialLayerKey);
        }
    }
    FString LayerKey;
    for (const TCHAR* Candidate : { TEXT("Overlay0"), TEXT("Overlay1"), TEXT("Overlay2") })
    {
        if (!UsedKeys.Contains(Candidate))
        {
            LayerKey = Candidate;
            break;
        }
    }
    if (LayerKey.IsEmpty())
    {
        UE_LOG(LogGeoreferencing, Warning,
            TEXT("World layers: '%s' has no free overlay layer (Overlay0 to Overlay2), the imagery layer is not shown."), *Ground->GetActorNameOrLabel());
        return;
    }

    UCesiumUrlTemplateRasterOverlay* Overlay = NewObject<UCesiumUrlTemplateRasterOverlay>(Ground, NAME_None, RF_Transient); // never saved with a level
    Overlay->ComponentTags.Add(WorldLayerImageryTag);
    Overlay->MaterialLayerKey = LayerKey;
    Overlay->TemplateUrl = TemplateUrl;
    Overlay->MaximumLevel = MaximumLevel;
    Ground->AddInstanceComponent(Overlay);
    Overlay->RegisterComponent();
    Overlay->SetActive(true); // adds it to the tileset; a no-op when registering already did
    UE_LOG(LogGeoreferencing, Log, TEXT("World layers: showing imagery '%s' on '%s' (%s)."),
        *UrlForLog(TemplateUrl), *Ground->GetActorNameOrLabel(), *LayerKey);
#endif
}

void UCoordinateConversionLibrary::SyncWorldLayerCredits(UWorld* World, const TArray<FString>& Texts)
{
#if !CESIUM_INSTALLED
    (void)World; (void)Texts;
#else
    // The credits on screen now. Destroying the source takes its credits off the screen.
    struct FShown
    {
        TWeakObjectPtr<UWorld> World;
        TArray<FString> Texts;
        std::shared_ptr<CesiumUtility::CreditSystem> System;
        TUniquePtr<CesiumUtility::CreditSource> Source;
    };
    static FShown Shown;

    const bool bEnabled = World && GeoreferencingHelper::IsCesiumEnabled;
    const TArray<FString> Wanted = bEnabled ? Texts : TArray<FString>();
    if (Shown.Texts == Wanted && (Wanted.IsEmpty() || Shown.World == World))
    {
        return;
    }
    Shown.Source.Reset();
    Shown.System.reset();
    Shown.Texts.Reset();
    Shown.World = World;
    if (Wanted.IsEmpty())
    {
        return;
    }
    ACesiumCreditSystem* CreditSystem = ACesiumCreditSystem::GetDefaultCreditSystem(World);
    Shown.System = CreditSystem ? CreditSystem->GetExternalCreditSystem() : nullptr;
    if (!Shown.System)
    {
        UE_LOG(LogGeoreferencing, Warning, TEXT("World layers: '%s' has no Cesium credit system, %d attribution text(s) not shown."), *World->GetName(), Wanted.Num());
        return;
    }
    Shown.Source = MakeUnique<CesiumUtility::CreditSource>(Shown.System);
    for (const FString& Text : Wanted)
    {
        // A credit is HTML, the text is not.
        const FString Html = Text.Replace(TEXT("&"), TEXT("&amp;")).Replace(TEXT("<"), TEXT("&lt;")).Replace(TEXT(">"), TEXT("&gt;"));
        Shown.System->addCreditReference(Shown.System->createCredit(*Shown.Source, std::string(TCHAR_TO_UTF8(*Html)), /*showOnScreen=*/true));
    }
    Shown.Texts = Wanted;
    UE_LOG(LogGeoreferencing, Log, TEXT("World layers: showing %d attribution text(s)."), Wanted.Num());
#endif
}

//~ End Geo-Referencing System Setup

//~ Begin Helper Functions

FVector UCoordinateConversionLibrary::GeoToVector(const FGeographicCoordinates& GeoCoordinates)
{
    return FVector(GeoCoordinates.Longitude, GeoCoordinates.Latitude, GeoCoordinates.Altitude);
}

FGeographicCoordinates UCoordinateConversionLibrary::VectorToGeo(const FVector& Coordinates)
{
    return FGeographicCoordinates(Coordinates.X, Coordinates.Y, Coordinates.Z);
}

//~ End Helper Functions
