// Copyright 2026 Arvikasoft.


#include "Widgets/PropertyValueWidget.h"

//#if WITH_EDITOR
//#include "BaseWidgetBlueprint.h"
//#include "Blueprint/WidgetBlueprintGeneratedClass.h"
//#include "Editor/UMGEditor/Public/WidgetBlueprint.h"
//#include "Blueprint/WidgetTree.h"
//#include "Components/TextBlock.h"
//#include "Kismet2/BlueprintEditorUtils.h"
//#endif

void UPropertyValueWidget::NativeConstruct()
{
	Super::NativeConstruct();

//#if WITH_EDITOR
//	UWidgetBlueprintGeneratedClass* WidgetGeneratedClass = Cast<UWidgetBlueprintGeneratedClass>(GetClass());
//	UPackage* Package = WidgetGeneratedClass->GetPackage();
//	UWidgetBlueprint* RootAsset = Cast<UWidgetBlueprint>(Package->FindAssetInPackage());
//
//	DesignSizeMode = EDesignPreviewSizeMode::Desired;
//
//	UTextBlock* Text = RootAsset->WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), FName("PropertyName"));
//	RootAsset->Modify();
//	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(RootAsset);
//#endif
}

void UPropertyValueWidget::FillCombo(const TArray<FString>& ComboValues)
{
	ValueCombo = (UComboBoxString*)GetWidgetFromName(TEXT("Value_Combo"));
	if (ValueCombo != nullptr) {
		for (FString value : ComboValues) {
			ValueCombo->AddOption(value);
		}
	}
}

void UPropertyValueWidget::GetData(FString& DataName, FString& DataValue, FString& ValueSchema)
{
	ValueEdit = (UEditableText*)GetWidgetFromName(TEXT("Value_Edit"));
	ValueName = (UTextBlock*)GetWidgetFromName(TEXT("Value_Name"));
	ValueCombo = (UComboBoxString*)GetWidgetFromName(TEXT("Value_Combo"));

	if (ValueName != nullptr) {
		DataName = ValueName->GetText().ToString();
	}

	if (ValueEdit != nullptr) {
		DataValue = ValueEdit->GetText().ToString();
	}

	ValueSchema = Schema;
}

float UPropertyValueWidget::GetTimerValue()
{
	TimerValueEdit = (USpinBox*)GetWidgetFromName(TEXT("PollTimer"));
	if (TimerValueEdit)
		return TimerValueEdit->GetValue();
	return 0.0f;
}

void UPropertyValueWidget::SetupWidget(const FString& PropName, const FString& PropValue, const FString& ComponentName, bool bIsCombo, 
				bool IsDark, bool bNoEditing, float TimerValue, bool bIsForDiff, bool bIsForDiffBefore, bool bIsEditorMode)
{
	IsDarkCPlusPlus = IsDark;
	_IsForDiff = bIsForDiff;
	_IsForDiffBefore = bIsForDiffBefore;
	_IsEditorMode = bIsEditorMode;
	ValueEdit = (UEditableText*)GetWidgetFromName(TEXT("Value_Edit"));
	ValueName = (UTextBlock*)GetWidgetFromName(TEXT("Value_Name"));
	ValueCombo = (UComboBoxString*)GetWidgetFromName(TEXT("Value_Combo"));
	TimerValueEdit = (USpinBox*)GetWidgetFromName(TEXT("PollTimer"));
	ChangeIndicator = (UImage*)GetWidgetFromName(TEXT("ChangeIndicatorImage"));

	if (ChangeIndicator && _IsForDiff)
	{
		ChangeIndicator->SetVisibility(ESlateVisibility::Visible);
	}

	if (TimerValueEdit != nullptr) {
		TimerValueEdit->SetValue(TimerValue);
	}

	if (ComponentName == "") {
		if (ValueName != nullptr) {
			ValueName->SetText(FText::FromString(PropName));
			ValueName->SetToolTipText(FText::FromString(PropName));
		}

		if (ValueEdit != nullptr) {
			//ValueEdit->SetIsReadOnly(bNoEditing);
			ValueEdit->SetText(FText::FromString(PropValue));
			ValueEdit->SetToolTipText(FText::FromString(PropValue));
		}
	}
	else {
		if (ValueName != nullptr) {
			FString CompLabel = ComponentName;
			ValueName->SetText(FText::FromString("Comp: " + CompLabel));
			ValueName->SetToolTipText(FText::FromString("Comp: " + CompLabel));
			if (ValueEdit != nullptr) {
				ValueEdit->SetVisibility(ESlateVisibility::Collapsed);
			}
		}
	}

	if (bIsCombo) {
		if (ValueEdit != nullptr) {
			ValueEdit->SetVisibility(ESlateVisibility::Collapsed);
		}
		if (ValueCombo != nullptr) {
			//ValueCombo->SetIsEnabled(bNoEditing);
			ValueCombo->SetVisibility(ESlateVisibility::Visible);
			ValueCombo->SetSelectedOption(PropValue);
			ValueCombo->SetToolTipText(FText::FromString(PropValue));
		}
	}
	else {
		if (ValueEdit != nullptr) {
			//ValueEdit->SetIsReadOnly(bNoEditing);
			ValueEdit->SetVisibility(ESlateVisibility::Visible);
		}
		if (ValueCombo != nullptr) {
			ValueCombo->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
}