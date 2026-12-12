// Copyright 2026 Arvikasoft.
// Converted from: /TurboTwin/Blueprints/UI/Widgets/Temp/WBP_LocalSync

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "ModuleBindings/Types/TTcDtdlInterfaceType.g.h"
#include "LocalSyncWidget.generated.h"

// Forward declarations
class UBorder;
class UOverlay;
class UVerticalBox;
class UTextBlock;
class UThrobber;
class UFileTreeBaseWidget;
class UEditModelProgrammaticWidget;
class UWorkspaceItemWidget;
class UMenuListener;

// Delegate declarations (from JSON delegates section)
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnCompareSignal);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnFullSynchSignal);

/**
 * Local sync widget for managing local file tree synchronization.
 * Contains a file tree view, model editor, and loading throbber.
 *
 * Converted from: /TurboTwin/Blueprints/UI/Widgets/Temp/WBP_LocalSync
 */
UCLASS(BlueprintType, Blueprintable)
class TURBOTWIN_API ULocalSyncWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	ULocalSyncWidget(const FObjectInitializer& ObjectInitializer);

	// ============================================
	// Delegates (from JSON delegates section)
	// ============================================

	/** Called when compare is requested */
	UPROPERTY(BlueprintAssignable, Category = "LocalSync")
	FOnCompareSignal OnCompare;

	/** Called when full sync is requested */
	UPROPERTY(BlueprintAssignable, Category = "LocalSync")
	FOnFullSynchSignal OnFullSynch;

	// ============================================
	// Member Variables (from JSON memberVariables)
	// ============================================

	/** Working directory path */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString WorkingDir;

	/** Current model identifier */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString CurrentModel;

	/** File content string */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString FileContent;

	/** Whether commit is in progress */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	bool bCommitInProgress = false;

	/** Array of models to submit (TODO: FileTree removed - using Spacetime types) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	TArray<FTTcDtdlInterfaceType> ModelsToSubmit;

	/** Whether in editor mode */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	bool bIsEditorMode = false;

	/** Whether menu is spawned */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	bool bMenuSpawned = false;

	/** Selected workspace item reference */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	TObjectPtr<UWorkspaceItemWidget> SelectedItemRef;

	/** Context menu checker */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	TObjectPtr<UMenuListener> ContextMenuChecker;

	/** Workspace item reference */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	TObjectPtr<UWorkspaceItemWidget> WorkspaceItemRef;

	// ============================================
	// Functions (from JSON functions section)
	// ============================================

	/** Mark local changes between local and backend file trees */
	UFUNCTION(BlueprintCallable, Category = "LocalSync")
	void MarkLocalChanges();

	/** Set throbber visibility */
	UFUNCTION(BlueprintCallable, Category = "LocalSync")
	void SetThrobberVisibility(bool bVisible);

	/** Check TT comp on all models */
	UFUNCTION(BlueprintCallable, Category = "LocalSync")
	void CheckTTCompOnAllModels();

	/** Update context on all models if needed */
	UFUNCTION(BlueprintCallable, Category = "LocalSync")
	void UpdateContextOnAllModelsIfNeeded();

	/** Set editor mode */
	UFUNCTION(BlueprintCallable, Category = "LocalSync")
	void SetEditorMode();

	/** Reset values (custom event from JSON) */
	UFUNCTION(BlueprintCallable, Category = "LocalSync")
	void ResetValues();

	/** Refresh (custom event from JSON) */
	UFUNCTION(BlueprintCallable, Category = "LocalSync")
	void Refresh();

	/** Update defaults (custom event from JSON) */
	UFUNCTION(BlueprintCallable, Category = "LocalSync")
	void UpdateDefaults();

	/** Submit single model (TODO: FileTree removed - changed to Spacetime type) */
	UFUNCTION(BlueprintCallable, Category = "LocalSync")
	void SubmitSingleModel(const FTTcDtdlInterfaceType& InModel);

	/** Widget refresh (custom event from JSON) */
	UFUNCTION(BlueprintCallable, Category = "LocalSync")
	void WidgetRefresh();

	/** On activate (custom event from JSON) */
	UFUNCTION(BlueprintCallable, Category = "LocalSync")
	void OnActivate();

	/**
	 * Populate the models from Spacetime.
	 * This forwards to the file tree widget to populate models directly from Spacetime.
	 */
	UFUNCTION(BlueprintCallable, Category = "LocalSync")
	void PopulateModels(const FString& ConnectionName, const TArray<FTTcDtdlInterfaceType>& Models);

	/** Refresh models from the Spacetime database */
	UFUNCTION(BlueprintCallable, Category = "LocalSync")
	void RefreshFromDatabase();

	// ============================================
	// Widget Accessors
	// ============================================

	/** Get the file tree base widget */
	UFUNCTION(BlueprintCallable, Category = "LocalSync")
	UFileTreeBaseWidget* GetFileTreeBase() const { return WBP_FileTreeBase; }

	/** Get the edit model widget */
	UFUNCTION(BlueprintCallable, Category = "LocalSync")
	UEditModelProgrammaticWidget* GetEditModel() const { return WBP_EditModel; }

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativePreConstruct() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

private:
	void BuildWidgetTree();

	// ============================================
	// Delegate Handlers (from JSON K2Node_ComponentBoundEvent)
	// ============================================

	// WBP_EditModel delegate handlers
	UFUNCTION()
	void HandleEditModelOnClose();

	UFUNCTION()
	void HandleEditModelOnSaveAndClose();

	// WBP_FileTreeBase delegate handlers
	UFUNCTION()
	void HandleFileTreeOnRemoveClicked(const FString& FilePath);

	UFUNCTION()
	void HandleFileTreeAddButtonClicked();

	// TODO: FileTree removed - changed signature to match new delegate
	UFUNCTION()
	void HandleFileTreeOnSelectionChange(bool AnyObjectSelected, UWidget* RightCenterAnchor, UWorkspaceItemWidget* Item, const FString& Dtmi);

	UFUNCTION()
	void HandleFileTreeAddBaseModelButtonClicked();

	UFUNCTION()
	void HandleFileTreeAddComponentButtonClicked();

	UFUNCTION()
	void HandleFileTreeOnModelEdited(const FString& InConnectionName, UWorkspaceItemWidget* InWorkspaceItemRef, const FTTcDtdlInterfaceType& InSTDBModelRef);

	// ============================================
	// Widget References (from JSON namedWidgets)
	// ============================================

	UPROPERTY()
	TObjectPtr<UBorder> Border_0;

	UPROPERTY()
	TObjectPtr<UOverlay> Overlay_0;

	UPROPERTY()
	TObjectPtr<UFileTreeBaseWidget> WBP_FileTreeBase;

	UPROPERTY()
	TObjectPtr<UEditModelProgrammaticWidget> WBP_EditModel;

	UPROPERTY()
	TObjectPtr<UBorder> ThrobberBorder;

	UPROPERTY()
	TObjectPtr<UVerticalBox> VerticalBox_0;

	UPROPERTY()
	TObjectPtr<UTextBlock> TextBlock_110;

	UPROPERTY()
	TObjectPtr<UThrobber> Throbber;

	bool bWidgetTreeBuilt = false;
};
