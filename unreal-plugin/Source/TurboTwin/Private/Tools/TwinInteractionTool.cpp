// Copyright 2026 Arvikasoft.


#include "Tools/TwinInteractionTool.h"

#include "InteractiveToolManager.h"
#include "TurboTwinToolsFrameworkSubsystem.h"

#include "BaseGizmos/CombinedTransformGizmo.h"
#include "BaseGizmos/TransformProxy.h"
#include "BaseGizmos/TransformGizmoUtil.h"

#include "Components/SceneComponent.h"

#include "TwinActor.h"
#include "Widgets/EditTwinWidget.h"
#include "Tools/TwinInteractionInterface.h"

#include "Engine/Engine.h" // Required for GEngine
#include "Kismet/GameplayStatics.h" // For UGameplayStatics
#include "Camera/PlayerCameraManager.h" // For APlayerCameraManager
#include "GameFramework/PlayerController.h" // For APlayerController

#include "STDBConnectionManager.h"
#include "ProjectSettings/TurboTwinSettings.h"
#include "Handlers/LogHandler.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Components/WidgetComponent.h"
#include "EngineUtils.h" // For TActorIterator

#if WITH_EDITOR
#include "Editor.h"
#include "LevelEditor.h"
#include "SLevelViewport.h"
#include "Selection.h"
#include "Elements/Framework/TypedElementSelectionSet.h"
#include "Elements/Framework/EngineElementsLibrary.h"
#include "UnrealEdGlobals.h"
#include "EditorModeManager.h"
#include "EditorModes.h"
#endif

void UTwinInteractionTool::Setup()
{
	Super::Setup();

	// Add ALT key input behavior for terrain snapping toggle
	FOnKeyStateToggleDelegate AltKeyPressedDelegate;
	AltKeyPressedDelegate.BindDynamic(this, &UTwinInteractionTool::OnAltKeyPressed);

	FOnKeyStateToggleDelegate AltKeyReleasedDelegate;

	FOnForceEndCaptureDelegate_ScriptableTools ForceEndDelegate;

	FMouseBehaviorModiferCheckDelegate KeyModifierCheckDelegate;
	AddSingleKeyInputBehavior(AltKeyPressedDelegate, AltKeyReleasedDelegate, ForceEndDelegate,
		EKeys::LeftAlt, KeyModifierCheckDelegate, 50);

	UWorld* World = GetToolManager()->GetContextQueriesAPI()->GetCurrentEditingWorld();
	if (!World)
	{
		return;
	}

	// Create persistent gizmo ONCE during tool setup
	UInteractiveGizmoManager* GizmoManager = UToolsFrameworkSubsystem::GetForWorld(World)->ToolsContext->GizmoManager;

	// No gizmo in the minimal viewer UI: a selected twin cannot be dragged. Every
	// later use of TransformGizmo is null-checked.
	if (GetDefault<UTurboTwinSettings>()->bEnableAdminUI)
	{
		TransformProxy = NewObject<UTransformProxy>(this);

		ETransformGizmoSubElements GizmoElements = ETransformGizmoSubElements::TranslateAllAxes | ETransformGizmoSubElements::TranslateAllPlanes;
		TransformGizmo = UE::TransformGizmoUtil::CreateCustomTransformGizmo(GizmoManager, GizmoElements, this);

		// Initialize gizmo as hidden - will be shown when selection is made
		TransformGizmo->SetVisibility(false);
	}

	// Listen for selection changes to update gizmo targets
	UTurboTwinToolsFrameworkSubsystem* TwinToolsSubsystem = Cast<UTurboTwinToolsFrameworkSubsystem>(UToolsFrameworkSubsystem::GetForWorld(World));
	SelectionChangedEventHandle = TwinToolsSubsystem->OnSelectionModified.AddLambda([this](UTurboTwinToolsFrameworkSubsystem* TurboTwinToolsSubsystem)
		{
			UpdateGizmoTargets(TurboTwinToolsSubsystem->GetSelection());
		});

	// Restore highlights for any existing selection (e.g., when tool is restarted after undo)
	TwinToolsSubsystem->RestoreAllHighlight();

	// Update gizmo to reflect current selection
	UpdateGizmoTargets(TwinToolsSubsystem->GetSelection());
}

