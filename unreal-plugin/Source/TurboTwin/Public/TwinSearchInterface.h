// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "TwinSearchInterface.generated.h"


	//General @Todo
	//@Todo - Move this file under folder category

// This class does not need to be modified.
UINTERFACE(MinimalAPI, Blueprintable)
class UTwinSearchInterface : public UInterface
{
	GENERATED_BODY()
};

/**
 * 
 */
class TURBOTWIN_API ITwinSearchInterface
{
	GENERATED_BODY()

public:

	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Twin Search")
	void SearchRequested(bool IsSearchActive, const FText& SearchTerm);
};
