// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Components/Widget.h"
#include "ScriptableToolCloseButtons.generated.h"

/**
 * 
 */
UCLASS(BlueprintType)
class TURBOTWINCOMMON_API UScriptableToolCloseButtons : public UWidget
{
	GENERATED_BODY()
	
private:
	TSharedPtr<SWidget> _Widget;

	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;

	DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnCloseRequested, bool, AcceptCancelType);

public:

	FReply HandleCancelCompleteClicked();

	UPROPERTY(BlueprintReadWrite, Category = "Scriptable Tool Close Buttons Widget", Meta = (ExposeOnSpawn = true))
	bool AcceptCancelType;

	UPROPERTY(BlueprintAssignable, Category = "Scriptable Tool Close Buttons Widget")
	FOnCloseRequested OnCloseRequested;
};
