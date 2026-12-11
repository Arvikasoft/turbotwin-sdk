// Copyright 2026 Arvikasoft.

#include "Tools/PropertySetTestTool.h"
#include "Engine/Engine.h"
#include "ToolContextInterfaces.h"
#include "InteractiveToolManager.h"

void UPropertySetTestTool::Setup()
{
	Super::Setup();

	UE_LOG(LogTemp, Warning, TEXT("PropertySetTestTool::Setup() - Initializing PropertySet and Watcher API test tool"));

	// Create and add the first property set
	EToolsFrameworkOutcomePins Outcome1;
	PropertySet1 = Cast<UTestToolPropertySet>(
		AddPropertySetOfType(UTestToolPropertySet::StaticClass(), TEXT("BasicProperties"), Outcome1)
	);

	if (Outcome1 == EToolsFrameworkOutcomePins::Success && PropertySet1)
	{
		UE_LOG(LogTemp, Warning, TEXT("PropertySetTestTool::Setup() - Created PropertySet1 successfully"));

		// Watch various properties with different watchers
		FToolFloatPropertyModifiedDelegate FloatDelegate;
		FloatDelegate.BindDynamic(this, &UPropertySetTestTool::OnFloatChanged);
		WatchFloatProperty(PropertySet1, TEXT("TestFloat"), FloatDelegate);

		FToolIntPropertyModifiedDelegate IntDelegate;
		IntDelegate.BindDynamic(this, &UPropertySetTestTool::OnIntChanged);
		WatchIntProperty(PropertySet1, TEXT("TestInt"), IntDelegate);

		FToolBoolPropertyModifiedDelegate BoolDelegate;
		BoolDelegate.BindDynamic(this, &UPropertySetTestTool::OnBoolChanged);
		WatchBoolProperty(PropertySet1, TEXT("bTestBool"), BoolDelegate);

		FToolStringPropertyModifiedDelegate StringDelegate;
		StringDelegate.BindDynamic(this, &UPropertySetTestTool::OnStringChanged);
		WatchStringProperty(PropertySet1, TEXT("TestString"), StringDelegate);

		FToolFNamePropertyModifiedDelegate NameDelegate;
		NameDelegate.BindDynamic(this, &UPropertySetTestTool::OnNameChanged);
		WatchNameProperty(PropertySet1, TEXT("TestName"), NameDelegate);

		// Watch the struct property (Vector) using the generic watcher
		FToolPropertyModifiedDelegate VectorDelegate;
		VectorDelegate.BindDynamic(this, &UPropertySetTestTool::OnVectorPropertyChanged);
		WatchProperty(PropertySet1, TEXT("TestVector"), VectorDelegate);

		UE_LOG(LogTemp, Warning, TEXT("PropertySetTestTool::Setup() - Set up 6 property watchers for PropertySet1"));
	}
	else
	{
		UE_LOG(LogTemp, Error, TEXT("PropertySetTestTool::Setup() - Failed to create PropertySet1"));
	}

	// Create and add the second property set
	EToolsFrameworkOutcomePins Outcome2;
	PropertySet2 = Cast<UTestToolPropertySet2>(
		AddPropertySetOfType(UTestToolPropertySet2::StaticClass(), TEXT("AdvancedProperties"), Outcome2)
	);

	if (Outcome2 == EToolsFrameworkOutcomePins::Success && PropertySet2)
	{
		UE_LOG(LogTemp, Warning, TEXT("PropertySetTestTool::Setup() - Created PropertySet2 successfully"));

		// Watch the enum property
		FToolEnumPropertyModifiedDelegate EnumDelegate;
		EnumDelegate.BindDynamic(this, &UPropertySetTestTool::OnEnumChanged);
		WatchEnumProperty(PropertySet2, TEXT("TestEnum"), EnumDelegate);

		// Watch the clamped double using float watcher (works for double too)
		FToolFloatPropertyModifiedDelegate DoubleDelegate;
		DoubleDelegate.BindDynamic(this, &UPropertySetTestTool::OnFloatChanged);
		WatchFloatProperty(PropertySet2, TEXT("TestClampedDouble"), DoubleDelegate);

		UE_LOG(LogTemp, Warning, TEXT("PropertySetTestTool::Setup() - Set up 2 property watchers for PropertySet2"));
	}
	else
	{
		UE_LOG(LogTemp, Error, TEXT("PropertySetTestTool::Setup() - Failed to create PropertySet2"));
	}

	UE_LOG(LogTemp, Warning, TEXT("PropertySetTestTool::Setup() - Setup complete with 2 property sets and 8 watchers"));

	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 5.0f, FColor::Green,
			TEXT("PropertySet Test Tool Activated! Edit properties in details panel to test watchers."));
	}
}