void UTwinInteractionTool::Shutdown(EToolShutdownType ShutdownType)
{
	UWorld* World = GetToolManager()->GetContextQueriesAPI()->GetCurrentEditingWorld();
	if (!World)
	{
		Super::Shutdown(ShutdownType);
		return;
	}

	UTurboTwinToolsFrameworkSubsystem* TwinToolsSubsystem = Cast<UTurboTwinToolsFrameworkSubsystem>(UToolsFrameworkSubsystem::GetForWorld(World));

	if (SelectionChangedEventHandle.IsValid())
	{
		if (TwinToolsSubsystem)
		{
			TwinToolsSubsystem->ClearAllHighlight();
			TwinToolsSubsystem->OnSelectionModified.Remove(SelectionChangedEventHandle);
		}
		SelectionChangedEventHandle = FDelegateHandle();
	}

	// Destroy persistent gizmo only on tool shutdown
	if (TransformGizmo != nullptr)
	{
		TransformGizmo->ClearActiveTarget();

		if (TransformProxy)
		{
			TransformProxy->OnBeginTransformEdit.RemoveAll(this);
			TransformProxy->OnEndTransformEdit.RemoveAll(this);
			TransformProxy->OnTransformChanged.RemoveAll(this);
			TransformProxy->OnTransformChangedUndoRedo.RemoveAll(this);
		}

		UInteractiveGizmoManager* GizmoManager = UToolsFrameworkSubsystem::GetForWorld(World)->ToolsContext->GizmoManager;
		if (GizmoManager)
		{
			// CRITICAL: Use DestroyGizmo() instead of DestroyAllGizmosByOwner()
			// This properly cleans up internal UPreviewGeometry components
			GizmoManager->DestroyGizmo(TransformGizmo);
		}
		TransformGizmo = nullptr;
		TransformProxy = nullptr;
	}

#if WITH_EDITOR
	// Re-enable the default transform widget when our tool shuts down
	if (World->WorldType == EWorldType::Editor)
	{
		FEditorModeTools& ModeTools = GLevelEditorModeTools();
		ModeTools.SetShowWidget(true);
		UE_LOG(LogTemp, Log, TEXT("Tool shutdown: Re-enabled default transform widget"));
	}
#endif

	// Unbind Spacetime reducer callback if we bound it
	if (UTTcDbConnection* BoundConnection = LocationUpdateBoundConnection.Get())
	{
		BoundConnection->Reducers->OnUpdateTwinStaticLocation.RemoveDynamic(this, &UTwinInteractionTool::OnDatabaseTwinLocationUpdated);
	}
	LocationUpdateBoundConnection.Reset();

	Super::Shutdown(ShutdownType);
}


void UTwinInteractionTool::OnTick(float DeltaTime)
{
	// Suppress pending clear during gizmo transform (must happen before Super processes it)
	if (bIsTransforming && bPendingClearSelection)
	{
		bPendingClearSelection = false;
	}

	Super::OnTick(DeltaTime);
}

