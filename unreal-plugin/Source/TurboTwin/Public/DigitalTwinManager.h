// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TwinActor.h"
#include "StructsEnums/DTDLTwin.h"
#include "ModuleBindings/Types/TTcDigitalTwinType.g.h"
#include "TurboTwinInterface.h"
#include "Blueprint/UserWidget.h"
#include "Templates/Tuple.h"
#include "Widgets/TwinManagerWidget.h"
#if GEOREF_AVAILABLE
#include "GeoReferencingSystem.h"
#include "GeographicCoordinates.h"
#else
class AGeoReferencingSystem;
struct FGeographicCoordinates { double Latitude = 0; double Longitude = 0; double Altitude = 0; };
#endif

#include "DigitalTwinManager.generated.h"

UCLASS()
class TURBOTWIN_API ADigitalTwinManager : public AActor, public ITurboTwinInterface
{

	//General @Todo
	//@Todo - Evaluate why class and TurboTwinSubsystem is so similar, keep one? Or seporate funtionality to have diffrent uses. Delete funcitons that exist in both.
	//@Todo - Move this file under folder category


	GENERATED_BODY()
	
public:	

	//TArray<FString> GetCustomTagsFromContext(UObject* Context);

	// Sets default values for this actor's properties
	ADigitalTwinManager();

protected:
	// Called when the game starts or when spawned
	virtual void BeginPlay() override;

public:	
	// Called every frame
	virtual void Tick(float DeltaTime) override;


	//@Todo - What is the diffrence to TurboTwinSubystem Spawn twin? why do two functions exist?
	UFUNCTION()
	ATwinActor* SpawnTwinActor(const FString& TwinId, const FString& FilePath);

	UFUNCTION()
	void GetTwinRelationships(int32 LastTwinIndex);

	UFUNCTION()
	virtual void FetchTwinsCompleted_Implementation(bool bEditor) override;

	UFUNCTION()
	virtual void OnTwinSelected_Implementation(const FString& TwinId) override;

	UFUNCTION()
	virtual void OnTwinEdited_Implementation(const FString& TwinId) override;

	UFUNCTION()
	virtual void FetchRelationshipsCompleted_Implementation(int32 LastTwinIndex, bool bEditor) override;

	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Data")
	void UpdateTwinsLocally();

	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Data")
	void RemoveAllTwinActors();

	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Data")
	void UpdateTwin(FString TwinId, EFileTreeChange NewStatus);

	UFUNCTION()
	FTTcDigitalTwinType UpdateTwinByRef(FString TwinId);

	UFUNCTION(BlueprintCallable, Category = "Twins")
	void ResetTwinStatus(const TArray<FString>& InTwins);

	UFUNCTION(BlueprintCallable, Category = "Twins")
	void ResetAllTwinStatus();
	
	UFUNCTION(BlueprintCallable, Category = "Twins")
	void GetTwinsChanged(TArray<ATwinActor*>& OutTwinActors);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Data")
	TArray<ATwinActor*> OrphanedTwinActors;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Data")
	TArray<ATwinActor*> TwinActors;


	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Setup")
	class TSubclassOf<UUserWidget> DefaultIcon;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Setup")
	class TSubclassOf<ATwinActor> TwinActorClass;

	/** Property for storing origin twin id */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Setup")
	FString OriginTwinId;

	UFUNCTION()
	ATwinActor* GetTwinActorByTwinId(const FString& TwinId);

	//@Todo - Seporate editor only funcionality
	UFUNCTION()
	void SelectTwinActorByTwinId(FString TwinId);

	UFUNCTION()
	FString GetSelectedTwinId();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (GetOptions = "GetNameOptions"), Category = "Config")
	FName Config;

	//@Todo - Update naming, name options of what? Why does this funcion exist why not directly use the UTurboTwinConfigManager function
	UFUNCTION(CallInEditor, Category = "Config")
	TArray<FString> GetNameOptions() const;

	/** 
	* Removes Twin Actor from Twin List
	* @param ATwinActor* - Twiin Actor Reference to remove 
	*/
	UFUNCTION(BlueprintCallable, Category = "Setup")
	void RemoveTwinActorByRef(ATwinActor* ActorRef);

	UFUNCTION()
	void SetTwinSelected(FString TwinId);

	UPROPERTY()
	UTwinManagerWidget* TwinManagerWidgetRef;

	/**
	* Setting geographical origin for active config
	*/
	UFUNCTION(BlueprintCallable, Category = "Config")
	void SetGeographicalOrigin(const FVector& GeoOrigin);

	/**
	* Function for getting geographical origin from active config
	* @return FVector geogrpahical origin from active config
	*/
	UFUNCTION(BlueprintCallable, Category = "Config")
	FVector GetGeographicalOrigin();

	/**
	* Trying to find origin values from twins by bOriginHolder property
	*/
	UFUNCTION(BlueprintCallable, Category = "Config")
	void FindAndUpdateProjectOrigin();

	/** Function for getting GeoReferencing actor from scene (native platforms only) */
	AGeoReferencingSystem* GetGeoreferencingSystemActor();

private:
	/** GeographicalOrigin vector for GeoReferencing system */
	FVector GeographicalOrigin;

	/** GeoReferencing actor reference (nullptr on non-desktop platforms) */
	AGeoReferencingSystem* GeoReferencing = nullptr;

	/** Spawns GeoReferencingSystem actor in the scene if not exists */
	AGeoReferencingSystem* SpawnGeoReferencingSystemActor(FGeographicCoordinates GeoRefOrigin);

	/** Update geo referencing actor origin */
	void UpdateGeoreferencingActorOrigin(const FGeographicCoordinates& NewOrigin);
};