void UPropertySetTestTool::OnTick(float DeltaTime)
{
	Super::OnTick(DeltaTime);
	// Could add periodic updates here if needed
}

void UPropertySetTestTool::TogglePropertySet1Visibility()
{
	if (bPropertySet1Removed)
	{
		UE_LOG(LogTemp, Warning, TEXT("PropertySetTestTool::TogglePropertySet1Visibility - PropertySet1 has been removed"));
		return;
	}

	bPropertySet1Visible = !bPropertySet1Visible;
	SetPropertySetVisibleByName(TEXT("BasicProperties"), bPropertySet1Visible);

	UE_LOG(LogTemp, Warning, TEXT("PropertySetTestTool::TogglePropertySet1Visibility - Set to %s"),
		bPropertySet1Visible ? TEXT("Visible") : TEXT("Hidden"));

	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 2.0f, bPropertySet1Visible ? FColor::Green : FColor::Yellow,
			FString::Printf(TEXT("PropertySet1 %s"), bPropertySet1Visible ? TEXT("Shown") : TEXT("Hidden")));
	}
}

void UPropertySetTestTool::TogglePropertySet2Visibility()
{
	bPropertySet2Visible = !bPropertySet2Visible;
	SetPropertySetVisibleByName(TEXT("AdvancedProperties"), bPropertySet2Visible);

	UE_LOG(LogTemp, Warning, TEXT("PropertySetTestTool::TogglePropertySet2Visibility - Set to %s"),
		bPropertySet2Visible ? TEXT("Visible") : TEXT("Hidden"));

	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 2.0f, bPropertySet2Visible ? FColor::Green : FColor::Yellow,
			FString::Printf(TEXT("PropertySet2 %s"), bPropertySet2Visible ? TEXT("Shown") : TEXT("Hidden")));
	}
}

void UPropertySetTestTool::RemovePropertySet1()
{
	if (bPropertySet1Removed)
	{
		UE_LOG(LogTemp, Warning, TEXT("PropertySetTestTool::RemovePropertySet1 - Already removed"));
		return;
	}

	EToolsFrameworkOutcomePins Outcome;
	RemovePropertySetByName(TEXT("BasicProperties"), Outcome);

	if (Outcome == EToolsFrameworkOutcomePins::Success)
	{
		bPropertySet1Removed = true;
		PropertySet1 = nullptr;

		UE_LOG(LogTemp, Warning, TEXT("PropertySetTestTool::RemovePropertySet1 - Removed successfully"));

		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 3.0f, FColor::Red,
				TEXT("PropertySet1 Removed"));
		}
	}
	else
	{
		UE_LOG(LogTemp, Error, TEXT("PropertySetTestTool::RemovePropertySet1 - Failed to remove"));
	}
}

void UPropertySetTestTool::LogPropertyValues()
{
	UE_LOG(LogTemp, Warning, TEXT("=== PropertySet Values ==="));

	if (PropertySet1 && !bPropertySet1Removed)
	{
		UE_LOG(LogTemp, Warning, TEXT("PropertySet1:"));
		UE_LOG(LogTemp, Warning, TEXT("  TestFloat: %f"), PropertySet1->TestFloat);
		UE_LOG(LogTemp, Warning, TEXT("  TestInt: %d"), PropertySet1->TestInt);
		UE_LOG(LogTemp, Warning, TEXT("  bTestBool: %s"), PropertySet1->bTestBool ? TEXT("true") : TEXT("false"));
		UE_LOG(LogTemp, Warning, TEXT("  TestString: %s"), *PropertySet1->TestString);
		UE_LOG(LogTemp, Warning, TEXT("  TestName: %s"), *PropertySet1->TestName.ToString());
		UE_LOG(LogTemp, Warning, TEXT("  TestVector: %s"), *PropertySet1->TestVector.ToString());
	}

	if (PropertySet2)
	{
		UE_LOG(LogTemp, Warning, TEXT("PropertySet2:"));
		UE_LOG(LogTemp, Warning, TEXT("  TestEnum: %d"), static_cast<int32>(PropertySet2->TestEnum));
		UE_LOG(LogTemp, Warning, TEXT("  TestClampedDouble: %f"), PropertySet2->TestClampedDouble);
		UE_LOG(LogTemp, Warning, TEXT("  TestVectorArray Count: %d"), PropertySet2->TestVectorArray.Num());
	}

	UE_LOG(LogTemp, Warning, TEXT("======================"));

	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 3.0f, FColor::Cyan,
			TEXT("Property values logged to console"));
	}
}

