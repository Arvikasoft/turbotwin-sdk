// Copyright 2026 Arvikasoft.
// Converted from: /TurboTwin/Blueprints/System/ST_TwinSpawner

#include "Tools/TwinSpawnerTool.h"
#include "Actors/TTwinActor.h"
#include "UI/Widgets/EditTwinCoreProgrammaticWidget.h"
#include "UI/Widgets/FileTreeBaseWidget.h"
#include "UI/Widgets/WorkspaceItemWidget.h"
#include "System/ScriptableUtilityLib.h"
#include "STDBConnectionManager.h"
#include "TurboTwinToolsFrameworkSubsystem.h"
#include "ToolsFrameworkSubsystem.h"
#include "Engine/World.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Misc/Guid.h"
#include "BaseGizmos/CombinedTransformGizmo.h"
#include "BaseGizmos/TransformProxy.h"
#include "BaseGizmos/TransformGizmoUtil.h"
#include "InteractiveGizmoManager.h"
#include "Drawing/PreviewGeometryActor.h"

void UTwinSpawnerTool::Setup()
{
	Super::Setup();

	UE_LOG(LogTemp, Log, TEXT("TwinSpawnerTool::Setup - ModelData.Dtmi: %s"), *ModelData.Dtmi);

	// Create delegates for hover behavior
	FBeginHoverSequenceHitTestDelegate BeginHoverHitTestDelegate;
	BeginHoverHitTestDelegate.BindDynamic(this, &UTwinSpawnerTool::BeginHoverSeqHitTest);

	FOnBeginHoverDelegate OnBeginHoverDelegate;
	// OnBeginHoverDelegate not bound - no action needed on hover begin

	FOnUpdateHoverDelegate OnUpdateHoverDelegate;
	OnUpdateHoverDelegate.BindDynamic(this, &UTwinSpawnerTool::UpdateHover);

	FOnEndHoverDelegate OnEndHoverDelegate;
	OnEndHoverDelegate.BindDynamic(this, &UTwinSpawnerTool::HandleEndHover);

	FMouseBehaviorModiferCheckDelegate HoverCaptureCheckDelegate;
	HoverCaptureCheckDelegate.BindDynamic(this, &UTwinSpawnerTool::HoverCaptureCheck);

	// Add hover behavior (6 params: HitTest, OnBegin, OnUpdate, OnEnd, ModifierCheck, Priority)
	AddMouseHoverBehavior(
		BeginHoverHitTestDelegate,
		OnBeginHoverDelegate,
		OnUpdateHoverDelegate,
		OnEndHoverDelegate,
		HoverCaptureCheckDelegate,
		100 // Priority
	);

	// NOTE: Single click behavior is disconnected in BP version
	// Twin spawns on drag drop, not on click

	// Subscribe to Spacetime AddTwinComplete callback for when twin creation finishes
	FString ConnectionName = GetEffectiveConnectionName();
	if (USTDBConnectionManager* ConnectionManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>())
	{
		CoreConnectionRef = ConnectionManager->GetCoreConnection(ConnectionName);
		if (CoreConnectionRef)
		{
			CoreConnectionRef->Reducers->OnAddTwinComplete.AddDynamic(this, &UTwinSpawnerTool::HandleOnAddTwinCompleted);
		}
	}

	// Get all FileTreeBaseWidget instances and bind to their WorkspaceItemDragCancelled events
	// This matches the Blueprint behavior where the tool listens to drag-cancel events from model lists
	UWorld* World = GetWorld();
	if (World)
	{
		TArray<UUserWidget*> FoundWidgets;
		UWidgetBlueprintLibrary::GetAllWidgetsOfClass(World, FoundWidgets, UFileTreeBaseWidget::StaticClass(), false);

		for (UUserWidget* Widget : FoundWidgets)
		{
			if (UFileTreeBaseWidget* FileTreeWidget = Cast<UFileTreeBaseWidget>(Widget))
			{
				FileTreeWidget->WorkspaceItemDragCancelled.AddDynamic(this, &UTwinSpawnerTool::HandleFileTreeDragCancelled);
				BoundFileTreeWidgets.Add(FileTreeWidget);
				UE_LOG(LogTemp, Log, TEXT("TwinSpawnerTool: Bound to FileTreeBaseWidget drag cancelled event"));
			}
		}

		UE_LOG(LogTemp, Log, TEXT("TwinSpawnerTool: Bound to %d FileTreeBaseWidget instances"), BoundFileTreeWidgets.Num());
	}
}

