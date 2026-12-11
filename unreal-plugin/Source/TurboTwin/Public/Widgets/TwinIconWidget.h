// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/Button.h"
#include "ModuleBindings/Types/TTcDigitalTwinType.g.h"
#include "TwinIconWidget.generated.h"

class UButton;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTextFetched, FText, Text);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnSelectRequested, bool, IsSelected);

UCLASS()
class TURBOTWIN_API UTwinIconWidget : public UUserWidget
{

	//General @Todo

	GENERATED_BODY()

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry,
		const FPointerEvent& InMouseEvent) override;

public:
	UPROPERTY()
	UButton* IconButton;

	UFUNCTION()
	void OnTwinClicked();

	UPROPERTY()
	FTTcDigitalTwinType TwinRef;

	UFUNCTION(BlueprintCallable, Category = "Setup")
	void SetTwinRef(const FTTcDigitalTwinType& Twin);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Setup")
	AActor* ParentTwinActor;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "UI")
	bool IsSelected = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "UI")
	FText TwinName;

	UFUNCTION(BlueprintImplementableEvent, Category = "UI")
	void SetCustomTooltip(const FText& CustomTooltipText);

	UFUNCTION(BlueprintImplementableEvent, Category = "UI")
	void OnIconRightClicked();

	UPROPERTY(BlueprintAssignable, Category = "UI")
	FTextFetched OnTwinNameFetched;

	UPROPERTY(BlueprintAssignable, Category = "UI")
	FOnSelectRequested OnSelectRequested;

	UFUNCTION(BlueprintCallable, Category = "UI")
	void ButtonClicked(bool bSelected);
};
