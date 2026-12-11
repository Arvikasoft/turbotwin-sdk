// Copyright 2026 Arvikasoft.
// Converted from: /TurboTwin/Blueprints/UI/Widgets/Runtime/Gameplay/WBP_MainMenu
// Note: AuthenticateButton section skipped (EditorUtilityButton + animations not convertible)

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "MainMenuWidget.generated.h"

class USizeBox;
class UOverlay;
class UBorder;
class UHorizontalBox;
class UButton;
class UTextBlock;
class UImage;

// Delegate declarations from JSON (Auth and Sync delegates removed)
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FModelsButtonClickedDelegate);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FTwinsButtonClickedDelegate);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FWorldButtonClickedDelegate);

// Forward declaration
class UStyleLibrary;

/**
 * Programmatic C++ implementation of WBP_MainMenu.
 * Main menu widget with Sync, Models, Twins, and World buttons.
 *
 * Note: AuthenticateButton section and connection indicators were skipped
 * because they use EditorUtilityButton (editor-only) and widget animations.
 *
 * Converted from: /TurboTwin/Blueprints/UI/Widgets/Runtime/Gameplay/WBP_MainMenu
 */
UCLASS(BlueprintType, Blueprintable)
class TURBOTWIN_API UMainMenuWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UMainMenuWidget(const FObjectInitializer& ObjectInitializer);

	// ============================================
	// Delegates (from JSON delegates section)
	// ============================================

	UPROPERTY(BlueprintAssignable, Category = "MainMenu")
	FModelsButtonClickedDelegate ModelsButtonClicked;

	UPROPERTY(BlueprintAssignable, Category = "MainMenu")
	FTwinsButtonClickedDelegate TwinsButtonClicked;

	UPROPERTY(BlueprintAssignable, Category = "MainMenu")
	FWorldButtonClickedDelegate WorldButtonClicked;

	// ============================================
	// Functions (from JSON functions)
	// ============================================

	/**
	 * Set the active (highlighted) button.
	 * Calls InitButtonStyle first to unhighlight all, then highlights the specified button.
	 * @param Button The button to highlight, or nullptr to unhighlight all
	 */
	UFUNCTION(BlueprintCallable, Category = "MainMenu")
	void SetActiveButton(UButton* Button);

	/**
	 * Initialize all button styles to non-selected state.
	 * Uses StyleLibrary functions to set appropriate styles.
	 */
	UFUNCTION(BlueprintCallable, Category = "MainMenu")
	void InitButtonStyle();

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

private:
	void BuildWidgetTree();
	void ConfigureButtonStyle(UButton* Button);
	void ConfigureSeparatorImage(UImage* Image);

	// ============================================
	// Button Click Handlers
	// ============================================

	UFUNCTION()
	void HandleModelsButtonClicked();

	UFUNCTION()
	void HandleTwinsButtonClicked();

	UFUNCTION()
	void HandleWorldButtonClicked();

	// ============================================
	// Widget References (from JSON namedWidgets)
	// ============================================

	UPROPERTY()
	TObjectPtr<USizeBox> SizeBox_0;

	UPROPERTY()
	TObjectPtr<UOverlay> Overlay_0;

	UPROPERTY()
	TObjectPtr<UBorder> Border;

	UPROPERTY()
	TObjectPtr<UBorder> Border_0;

	UPROPERTY()
	TObjectPtr<UHorizontalBox> HorizontalBox_98;

	UPROPERTY()
	TObjectPtr<UButton> ModelsButton;

	UPROPERTY()
	TObjectPtr<UTextBlock> TextBlock_3;

	UPROPERTY()
	TObjectPtr<UImage> Image_81;

	UPROPERTY()
	TObjectPtr<UButton> TwinsButton;

	UPROPERTY()
	TObjectPtr<UTextBlock> TextBlock;

	UPROPERTY()
	TObjectPtr<UImage> Image_2;

	UPROPERTY()
	TObjectPtr<UButton> WorldButton;

	UPROPERTY()
	TObjectPtr<UTextBlock> TextBlock_1;

	UPROPERTY()
	TObjectPtr<UTexture2D> DiagonalTexture;

	UPROPERTY()
	TObjectPtr<UTexture2D> LinearTexture;

	bool bWidgetTreeBuilt = false;
};