void UTwinSpawnerTool::InitializeAndSpawn(const FTTcDtdlInterfaceType& InModelData)
{
	UE_LOG(LogTemp, Log, TEXT("TwinSpawnerTool::InitializeAndSpawn - Model: %s"), *InModelData.Dtmi);

	// Store the model data
	ModelData = InModelData;

	// Get drop location by raycasting from camera center (where user is looking)
	UWorld* World = GetWorld();
	if (!World)
	{
		UE_LOG(LogTemp, Warning, TEXT("TwinSpawnerTool::InitializeAndSpawn - No World!"));
		return;
	}

	APlayerController* PC = World->GetFirstPlayerController();
	if (!PC)
	{
		UE_LOG(LogTemp, Warning, TEXT("TwinSpawnerTool::InitializeAndSpawn - No PlayerController!"));
		return;
	}

	// Get camera view point
	FVector CameraLocation;
	FRotator CameraRotation;
	PC->GetPlayerViewPoint(CameraLocation, CameraRotation);
	FVector CameraForward = CameraRotation.Vector();

	// Build ray from camera
	FRay WorldRay(CameraLocation, CameraForward);

	// Perform raycast to find drop location
	FVector HitLocation;
	if (PerformDropLocationRaycast(WorldRay, HitLocation))
	{
		DropLocation = HitLocation;
		UE_LOG(LogTemp, Log, TEXT("TwinSpawnerTool::InitializeAndSpawn - Raycast hit at: %s"), *DropLocation.ToString());
	}
	else
	{
		// Fallback: spawn 600 units in front of camera (same as other spawn methods)
		DropLocation = CameraLocation + (CameraForward * 600.0f);
		UE_LOG(LogTemp, Warning, TEXT("TwinSpawnerTool::InitializeAndSpawn - No hit, using fallback location: %s"), *DropLocation.ToString());
	}

	// Spawn the twin actor immediately and show edit widget
	SpawnTwinAtLocation();
}

void UTwinSpawnerTool::Shutdown(EToolShutdownType ShutdownType)
{
	// Unbind from FileTreeBaseWidget drag cancelled events
	for (UFileTreeBaseWidget* FileTreeWidget : BoundFileTreeWidgets)
	{
		if (FileTreeWidget)
		{
			FileTreeWidget->WorkspaceItemDragCancelled.RemoveDynamic(this, &UTwinSpawnerTool::HandleFileTreeDragCancelled);
		}
	}
	BoundFileTreeWidgets.Empty();

	// Unsubscribe from Spacetime callbacks
	if (CoreConnectionRef)
	{
		CoreConnectionRef->Reducers->OnAddTwinComplete.RemoveDynamic(this, &UTwinSpawnerTool::HandleOnAddTwinCompleted);
		CoreConnectionRef = nullptr;
	}

	// Clean up transform gizmo and proxy
	if (TransformGizmo)
	{
		TransformGizmo->ClearActiveTarget();

		if (TransformProxy)
		{
			TransformProxy->OnTransformChanged.RemoveAll(this);
		}

		UWorld* World = GetWorld();
		if (World)
		{
			UInteractiveGizmoManager* GizmoManager = UToolsFrameworkSubsystem::GetForWorld(World)->ToolsContext->GizmoManager;
			if (GizmoManager)
			{
				GizmoManager->DestroyGizmo(TransformGizmo);
			}
		}
		TransformGizmo = nullptr;
	}
	TransformProxy = nullptr;

	// Clear overlay widget
	ClearOverlayWidget();

	// Clean up references
	TwinActorRef = nullptr;
	EditWidgetRef = nullptr;
	NewTwinId.Empty();

	Super::Shutdown(ShutdownType);
}

bool UTwinSpawnerTool::UpdateHover(FInputDeviceRay HoverPos, FScriptableToolModifierStates Modifiers)
{
	// Store the input ray for later use
	InputRay = HoverPos;

	return true;
}

FInputRayHit UTwinSpawnerTool::BeginHoverSeqHitTest(FInputDeviceRay CurrentPos, FScriptableToolModifierStates Modifiers)
{
	FInputRayHit Result;
	Result.bHit = true;
	Result.HitDepth = 0.0f;
	return Result;
}

