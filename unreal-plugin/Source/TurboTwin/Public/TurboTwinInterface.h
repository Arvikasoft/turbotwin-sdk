// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "StructsEnum/UtilityEnums.h"

#include "TurboTwinInterface.generated.h"


	//General @Todo
	//@Todo - Move this file under folder category


UINTERFACE(MinimalAPI, Blueprintable)
class UTurboTwinInterface : public UInterface {
	GENERATED_BODY()
};

class TURBOTWIN_API ITurboTwinInterface
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "Sync")
	void FetchTwinsCompleted(bool bEditor);

	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "Twin Editing")
	void OnTwinSelected(const FString& TwinId);

	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "Twin Editing")
	void OnTwinEdited(const FString& TwinId);

	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "Twin Editing")
	void OnShowTwin(const FString& TwinId);

	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "Twin Editing")
	void OnEditTwin(const FString& TwinId);

	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "General")
	void OnHideWidget();

	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "Twin Editing")
	void OnUpdateTwinCoordinates(const FVector& Coordinates);

	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "Twin Editing")
	void OnAuthenticate();

	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "Sync")
	void FetchRelationshipsCompleted(int32 LastTwinIndex, bool bEditor);
};
