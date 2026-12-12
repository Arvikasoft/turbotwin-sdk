// Copyright 2026 Arvikasoft.
// Converted from: /TurboTwin/Blueprints/UI/Widgets/Temp/WBP_Workspace

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Interfaces/BlueprintConvertedInterfaces.h"
#include "ModuleBindings/Types/TTcDtdlInterfaceType.g.h"
#include "WorkspaceWidget.generated.h"

// Forward declarations
class UCanvasPanel;
class USizeBox;
class ULocalSyncWidget;

// Delegate declarations
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnCloseWorkspaceSignal);

/**
 * Workspace widget containing the LocalSync panel.
 * Docks to the left side of the screen and manages local file synchronization.
 *
 * Converted from: /TurboTwin/Blueprints/UI/Widgets/Temp/WBP_Workspace
 */
UCLASS(BlueprintType, Blueprintable)
class TURBOTWIN_API UWorkspaceWidget : public UUserWidget, public IBIMainMenuRadiobuttonLogicInterface
{
	GENERATED_BODY()

public:
	UWorkspaceWidget(const FObjectInitializer& ObjectInitializer);

	// ============================================
	// Delegates (from JSON delegates section)
	// ============================================

	/** Called when workspace should close */
	UPROPERTY(BlueprintAssignable, Category = "Workspace")
	FOnCloseWorkspaceSignal OnCloseWorkspace;

	// ============================================
	// Member Variables (from JSON memberVariables)
	// ============================================

	/** Whether the dialog is visible */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	bool bVisible = false;

	// ============================================
	// Functions (from JSON functions section)
	// ============================================

	/** Toggle visibility of the dialog */
	UFUNCTION(BlueprintCallable, Category = "Workspace")
	void ToggleDialogVisibility(bool bIsVisible);

	/** Update local sync widget (custom event from JSON) */
	UFUNCTION(BlueprintCallable, Category = "Workspace")
	void UpdateLocal();

	/** Close the dialog (custom event from JSON) */
	UFUNCTION(BlueprintCallable, Category = "Workspace")
	void CloseDialog();

	/**
	 * Populate the models from Spacetime.
	 * This forwards to the LocalSync widget to populate models directly from Spacetime.
	 */
	UFUNCTION(BlueprintCallable, Category = "Workspace")
	void PopulateModels(const FString& ConnectionName, const TArray<FTTcDtdlInterfaceType>& Models);

	/** Refresh models from the Spacetime database */
	UFUNCTION(BlueprintCallable, Category = "Workspace")
	void RefreshFromDatabase();

	// ============================================
	// Interface Implementation
	// ============================================

	/** IMainMenuRadiobuttonLogicInterface */
	virtual void MainMenuDialogCalled_Implementation(TSubclassOf<UWidget> ActiveDialog) override;

	// ============================================
	// Widget Accessors
	// ============================================

	/** Get the LocalSync widget */
	UFUNCTION(BlueprintCallable, Category = "Workspace")
	ULocalSyncWidget* GetLocalSyncWidget() const { return WBP_LocalSync; }

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

private:
	void BuildWidgetTree();

	// ============================================
	// Widget References (from JSON namedWidgets)
	// ============================================

	UPROPERTY()
	TObjectPtr<UCanvasPanel> CanvasPanel_0;

	UPROPERTY()
	TObjectPtr<USizeBox> SizeBox_2;

	UPROPERTY()
	TObjectPtr<ULocalSyncWidget> WBP_LocalSync;

	bool bWidgetTreeBuilt = false;
};