void UTwinInteractionTool::UpdateGizmoTargets(const TArray<AActor*>& Selection)
{
	UWorld* World = GetToolManager()->GetContextQueriesAPI()->GetCurrentEditingWorld();
	if (!World)
	{
		return;
	}

	// Persistent gizmo approach: show/hide instead of create/destroy
	if (!TransformGizmo)
	{
		// No gizmo (admin UI off): the editor selection still follows.
		SyncTwinSelectionToEditorSelection(Selection);
		return;
	}

	// If no selection, hide the gizmo (don't destroy it)
	if (Selection.Num() == 0)
	{
		TransformGizmo->SetVisibility(false);
		// Clear the active target to release old proxy
		TransformGizmo->ClearActiveTarget();

		if (TransformProxy)
		{
			TransformProxy->OnBeginTransformEdit.RemoveAll(this);
			TransformProxy->OnEndTransformEdit.RemoveAll(this);
			TransformProxy->OnTransformChanged.RemoveAll(this);
			TransformProxy->OnTransformChangedUndoRedo.RemoveAll(this);
		}

		TransformProxy = nullptr;

		// Clear editor selection as well
		SyncTwinSelectionToEditorSelection(Selection);
		return;
	}

	// Create a new proxy for the new selection
	TransformProxy = NewObject<UTransformProxy>(this);

	// Add selected actors' components to the transform proxy
	for (AActor* Actor : Selection)
	{
		if (USceneComponent* RootComp = Actor->GetRootComponent()) {
			TransformProxy->AddComponent(RootComp);
		}
	}

	// **BIND TO THE TRANSFORM EVENTS:**
	TransformProxy->OnBeginTransformEdit.AddUObject(this, &UTwinInteractionTool::OnTransformBegin);
	TransformProxy->OnEndTransformEdit.AddUObject(this, &UTwinInteractionTool::OnTransformEnd);
	TransformProxy->OnTransformChanged.AddUObject(this, &UTwinInteractionTool::OnTransformChanged);


	TransformProxy->OnTransformChangedUndoRedo.AddUObject(this, &UTwinInteractionTool::OnTransformUndoRedo);

	// Update the gizmo target and show it
	TransformGizmo->SetActiveTarget(TransformProxy);
	TransformGizmo->SetVisibility(true);

	// Sync to editor selection for Outliner and Details panel visibility
	SyncTwinSelectionToEditorSelection(Selection);
}

void UTwinInteractionTool::OnTransformBegin(UTransformProxy* Proxy)
{
	UE_LOG(LogTemp, Log, TEXT("Transform BEGIN - User started dragging gizmo"));
	bIsTransforming = true;
}

void UTwinInteractionTool::OnTransformEnd(UTransformProxy* Proxy)
{
	UE_LOG(LogTemp, Log, TEXT("Transform END - User finished dragging gizmo"));

	UWorld* World = GetToolManager()->GetContextQueriesAPI()->GetCurrentEditingWorld();
	UTurboTwinToolsFrameworkSubsystem* TwinSubsystem = Cast<UTurboTwinToolsFrameworkSubsystem>(
		UToolsFrameworkSubsystem::GetForWorld(World)
	);

	if (!TwinSubsystem)
	{
		return;
	}

	TArray<AActor*> SelectedTwins = TwinSubsystem->GetSelection();

	if (bTerrainSnappingEnabled)
	{
		if (TransformGizmo && Proxy && SelectedTwins.Num() > 0)
		{
			// Calculate the average (center) position of all snapped actors
			FVector CenterLocation = FVector::ZeroVector;
			for (AActor* Actor : SelectedTwins)
			{
				if (Actor)
				{
					CenterLocation += Actor->GetActorLocation();
				}
			}
			CenterLocation /= SelectedTwins.Num();

			// Create a transform at the center with default rotation
			FTransform CenterTransform = FTransform(FRotator::ZeroRotator, CenterLocation, FVector::OneVector);
			TransformGizmo->ReinitializeGizmoTransform(CenterTransform);

			UE_LOG(LogTemp, Log, TEXT("Repositioned gizmo to center of snapped actors: %s"),
				*CenterLocation.ToString());
		}
	}

	// Spacetime call for all the selection
	for (AActor* Actor : SelectedTwins)
	{
		if (Actor)
		{
			ATwinActor* TwinActor = Cast<ATwinActor>(Actor);

			if (!TwinActor)
			{
				continue;
			}

			// Validate TwinId is set before attempting any updates
			FString TwinId = TwinActor->GetTwinId();
			if (TwinId.IsEmpty())
			{
				UE_LOG(LogTemp, Warning, TEXT("TwinInteractionTool::OnTransformEnd - TwinActor '%s' has no TwinId set. "
					"This actor may have been placed manually in the scene without being properly initialized from Spacetime. "
					"Skipping database coordinate update."), *TwinActor->GetName());
				continue;
			}

			if (World->WorldType == EWorldType::PIE || World->WorldType == EWorldType::Game)
			{
				USTDBConnectionManager* STDBSubsystem = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
				if (!STDBSubsystem)
				{
					UE_LOG(LogTemp, Error, TEXT("No STDBConnectionManager subsystem available"));
					continue;
				}

				// Get the first active connection instead of hardcoded "mainconnection"
				FString ConnectionName;
				TArray<FString> ActiveConnections = STDBSubsystem->GetActiveConnectionIds();
				if (ActiveConnections.Num() > 0)
				{
					ConnectionName = ActiveConnections[0];
				}

				auto Connection = ConnectionName.IsEmpty() ? nullptr : STDBSubsystem->GetCoreConnection(ConnectionName);
				if (Connection)
				{
					// Get the converted geographic coordinates from the TwinActor
					bool bGeoSuccess = false;
					FVector GeoCoords = TwinActor->GetCurrentGeoCoordinates(bGeoSuccess);

					if (bGeoSuccess)
					{
						// Reducer expects: (TwinId, Latitude, Longitude, Elevation)
						// GeoCoords: X=Longitude, Y=Latitude, Z=Elevation
						Connection->Reducers->UpdateTwinStaticLocation(TwinId, GeoCoords.Y, GeoCoords.X, GeoCoords.Z);

						UE_LOG(LogTemp, Log, TEXT("Sent location update to Spacetime for twin '%s': Lat=%.6f, Lon=%.6f, Elev=%.2f"),
							*TwinId, GeoCoords.Y, GeoCoords.X, GeoCoords.Z);
					}
					else
					{
						UE_LOG(LogTemp, Warning, TEXT("Failed to get geo coordinates for twin %s"), *TwinId);
					}
				}
				else
				{
					UE_LOG(LogTemp, Error, TEXT("No Spacetime connection available (no active connections)"));
				}
			}
		}
	}

	bIsTransforming = false;
}

