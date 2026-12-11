// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Components/Widget.h"
#include "ListToolsPanelWidget.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnSearchTextChanged_UMG, const FText&, InText);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnSearchTextCommitted_UMG, const FText&, InText, const ETextCommit::Type, InTextAction);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnButtonClicked_UMG);

/**
 * 
 */
UCLASS()
class TURBOTWIN_API UListToolsPanelWidget : public UWidget
{
	GENERATED_BODY()

private:
	TSharedPtr<SWidget> _Widget;

	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;

public:
	UListToolsPanelWidget();

	UPROPERTY(BlueprintAssignable, Category = "List Tools Panel")
	FOnButtonClicked_UMG OnRefreshButtonClicked;
	
	UPROPERTY(BlueprintAssignable, Category = "List Tools Panel")
	FOnButtonClicked_UMG OnSaveButtonClicked;

	UPROPERTY(BlueprintAssignable, Category = "List Tools Panel")
	FOnButtonClicked_UMG OnAddButtonClicked;

	UPROPERTY(BlueprintAssignable, Category = "List Tools Panel")
	FOnSearchTextChanged_UMG OnSearchTextChanged;

	UPROPERTY(BlueprintAssignable, Category = "List Tools Panel")
	FOnSearchTextCommitted_UMG OnSearchTextCommitted;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "List Tools Panel")
	bool bSearchBarVisible;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "List Tools Panel")
	bool bAddButtonVisible;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "List Tools Panel")
	bool bRefreshButtonVisible;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "List Tools Panel")
	bool bSaveButtonVisible;

	UFUNCTION(BlueprintCallable, Category = "List Tools Panel")
	void SetSearchOnlyMode(bool IsSearchOnlyMode);
};
