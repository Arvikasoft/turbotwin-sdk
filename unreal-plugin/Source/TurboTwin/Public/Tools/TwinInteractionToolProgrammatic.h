// Copyright 2026 Arvikasoft.
// Converted from: /TurboTwin/Blueprints/System/ST_TwinInteractionTool

#pragma once

#include "CoreMinimal.h"
#include "Tools/TwinInteractionTool.h"
#include "InputState.h"
#include "TwinInteractionToolProgrammatic.generated.h"

class ATwinActor;
class UEditTwinCoreProgrammaticWidget;
class UTwinActorContextMenuWidget;
class UDeleteConfirmationWidget;

/**
 * Programmatic C++ implementation of ST_TwinInteractionTool.
 * Extends TwinInteractionTool with context menu handling for twin actors.
 *
 * Converted from: /TurboTwin/Blueprints/System/ST_TwinInteractionTool
 */
UCLASS()
class TURBOTWIN_API UTwinInteractionToolProgrammatic : public UTwinInteractionTool
{
	GENERATED_BODY()

public:
	virtual void Setup() override;
	virtual void Shutdown(EToolShutdownType ShutdownType) override;

	// ============================================
	// Variables (from JSON variables section)
	// ============================================

	/** Reference to the currently selected twin actor */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TwinInteraction")
	TObjectPtr<ATwinActor> TwinActorRef;

	/** Reference to the edit widget for the selected twin */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TwinInteraction")
	TObjectPtr<UEditTwinCoreProgrammaticWidget> TwinEditWidgetRef;

	// ============================================
	// Right-Click Override
	// ============================================

	/**
	 * Called when twin is right-clicked (via icon or mesh). Shows context menu.
	 * Overrides UTwinSelectionToolBase::OnTwinRightClicked via UTwinInteractionTool.
	 */
	virtual void OnTwinRightClicked(AActor* TwinActor) override;

protected:
	/** Selecting a twin opens its details panel (UTwinInfoPanelSubsystem, every
	 *  property and telemetry) and closes any other; deselecting closes it. */
	virtual void OnTwinSelected(AActor* TwinActor) override;
	virtual void OnTwinDeselected(AActor* TwinActor) override;

private:
	// ============================================
	// Delete Key Callbacks
	// ============================================

	/** Called when delete key is pressed */
	UFUNCTION()
	void HandleDeleteKeyPressed(FKey Key, FScriptableToolModifierStates Modifiers);

	/** Modifier check for delete key */
	UFUNCTION()
	bool CheckDeleteKeyModifiers(const FInputDeviceState& InputDeviceState);

	// ============================================
	// Helper Methods
	// ============================================

	/** Gets the parent widget for context menus */
	UFUNCTION()
	UUserWidget* GetContextMenuParentWidget();

	/** Called when properties button is clicked in context menu */
	UFUNCTION()
	void HandlePropertiesButtonClicked(AActor* ActorRef);

	/** Called when properties close button is clicked */
	UFUNCTION()
	void HandlePropertiesCloseClicked();

	/** Called when delete button is clicked in context menu */
	UFUNCTION()
	void HandleDeleteButtonClicked(AActor* InTwinActorRef);

	/** Called when add relationship button is clicked in context menu (legacy path) */
	UFUNCTION()
	void HandleAddRelationshipButtonClicked();

	/** Called when a specific relationship type is selected from the sub-menu */
	UFUNCTION()
	void HandleRelationshipTypeSelected(const FString& RelationshipName, const FString& TargetDtmi);

	/** Called when relationship lines visibility is toggled */
	UFUNCTION()
	void HandleToggleRelationshipLinesToggled(bool bVisible);

	/** Called when delete all relationships button is clicked in context menu */
	UFUNCTION()
	void HandleDeleteAllRelationshipsButtonClicked(AActor* InTwinActorRef);

	// ============================================
	// Delete Dialog Callbacks
	// ============================================

	/** Called when delete dialog OK is clicked */
	UFUNCTION()
	void HandleDeleteDialogOkClicked(UWidget* CallingWidget, UObject* CallingObject);

	/** Called when delete dialog Cancel is clicked */
	UFUNCTION()
	void HandleDeleteDialogCancelClicked();

	/** Shows the delete confirmation dialog for a twin actor */
	void ShowDeleteConfirmationDialog(AActor* ActorToDelete);

	// ============================================
	// Widget References
	// ============================================

	/** Stores current context menu widget reference */
	UPROPERTY()
	TObjectPtr<UTwinActorContextMenuWidget> CurrentContextMenu;

	/** Stores current delete confirmation widget reference */
	UPROPERTY()
	TObjectPtr<UDeleteConfirmationWidget> CurrentDeleteDialog;

	/** The actor that was right-clicked */
	UPROPERTY()
	TObjectPtr<AActor> RightClickedActor;

	/** The actor pending deletion (for delete dialog flow) */
	UPROPERTY()
	TObjectPtr<AActor> PendingDeleteActor;

};
