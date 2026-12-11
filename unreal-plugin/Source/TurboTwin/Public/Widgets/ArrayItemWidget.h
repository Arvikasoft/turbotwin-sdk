// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/EditableTextBox.h"
#include "Components/Button.h"
#include "TurboTwinInterface.h"
#include "ArrayItemWidget.generated.h"

class UEditableTextBox;
class UButton;

UCLASS()
class TURBOTWIN_API UArrayItemWidget : public UUserWidget
{

	//General @Todo

	GENERATED_BODY()
	
protected:
	virtual void NativeConstruct() override;

private:

	UPROPERTY()
	UEditableTextBox* KeyBox;

	UPROPERTY()
	UEditableTextBox* ValueBox;

	UPROPERTY()
	UButton* DeleteItemButton;

	UFUNCTION()
	void OnButtonClick();

public:
	/** Update the key and value text. Override _Implementation in C++ child classes. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Gameplay")
	void UpdateValues(const FString& Value, const FString& Key);
	virtual void UpdateValues_Implementation(const FString& Value, const FString& Key);

	UFUNCTION()
	void HideDeleteButton();
};
