// Copyright 2026 Arvikasoft.
// Converted from: /TurboTwin/Blueprints/UI/Widgets/Temp/WBP_DeleteConfirmation

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "DeleteConfirmationWidget.generated.h"

class UBorder;
class UVerticalBox;
class UHorizontalBox;
class USizeBox;
class UTextBlock;
class UButton;

/** Delegate for OK button click - passes the calling widget and object references */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnDeleteConfirmationOkClick, UWidget*, CallingWidget, UObject*, CallingObject);

/** Delegate for Cancel button click */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnDeleteConfirmationCancelClick);

/**
 * Delete confirmation dialog widget with OK and Cancel buttons
 * Fully programmatic - no blueprint dependency required
 * Converted from: /TurboTwin/Blueprints/UI/Widgets/Temp/WBP_DeleteConfirmation
 */
UCLASS(BlueprintType, Blueprintable)
class TURBOTWIN_API UDeleteConfirmationWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UDeleteConfirmationWidget(const FObjectInitializer& ObjectInitializer);

	/** Called when the OK button is clicked */
	UPROPERTY(BlueprintAssignable, Category = "DeleteConfirmation")
	FOnDeleteConfirmationOkClick OnOkClick;

	/** Called when the Cancel button is clicked */
	UPROPERTY(BlueprintAssignable, Category = "DeleteConfirmation")
	FOnDeleteConfirmationCancelClick OnCancelClick;

	/** Reference to the widget that opened this confirmation dialog */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DeleteConfirmation", meta = (ExposeOnSpawn = "true"))
	TObjectPtr<UWidget> CallingWidget;

	/** Reference to the object associated with this confirmation */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DeleteConfirmation", meta = (ExposeOnSpawn = "true"))
	TObjectPtr<UObject> CallingObject;

	/** Set the calling widget reference */
	UFUNCTION(BlueprintCallable, Category = "DeleteConfirmation")
	void SetCallingWidget(UWidget* InCallingWidget);

	/** Set the calling object reference */
	UFUNCTION(BlueprintCallable, Category = "DeleteConfirmation")
	void SetCallingObject(UObject* InCallingObject);

protected:
	//~ Begin UUserWidget Interface
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	//~ End UUserWidget Interface

private:
	/** Build the widget hierarchy */
	void BuildWidgetTree();

	/** Create a styled button with rounded corners */
	UButton* CreateStyledButton(const FString& ButtonText);

	/** Configure button style to match the blueprint appearance */
	void ConfigureButtonStyle(UButton* Button);

	/** Handler for OK button click */
	UFUNCTION()
	void HandleOkButtonClicked();

	/** Handler for Cancel button click */
	UFUNCTION()
	void HandleCancelButtonClicked();

	// Widget references
	UPROPERTY()
	TObjectPtr<UBorder> OuterBorder;

	UPROPERTY()
	TObjectPtr<UBorder> InnerBorder;

	UPROPERTY()
	TObjectPtr<UVerticalBox> MainVerticalBox;

	UPROPERTY()
	TObjectPtr<UTextBlock> TitleText;

	UPROPERTY()
	TObjectPtr<USizeBox> ButtonSizeBox;

	UPROPERTY()
	TObjectPtr<UHorizontalBox> ButtonHorizontalBox;

	UPROPERTY()
	TObjectPtr<UButton> OkButton;

	UPROPERTY()
	TObjectPtr<UTextBlock> OkButtonText;

	UPROPERTY()
	TObjectPtr<UButton> CancelButton;

	UPROPERTY()
	TObjectPtr<UTextBlock> CancelButtonText;

	/** Flag to track if widget tree has been built */
	bool bWidgetTreeBuilt = false;

	UPROPERTY()
	TObjectPtr<UTexture2D> ButtonGradientTexture;
};
