// Copyright 2026 Arvikasoft.


#include "TurboTwinToolsFrameworkSubsystem.h"
#include "InteractiveToolsContext.h"
#include "Tools/TwinInteractionToolProgrammatic.h"
#include "Tools/DeleteRelationshipTool.h"
#include "Tools/TwinSpawnerTool.h"
#include "Tools/AddRelationshipTool.h"
#include "TwinActor.h"
#include "Highlight/TwinHighlightSubsystem.h"
#include "ProjectSettings/TurboTwinSettings.h"
#include "Components/MeshComponent.h"
#include "Components/PostProcessComponent.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "HAL/IConsoleManager.h" // r.CustomDepth enforcement for the selection/highlight stencil

#if WITH_EDITOR
#include "Editor.h"
//#include "TurboTwinToolEdMode.h"
#include "EditorModeManager.h" // For FEditorModeTools full definition
#include "EditorViewportClient.h"
#include "LevelEditorViewport.h"
#include "LevelEditor.h"
#include "ILevelEditor.h"
#include "Modules/ModuleManager.h"
#include "Editor/Transactor.h"
#endif

void UTurboTwinToolsFrameworkSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	UWorld* World = GetWorld();
	UE_LOG(LogTemp, Warning, TEXT("TurboTwinToolsFrameworkSubsystem::Initialize - World=%s WorldType=%d"),
		World ? *World->GetName() : TEXT("null"),
		World ? (int)World->WorldType : -1);

	OnSelectionModified.AddWeakLambda(this, [this](UTurboTwinToolsFrameworkSubsystem*) { UpdatePostProcessWeights(); });

	// Register all C++ tools directly (no Blueprint loading needed)
	RegisterScriptableTool(TEXT("DeleteRelationship"), UDeleteRelationshipTool::StaticClass());
	RegisterScriptableTool(TEXT("TwinSpawner"), UTwinSpawnerTool::StaticClass());
	RegisterScriptableTool(TEXT("AddRelationship"), UAddRelationshipTool::StaticClass());

	// TODO: This actually has to be done in the GameMode because the game world hasn't been created yet at this point, so we don't have a valid world to check the type of. We can move this logic to the GameMode or we can set up some kind of event listener for when worlds are created and start the tool then. The main thing is that we only want to start the tool in runtime contexts (PIE and standalone game), not in Editor mode where the Editor Mode system will handle starting the tool.
	//// Register and start TwinInteractionTool for runtime (PIE and standalone)
	//// In Editor mode, TurboTwinToolEdMode::Enter handles this, but for PIE we need to start it here
	//bool bIsPIE = World && World->WorldType == EWorldType::PIE;
	//bool bIsGame = World && World->WorldType == EWorldType::Game;
	//bool bIsPlayInEditor = World && World->IsPlayInEditor();

	//UE_LOG(LogTemp, Warning, TEXT("TurboTwinToolsFrameworkSubsystem: Checking if should start tool - WorldType=%d, bIsPIE=%d, bIsGame=%d, bIsPlayInEditor=%d"),
	//	World ? (int)World->WorldType : -1, bIsPIE, bIsGame, bIsPlayInEditor);

	//if (bIsPIE || bIsGame || bIsPlayInEditor)
	//{
	//	UE_LOG(LogTemp, Warning, TEXT("TurboTwinToolsFrameworkSubsystem: WorldType matched! Starting tool..."));
	//	RegisterAndStartMainToolScriptable(UTwinInteractionToolProgrammatic::StaticClass(), TEXT("TwinInteractionTool"));
	//	UE_LOG(LogTemp, Warning, TEXT("TurboTwinToolsFrameworkSubsystem: Started TwinInteractionTool for runtime world"));
	//}
	//else
	//{
	//	UE_LOG(LogTemp, Warning, TEXT("TurboTwinToolsFrameworkSubsystem: WorldType did not match PIE or Game, skipping tool start"));
	//}
}

void UTurboTwinToolsFrameworkSubsystem::StartMainTool()
{
	if (!HaveActiveTool())
	{
		UInteractiveTool* Tool = BeginToolByName(MainToolName);
		if (Tool)
		{
			GetToolManager()->ConfigureChangeTrackingMode(EToolChangeTrackingMode::FullUndoRedo);
			UE_LOG(LogTemp, Log, TEXT("TurboTwinToolsFramework: Started main tool '%s'"), *MainToolName);
		}
	}
}

