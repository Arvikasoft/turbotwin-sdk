// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "PropertyValueWidget.h"
#include "Components/VerticalBox.h"
#include "Components/EditableTextBox.h"
#include "Components/Button.h"
#include "StructsEnums/DTDLTwin.h"
#include "TurboTwinInterface.h"
#include "ItemGroupWidget.h"
#include "ArrayItemWidget.h"
#include "DigitalTwinManager.h"
#include "ModuleBindings/Types/TTcLocationModeType.g.h"
#include "EditTwinWidget.generated.h"

class UVerticalBox;
class UEditableTextBox;
class UButton;
class UTwinPropertiesButtonsWidget;
class UTwinPropertyListWidget;
class URelationshipWidget;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FUnhighlightDelegate);

UCLASS()
class TURBOTWIN_API UEditTwinWidget : public UUserWidget, public ITurboTwinInterface
{


	//General @Todo
	//@Todo - Implement error handling, logging and return success/false where function can fail
	//@Todo - Removed unused code

	GENERATED_BODY()
	
public:
	virtual void NativePreConstruct() override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Widget Setup")
	TSubclassOf<UPropertyValueWidget> PropertyWidgetClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Widget Setup")
	TSubclassOf<UItemGroupWidget> ItemGroupWidgetClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Widget Setup")
	TSubclassOf<UArrayItemWidget> ArrayItemWidgetClass;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, meta = (ExposeOnSpawn = "true"), Category = "Widget Setup")
	FDTDLTwin Twin;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, meta = (ExposeOnSpawn = "true"), Category = "Widget Setup")
	FTTcTwinGraphDataType TwinData;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "UI")
	bool bIsEditorModeCeePlusPlus = false;

	UFUNCTION(BlueprintCallable, Category = "Widget Setup")
	void LoadTwinContents(const FDTDLTwin& TwinRef, bool bIsForDiff, bool bIsForDiffBefore);

	UFUNCTION(BlueprintCallable, Category = "Widget Setup")
	void LoadTwinContentsEx(bool bIsForDiff, bool bIsForDiffBefore);

	UFUNCTION(BlueprintCallable, Category = "Widget Setup")
	void SetCoordinates(const FVector& Coordinates, bool bReplace);

	UFUNCTION(BlueprintCallable, Category = "Widget Setup")
	void UpdateParams(const FDTDLTwin& TwinRef, bool bNoEditing, bool bIsForDiff, bool bIsForDiffBefore);

	UFUNCTION(BlueprintCallable, Category = "Widget Setup")
	void CopyDataFromOtherTwin(const FDTDLTwin& OtherTwin);

	UFUNCTION()
	virtual void OnUpdateTwinCoordinates_Implementation(const FVector& Coordinates) override;

	UFUNCTION(BlueprintCallable, Category = "Widget Setup")
	void SetIsNew(FString ExtendedModelId);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Setup")
	bool bIsNew = false;

	UFUNCTION(BlueprintImplementableEvent, Category = "Events")
	void OnSaveTwinCompleted(bool bNew);

	UPROPERTY(BlueprintReadWrite, meta = (ExposeOnSpawn = "true"), Category = "Widget Setup")
	bool bReadOnly = false;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, meta = (ExposeOnSpawn = "true"), Category = "Widget Setup")
	bool bForToolUse = false;


	UFUNCTION(BlueprintCallable, Category = "Widget Setup")
	void LoadTwinProperties(FString InConnectionName, FString DigitalTwinId, FString ParentDtmi, bool bIsForDiff, bool bIsForDiffBefore);

	/** Sets the Spacetime connection name for saving twins. */
	UFUNCTION(BlueprintCallable, Category = "Widget Setup")
	virtual void SetConnectionName(const FString& InConnectionName) { ConnectionName = InConnectionName; }

	/** Gets the Spacetime connection name. */
	UFUNCTION(BlueprintCallable, Category = "Widget Setup")
	virtual FString GetConnectionName() const { return ConnectionName; }

	/** Gets the location mode for twin creation. Override in derived classes. */
	UFUNCTION(BlueprintCallable, Category = "Widget Setup")
	virtual ETTcLocationModeType GetLocationMode() const { return ETTcLocationModeType::Static; }

	/** Gets the stream name for Dynamic mode. Override in derived classes. */
	UFUNCTION(BlueprintCallable, Category = "Widget Setup")
	virtual FString GetStreamName() const { return FString(); }

private:
	/** Spacetime connection name for creating/updating twins. */
	UPROPERTY()
	FString ConnectionName;

	UPROPERTY()
	UVerticalBox* PropertiesList;

	UPROPERTY()
	UTwinPropertyListWidget* PropertiesListBox;

	UPROPERTY()
	URelationshipWidget* Relationships;

	UPROPERTY()
	UEditableTextBox* TwinId;

	UPROPERTY()
	UEditableTextBox* Extends;

	UPROPERTY()
	UEditableTextBox* CoordX;

	UPROPERTY()
	UEditableTextBox* CoordY;

	UPROPERTY()
	UEditableTextBox* CoordZ;

	UPROPERTY()
	UTwinPropertiesButtonsWidget* TwinPropertiesButtonsWidgetRef;

	UPROPERTY()
	UScrollBox* RelationshipBoxRef;


	UPROPERTY()
	UButton* SaveButton;

	UPROPERTY()
	UButton* CancelButton;

	UFUNCTION()
	void OnSaveClicked();

	UFUNCTION()
	void OnCancelClicked();

	UFUNCTION()
	void CreatePropValueWidget(FString PropName, FString PropValue, const FString& ComponentName, bool bIsCombo, bool IsDark,
		TArray<FString>& ComboValues, bool bIsForDiff, bool bIsForDiffBefore, FString Schema);

	UFUNCTION()
	void CreateItemGroupWidget(const FStringParam& ParamRef);

	UFUNCTION()
	void CreateRelationshipGroupWidget(const FDTDLRelationship& Relationship, const FString& _TwinId);

	UPROPERTY()
	FDTDLTwin TwinReference;

	UPROPERTY()
	FString CurrentComponent;
	bool bPointSelectionActive = false;

	ADigitalTwinManager* DTwinManager;

	FTimerHandle UpdateTimer;
	void OnUpdate();

	UPROPERTY()
	TMap<FString, float> TimerValues;

protected:
	// Moved from private to protected so C++ child classes can bind to it
	UPROPERTY(BlueprintAssignable, Category = "UI")
	FUnhighlightDelegate UnhighlightRequested;
};
