// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/VerticalBox.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "ArrayItemWidget.h"
#include "RelationshipItemWidget.h"
#include "StructsEnum/UtilityEnums.h"
#include "ItemGroupWidget.generated.h"

class UButton;
class UTextBlock;
class UEditableTextBox;
class UVerticalBox;

UCLASS()
class TURBOTWIN_API UItemGroupWidget : public UUserWidget
{

	//General @Todo

	GENERATED_BODY()
	
protected:
	virtual void NativeConstruct() override;

private:

	UPROPERTY()
	class UVerticalBox* ItemListRef;

	UPROPERTY()
	class UButton* AddButton;

	UPROPERTY()
	class UButton* DeleteButton;

	UPROPERTY()
	class UButton* HighlightButton;

	UPROPERTY()
	class UButton* SaveButton;

	UPROPERTY()
	class UButton* ExpandButton;

	UPROPERTY()
	class UButton* CollapseButton;

	UPROPERTY()
	class UTextBlock* GroupNameRef;

	UPROPERTY()
	class UEditableTextBox* GroupNameEditRef;

	bool bListVisible = false;

public:

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Widget Setup")
	TSubclassOf<UArrayItemWidget> ArrayItemWidgetClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Widget Setup")
	TSubclassOf<URelationshipItemWidget> RelationshipItemWidgetClass;

	UPROPERTY()
	TSubclassOf<UItemGroupWidget> ItemGroupWidgetClass;

	UFUNCTION()
	void OnAdd();

	UFUNCTION()
	void OnDelete();

	UFUNCTION()
	void OnHighlight();

	UFUNCTION()
	void OnSave();

	UFUNCTION()
	void OnExpand();

	UFUNCTION()
	void OnCollapse();

	UFUNCTION()
	void CreateArrayItem(const FStringParam& ParamRef);

	UFUNCTION()
	void CreateRelationshipItem(const FDTDLRelationship& RelationshipRef, const FString& TwinId, bool bEditing);

	UFUNCTION()
	void AddGroup(UUserWidget* GroupWidget);

	UFUNCTION()
	void AddRelationshipItemToGroup(const FString& Key, const FString& Value, const FString& TwinId, bool bEditing, bool bUsesDropDown, bool bTwins);

	UFUNCTION()
	void SetupGroup(const FString& Name, ETwinPropertyItemType ItemType, bool bEditing);

	UFUNCTION()
	void SetupRelationshipGroup(const FDTDLRelationship& RelationshipRef, const FString& TwinId, bool bEditing);

	UPROPERTY()
	FString GroupName;

	UPROPERTY()
	TEnumAsByte<ETwinPropertyItemType> GroupItemType;

	UFUNCTION()
	void SetGroupEditable();

	UPROPERTY()
	FString _TwinId;

	UPROPERTY()
	bool bCanEditGroupItems = false;

	UFUNCTION()
	void GetLocalRelationshipList(FString& RelationshipFileName, TArray<FDTDLRelationship>& Relationships);

	UFUNCTION()
	void SaveRelationshipsToLocalFile(FString& FileName, TArray<FDTDLRelationship>& Relationships);

	UFUNCTION()
	void ToggleDeleteButton(ESlateVisibility eVisibility);

	UPROPERTY()
	FString RelationshipId;
};
