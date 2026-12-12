// Copyright 2026 Arvikasoft.


#include "DigitalTwinManager.h"
#include "Handlers/LogHandler.h"
#include "Kismet/GameplayStatics.h"
#include "Handlers/WorkspaceSubsystem.h"
#include "Widgets/TwinIconWidget.h"
#include "Widgets/TwinManagerWidget.h"
#include "Events/TurboTwinEditorEvents.h"
#include "Authentication/TurboTwinConfigManager.h"
#include "Handlers/TwinFunctionLibrary.h"
#include "STDBFunctionLibrary.h"
#include <GenericUtilityFunctions.h>
#include <GeoreferencingFunctionLib.h>

// Sets default values
ADigitalTwinManager::ADigitalTwinManager()
{
 	// Set this actor to call Tick() every frame.  You can turn this off to improve performance if you don't need it.
	PrimaryActorTick.bCanEverTick = false;

}

// Called when the game starts or when spawned
void ADigitalTwinManager::BeginPlay()
{
	Super::BeginPlay();

	FindAndUpdateProjectOrigin();
}

// Called every frame
void ADigitalTwinManager::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
}

void ADigitalTwinManager::UpdateTwinsLocally()
{
	// Clear existing data
	TwinActors.Empty();
	OrphanedTwinActors.Empty();

	TArray<AActor*> Actors;

	// Ensure the TwinActorClass is valid
	if (!TwinActorClass)
	{
		TwinActorClass = ATwinActor::StaticClass();
	}

	// Retrieve all twin actors currently in the scene
	UGameplayStatics::GetAllActorsOfClass(this, TwinActorClass, Actors);

	// Retrieve twins from Spacetime
	TArray<FTTcDigitalTwinType> STDBTwins;
	USTDBFunctionLibrary::GetAllTwins(STDBTwins);

	// Build a map for quick lookup
	TMap<FString, FTTcDigitalTwinType> TwinMap;
	for (const FTTcDigitalTwinType& Twin : STDBTwins)
	{
		TwinMap.Add(Twin.TwinId, Twin);
	}

	// Match and update existing twins or mark them for removal
	TSet<FString> ProcessedTwinIds;

	for (AActor* Actor : Actors)
	{
		ATwinActor* TwinActorRef = Cast<ATwinActor>(Actor);
		if (!TwinActorRef)
		{
			continue;
		}

		FString TwinId = TwinActorRef->GetTwinId();
		if (FTTcDigitalTwinType* STDBTwin = TwinMap.Find(TwinId))
		{
			// Twin exists in Spacetime - data is fetched from cache as needed
			TwinActors.Add(TwinActorRef);
			TwinActorRef->Relocate();

			ProcessedTwinIds.Add(TwinId);
		}
		else
		{
			// Add to orphaned actors if not found in Spacetime
			OrphanedTwinActors.Add(TwinActorRef);
		}
	}

	// Spawn a new twin actor for unmatched Spacetime twins
	for (const FTTcDigitalTwinType& STDBTwin : STDBTwins)
	{
		if (!ProcessedTwinIds.Contains(STDBTwin.TwinId))
		{
			ATwinActor* TwinActorRef = SpawnTwinActor(STDBTwin.TwinId, FString());
		}
	}

	FindAndUpdateProjectOrigin();
}


void ADigitalTwinManager::RemoveAllTwinActors()
{
	for (int32 Index = TwinActors.Num() - 1; Index >= 0; --Index)
	{
		ATwinActor* TwinActor = TwinActors[Index];
		if (TwinActor)
		{
			TwinActor->Destroy();
		}
	}

	// Clear the array after destruction
	TwinActors.Empty();
}

void ADigitalTwinManager::UpdateTwin(FString TwinId, EFileTreeChange NewStatus)
{
	// With Spacetime, twins are auto-synced via subscriptions - no manual status tracking needed
	// This function is kept for API compatibility
}

