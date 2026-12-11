// Copyright 2026 Arvikasoft.
// Converted from: /TurboTwin/Blueprints/UI/Widgets/Shared/Models/WBP_ExtendsModelList

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "ModuleBindings/Types/TTcDtdlInterfaceType.g.h"
#include "ModuleBindings/Types/TTcDtdlPropertyType.g.h"
#include "ExtendsModelListWidget.generated.h"

class USizeBox;
class UFileTreeBaseWidget;

/** Delegate for Close Button Clicked */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnExtendsModelListCloseButtonClicked);

/** Delegate for OnNoneSelected */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnExtendsModelListNoneSelected);

/** Delegate for OnModelSelected - called when a model is selected in the extends list */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnExtendsModelListModelSelected,
	const FString&, ExtendsDtmi,
	const FTTcDtdlInterfaceType&, STDBModelRef,
	const TArray<FTTcDtdlPropertyType>&, LocalProperties,
	const TArray<FTTcDtdlPropertyType>&, InheritedProperties);

/** Delegate for OnSelected */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnExtendsModelListSelected);

/**
 * Widget for displaying and selecting models that can be extended.
 * Wraps a FileTreeBaseWidget with size constraints.
 *
 * Converted from: /TurboTwin/Blueprints/UI/Widgets/Shared/Models/WBP_ExtendsModelList
 */
UCLASS(BlueprintType, Blueprintable)
class TURBOTWIN_API UExtendsModelListWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UExtendsModelListWidget(const FObjectInitializer& ObjectInitializer);

	// ============================================
	// Delegates (from JSON delegates section)
	// ============================================

	/** Called when close button is clicked */
	UPROPERTY(BlueprintAssignable, Category = "ExtendsModelList")
	FOnExtendsModelListCloseButtonClicked CloseButtonClicked;

	/** Called when no model is selected */
	UPROPERTY(BlueprintAssignable, Category = "ExtendsModelList")
	FOnExtendsModelListNoneSelected OnNoneSelected;

	/** Called when a model is selected with full model data */
	UPROPERTY(BlueprintAssignable, Category = "ExtendsModelList")
	FOnExtendsModelListModelSelected OnModelSelected;

	/** Called when selection occurs */
	UPROPERTY(BlueprintAssignable, Category = "ExtendsModelList")
	FOnExtendsModelListSelected OnSelected;

	// ============================================
	// Functions (from JSON functions section)
	// ============================================

	/** Set editor mode on the file tree base */
	UFUNCTION(BlueprintCallable, Category = "ExtendsModelList")
	void SetEditorMode();

	/** Set max dimensions for the size box */
	UFUNCTION(BlueprintCallable, Category = "ExtendsModelList")
	void SetMaxDimensions(FVector2D Dimensions);

	/** Populate the model list - sets bShowEditButtons to false and refreshes */
	UFUNCTION(BlueprintCallable, Category = "ExtendsModelList")
	void PopulateList();

	/** Get the file tree base widget */
	UFUNCTION(BlueprintCallable, Category = "ExtendsModelList")
	UFileTreeBaseWidget* GetFileTreeBase() const { return WB_FileTreeBase; }

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativePreConstruct() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	/** Handle visibility changed event - when visible, refresh the list */
	UFUNCTION()
	void HandleVisibilityChanged(ESlateVisibility InVisibility);

	/** Handle when an item is selected in the file tree */
	UFUNCTION()
	void HandleOnSelected();

private:
	void BuildWidgetTree();

	// Widget references (names match blueprint widget tree exactly)
	UPROPERTY()
	TObjectPtr<USizeBox> SizeBox_0;

	UPROPERTY()
	TObjectPtr<UFileTreeBaseWidget> WB_FileTreeBase;

	bool bWidgetTreeBuilt = false;
};