void UTurboTwinToolsFrameworkSubsystem::ShutdownMainToolOnSessionEnd()
{
	ClearSelection();

	// TODO: might not wanna do this but it servers us nicely for now to clear the selection on tool shutdown to prevent stale selection state if we have any issues with tool cleanup that prevents proper deselection of actors. We can remove this later if we find a better solution.
	ClearHistory();

	if (HaveActiveTool())
	{
		ShutdownActiveTool(EToolShutdownType::Completed);
		UE_LOG(LogTemp, Log, TEXT("TurboTwinToolsFramework: Shutdown main tool"));
	}
}

void UTurboTwinToolsFrameworkSubsystem::ClearSelection()
{
	if (SelectedSceneObjects.Num() > 0)
	{
		BeginSelectionChange();

		for (AActor* SO : SelectedSceneObjects)
		{
			ClearHighlightMaterial(SO);
		}
		SelectedSceneObjects.Reset();

		EndSelectionChange();
		OnSelectionModified.Broadcast(this);
	}
}

void UTurboTwinToolsFrameworkSubsystem::ClearAllHighlight()
{
	for (AActor* SO : SelectedSceneObjects)
	{
		ClearHighlightMaterial(SO);
	}
}

void UTurboTwinToolsFrameworkSubsystem::RestoreAllHighlight()
{
	for (AActor* SO : SelectedSceneObjects)
	{
		HighlightMaterial(SO);
	}
}

void UTurboTwinToolsFrameworkSubsystem::SetSelected(AActor* SceneObject, bool bDeselect, bool bDeselectOthers)
{
	const bool bWasSelected = SelectedSceneObjects.Contains(SceneObject);
	if (bDeselect && !bWasSelected)
	{
		return; // nothing to deselect, so no undo step either
	}

	BeginSelectionChange();
	if (bDeselect)
	{
		ClearHighlightMaterial(SceneObject);
		SelectedSceneObjects.Remove(SceneObject);
	}
	else
	{
		if (bDeselectOthers)
		{
			for (AActor* Other : SelectedSceneObjects)
			{
				if (Other != SceneObject)
				{
					ClearHighlightMaterial(Other);
				}
			}
			SelectedSceneObjects.Reset();
		}
		if (!bWasSelected)
		{
			HighlightMaterial(SceneObject);
		}
		SelectedSceneObjects.Add(SceneObject);
	}
	EndSelectionChange();
	OnSelectionModified.Broadcast(this);
}

void UTurboTwinToolsFrameworkSubsystem::ToggleSelected(AActor* SceneObject)
{
	BeginSelectionChange();

	if (SelectedSceneObjects.Contains(SceneObject))
	{
		SelectedSceneObjects.Remove(SceneObject);
		ClearHighlightMaterial(SceneObject);
	}
	else
	{
		SelectedSceneObjects.Add(SceneObject);
		HighlightMaterial(SceneObject);
	}

	EndSelectionChange();
	OnSelectionModified.Broadcast(this);
}


bool UTurboTwinToolsFrameworkSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return Super::ShouldCreateSubsystem(Outer);
}

bool UTurboTwinToolsFrameworkSubsystem::DoesSupportWorldType(EWorldType::Type WorldType) const
{
	return Super::DoesSupportWorldType(WorldType);
}

void UTurboTwinToolsFrameworkSubsystem::BeginSelectionChange()
{
	check(!ActiveSelectionChange);

	ActiveSelectionChange = MakeUnique<FActorSceneSelectionChange>();
	ActiveSelectionChange->OldSelection = SelectedSceneObjects;
}

void UTurboTwinToolsFrameworkSubsystem::EndSelectionChange()
{
	check(ActiveSelectionChange);
	if (SelectedSceneObjects != ActiveSelectionChange->OldSelection)
	{
		ActiveSelectionChange->NewSelection = SelectedSceneObjects;

		if (ContextTransactionsAPI)
		{
			const FText TransactionText = NSLOCTEXT("UTurboTwinToolsFrameworkSubsystem", "SelectionChange", "Selection Change");
			GetTransactionsAPI()->AppendChange(this, MoveTemp(ActiveSelectionChange), TransactionText);
		}
	}

	ActiveSelectionChange = nullptr;
}