void UTwinSpawnerTool::BeginDestroy()
{
	// See UTwinSelectionToolBase::BeginDestroy — Live Coding GCs old instances
	// without calling Shutdown(), tripping UPreviewGeometry's destructor ensure.
	if (ToolDrawableGeometry && ToolDrawableGeometry->ParentActor)
	{
		ToolDrawableGeometry->Disconnect();
	}

	Super::BeginDestroy();
}

void UTwinSpawnerTool::HandleSingleClick(FInputDeviceRay ClickPos, FScriptableToolModifierStates Modifiers, EScriptableToolMouseButton MouseButton)
{
	UE_LOG(LogTemp, Log, TEXT("TwinSpawnerTool::HandleSingleClick - MouseButton: %d"), (int32)MouseButton);

	if (MouseButton != EScriptableToolMouseButton::LeftButton)
	{
		UE_LOG(LogTemp, Log, TEXT("TwinSpawnerTool: Ignoring non-left click"));
		return;
	}

	// Perform raycast to get final drop location
	FVector HitLocation;
	if (PerformDropLocationRaycast(ClickPos.WorldRay, HitLocation))
	{
		DropLocation = HitLocation;
		UE_LOG(LogTemp, Log, TEXT("TwinSpawnerTool: Raycast hit at: %s"), *DropLocation.ToString());
		SpawnTwinAtLocation();
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("TwinSpawnerTool: Raycast missed - no valid drop location"));
	}
}

FInputRayHit UTwinSpawnerTool::TestSingleClickHit(FInputDeviceRay ClickPos, EScriptableToolMouseButton MouseButton)
{
	FInputRayHit Result;

	if (MouseButton != EScriptableToolMouseButton::LeftButton)
	{
		Result.bHit = false;
		return Result;
	}

	// Always accept clicks for spawning
	Result.bHit = true;
	Result.HitDepth = 0.0f;
	UE_LOG(LogTemp, Verbose, TEXT("TwinSpawnerTool::TestSingleClickHit - Accepting left click"));
	return Result;
}

void UTwinSpawnerTool::HandleEndHover()
{
	// End hover - could hide preview here
}

bool UTwinSpawnerTool::HoverCaptureCheck(const FInputDeviceState& InputDeviceState)
{
	// Check if right mouse button is pressed
	const FDeviceButtonState& RightButton = InputDeviceState.Mouse.Right;

	if (RightButton.bPressed && RightButton.Button == EKeys::RightMouseButton)
	{
		UE_LOG(LogTemp, Log, TEXT("Hover Capture Check - Right mouse button pressed"));
	}

	// Always return true to allow hover capture
	return true;
}

void UTwinSpawnerTool::HandleFileTreeDragCancelled(UWorkspaceItemWidget* WidgetRef, const FTTcDtdlInterfaceType& STDBModelData)
{
	UE_LOG(LogTemp, Log, TEXT("TwinSpawnerTool::HandleFileTreeDragCancelled - Model: %s"), *STDBModelData.Dtmi);

	// Store the model data
	ModelData = STDBModelData;

	// Get drop location by raycasting from camera center (where user is looking)
	UWorld* World = GetWorld();
	if (!World)
	{
		UE_LOG(LogTemp, Warning, TEXT("TwinSpawnerTool: No World!"));
		return;
	}

	APlayerController* PC = World->GetFirstPlayerController();
	if (!PC)
	{
		UE_LOG(LogTemp, Warning, TEXT("TwinSpawnerTool: No PlayerController!"));
		return;
	}

	// Get camera view point
	FVector CameraLocation;
	FRotator CameraRotation;
	PC->GetPlayerViewPoint(CameraLocation, CameraRotation);
	FVector CameraForward = CameraRotation.Vector();

	// Build ray from camera
	FRay WorldRay(CameraLocation, CameraForward);

	// Perform raycast to find drop location
	FVector HitLocation;
	if (PerformDropLocationRaycast(WorldRay, HitLocation))
	{
		DropLocation = HitLocation;
		UE_LOG(LogTemp, Log, TEXT("TwinSpawnerTool: Raycast hit at: %s"), *DropLocation.ToString());
	}
	else
	{
		// Fallback: spawn 1000 units in front of camera
		DropLocation = CameraLocation + (CameraForward * 1000.0f);
		UE_LOG(LogTemp, Warning, TEXT("TwinSpawnerTool: No hit, using fallback location: %s"), *DropLocation.ToString());
	}

	// Spawn the twin actor immediately and show edit widget
	SpawnTwinAtLocation();
}