void UTwinInteractionTool::OnTransformChanged(UTransformProxy* Proxy, FTransform NewTransform)
{
	OnLocationChanged.Broadcast(NewTransform.GetLocation());

	// Only apply terrain snapping if snapping mode is enabled
	if (!bTerrainSnappingEnabled)
	{
		return;
	}

	// Get world for line tracing
	UWorld* World = GetToolManager()->GetContextQueriesAPI()->GetCurrentEditingWorld();
	if (!World || !Proxy)
	{
		return;
	}

	// Get all selected actors
	UTurboTwinToolsFrameworkSubsystem* TwinSubsystem = Cast<UTurboTwinToolsFrameworkSubsystem>(
		UToolsFrameworkSubsystem::GetForWorld(World)
	);
	if (!TwinSubsystem)
	{
		return;
	}

	TArray<AActor*> SelectedActors = TwinSubsystem->GetSelection();
	if (SelectedActors.Num() == 0)
	{
		return;
	}

	// Setup collision query params once
	FCollisionQueryParams QueryParams;
	QueryParams.bTraceComplex = true; // Use complex collision for terrain

	// Ignore all selected actors to prevent self-collision
	for (AActor* Actor : SelectedActors)
	{
		QueryParams.AddIgnoredActor(Actor);
	}

	// Trace and snap EACH actor individually at their own XY position
	for (AActor* Actor : SelectedActors)
	{
		if (!Actor)
		{
			continue;
		}

		// Get this specific actor's current location
		FVector ActorLocation = Actor->GetActorLocation();

		// Perform downward line trace at THIS actor's XY position
		FVector TraceStart = FVector(ActorLocation.X, ActorLocation.Y, ActorLocation.Z + 10000.0f);
		FVector TraceEnd = FVector(ActorLocation.X, ActorLocation.Y, ActorLocation.Z - 10000.0f);

		FHitResult HitResult;

		// Trace against world static geometry (terrain, landscape, static meshes)
		bool bHit = World->LineTraceSingleByChannel(
			HitResult,
			TraceStart,
			TraceEnd,
			ECC_WorldStatic,
			QueryParams
		);

		if (bHit)
		{
			// Calculate the corrected Z position based on terrain height
			float TerrainHeight = HitResult.Location.Z;
			float ZOffset = 0.0f; // Adjust as needed
			float CorrectedZ = TerrainHeight + ZOffset;

			// Calculate the Z-correction delta for THIS specific actor
			FVector CorrectedLocation = FVector(ActorLocation.X, ActorLocation.Y, CorrectedZ);
			FVector Delta = CorrectedLocation - ActorLocation;

			// Apply Z-correction to this actor
			Actor->SetActorLocation(CorrectedLocation);

			UE_LOG(LogTemp, Verbose, TEXT("  Actor %s: Terrain=%.2f, Delta Z=%.2f"),
				*Actor->GetName(), TerrainHeight, Delta.Z);
		}
		else
		{
			UE_LOG(LogTemp, Warning, TEXT("  Actor %s: No terrain hit at XY: %.2f, %.2f"),
				*Actor->GetName(), ActorLocation.X, ActorLocation.Y);
		}
	}
}

