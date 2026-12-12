// Copyright 2026 Arvikasoft.
// Converted from: /TurboTwin/Blueprints/System/ST_TwinInteractionTool

#include "Tools/TwinInteractionToolProgrammatic.h"
#include "TwinActor.h"
#include "Actors/TTwinActor.h"
#include "UI/Widgets/EditTwinCoreProgrammaticWidget.h"
#include "UI/Widgets/TwinActorContextMenuWidget.h"
#include "UI/Widgets/DeleteConfirmationWidget.h"
#include "GenericUtilityFunctions.h"
#include "TurboTwinToolsFrameworkSubsystem.h"
#include "Tools/AddRelationshipTool.h"
#include "Tools/DeleteRelationshipTool.h"
#include "STDBConnectionManager.h"
#include "TwinInfo/TwinInfoPanelSubsystem.h"
#include "Engine/World.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Kismet/GameplayStatics.h"

void UTwinInteractionToolProgrammatic::Setup()
{
	Super::Setup();

	// Add delete key binding using the same pattern as base class key bindings
	FOnKeyStateToggleDelegate DeleteKeyPressedDelegate;
	DeleteKeyPressedDelegate.BindDynamic(this, &UTwinInteractionToolProgrammatic::HandleDeleteKeyPressed);

	FOnKeyStateToggleDelegate DeleteKeyReleasedDelegate; // Not needed for delete
	FOnForceEndCaptureDelegate_ScriptableTools DeleteForceEndDelegate; // Not needed for delete

	FMouseBehaviorModiferCheckDelegate DeleteKeyModifierCheckDelegate;
	DeleteKeyModifierCheckDelegate.BindDynamic(this, &UTwinInteractionToolProgrammatic::CheckDeleteKeyModifiers);

	AddSingleKeyInputBehavior(
		DeleteKeyPressedDelegate,
		DeleteKeyReleasedDelegate,
		DeleteForceEndDelegate,
		EKeys::Delete,
		DeleteKeyModifierCheckDelegate,
		50 // Priority
	);
}

void UTwinInteractionToolProgrammatic::Shutdown(EToolShutdownType ShutdownType)
{
	// Clear overlay widget if active
	ClearOverlayWidget();

	// Clean up references
	TwinActorRef = nullptr;
	TwinEditWidgetRef = nullptr;
	CurrentContextMenu = nullptr;
	CurrentDeleteDialog = nullptr;
	RightClickedActor = nullptr;
	PendingDeleteActor = nullptr;

	Super::Shutdown(ShutdownType);
}

void UTwinInteractionToolProgrammatic::HandleDeleteKeyPressed(FKey Key, FScriptableToolModifierStates Modifiers)
{
	// Get the current selection from the tools subsystem
	if (UTurboTwinToolsFrameworkSubsystem* ToolsSubsystem = GetWorld()->GetSubsystem<UTurboTwinToolsFrameworkSubsystem>())
	{
		TArray<AActor*> Selection = ToolsSubsystem->GetSelection();

		if (Selection.Num() > 0)
		{
			// Show delete confirmation for the first selected twin
			// (Could be extended to handle multiple selections)
			AActor* FirstSelected = Selection[0];
			if (Cast<ATwinActor>(FirstSelected))
			{
				ShowDeleteConfirmationDialog(FirstSelected);
			}
		}
	}
}

bool UTwinInteractionToolProgrammatic::CheckDeleteKeyModifiers(const FInputDeviceState& InputDeviceState)
{
	// Only capture delete key when we have a selection
	if (UTurboTwinToolsFrameworkSubsystem* ToolsSubsystem = GetWorld()->GetSubsystem<UTurboTwinToolsFrameworkSubsystem>())
	{
		return ToolsSubsystem->GetSelection().Num() > 0;
	}
	return false;
}

