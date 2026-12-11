// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "InteractiveToolBuilder.h"
#include "BaseTools/ScriptableModularBehaviorTool.h"
#include "ScriptableInteractiveTool.h"
#include "PropertySetTestTool.generated.h"

/**
 * Test Property Set for demonstrating property watchers
 */
UCLASS()
class TOOLSFRAMEWORK_API UTestToolPropertySet : public UScriptableInteractiveToolPropertySet
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Test Properties")
	float TestFloat = 1.0f;

	UPROPERTY(EditAnywhere, Category = "Test Properties")
	int32 TestInt = 10;

	UPROPERTY(EditAnywhere, Category = "Test Properties")
	bool bTestBool = false;

	UPROPERTY(EditAnywhere, Category = "Test Properties")
	FString TestString = TEXT("Hello");

	UPROPERTY(EditAnywhere, Category = "Test Properties")
	FName TestName = TEXT("TestName");

	UPROPERTY(EditAnywhere, Category = "Test Properties")
	FVector TestVector = FVector::ZeroVector;
};

UENUM(BlueprintType)
enum class ETestEnumType : uint8
{
	Option1 UMETA(DisplayName = "First Option"),
	Option2 UMETA(DisplayName = "Second Option"),
	Option3 UMETA(DisplayName = "Third Option")
};

/**
 * Another test property set with enum
 */
UCLASS()
class TOOLSFRAMEWORK_API UTestToolPropertySet2 : public UScriptableInteractiveToolPropertySet
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Advanced Properties")
	ETestEnumType TestEnum = ETestEnumType::Option1;

	UPROPERTY(EditAnywhere, Category = "Advanced Properties", meta = (ClampMin = "0.0", ClampMax = "100.0"))
	double TestClampedDouble = 50.0;

	UPROPERTY(EditAnywhere, Category = "Advanced Properties")
	TArray<FVector> TestVectorArray;
};

/**
 * Test tool to demonstrate and validate Scriptable Tools PropertySet and Property Watcher APIs
 * Tests: AddPropertySetOfType, RemovePropertySetByName, SetPropertySetVisibleByName
 * Tests: WatchFloatProperty, WatchIntProperty, WatchBoolProperty, WatchEnumProperty, WatchStringProperty, etc.
 */
UCLASS()
class TOOLSFRAMEWORK_API UPropertySetTestTool : public UScriptableModularBehaviorTool
{
	GENERATED_BODY()

public:
	virtual void Setup() override;
	virtual void OnTick(float DeltaTime) override;
	virtual bool HasCancel() const override { return true; }
	virtual bool HasAccept() const override { return true; }
	virtual bool CanAccept() const override { return true; }

	// Blueprint callable functions for testing
	UFUNCTION(BlueprintCallable, Category = "PropertySet API Test")
	void TogglePropertySet1Visibility();

	UFUNCTION(BlueprintCallable, Category = "PropertySet API Test")
	void TogglePropertySet2Visibility();

	UFUNCTION(BlueprintCallable, Category = "PropertySet API Test")
	void RemovePropertySet1();

	UFUNCTION(BlueprintCallable, Category = "PropertySet API Test")
	void LogPropertyValues();

private:
	// Property change callbacks
	UFUNCTION()
	void OnFloatChanged(UScriptableInteractiveToolPropertySet* PropertySet, FString PropertyName, double NewValue);

	UFUNCTION()
	void OnIntChanged(UScriptableInteractiveToolPropertySet* PropertySet, FString PropertyName, int32 NewValue);

	UFUNCTION()
	void OnBoolChanged(UScriptableInteractiveToolPropertySet* PropertySet, FString PropertyName, bool bNewValue);

	UFUNCTION()
	void OnEnumChanged(UScriptableInteractiveToolPropertySet* PropertySet, FString PropertyName, uint8 NewValue);

	UFUNCTION()
	void OnStringChanged(UScriptableInteractiveToolPropertySet* PropertySet, FString PropertyName, FString NewValue);

	UFUNCTION()
	void OnNameChanged(UScriptableInteractiveToolPropertySet* PropertySet, FString PropertyName, FName NewValue);

	UFUNCTION()
	void OnVectorPropertyChanged(UScriptableInteractiveToolPropertySet* PropertySet, FString PropertyName);

	UPROPERTY()
	TObjectPtr<UTestToolPropertySet> PropertySet1 = nullptr;

	UPROPERTY()
	TObjectPtr<UTestToolPropertySet2> PropertySet2 = nullptr;

	bool bPropertySet1Visible = true;
	bool bPropertySet2Visible = true;
	bool bPropertySet1Removed = false;
};