void UTwinInteractionTool::OnTransformUndoRedo(UTransformProxy* Proxy, FTransform NewTransform)
{
	UE_LOG(LogTemp, Log, TEXT("Transform UNDO/REDO - Syncing database"));
}

void UTwinInteractionTool::OnDatabaseTwinLocationUpdated(const FTTcReducerEventContext& Context, const FString& TwinId, double Latitude, double Longitude, double Elevation)
{
	if (Context.Event.Status.IsCommitted())
	{
		Handlers::LogHandler::AddMessageToLog(
			FString::Printf(TEXT("Twin location updated: %s"), *TwinId),
			ELogMessageType::Success
		);
	}
	else
	{
		Handlers::LogHandler::AddMessageToLog(
			FString::Printf(TEXT("Failed to update twin location: %s"), *TwinId),
			ELogMessageType::Error
		);
	}
}

// -----  Raycast Override  -----

AActor* UTwinInteractionTool::PerformTwinRaycast(const FRay& WorldRay, FHitResult& OutHitResult)
{
	UWorld* World = GetToolManager()->GetContextQueriesAPI()->GetCurrentEditingWorld();
	if (!World)
	{
		return nullptr;
	}

	FVector RayStart = WorldRay.Origin;
	FVector RayEnd = RayStart + (WorldRay.Direction * 100000.0f);

	FCollisionQueryParams QueryParams;
	QueryParams.bTraceComplex = false;

	// Ignore gizmo actors to prevent clearing selection when clicking on gizmo
	if (TransformGizmo)
	{
		QueryParams.AddIgnoredActor(TransformGizmo->GetGizmoActor());
	}

	bool bHit = World->LineTraceSingleByChannel(
		OutHitResult,
		RayStart,
		RayEnd,
		ECC_Visibility,
		QueryParams
	);

	if (bHit)
	{
		return OutHitResult.GetActor();
	}

	return nullptr;
}

// -----  Alt Key / Terrain Snapping  -----

void UTwinInteractionTool::OnAltKeyPressed(FKey Key, FScriptableToolModifierStates Modifiers)
{
	// CRITICAL: Do NOT toggle gizmo mode while transforming is in progress
	if (bIsTransforming)
	{
		UE_LOG(LogTemp, Warning, TEXT("Cannot toggle terrain snapping while transforming. Release the gizmo first."));
		return;
	}

	bTerrainSnappingEnabled = !bTerrainSnappingEnabled;
	UE_LOG(LogTemp, Log, TEXT("Terrain Snapping Mode: %s (Key: %s)"),
		bTerrainSnappingEnabled ? TEXT("ENABLED") : TEXT("DISABLED"), *Key.ToString());
	UpdateGizmoForSnappingMode();
}

void UTwinInteractionTool::OnForceEndCapture()
{
	bTerrainSnappingEnabled = false;
	UE_LOG(LogTemp, Log, TEXT("Terrain Snapping Mode: Force End Capture"));
	UpdateGizmoForSnappingMode();
}

