// Copyright 2026 Arvikasoft.


#include "Widgets/ItemGroupWidget.h"
#include "Widgets/RelationshipItemWidget.h"
#include <TwinActor.h>
#include <DigitalTwinManager.h>
#include <Kismet/GameplayStatics.h>
#include <Handlers/WorkspaceSubsystem.h>
#include "JsonHelperDTDL.h"

void UItemGroupWidget::NativeConstruct()
{
	Super::NativeConstruct();
	AddButton = (UButton*)GetWidgetFromName(TEXT("Add_Button"));
	DeleteButton = (UButton*)GetWidgetFromName(TEXT("Delete_Button"));
	HighlightButton = (UButton*)GetWidgetFromName(TEXT("Highlight_Button"));
	SaveButton = (UButton*)GetWidgetFromName(TEXT("Save_Button"));
	ExpandButton = (UButton*)GetWidgetFromName(TEXT("Expand_Button"));
	CollapseButton = (UButton*)GetWidgetFromName(TEXT("Collapse_Button"));
	GroupNameRef = (UTextBlock*)GetWidgetFromName(TEXT("Group_Name"));
	GroupNameEditRef = (UEditableTextBox*)GetWidgetFromName(TEXT("Group_Name_Edit"));

	if (AddButton != nullptr) {
		AddButton->OnClicked.AddDynamic(this, &UItemGroupWidget::OnAdd);
	}

	if (DeleteButton != nullptr) {
		DeleteButton->OnClicked.AddDynamic(this, &UItemGroupWidget::OnDelete);
	}

	if (HighlightButton != nullptr) {
		HighlightButton->OnClicked.AddDynamic(this, &UItemGroupWidget::OnHighlight);
	}

	if (SaveButton != nullptr) {
		SaveButton->OnClicked.AddDynamic(this, &UItemGroupWidget::OnSave);
	}

	if (ExpandButton != nullptr) {
		ExpandButton->OnClicked.AddDynamic(this, &UItemGroupWidget::OnExpand);
	}

	if (CollapseButton != nullptr) {
		CollapseButton->OnClicked.AddDynamic(this, &UItemGroupWidget::OnCollapse);
	}

	bListVisible = false;
}

void UItemGroupWidget::OnAdd()
{
	if (GroupItemType == ETwinPropertyItemType::ArrayItem) {
		FStringParam StringParam;
		CreateArrayItem(StringParam);
	}
	else if (GroupItemType == ETwinPropertyItemType::MapItem) {
		FStringParam StringParam;
		StringParam.ValueName = "Key";
		CreateArrayItem(StringParam);
	}
	else if (GroupItemType == ETwinPropertyItemType::RelationshipItem) {
		if (ItemGroupWidgetClass) {
			FDTDLRelationship Relationship;
			Relationship.SourceId = _TwinId;
			UUserWidget* ItemGroupWidget = CreateWidget(this, ItemGroupWidgetClass);
			UItemGroupWidget* ItemGroup = Cast<UItemGroupWidget>(ItemGroupWidget);
			SetupGroup("Outgoing Relationships", ETwinPropertyItemType::RelationshipItem, true);
			
			if (ItemGroup != nullptr) {
				ItemGroup->SetupRelationshipGroup(Relationship, _TwinId, true);
				ItemGroup->SetGroupEditable();
			}

			ItemListRef = (UVerticalBox*)GetWidgetFromName(TEXT("Item_List"));
			if (ItemListRef != nullptr) {
				ItemListRef->AddChild(ItemGroup);
			}
		}
	}
}

void UItemGroupWidget::OnDelete()
{
	FString RelationshipFileName;
	TArray<FDTDLRelationship> Relationships;

	/*GroupNameEditRef = (UEditableTextBox*)GetWidgetFromName(TEXT("Group_Name_Edit"));
	if (GroupNameEditRef != nullptr) {
		RelationshipId = GroupNameEditRef->Text.ToString();
	}*/

	GetLocalRelationshipList(RelationshipFileName, Relationships);

	int32 Index = -1;
	for (int32 i = 0; i < Relationships.Num(); i++) {
		FDTDLRelationship Rel = Relationships[i];
		if (Rel.RelationshipId == RelationshipId) {
			Index = i;
		}
	}

	if (Index > -1) {
		Relationships.RemoveAt(Index);
	}

	//SaveRelationshipsToLocalFile(RelationshipFileName, Relationships);
	this->RemoveFromParent();
}

