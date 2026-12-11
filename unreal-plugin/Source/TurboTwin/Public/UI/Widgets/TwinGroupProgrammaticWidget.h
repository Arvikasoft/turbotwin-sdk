// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TwinSearchInterface.h"
#include "StructsEnums/UIStructsEnums.h"
#include "StructsEnums/DTDLModel.h"
#include "StructsEnums/STDBTypeHolder.h"
#include "ModuleBindings/Types/TTcDigitalTwinType.g.h"
#include "Components/Border.h"
#include "Components/VerticalBox.h"
#include "Components/HorizontalBox.h"
#include "Components/Button.h"
#include "Components/CheckBox.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Components/RichTextBlock.h"
#include "Components/Spacer.h"
#include "TwinGroupProgrammaticWidget.generated.h"

class UTwinItemProgrammaticWidget;

// Delegate signatures
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnListToggledDelegate, bool, bListVisible);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FTwinGroupOnSelectModelDelegate);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FTwinGroupOnTwinEditedDelegate, const FString&, TwinId, bool, bNew);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTwinGroupOnCreateNewTwinDelegate, const FString&, ModelId);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FTwinGroupOnDuplicateTwinDelegate, const FString&, TwinId, const FString&, Dtmi);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FTwinGroupOnNewTwinAddedDelegate, const FString&, TwinId, const FString&, Dtmi);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FTwinGroupOnRequestEditTwinInPlaceDelegate, const FString&, TwinId, const FString&, Dtmi);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTwinGroupOnTwinItemClickedDelegate, const FString&, TwinId);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTwinGroupOnExpandedDelegate, const FString&, ModelDtmi);

/**
 * Fully programmatic C++ version of WBP_TwinGroup.
 * Creates all widgets in code without requiring a Blueprint asset.
 */
UCLASS(BlueprintType, Blueprintable)
class TURBOTWIN_API UTwinGroupProgrammaticWidget : public UUserWidget, public ITwinSearchInterface
{
    GENERATED_BODY()

public:
    UTwinGroupProgrammaticWidget(const FObjectInitializer& ObjectInitializer);

    // ====== Delegates ======

    UPROPERTY(BlueprintAssignable, Category = "TwinGroup|Events")
    FOnListToggledDelegate OnListToggled;

    UPROPERTY(BlueprintAssignable, Category = "TwinGroup|Events")
    FTwinGroupOnSelectModelDelegate OnSelectModel;

    UPROPERTY(BlueprintAssignable, Category = "TwinGroup|Events")
    FTwinGroupOnTwinEditedDelegate OnTwinEdited;

    UPROPERTY(BlueprintAssignable, Category = "TwinGroup|Events")
    FTwinGroupOnCreateNewTwinDelegate OnCreateNewTwin;

    UPROPERTY(BlueprintAssignable, Category = "TwinGroup|Events")
    FTwinGroupOnDuplicateTwinDelegate OnDuplicateTwin;

    UPROPERTY(BlueprintAssignable, Category = "TwinGroup|Events")
    FTwinGroupOnNewTwinAddedDelegate OnNewTwinAdded;

    UPROPERTY(BlueprintAssignable, Category = "TwinGroup|Events")
    FTwinGroupOnRequestEditTwinInPlaceDelegate OnRequestEditTwinInPlace;

    UPROPERTY(BlueprintAssignable, Category = "TwinGroup|Events")
    FTwinGroupOnTwinItemClickedDelegate OnTwinItemClicked;

    UPROPERTY(BlueprintAssignable, Category = "TwinGroup|Events")
    FTwinGroupOnExpandedDelegate OnGroupExpanded;

    // ====== Variables ======

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TwinGroup")
    FDTDLModel ModelRef;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TwinGroup", meta = (ExposeOnSpawn = "true"))
    bool bIsDark = false;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TwinGroup")
    FString PropertyName;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TwinGroup", meta = (ExposeOnSpawn = "true"))
    bool bIsEditorMode = false;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TwinGroup")
    FString GroupId;

    UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "TwinGroup")
    FString FullModelId;

    UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "TwinGroup")
    FString SelectedTwinId;

    UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "TwinGroup", meta = (ExposeOnSpawn = "true"))
    float DelayDuration = 0.00001f;

    /** Number of changed twins in this group (shown when collapsed) */
    UPROPERTY(BlueprintReadWrite, Category = "TwinGroup")
    int32 ChangeCount = 0;

    // ====== Functions ======

    UFUNCTION(BlueprintCallable, Category = "TwinGroup")
    void SetParams(const FTwinGroup& TwinGroupRef);

    UFUNCTION(BlueprintCallable, Category = "TwinGroup")
    void AddNewTwinToList(const FTTcDigitalTwinType& Twin, const FString& InGroupId);

    UFUNCTION(BlueprintCallable, Category = "TwinGroup")
    bool SelectTwinItem(const FString& TwinId);

    UFUNCTION(BlueprintCallable, Category = "TwinGroup")
    bool SelectTwinByTwinId(const FString& TwinId);

    UFUNCTION(BlueprintCallable, Category = "TwinGroup")
    void DeselectAllTwinItems();

    /** Remove a specific twin item from the list by TwinId (without full refresh) */
    UFUNCTION(BlueprintCallable, Category = "TwinGroup")
    bool RemoveTwinItem(const FString& TwinId);

    UFUNCTION(BlueprintCallable, Category = "TwinGroup")
    void ToggleTwinList();

    UFUNCTION(BlueprintCallable, Category = "TwinGroup")
    void ExpandGroup();

    UFUNCTION(BlueprintCallable, Category = "TwinGroup")
    void CollapseGroup();

    /** Set the change count badge (shown when group is collapsed) */
    UFUNCTION(BlueprintCallable, Category = "TwinGroup")
    void SetChangeCount(int32 InCount);

    // ITwinSearchInterface implementation
    UFUNCTION(BlueprintCallable, Category = "TwinGroup")
    virtual void SearchRequested_Implementation(bool IsSearchActive, const FText& SearchTerm) override;

    UFUNCTION(BlueprintCallable, Category = "TwinGroup")
    bool IsSearchTextFoundInChild();

    UFUNCTION(BlueprintCallable, Category = "TwinGroup")
    void SetVisibilityIfChildHasSearchTerm();

    /** Expand group visually for search display without triggering OnGroupExpanded/Refresh cascade */
    void ExpandGroupForSearch();

protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;
    virtual void NativePreConstruct() override;
    virtual void NativeConstruct() override;
    virtual void NativeDestruct() override;

private:
    FString _ModelName;
    bool bListVisible = false;
    FTimerHandle TimerHandle;

    void BuildWidgetTree();

    UTwinItemProgrammaticWidget* CreateTwinItemWidget(const FTTcDigitalTwinType& Twin);

    // ====== Event Handlers ======

    UFUNCTION()
    void HandleListToggled(bool bIsListVisible);

    UFUNCTION()
    void HandleTwinGroupCheckBoxChanged(bool bIsChecked);

    UFUNCTION()
    void HandleExpandCollapseClicked();

    UFUNCTION()
    void HandleAddTwinButtonClicked();

    UFUNCTION()
    void HandleOnRequestEditTwinInPlace(const FString& TwinId, const FString& Dtmi);

    UFUNCTION()
    void HandleOnTwinItemClicked(const FString& TwinId);

    // ====== Widget References ======

    UPROPERTY()
    TObjectPtr<UVerticalBox> RootVerticalBox;

    UPROPERTY()
    TObjectPtr<UCheckBox> TwinGroupCheckBox;

    UPROPERTY()
    TObjectPtr<UHorizontalBox> CheckBoxInternalHorizontalBox;

    UPROPERTY()
    TObjectPtr<UButton> ExpandCollapseButton;

    UPROPERTY()
    TObjectPtr<UImage> ExpandCollapseIcon;

    UPROPERTY()
    TObjectPtr<UBorder> IconContainerBorder;

    UPROPERTY()
    TObjectPtr<UImage> GroupIcon;

    UPROPERTY()
    TObjectPtr<URichTextBlock> ModelIdRichText;

    UPROPERTY()
    TObjectPtr<UTextBlock> ModelIdLabel;

    UPROPERTY()
    TObjectPtr<UTextBlock> ChangeCountText;

    UPROPERTY()
    TObjectPtr<UButton> AddTwinUsingModelButton;

    UPROPERTY()
    TObjectPtr<UBorder> AddButtonContentBorder;

    UPROPERTY()
    TObjectPtr<UImage> AddButtonIcon;

    UPROPERTY()
    TObjectPtr<UHorizontalBox> ChildBox;

    UPROPERTY()
    TObjectPtr<USpacer> ChildPaddingSpacer;

    UPROPERTY()
    TObjectPtr<UImage> ChildPanelShadow;

    UPROPERTY()
    TObjectPtr<UVerticalBox> TwinList;

    UPROPERTY()
    TObjectPtr<UDataTable> SearchTextStyleSet;

    bool bWidgetTreeBuilt = false;
};