FTTcDigitalTwinType ADigitalTwinManager::UpdateTwinByRef(FString TwinId)
{
	for (ATwinActor* TwinActor : TwinActors)
	{
		if (TwinActor && TwinActor->GetTwinId() == TwinId)
		{
			bool bSuccess;
			return TwinActor->GetTwinData(bSuccess);
		}
	}
	return FTTcDigitalTwinType();
}


void ADigitalTwinManager::ResetTwinStatus(const TArray<FString>& InTwinIds)
{
	// With Spacetime, twins are auto-synced - no manual status tracking needed
	// This function is kept for API compatibility
}

void ADigitalTwinManager::ResetAllTwinStatus()
{
	// With Spacetime, twins are auto-synced - no manual status tracking needed
	// This function is kept for API compatibility
}


void ADigitalTwinManager::GetTwinsChanged(TArray<ATwinActor*>& OutTwinActors)
{
	// With Spacetime, twins are auto-synced - no "changed" concept needed
	// This function is kept for API compatibility but returns empty array
}


ATwinActor* ADigitalTwinManager::GetTwinActorByTwinId(const FString& TwinId)
{
	for (ATwinActor* TwinActor : TwinActors)
	{
		if (TwinActor && TwinActor->GetTwinId() == TwinId)
		{
			return TwinActor;
		}
	}
	return nullptr;
}


void ADigitalTwinManager::SelectTwinActorByTwinId(FString TwinId)
{
#if WITH_EDITOR
	//If this is run in editor.  Call event to set selected actor. Event is bound in Editor module
	UTurboTwinSubsystem* TurboTwinSubSystem = GEngine->GetEngineSubsystem<UTurboTwinSubsystem>();
	if (TurboTwinSubSystem) {
		ATwinActor* TwinActor;
		if (TurboTwinSubSystem->GetTwinActorInSceneById(TwinId, TwinActor))
		{
			UTurboTwinEditorEvents::OnSelectActorInEditor.Broadcast(TwinActor);
		}
	}
	
#endif
}

FString ADigitalTwinManager::GetSelectedTwinId()
{
	for (ATwinActor* TwinActor : TwinActors) {
		if (TwinActor != nullptr && TwinActor->bSelected) {
			return TwinActor->GetTwinId();
		}
	}
	return "";
}

TArray<FString> ADigitalTwinManager::GetNameOptions() const
{
	TArray<FString> ConfigNames;
	UTurboTwinConfigManager* ConfigManager = NewObject<UTurboTwinConfigManager>();
	if (ConfigManager) {
		ConfigNames = ConfigManager->GetAvailableConfigNames();
	}
	return ConfigNames;
}

void ADigitalTwinManager::RemoveTwinActorByRef(ATwinActor* ActorRef)
{
	TwinActors.Remove(ActorRef);
}

void ADigitalTwinManager::SetTwinSelected(FString TwinId)
{
	if (TwinManagerWidgetRef != nullptr) {
		TwinManagerWidgetRef->TwinSelectedEvent(TwinId);
	}
	else {
		for (TObjectIterator<UObject> Object; Object; ++Object)
		{
			TwinManagerWidgetRef = Cast<UTwinManagerWidget>(*Object);
			if (TwinManagerWidgetRef != nullptr) {
				TwinManagerWidgetRef->TwinSelectedEvent(TwinId);
			}
		}
	}
}

void ADigitalTwinManager::SetGeographicalOrigin(const FVector& GeoOrigin)
{
	GeographicalOrigin = GeoOrigin;
}

FVector ADigitalTwinManager::GetGeographicalOrigin()
{
	return GeographicalOrigin;
}