void UTurboTwinToolsFrameworkSubsystem::SetSelection(const TArray<AActor*>& NewSceneObjects)
{
	BeginSelectionChange();
	SetSelectionInternal(NewSceneObjects);
	EndSelectionChange();
}

void UTurboTwinToolsFrameworkSubsystem::SetSelectionInternal(const TArray<AActor*>& NewSceneObjects)
{
	// Clear old selection
	if (SelectedSceneObjects.Num() > 0)
	{
		for (AActor* SO : SelectedSceneObjects)
		{
			ClearHighlightMaterial(SO);
		}
		SelectedSceneObjects.Reset();
	}

	// Add new selection - REMOVE the SceneObjects.Contains check
	for (AActor* SO : NewSceneObjects)
	{
		if (SO && SO->IsValidLowLevel())  // Just check if actor is valid
		{
			SelectedSceneObjects.Add(SO);
			HighlightMaterial(SO);
		}
	}

	OnSelectionModified.Broadcast(this);
}

void UTurboTwinToolsFrameworkSubsystem::SetCustomDepthOnMeshes(AActor* SceneObject, bool bEnable)
{
	if (!IsValid(SceneObject)) return;

	// Find the visual model actor for twin actors
	AActor* MeshOwner = SceneObject;
	if (ATwinActor* TwinActor = Cast<ATwinActor>(SceneObject))
	{
		AActor* VisualModel = TwinActor->GetVisualModelActor();
		if (VisualModel)
		{
			MeshOwner = VisualModel;
		}
	}

	TArray<UMeshComponent*> MeshComps;
	MeshOwner->GetComponents<UMeshComponent>(MeshComps);

	UE_LOG(LogTemp, Log, TEXT("[TurboTwinTools] SetCustomDepthOnMeshes: SceneObject=%s MeshOwner=%s MeshComps=%d bEnable=%d"),
		*GetNameSafe(SceneObject), *GetNameSafe(MeshOwner), MeshComps.Num(), bEnable ? 1 : 0);

	// Selection = stencil bit 0 (value 1). Highlight = bit 1 (value 2).
	// A mesh has a single StencilValue/WriteMask, so two subsystems can't independently
	// own separate bits via write masks — the last Set-call wins at render time.
	// Resolution: the highlight subsystem ticks every frame and checks selection state,
	// writing the combined value (1 | 2 = 3) if both active. Selection just writes 1
	// here; if a highlight is active, its next tick will bump the value to 3.
	for (UMeshComponent* MeshComp : MeshComps)
	{
		if (bEnable)
		{
			MeshComp->SetCustomDepthStencilValue(1);
			MeshComp->SetCustomDepthStencilWriteMask(ERendererStencilMask::ERSM_255);
			MeshComp->SetRenderCustomDepth(true);
		}
		else
		{
			// Deselect clears all bits. If a highlight is still active, its next
			// tick will restore stencil=2 (1-frame flicker is acceptable).
			MeshComp->SetCustomDepthStencilValue(0);
			MeshComp->SetCustomDepthStencilWriteMask(ERendererStencilMask::ERSM_255);
			MeshComp->SetRenderCustomDepth(false);
		}
	}
}