void UTwinInteractionToolProgrammatic::OnTwinSelected(AActor* TwinActor)
{
	Super::OnTwinSelected(TwinActor);

	const ATwinActor* Twin = Cast<ATwinActor>(TwinActor);
	UWorld* World = GetWorld();
	if (UTwinInfoPanelSubsystem* Info = (Twin && World) ? World->GetSubsystem<UTwinInfoPanelSubsystem>() : nullptr)
	{
		// One panel at a time: a replace-select fires no OnTwinDeselected for the old twin.
		Info->HideTwinInfo();
		// Both name lists empty: every property and telemetry of the twin.
		Info->ShowTwinInfo(Twin->GetTwinId(), {}, {});
	}
}

void UTwinInteractionToolProgrammatic::OnTwinDeselected(AActor* TwinActor)
{
	Super::OnTwinDeselected(TwinActor);

	const ATwinActor* Twin = Cast<ATwinActor>(TwinActor);
	UWorld* World = GetWorld();
	if (UTwinInfoPanelSubsystem* Info = (Twin && World) ? World->GetSubsystem<UTwinInfoPanelSubsystem>() : nullptr)
	{
		Info->HideTwinInfoFor(Twin->GetTwinId());
	}
}

void UTwinInteractionToolProgrammatic::OnTwinRightClicked(AActor* InTwinActorRef)
{
	if (!InTwinActorRef)
	{
		return;
	}

	// Store the right-clicked actor
	RightClickedActor = InTwinActorRef;
	TwinActorRef = Cast<ATwinActor>(InTwinActorRef);

	// Get the parent widget for context menus
	UUserWidget* ParentWidget = GetContextMenuParentWidget();

	// Create context menu widget
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	APlayerController* PC = World->GetFirstPlayerController();
	UTwinActorContextMenuWidget* ContextMenu = CreateWidget<UTwinActorContextMenuWidget>(PC, UTwinActorContextMenuWidget::StaticClass());

	if (!ContextMenu)
	{
		return;
	}

	CurrentContextMenu = ContextMenu;

	// Set up context menu properties
	ContextMenu->TwinActorRef = InTwinActorRef;
	ContextMenu->ToolRef = this;

	// Set relationship lines visibility state if available from twin actor
	// Note: bRelationshipLinesVisible would need to be tracked per-actor or globally

	// Bind to context menu button events
	ContextMenu->OnPropertiesButtonClicked.AddDynamic(this, &UTwinInteractionToolProgrammatic::HandlePropertiesButtonClicked);
	ContextMenu->OnDeleteButtonClicked.AddDynamic(this, &UTwinInteractionToolProgrammatic::HandleDeleteButtonClicked);
	ContextMenu->OnAddRelationshipButtonClicked.AddDynamic(this, &UTwinInteractionToolProgrammatic::HandleAddRelationshipButtonClicked);
	ContextMenu->OnRelationshipTypeSelected.AddDynamic(this, &UTwinInteractionToolProgrammatic::HandleRelationshipTypeSelected);
	ContextMenu->OnRelationshipLinesToggled.AddDynamic(this, &UTwinInteractionToolProgrammatic::HandleToggleRelationshipLinesToggled);
	ContextMenu->OnDeleteAllRelationshipsButtonClicked.AddDynamic(this, &UTwinInteractionToolProgrammatic::HandleDeleteAllRelationshipsButtonClicked);

	// Get mouse position for context menu placement
	FVector2D MousePosition = UWidgetLayoutLibrary::GetMousePositionOnPlatform();

	// Spawn the context menu
	if (ParentWidget)
	{
		UGenericUtilityFunctions::SpawnWidgetContextMenu(ContextMenu, ParentWidget, MousePosition);
	}
}

UUserWidget* UTwinInteractionToolProgrammatic::GetContextMenuParentWidget()
{
	// Get all widgets to find a suitable parent for context menu
	// The BP uses LogWidget class, but we'll use any visible widget in viewport
	TArray<UUserWidget*> FoundWidgets;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(GetWorld(), FoundWidgets, UUserWidget::StaticClass(), false);

	// Find a suitable parent widget (first visible widget in viewport)
	for (UUserWidget* Widget : FoundWidgets)
	{
		if (Widget && Widget->IsInViewport())
		{
			return Widget;
		}
	}

	return nullptr;
}