void UTwinSpawnerTool::HandleOnAddTwinCompleted(const FTTcReducerEventContext& Context, const FTTcTwinGraphDataType& TwinData)
{
	// Check if this is our twin (match by TwinId)
	// FTTcTwinGraphDataType has a Twin field (FTTcDigitalTwinDataType) which contains TwinId
	if (TwinData.Twin.TwinId != NewTwinId)
	{
		return;
	}

	UE_LOG(LogTemp, Log, TEXT("TwinSpawnerTool: Twin created in Spacetime - TwinId: %s"), *TwinData.Twin.TwinId);

	// Update the edit widget with the new twin data
	if (EditWidgetRef)
	{
		// Fill params using the created TwinId - fetch data from Spacetime cache
		EditWidgetRef->FillParamsById(TwinData.Twin.TwinId, 0);

		// Broadcast twin saved event
		OnTwinSaved.Broadcast(TwinData.Twin.TwinId);
	}

	// Update the TwinActor with the ID
	if (TwinActorRef)
	{
		TwinActorRef->SetTwinId(TwinData.Twin.TwinId);
	}
}

void UTwinSpawnerTool::HandleEditWidgetCloseClicked()
{
	UE_LOG(LogTemp, Log, TEXT("TwinSpawnerTool: Edit widget close clicked"));

	// Destroy the temporary twin actor since the user cancelled creation
	if (TwinActorRef)
	{
		TwinActorRef->Destroy();
		TwinActorRef = nullptr;
	}

	// Clear overlay widget
	ClearOverlayWidget();
	EditWidgetRef = nullptr;

	// Broadcast back button clicked event
	OnTwinCreationDialogBackClicked.Broadcast();

	// End the contextual tool
	if (UTurboTwinToolsFrameworkSubsystem* ToolsSubsystem = GetWorld()->GetSubsystem<UTurboTwinToolsFrameworkSubsystem>())
	{
		ToolsSubsystem->EndContextualTool(EToolShutdownType::Completed);
	}
}

void UTwinSpawnerTool::HandleEditWidgetSaveClicked()
{
	UE_LOG(LogTemp, Log, TEXT("TwinSpawnerTool: Edit widget save clicked"));

	// Create the twin in Spacetime
	CreateTwinInSTDB();
}

void UTwinSpawnerTool::HandleTwinSaveCompleted()
{
	UE_LOG(LogTemp, Log, TEXT("TwinSpawnerTool: Twin save completed - TwinId: %s"), *NewTwinId);

	// Broadcast the saved event
	OnTwinSaved.Broadcast(NewTwinId);

	// Clear overlay widget
	ClearOverlayWidget();
	EditWidgetRef = nullptr;

	// End the contextual tool
	if (UTurboTwinToolsFrameworkSubsystem* ToolsSubsystem = GetWorld()->GetSubsystem<UTurboTwinToolsFrameworkSubsystem>())
	{
		ToolsSubsystem->EndContextualTool(EToolShutdownType::Completed);
	}
}

bool UTwinSpawnerTool::PerformDropLocationRaycast(const FRay& WorldRay, FVector& OutLocation)
{
	// Build object types array to trace against (BP-style using ScriptableUtilityLib)
	// Include WorldStatic and WorldDynamic to support Cesium terrain and regular geometry
	TArray<TEnumAsByte<EObjectTypeQuery>> ObjectTypes;
	ObjectTypes.Add(UEngineTypes::ConvertToObjectType(ECollisionChannel::ECC_WorldStatic));
	ObjectTypes.Add(UEngineTypes::ConvertToObjectType(ECollisionChannel::ECC_WorldDynamic));

	// Build InputDeviceRay from WorldRay for the utility function
	FInputDeviceRay DeviceRay;
	DeviceRay.WorldRay = WorldRay;

	TArray<AActor*> ActorsToIgnore;
	FHitResult HitResult;

	// Use ScriptableUtilityLib::DoLineTrace (matches BP version)
	if (UScriptableUtilityLib::DoLineTrace(
		GetWorld(),
		DeviceRay,
		ObjectTypes,
		1000000.0f,  // EndDistance (10km)
		ActorsToIgnore,
		EDrawDebugTrace::None,  // No debug visualization in production
		FLinearColor::Red,
		FLinearColor::Green,
		5.0f,
		HitResult))
	{
		OutLocation = HitResult.Location;
		return true;
	}

	return false;
}

