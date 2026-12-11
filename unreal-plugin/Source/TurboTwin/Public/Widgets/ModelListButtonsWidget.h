// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Components/Widget.h"
#include "ModelListButtonsWidget.generated.h"

/**
 * 
 */
UCLASS()
class TURBOTWIN_API UModelListButtonsWidget : public UWidget
{
	GENERATED_BODY()
	
private:
	DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnButtonClicked);

public:
	UPROPERTY(BlueprintAssignable, Category = "Model List Buttons")
	FOnButtonClicked OnAddBaseModelButtonClicked;

	UPROPERTY(BlueprintAssignable, Category = "Model List Buttons")
	FOnButtonClicked OnAddComponentButtonClicked;
	
	UFUNCTION(BlueprintCallable, Category = "Model List Buttons")
	void SetVisibilityOfAddBaseModelButton(bool bVisible);

	UFUNCTION(BlueprintCallable, Category = "Model List Buttons")
	void SetVisibilityOfAddComponentButton(bool bVisible);


private:
	TSharedPtr<SWidget> _Widget;
	TSharedPtr<SButton> _AddComponentButton;
	TSharedPtr<SButton> _AddBaseModelButton;

	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;
};
