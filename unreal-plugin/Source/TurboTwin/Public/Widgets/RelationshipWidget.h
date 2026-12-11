// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Components/Widget.h"
#include "ModuleBindings/Types/TTcTwinRelationshipInstanceType.g.h"
#include "ModuleBindings/Types/TTcDtdlRelationshipType.g.h"
#include "TwinRelationshipCapsule.h"
#include "RelationshipWidget.generated.h"

USTRUCT(BlueprintType)
struct TURBOTWIN_API FRelationshipsContainer
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "Relationship Widget", Meta = (ExposeOnSpawn = true))
	TArray<FTTcTwinRelationshipInstanceType> Relationships;
};

DECLARE_DELEGATE(FOnRefreshComboBox);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnRelationshipsUpdated, FString, ConnectionName, FString, DigitalTwinId, FRelationshipsContainer, UpdatedRelationships);

/**
 * 
 */
UCLASS()
class TURBOTWIN_API URelationshipWidget : public UWidget
{
	GENERATED_BODY()

private:

	TSharedPtr<SWidget> _Widget;
	TSharedPtr<SExpandableArea> _IncomingArea;
	TSharedPtr<SExpandableArea> _OutgoingArea;
	TSharedPtr<SListView<TSharedPtr<URelationshipCapsule>>> _IncomingList;
	TSharedPtr<SListView<TSharedPtr<URelationshipCapsule>>> _OutgoingList;
	TArray<TSharedPtr<URelationshipCapsule>>  _IncomingRelationships;
	TArray<TSharedPtr<URelationshipCapsule>>  _OutgoingRelationships;
	TArray<TSharedPtr<FString>>  _TargetTwinComboBoxList;
	TArray<TSharedPtr<FString>>  _RelationshipComboBoxList;
	FLinearColor _LabelBackground5PercentWhite;
	FLinearColor _Transparent;
	FString _SelectedRelationshipID;
	TArray<FTTcTwinRelationshipInstanceType> _Relationships;
	FString _ConnectionName;
	FString _DigitalTwinID;
	FString _ModelDtmi;
	TArray<FTTcDtdlRelationshipType> _AvailableRelationships;

	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;
	TSharedRef<ITableRow> HandleOnListViewGenerateRow(TSharedPtr<URelationshipCapsule> Item, const TSharedRef<STableViewBase>& OwnerTable);
	TSharedRef<SHorizontalBox> GetHeaderSection(TSharedPtr<URelationshipCapsule> Item, const TSharedRef<STableViewBase>& OwnerTable);
	void FillRelationshipNameComboBox();
	void FillTargetTwinComboBox(const FString& TargetDtmi);
	FString GetTargetDtmiForRelationshipName(const FString& RelationshipName) const;
	FReply OnAddButtonClicked();
	void OnTwinHighlightButtonClicked(TSharedPtr<URelationshipCapsule> Item, const TSharedRef<STableViewBase>& OwnerTable);
	void OnRelationshipDeleteButtonClicked(TSharedPtr<URelationshipCapsule> Item, const TSharedRef<STableViewBase>& OwnerTable);
	void OnRelationshipSaveButtonClicked(TSharedPtr<URelationshipCapsule> Item, const TSharedRef<STableViewBase>& OwnerTable);
	TArray<FTTcTwinRelationshipInstanceType> GetUiModifiedRelationships();
	static FString TimestampToFormattedString(const FSpacetimeDBTimestamp& Timestamp);

public:
	URelationshipWidget();
	
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "Relationship Widget", Meta = (ExposeOnSpawn = true))
	FButtonStyle ButtonStyle;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "Relationship Widget", Meta = (ExposeOnSpawn = true))
	FString TwinIdToIgnore;

	UFUNCTION(BlueprintCallable, Category = "Relationship Widget")
	TArray<FTTcTwinRelationshipInstanceType> FetchRelationships(
		UPARAM(DisplayName = "Connection Name") const FString& InConnectionName,
		UPARAM(DisplayName = "Digital Twin ID") const FString& InDigitalTwinID,
		UPARAM(DisplayName = "Model DTMI") const FString& InModelDtmi = TEXT(""));

	UFUNCTION(BlueprintCallable, Category = "Relationship Widget")
	void PopulateRelationships(
		UPARAM(DisplayName = "Relationships") const TArray<FTTcTwinRelationshipInstanceType>& InRelationships
		);

	// Called after relationship/target twin combo box refresh
	FOnRefreshComboBox OnRefreshComboBox;

	UPROPERTY(BlueprintAssignable, Category = "Relationship Widget")
	FOnRelationshipsUpdated OnRelationshipsUpdated;

	/** Get the number of available relationship definitions for the model (including inherited) */
	UFUNCTION(BlueprintCallable, Category = "Relationship Widget")
	int32 GetAvailableRelationshipDefsCount() const { return _AvailableRelationships.Num(); }

	/** Get the number of incoming relationships for this twin */
	UFUNCTION(BlueprintCallable, Category = "Relationship Widget")
	int32 GetIncomingRelationshipCount() const { return _IncomingRelationships.Num(); }

	/** Show or hide the outgoing relationships section */
	UFUNCTION(BlueprintCallable, Category = "Relationship Widget")
	void SetOutgoingAreaVisible(bool bVisible);

	/** Show or hide the incoming relationships section */
	UFUNCTION(BlueprintCallable, Category = "Relationship Widget")
	void SetIncomingAreaVisible(bool bVisible);
};
