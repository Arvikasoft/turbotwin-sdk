// Copyright 2026 Arvikasoft.
// Converted from: /TurboTwin/Blueprints/UI/Widgets/3D/WBP_TwinActorContextMenu

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UI/Widgets/RelationshipSubMenuWidget.h"
#include "TwinActorContextMenuWidget.generated.h"

class UBorder;
class UVerticalBox;
class UScrollBox;
class UHorizontalBox;
class UTextBlock;
class UButton;
class UCheckBox;
class UScriptableModularBehaviorTool;

/** Delegate for properties button click - passes the twin actor reference */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnPropertiesButtonClicked, AActor*, ActorRef);

/** Delegate for add relationship button click */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnAddRelationshipButtonClicked);

/** Delegate for relationship lines toggle */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRelationshipLinesToggled, bool, bVisible);

/** Delegate for delete button click - passes the twin actor reference */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDeleteButtonClicked, AActor*, TwinActorRef);

/** Delegate for delete all relationships button click - passes the twin actor reference */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDeleteAllRelationshipsButtonClicked, AActor*, TwinActorRef);

/**
 * Context menu widget for twin actors in 3D view
 * Fully programmatic - no blueprint dependency required
 * Converted from: /TurboTwin/Blueprints/UI/Widgets/3D/WBP_TwinActorContextMenu
 */
UCLASS(BlueprintType, Blueprintable)
class TURBOTWIN_API UTwinActorContextMenuWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UTwinActorContextMenuWidget(const FObjectInitializer& ObjectInitializer);

	/** Called when the properties button is clicked */
	UPROPERTY(BlueprintAssignable, Category = "ContextMenu")
	FOnPropertiesButtonClicked OnPropertiesButtonClicked;

	/** Called when the add relationship button is clicked (legacy - kept for compatibility) */
	UPROPERTY(BlueprintAssignable, Category = "ContextMenu")
	FOnAddRelationshipButtonClicked OnAddRelationshipButtonClicked;

	/** Called when a specific relationship type is selected from the sub-menu */
	UPROPERTY(BlueprintAssignable, Category = "ContextMenu")
	FOnRelationshipTypeSelected OnRelationshipTypeSelected;

	/** Called when relationship lines visibility is toggled */
	UPROPERTY(BlueprintAssignable, Category = "ContextMenu")
	FOnRelationshipLinesToggled OnRelationshipLinesToggled;

	/** Called when the delete button is clicked */
	UPROPERTY(BlueprintAssignable, Category = "ContextMenu")
	FOnDeleteButtonClicked OnDeleteButtonClicked;

	/** Called when the delete all relationships button is clicked */
	UPROPERTY(BlueprintAssignable, Category = "ContextMenu")
	FOnDeleteAllRelationshipsButtonClicked OnDeleteAllRelationshipsButtonClicked;

	/** Reference to the twin actor this menu is for */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ContextMenu", meta = (ExposeOnSpawn = "true"))
	TObjectPtr<AActor> TwinActorRef;

	/** Reference to the current tool */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ContextMenu", meta = (ExposeOnSpawn = "true"))
	TObjectPtr<UScriptableModularBehaviorTool> ToolRef;

	/** Whether relationship lines are visible */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ContextMenu", meta = (ExposeOnSpawn = "true"))
	bool bRelationshipLinesVisible = false;

	/** The title text to display */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ContextMenu")
	FText TitleText;

	/** Toggle the relationship highlight checkbox state */
	UFUNCTION(BlueprintCallable, Category = "ContextMenu")
	void ToggleRelationshipsHighlightedCheckBox(bool bChecked);

	/** Set the title text */
	UFUNCTION(BlueprintCallable, Category = "ContextMenu")
	void SetTitleText(const FText& InText);

protected:
	//~ Begin UUserWidget Interface
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	//~ End UUserWidget Interface

private:
	/** Build the widget hierarchy */
	void BuildWidgetTree();

	/** Create a section header with text and separator line */
	UHorizontalBox* CreateSectionHeader(const FString& HeaderName, const FString& HeaderText);

	/** Create a menu button with text and icon placeholder */
	UButton* CreateMenuButton(const FString& ButtonName, const FString& ButtonText);

	/** Create a button that contains a checkbox (for toggle items) */
	UButton* CreateToggleCheckboxButton(const FString& ButtonName, const FString& LabelText, TObjectPtr<UCheckBox>& OutCheckBox);

	/** Create a menu item row with checkbox (legacy, kept for compatibility) */
	UHorizontalBox* CreateCheckboxRow(const FString& RowName, const FString& LabelText, UCheckBox*& OutCheckBox);

	/** Configure button style for menu items */
	void ConfigureMenuButtonStyle(UButton* Button);

	UFUNCTION()
	void HandleDeleteButtonClicked();

	UFUNCTION()
	void HandlePropertiesButtonClicked();

	UFUNCTION()
	void HandleAddRelationshipButtonClicked();

	UFUNCTION()
	void HandleDeleteAllRelationshipsButtonClicked();

	UFUNCTION()
	void HandleToggleRelationshipsCheckboxChanged(bool bIsChecked);

	UFUNCTION()
	void HandleToggleRelationshipLinesButtonClicked();

	/** Called when a relationship type is selected from the sub-menu */
	UFUNCTION()
	void HandleRelationshipTypeSelected(const FString& RelName, const FString& TargetDtmi);

	// Widget references
	UPROPERTY()
	TObjectPtr<UBorder> RootBorder;

	UPROPERTY()
	TObjectPtr<UBorder> InnerBorder;

	UPROPERTY()
	TObjectPtr<UVerticalBox> MainVerticalBox;

	UPROPERTY()
	TObjectPtr<UTextBlock> NameText;

	UPROPERTY()
	TObjectPtr<UScrollBox> MenuScrollBox;

	UPROPERTY()
	TObjectPtr<UButton> DeleteButton;

	UPROPERTY()
	TObjectPtr<UButton> PropertiesButton;

	UPROPERTY()
	TObjectPtr<UButton> AddRelationshipButton;

	UPROPERTY()
	TObjectPtr<UButton> DeleteAllRelationshipsButton;

	UPROPERTY()
	TObjectPtr<UCheckBox> ToggleRelationshipsCheckbox;

	UPROPERTY()
	TObjectPtr<UButton> ToggleRelationshipLinesButton;

	/** Flag to track if widget tree has been built */
	bool bWidgetTreeBuilt = false;
};