void UTwinInteractionTool::UpdateGizmoForSnappingMode()
{
	UWorld* World = GetToolManager()->GetContextQueriesAPI()->GetCurrentEditingWorld();
	if (!World || !TransformGizmo)
	{
		return;
	}

	UInteractiveGizmoManager* GizmoManager = UToolsFrameworkSubsystem::GetForWorld(World)->ToolsContext->GizmoManager;
	if (!GizmoManager)
	{
		return;
	}

	// CRITICAL: Use DestroyGizmo() to properly clean up internal UPreviewGeometry components
	if (TransformGizmo != nullptr)
	{
		TransformGizmo->ClearActiveTarget();

		if (TransformProxy)
		{
			TransformProxy->OnBeginTransformEdit.RemoveAll(this);
			TransformProxy->OnEndTransformEdit.RemoveAll(this);
			TransformProxy->OnTransformChanged.RemoveAll(this);
			TransformProxy->OnTransformChangedUndoRedo.RemoveAll(this);
		}

		GizmoManager->DestroyGizmo(TransformGizmo);
		TransformGizmo = nullptr;
	}
	TransformProxy = nullptr;

	// Determine which gizmo elements to show based on snapping mode
	ETransformGizmoSubElements GizmoElements;

	if (bTerrainSnappingEnabled)
	{
		GizmoElements = ETransformGizmoSubElements::TranslateAxisX |
			ETransformGizmoSubElements::TranslateAxisY |
			ETransformGizmoSubElements::TranslatePlaneXY;

		UE_LOG(LogTemp, Log, TEXT("Gizmo Mode: XY Plane Only (Terrain Snapping)"));
	}
	else
	{
		GizmoElements = ETransformGizmoSubElements::TranslateAllAxes |
			ETransformGizmoSubElements::TranslateAllPlanes;

		UE_LOG(LogTemp, Log, TEXT("Gizmo Mode: Full Translation (Normal)"));
	}

	TransformGizmo = UE::TransformGizmoUtil::CreateCustomTransformGizmo(GizmoManager, GizmoElements, this);

	UTurboTwinToolsFrameworkSubsystem* TwinToolsSubsystem = Cast<UTurboTwinToolsFrameworkSubsystem>(
		UToolsFrameworkSubsystem::GetForWorld(World));

	if (TwinToolsSubsystem)
	{
		TArray<AActor*> CurrentSelection = TwinToolsSubsystem->GetSelection();
		if (CurrentSelection.Num() > 0)
		{
			TransformProxy = NewObject<UTransformProxy>(this);

			for (AActor* Actor : CurrentSelection)
			{
				if (USceneComponent* RootComp = Actor->GetRootComponent()) {
					TransformProxy->AddComponent(RootComp);
				}
			}

			TransformProxy->OnBeginTransformEdit.AddUObject(this, &UTwinInteractionTool::OnTransformBegin);
			TransformProxy->OnEndTransformEdit.AddUObject(this, &UTwinInteractionTool::OnTransformEnd);
			TransformProxy->OnTransformChanged.AddUObject(this, &UTwinInteractionTool::OnTransformChanged);
			TransformProxy->OnTransformChangedUndoRedo.AddUObject(this, &UTwinInteractionTool::OnTransformUndoRedo);

			TransformGizmo->SetActiveTarget(TransformProxy);
			TransformGizmo->SetVisibility(true);
		}
		else
		{
			TransformGizmo->SetVisibility(false);
		}
	}
}

// -----  ITwinInteractionInterface Overrides  -----

