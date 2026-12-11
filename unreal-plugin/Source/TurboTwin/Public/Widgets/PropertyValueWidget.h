// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/TextBlock.h"
#include "Components/EditableText.h"
#include "Components/SpinBox.h"
#include "Components/Image.h"
#include "Components/ComboBoxString.h"
#include "PropertyValueWidget.generated.h"

class UTextBlock;
class UEditableText;
class USpinBox;
class UComboBoxString;

UCLASS()
class TURBOTWIN_API UPropertyValueWidget : public UUserWidget
{

	//General @Todo

	GENERATED_BODY()
	
public:
	virtual void NativeConstruct() override;

	UPROPERTY()
	UEditableText* ValueEdit;

	UPROPERTY()
	USpinBox* TimerValueEdit;

	UPROPERTY()
	UTextBlock* ValueName;

	UPROPERTY()
	UImage* ChangeIndicator;

	UPROPERTY(BlueprintReadWrite, Category = "UI")
	bool IsDarkCPlusPlus = false;

	UPROPERTY(BlueprintReadWrite, Category = "Diff")
	bool _IsForDiff = false;

	UPROPERTY(BlueprintReadWrite, Category = "Diff")
	bool _IsForDiffBefore = false;

	UPROPERTY(BlueprintReadWrite, Category = "UI")
	bool _IsEditorMode = false;

	UPROPERTY()
	FString Schema;

	UPROPERTY()
	UComboBoxString* ValueCombo;

	UFUNCTION()
	void SetupWidget(const FString& PropName, const FString& PropValue, const FString& ComponentName, bool bIsCombo, 
				bool IsDark, bool bNoEditing, float TimerValue, bool bIsForDiff, bool bIsForDiffBefore, bool bIsEditorMode);

	UFUNCTION()
	void FillCombo(const TArray<FString>& ComboValues);

	UFUNCTION()
	void GetData(FString& DataName, FString& DataValue, FString& ValueSchema);

	UFUNCTION()
	float GetTimerValue();
};