void UItemGroupWidget::OnHighlight()
{
	AActor* Actor = UGameplayStatics::GetActorOfClass(this, ADigitalTwinManager::StaticClass());
	ADigitalTwinManager* DTManager = Cast<ADigitalTwinManager>(Actor);
	if (DTManager) {
		ATwinActor* TwinActor = DTManager->GetTwinActorByTwinId(_TwinId);
		if (TwinActor) {
			ItemListRef = (UVerticalBox*)GetWidgetFromName(TEXT("Item_List"));
			if (ItemListRef) {
				URelationshipItemWidget* RelItemWidget = Cast<URelationshipItemWidget>(ItemListRef->GetChildAt(1));
				if (RelItemWidget) {
					FString TargetId = RelItemWidget->GetValue();
					if (TargetId.Len() > 0) {
						TwinActor->VisualizeRelationship(TargetId);
					}
				}
			}
		}
	}
}

void UItemGroupWidget::OnSave()
{
	SaveButton = (UButton*)GetWidgetFromName(TEXT("Save_Button"));
	if (SaveButton) {
		SaveButton->SetVisibility(ESlateVisibility::Collapsed);
	}

	FString TargetId;
	FString RelationshipName;

	ItemListRef = (UVerticalBox*)GetWidgetFromName(TEXT("Item_List"));
	if (ItemListRef != nullptr) {
		URelationshipItemWidget* RelationshipNameWidget = Cast<URelationshipItemWidget>(ItemListRef->GetChildAt(0));
		URelationshipItemWidget* TargetWidget = Cast<URelationshipItemWidget>(ItemListRef->GetChildAt(1));

		RelationshipNameWidget->SaveValues();
		RelationshipNameWidget->ToggleEditing(false, false, _TwinId, false);

		TargetWidget->SaveValues();
		TargetWidget->ToggleEditing(false, false, _TwinId, false);

		RelationshipName = RelationshipNameWidget->GetValue();
		TargetId = TargetWidget->GetValue();
	}

	FString RelationshipFileName;
	TArray<FDTDLRelationship> Relationships;
	
	GetLocalRelationshipList(RelationshipFileName, Relationships);
	
	FDTDLRelationship NewRel;
	GroupNameEditRef = (UEditableTextBox*)GetWidgetFromName(TEXT("Group_Name_Edit"));
	if (GroupNameEditRef != nullptr) {
		NewRel.RelationshipId = GroupNameEditRef->GetText().ToString();
	}
	NewRel.SourceId = _TwinId;
	NewRel.TargetId = TargetId;
	NewRel.RelationshipName = RelationshipName;

	bool bFound = false;
	for (FDTDLRelationship Rel : Relationships) {
		if (Rel.RelationshipId == NewRel.RelationshipId) {
			bFound = true;
		}
	}
			
	if (bFound) {
		NewRel.RelationshipId = NewRel.RelationshipId + FString::FromInt(FMath::RandRange(1000, 9999));
	}

	if (NewRel.RelationshipId == "New Relationship") {
		NewRel.RelationshipId = "Relationship_";
	}
	NewRel.RelationshipId = NewRel.RelationshipId + FString::FromInt(FMath::RandRange(1000, 9999));

	Relationships.Add(NewRel);

	//SaveRelationshipsToLocalFile(RelationshipFileName, Relationships);
}

void UItemGroupWidget::OnExpand()
{
	CollapseButton->SetVisibility(ESlateVisibility::Visible);
	ExpandButton->SetVisibility(ESlateVisibility::Collapsed);
	ItemListRef = (UVerticalBox*)GetWidgetFromName(TEXT("Item_List"));
	bListVisible = true;
	if (ItemListRef != nullptr) {
		ItemListRef->SetVisibility(ESlateVisibility::Visible);
	}
}

