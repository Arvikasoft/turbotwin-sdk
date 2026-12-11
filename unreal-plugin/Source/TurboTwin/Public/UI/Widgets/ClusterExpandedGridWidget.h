// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "ClusterExpandedGridWidget.generated.h"

class AMarkerActor;
class ATwinActor;
struct FTwinCluster;
class UTwinIconClusterManager;
class UClusterGridItemWidget;
class UBorder;
class UVerticalBox;
class UTextBlock;
class UEditableTextBox;
class UScrollBox;
class USizeBox;

DECLARE_DELEGATE(FOnPopupMouseEnter);
DECLARE_DELEGATE(FOnPopupMouseLeave);
DECLARE_DELEGATE_RetVal_OneParam(bool, FIsClusterItemDisabled, ATwinActor*);

DECLARE_DELEGATE(FOnTwinListPicked);

/**
 * Filterable twin list: the cluster-expand popup, and the HUD rail's global
 * twin search (PopulateFromAllTwins: every twin in the cache, with or without
 * an actor). Filter matches display name and TwinId; rows show the name, id on hover.
 * A row click picks by id (ITwinInteractionInterface::TwinPickedById) and dismisses.
 * Rows are a fixed pool of MaxRows reassigned per keystroke, so a 10k-twin
 * project costs one string scan per keystroke, not 10k widgets.
 * Mouse enter/leave fire delegates for grace timer management.
 */
UCLASS()
class TURBOTWIN_API UClusterExpandedGridWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UClusterExpandedGridWidget(const FObjectInitializer& ObjectInitializer);

	/** Populate the grid from a cluster's member list. Clicking a row collapses the cluster. */
	void PopulateFromCluster(const FTwinCluster& Cluster, UTwinIconClusterManager* Manager);

	/** Populate with every twin in the core cache (global search), including twins
	 *  with no actor because they have no location. */
	void PopulateFromAllTwins();

	/** Fired after a row click; the global search closes itself on it. */
	FOnTwinListPicked OnTwinPicked;

	/** Most rows ever built; further matches are counted in the footer. */
	static constexpr int32 MaxRows = 100;

	/** Delegate fired when mouse enters the popup. */
	FOnPopupMouseEnter OnPopupMouseEnter;

	/** Delegate fired when mouse leaves the popup. */
	FOnPopupMouseLeave OnPopupMouseLeave;

	/** Optional delegate to check if a cluster item should be shown as disabled. */
	FIsClusterItemDisabled IsItemDisabledCheck;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeOnMouseEnter(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual void NativeOnMouseLeave(const FPointerEvent& InMouseEvent) override;

private:
	void BuildWidgetTree();

	/** Filter by display name or TwinId. */
	UFUNCTION()
	void HandleFilterTextChanged(const FText& Text);

	/** Reassign the row pool to the first MaxRows matches of CurrentFilter. */
	void RefreshRows();

	void HandleItemClicked();

	struct FEntry
	{
		FString TwinId;
		FString Dtmi;
		/** Null for a twin without a location (never spawned). */
		TWeakObjectPtr<ATwinActor> Twin;
		/** Lowercased "name\nid", the filter haystack. */
		FString SearchKey;
		/** Fixed row label for a non-twin marker; empty for twins, which resolve theirs live. */
		FText Label;
		/** The non-twin marker (globe project pin) this row picks; null for twins. */
		TWeakObjectPtr<AMarkerActor> Marker;
	};

	/** Index Entries, reset the filter and show the first rows. */
	void SetEntries(TArray<FEntry>&& InEntries);

	/** Model color, with the cluster manager's distance alpha when there is a manager and an actor. */
	FLinearColor ComputeItemColor(const FEntry& Entry, const FVector& CamLoc) const;

	/** Snapshot at populate time: twins spawned while the grid is open appear on reopen. */
	TArray<FEntry> Entries;

	FString CurrentFilter;

	TWeakObjectPtr<UTwinIconClusterManager> ClusterManager;

	UPROPERTY()
	TObjectPtr<UTextBlock> FooterText;

	UPROPERTY()
	TObjectPtr<UBorder> BackgroundBorder;

	UPROPERTY()
	TObjectPtr<UVerticalBox> ContentBox;

	UPROPERTY()
	TObjectPtr<UTextBlock> HeaderText;

	UPROPERTY()
	TObjectPtr<UEditableTextBox> FilterTextBox;

	UPROPERTY()
	TObjectPtr<USizeBox> ScrollSizeBox;

	UPROPERTY()
	TObjectPtr<UScrollBox> ScrollBox;

	UPROPERTY()
	TObjectPtr<UVerticalBox> ItemListBox;

	UPROPERTY()
	TArray<TObjectPtr<UClusterGridItemWidget>> GridItems;

	bool bWidgetTreeBuilt = false;
};
