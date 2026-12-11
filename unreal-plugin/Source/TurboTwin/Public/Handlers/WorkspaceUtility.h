// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"

#include "IDesktopPlatform.h"
#include "DesktopPlatformModule.h"
#include "StructsEnum/AuthenticationStructs.h"
#include "Authentication/TurboTwinConfigManager.h"
#include "StructsEnums/DTDLTwin.h"
#include "StructsEnum/UtilityEnums.h"

#include "WorkspaceUtility.generated.h"

/**
 * 
 */
UCLASS()
class TURBOTWIN_API UWorkspaceUtility : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()
	
	//General @Todo
	//@Todo - Multiple funcions are duplicates of FileHelperFuncions class, remove duplicates in this klass keep specific workspace functionas
	//@Todo - Multiple funcions are duplicates of TurboTwinConfigManager class, remove duplicates in this klass keep specific workspace functionas

private:
	UFUNCTION()
	static bool CreateDirectory(const FString& Directory);


public:

	UFUNCTION(BlueprintCallable, Category = "Workspace")
	static FString GetWorkspaceDir(EDataSource DataSource, EDTDLType DTDLType, bool& DirFound);


	UFUNCTION(BlueprintCallable, Category = "Workspace Setup")
	static FString SelectDirectory(const FString DialogCaption, const FString DefaultPath);

	UFUNCTION(BlueprintCallable, Category = "Workspace")
	static bool GetTurboTwinDirectory(FString &TurboTwinDirectory);

	UFUNCTION(BlueprintCallable, Category = "Workspace")
	static bool GetActiveWorkspaceDirectory(FString& ActiveWorkspaceDirectory);

	UFUNCTION(BlueprintCallable, Category = "Workspace Setup")
	static bool CreateWorkspaceDirectoryStructure(FString ConfigName);

	/**
	 * Saves relationship to file
	 * @param FileName - FileName to save relationship
	 * @param Relationships - Array of relationships to save
	 */
	UFUNCTION(BlueprintCallable, Category = "Relationships")
	static void SaveRelationshipsToLocalFile(FString FileName, TArray<FDTDLRelationship> Relationships);

	UFUNCTION(BlueprintCallable, Category = "Relationships")
	static void GetAllTwinsFromWorkspace(TArray<FDTDLTwin>& Twins, EDataSource DataSource);

};
