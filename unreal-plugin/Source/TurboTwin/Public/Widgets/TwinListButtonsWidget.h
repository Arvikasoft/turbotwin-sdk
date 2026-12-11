// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Components/Widget.h"
#include "TwinListButtonsWidget.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnCustomButtonClicked);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnButtonToggled, bool, Active);

/**
 * 
 */
UCLASS()
class TURBOTWIN_API UTwinListButtonsWidget : public UWidget
{
	GENERATED_BODY()

public:
	UPROPERTY(BlueprintAssignable, Category = "Twin List Buttons")
	FOnCustomButtonClicked OnHighlightRelationshipsButtonClicked;

	UPROPERTY(BlueprintAssignable, Category = "Twin List Buttons")
	FOnCustomButtonClicked OnFetchRelationshipsButtonClicked;

	UPROPERTY(BlueprintAssignable, Category = "Twin List Buttons")
	FOnButtonToggled OnOrphanedTwinsButtonToggled;

private:
	TSharedPtr<SWidget> _Widget;
	TSharedPtr<SButton> _HighlightRelationshipsButton;
	TSharedPtr<SButton> _FetchRelationshipsButton;
	TSharedPtr<SCheckBox> _OrphanedTwinsButton;

	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;
};
