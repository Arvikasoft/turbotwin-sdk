// Copyright 2026 Arvikasoft.

#include "GeoidTilesetShiftSubsystem.h"
#include "GeoreferencingFunctionLib.h"
#include "Engine/World.h"

#if CESIUM_INSTALLED
#include "GeoidLookup.h"
#include "CesiumGeoreference.h"
#include "Cesium3DTileset.h"
#include "EngineUtils.h"
#endif

DEFINE_LOG_CATEGORY_STATIC(LogGeoidTilesetShift, Log, All);

namespace GeoreferencingHelper
{
	extern bool IsCesiumEnabled;
}

const FName UGeoidTilesetShiftSubsystem::ProjectDatumTag(TEXT("TurboTwin.ProjectDatum"));

bool UGeoidTilesetShiftSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	// The editor world too, so a level shows its ground where play will have it.
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE || WorldType == EWorldType::Editor;
}

void UGeoidTilesetShiftSubsystem::PostInitialize()
{
	Super::PostInitialize();

#if CESIUM_INSTALLED
	if (UWorld* World = GetWorld())
	{
		ActorSpawnedHandle = World->AddOnActorSpawnedHandler(
			FOnActorSpawned::FDelegate::CreateUObject(this, &UGeoidTilesetShiftSubsystem::HandleActorSpawned));
	}
	LevelAddedHandle = FWorldDelegates::LevelAddedToWorld.AddUObject(this, &UGeoidTilesetShiftSubsystem::HandleLevelAdded);
#endif

	// An editor world gets no BeginPlay: its level actors are already loaded here.
	Refresh();
}

void UGeoidTilesetShiftSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	Refresh();
}

void UGeoidTilesetShiftSubsystem::Deinitialize()
{
#if CESIUM_INSTALLED
	if (ACesiumGeoreference* Georeference = Cast<ACesiumGeoreference>(BoundGeoreference.Get()))
	{
		Georeference->OnGeoreferenceUpdated.RemoveDynamic(this, &UGeoidTilesetShiftSubsystem::HandleGeoreferenceUpdated);
	}
	if (UWorld* World = GetWorld())
	{
		World->RemoveOnActorSpawnedHandler(ActorSpawnedHandle);
	}
	FWorldDelegates::LevelAddedToWorld.Remove(LevelAddedHandle);
#endif
	BoundGeoreference.Reset();

	Super::Deinitialize();
}

void UGeoidTilesetShiftSubsystem::HandleGeoreferenceUpdated()
{
	Refresh();
}

void UGeoidTilesetShiftSubsystem::HandleActorSpawned(AActor* Actor)
{
#if CESIUM_INSTALLED
	if (Actor && (Actor->IsA<ACesium3DTileset>() || Actor->IsA<ACesiumGeoreference>()))
	{
		Refresh();
	}
#endif
}

void UGeoidTilesetShiftSubsystem::HandleLevelAdded(ULevel* /*Level*/, UWorld* World)
{
	if (World == GetWorld())
	{
		Refresh();
	}
}

void UGeoidTilesetShiftSubsystem::Refresh()
{
#if CESIUM_INSTALLED
	UWorld* World = GetWorld();
	if (!World || !GeoreferencingHelper::IsCesiumEnabled)
	{
		return;
	}

	// The level's georeference: never the default one (that call spawns one into a world
	// that has none), and never the private true-origin one of the local-frame tilesets
	// (its origin is not the project's).
	ACesiumGeoreference* Georeference = UCoordinateConversionLibrary::GetCesiumGeoreference(World);
	if (!Georeference)
	{
		return;
	}

	if (BoundGeoreference.Get() != Georeference)
	{
		if (ACesiumGeoreference* Previous = Cast<ACesiumGeoreference>(BoundGeoreference.Get()))
		{
			Previous->OnGeoreferenceUpdated.RemoveDynamic(this, &UGeoidTilesetShiftSubsystem::HandleGeoreferenceUpdated);
		}
		Georeference->OnGeoreferenceUpdated.AddUniqueDynamic(this, &UGeoidTilesetShiftSubsystem::HandleGeoreferenceUpdated);
		BoundGeoreference = Georeference;
	}

	const double Latitude = Georeference->GetOriginLatitude();
	const double Longitude = Georeference->GetOriginLongitude();
	const double Height = Georeference->GetOriginHeight();
	const double UndulationM = GeoreferencingHelper::GeoidUndulationMeters(Latitude, Longitude);

	// The move as a vector between two points on the origin's vertical, through the
	// georeference: right for every origin placement ("True origin" has no Z-up) and
	// for any georeference scale.
	const FTransform GeoreferenceTransform = Georeference->GetActorTransform();
	const FVector ShiftedLocal = Georeference->TransformLongitudeLatitudeHeightPositionToUnreal(
		FVector(Longitude, Latitude, Height - UndulationM));
	const FVector OriginLocal = Georeference->TransformLongitudeLatitudeHeightPositionToUnreal(
		FVector(Longitude, Latitude, Height));
	const FVector TargetLocation =
		GeoreferenceTransform.GetLocation() + GeoreferenceTransform.TransformVector(ShiftedLocal - OriginLocal);

	int32 Moved = 0;
	for (TActorIterator<ACesium3DTileset> It(World); It; ++It)
	{
		ACesium3DTileset* Tileset = *It;
		if (!IsValid(Tileset) || Tileset->ActorHasTag(ProjectDatumTag))
		{
			continue;
		}
		// Absolute, never a delta: a level saved with the shift, or a tileset moved by
		// hand, lands on the same place.
		if (Tileset->GetActorLocation().Equals(TargetLocation, 0.01))
		{
			continue;
		}

		// A running game refuses to move a Static root, so lift it for the move.
		USceneComponent* Root = Tileset->GetRootComponent();
		const EComponentMobility::Type Mobility = Root ? Root->Mobility.GetValue() : EComponentMobility::Movable;
		const bool bLiftMobility = World->IsGameWorld() && Root && Mobility != EComponentMobility::Movable;
		if (bLiftMobility)
		{
			Root->SetMobility(EComponentMobility::Movable);
		}
		const FVector From = Tileset->GetActorLocation();
		Tileset->SetActorLocation(TargetLocation, false, nullptr, ETeleportType::TeleportPhysics);
		UE_LOG(LogGeoidTilesetShift, Verbose, TEXT("Geoid shift: %s from (%s) to (%s), now at (%s)."),
			*Tileset->GetActorNameOrLabel(), *From.ToString(), *TargetLocation.ToString(), *Tileset->GetActorLocation().ToString());
		if (bLiftMobility)
		{
			Root->SetMobility(Mobility);
		}
		++Moved;
	}

	if (Moved > 0)
	{
		UE_LOG(LogGeoidTilesetShift, Log,
			TEXT("Geoid shift: N = %.2f m at (%.5f, %.5f); moved %d tileset(s) by %.2f m in %s."),
			UndulationM, Latitude, Longitude, Moved, -UndulationM, *World->GetName());
	}
#endif
}
