// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"

#include "StructsEnum/UtilityEnums.h"
#include "StructsEnums/DTDLModel.h"

#include "ModelFunctionLibrary.generated.h"

/**
 * Utility functions for working with DTDL models.
 */
UCLASS()
class TURBOTWIN_API UModelFunctionLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:

	// Check if model has the correct Context (Version 3 or higher)
	UFUNCTION(BlueprintCallable, Category = "Sync")
	static bool HasModelCorrectContextVersion(FDTDLModel& InModel);

	// Set Model to have Context 3
	UFUNCTION(BlueprintCallable, Category = "Sync")
	static bool SetModelContext3(FDTDLModel& InModel);

	// Update Model Context to version 3 if needed
	UFUNCTION(BlueprintCallable, Category = "Sync")
	static bool SetModelContext3IfNeeded(FDTDLModel& Model);

	UFUNCTION(BlueprintCallable, Category = "Parsing")
	static bool ParseDTDLModelFromJsonString(const FString& Json, FDTDLModel& Model);

	UFUNCTION(BlueprintCallable, Category = "Parsing")
	static FString ParseDTDLModelToJsonString(const FDTDLModel& Model);

	UFUNCTION(BlueprintCallable, Category = "Parsing")
	static FString LoadModelStringFromJsonFile(FString FilePath);

private:

};
