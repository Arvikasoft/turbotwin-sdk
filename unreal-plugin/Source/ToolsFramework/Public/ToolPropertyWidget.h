// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Components/Widget.h"
#include "ToolPropertyWidget.generated.h"

class UInteractiveTool;
template<typename OptionType> class SComboBox;
class SWidget;
class SCheckBox;
class SEditableTextBox;
class SScrollBox;

USTRUCT()
struct FToolPropertyBinding_Slate
{
	GENERATED_BODY()

	UPROPERTY() FName PropertyName;
	TWeakObjectPtr<UObject> Owner;
	FProperty* Property = nullptr;
	TWeakPtr<SWidget> EditorWidget;
	TWeakPtr<SCheckBox> CheckBox;
	TWeakPtr<SEditableTextBox> TextBox;
	TWeakPtr<SComboBox<TSharedPtr<FString>>> Combo;
	TArray<TSharedPtr<FString>> Options;
};

UCLASS(meta = (DisplayName = "Tool Property (Slate)"))
class TOOLSFRAMEWORK_API UToolPropertyWidget : public UWidget
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "PropertyEditor")
	void SetupWithObject(UObject* InObject);

	UFUNCTION(BlueprintCallable, Category = "PropertyEditor")
	void SetupWithTool(UInteractiveTool* Tool);

	UFUNCTION(BlueprintCallable, Category = "PropertyEditor")
	void RefreshAllProperties();

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;

private:
	void BuildForObject(UObject* InObject);
	void BuildRowForProperty(UObject* Owner, FProperty* Property);
	void ClearUI();
	static FString DisplayNameForProperty(FProperty* Property);
	void AddLabeledRow(const FString& Label, TSharedRef<SWidget> Editor);

	TSharedRef<SWidget> CreateBoolEditor(
		FBoolProperty* BoolProp, UObject* Owner, FProperty* SourceProp, FName PropName, FToolPropertyBinding_Slate& OutBinding);

	TSharedRef<SWidget> CreateNumericEditor(
		FProperty* NumProp, UObject* Owner, FName PropName, FToolPropertyBinding_Slate& OutBinding);

	TSharedRef<SWidget> CreateStringEditor(
		FStrProperty* StrProp, UObject* Owner, FName PropName, FToolPropertyBinding_Slate& OutBinding);

	TSharedRef<SWidget> CreateNameEditor(
		FNameProperty* NameProp, UObject* Owner, FName PropName, FToolPropertyBinding_Slate& OutBinding);

	TSharedRef<SWidget> CreateEnumEditor(
		FEnumProperty* EnumProp, UObject* Owner, FName PropName, FToolPropertyBinding_Slate& OutBinding);

	TSharedRef<SWidget> CreateByteEnumEditor(
		FByteProperty* ByteProp, UObject* Owner, FName PropName, FToolPropertyBinding_Slate& OutBinding);

	TSharedRef<SWidget> CreateVectorEditor(
		FStructProperty* StructProp, UObject* Owner, FName PropName, FToolPropertyBinding_Slate& OutBinding);

	TSharedRef<SWidget> CreateColorEditor(
		FStructProperty* StructProp, UObject* Owner, FName PropName, FToolPropertyBinding_Slate& OutBinding);

	void OnCheckBoxChanged(ECheckBoxState NewState, FToolPropertyBinding_Slate* Binding);
	void OnTextCommitted(const FText& NewText, ETextCommit::Type CommitType, FToolPropertyBinding_Slate* Binding);
	void OnEnumChanged(TSharedPtr<FString> NewSelection, ESelectInfo::Type SelectionType, FToolPropertyBinding_Slate* Binding);

private:
	TSharedPtr<SScrollBox> PropertyContainer;

	UPROPERTY() TObjectPtr<UObject> TargetObject = nullptr;
	TWeakObjectPtr<UObject> TargetObjectPtr;

	UPROPERTY() TArray<FToolPropertyBinding_Slate> PropertyBindings;

	TArray<TWeakObjectPtr<UObject>> PendingPropertySets;

	static constexpr float LabelWidth = 180.f;
	static constexpr float EditorWidth = 250.f;
	static constexpr float RowSpacing = 8.f;
};