void UItemGroupWidget::OnCollapse()
{
	CollapseButton->SetVisibility(ESlateVisibility::Collapsed);
	ExpandButton->SetVisibility(ESlateVisibility::Visible);
	ItemListRef = (UVerticalBox*)GetWidgetFromName(TEXT("Item_List"));
	bListVisible = false;
	if (ItemListRef != nullptr) {
		ItemListRef->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UItemGroupWidget::CreateArrayItem(const FStringParam& ParamRef)
{
	ItemListRef = (UVerticalBox*)GetWidgetFromName(TEXT("Item_List"));
	if (ItemListRef != nullptr) {
		UUserWidget* ArrayItemWidget = CreateWidget(this, ArrayItemWidgetClass);
		UArrayItemWidget* ArrayItem = Cast<UArrayItemWidget>(ArrayItemWidget);
		if (ArrayItem != nullptr) {
			ArrayItem->UpdateValues(ParamRef.Value, ParamRef.ValueName);
			ItemListRef->AddChild(ArrayItem);
		}
	}
}

void UItemGroupWidget::CreateRelationshipItem(const FDTDLRelationship& RelationshipRef, const FString& TwinId, bool bEditing)
{
	_TwinId = TwinId;
	AddRelationshipItemToGroup("Relationship Name", RelationshipRef.RelationshipName, TwinId, bEditing, bEditing, false);
	if (RelationshipRef.Type == "Incoming") {
		AddRelationshipItemToGroup("SourceId", RelationshipRef.SourceId, TwinId, bEditing, bEditing, true); // Uses DropDown = Editing
	}
	else {
		AddRelationshipItemToGroup("TargetId", RelationshipRef.TargetId, TwinId, bEditing, bEditing, true); // Uses DropDown = Editing
	}
}

void UItemGroupWidget::AddGroup(UUserWidget* GroupWidget)
{
	ItemListRef = (UVerticalBox*)GetWidgetFromName(TEXT("Item_List"));
	if (ItemListRef != nullptr) {
		ItemListRef->AddChild(GroupWidget);
	}
}

void UItemGroupWidget::AddRelationshipItemToGroup(const FString& Key, const FString& Value, const FString& TwinId, bool bEditing, bool bUsesDropDown, bool bTwins)
{
	_TwinId = TwinId;
	ItemListRef = (UVerticalBox*)GetWidgetFromName(TEXT("Item_List"));
	if (ItemListRef != nullptr) {
		URelationshipItemWidget* RelationshipItemWidget = NewObject<URelationshipItemWidget>(this, URelationshipItemWidget::StaticClass());
		ItemListRef->AddChild(RelationshipItemWidget);
		RelationshipItemWidget->Init(Key, Value, TwinId, bEditing, bUsesDropDown, bTwins);
	}
}

void UItemGroupWidget::SetupGroup(const FString& Name, ETwinPropertyItemType ItemType, bool bEditing)
{
	GroupNameRef = (UTextBlock*)GetWidgetFromName(TEXT("Group_Name"));
	GroupItemType = ItemType;
	GroupName = Name;
	if (GroupNameRef != nullptr) {
		GroupNameRef->SetText(FText::FromString(Name));
	}

	/*DeleteButton = (UButton*)GetWidgetFromName(TEXT("Delete_Button"));
	if (DeleteButton) {
		DeleteButton->SetVisibility(ESlateVisibility::Collapsed);
	}*/

	if (!bEditing) {
		AddButton = (UButton*)GetWidgetFromName(TEXT("Add_Button"));
		if (AddButton != nullptr) {
			AddButton->SetVisibility(ESlateVisibility::Collapsed);
		}
	}

	//	/*SaveButton = (UButton*)GetWidgetFromName(TEXT("Save_Button"));
	//	if (SaveButton != nullptr) {
	//		SaveButton->SetVisibility(ESlateVisibility::Collapsed);
	//	}*/
	//}

	/*DeleteButton = (UButton*)GetWidgetFromName(TEXT("Delete_Button"));
	if (DeleteButton) {
		DeleteButton->SetVisibility(ESlateVisibility::Visible);
	}*/

	//bCanEditGroupItems = bEditing;
}

void UItemGroupWidget::SetupRelationshipGroup(const FDTDLRelationship& RelationshipRef, const FString& TwinId, bool bEditing)
{
	_TwinId = TwinId;
	GroupNameRef = (UTextBlock*)GetWidgetFromName(TEXT("Group_Name"));
	GroupName = RelationshipRef.RelationshipId;
	RelationshipId = RelationshipRef.RelationshipId;
	GroupItemType = ETwinPropertyItemType::RelationshipItem;
	if (GroupNameRef != nullptr) {
		GroupNameRef->SetText(FText::FromString(RelationshipRef.RelationshipName + "_" + RelationshipRef.TargetId));
		CreateRelationshipItem(RelationshipRef, TwinId, bEditing);
	}

	AddButton = (UButton*)GetWidgetFromName(TEXT("Add_Button"));
	if (AddButton) {
		AddButton->SetVisibility(ESlateVisibility::Collapsed);
	}
	
	DeleteButton = (UButton*)GetWidgetFromName(TEXT("Delete_Button"));
	if (DeleteButton) {
		if (bEditing) {
			DeleteButton->SetVisibility(ESlateVisibility::Visible);
		}
		else {
			DeleteButton->SetVisibility(ESlateVisibility::Collapsed);
		}
	}

	HighlightButton = (UButton*)GetWidgetFromName(TEXT("Highlight_Button"));
	if (HighlightButton) {
		HighlightButton->SetVisibility(ESlateVisibility::Visible);
	}

	if (bEditing && bCanEditGroupItems) {
		SaveButton = (UButton*)GetWidgetFromName(TEXT("Save_Button"));
		if (SaveButton) {
			SaveButton->SetVisibility(ESlateVisibility::Visible);
		}
	}
}

void UItemGroupWidget::SetGroupEditable()
{
	GroupNameEditRef = (UEditableTextBox*)GetWidgetFromName(TEXT("Group_Name_Edit"));
	if (GroupNameEditRef) {
		GroupNameEditRef->SetVisibility(ESlateVisibility::Visible);
		//GroupNameEditRef->SetText(FText::FromString("Relationship_x"));
	}

	GroupNameRef = (UTextBlock*)GetWidgetFromName(TEXT("Group_Name"));
	if (GroupNameRef) {
		GroupNameRef->SetVisibility(ESlateVisibility::Collapsed);
	}

	SaveButton = (UButton*)GetWidgetFromName(TEXT("Save_Button"));
	if (SaveButton != nullptr) {
		SaveButton->SetVisibility(ESlateVisibility::Visible);
	}
}

void UItemGroupWidget::GetLocalRelationshipList(FString& RelationshipFileName, TArray<FDTDLRelationship>& Relationships)
{
	UWorkspaceSubsystem* WorkSubsystem = GEngine->GetEngineSubsystem<UWorkspaceSubsystem>();
	if (WorkSubsystem) {
		bool bDirFound;
		FString RelationshipFileContent;
		RelationshipFileName = UWorkspaceUtility::GetWorkspaceDir(EDataSource::STDB, EDTDLType::Twin, bDirFound) + "\\Relationships\\" + _TwinId + ".json";
		UE_LOG(LogTemp, Warning, TEXT("Relationship file name: %s"), *RelationshipFileName);
		if (bDirFound) {
			FFileHelper::LoadFileToString(RelationshipFileContent, *RelationshipFileName);
			JsonHelperDTDL::GetRelationshipListFromJson(RelationshipFileContent, "value", Relationships, true);
		}
	}
}

void UItemGroupWidget::SaveRelationshipsToLocalFile(FString& FileName, TArray<FDTDLRelationship>& Relationships)
{
	FString JSONOutput;
	TSharedPtr<FJsonObject> RequestObj = MakeShareable(new FJsonObject);
	TArray<TSharedPtr<FJsonValue>> Rels;

	for (FDTDLRelationship& Rel : Relationships)
	{
		TSharedPtr<FJsonObject> RelBody = MakeShareable(new FJsonObject);
		RelBody->SetStringField(TEXT("$relationshipId"), Rel.RelationshipId);
		RelBody->SetStringField(TEXT("$sourceId"), Rel.SourceId);
		RelBody->SetStringField(TEXT("$relationshipName"), Rel.RelationshipName);
		RelBody->SetStringField(TEXT("$targetId"), Rel.TargetId);
		RelBody->SetBoolField(TEXT("$writable"), Rel.Writable);
		TSharedRef<FJsonValueObject> RelBodyObject = MakeShareable(new FJsonValueObject(RelBody));
		Rels.Add(RelBodyObject);
	}

	RequestObj->SetArrayField(TEXT("value"), Rels);

	TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&JSONOutput);
	FJsonSerializer::Serialize(RequestObj.ToSharedRef(), Writer);

	FFileHelper::SaveStringToFile(JSONOutput, *FileName);
}

void UItemGroupWidget::ToggleDeleteButton(ESlateVisibility eVisibility)
{
	DeleteButton = (UButton*)GetWidgetFromName(TEXT("Delete_Button"));
	if (DeleteButton) {
		DeleteButton->SetVisibility(eVisibility);
	}
}