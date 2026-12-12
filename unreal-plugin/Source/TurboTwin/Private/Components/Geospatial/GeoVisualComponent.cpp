// Copyright 2026 Arvikasoft.

#include "Components/Geospatial/GeoVisualComponent.h"
#include "Components/Geospatial/GeoVisualActor.h"
#include "Components/Geospatial/GeoPointVisualActor.h"
#include "Components/Geospatial/GeoLineStringVisualActor.h"
#include "Components/Geospatial/GeoPolygonVisualActor.h"
#include "TwinActor.h"
#include "TurboTwinSubsystem.h"
#include "UI/Helpers/ModelColor.h"
#include "Helpers/STDBHelperUtilities.h"
#include "ModuleBindings/Tables/TTcDigitalTwinTable.g.h"
#include "Engine/Engine.h"

UGeoVisualComponent::UGeoVisualComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UGeoVisualComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	RemoveAllVisualizations();
	PendingValues.Empty();
	Super::EndPlay(EndPlayReason);
}

FString UGeoVisualComponent::GetOwnerTwinId() const
{
	if (const ATwinActor* Owner = Cast<ATwinActor>(GetOwner()))
	{
		return Owner->GetTwinId();
	}
	return FString();
}

void UGeoVisualComponent::HandleGeospatialProperty(FName PropertyName, const FTTcGeospatialValueType& Value)
{
	// Change-detection early-out. Spacetime re-delivers geospatial properties on every
	// re-sync, frequently with identical coordinates. A rebuild destroys and
	// recreates every spline-mesh segment of the shape (thousands of
	// USplineMeshComponents for a long line-string), so when the value is
	// unchanged and the actor is already built there is nothing to do. operator==
	// is a deep coordinate compare, so an identical value means identical geometry.
	if (const FTTcGeospatialValueType* Prev = PendingValues.Find(PropertyName))
	{
		if (*Prev == Value)
		{
			const TObjectPtr<AGeoVisualActor>* ExistingPtr = GeoActors.Find(PropertyName);
			if (ExistingPtr && *ExistingPtr && IsValid(*ExistingPtr))
			{
				return;
			}
		}
	}

	// Always store the latest value
	PendingValues.Add(PropertyName, Value);

	// Build immediately: geo shows by default, not only on selection.
	if (TObjectPtr<AGeoVisualActor>* ExistingPtr = GeoActors.Find(PropertyName))
	{
		AGeoVisualActor* Existing = *ExistingPtr;
		if (Existing && IsValid(Existing))
		{
			Existing->UpdateFromValue(Value);
			return;
		}
		GeoActors.Remove(PropertyName);
	}

	// Spawn new actor for this property
	AGeoVisualActor* NewActor = SpawnGeoActor(PropertyName, Value);
	if (NewActor)
	{
		GeoActors.Add(PropertyName, NewActor);
		bHasBuilt = true;
	}
}

void UGeoVisualComponent::BuildVisualizations()
{
	if (PendingValues.Num() == 0)
	{
		return;
	}

	UE_LOG(LogTemp, Log, TEXT("[GeoVisual %s] Building visualizations for %d geospatial properties"),
		*GetOwnerTwinId(), PendingValues.Num());

	for (const auto& Pair : PendingValues)
	{
		const FName& PropertyName = Pair.Key;
		const FTTcGeospatialValueType& Value = Pair.Value;

		// Update existing actor or spawn new one
		if (TObjectPtr<AGeoVisualActor>* ExistingPtr = GeoActors.Find(PropertyName))
		{
			AGeoVisualActor* Existing = *ExistingPtr;
			if (Existing && IsValid(Existing))
			{
				Existing->UpdateFromValue(Value);
				continue;
			}
			GeoActors.Remove(PropertyName);
		}

		AGeoVisualActor* NewActor = SpawnGeoActor(PropertyName, Value);
		if (NewActor)
		{
			GeoActors.Add(PropertyName, NewActor);
		}
	}

	bHasBuilt = true;
}

void UGeoVisualComponent::RemoveVisualization(FName PropertyName)
{
	PendingValues.Remove(PropertyName);
	if (TObjectPtr<AGeoVisualActor>* ActorPtr = GeoActors.Find(PropertyName))
	{
		AGeoVisualActor* Actor = *ActorPtr;
		if (Actor && IsValid(Actor))
		{
			Actor->Destroy();
		}
		GeoActors.Remove(PropertyName);
	}
}

void UGeoVisualComponent::RemoveAllVisualizations()
{
	for (auto& Pair : GeoActors)
	{
		if (Pair.Value && IsValid(Pair.Value))
		{
			Pair.Value->Destroy();
		}
	}
	GeoActors.Empty();
	bHasBuilt = false;
}