void UTwinSpawnerTool::SpawnTwinAtLocation()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// Spawn the twin actor
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	TwinActorRef = World->SpawnActor<ATTwinActor>(ATTwinActor::StaticClass(), DropLocation, FRotator::ZeroRotator, SpawnParams);

	if (TwinActorRef)
	{
		// Preview only: the real actor is spawned by the twin-row callback once the twin is
		// saved. Marking it keeps it out of UTurboTwinSubsystem::TwinActorMap when
		// HandleOnAddTwinCompleted sets the final id on it.
		TwinActorRef->SetIsTemporary(true);

		UE_LOG(LogTemp, Log, TEXT("TwinSpawnerTool: Twin actor spawned at: %s"), *DropLocation.ToString());

		// Create TransformProxy and Gizmo to allow user to move the actor
		UInteractiveGizmoManager* GizmoManager = UToolsFrameworkSubsystem::GetForWorld(World)->ToolsContext->GizmoManager;
		if (GizmoManager)
		{
			// Create transform proxy and add the actor's root component
			TransformProxy = NewObject<UTransformProxy>(this);
			if (USceneComponent* RootComp = TwinActorRef->GetRootComponent())
			{
				TransformProxy->AddComponent(RootComp);
			}

			// Bind to transform changed event to track movement
			TransformProxy->OnTransformChanged.AddUObject(this, &UTwinSpawnerTool::OnGizmoTransformChanged);

			// Create gizmo with translation only
			ETransformGizmoSubElements GizmoElements = ETransformGizmoSubElements::TranslateAllAxes | ETransformGizmoSubElements::TranslateAllPlanes;
			TransformGizmo = UE::TransformGizmoUtil::CreateCustomTransformGizmo(GizmoManager, GizmoElements, this);

			if (TransformGizmo)
			{
				TransformGizmo->SetActiveTarget(TransformProxy);
				TransformGizmo->SetVisibility(true);
				UE_LOG(LogTemp, Log, TEXT("TwinSpawnerTool: Created transform gizmo for twin positioning"));
			}
		}

		// Show the edit widget for the new twin
		ShowEditWidget();
	}
}

void UTwinSpawnerTool::OnGizmoTransformChanged(UTransformProxy* Proxy, FTransform NewTransform)
{
	// Update DropLocation when user moves the gizmo
	DropLocation = NewTransform.GetLocation();

	// Update edit widget coordinates
	if (EditWidgetRef)
	{
		UWorld* World = GetWorld();
		AGeoReferencingSystem* GeoRefSystem = World ? AGeoReferencingSystem::GetGeoReferencingSystem(World) : nullptr;

		if (GeoRefSystem)
		{
			FGeographicCoordinates GeoCoords;
			GeoRefSystem->EngineToGeographic(DropLocation, GeoCoords);
			EditWidgetRef->SetLongitude(GeoCoords.Longitude);
			EditWidgetRef->SetLatitude(GeoCoords.Latitude);
			EditWidgetRef->SetElevation(GeoCoords.Altitude);
		}
		else
		{
			EditWidgetRef->SetLongitude(DropLocation.X);
			EditWidgetRef->SetLatitude(DropLocation.Y);
			EditWidgetRef->SetElevation(DropLocation.Z);
		}
	}
}

