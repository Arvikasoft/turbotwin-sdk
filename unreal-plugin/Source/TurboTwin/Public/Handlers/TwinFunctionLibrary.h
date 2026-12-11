// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "StructsEnums/DTDLTwin.h"
#include "StructsEnum/UtilityEnums.h"
#include "StructsEnums/DTDLModel.h"
#include "DigitalTwinManager.h"

#include "TwinFunctionLibrary.generated.h"

/**
 * 
 */
UCLASS()
class TURBOTWIN_API UTwinFunctionLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()
	
public:

	/**
	 * Loads twin structure from file.
	 * @param FileName - path to the file to load twin from.
	 * @param TwinRef - Twin reference to fill properties after loading.
	 * @return true if operation success otherwise false
	 */
	UFUNCTION(BlueprintCallable, Category = "Helpers")
	static bool LoadTwinFromFile(const FString FileName, FDTDLTwin& TwinRef);

	/**
	 * Saves twins to disk by their original json.
	 * @param TwinsList - array of FDTDLTwin struct to save.
	 * @return Success - for returning status of the operation
	 */
	UFUNCTION(BlueprintCallable, Category = "Helpers")
	static bool LoadTwinFromString(const FString& TwinJsonContent, FDTDLTwin& TwinRef, const FString& FilePath);

	/**
	 * Extracts twin structure from JSON string.
	 * @param Object - shared pointer to JSON object
	 * @param TwinRef - Twin reference to fill properties after loading.
	 */
	static void ExtractTwinFromJSON(TSharedPtr<FJsonObject>& Object, FDTDLTwin& TwinRef, EDataSource DataSource);

	/**
	 * Loads twin properties by it's model
	 * @param Object - shared pointer to JSON object
	 * @param TwinRef - Twin reference to fill properties after loading.
	 * @param ComponentId - string param for component id
	 */
	static void LoadTwinPropertiesByModel(TSharedPtr<FJsonObject>& Object, FDTDLTwin& TwinRef, const FString& ComponentId);

	/**
	 * Reads property from JSON object
	 * @param Object - shared pointer to JSON object
	 * @param PropRef - Property reference to fill values after reading.
	 * @param TwinRef - Twin reference to fill properties after loading.
	 * @param ComponentId - string param for component id
	 */
	static void LoadProperty(const TSharedPtr<FJsonObject> Object, FDTDLProperty& PropRef, FDTDLTwin& TwinRef, const FString& ComponentId);

	/**
	 * Loads twin components by it's model
	 * @param Object - shared pointer to JSON object
	 * @param TwinRef - Twin reference to fill properties after loading.
	 */
	static void LoadTwinComponentsByModel(TSharedPtr<FJsonObject>& Object, FDTDLTwin& TwinRef);

	/**
	 * Checks if the twin id is not in use by other twin
	 * @param TwinId - Twin Id to check.
	 */
	UFUNCTION(BlueprintCallable, Category = "Helpers")
	static bool CheckTwinIdAvailable(FString TwinId);

	/**
	 * Deletes twin by given TwinId.
	 * @param TwinId - Twin Id to delete twin.
	 */
	UFUNCTION(BlueprintCallable, meta = (WorldContext = "WorldContextObject"), Category = "Helpers")
	static void DeleteTwinFileByTwinId(UObject* WorldContextObject, const FString& TwinId, EDataSource DataSource = EDataSource::STDB);



	/**
	* Function for getting coordinates from DTDLTwin
	* @param TwinRef - DTDLTwin reference for getting coordinates
	*/
	static FVector GetCoordinatesFromDTDLTwin(const FDTDLTwin& TwinRef);

	/**
	* Function for setting coordinates to DTDLTwin
	* @param TwinRef - DTDLTwin reference to set coordinates
	*/
	static void SetCoordinatesToDTDLTwin(FDTDLTwin& TwinRef, const FVector& Coords);

	/**
	* Function to add geoLocation object to DTDLTwin
	* @param TwinRef - DTDLTwin reference to add property
	* @param Coordinates - coordinates vector
	*/
	static void AddGeoLocationCoordinatesToTwin(FDTDLTwin& TwinRef, const FVector& Coordinates);

	/**
	* Function to add geoLocation property to DTDLTwin
	* @param TwinRef - DTDLTwin reference to add property
	* @param PropRefName - property name
	* @param ComponentId - component id
	*/
	static void AddParamToGeoLocationProperty(FDTDLTwin& TwinRef, const FString& PropRefName, const FString& ComponentId, const int32& index, const float& Value);

	/**
	* Function for setting coordinates to DTDLTwin
	* @param TwinRef - DTDLTwin reference to set coordinates
	*/
	static void DuplicateTwin(const FString& SourceTwinId, FDTDLTwin& TargetTwinRef, ADigitalTwinManager* DTManagerRef);

	/**
	* Helper function for getting data source from file path string
	* @param FString - file path to extract data source from
	*/
	static EDataSource ExtractDataSourceFromFilePath(const FString& FilePath);
};
