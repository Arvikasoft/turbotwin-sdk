// Copyright 2026 Arvikasoft.
// Converted from Blueprint Interfaces

#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "UtilStructsEnums.h"
#include "BlueprintConvertedInterfaces.generated.h"

// Forward declarations
class UScriptableModularBehaviorTool;
class ATwinActor;
class ATTwinActor;
class UUserWidget;
class UTwinItemProgrammaticWidget;
struct FTTcDtdlInterfaceType;

// ============================================================================
// BI_TurboTwinInterface
// Converted from: /TurboTwin/Blueprints/Interfaces/BI_TurboTwinInterface
// ============================================================================

UINTERFACE(MinimalAPI, BlueprintType)
class UBITurboTwinInterface : public UInterface
{
	GENERATED_BODY()
};

class TURBOTWIN_API IBITurboTwinInterface
{
	GENERATED_BODY()

public:
	/** Change the font size in the UI */
	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "TurboTwin|Interface")
	void ChangeFontSize(float FontSize);

	/** Spawn a new twin from model data */
	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "TurboTwin|Interface")
	void SpawnTwin(const FTTcDtdlInterfaceType& ModelData);
};

// ============================================================================
// BI_ScriptableCommunicationInterface
// Converted from: /TurboTwin/Blueprints/Interfaces/BI_ScriptableCommunicationInterface
// ============================================================================

UINTERFACE(MinimalAPI, BlueprintType)
class UBIScriptableCommunicationInterface : public UInterface
{
	GENERATED_BODY()
};

class TURBOTWIN_API IBIScriptableCommunicationInterface
{
	GENERATED_BODY()

public:
	/** Begin creating a new twin at the specified coordinates */
	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "TurboTwin|Interface")
	void BeginNewTwinCreation(UScriptableModularBehaviorTool* ToolRef, const FString& BaseModel, FVector EngineCoordinates, FVector GeoCoordinates);

	/** Complete the twin creation process */
	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "TurboTwin|Interface")
	void CompleteNewTwinCreation(UScriptableModularBehaviorTool* ToolRef, const FString& TwinId, FVector WorldCoordinates);

	/** Spawn a context menu for a twin actor */
	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "TurboTwin|Interface")
	void SpawnTwinActorContextMenu(UScriptableModularBehaviorTool* ToolRef, FVector2D MousePosition, ATTwinActor* TwinActorRef);

	/** Begin adding a relationship between twins */
	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "TurboTwin|Interface")
	void BeginAddRelationship(UScriptableModularBehaviorTool* ToolRef);

	/** Complete adding a relationship between two twin actors */
	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "TurboTwin|Interface")
	void CompleteAddRelationship(ATTwinActor* OriginTwin, ATTwinActor* DestinationTwin);

	/** Show properties for a twin actor */
	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "TurboTwin|Interface")
	void ShowTwinProperties(UScriptableModularBehaviorTool* ToolRef, FVector2D MousePosition, ATwinActor* TwinActorRef);
};

// ============================================================================
// BI_MainMenuRadiobuttonLogicInterface
// Converted from: /TurboTwin/Blueprints/Interfaces/BI_MainMenuRadiobuttonLogicInterface
// ============================================================================

UINTERFACE(MinimalAPI, BlueprintType)
class UBIMainMenuRadiobuttonLogicInterface : public UInterface
{
	GENERATED_BODY()
};

// TODO: Need to investigate more
class TURBOTWIN_API IBIMainMenuRadiobuttonLogicInterface
{
	GENERATED_BODY()

public:
	/** Called when a main menu dialog is activated */
	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "TurboTwin|Interface")
	void MainMenuDialogCalled(TSubclassOf<UWidget> ActiveDialog);
};

// ============================================================================
// BI_DiffInterface
// Converted from: /TurboTwin/Blueprints/Interfaces/BI_DiffInterface
// ============================================================================

UINTERFACE(MinimalAPI, BlueprintType)
class UBIDiffInterface : public UInterface
{
	GENERATED_BODY()
};

class TURBOTWIN_API IBIDiffInterface
{
	GENERATED_BODY()

public:
	/** Handle a JSON difference for diff viewing */
	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "TurboTwin|Interface")
	void HandleJsonDifference(const FJsonDifference& JsonDifference);
};
