// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Components/Widget.h" 
#include "Framework/Application/SlateApplication.h"
#include "TurboTwinSubsystem.h"
#include "Styles/CustomSlateStyles.h"
#include "RelationshipItemWidget.generated.h"


class STextBlock;
class SEditableText;
class SButton;
class USlateBrushAsset;
template <typename OptionType> class SComboBox;
using FStringComboBox = SComboBox<TSharedPtr<FString>>;

/**
 * 
 */
UCLASS()
class TURBOTWIN_API URelationshipItemWidget : public UWidget
{


	//General @Todo
	//@Todo - Implement error handling, logging and return success/false where function can fail
	//@Todo - Encapsulate editor only code to make sure runtime funcionality works as well, even better have editor code be in another module

	GENERATED_BODY()
	
private: // Properties

	TSharedPtr<SWidget> _Widget;
	TSharedPtr<STextBlock> _Name;
	TSharedPtr<SEditableText> _Value;
	TSharedPtr<SComboBox<TSharedPtr<FString>>> _TwinBox;
	TSharedPtr<SButton> _PickupButton;
	TArray<TSharedPtr<FString>> _ComboBoxOptions;
	TSharedPtr<STextBlock> _ComboBoxTitleBlock;
	TSharedPtr<FSlateBrush> _PickupBrush;
	TSharedPtr<SBox> _ValueBox;
	FButtonStyle _PickButtonStyle;
	const FString _PickupBrushPath = TEXT("/Script/Engine.SlateBrushAsset'/TurboTwin/Brushes/Brush_Pickup.Brush_Pickup'");

	/** Raw value of the current combo selection (twin id or relationship name).
	 *  The title block shows a resolved display label, so the displayed text can
	 *  no longer be read back as the value — this member is the value. */
	FString _SelectedRawValue;

	

private: // Functions

	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;

	/** Display label for a combo option: twins render "name (id)" (id alone when
	 *  no name resolves), relationship names render as-is. Tooltip stays the raw
	 *  value at every call site. */
	FString OptionLabel(const FString& RawValue) const;
	TAttribute<EVisibility> GetVisibilityFromBool(bool IsVisible) { return IsVisible ? EVisibility::Visible : EVisibility::Collapsed; }

public: // Delegates

	DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnEditableTextBoxChangedEvent, const FText&, Text);
	DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnEditableTextBoxCommittedEvent, const FText&, Text, ETextCommit::Type, CommitMethod);
	DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnSelectionChangedEvent, FString, SelectedItem, ESelectInfo::Type, SelectionType);
	DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnButtonClickedEvent);

public: // Reflection System Properties

	UPROPERTY(BlueprintReadWrite, EditAnywhere, meta = (ExposeOnSpawn), Category = "TurboTwin|UI")
	FString _KeyString;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, meta = (ExposeOnSpawn), Category = "TurboTwin|UI")
	FString _ValueString;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, meta = (ExposeOnSpawn), Category = "TurboTwin|UI")
	FString _TwinIdString;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, meta = (ExposeOnSpawn), Category = "TurboTwin|UI")
	bool bEditing = false;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, meta = (ExposeOnSpawn), Category = "TurboTwin|UI")
	bool bUsesDropDown = false;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, meta = (ExposeOnSpawn), Category = "TurboTwin|UI")
	bool bTwins = false;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "TurboTwin|UI")
	bool bIsWaitingForSelection = false;

	UPROPERTY(BlueprintAssignable, Category = "Events")
	FOnEditableTextBoxChangedEvent _OnValueTextChanged;

	UPROPERTY(BlueprintAssignable, Category = "Events")
	FOnEditableTextBoxCommittedEvent _OnValueTextCommitted;

	UPROPERTY(BlueprintAssignable, Category = "Events")
	FOnSelectionChangedEvent _OnTwinBoxSelectionChanged;

	UPROPERTY(BlueprintAssignable, Category = "Events")
	FOnButtonClickedEvent _OnPickupButtonClicked;

public: // Functions

	URelationshipItemWidget(const FObjectInitializer& ObjectInitializer);
	void HandlePickupButtonClicked();
	void HandleComboboxSelectionChanged(TSharedPtr<FString> SelectedItem, ESelectInfo::Type SelectInfo);
	void Init(const FString& Key, const FString& Value, const FString& TwinId, bool bEditing, bool bUsesDropDown, bool bTwins);


public: // Reflection System Functions
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|UI")
	void FillTwinList(FString TwinIdToIgnore);

	UFUNCTION(BlueprintCallable, Category = "TurboTwin|UI")
	void FillRelationshipList(FString TwinId);

	UFUNCTION(BlueprintCallable, Category = "Events")
	void OnTwinSelected(FString TwinIdEx);

	UFUNCTION()
	FString GetValue() { return (_ValueString == TEXT("Value")) ? "" : _ValueString;};

	UFUNCTION()
	void SaveValues();

	UFUNCTION(BlueprintImplementableEvent, Category = "Gameplay")
	void OnSaveValues();

	UFUNCTION(BlueprintCallable, Category = "TurboTwin|UI")
	void ToggleEditing(bool bEditingP, bool bUsesDropDownP, const FString& TwinIdP, bool bTwinsP);
};
