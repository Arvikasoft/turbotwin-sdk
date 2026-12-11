// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "MenuListener.generated.h"

/**
 * 
 */


UCLASS(Blueprintable)
class TURBOTWINCOMMON_API UMenuListener : public UObject
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Menu Checker")
	bool IsContextMenuVisible();
};
