// Copyright 2026 Arvikasoft.

#include "Components/Geospatial/GeoVisualActor.h"
#include "GeoreferencingFunctionLib.h"
#include "ProjectSettings/TurboTwinSettings.h"
#include "Engine/World.h"

AGeoVisualActor::AGeoVisualActor()
{
	PrimaryActorTick.bCanEverTick = false;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	RootComponent = SceneRoot;
}

void AGeoVisualActor::Initialize(const FString& InTwinId, FName InPropertyName)
{
	TwinId = InTwinId;
	PropertyName = InPropertyName;
}

void AGeoVisualActor::SetModelColor(const TOptional<FLinearColor>& Color)
{
	const UTurboTwinSettings* Settings = UTurboTwinSettings::Get();
	const FLinearColor Default = Settings ? Settings->GeoDefaultColor : GetClass()->GetDefaultObject<AGeoVisualActor>()->VisualizationColor;
	VisualizationColor = Color.IsSet() ? FLinearColor(Color->R, Color->G, Color->B, Default.A) : Default;
	ApplyVisualizationColor();
}

void AGeoVisualActor::SetDimmed(bool bDim)
{
	DimCount = FMath::Max(0, DimCount + (bDim ? 1 : -1));
	ApplyVisualizationColor();
}

void AGeoVisualActor::UpdateFromValue(const FTTcGeospatialValueType& Value)
{
	ClearVisualization();
	BuildVisualization(Value);
}

FVector AGeoVisualActor::ConvertPosition(const FTTcGeoPositionType& Position) const
{
	// No terrain snapping: shapes are not necessarily on the ground (e.g. approach
	// paths), so the data's altitude is used as-is. An altitude-less vertex sits half a
	// metre above the scene origin's altitude (the site ground), same as the Bevy client.
	// The project elevation offset is applied like it is for twins, so geo data from the
	// same survey lines up with them.
	const double Height = Position.Altitude.bHasValue
		? Position.Altitude.Value
		: UCoordinateConversionLibrary::UnrealToGeo(this, FVector::ZeroVector).Altitude + 0.5;

	FGeographicCoordinates GeoCoord;
	GeoCoord.Longitude = Position.Longitude;
	GeoCoord.Latitude = Position.Latitude;
	GeoCoord.Altitude = Height;
	return UCoordinateConversionLibrary::GeoToUnreal(this, GeoCoord);
}

void AGeoVisualActor::SetHighlight(bool bEnable, const FLinearColor& InHighlightColor, float PulseAlpha)
{
	// Base implementation — no-op. Subclasses override to modulate their materials.
	bIsHighlighted = bEnable;
	CurrentHighlightColor = InHighlightColor;
}