void UTwinInteractionTool::TwinIconClicked(AActor* TwinActorRef, bool bSelected)
{
	if (!TwinActorRef || !TwinActorRef->Implements<UTwinInteractionInterface>())
	{
		return;
	}

	// Bind Spacetime location update callback per connection object: a reconnect or
	// session restart replaces the core connection, so a once-only flag would go stale.
	if (USTDBConnectionManager* STDBSubsystem = GEngine->GetEngineSubsystem<USTDBConnectionManager>())
	{
		TArray<FString> ActiveConnections = STDBSubsystem->GetActiveConnectionIds();
		if (ActiveConnections.Num() > 0)
		{
			UTTcDbConnection* Connection = STDBSubsystem->GetCoreConnection(ActiveConnections[0]);
			if (Connection && LocationUpdateBoundConnection.Get() != Connection)
			{
				if (UTTcDbConnection* OldConnection = LocationUpdateBoundConnection.Get())
				{
					OldConnection->Reducers->OnUpdateTwinStaticLocation.RemoveDynamic(this, &UTwinInteractionTool::OnDatabaseTwinLocationUpdated);
				}
				Connection->Reducers->OnUpdateTwinStaticLocation.AddDynamic(this, &UTwinInteractionTool::OnDatabaseTwinLocationUpdated);
				LocationUpdateBoundConnection = Connection;
			}
		}
	}

	// Delegate to base class for selection handling
	Super::TwinIconClicked(TwinActorRef, bSelected);
}

void UTwinInteractionTool::OnTwinRightClicked(AActor* TwinActor)
{
	HandleIconRightClicked(TwinActor);
}

void UTwinInteractionTool::HandleIconRightClicked_Implementation(AActor* TwinActorRef)
{
	// Default empty implementation - override in Blueprint or derived class
}

// -----  Editor Selection Sync  -----

void UTwinInteractionTool::SyncTwinSelectionToEditorSelection(const TArray<AActor*>& SelectedTwins)
{
#if WITH_EDITOR
	UWorld* World = GetToolManager()->GetContextQueriesAPI()->GetCurrentEditingWorld();

	// CRITICAL: Only sync in EDITOR mode, never in PIE/Game/Runtime
	if (!World || World->WorldType != EWorldType::Editor || !GEditor)
	{
		return;
	}

	USelection* ActorSelection = GEditor->GetSelectedActors();
	if (!ActorSelection)
	{
		return;
	}

	UTypedElementSelectionSet* SelectionSet = ActorSelection->GetElementSelectionSet();
	if (!SelectionSet)
	{
		return;
	}

	// IMPORTANT: Disable notifications temporarily to prevent triggering widget updates
	FTypedElementList::FScopedClearNewPendingChange ScopedChange =
		SelectionSet->GetScopedClearNewPendingChange();

	const FTypedElementSelectionOptions SelectionOptions = FTypedElementSelectionOptions()
		.SetAllowHidden(false)
		.SetWarnIfLocked(false)
		.SetAllowLegacyNotifications(false);

	// Clear existing editor selection silently
	SelectionSet->ClearSelection(SelectionOptions);

	// Add all selected twins to editor selection
	if (SelectedTwins.Num() > 0)
	{
		TArray<FTypedElementHandle> TwinElements;
		TwinElements.Reserve(SelectedTwins.Num());

		for (AActor* TwinActor : SelectedTwins)
		{
			if (TwinActor)
			{
				FTypedElementHandle ElementHandle = UEngineElementsLibrary::AcquireEditorActorElementHandle(TwinActor);
				if (ElementHandle.IsSet())
				{
					TwinElements.Add(MoveTemp(ElementHandle));
				}
			}
		}

		if (TwinElements.Num() > 0)
		{
			SelectionSet->SelectElements(TwinElements, SelectionOptions);
		}
	}

	// Notify changes to update Outliner and Details panel
	SelectionSet->NotifyPendingChanges();

	// CRITICAL: Conditionally suppress/enable the default transform widget
	FEditorModeTools& ModeTools = GLevelEditorModeTools();
	if (SelectedTwins.Num() > 0)
	{
		ModeTools.SetShowWidget(false);
		UE_LOG(LogTemp, Verbose, TEXT("Synced %d twin actor(s) to editor selection (Outliner updated, default widget suppressed)"),
			SelectedTwins.Num());
	}
	else
	{
		ModeTools.SetShowWidget(true);
		UE_LOG(LogTemp, Verbose, TEXT("Cleared twin selection (Outliner cleared, default widget re-enabled)"));
	}
#endif
}
