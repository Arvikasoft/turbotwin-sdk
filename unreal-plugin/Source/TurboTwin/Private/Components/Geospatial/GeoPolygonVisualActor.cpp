// Copyright 2026 Arvikasoft.

#include "Components/Geospatial/GeoPolygonVisualActor.h"
#include "Components/Geospatial/GeoLineStringVisualActor.h"
#include "Engine/World.h"
#include "ModuleBindings/Types/TTcGeoLineStringType.g.h"
#include "ModuleBindings/Types/TTcGeoMultiPolygonType.g.h"

void AGeoPolygonVisualActor::BuildVisualization(const FTTcGeospatialValueType& Value)
{
	// The variant getters return by value.
	TArray<FTTcGeoPolygonType> Polygons;
	if (Value.IsPolygon())
	{
		Polygons.Add(Value.GetAsPolygon());
	}
	else if (Value.IsMultiPolygon())
	{
		Polygons = Value.GetAsMultiPolygon().Polygons;
	}

	bool bHaveAnchor = false;
	for (const FTTcGeoPolygonType& Polygon : Polygons)
	{
		for (const auto& Ring : Polygon.Rings)
		{
			if (Ring.Positions.Num() < 3)
			{
				UE_LOG(LogTemp, Warning, TEXT("[GeoPolygon %s:%s] Skipping a ring with fewer than 3 positions"),
					*TwinId, *PropertyName.ToString());
				continue;
			}
			if (!bHaveAnchor)
			{
				// Label at the first exterior ring's centroid (the web viewer's spot).
				FVector Sum = FVector::ZeroVector;
				for (const FTTcGeoPositionType& Pos : Ring.Positions)
				{
					Sum += ConvertPosition(Pos);
				}
				LabelAnchor = Sum / Ring.Positions.Num();
				bHaveAnchor = true;
			}
			AddRing(Ring.Positions);
		}
	}
}

void AGeoPolygonVisualActor::AddRing(const TArray<FTTcGeoPositionType>& Positions)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// GeoJSON rings repeat the first position at the end; close the ring when the data does not.
	FTTcGeoLineStringType Line;
	Line.Coordinates = Positions;
	const FTTcGeoPositionType& First = Positions[0];
	const FTTcGeoPositionType& Last = Positions.Last();
	if (First.Latitude != Last.Latitude || First.Longitude != Last.Longitude)
	{
		Line.Coordinates.Add(First);
	}

	FActorSpawnParameters SpawnParams;
	// Same owner as this polygon (the twin), so hovering or clicking the outline picks the twin.
	SpawnParams.Owner = GetOwner();
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AGeoLineStringVisualActor* RingActor = World->SpawnActor<AGeoLineStringVisualActor>(
		AGeoLineStringVisualActor::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, SpawnParams);
	if (!RingActor)
	{
		return;
	}
	RingActor->Initialize(TwinId, PropertyName);
	RingActor->SetDepthTested(bDepthTested);
	RingActor->SetModelColor(TOptional<FLinearColor>(VisualizationColor));
	RingActor->UpdateFromValue(FTTcGeospatialValueType::LineString(Line));
	for (int32 i = 0; i < DimCount; ++i)
	{
		RingActor->SetDimmed(true);
	}
	if (bIsHighlighted)
	{
		RingActor->SetHighlight(true, CurrentHighlightColor);
	}
	RingActor->SetActorHiddenInGame(IsHidden());
	RingActors.Add(RingActor);
}

void AGeoPolygonVisualActor::ClearVisualization()
{
	for (AGeoLineStringVisualActor* RingActor : RingActors)
	{
		if (IsValid(RingActor))
		{
			RingActor->Destroy();
		}
	}
	RingActors.Empty();
	LabelAnchor = FVector::ZeroVector;
}

void AGeoPolygonVisualActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ClearVisualization();
	Super::EndPlay(EndPlayReason);
}

FVector AGeoPolygonVisualActor::GetLabelAnchor() const
{
	return RingActors.Num() > 0 ? LabelAnchor : Super::GetLabelAnchor();
}

void AGeoPolygonVisualActor::ApplyVisualizationColor()
{
	for (AGeoLineStringVisualActor* RingActor : RingActors)
	{
		if (IsValid(RingActor))
		{
			RingActor->SetModelColor(TOptional<FLinearColor>(VisualizationColor));
		}
	}
}

void AGeoPolygonVisualActor::SetDimmed(bool bDim)
{
	Super::SetDimmed(bDim);
	for (AGeoLineStringVisualActor* RingActor : RingActors)
	{
		if (IsValid(RingActor))
		{
			RingActor->SetDimmed(bDim);
		}
	}
}

void AGeoPolygonVisualActor::SetHighlight(bool bEnable, const FLinearColor& HighlightColor, float PulseAlpha)
{
	Super::SetHighlight(bEnable, HighlightColor, PulseAlpha);
	for (AGeoLineStringVisualActor* RingActor : RingActors)
	{
		if (IsValid(RingActor))
		{
			RingActor->SetHighlight(bEnable, HighlightColor, PulseAlpha);
		}
	}
}

void AGeoPolygonVisualActor::SetDepthTested(bool bInDepthTested)
{
	bDepthTested = bInDepthTested;
	for (AGeoLineStringVisualActor* RingActor : RingActors)
	{
		if (IsValid(RingActor))
		{
			RingActor->SetDepthTested(bInDepthTested);
		}
	}
}

void AGeoPolygonVisualActor::SetActorHiddenInGame(bool bNewHidden)
{
	Super::SetActorHiddenInGame(bNewHidden);
	for (AGeoLineStringVisualActor* RingActor : RingActors)
	{
		if (IsValid(RingActor))
		{
			RingActor->SetActorHiddenInGame(bNewHidden);
		}
	}
}