void ADigitalTwinManager::FindAndUpdateProjectOrigin()
{
	if (OriginTwinId.Len() > 0) {
		// Retrieve twin from Spacetime
		FTTcDigitalTwinType STDBTwin;
		if (USTDBFunctionLibrary::GetTwinById(OriginTwinId, STDBTwin))
		{
			// Convert Spacetime twin to FDTDLTwin for coordinate extraction
			FDTDLTwin TwinData;
			TwinData.TwinId = STDBTwin.TwinId;
			TwinData.ModelId = STDBTwin.Dtmi;
			// Note: Properties would need to be converted separately if needed for coordinates

			SetGeographicalOrigin(UTwinFunctionLibrary::GetCoordinatesFromDTDLTwin(TwinData));

			FGeographicCoordinates NewCoordinates = UCoordinateConversionLibrary::VectorToGeo(GeographicalOrigin);
			UpdateGeoreferencingActorOrigin(NewCoordinates);
		}
		else {
			Handlers::LogHandler::AddMessageToLog("Setting origin to GeoRef: Twin not found in Spacetime with ID: " + OriginTwinId, ELogMessageType::Error);
		}
	}
	else {
		Handlers::LogHandler::AddMessageToLog("Setting origin to GeoRef: Origin twin is not set. Trying to update origin values from Georeferencing actor.", ELogMessageType::Default);

		AActor* GeoRefActor = UGameplayStatics::GetActorOfClass(GetWorld(), AGeoReferencingSystem::StaticClass());
		AGeoReferencingSystem* GeoRefSystem = Cast<AGeoReferencingSystem>(GeoRefActor);
		if (GeoRefSystem != nullptr) {
			FVector Origin;
			Origin.X = GeoRefSystem->OriginLongitude;
			Origin.Y = GeoRefSystem->OriginLatitude;
			Origin.Z = GeoRefSystem->OriginAltitude;
			SetGeographicalOrigin(Origin);
		}
		else {
			FGeographicCoordinates GeoRefOrigin;
			SpawnGeoReferencingSystemActor(GeoRefOrigin);
			Handlers::LogHandler::AddMessageToLog("Setting origin to GeoRef: GeoReferencing actor not found! Spawning new actor.", ELogMessageType::Warning);
		}
	}
}

void ADigitalTwinManager::FetchTwinsCompleted_Implementation(bool bEditor)
{
	Handlers::LogHandler::AddMessageToLog("Twin fetch completed!", ELogMessageType::Warning);
	//UWorkspaceUtility::GetAllTwinsFromWorkspace(Twins, EDataSource::STDB);

	UpdateTwinsLocally();
}

void ADigitalTwinManager::OnTwinSelected_Implementation(const FString& TwinId)
{
}

void ADigitalTwinManager::OnTwinEdited_Implementation(const FString& TwinId)
{
	// Execute interface methods - pass TwinId directly (no FDTDLTwin conversion needed)
	for (TObjectIterator<UObject> Object; Object; ++Object)
	{
		if (Object->Implements<UTurboTwinInterface>())
		{
			ITurboTwinInterface* Interface = Cast<ITurboTwinInterface>(*Object);
			if (Interface)
			{
				Interface->Execute_OnHideWidget(*Object);
				Interface->Execute_OnEditTwin(*Object, TwinId);
			}
		}
	}
}

void ADigitalTwinManager::FetchRelationshipsCompleted_Implementation(int32 LastTwinIndex, bool bEditor)
{
	if (!bEditor) {
		GetTwinRelationships(LastTwinIndex);
	}
}

ATwinActor* ADigitalTwinManager::SpawnTwinActor(const FString& TwinId, const FString& FilePath)//const FDTDLTwin& TwinRef)
{
	if (TwinActorClass != nullptr) {
		ATwinActor* TwinActorRef = GetWorld()->SpawnActor<ATwinActor>(TwinActorClass);
		TwinActorRef->SetTwinId(TwinId);
		TwinActorRef->SetActorLocation(FVector::ZeroVector);
		TwinActorRef->SetActorRotation(FRotator::ZeroRotator);
		TwinActorRef->SpawnCollisionHandlingMethod = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		TwinActorRef->ActorUI->SetWidgetSpace(EWidgetSpace::Screen);
#if WITH_EDITOR
		UTurboTwinEditorEvents::OnSetActorLabelInEditor.Broadcast(TwinActorRef, TwinId);
#endif
		TwinActorRef->SetStatus(EFileTreeChange::Added);
		TwinActors.Add(TwinActorRef);
		TwinActorRef->UpdateTwinCoordinates();

		// Twin data is fetched from Spacetime cache as needed via GetTwinData()
		return TwinActorRef;
	}

	return nullptr;
}