bool UGeoVisualComponent::ShouldHide() const
{
	const UTurboTwinSubsystem* Sub = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr;
	if (Sub && Sub->GetMarkerDisplayState().bHideGeospatial)
	{
		return true;
	}
	// A None twin's actor is hidden because it has no position, not because the twin
	// is hidden: its shapes are its only representation, so they stay visible.
	const ATwinActor* Twin = Cast<ATwinActor>(GetOwner());
	if (Twin && Twin->GetLocationMode() == ETTcLocationModeType::None)
	{
		return false;
	}
	return GetOwner() && GetOwner()->IsHidden();
}

bool UGeoVisualComponent::ShouldDepthTest() const
{
	const UTurboTwinSubsystem* Sub = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr;
	// A depth test cannot tell terrain from a building, so for lines Terrain behaves
	// like Everything: only Nothing keeps them on top.
	return Sub && Sub->GetMarkerDisplayState().OcclusionMode != EMarkerOcclusionMode::None;
}

void UGeoVisualComponent::RefreshVisibility()
{
	const bool bHidden = ShouldHide();
	const bool bDepthTest = ShouldDepthTest();
	for (const auto& Pair : GeoActors)
	{
		if (Pair.Value && IsValid(Pair.Value))
		{
			Pair.Value->SetDepthTested(bDepthTest);
			Pair.Value->SetActorHiddenInGame(bHidden);
		}
	}
}

TOptional<FLinearColor> UGeoVisualComponent::ResolveModelColor() const
{
	ATwinActor* Owner = Cast<ATwinActor>(GetOwner());
	UTTcDbConnection* CoreConn = Owner ? FSTDBHelperUtilities::GetCoreConnection(Owner->GetConnectionName()) : nullptr;
	if (!CoreConn || !CoreConn->Db || !CoreConn->Db->DigitalTwin)
	{
		return {};
	}
	const FTTcDigitalTwinType TwinData = CoreConn->Db->DigitalTwin->TwinId->Find(Owner->GetTwinId());
	if (TwinData.Dtmi.IsEmpty())
	{
		return {};
	}
	// Same per-model colour the twin's marker icon uses.
	return FModelColor::Generate(TwinData.Dtmi, FModelColor::ResolveParentDtmi(TwinData.Dtmi), /*bDark=*/ true).Bg;
}

AGeoVisualActor* UGeoVisualComponent::SpawnGeoActor(FName PropertyName, const FTTcGeospatialValueType& Value)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}

	// Determine actor class based on geospatial type
	TSubclassOf<AGeoVisualActor> ActorClass;
	switch (Value.Tag)
	{
	case ETTcGeospatialValueTag::Point:
	case ETTcGeospatialValueTag::MultiPoint:
		ActorClass = AGeoPointVisualActor::StaticClass();
		break;
	case ETTcGeospatialValueTag::LineString:
	case ETTcGeospatialValueTag::MultiLineString:
		ActorClass = AGeoLineStringVisualActor::StaticClass();
		break;
	case ETTcGeospatialValueTag::Polygon:
	case ETTcGeospatialValueTag::MultiPolygon:
		ActorClass = AGeoPolygonVisualActor::StaticClass();
		break;
	default:
		UE_LOG(LogTemp, Warning, TEXT("[GeoVisual %s] Unsupported geospatial type tag: %d for property '%s'"),
			*GetOwnerTwinId(), static_cast<int32>(Value.Tag), *PropertyName.ToString());
		return nullptr;
	}

	// Spawn actor owned by and attached to the twin actor
	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = GetOwner();
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	AGeoVisualActor* NewActor = World->SpawnActor<AGeoVisualActor>(ActorClass, FVector::ZeroVector, FRotator::ZeroRotator, SpawnParams);
	if (!NewActor)
	{
		UE_LOG(LogTemp, Error, TEXT("[GeoVisual %s] Failed to spawn geo visual actor for property '%s'"),
			*GetOwnerTwinId(), *PropertyName.ToString());
		return nullptr;
	}

	// Not attached: shapes are in absolute geo coordinates, so they must not ride
	// the twin when it is relocated or terrain-clamped after they were built
	// (they now build on arrival, possibly before the twin is placed).
	// Hidden state is propagated by RefreshVisibility instead.
	NewActor->Initialize(GetOwnerTwinId(), PropertyName);
	// The twin's model colour, as on the web map and in the Bevy viewer, so a shape reads
	// as the twin's and not as a relationship line. The twin row arrives with the same
	// core subscription as the geo values; without it the default colour stays.
	NewActor->SetModelColor(ResolveModelColor());
	NewActor->SetDepthTested(ShouldDepthTest());
	NewActor->UpdateFromValue(Value);
	NewActor->SetActorHiddenInGame(ShouldHide());

	UE_LOG(LogTemp, Log, TEXT("[GeoVisual %s] Spawned %s for property '%s'"),
		*GetOwnerTwinId(), *ActorClass->GetName(), *PropertyName.ToString());

	return NewActor;
}
