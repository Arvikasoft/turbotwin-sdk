// Copyright 2026 Arvikasoft.

#include "Components/Geospatial/GeoPointVisualActor.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "ProjectSettings/TurboTwinSettings.h"

AGeoPointVisualActor::AGeoPointVisualActor()
{
}

void AGeoPointVisualActor::BuildVisualization(const FTTcGeospatialValueType& Value)
{
	if (Value.IsPoint())
	{
		BuildPointMarker(Value.GetAsPoint().Coordinates);
	}
	// MultiPoint support planned for future
}

void AGeoPointVisualActor::ClearVisualization()
{
	for (UStaticMeshComponent* Mesh : MarkerMeshes)
	{
		if (Mesh && IsValid(Mesh))
		{
			Mesh->DestroyComponent();
		}
	}
	MarkerMeshes.Empty();
	MarkerMaterial = nullptr;
}

void AGeoPointVisualActor::BuildPointMarker(const FTTcGeoPositionType& Position)
{
	const FVector WorldPos = ConvertPosition(Position);
	SetActorLocation(WorldPos);

	// Load engine sphere mesh
	UStaticMesh* SphereMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (!SphereMesh)
	{
		UE_LOG(LogTemp, Error, TEXT("[GeoPoint %s:%s] Could not load engine sphere mesh"),
			*TwinId, *PropertyName.ToString());
		return;
	}

	// Create mesh component
	UStaticMeshComponent* MeshComp = NewObject<UStaticMeshComponent>(this);
	MeshComp->SetStaticMesh(SphereMesh);
	MeshComp->SetMobility(EComponentMobility::Movable);
	MeshComp->AttachToComponent(SceneRoot, FAttachmentTransformRules::KeepRelativeTransform);

	// Scale sphere to desired radius (default engine sphere is 50 units radius)
	const UTurboTwinSettings* Settings = UTurboTwinSettings::Get();
	const float EffectiveRadius = MarkerRadius > 0.0f ? MarkerRadius : (Settings ? Settings->GeoPointRadius : 50.0f);
	const float MeshScale = EffectiveRadius / 50.0f;
	BuiltMeshScale = MeshScale;
	MeshComp->SetWorldScale3D(FVector(bIsHighlighted ? MeshScale * HighlightEmphasisScale : MeshScale));

	// Create colored material
	UMaterialInterface* BaseMaterial = UMaterial::GetDefaultMaterial(MD_Surface);
	MarkerMaterial = UMaterialInstanceDynamic::Create(BaseMaterial, this);
	if (MarkerMaterial)
	{
		MarkerMaterial->SetVectorParameterValue(TEXT("BaseColor"), VisualizationColor * GetDimFactor());
		MeshComp->SetMaterial(0, MarkerMaterial);
	}

	MeshComp->RegisterComponent();
	MarkerMeshes.Add(MeshComp);

	UE_LOG(LogTemp, Log, TEXT("[GeoPoint %s:%s] Built point marker at (%.4f, %.4f), radius=%.1f"),
		*TwinId, *PropertyName.ToString(), Position.Longitude, Position.Latitude, EffectiveRadius);
}

void AGeoPointVisualActor::ApplyVisualizationColor()
{
	if (MarkerMaterial)
	{
		MarkerMaterial->SetVectorParameterValue(TEXT("BaseColor"), VisualizationColor * GetDimFactor());
	}
}

void AGeoPointVisualActor::SetHighlight(bool bEnable, const FLinearColor& HighlightColor, float PulseAlpha)
{
	Super::SetHighlight(bEnable, HighlightColor, PulseAlpha);

	// Highlighted: about 2x the normal size, breathing with the pulse (1.75x..2.25x). The
	// size pulse shows whatever the marker material exposes. A few markers per twin, so a
	// per-tick scale is cheap.
	const float ScaleFactor = bEnable ? HighlightEmphasisScale + (PulseAlpha - 0.5f) * 0.5f : 1.0f;
	for (UStaticMeshComponent* Mesh : MarkerMeshes)
	{
		if (Mesh && IsValid(Mesh))
		{
			Mesh->SetWorldScale3D(FVector(BuiltMeshScale * ScaleFactor));
		}
	}

	ApplyVisualizationColor();
	if (!MarkerMaterial) return;

	if (bEnable)
	{
		const FLinearColor EmissiveColor(HighlightColor.R * 2.0f * PulseAlpha, HighlightColor.G * 2.0f * PulseAlpha, HighlightColor.B * 2.0f * PulseAlpha);
		MarkerMaterial->SetVectorParameterValue(TEXT("EmissiveColor"), EmissiveColor);
	}
	else
	{
		MarkerMaterial->SetVectorParameterValue(TEXT("EmissiveColor"), FLinearColor::Black);
	}
}
