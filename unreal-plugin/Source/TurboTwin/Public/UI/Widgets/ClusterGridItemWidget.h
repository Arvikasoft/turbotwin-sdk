// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "ClusterGridItemWidget.generated.h"

class AMarkerActor;
class ATwinActor;
class UButton;
class USizeBox;
class UImage;
class UTextBlock;

DECLARE_DELEGATE(FOnGridItemClicked);

/**
 * @brief Single twin row in the cluster expanded popup list.
 *
 * Compact list row: a thin bar in the twin's model color on the left, the
 * display name beside it (twin id on hover). Deliberately no thumbnail: at
 * list densities a few-pixel image is noise, and requesting one per row fired
 * a fetch for every clustered-away twin whose marker had never been on screen.
 * Left/right click fires the native TwinIconClicked/TwinIconRightClicked path.
 */
UCLASS()
class TURBOTWIN_API UClusterGridItemWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UClusterGridItemWidget(const FObjectInitializer& ObjectInitializer);

	/** Point this row at a twin. The actor is optional: twins without a location have none.
	 *  A non-empty InLabel replaces the resolved twin name (non-twin markers such as project pins). */
	void SetTwin(const FString& InTwinId, ATwinActor* InTwinActor, const FText& InLabel = FText::GetEmpty());

	/** Point this row at a non-twin marker (globe project pin): a click goes to
	 *  AMarkerActor::NotifyMarkerListPicked instead of the twin tool. */
	void SetMarker(AMarkerActor* InMarker);

	/** Row label: the icon's resolved name, else the shared display-name rule, else the TwinId. */
	static FText ResolveLabel(const FString& TwinId, ATwinActor* Twin);

	/** The twin actor this row represents, null for an actor-less twin. */
	ATwinActor* GetTwinActor() const { return TwinActorRef.Get(); }

	/** Set the disabled visual state (grey out row, disable button). */
	void SetDisabledVisual(bool bDisabled);

	/** Set the row's color bar (the twin's model color, distance alpha preserved). */
	void SetItemColor(const FLinearColor& InColor);

	/** Delegate fired after a click so the popup can dismiss. */
	FOnGridItemClicked OnItemClicked;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

private:
	void BuildWidgetTree();
	void ConfigureButtonStyle();

	/** Fire the native TwinIconClicked path through ToolsFrameworkSubsystem. */
	void FireNativeLeftClick();

	/** Fire the native TwinIconRightClicked path through ToolsFrameworkSubsystem. */
	void FireNativeRightClick();

	UFUNCTION()
	void HandleButtonClicked();

	UFUNCTION()
	void HandleButtonHovered();

	UFUNCTION()
	void HandleButtonUnhovered();

	UPROPERTY()
	TWeakObjectPtr<ATwinActor> TwinActorRef;

	/** Set by SetMarker; the row then picks the marker, not a twin. */
	TWeakObjectPtr<AMarkerActor> MarkerRef;

	FString TwinId;

	FText LabelOverride;

	FText GetLabel() const { return LabelOverride.IsEmpty() ? ResolveLabel(TwinId, TwinActorRef.Get()) : LabelOverride; }

	UPROPERTY()
	TObjectPtr<UButton> ItemButton;

	UPROPERTY()
	TObjectPtr<USizeBox> ColorBarSizeBox;

	UPROPERTY()
	TObjectPtr<UImage> ColorBar;

	UPROPERTY()
	TObjectPtr<UTextBlock> NameText;

	bool bWidgetTreeBuilt = false;
	bool bIsDisabledVisual = false;

	FLinearColor ItemColorNormal{ 0.3f, 0.5f, 0.9f, 1.0f };
	FLinearColor ItemColorHovered{ 0.4f, 0.65f, 1.0f, 1.0f };
	static constexpr FLinearColor ItemColorDisabled{ 0.3f, 0.3f, 0.3f, 0.6f };
};
