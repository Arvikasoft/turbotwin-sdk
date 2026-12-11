// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "PropertyEditorWidget.generated.h"

/**
 * Struct to track property editor bindings
 */
USTRUCT()
struct FPropertyEditorBinding
{
	GENERATED_BODY()

	UPROPERTY()
	FName PropertyName;

	UPROPERTY()
	TObjectPtr<UWidget> EditorWidget = nullptr;

	FProperty* Property = nullptr;
};

/**
 * Runtime property editor widget that dynamically creates UI for UObject properties
 */
UCLASS()
class TOOLSFRAMEWORKEDITOR_API UPropertyEditorWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "PropertyEditor")
	void SetupWithObject(UObject* InObject);

	// Setup with a tool - shows all its property sets
	UFUNCTION(BlueprintCallable, Category = "PropertyEditor")
	void SetupWithTool(UInteractiveTool* Tool);

	UFUNCTION(BlueprintCallable, Category = "PropertyEditor")
	void RefreshAllProperties();

	// Property change callbacks
	UFUNCTION()
	void OnAnyCheckBoxChanged(bool bIsChecked);

	UFUNCTION()
	void OnAnyTextCommitted(const FText& NewText, ETextCommit::Type CommitType);

	UFUNCTION()
	void OnAnyComboBoxChanged(FString SelectedItem, ESelectInfo::Type SelectionType);

protected:
	UPROPERTY(meta = (BindWidget))
	class UScrollBox* PropertyContainer;

	UPROPERTY()
	TObjectPtr<UObject> TargetObject;

	// Weak pointer to the target UObject
	TWeakObjectPtr<UObject> TargetObjectPtr;

	// Track all property bindings
	UPROPERTY()
	TArray<FPropertyEditorBinding> PropertyBindings;

	// Map widget to property name for callbacks
	UPROPERTY()
	TMap<TObjectPtr<UWidget>, FName> WidgetToPropertyMap;

private:
	// Create editor widgets for different property types
	UWidget* CreateBoolEditor(FBoolProperty* BoolProp, UObject* Object);
	UWidget* CreateIntEditor(FIntProperty* IntProp, UObject* Object);
	UWidget* CreateFloatEditor(FFloatProperty* FloatProp, UObject* Object);
	UWidget* CreateDoubleEditor(FDoubleProperty* DoubleProp, UObject* Object);
	UWidget* CreateStringEditor(FStrProperty* StrProp, UObject* Object);
	UWidget* CreateNameEditor(FNameProperty* NameProp, UObject* Object);
	UWidget* CreateEnumEditor(FEnumProperty* EnumProp, UObject* Object);
	UWidget* CreateByteEnumEditor(FByteProperty* ByteProp, UObject* Object);
	UWidget* CreateVectorEditor(FStructProperty* StructProp, UObject* Object);
	UWidget* CreateColorEditor(FStructProperty* StructProp, UObject* Object);

	// Helper to find binding by property name
	FPropertyEditorBinding* FindBinding(FName PropertyName);

	// Styling constants
	static constexpr float RowHeight = 40.0f;
	static constexpr float LabelWidth = 180.0f;
	static constexpr float EditorWidth = 250.0f;
	static constexpr float RowSpacing = 8.0f;
};