void UTwinInteractionToolProgrammatic::HandlePropertiesButtonClicked(AActor* ActorRef)
{
	if (!ActorRef)
	{
		return;
	}

	// Close context menu
	UGenericUtilityFunctions::CloseWidgetContextMenu();

	// Cast to TwinActor to get twin data
	ATwinActor* TargetTwinActor = Cast<ATwinActor>(ActorRef);
	if (!TargetTwinActor)
	{
		return;
	}

	// Store reference
	TwinActorRef = TargetTwinActor;

	// Create the edit twin widget
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	APlayerController* PC = World->GetFirstPlayerController();
	UEditTwinCoreProgrammaticWidget* EditWidget = CreateWidget<UEditTwinCoreProgrammaticWidget>(
		PC,
		UEditTwinCoreProgrammaticWidget::StaticClass()
	);

	if (!EditWidget)
	{
		UE_LOG(LogTemp, Warning, TEXT("Failed to create EditTwinCoreProgrammaticWidget"));
		return;
	}

	TwinEditWidgetRef = EditWidget;

	// Get the TwinId from the actor
	FString TwinId = TargetTwinActor->GetTwinId();

	// Get connection name from STDBConnectionManager (same pattern as TwinManagerCore)
	FString EffectiveConnectionName;
	USTDBConnectionManager* ConnectionManager = GEngine ? GEngine->GetEngineSubsystem<USTDBConnectionManager>() : nullptr;
	if (ConnectionManager)
	{
		TArray<FString> ActiveConnections = ConnectionManager->GetActiveConnectionIds();
		if (ActiveConnections.Num() > 0)
		{
			EffectiveConnectionName = ActiveConnections[0];
		}
	}
	if (EffectiveConnectionName.IsEmpty())
	{
		EffectiveConnectionName = TEXT("mainconnection");
	}

	// Bind to close clicked event
	EditWidget->OnCloseClicked.AddDynamic(this, &UTwinInteractionToolProgrammatic::HandlePropertiesCloseClicked);

	// Set as overlay widget FIRST (widget tree must be built before FillParamsById)
	SetOverlayWidget(EditWidget);

	// Set connection name before filling params (required for Spacetime data lookup)
	EditWidget->SetConnectionName(EffectiveConnectionName);

	// Fill params using TwinId - the dialog will fetch data from Spacetime cache
	EditWidget->FillParamsById(TwinId, 0);

	// Set tracked twin actor for real-time telemetry/property updates
	EditWidget->SetTrackedTwinActor(TargetTwinActor);

	UE_LOG(LogTemp, Log, TEXT("Properties widget shown for: %s"), *TwinId);
}

void UTwinInteractionToolProgrammatic::HandlePropertiesCloseClicked()
{
	// Clear the overlay widget
	ClearOverlayWidget();

	// Clean up reference
	TwinEditWidgetRef = nullptr;

	UE_LOG(LogTemp, Log, TEXT("Properties widget closed"));
}

void UTwinInteractionToolProgrammatic::HandleDeleteButtonClicked(AActor* InTwinActorRef)
{
	if (!InTwinActorRef)
	{
		return;
	}

	// Close context menu
	UGenericUtilityFunctions::CloseWidgetContextMenu();

	// Show delete confirmation dialog
	ShowDeleteConfirmationDialog(InTwinActorRef);
}

void UTwinInteractionToolProgrammatic::ShowDeleteConfirmationDialog(AActor* ActorToDelete)
{
	if (!ActorToDelete)
	{
		return;
	}

	// Store pending delete actor
	PendingDeleteActor = ActorToDelete;

	// Create delete confirmation widget
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	APlayerController* PC = World->GetFirstPlayerController();
	UDeleteConfirmationWidget* DeleteDialog = CreateWidget<UDeleteConfirmationWidget>(
		PC,
		UDeleteConfirmationWidget::StaticClass()
	);

	if (!DeleteDialog)
	{
		UE_LOG(LogTemp, Warning, TEXT("Failed to create DeleteConfirmationWidget"));
		return;
	}

	CurrentDeleteDialog = DeleteDialog;

	// Set calling object reference
	DeleteDialog->SetCallingObject(ActorToDelete);

	// Bind to OK/Cancel events
	DeleteDialog->OnOkClick.AddDynamic(this, &UTwinInteractionToolProgrammatic::HandleDeleteDialogOkClicked);
	DeleteDialog->OnCancelClick.AddDynamic(this, &UTwinInteractionToolProgrammatic::HandleDeleteDialogCancelClicked);

	// Get parent widget and spawn as context menu
	UUserWidget* ParentWidget = GetContextMenuParentWidget();
	FVector2D MousePosition = UWidgetLayoutLibrary::GetMousePositionOnPlatform();

	if (ParentWidget)
	{
		UGenericUtilityFunctions::SpawnWidgetContextMenu(DeleteDialog, ParentWidget, MousePosition);
	}

	ATwinActor* TwinActor = Cast<ATwinActor>(ActorToDelete);
	if (TwinActor)
	{
		UE_LOG(LogTemp, Log, TEXT("Delete confirmation shown for: %s"), *TwinActor->GetTwinId());
	}
}