void UTurboTwinToolsFrameworkSubsystem::EnsurePostProcessSetup()
{
	if (SelectionPPComponent) return;

	UWorld* World = GetWorld();
	if (!World) return;

	APlayerController* PC = World->GetFirstPlayerController();
	if (!PC || !PC->GetPawn()) return;

	const UTurboTwinSettings* Settings = UTurboTwinSettings::Get();
	if (!Settings) return;

	// Load the selection-outline post-process material.
	// Configurable via Project Settings > Plugins > TurboTwin > Materials > Selection.
	if (!SelectionPPMaterial && !Settings->SelectionOutlinePostProcessMaterial.IsNull())
	{
		SelectionPPMaterial = Settings->SelectionOutlinePostProcessMaterial.LoadSynchronous();
		if (!SelectionPPMaterial)
		{
			UE_LOG(LogTemp, Warning, TEXT("SelectionOutlinePostProcessMaterial path is set but failed to load: %s"),
				*Settings->SelectionOutlinePostProcessMaterial.ToString());
		}
	}
	if (SelectionPPMaterial && !SelectionPPMaterialMID)
	{
		SelectionPPMaterialMID = UMaterialInstanceDynamic::Create(SelectionPPMaterial, this);
	}

	// Load the twin-highlight post-process material.
	// Configurable via Project Settings > Plugins > TurboTwin > Materials > Highlight.
	if (!HighlightPPMaterial && !Settings->TwinHighlightPostProcessMaterial.IsNull())
	{
		HighlightPPMaterial = Settings->TwinHighlightPostProcessMaterial.LoadSynchronous();
		if (!HighlightPPMaterial)
		{
			UE_LOG(LogTemp, Warning, TEXT("TwinHighlightPostProcessMaterial path is set but failed to load: %s"),
				*Settings->TwinHighlightPostProcessMaterial.ToString());
		}
	}
	if (HighlightPPMaterial && !HighlightPPMaterialMID)
	{
		HighlightPPMaterialMID = UMaterialInstanceDynamic::Create(HighlightPPMaterial, this);
	}

	// Nothing to register if both materials are unset.
	if (!SelectionPPMaterialMID && !HighlightPPMaterialMID)
	{
		return;
	}

	// Enforce the plugin's hard dependency on the custom-depth STENCIL buffer.
	// The selection/highlight PP materials are full-screen (bUnbound) and mask via
	// the custom stencil written in SetCustomDepthOnMeshes. The engine default is
	// r.CustomDepth=1 (depth only, no stencil), which leaves the stencil buffer
	// unallocated and makes the material smear across the whole screen. Force
	// "Enabled with Stencil" (3) here so every project using this plugin works
	// without each having to set it in DefaultEngine.ini. Changing the CVar fires
	// OnCustomDepthChanged, which recreates scene proxies so it takes effect live.
	if (IConsoleVariable* CVarCustomDepth = IConsoleManager::Get().FindConsoleVariable(TEXT("r.CustomDepth")))
	{
		if (CVarCustomDepth->GetInt() < 3)
		{
			CVarCustomDepth->Set(TEXT("3"), ECVF_SetByCode);
			UE_LOG(LogTemp, Log, TEXT("[TurboTwin] Forced r.CustomDepth=3 (stencil) — required by the selection/highlight outline post-process."));
		}
	}

	// Create and attach the post-process component to the player pawn. Both
	// outline and highlight share the same component as additional weighted
	// blendables — they read different stencil bits and don't interfere.
	SelectionPPComponent = NewObject<UPostProcessComponent>(PC->GetPawn());
	if (SelectionPPMaterialMID)
	{
		SelectionPPComponent->Settings.WeightedBlendables.Array.Add(FWeightedBlendable(1.0f, SelectionPPMaterialMID));
	}
	if (HighlightPPMaterialMID)
	{
		SelectionPPComponent->Settings.WeightedBlendables.Array.Add(FWeightedBlendable(1.0f, HighlightPPMaterialMID));
	}
	SelectionPPComponent->bUnbound = true;
	SelectionPPComponent->RegisterComponent();
	SelectionPPComponent->AttachToComponent(PC->GetPawn()->GetRootComponent(), FAttachmentTransformRules::KeepRelativeTransform);

	UE_LOG(LogTemp, Log, TEXT("TurboTwin post-process component created (outline=%d, highlight=%d)"),
		SelectionPPMaterialMID ? 1 : 0, HighlightPPMaterialMID ? 1 : 0);

	UpdatePostProcessWeights();
}

void UTurboTwinToolsFrameworkSubsystem::UpdatePostProcessWeights()
{
	if (!SelectionPPComponent)
	{
		return;
	}

	// Each unbound blendable costs a full-screen pass even when no stencil bit is set; the
	// view skips a blendable at weight 0. The component's Settings are read every frame.
	const UTwinHighlightSubsystem* Highlights = GetWorld() ? GetWorld()->GetSubsystem<UTwinHighlightSubsystem>() : nullptr;
	const float Weight = (SelectedSceneObjects.Num() > 0 || (Highlights && Highlights->HasActiveHighlights())) ? 1.0f : 0.0f;
	for (FWeightedBlendable& Blendable : SelectionPPComponent->Settings.WeightedBlendables.Array)
	{
		Blendable.Weight = Weight;
	}
}