void UTwinSpawnerTool::ShowEditWidget()
{
	UE_LOG(LogTemp, Log, TEXT("TwinSpawnerTool::ShowEditWidget - Starting"));

	UWorld* World = GetWorld();
	if (!World)
	{
		UE_LOG(LogTemp, Warning, TEXT("TwinSpawnerTool::ShowEditWidget - No World!"));
		return;
	}

	APlayerController* PC = World->GetFirstPlayerController();
	if (!PC)
	{
		UE_LOG(LogTemp, Warning, TEXT("TwinSpawnerTool::ShowEditWidget - No PlayerController!"));
		return;
	}

	// Create the edit widget
	EditWidgetRef = CreateWidget<UEditTwinCoreProgrammaticWidget>(
		PC,
		UEditTwinCoreProgrammaticWidget::StaticClass()
	);

	if (!EditWidgetRef)
	{
		UE_LOG(LogTemp, Warning, TEXT("TwinSpawnerTool: Failed to create EditTwinCoreProgrammaticWidget"));
		return;
	}

	// Set connection name (stores in member variable, works before widget tree is built)
	FString ConnectionName = GetEffectiveConnectionName();
	EditWidgetRef->SetConnectionName(ConnectionName);

	// Bind event handlers (can be done before widget tree is built)
	EditWidgetRef->OnCloseClicked.AddDynamic(this, &UTwinSpawnerTool::HandleEditWidgetCloseClicked);
	EditWidgetRef->OnSaveButtonClicked.AddDynamic(this, &UTwinSpawnerTool::HandleEditWidgetSaveClicked);
	EditWidgetRef->OnSaveTwinCompletedDispatcher.AddDynamic(this, &UTwinSpawnerTool::HandleTwinSaveCompleted);

	// Set as overlay widget - this triggers widget tree build (RebuildWidget -> BuildWidgetTree)
	SetOverlayWidget(EditWidgetRef);

	// Generate a TwinId for the new twin
	NewTwinId = FGuid::NewGuid().ToString();

	// Initialize the widget for a new twin with the model
	// This populates TwinId, BaseModel, properties, telemetries, relationships, and read-only state
	// MUST be called AFTER SetOverlayWidget so widget tree (text boxes) exists
	EditWidgetRef->InitForNewTwin(NewTwinId, ModelData.Dtmi);

	// Convert drop location to geographic coordinates and set on the widget
	AGeoReferencingSystem* GeoRefSystem = AGeoReferencingSystem::GetGeoReferencingSystem(World);
	if (GeoRefSystem)
	{
		FGeographicCoordinates GeoCoords;
		GeoRefSystem->EngineToGeographic(DropLocation, GeoCoords);
		EditWidgetRef->SetLongitude(GeoCoords.Longitude);
		EditWidgetRef->SetLatitude(GeoCoords.Latitude);
		EditWidgetRef->SetElevation(GeoCoords.Altitude);
	}
	else
	{
		// Fallback to world coordinates if geo-referencing not available
		EditWidgetRef->SetLongitude(DropLocation.X);
		EditWidgetRef->SetLatitude(DropLocation.Y);
		EditWidgetRef->SetElevation(DropLocation.Z);
	}

	UE_LOG(LogTemp, Log, TEXT("TwinSpawnerTool: Edit widget shown for new twin - TwinId: %s, Model: %s"), *NewTwinId, *ModelData.Dtmi);
}

void UTwinSpawnerTool::CreateTwinInSTDB()
{
	FString ConnectionName = GetEffectiveConnectionName();

	USTDBConnectionManager* ConnectionManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
	if (!ConnectionManager)
	{
		UE_LOG(LogTemp, Warning, TEXT("TwinSpawnerTool: STDBConnectionManager not found"));
		return;
	}

	UTTcDbConnection* CoreConnection = ConnectionManager->GetCoreConnection(ConnectionName);
	if (!CoreConnection)
	{
		UE_LOG(LogTemp, Warning, TEXT("TwinSpawnerTool: Core connection not found for: %s"), *ConnectionName);
		return;
	}

	// Generate a new TwinId if not already set from the edit widget
	FString TwinId = EditWidgetRef ? EditWidgetRef->GetTwinId() : TEXT("");
	if (TwinId.IsEmpty())
	{
		TwinId = FGuid::NewGuid().ToString();
	}
	NewTwinId = TwinId;

	// Build the TwinCreationData (only contains TwinId and Dtmi)
	FTTcTwinCreationDataType TwinCreationData;
	TwinCreationData.TwinId = TwinId;
	TwinCreationData.Dtmi = ModelData.Dtmi;

	UE_LOG(LogTemp, Log, TEXT("TwinSpawnerTool: Creating twin in Spacetime - TwinId: %s, ModelId: %s"), *TwinId, *ModelData.Dtmi);

	// Call Spacetime AddTwin reducer via the connection's Reducers
	CoreConnection->Reducers->AddTwin(TwinCreationData);
}

FString UTwinSpawnerTool::GetEffectiveConnectionName() const
{
	USTDBConnectionManager* ConnectionManager = GEngine ? GEngine->GetEngineSubsystem<USTDBConnectionManager>() : nullptr;
	if (ConnectionManager)
	{
		TArray<FString> ActiveConnections = ConnectionManager->GetActiveConnectionIds();
		if (ActiveConnections.Num() > 0)
		{
			return ActiveConnections[0];
		}
	}
	return TEXT("mainconnection");
}
