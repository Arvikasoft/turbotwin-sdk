// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/EngineSubsystem.h"
#include "IDesktopPlatform.h"
#include "DesktopPlatformModule.h"

#include "StructsEnum/AuthenticationStructs.h"
#include "StructsEnums/DTDLModel.h"
#include "StructsEnums/DTDLTwin.h"
#include "Handlers/WorkspaceUtility.h"
#include "UtilityLibraries/FileHelperFunctions.h"

#include "WorkspaceSubsystem.generated.h"


	//General @Todo
	//@Todo - Remove comment out code

UCLASS()
class TURBOTWIN_API UWorkspaceSubsystem : public UEngineSubsystem
{
	GENERATED_BODY()

private:
	//@Todo: Why does multiple model arrays exist both here, in Handlers::ModelHandler::Models and as FileTreeObjects for each data source. Should only exist in one place to keep one source of truth
	UPROPERTY()
	TArray<FDTDLModel> Models;

	//@Todo: Why does multiple twin arrays exist both here, in ADigitalTwinManager, in Handlers::TwinHandler::Twins, in TwinManagerWidget, in each twin actor. Should only exist in one place to keep one source of truth
	UPROPERTY()
	TArray<FDTDLTwin> DTDLTwins;
	UPROPERTY()
	TArray<FDTDLTwin> GitTwins;
	
public:


	// Saves models and twins to the disk.
	UFUNCTION(BlueprintCallable, Category = "Sync")
	void SaveGitResult(const FString FilePath, const FString FileContent);

	bool bEditor = false;

	/**
	 * Saves fetched models to workspace directory recursively (including subfolders).
	 * @param WorkspaceDir - The workspace directory path.
	 * @param ListModels - Array of models to save.
	 * @param Status - Output status message.
	 */
	void SaveModelsToDisk(FString WorkspaceDir, TArray<FDTDLModel> ListModels, FString& Status);

	/**
	 * Helper function to categorize models as managed and unmanaged.
	 */
	void ManageModels();

	/**
	 * Function to check if model already exists in model list.
	 * @param ModelRef - Model reference to check.
	 * @return true if exists otherwise false
	 */
	bool ModelNotExists(FDTDLModel& ModelRef);

	/**
	 * Function to check if model file exists in directory or not.
	 * @param ModelFilePath - Path for the model file.
	 * @param Model - Model reference to check,
	 * @return true if model file found otherwise false.
	 */
	// bool GetModelByFileName(const FString ModelFilePath, FDTDLModel& Model);

private:
	
	/** Temporary arrays for directory structure processing */
	TArray<FDTDLModel> TempUModels;
	TArray<FDTDLModel> TempMModels;
	TArray<FDTDLModel> ManagedModels;
	TArray<FDTDLModel> UnmanagedModels;
};