void UTwinInteractionToolProgrammatic::HandleDeleteDialogOkClicked(UWidget* CallingWidget, UObject* CallingObject)
{
	// Close the dialog
	UGenericUtilityFunctions::CloseWidgetContextMenu();

	// Get the twin actor to delete
	ATwinActor* TwinActorToDelete = Cast<ATwinActor>(PendingDeleteActor);
	if (!TwinActorToDelete)
	{
		TwinActorToDelete = Cast<ATwinActor>(CallingObject);
	}

	if (TwinActorToDelete)
	{
		FString TwinId = TwinActorToDelete->GetTwinId();
		UE_LOG(LogTemp, Log, TEXT("Deleting twin: %s"), *TwinId);

		// TODO: Call Spacetime DeleteTwin reducer
		// The actual deletion should happen via Spacetime callback which destroys the actor

		// For now, just destroy the actor directly
		// In production, this would be triggered by the Spacetime callback
		TwinActorToDelete->Destroy();
	}

	// Clean up references
	CurrentDeleteDialog = nullptr;
	PendingDeleteActor = nullptr;
}

void UTwinInteractionToolProgrammatic::HandleDeleteDialogCancelClicked()
{
	// Close the dialog
	UGenericUtilityFunctions::CloseWidgetContextMenu();

	// Clean up references
	CurrentDeleteDialog = nullptr;
	PendingDeleteActor = nullptr;

	UE_LOG(LogTemp, Log, TEXT("Delete cancelled"));
}

void UTwinInteractionToolProgrammatic::HandleAddRelationshipButtonClicked()
{
	if (!RightClickedActor)
	{
		return;
	}

	// Save reference before BeginContextualTool — that call shuts down this tool,
	// which sets RightClickedActor to nullptr in Shutdown().
	AActor* SourceActor = RightClickedActor;

	// Close context menu
	UGenericUtilityFunctions::CloseWidgetContextMenu();

	// Start the add relationship tool as a contextual tool
	if (UTurboTwinToolsFrameworkSubsystem* ToolsSubsystem = GetWorld()->GetSubsystem<UTurboTwinToolsFrameworkSubsystem>())
	{
		// Start AddRelationshipTool as contextual tool
		UInteractiveTool* Tool = ToolsSubsystem->BeginContextualTool(TEXT("AddRelationship"));

		if (UAddRelationshipTool* AddRelTool = Cast<UAddRelationshipTool>(Tool))
		{
			// Set the source twin actor (use saved ref — RightClickedActor is null after shutdown)
			AddRelTool->DragStartActor = Cast<ATTwinActor>(SourceActor);
			UE_LOG(LogTemp, Log, TEXT("Add relationship tool started for: %s"), *SourceActor->GetName());
		}
		else
		{
			UE_LOG(LogTemp, Warning, TEXT("Failed to start AddRelationshipTool"));
		}
	}
}