void ADigitalTwinManager::GetTwinRelationships(int32 LastTwinIndex)
{
	// With Spacetime, relationships are fetched directly via subscriptions
	// This function is kept for API compatibility
}

AGeoReferencingSystem* ADigitalTwinManager::SpawnGeoReferencingSystemActor(FGeographicCoordinates GeoRefOrigin)
{
	/** World reference needed to get actors from the scene in editor mode */
	UWorld* World = UGenericUtilityFunctions::GetEditorOrGameWorld(this);
	if (!World)
	{
		return nullptr;
	}

	/** First attemp trying to find GeoReferencingSystem actor in the scene*/
	AActor* GeoRefActor = UGameplayStatics::GetActorOfClass(World, AGeoReferencingSystem::StaticClass());
	AGeoReferencingSystem* GeoRefSystem = Cast<AGeoReferencingSystem>(GeoRefActor);
	if (GeoRefSystem == nullptr) {

		/** Let's spawn a new one if GeoReferencingSystem actor not found in the scene */
		AActor* GeoRefActorRef = World->SpawnActor(AGeoReferencingSystem::StaticClass());
		GeoRefSystem = Cast<AGeoReferencingSystem>(GeoRefActorRef);
		if (GeoRefSystem == nullptr) {

			/** Print to log if spawning fails */
			Handlers::LogHandler::AddMessageToLog("Creating Geo Referencing System Actor failed!", ELogMessageType::Error);
			return GeoRefSystem;
		}
	}

	/** Setting params after spawning GeoReferencingSystem actor */
	GeoRefSystem->GeographicCRS = FString(TEXT("EPSG:4979"));
	GeoRefSystem->PlanetShape = EPlanetShape::RoundPlanet;
	GeoRefSystem->bOriginLocationInProjectedCRS = false;
	GeoRefSystem->bOriginAtPlanetCenter = false;
	GeoRefSystem->OriginLatitude = GeoRefOrigin.Latitude;
	GeoRefSystem->OriginLongitude = GeoRefOrigin.Longitude;
	GeoRefSystem->OriginAltitude = GeoRefOrigin.Altitude;
	GeoRefSystem->ApplySettings();

	GeoReferencing = GeoRefSystem;
	return GeoRefSystem;
}

AGeoReferencingSystem* ADigitalTwinManager::GetGeoreferencingSystemActor()
{
	if (GeoReferencing == nullptr) {
		//UTurboTwinConfigManager* ConfigManager = GEngine->GetEngineSubsystem<UTurboTwinConfigManager>();
		//if (ConfigManager != nullptr) {
			SpawnGeoReferencingSystemActor(UCoordinateConversionLibrary::VectorToGeo(FVector::ZeroVector));
		//}
	}

	return GeoReferencing;
}

void ADigitalTwinManager::UpdateGeoreferencingActorOrigin(const FGeographicCoordinates& NewOrigin)
{
	/** Try to update existing Georeferencing actor, otherwise spawn it */
	if (GeoReferencing != nullptr) {
		GeoReferencing->OriginLongitude = NewOrigin.Longitude;
		GeoReferencing->OriginLatitude = NewOrigin.Latitude;
		GeoReferencing->OriginAltitude = NewOrigin.Altitude;
	}
	else {
		SpawnGeoReferencingSystemActor(NewOrigin);
	}
}