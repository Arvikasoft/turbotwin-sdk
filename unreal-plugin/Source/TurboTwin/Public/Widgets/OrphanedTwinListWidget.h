// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Components/Widget.h"
#include "TwinActor.h"
#include "OrphanedTwinListWidget.generated.h"

class ADigitalTwinManager;

/**
 * 
 */

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnUpdateTwinsLocallyRequested);

UCLASS()
class TURBOTWIN_API UOrphanedTwinListWidget : public UWidget
{
	GENERATED_BODY()

public:
	UOrphanedTwinListWidget();
	void CheckForUndeterminedCheckStateOfDeleteAllCheckBox();

	UFUNCTION(BlueprintCallable, Category = "TurboTwin|UI")
	void RefreshList();

	UPROPERTY(BlueprintAssignable, Category = "Events")
	FOnUpdateTwinsLocallyRequested OnUpdateTwinsLocallyRequested;
	
private:
	TSharedPtr<SWidget> _Widget;
	TSharedPtr<SCheckBox> _SelectAllCheckBox;
	TSharedPtr<SButton> _RefreshListButton;
	TSharedPtr<SButton> _DeleteSelectedButton;
	TSharedPtr<SListView<TSharedPtr<FString>>> _ListView;
	TArray<TSharedPtr<FString>> _Entries;
	TMap <FString, ATwinActor*> _TwinActorNameReferenceMap;
	TMap <FString, bool> _TwinActorIsCheckedMap;
	ADigitalTwinManager* _DigitalTwinManager;

	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;
	void HandleSelectAllCheckBoxCheckStateChanged(ECheckBoxState CheckBoxState);
	FReply HandleRefreshButtonClicked();
	FReply HandleDeleteButtonClicked();
	TSharedRef<ITableRow> HandleOnListViewGenerateRow(TSharedPtr<FString> Item, const TSharedRef<STableViewBase>& OwnerTable);
	bool AreAllCheckBoxesCheckedOrUnchecked();
	void UpdateListItemsSelectedState();
	FReply Test(TSharedPtr<FString, ESPMode::ThreadSafe> Item) const;
};