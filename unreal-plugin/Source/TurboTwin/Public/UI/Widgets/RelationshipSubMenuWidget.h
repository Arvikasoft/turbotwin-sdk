// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "ModuleBindings/Types/TTcDtdlRelationshipType.g.h"
#include "RelationshipSubMenuWidget.generated.h"

class UBorder;
class UVerticalBox;
class UButton;
class UTextBlock;

/** Delegate fired when the user selects a relationship type from the sub-menu */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(
	FOnRelationshipTypeSelected,
	const FString&, RelationshipName,
	const FString&, TargetDtmi);

/**
 * Sub-menu widget that lists relationship types defined on a twin's model.
 * Spawned as a flyout from the context menu's "Add Relationship" button.
 * Visually matches the context menu style (dark background, hover highlight).
 */
UCLASS(BlueprintType, Blueprintable)
class TURBOTWIN_API URelationshipSubMenuWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	URelationshipSubMenuWidget(const FObjectInitializer& ObjectInitializer);

	/** Broadcast when a relationship type is selected */
	UPROPERTY(BlueprintAssignable, Category = "RelationshipSubMenu")
	FOnRelationshipTypeSelected OnRelationshipTypeSelected;

	/** Set the relationship types to display. Must be called before widget is added to viewport. */
	void SetRelationshipTypes(const TArray<FTTcDtdlRelationshipType>& InRelationshipTypes);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

private:
	/** Build the widget hierarchy */
	void BuildWidgetTree();

	/** Create a button for a single relationship type */
	UButton* CreateRelationshipButton(const FString& ButtonName, const FString& DisplayText);

	/** Configure button style (matches context menu style) */
	void ConfigureMenuButtonStyle(UButton* Button);

	/** Handle any relationship button click - looks up which relationship was clicked */
	UFUNCTION()
	void HandleRelationshipButtonClicked();

	/** The relationship types to display */
	TArray<FTTcDtdlRelationshipType> RelationshipTypes;

	/** Map from button pointer to relationship type for click lookup */
	UPROPERTY()
	TMap<TObjectPtr<UButton>, int32> ButtonToRelationshipIndex;

	// Widget references
	UPROPERTY()
	TObjectPtr<UBorder> RootBorder;

	UPROPERTY()
	TObjectPtr<UVerticalBox> MainVerticalBox;

	bool bWidgetTreeBuilt = false;
};
