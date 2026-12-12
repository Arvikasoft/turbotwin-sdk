// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/ScrollBox.h"
#include "TurboTwinInterface.h"
#include "TwinActor.h"
#include "StructsEnums/STDBTypeHolder.h"
#include "TwinManagerWidget.generated.h"

class UScrollBox;
class ADigitalTwinManager;

UCLASS()
class TURBOTWIN_API UTwinManagerWidget : public UUserWidget, public ITurboTwinInterface
{

	//General @Todo
	//@Todo - Implement error handling, logging and return success/false where function can fail

	GENERATED_BODY()

protected:
	virtual void NativeConstruct() override;

	/** Twin groups using native Spacetime types */
	UPROPERTY()
	TArray<FTwinGroup> STDBTwinGroups;

	UPROPERTY()
	UScrollBox* TwinGroupListRef;

public:

	/** Updates the twin manager by fetching twins from Spacetime and grouping them */
	UFUNCTION(BlueprintCallable, Category = "Default")
	void UpdateManager();

	/** Fills the widget with twin groups */
	UFUNCTION(BlueprintCallable, Category = "TwinManager")
	virtual void FillTwinGroups(const TArray<FTwinGroup>& InTwinGroups);

	/** Gets twin data from actor - returns TwinId and Dtmi */
	UFUNCTION(BlueprintCallable, Category = "Default")
	void GetTwinData(ATwinActor* ActorRef, FString& TwinId, FString& ModelId, FString& TwinData);

	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Default")
	void TwinSelectedEvent(const FString& TwinId);
	virtual void TwinSelectedEvent_Implementation(const FString& TwinId);

	/** Twins pending addition (using Spacetime types) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Virtual")
	TArray<FTTcDigitalTwinType> PendingNewTwins;
};
