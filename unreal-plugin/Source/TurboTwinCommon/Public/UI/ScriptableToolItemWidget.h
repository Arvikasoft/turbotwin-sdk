// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Components/Widget.h"
#include "StructsEnums/UIStructsEnums.h"
#include "ScriptableToolItemWidget.generated.h"


class SButton;
class UToolsFrameworkSubsystem;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(
	FOnItemClicked,
	UScriptableToolItemWidget*, WidgetRef,
	UInteractiveTool*, ToolRef,
	const FToolEntryItem&, ToolItem,
	bool, bAcceptCancelType
);

/**
 * 
 */
UCLASS(BlueprintType)
class TURBOTWINCOMMON_API UScriptableToolItemWidget : public UWidget
{
	GENERATED_BODY()

private:
	TSharedPtr<SWidget> _Widget;
	TSharedPtr<SCheckBox> _CheckBox;
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;

public:

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "Scriptable Tool Item Widget", Meta = (ExposeOnSpawn = true))
	FToolEntryItem ToolItem;

	UPROPERTY(BlueprintAssignable, Category = "Scriptable Tool Item Widget")
	FOnItemClicked _OnToolItemClicked;

	UFUNCTION(BlueprintCallable, Category = "Scriptable Tool Item Widget")
	void SetActive(bool Active);

	UFUNCTION(BlueprintCallable, Category = "Scriptable Tool Item Widget")
	void SetHighlighted(bool Highlighted);

};
