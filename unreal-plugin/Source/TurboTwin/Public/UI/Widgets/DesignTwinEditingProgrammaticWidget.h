// Copyright 2026 Arvikasoft.
// Converted from: /TurboTwin/Blueprints/UI/Widgets/Shared/Twins/WBP_DesignTwinEditing

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "DesignTwinEditingProgrammaticWidget.generated.h"

class UBorder;
class UVerticalBox;
class UHorizontalBox;
class UWidgetSwitcher;
class UTwinManagerCoreProgrammaticWidget;
class UDialogEmptyWidget;
class UEditTwinCoreProgrammaticWidget;
class UTwinItemProgrammaticWidget;

/** Delegate for showing orphaned twins */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnShowOrphanedTwinsDelegate);

/**
 * Programmatic C++ implementation of WBP_DesignTwinEditing.
 * Twin editing design-time widget that manages twin list and edit twin core dialog.
 *
 * Converted from: /TurboTwin/Blueprints/UI/Widgets/Shared/Twins/WBP_DesignTwinEditing
 */
UCLASS(BlueprintType, Blueprintable)
class TURBOTWIN_API UDesignTwinEditingProgrammaticWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UDesignTwinEditingProgrammaticWidget(const FObjectInitializer& ObjectInitializer);

	// ============================================
	// Delegates (from JSON delegates section)
	// ============================================

	/** Called when showing orphaned twins */
	UPROPERTY(BlueprintAssignable, Category = "DesignTwinEditing")
	FOnShowOrphanedTwinsDelegate OnShowOrphanedTwins;

	// ============================================
	// Functions (from JSON functions section)
	// ============================================

	/** Show the Edit Twin Core dialog for a specific twin */
	UFUNCTION(BlueprintCallable, Category = "DesignTwinEditing")
	UEditTwinCoreProgrammaticWidget* ShowEditTwinCoreDialog(UTwinItemProgrammaticWidget* TwinItemWidgetRef);

	/** Show the Edit Twin Core dialog for creating a new twin */
	UFUNCTION(BlueprintCallable, Category = "DesignTwinEditing")
	UEditTwinCoreProgrammaticWidget* ShowEditTwinCoreDialogForNewTwin(const FString& ModelId);

	/** Hide the Edit Twin Core dialog */
	UFUNCTION(BlueprintCallable, Category = "DesignTwinEditing")
	void HideEditTwinCore();

	// ============================================
	// Widget Accessors
	// ============================================

	/** Get the Twin Manager Core widget */
	UFUNCTION(BlueprintCallable, Category = "DesignTwinEditing")
	UTwinManagerCoreProgrammaticWidget* GetTwinManagerCore() const { return WB_TwinManagerCore; }

	/** Get the Edit Twin Core widget */
	UFUNCTION(BlueprintCallable, Category = "DesignTwinEditing")
	UEditTwinCoreProgrammaticWidget* GetEditTwinCore() const { return WBP_EditTwinCore; }

	/** Get the Widget Switcher */
	UFUNCTION(BlueprintCallable, Category = "DesignTwinEditing")
	UWidgetSwitcher* GetWidgetSwitcher() const { return WidgetSwitcher; }

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

private:
	void BuildWidgetTree();

	// ============================================
	// Event Handlers
	// ============================================

	/** Handle cancel new twin event from EditTwinCore */
	UFUNCTION()
	void HandleOnCancelNewTwin();

	/** Handle save twin completed event from EditTwinCore */
	UFUNCTION()
	void HandleOnSaveTwinCompleted();

	/** Handle create new twin dispatcher from TwinManagerCore toolbar */
	UFUNCTION()
	void HandleCreateNewTwin();

	// ============================================
	// Widget References (from JSON namedWidgets)
	// ============================================

	UPROPERTY()
	TObjectPtr<UBorder> OuterBorder;

	UPROPERTY()
	TObjectPtr<UBorder> InnerBorder;

	UPROPERTY()
	TObjectPtr<UVerticalBox> VerticalBox_0;

	UPROPERTY()
	TObjectPtr<UHorizontalBox> TwinEditor;

	UPROPERTY()
	TObjectPtr<UWidgetSwitcher> WidgetSwitcher;

	UPROPERTY()
	TObjectPtr<UTwinManagerCoreProgrammaticWidget> WB_TwinManagerCore;

	UPROPERTY()
	TObjectPtr<UDialogEmptyWidget> EditTwinCoreDialog;

	UPROPERTY()
	TObjectPtr<UEditTwinCoreProgrammaticWidget> WBP_EditTwinCore;

	bool bWidgetTreeBuilt = false;
};