void UTwinInteractionToolProgrammatic::HandleRelationshipTypeSelected(const FString& RelationshipName, const FString& TargetDtmi)
{
	if (!RightClickedActor)
	{
		return;
	}

	// Save reference before BeginContextualTool — that call shuts down this tool,
	// which sets RightClickedActor to nullptr in Shutdown().
	AActor* SourceActor = RightClickedActor;

	// Close any remaining menus
	UGenericUtilityFunctions::CloseWidgetContextMenu();

	// Start the add relationship tool as a contextual tool
	if (UTurboTwinToolsFrameworkSubsystem* ToolsSubsystem = GetWorld()->GetSubsystem<UTurboTwinToolsFrameworkSubsystem>())
	{
		UInteractiveTool* Tool = ToolsSubsystem->BeginContextualTool(TEXT("AddRelationship"));

		if (UAddRelationshipTool* AddRelTool = Cast<UAddRelationshipTool>(Tool))
		{
			// Set the source twin actor (use saved ref — RightClickedActor is null after shutdown)
			AddRelTool->DragStartActor = Cast<ATTwinActor>(SourceActor);

			// Set the selected relationship type info
			AddRelTool->SelectedRelationshipName = RelationshipName;
			AddRelTool->SelectedTargetDtmi = TargetDtmi;

			// Apply target filtering based on the selected relationship's TargetDtmi
			AddRelTool->ApplyTargetFilteringForSource();

			UE_LOG(LogTemp, Log, TEXT("Add relationship tool started: '%s' (Target: %s) Source: %s"),
				*RelationshipName, *TargetDtmi, *SourceActor->GetName());
		}
		else
		{
			UE_LOG(LogTemp, Warning, TEXT("Failed to start AddRelationshipTool"));
		}
	}
}

void UTwinInteractionToolProgrammatic::HandleToggleRelationshipLinesToggled(bool bVisible)
{
	// Close context menu first
	UGenericUtilityFunctions::CloseWidgetContextMenu();

	// Toggle relationship lines visibility on the twin actor
	if (ATwinActor* TwinActor = Cast<ATwinActor>(RightClickedActor))
	{
		if (bVisible)
		{
			// Show relationship lines (false = show all related twins, not single)
			TwinActor->VisualizeRelationships(false);
		}
		else
		{
			// Hide relationship lines
			TwinActor->RemoveRelationshipVisuals();
		}

		UE_LOG(LogTemp, Log, TEXT("Relationship lines toggled to %s for: %s"),
			bVisible ? TEXT("Visible") : TEXT("Hidden"),
			*TwinActor->GetTwinId());
	}
}

void UTwinInteractionToolProgrammatic::HandleDeleteAllRelationshipsButtonClicked(AActor* InTwinActorRef)
{
	if (!InTwinActorRef)
	{
		return;
	}

	// Close context menu first
	UGenericUtilityFunctions::CloseWidgetContextMenu();

	// Get TwinId from the actor
	ATwinActor* TwinActor = Cast<ATwinActor>(InTwinActorRef);
	if (!TwinActor)
	{
		UE_LOG(LogTemp, Warning, TEXT("HandleDeleteAllRelationshipsButtonClicked: Actor is not a TwinActor"));
		return;
	}

	FString TwinId = TwinActor->GetTwinId();
	if (TwinId.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("HandleDeleteAllRelationshipsButtonClicked: TwinId is empty"));
		return;
	}

	// Start the delete relationship tool as a contextual tool
	if (UTurboTwinToolsFrameworkSubsystem* ToolsSubsystem = GetWorld()->GetSubsystem<UTurboTwinToolsFrameworkSubsystem>())
	{
		UInteractiveTool* Tool = ToolsSubsystem->BeginContextualTool(TEXT("DeleteRelationship"));

		if (UDeleteRelationshipTool* DeleteRelTool = Cast<UDeleteRelationshipTool>(Tool))
		{
			// Set source twin ID and execute deletion for all relationships
			DeleteRelTool->SourceTwinId = TwinId;
			DeleteRelTool->ExecuteDeletion(true); // true = delete all relationships
			UE_LOG(LogTemp, Log, TEXT("Delete all relationships started for TwinId: %s"), *TwinId);
		}
		else
		{
			UE_LOG(LogTemp, Warning, TEXT("Failed to start DeleteRelationshipTool"));
		}
	}

	// Also remove relationship visuals from the actor
	TwinActor->RemoveRelationshipVisuals();
}