void UTurboTwinToolsFrameworkSubsystem::ApplySelectionMaterial(AActor* SceneObject)
{
	if (!IsValid(SceneObject)) return;

	// Resolve material from settings. None means "no swap" -- bail silently.
	const UTurboTwinSettings* Settings = UTurboTwinSettings::Get();
	if (!Settings || Settings->SelectionMaterial.IsNull())
	{
		return;
	}
	if (!SelectionSwapBaseMaterial)
	{
		SelectionSwapBaseMaterial = Settings->SelectionMaterial.LoadSynchronous();
		if (!SelectionSwapBaseMaterial)
		{
			UE_LOG(LogTemp, Warning, TEXT("SelectionMaterial path is set but failed to load: %s"),
				*Settings->SelectionMaterial.ToString());
			return;
		}
	}

	// Resolve mesh owner (for ATwinActor, the visual model actor).
	AActor* MeshOwner = SceneObject;
	if (ATwinActor* TwinActor = Cast<ATwinActor>(SceneObject))
	{
		if (AActor* VisualModel = TwinActor->GetVisualModelActor())
		{
			MeshOwner = VisualModel;
		}
	}

	TArray<UMeshComponent*> MeshComps;
	MeshOwner->GetComponents<UMeshComponent>(MeshComps);
	if (MeshComps.Num() == 0) return;

	// Don't double-apply if this actor is already in the state map.
	if (SelectionMaterialStates.Contains(SceneObject)) return;

	FSelectionMaterialState& State = SelectionMaterialStates.Add(SceneObject);
	State.SwapMID = UMaterialInstanceDynamic::Create(SelectionSwapBaseMaterial, this);
	if (!State.SwapMID)
	{
		SelectionMaterialStates.Remove(SceneObject);
		return;
	}

	for (UMeshComponent* MeshComp : MeshComps)
	{
		const int32 NumSlots = MeshComp->GetNumMaterials();
		if (NumSlots <= 0) continue;

		FSelectionMeshMaterials& Saved = State.SavedSlots.AddDefaulted_GetRef();
		Saved.MeshComp = MeshComp;
		Saved.OriginalMaterials.Reserve(NumSlots);
		for (int32 SlotIdx = 0; SlotIdx < NumSlots; ++SlotIdx)
		{
			Saved.OriginalMaterials.Add(MeshComp->GetMaterial(SlotIdx));
			MeshComp->SetMaterial(SlotIdx, State.SwapMID);
		}
	}
}

void UTurboTwinToolsFrameworkSubsystem::RestoreSelectionMaterial(AActor* SceneObject)
{
	if (!SceneObject) return;

	FSelectionMaterialState* State = SelectionMaterialStates.Find(SceneObject);
	if (!State) return;

	for (const FSelectionMeshMaterials& Saved : State->SavedSlots)
	{
		UMeshComponent* MeshComp = Saved.MeshComp.Get();
		if (!MeshComp) continue;
		const int32 NumSlots = FMath::Min(MeshComp->GetNumMaterials(), Saved.OriginalMaterials.Num());
		for (int32 SlotIdx = 0; SlotIdx < NumSlots; ++SlotIdx)
		{
			MeshComp->SetMaterial(SlotIdx, Saved.OriginalMaterials[SlotIdx]);
		}
	}

	SelectionMaterialStates.Remove(SceneObject);
}

void UTurboTwinToolsFrameworkSubsystem::SetSelectionOutlineColor(const FLinearColor& Color)
{
	EnsurePostProcessSetup();
	if (SelectionPPMaterialMID)
	{
		SelectionPPMaterialMID->SetVectorParameterValue(TEXT("OutlineColor"), Color);
	}
}

