// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TwinSearchInterface.h"
#include "StructsEnums/UIStructsEnums.h"
#include "ModuleBindings/Types/TTcDigitalTwinType.g.h"
#include "Components/VerticalBox.h"
#include "Components/HorizontalBox.h"
#include "Components/Button.h"
#include "Components/CheckBox.h"
#include "Components/Image.h"
#include "Components/RichTextBlock.h"
#include "Components/TextBlock.h"
#include "StructsEnum/UtilityEnums.h"
#include "TwinItemProgrammaticWidget.generated.h"

class ATwinActor;

// Delegate signatures
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnEditModelClickedDelegate);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDeleteTwinClickedDelegate, const FString&, TwinId);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnRequestEditTwinInPlaceDelegate, const FString&, TwinId, const FString&, Dtmi);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnTwinItemClickedDelegate, const FString&, TwinId);

/**
 * Fully programmatic C++ version of WBP_TwinItem.
 * Creates all widgets in code without requiring a Blueprint asset.
 */
UCLASS(BlueprintType, Blueprintable)
class TURBOTWIN_API UTwinItemProgrammaticWidget : public UUserWidget, public ITwinSearchInterface
{
    GENERATED_BODY()

public:
    UTwinItemProgrammaticWidget(const FObjectInitializer& ObjectInitializer);

    // ====== Delegates ======

    UPROPERTY(BlueprintAssignable, Category = "TwinItem|Events")
    FOnEditModelClickedDelegate OnEditModelClicked;

    UPROPERTY(BlueprintAssignable, Category = "TwinItem|Events")
    FOnDeleteTwinClickedDelegate OnDeleteTwinClicked;

    UPROPERTY(BlueprintAssignable, Category = "TwinItem|Events")
    FOnRequestEditTwinInPlaceDelegate OnRequestEditTwinInPlace;

    UPROPERTY(BlueprintAssignable, Category = "TwinItem|Events")
    FOnTwinItemClickedDelegate OnTwinItemClicked;

    // ====== Variables ======

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TwinItem")
    FString TwinId;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TwinItem")
    FString Dtmi;

    UPROPERTY(BlueprintReadOnly, Category = "TwinItem")
    ATwinActor* ActorRef = nullptr;

    UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "TwinItem", meta = (ExposeOnSpawn = "true"))
    FString ParentName;

    UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "TwinItem", meta = (ExposeOnSpawn = "true"))
    bool IsSearchTermFound = false;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TwinItem")
    FFileTreeChangeVisualRow RowVisual;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TwinItem")
    FLinearColor DefaultBackroundColor = FLinearColor(0.0f, 0.0f, 0.0f, 0.0f);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TwinItem")
    FLinearColor SelectBackroundColor = FLinearColor(0.0f, 0.0f, 0.0f, 0.0f);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TwinItem")
    EFileTreeChange CurrentState = EFileTreeChange::None;

    // ====== Functions ======

    UFUNCTION(BlueprintCallable, Category = "TwinItem")
    void SetupParams(const FTTcDigitalTwinType& Twin, const FString& SelectedTwinId);

    UFUNCTION(BlueprintCallable, Category = "TwinItem")
    void SpawnTwin();

    UFUNCTION(BlueprintImplementableEvent, Category = "TwinItem")
    void OnClickTwinEventById(const FString& InTwinId);

    UFUNCTION(BlueprintImplementableEvent, Category = "TwinItem")
    void OnHoverTwinEvent(const ATwinActor* TwinActor);

    UFUNCTION(BlueprintImplementableEvent, Category = "TwinItem")
    void OnUnhoverTwinEvent(const ATwinActor* TwinActor);

    UFUNCTION(BlueprintImplementableEvent, Category = "TwinItem")
    void OnEditTwinEventById(const FString& InTwinId);

    UFUNCTION(BlueprintImplementableEvent, Category = "TwinItem")
    void OnDeleteTwinEventById(const FString& InTwinId);

    UFUNCTION(BlueprintCallable, Category = "TwinItem")
    bool IsActive() const;

    UFUNCTION(BlueprintCallable, Category = "TwinItem")
    void SetActive(bool InIsActive);

    UFUNCTION(BlueprintCallable, Category = "TwinItem")
    void InitStyle(EFileTreeChange FileState);

    UFUNCTION(BlueprintCallable, Category = "TwinItem")
    void UpdateStateIndicator(EFileTreeChange State);

    /** Set the change status and update visual indicators (+ / *) */
    UFUNCTION(BlueprintCallable, Category = "TwinItem")
    void SetChangeStatus(EFileTreeChange InStatus);

    UFUNCTION(BlueprintCallable, Category = "TwinItem")
    void SetTwinIdText(const FString& InTwinId);

    // ITwinSearchInterface implementation
    UFUNCTION(BlueprintCallable, Category = "TwinItem")
    virtual void SearchRequested_Implementation(bool IsSearchActive, const FText& SearchTerm) override;

protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;
    virtual void NativePreConstruct() override;
    virtual void NativeConstruct() override;
    virtual void NativeDestruct() override;
    virtual void NativeOnMouseEnter(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
    virtual void NativeOnMouseLeave(const FPointerEvent& InMouseEvent) override;

private:
    FString _Caption;
    void BuildWidgetTree();

    UFUNCTION()
    void HandleCheckBoxStateChanged(bool bIsChecked);

    UFUNCTION()
    void HandleEditButtonClicked();

    UFUNCTION()
    void HandleDeleteButtonClicked();

    UFUNCTION()
    void HandleDeleteOkClicked(UWidget* CallingWidget, UObject* CallingObject);

    UFUNCTION()
    void HandleDeleteCancelClicked();

    UFUNCTION()
    void HandleEditOkClicked(UWidget* CallingWidget, UObject* CallingObject);

    UFUNCTION()
    void HandleEditCancelClicked();

    // ====== Widget References ======

    UPROPERTY()
    TObjectPtr<UVerticalBox> RootVerticalBox;

    UPROPERTY()
    TObjectPtr<UCheckBox> MainButtonCheckBox;

    UPROPERTY()
    TObjectPtr<UHorizontalBox> ContentHorizontalBox;

    UPROPERTY()
    TObjectPtr<UImage> FileIcon;

    UPROPERTY()
    TObjectPtr<URichTextBlock> TwinIdRichText;

    UPROPERTY()
    TObjectPtr<UTextBlock> ChangeIndicatorText;

    UPROPERTY()
    TObjectPtr<UButton> EditButton;

    UPROPERTY()
    TObjectPtr<UImage> EditIcon;

    UPROPERTY()
    TObjectPtr<UButton> DeleteButton;

    UPROPERTY()
    TObjectPtr<UImage> DeleteIcon;

    UPROPERTY()
    TObjectPtr<class UDeleteConfirmationWidget> DeleteConfirmationDialog;

    UPROPERTY()
    TObjectPtr<class UEditTwinCoreProgrammaticWidget> EditTwinCoreDialog;

    // Asset reference to ensure it is cooked and stays in memory
    UPROPERTY()
    TObjectPtr<UDataTable> TextStyleSet;

    bool bWidgetTreeBuilt = false;

    /** Flag to prevent checkbox callback when setting state programmatically */
    bool bIsSettingActiveProgrammatically = false;
};
