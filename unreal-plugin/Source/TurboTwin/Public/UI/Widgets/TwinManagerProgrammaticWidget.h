// Copyright 2026 Arvikasoft.
// Converted from: /TurboTwin/Blueprints/UI/Widgets/Shared/Twins/WBP_TwinManager

#pragma once

#include "CoreMinimal.h"
#include "Widgets/TwinManagerWidget.h"
#include "Interfaces/BlueprintConvertedInterfaces.h"
#include "TwinManagerProgrammaticWidget.generated.h"

class UCanvasPanel;
class USizeBox;
class UDesignTwinEditingProgrammaticWidget;

// Delegate declarations from JSON
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnEditTwinDelegate);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTwinManagerVisibilityToggledSignalDelegate, bool, bIsVisible);

/**
 * Programmatic C++ implementation of WBP_TwinManager.
 * Twin manager widget that contains the design twin editing panel.
 *
 * Converted from: /TurboTwin/Blueprints/UI/Widgets/Shared/Twins/WBP_TwinManager
 */
UCLASS(BlueprintType, Blueprintable)
class TURBOTWIN_API UTwinManagerProgrammaticWidget : public UTwinManagerWidget, public IBIMainMenuRadiobuttonLogicInterface
{
	GENERATED_BODY()

public:
	UTwinManagerProgrammaticWidget(const FObjectInitializer& ObjectInitializer);

	// ============================================
	// Delegates (from JSON delegates section)
	// ============================================

	UPROPERTY(BlueprintAssignable, Category = "TwinManager")
	FOnEditTwinDelegate OnEditTwin;

	UPROPERTY(BlueprintAssignable, Category = "TwinManager")
	FTwinManagerVisibilityToggledSignalDelegate TwinManagerVisibilityToggledSignal;

	// ============================================
	// Variables (from JSON variables section)
	// ============================================

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TwinManager")
	bool bIsVisible = false;

	// ============================================
	// Functions (from JSON functions section)
	// ============================================

	/** Toggle the visibility of the list */
	UFUNCTION(BlueprintCallable, Category = "TwinManager")
	void ToggleListVisibility(bool InIsVisible);

	// ============================================
	// Interface Implementation
	// ============================================

	/** IBIMainMenuRadiobuttonLogicInterface - Called when a main menu dialog is activated */
	virtual void MainMenuDialogCalled_Implementation(TSubclassOf<UWidget> ActiveDialog) override;

	// ============================================
	// Widget Accessors
	// ============================================

	/** Get the Design Twin Editing widget */
	UFUNCTION(BlueprintCallable, Category = "TwinManager")
	UDesignTwinEditingProgrammaticWidget* GetDesignTwinEditing() const { return WBP_DesignTwinEditing; }

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;

private:
	void BuildWidgetTree();

	// ============================================
	// Widget References (from JSON namedWidgets)
	// ============================================

	UPROPERTY()
	TObjectPtr<UCanvasPanel> CanvasPanel_0;

	UPROPERTY()
	TObjectPtr<USizeBox> SizeBox_0;

	UPROPERTY()
	TObjectPtr<UDesignTwinEditingProgrammaticWidget> WBP_DesignTwinEditing;

	bool bWidgetTreeBuilt = false;
};