void UTurboTwinToolsFrameworkSubsystem::SetTwinHighlightParams(const FLinearColor& Color, float Intensity, float Opacity, float FresnelPower)
{
	EnsurePostProcessSetup();
	UpdatePostProcessWeights();
	if (HighlightPPMaterialMID)
	{
		HighlightPPMaterialMID->SetVectorParameterValue(TEXT("Color"), Color);
		HighlightPPMaterialMID->SetScalarParameterValue(TEXT("Intensity"), Intensity);
		HighlightPPMaterialMID->SetScalarParameterValue(TEXT("Opacity"), Opacity);
		HighlightPPMaterialMID->SetScalarParameterValue(TEXT("FresnelPower"), FresnelPower);
	}
}

void UTurboTwinToolsFrameworkSubsystem::ClearHighlightMaterial(AActor* SceneObject)
{
	SetCustomDepthOnMeshes(SceneObject, false);
	RestoreSelectionMaterial(SceneObject);
}

void UTurboTwinToolsFrameworkSubsystem::HighlightMaterial(AActor* SceneObject)
{
	EnsurePostProcessSetup();
	SetCustomDepthOnMeshes(SceneObject, true);
	ApplySelectionMaterial(SceneObject);
}

void FActorSceneSelectionChange::Apply(UObject* Object)
{
	if (UTurboTwinToolsFrameworkSubsystem* Subsystem = Cast<UTurboTwinToolsFrameworkSubsystem>(Object))
	{
		Subsystem->SetSelectionInternal(NewSelection);
	}
}
void FActorSceneSelectionChange::Revert(UObject* Object)
{
	if (UTurboTwinToolsFrameworkSubsystem* Subsystem = Cast<UTurboTwinToolsFrameworkSubsystem>(Object))
	{
		Subsystem->SetSelectionInternal(OldSelection);
	}
}

bool FActorSceneSelectionChange::HasExpired(UObject* Object) const
{
	UTurboTwinToolsFrameworkSubsystem* Subsystem = Cast<UTurboTwinToolsFrameworkSubsystem>(Object);
	if (!Subsystem)
	{
		return true; // Subsystem gone = expired
	}

	// Check if the tool is still active
	UInteractiveTool* ActiveTool = Subsystem->GetActiveTool();
	if (!ActiveTool)
	{
		return true; // No active tool = expired
	}

	// Check if it's the TwinInteractionTool
	if (!ActiveTool->IsA(UTwinInteractionTool::StaticClass()))
	{
		return true; // Different tool active = expired
	}

	// Check if ToolsFrameworkEdMode is still active (only in Editor)
	UWorld* World = Subsystem->GetWorld();
	if (!World || World->WorldType != EWorldType::Editor)
	{
		return false; // Runtime world = always valid
	}

	// TODO: Do we need this check anymore?
//#if WITH_EDITOR
//	// Check if ToolsFrameworkEdMode is active
//	if (!GLevelEditorModeTools().IsModeActive(UTurboTwinToolEdMode::EM_TurboTwinToolMode))
//	{
//		return true; // EdMode not active = expired
//	}
//#endif

	return false; // All checks passed = not expired
}

UInteractiveTool* UTurboTwinToolsFrameworkSubsystem::BeginContextualTool(FString ToolName)
{
	if (HaveActiveTool())
	{
		// Store current tool (should be main tool)
		UInteractiveTool* CurrentTool = GetActiveTool();
		if (CurrentTool)
		{
			PreviousToolName = CurrentTool->GetClass()->GetName();
		}

		// Shutdown current tool
		ShutdownActiveTool();
	}

	// Start contextual tool
	bInContextualTool = true;
	UE_LOG(LogTemp, Log, TEXT("TurboTwin: Started contextual tool '%s'"), *ToolName);

	return BeginToolByName(ToolName);
}

void UTurboTwinToolsFrameworkSubsystem::EndContextualTool(EToolShutdownType ShutdownTypeIn)
{
	if (bInContextualTool)
	{
		// Shutdown contextual tool
		if (HaveActiveTool())
		{
			ShutdownActiveTool(ShutdownTypeIn);
		}

		// Restart main tool
		BeginToolByName(MainToolName);
		bInContextualTool = false;

		UE_LOG(LogTemp, Log, TEXT("TurboTwin: Ended contextual tool, restarted main tool '%s'"), *MainToolName);
	}
}