void UPropertySetTestTool::OnFloatChanged(UScriptableInteractiveToolPropertySet* PropertySet, FString PropertyName, double NewValue)
{
	UE_LOG(LogTemp, Log, TEXT("PropertySetTestTool::OnFloatChanged - Property '%s' changed to %f"), *PropertyName, NewValue);

	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 2.0f, FColor::Cyan,
			FString::Printf(TEXT("%s = %.2f"), *PropertyName, NewValue));
	}
}

void UPropertySetTestTool::OnIntChanged(UScriptableInteractiveToolPropertySet* PropertySet, FString PropertyName, int32 NewValue)
{
	UE_LOG(LogTemp, Log, TEXT("PropertySetTestTool::OnIntChanged - Property '%s' changed to %d"), *PropertyName, NewValue);

	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 2.0f, FColor::Cyan,
			FString::Printf(TEXT("%s = %d"), *PropertyName, NewValue));
	}
}

void UPropertySetTestTool::OnBoolChanged(UScriptableInteractiveToolPropertySet* PropertySet, FString PropertyName, bool bNewValue)
{
	UE_LOG(LogTemp, Log, TEXT("PropertySetTestTool::OnBoolChanged - Property '%s' changed to %s"),
		*PropertyName, bNewValue ? TEXT("true") : TEXT("false"));

	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 2.0f, FColor::Cyan,
			FString::Printf(TEXT("%s = %s"), *PropertyName, bNewValue ? TEXT("true") : TEXT("false")));
	}
}

void UPropertySetTestTool::OnEnumChanged(UScriptableInteractiveToolPropertySet* PropertySet, FString PropertyName, uint8 NewValue)
{
	UE_LOG(LogTemp, Log, TEXT("PropertySetTestTool::OnEnumChanged - Property '%s' changed to %d"), *PropertyName, NewValue);

	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 2.0f, FColor::Cyan,
			FString::Printf(TEXT("%s = Option%d"), *PropertyName, NewValue + 1));
	}
}

void UPropertySetTestTool::OnStringChanged(UScriptableInteractiveToolPropertySet* PropertySet, FString PropertyName, FString NewValue)
{
	UE_LOG(LogTemp, Log, TEXT("PropertySetTestTool::OnStringChanged - Property '%s' changed to '%s'"), *PropertyName, *NewValue);

	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 2.0f, FColor::Cyan,
			FString::Printf(TEXT("%s = '%s'"), *PropertyName, *NewValue));
	}
}

void UPropertySetTestTool::OnNameChanged(UScriptableInteractiveToolPropertySet* PropertySet, FString PropertyName, FName NewValue)
{
	UE_LOG(LogTemp, Log, TEXT("PropertySetTestTool::OnNameChanged - Property '%s' changed to '%s'"), *PropertyName, *NewValue.ToString());

	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 2.0f, FColor::Cyan,
			FString::Printf(TEXT("%s = '%s'"), *PropertyName, *NewValue.ToString()));
	}
}

void UPropertySetTestTool::OnVectorPropertyChanged(UScriptableInteractiveToolPropertySet* PropertySet, FString PropertyName)
{
	if (PropertySet1)
	{
		UE_LOG(LogTemp, Log, TEXT("PropertySetTestTool::OnVectorPropertyChanged - Property '%s' changed to %s"),
			*PropertyName, *PropertySet1->TestVector.ToString());

		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 2.0f, FColor::Cyan,
				FString::Printf(TEXT("%s = %s"), *PropertyName, *PropertySet1->TestVector.ToString()));
		}
	}
}