bool UTurboTwinToolsFrameworkSubsystem::HasCancellableTool()
{
	return HaveActiveTool() && GetToolManager()->GetActiveToolName(EToolSide::Mouse) != MainToolName;
}

void UTurboTwinToolsFrameworkSubsystem::RegisterAndStartMainTool(TSubclassOf<UInteractiveToolBuilder> ToolBuilderClass, FString ToolName)
{
	if (!ToolBuilderClass)
	{
		UE_LOG(LogTemp, Error, TEXT("TurboTwin: Cannot register tool - ToolBuilderClass is null"));
		return;
	}

	// Register the tool using parent class functionality
	bool bSuccess = RegisterTool(ToolName, ToolBuilderClass);
	if (bSuccess)
	{
		// Store as main tool name
		MainToolName = ToolName;

		// Auto-start the tool
		UInteractiveTool* Tool = BeginToolByName(ToolName);
		if (Tool)
		{
			UE_LOG(LogTemp, Log, TEXT("TurboTwin: Successfully registered and started main tool '%s'"), *ToolName);
		}
		else
		{
			UE_LOG(LogTemp, Warning, TEXT("TurboTwin: Tool '%s' registered but failed to start"), *ToolName);
		}
	}
	else
	{
		UE_LOG(LogTemp, Error, TEXT("TurboTwin: Failed to register tool '%s'"), *ToolName);
	}
}

void UTurboTwinToolsFrameworkSubsystem::RegisterAndStartMainToolScriptable(TSubclassOf<UScriptableModularBehaviorTool> ToolClass, FString ToolName)
{
	if (!ToolClass)
	{
		UE_LOG(LogTemp, Error, TEXT("TurboTwin: Cannot register scriptable tool - ToolClass is null"));
		return;
	}

	GetToolManager()->ConfigureChangeTrackingMode(EToolChangeTrackingMode::NoChangeTracking);
	 
	// Register the scriptable tool using parent class functionality
	bool bSuccess = RegisterScriptableTool(ToolName, ToolClass);
	if (bSuccess)
	{
		// Store as main tool name
		MainToolName = ToolName;

		// Auto-start the tool
		UInteractiveTool* Tool = BeginToolByName(ToolName);
		if (Tool)
		{
			UE_LOG(LogTemp, Log, TEXT("TurboTwin: Successfully registered and started main scriptable tool '%s'"), *ToolName);
			GetToolManager()->ConfigureChangeTrackingMode(EToolChangeTrackingMode::FullUndoRedo);
		}
		else
		{
			UE_LOG(LogTemp, Warning, TEXT("TurboTwin: Scriptable tool '%s' registered but failed to start"), *ToolName);
		}
	}
	else
	{
		UE_LOG(LogTemp, Error, TEXT("TurboTwin: Failed to register scriptable tool '%s'"), *ToolName);
	}
}


//void FAddRemoveSceneObjectChange::Apply(UObject* Object)
//{
//	if (bAdded)
//	{
//		URuntimeMeshSceneSubsystem::Get()->AddSceneObjectInternal(SceneObject, true);
//	}
//	else
//	{
//		URuntimeMeshSceneSubsystem::Get()->RemoveSceneObjectInternal(SceneObject, true);
//	}
//}
//
//void FAddRemoveSceneObjectChange::Revert(UObject* Object)
//{
//	if (bAdded)
//	{
//		URuntimeMeshSceneSubsystem::Get()->RemoveSceneObjectInternal(SceneObject, true);
//	}
//	else
//	{
//		URuntimeMeshSceneSubsystem::Get()->AddSceneObjectInternal(SceneObject, true);
//	}
//}
//



//bool FEdModeAwareToolActivationChange::HasExpired(UObject* Object) const
//{
//	UInteractiveToolManager* ToolManager = CastChecked<UInteractiveToolManager>(Object);
//	
//	const bool ToolManagerActive = (ToolManager == nullptr) || (ToolManager->IsActive() == false);
//
//#if WITH_EDITOR
//	// Check if ToolsFrameworkEdMode is active
//	if (!GLevelEditorModeTools().IsModeActive(UTurboTwinToolEdMode::EM_TurboTwinToolMode))
//	{
//		return ToolManagerActive; // EdMode not active = expired
//	}
//#endif
//
//	return ToolManagerActive;
//}
