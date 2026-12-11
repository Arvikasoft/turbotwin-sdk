// Copyright 2026 Arvikasoft.

#include "ToolsFrameworkSubsystem.h"
#include "ToolsFrameworkRenderAPI.h"
#include "SceneHistoryManager.h"
#include "BlueprintableToolCommandChange.h"
#include "Engine/World.h"
#include "InteractiveTool.h"

#include "ToolContextInterfaces.h"
#include "Framework/Application/SlateApplication.h"
#include "Slate/SceneViewport.h"
#include "Slate/SGameLayerManager.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/HUD.h"
#include "Engine/Canvas.h"
#include "Components/InputComponent.h"

#include "ContextObjectStore.h"
#include "ToolTargetManager.h"
#include "Layout/Geometry.h"
#include "ScriptableInteractiveTool.h"
#include "Utility/ScriptableToolContextObjects.h"

#include "MaterialDomain.h"
#include "Materials/Material.h"

#include "BaseGizmos/GizmoRenderingUtil.h"
#include "BaseGizmos/TransformGizmoUtil.h"
#include "BaseGizmos/GizmoViewContext.h"

#if WITH_EDITOR
#include "EditorViewportClient.h"
#include "UnrealClient.h"
#include "LevelEditorViewport.h"
#include "LevelEditor.h"
#include "ILevelEditor.h"
#include "Modules/ModuleManager.h"
#include "ToolsFramework.h"
#include "Editor.h"
#include "Editor/Transactor.h"
#endif


namespace
{
	/** Copies Slate's current shift/alt/ctrl/cmd state into an input event. */
	void ApplySlateModifiers(FInputDeviceState& State)
	{
		const FModifierKeysState Keys = FSlateApplication::Get().GetModifierKeys();
		State.SetModifierKeyStates(Keys.IsLeftShiftDown(), Keys.IsAltDown(), Keys.IsControlDown(), Keys.IsCommandDown());
	}
}

/** Answers the tools framework's queries (world, selection, camera, viewport) from the owning subsystem's state. */
class FToolsFrameworkQueries : public IToolsContextQueriesAPI
{
public:
	explicit FToolsFrameworkQueries(UToolsFrameworkSubsystem* InOwner) : Owner(InOwner) {}

	/** The viewport input is routed from; reported as both the hovered and the focused viewport. */
	void SetViewport(FViewport* InViewport) { Viewport = InViewport; }

	virtual UWorld* GetCurrentEditingWorld() const override
	{
		UWorld* World = Owner->TargetWorld;
		const bool bReady = World && World->bIsWorldInitialized && World->GetCurrentLevel();
		return bReady ? World : nullptr;
	}

	virtual void GetCurrentSelectionState(FToolBuilderState& StateOut) const override
	{
		const UInteractiveToolsContext* Context = Owner->ToolsContext;
		StateOut.World = Owner->TargetWorld;
		StateOut.ToolManager = Context->ToolManager;
		StateOut.TargetManager = Context->TargetManager;
		StateOut.GizmoManager = Context->GizmoManager;
	}

	virtual void GetCurrentViewState(FViewCameraState& StateOut) const override
	{
		StateOut = FViewCameraState();
		UWorld* World = Owner->TargetWorld;
		if (!World)
		{
			return;
		}

#if WITH_EDITOR
		if (World->WorldType == EWorldType::Editor)
		{
			StateOut = Owner->GetEditorViewCameraState(); // cached from the editor viewport by UpdateEditorViewportState
			return;
		}
#endif

		// Runtime: the first player's camera. Every field is set because FViewCameraState has no defaults on 5.6.
		if (APlayerController* PC = World->GetFirstPlayerController())
		{
			FRotator Rotation;
			PC->GetPlayerViewPoint(StateOut.Position, Rotation);
			StateOut.Orientation = Rotation.Quaternion();
			StateOut.HorizontalFOVDegrees = PC->PlayerCameraManager ? PC->PlayerCameraManager->GetFOVAngle() : 90.0f;
			StateOut.AspectRatio = 1.0f;
			StateOut.OrthoWorldCoordinateWidth = 1.0f;
			StateOut.bIsOrthographic = false;
			StateOut.bIsVR = false;
		}
	}

	virtual EToolContextCoordinateSystem GetCurrentCoordinateSystem() const override
	{
		return Owner->GetCurrentCoordinateSystem();
	}

	virtual FToolContextSnappingConfiguration GetCurrentSnappingSettings() const override { return FToolContextSnappingConfiguration(); }
	virtual UMaterialInterface* GetStandardMaterial(EStandardToolContextMaterials) const override { return UMaterial::GetDefaultMaterial(MD_Surface); }
	virtual FViewport* GetHoveredViewport() const override { return Viewport; }
	virtual FViewport* GetFocusedViewport() const override { return Viewport; }

private:
	UToolsFrameworkSubsystem* Owner;
	FViewport* Viewport = nullptr;
};


/**
 * Routes the tools framework's undo calls: strictly-editor worlds record into the editor's transaction buffer,
 * PIE/game worlds (and packaged builds) into the subsystem's scene history.
 */
class FToolsFrameworkTransactions : public IToolsContextTransactionsAPI
{
public:
	explicit FToolsFrameworkTransactions(UToolsFrameworkSubsystem* InOwner) : Owner(InOwner) {}

	virtual void DisplayMessage(const FText& Message, EToolMessageLevel Level) override
	{
		switch (Level)
		{
		case EToolMessageLevel::Internal:
		case EToolMessageLevel::UserMessage:
			UE_LOG(LogTemp, Log, TEXT("[ToolMessage] %s"), *Message.ToString());
			break;
		case EToolMessageLevel::UserWarning:
			UE_LOG(LogTemp, Warning, TEXT("[ToolMessage] %s"), *Message.ToString());
			break;
		case EToolMessageLevel::UserError:
			UE_LOG(LogTemp, Error, TEXT("[ToolMessage] %s"), *Message.ToString());
			break;
		}
	}

	virtual void PostInvalidation() override
	{
#if WITH_EDITOR
		if (Owner->IsInEditor() && GEditor)
		{
			GEditor->RedrawLevelEditingViewports();
		}
#endif
	}

	virtual void BeginUndoTransaction(const FText& Description) override
	{
		// Nothing is recorded during shutdown: those changes would hold UObjects that are about to be destroyed.
		if (bOpen || Owner->IsShuttingDown())
		{
			return;
		}

#if WITH_EDITOR
		if (Owner->IsInEditor())
		{
			GEditor->BeginTransaction(Description);
		}
		else
#endif
		if (USceneHistoryManager* History = Owner->GetSceneHistory())
		{
			History->BeginTransaction(Description);
		}
		UE_LOG(LogTemp, Log, TEXT("[Transaction] Begin: %s"), *Description.ToString());
		bOpen = true;
	}

	virtual void EndUndoTransaction() override
	{
		Close(false);
	}

	// Pure virtual on UE 5.8+; deliberately no `override` so this still compiles on 5.6 where the base method doesn't exist
	virtual void CancelUndoTransaction()
	{
		Close(true);
	}

	virtual void AppendChange(UObject* TargetObject, TUniquePtr<FToolCommandChange> Change, const FText& Description) override
	{
		if (!TargetObject || !Change)
		{
			UE_LOG(LogTemp, Warning, TEXT("[Transaction] AppendChange called without a target or a change"));
			return;
		}
		if (Owner->IsShuttingDown())
		{
			return;
		}

#if WITH_EDITOR
		if (Owner->IsInEditor())
		{
			FScopedTransaction Transaction(Description);
			if (GUndo != nullptr)
			{
				GUndo->StoreUndo(TargetObject, MoveTemp(Change));
			}
		}
		else
#endif
		if (USceneHistoryManager* History = Owner->GetSceneHistory())
		{
			// Outside an open transaction the scene history records the change as a step of its own.
			History->AppendChange(TargetObject, TUniquePtr<FCommandChange>(Change.Release()), Description);
		}
		UE_LOG(LogTemp, Log, TEXT("[Transaction] AppendChange: %s"), *Description.ToString());
	}

	virtual bool RequestSelectionChange(const FSelectedObjectsChangeList& SelectionChange) override
	{
		// Not supported yet - would need to map elements to scene objects
		return false;
	}

private:
	/** Ends (or, in the editor, cancels) the open transaction. The scene history has no cancel, so there it just ends. */
	void Close(bool bCancel)
	{
		if (!bOpen)
		{
			return;
		}
		bOpen = false;

#if WITH_EDITOR
		if (Owner->IsInEditor())
		{
			if (bCancel)
			{
				GEditor->CancelTransaction(0);
			}
			else
			{
				GEditor->EndTransaction();
			}
		}
		else
#endif
		if (USceneHistoryManager* History = Owner->GetSceneHistory())
		{
			History->EndTransaction();
		}
		UE_LOG(LogTemp, Log, TEXT("[Transaction] %s"), bCancel ? TEXT("Cancel") : TEXT("End"));
	}

	UToolsFrameworkSubsystem* Owner;
	bool bOpen = false;
};


bool UToolsFrameworkSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	if (!World)
	{
		return false;
	}

	const EWorldType::Type WT = World->WorldType;

#if WITH_EDITOR
	// Allow main Editor, PIE, and Game worlds; block preview/UI worlds used by designers

	if (WT == EWorldType::Editor)
	{
		bool bIsMainEditorWorld = GEditor && GEditor->GetEditorWorldContext().World() == World;
		return bIsMainEditorWorld;
	}

	if (WT == EWorldType::PIE || WT == EWorldType::Game)
	{
		return true;
	}
	return false;
#else
	return (WT == EWorldType::PIE || WT == EWorldType::Game);
#endif
}

bool UToolsFrameworkSubsystem::DoesSupportWorldType(EWorldType::Type WorldType) const
{
#if WITH_EDITOR
	switch (WorldType)
	{
	case EWorldType::Editor:
	case EWorldType::PIE:
	case EWorldType::Game:
		return true;
	default:
		return false;
	}
#else
	return (WorldType == EWorldType::PIE || WorldType == EWorldType::Game);
#endif
}

UToolsFrameworkSubsystem* UToolsFrameworkSubsystem::GetForWorld(const UWorld* World)
{
	if (!World)
	{
		return nullptr;
	}
	return World->GetSubsystem<UToolsFrameworkSubsystem>();
}

UToolsFrameworkSubsystem* UToolsFrameworkSubsystem::GetForWorld(const UObject* WorldContext)
{
	if (!WorldContext)
	{
		return nullptr;
	}

	const UWorld* World = GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::LogAndReturnNull);
	return GetForWorld(World);
}

void UToolsFrameworkSubsystem::Deinitialize()
{
	FString WorldTypeName = TEXT("Unknown");
	if (TargetWorld)
	{
		WorldTypeName =
			TargetWorld->WorldType == EWorldType::Editor ? TEXT("Editor") :
			TargetWorld->WorldType == EWorldType::PIE ? TEXT("PIE") :
			TargetWorld->WorldType == EWorldType::Game ? TEXT("Game") :
			FString::Printf(TEXT("Other(%d)"), (int32)TargetWorld->WorldType);
	}

	UE_LOG(LogTemp, Log, TEXT("ToolsFramework: Deinitializing subsystem for %s world"), *WorldTypeName);

	// Mark as shutting down BEFORE tool shutdown to suppress transaction recording.
	// Without this, DeactivateTool creates a "Deactivate Tool" transaction that stores
	// UObject* references in SceneHistory/TransBuffer. After PIE cleanup, those references
	// become stale and cause a GC crash in FReferenceChainSearch.
	bIsShuttingDown = true;

	// Cancel any active tools before shutdown to prevent issues during world transitions
	if (HaveActiveTool())
	{
		UE_LOG(LogTemp, Warning, TEXT("ToolsFramework: Cancelling active tool during %s world shutdown"), *WorldTypeName);
		ShutdownActiveTool();
	}

	// Clear scene history to release any UObject references before world is torn down
	if (SceneHistory)
	{
		SceneHistory->ClearHistory();
	}

	ShutdownToolsContext();

	Super::Deinitialize();
}

void UToolsFrameworkSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	// Only initialize when the world is valid; some editor-created worlds are not fully ready yet
	if (UWorld* World = GetWorld())
	{
		FString WorldTypeName =
			World->WorldType == EWorldType::Editor ? TEXT("Editor") :
			World->WorldType == EWorldType::PIE ? TEXT("PIE") :
			World->WorldType == EWorldType::Game ? TEXT("Game") :
			FString::Printf(TEXT("Other(%d)"), (int32)World->WorldType);

		UE_LOG(LogTemp, Log, TEXT("ToolsFramework: Initializing subsystem for %s world"), *WorldTypeName);

		InitializeToolsContext(World);
	}
}

void UToolsFrameworkSubsystem::InitializeToolsContext(UWorld* TargetWorldIn)
{
	TargetWorld = TargetWorldIn;

	ToolsContext = NewObject<UInteractiveToolsContext>();

	ContextQueriesAPI = MakeShared<FToolsFrameworkQueries>(this);

	// Create scene history manager
	SceneHistory = NewObject<USceneHistoryManager>(this);
	SceneHistory->OnHistoryStateChange.AddUObject(this, &UToolsFrameworkSubsystem::OnSceneHistoryStateChange);

	ContextTransactionsAPI = MakeShared<FToolsFrameworkTransactions>(this);

	ToolsContext->Initialize(ContextQueriesAPI.Get(), ContextTransactionsAPI.Get());

	// register event handlers
	ToolsContext->ToolManager->OnToolStarted.AddUObject(this, &UToolsFrameworkSubsystem::OnToolStarted);
	ToolsContext->ToolManager->OnToolEnded.AddUObject(this, &UToolsFrameworkSubsystem::OnToolEnded);

	// Disable tool activation transactions to prevent undo/redo issues with EditorMode
	// Tool activation should be a UI state change, not an undoable operation
	ToolsContext->ToolManager->ConfigureChangeTrackingMode(EToolChangeTrackingMode::FullUndoRedo);

	// Avoid changing global GC verification in pure Editor worlds
	if (TargetWorld && (TargetWorld->WorldType == EWorldType::Game || TargetWorld->WorldType == EWorldType::PIE))
	{
		// disable for runtime tools framework handling of property defaults
		GShouldVerifyGCAssumptions = false;
	}

	// register transform gizmo util helper
	UE::TransformGizmoUtil::RegisterTransformGizmoContextObject(ToolsContext);

	InitializeViewportOverlayAPI();
}


void UToolsFrameworkSubsystem::ShutdownToolsContext()
{
	bIsShuttingDown = true;

	if (ToolsContext != nullptr)
	{
		ShutdownActiveTool();

		ShutdownViewportOverlayAPI();

		// unregister transform gizmo helper
		UE::TransformGizmoUtil::DeregisterTransformGizmoContextObject(ToolsContext);

		ToolsContext->Shutdown();
	}

	TargetWorld = nullptr;
	ToolsContext = nullptr;

	ContextQueriesAPI = nullptr;
	ContextTransactionsAPI = nullptr;

	// Clean up runtime input component
	UnbindRuntimeInputs();

	bIsShuttingDown = false;
}

void UToolsFrameworkSubsystem::OnToolStarted(UInteractiveToolManager* Manager, UInteractiveTool* Tool)
{
	UE_LOG(LogTemp, Warning, TEXT("ToolsFramework: OnToolStarted - Tool=%s, WorldType=%d"),
		Tool ? *Tool->GetClass()->GetName() : TEXT("null"),
		TargetWorld ? (int)TargetWorld->WorldType : -1);

	// For runtime worlds, bind input handlers
	if (TargetWorld && (TargetWorld->WorldType == EWorldType::PIE || TargetWorld->WorldType == EWorldType::Game))
	{
		UE_LOG(LogTemp, Warning, TEXT("ToolsFramework: Binding runtime inputs for PIE/Game world"));
		BindRuntimeInputs();
	}

#if WITH_EDITOR
	// Ensure EditorMode is active when any tool starts (handles redo case)
	if (TargetWorld && TargetWorld->WorldType == EWorldType::Editor)
	{
		//ActivateToolsFrameworkEditorMode();
		UE_LOG(LogTemp, Log, TEXT("OnToolStarted: Ensured EditorMode is active for tool: %s"), Tool ? *Tool->GetClass()->GetName() : TEXT("Unknown"));
	}
#endif
}

void UToolsFrameworkSubsystem::OnToolEnded(UInteractiveToolManager* Manager, UInteractiveTool* Tool)
{
	if (!bIsShuttingDown)
	{
#if WITH_EDITOR
		// Deactivate our Editor Mode bridge when no tools are active
		if (!HaveActiveTool())
		{
			//DeactivateToolsFrameworkEditorMode();
		}
#endif

		// For runtime worlds, unbind input when no tools are active
		if (TargetWorld && (TargetWorld->WorldType == EWorldType::PIE || TargetWorld->WorldType == EWorldType::Game))
		{
			if (!HaveActiveTool())
			{
				UnbindRuntimeInputs();
			}
		}
	}
}

bool UToolsFrameworkSubsystem::IsCapturingMouse() const
{
	return ToolsContext && ToolsContext->InputRouter->HasActiveMouseCapture();
}


//UE_DISABLE_OPTIMIZATION
void UToolsFrameworkSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (TargetWorld == nullptr || ToolsContext == nullptr)
	{
		return;
	}

#if WITH_EDITOR
	// In Editor mode, input is handled by the Editor's mode system, not here
	if (TargetWorld->WorldType == EWorldType::Editor)
	{
		// Only tick the managers for Editor mode
		ToolsContext->ToolManager->Tick(DeltaTime);
		ToolsContext->GizmoManager->Tick(DeltaTime);
		return;
	}
#endif

	// Use runtime direct input for all runtime contexts (PIE, Game, etc.)
	TickRuntimeDirectInput(DeltaTime);
}


//UE_ENABLE_OPTIMIZATION
void UToolsFrameworkSubsystem::TickRuntimeDirectInput(float DeltaTime)
{
	if (!ToolsContext || !TargetWorld)
	{
		return;
	}

	// Only tick managers if no tools are active - avoids input processing overhead
	if (!HaveActiveTool())
	{
		ToolsContext->ToolManager->Tick(DeltaTime);
		ToolsContext->GizmoManager->Tick(DeltaTime);
		return;
	}

	// Get the game viewport for input handling
	UGameViewportClient* ViewportClient = TargetWorld->GetGameViewport();
	if (!ViewportClient)
	{
		return;
	}

	// Get the first player controller for camera calculations
	APlayerController* PC = TargetWorld->GetFirstPlayerController();
	if (!PC)
	{
		return;
	}

	FInputDeviceState InputState = CurrentMouseState;
	InputState.InputDevice = EInputDevices::Mouse;
	ApplySlateModifiers(InputState);

	// Slate reports the cursor in desktop space; tools want pixels inside the game viewport.
	const FVector2D CursorPos = FSlateApplication::Get().GetCursorPos();
	FVector2D ViewportMousePos = CursorPos;
	const TSharedPtr<IGameLayerManager> GameLayers = ViewportClient->GetGameLayerManager();
	if (ensure(GameLayers.IsValid()))
	{
		const FGeometry HostGeometry = GameLayers->GetViewportWidgetHostGeometry();
		ViewportMousePos = HostGeometry.AbsoluteToLocal(CursorPos) * HostGeometry.Scale;
	}

	// Get scene view for world ray calculation
	FSceneViewport* Viewport = ViewportClient->GetGameViewport();
	if (Viewport)
	{
		FSceneViewFamily::ConstructionValues FamilyValues(ViewportClient->Viewport, TargetWorld->Scene, *ViewportClient->GetEngineShowFlags());
		FamilyValues.SetRealtimeUpdate(true);
		FSceneViewFamilyContext ViewFamily(FamilyValues);

		// Use player controller for view calculation instead of ContextActor
		FVector ViewLocation;
		FRotator ViewRotation;
		PC->GetPlayerViewPoint(ViewLocation, ViewRotation);

		// Create scene view manually
		FMinimalViewInfo ViewInfo;
		ViewInfo.Location = ViewLocation;
		ViewInfo.Rotation = ViewRotation;
		ViewInfo.FOV = PC->PlayerCameraManager ? PC->PlayerCameraManager->GetFOVAngle() : 90.0f;

		ULocalPlayer* LocalPlayer = PC->GetLocalPlayer();
		if (LocalPlayer)
		{
			FSceneView* SceneView = LocalPlayer->CalcSceneView(&ViewFamily, ViewLocation, ViewRotation, LocalPlayer->ViewportClient->Viewport);
			if (SceneView)
			{
				// Update camera state for tools
				CurrentViewCameraState.Position = ViewLocation;
				CurrentViewCameraState.Orientation = ViewRotation.Quaternion();
				CurrentViewCameraState.HorizontalFOVDegrees = SceneView->FOV;
				CurrentViewCameraState.AspectRatio = Viewport->GetDesiredAspectRatio();
				CurrentViewCameraState.bIsOrthographic = false;
				CurrentViewCameraState.bIsVR = false;
				CurrentViewCameraState.OrthoWorldCoordinateWidth = 1;

				// Update GizmoViewContext
				UGizmoViewContext* GizmoViewContext = ToolsContext->ContextObjectStore->FindContext<UGizmoViewContext>();
				if (GizmoViewContext)
				{
					GizmoViewContext->ResetFromSceneView(*SceneView);
				}

				// Update viewport in context queries
				ContextQueriesAPI->SetViewport(Viewport);

				// Calculate world ray for mouse (handles perspective and ortho views)
				FVector Origin;
				FVector Direction;
				SceneView->DeprojectFVector2D(ViewportMousePos, Origin, Direction);

				// The ray starts one unit out so it never hits the player's own pawn.
				InputState.Mouse.WorldRay = FRay(Origin + Direction, Direction);
				InputState.Mouse.Delta2D = CurrentMouseState.Mouse.Position2D - PrevMousePosition;
				InputState.Mouse.Position2D = PrevMousePosition = ViewportMousePos;

				// Route input to tools
				if (bPendingMouseStateChange || ToolsContext->InputRouter->HasActiveMouseCapture())
				{
					UE_LOG(LogTemp, VeryVerbose, TEXT("ToolsFramework: Posting input event - RightDown=%d, RightPressed=%d, RightReleased=%d"),
						InputState.Mouse.Right.bDown, InputState.Mouse.Right.bPressed, InputState.Mouse.Right.bReleased);
					ToolsContext->InputRouter->PostInputEvent(InputState);
				}
				else
				{
					ToolsContext->InputRouter->PostHoverInputEvent(InputState);
				}

				// Clear mouse state flags
				if (bPendingMouseStateChange)
				{
					// Clear left mouse button states
					if (CurrentMouseState.Mouse.Left.bDown)
					{
						CurrentMouseState.Mouse.Left.SetStates(false, true, false);
					}
					else
					{
						CurrentMouseState.Mouse.Left.SetStates(false, false, false);
					}
					// Clear right mouse button states
					if (CurrentMouseState.Mouse.Right.bDown)
					{
						CurrentMouseState.Mouse.Right.SetStates(false, true, false);
					}
					else
					{
						CurrentMouseState.Mouse.Right.SetStates(false, false, false);
					}
					bPendingMouseStateChange = false;
				}

				// Tick tools and gizmos
				ToolsContext->ToolManager->Tick(DeltaTime);
				ToolsContext->GizmoManager->Tick(DeltaTime);

				// Render tools and gizmos
				FToolsFrameworkRenderImpl RenderAPI(nullptr, SceneView, CurrentViewCameraState);
				ToolsContext->ToolManager->Render(&RenderAPI);
				ToolsContext->GizmoManager->Render(&RenderAPI);
			}
		}
	}
}

IToolsContextTransactionsAPI* UToolsFrameworkSubsystem::GetTransactionsAPI()
{
	return ContextTransactionsAPI.Get();
}

void UToolsFrameworkSubsystem::OnLeftMouseDown()
{
	// SetStates(bPressed, bDown, bReleased) - when pressed, both bPressed and bDown should be true
	CurrentMouseState.Mouse.Left.SetStates(true, true, false);
	bPendingMouseStateChange = true;
}

void UToolsFrameworkSubsystem::OnLeftMouseUp()
{
	CurrentMouseState.Mouse.Left.SetStates(false, false, true);
	bPendingMouseStateChange = true;
}

void UToolsFrameworkSubsystem::BindRuntimeInputs()
{
	UE_LOG(LogTemp, Warning, TEXT("ToolsFramework: BindRuntimeInputs called"));

	if (!TargetWorld)
	{
		UE_LOG(LogTemp, Warning, TEXT("ToolsFramework: BindRuntimeInputs - TargetWorld is null"));
		return;
	}

	// Get the first player controller for input binding
	APlayerController* PC = TargetWorld->GetFirstPlayerController();
	if (!PC)
	{
		UE_LOG(LogTemp, Warning, TEXT("ToolsFramework: BindRuntimeInputs - PlayerController is null"));
		return;
	}

	// Create input component if it doesn't exist
	if (!RuntimeInputComponent)
	{
		RuntimeInputComponent = NewObject<UInputComponent>(this, UInputComponent::StaticClass(), TEXT("ToolsFrameworkInputComponent"));

		RuntimeInputComponent->BindKey(EKeys::LeftMouseButton, IE_Pressed, this, &UToolsFrameworkSubsystem::OnRuntimeLeftMouseDown);
		RuntimeInputComponent->BindKey(EKeys::LeftMouseButton, IE_Released, this, &UToolsFrameworkSubsystem::OnRuntimeLeftMouseUp);
		RuntimeInputComponent->BindKey(EKeys::LeftMouseButton, IE_DoubleClick, this, &UToolsFrameworkSubsystem::OnRuntimeLeftMouseDoubleClick);
		RuntimeInputComponent->BindKey(EKeys::RightMouseButton, IE_Pressed, this, &UToolsFrameworkSubsystem::OnRuntimeRightMouseDown);
		RuntimeInputComponent->BindKey(EKeys::RightMouseButton, IE_DoubleClick, this, &UToolsFrameworkSubsystem::OnRuntimeRightMouseDoubleClick);
		RuntimeInputComponent->BindKey(EKeys::RightMouseButton, IE_Released, this, &UToolsFrameworkSubsystem::OnRuntimeRightMouseUp);
		RuntimeInputComponent->BindKey(EKeys::MiddleMouseButton, IE_Pressed, this, &UToolsFrameworkSubsystem::OnRuntimeMiddleMouseDown);
		RuntimeInputComponent->BindKey(EKeys::MiddleMouseButton, IE_Released, this, &UToolsFrameworkSubsystem::OnRuntimeMiddleMouseUp);
		//RuntimeInputComponent->BindKey(EKeys::MiddleMouseButton, IE_Axis, this, &UToolsFrameworkSubsystem::OnRuntimeMiddleMouseUp);

		// Bind common keyboard keys for tool input behaviors
// Modifier keys
		RuntimeInputComponent->BindKey(EKeys::LeftAlt, IE_Pressed, this, &UToolsFrameworkSubsystem::OnRuntimeKeyPressed);
		RuntimeInputComponent->BindKey(EKeys::LeftAlt, IE_Released, this, &UToolsFrameworkSubsystem::OnRuntimeKeyReleased);
		RuntimeInputComponent->BindKey(EKeys::RightAlt, IE_Pressed, this, &UToolsFrameworkSubsystem::OnRuntimeKeyPressed);
		RuntimeInputComponent->BindKey(EKeys::RightAlt, IE_Released, this, &UToolsFrameworkSubsystem::OnRuntimeKeyReleased);
		RuntimeInputComponent->BindKey(EKeys::LeftShift, IE_Pressed, this, &UToolsFrameworkSubsystem::OnRuntimeKeyPressed);
		RuntimeInputComponent->BindKey(EKeys::LeftShift, IE_Released, this, &UToolsFrameworkSubsystem::OnRuntimeKeyReleased);
		RuntimeInputComponent->BindKey(EKeys::RightShift, IE_Pressed, this, &UToolsFrameworkSubsystem::OnRuntimeKeyPressed);
		RuntimeInputComponent->BindKey(EKeys::RightShift, IE_Released, this, &UToolsFrameworkSubsystem::OnRuntimeKeyReleased);
		RuntimeInputComponent->BindKey(EKeys::LeftControl, IE_Pressed, this, &UToolsFrameworkSubsystem::OnRuntimeKeyPressed);
		RuntimeInputComponent->BindKey(EKeys::LeftControl, IE_Released, this, &UToolsFrameworkSubsystem::OnRuntimeKeyReleased);
		RuntimeInputComponent->BindKey(EKeys::RightControl, IE_Pressed, this, &UToolsFrameworkSubsystem::OnRuntimeKeyPressed);
		RuntimeInputComponent->BindKey(EKeys::RightControl, IE_Released, this, &UToolsFrameworkSubsystem::OnRuntimeKeyReleased);

		// TODO: Add Common tool keys here (Q, W, E, R, etc.)
		RuntimeInputComponent->BindKey(EKeys::F, IE_Pressed, this, &UToolsFrameworkSubsystem::OnRuntimeKeyPressed);
		RuntimeInputComponent->BindKey(EKeys::F, IE_Released, this, &UToolsFrameworkSubsystem::OnRuntimeKeyReleased);
		RuntimeInputComponent->BindKey(EKeys::Escape, IE_Pressed, this, &UToolsFrameworkSubsystem::OnRuntimeKeyPressed);
		RuntimeInputComponent->BindKey(EKeys::Escape, IE_Released, this, &UToolsFrameworkSubsystem::OnRuntimeKeyReleased);
		RuntimeInputComponent->BindKey(EKeys::Delete, IE_Pressed, this, &UToolsFrameworkSubsystem::OnRuntimeKeyPressed);
		RuntimeInputComponent->BindKey(EKeys::Delete, IE_Released, this, &UToolsFrameworkSubsystem::OnRuntimeKeyReleased);
		/*RuntimeInputComponent->BindKey(EKeys::Q, IE_Pressed, this, &UToolsFrameworkSubsystem::OnRuntimeKeyPressed);
		RuntimeInputComponent->BindKey(EKeys::Q, IE_Released, this, &UToolsFrameworkSubsystem::OnRuntimeKeyReleased);*/

		// Push this input component to the player controller's input stack
		PC->PushInputComponent(RuntimeInputComponent);

		UE_LOG(LogTemp, Warning, TEXT("ToolsFramework: Runtime input component SUCCESSFULLY bound to PlayerController"));
	}
}

void UToolsFrameworkSubsystem::UnbindRuntimeInputs()
{
	if (RuntimeInputComponent && TargetWorld)
	{
		APlayerController* PC = TargetWorld->GetFirstPlayerController();
		if (PC)
		{
			PC->PopInputComponent(RuntimeInputComponent);
			UE_LOG(LogTemp, Log, TEXT("ToolsFramework: Runtime input component unbound"));
		}
		RuntimeInputComponent = nullptr;
	}
}

void UToolsFrameworkSubsystem::OnRuntimeLeftMouseDown()
{
	// UI widgets handle their own input at a higher priority layer, so we don't need to check here
	UE_LOG(LogTemp, Warning, TEXT("ToolsFramework: Runtime LeftMouseDown - HaveActiveTool=%d"), HaveActiveTool());
	OnLeftMouseDown();
}

void UToolsFrameworkSubsystem::OnRuntimeLeftMouseUp()
{
	UE_LOG(LogTemp, Warning, TEXT("ToolsFramework: Runtime LeftMouseUp - HaveActiveTool=%d"), HaveActiveTool());
	OnLeftMouseUp();
}

void UToolsFrameworkSubsystem::OnRuntimeLeftMouseDoubleClick()
{
	CurrentMouseState.Mouse.Left.SetStates(false, false, false, true);
	bPendingMouseStateChange = true;
}

void UToolsFrameworkSubsystem::OnRuntimeRightMouseDown()
{
	// UI widgets handle their own input at a higher priority layer, so we don't need to check here
	//UE_LOG(LogTemp, Warning, TEXT("ToolsFramework: Runtime RightMouseDown RECEIVED"));
	// SetStates(bPressed, bDown, bReleased) - when pressed, both bPressed and bDown should be true
	CurrentMouseState.Mouse.Right.SetStates(true, true, false);
	bPendingMouseStateChange = true;
}

void UToolsFrameworkSubsystem::OnRuntimeRightMouseUp()
{
	//UE_LOG(LogTemp, Warning, TEXT("ToolsFramework: Runtime RightMouseUp RECEIVED"));
	CurrentMouseState.Mouse.Right.SetStates(false, false, true);
	bPendingMouseStateChange = true;
}

void UToolsFrameworkSubsystem::OnRuntimeRightMouseDoubleClick()
{
	CurrentMouseState.Mouse.Right.SetStates(false, false, false, true);
	bPendingMouseStateChange = true;
}

void UToolsFrameworkSubsystem::OnRuntimeMiddleMouseDown()
{
	// SetStates(bPressed, bDown, bReleased) - when pressed, both bPressed and bDown should be true
	CurrentMouseState.Mouse.Middle.SetStates(true, true, false);
	bPendingMouseStateChange = true;
}

void UToolsFrameworkSubsystem::OnRuntimeMiddleMouseUp()
{
	CurrentMouseState.Mouse.Middle.SetStates(false, false, true);
	bPendingMouseStateChange = true;
}

void UToolsFrameworkSubsystem::OnRuntimeKeyPressed(FKey Key)
{
	PostRuntimeKeyboardEvent(Key, true);
}

void UToolsFrameworkSubsystem::OnRuntimeKeyReleased(FKey Key)
{
	PostRuntimeKeyboardEvent(Key, false);
}

void UToolsFrameworkSubsystem::PostRuntimeKeyboardEvent(FKey Key, bool bPressed)
{
	if (!ToolsContext || !TargetWorld)
	{
		return;
	}

	// Create keyboard input state
	FInputDeviceState InputState = CurrentMouseState;
	InputState.InputDevice = EInputDevices::Keyboard;
	InputState.Keyboard.ActiveKey.Button = Key;
	InputState.Keyboard.ActiveKey.SetStates(bPressed, bPressed, !bPressed);

	ApplySlateModifiers(InputState);

	// Post to input router
	if (ToolsContext->InputRouter)
	{
		ToolsContext->InputRouter->PostInputEvent(InputState);
		UE_LOG(LogTemp, VeryVerbose, TEXT("Runtime keyboard event: %s %s"),
			*Key.ToString(), bPressed ? TEXT("Pressed") : TEXT("Released"));
	}
}

bool UToolsFrameworkSubsystem::CanActivateToolByName(FString Name)
{
	return true;
}

UInteractiveTool* UToolsFrameworkSubsystem::BeginToolByName(FString Name)
{
	// Editor-mode activation for the new tool happens in OnToolStarted.
	UInteractiveToolManager* Manager = GetToolManager();
	const bool bStarted = Manager
		&& Manager->SelectActiveToolType(EToolSide::Mouse, Name)
		&& Manager->ActivateTool(EToolSide::Mouse);
	return bStarted ? Manager->GetActiveTool(EToolSide::Mouse) : nullptr;
}

bool UToolsFrameworkSubsystem::HaveActiveTool()
{
	const UInteractiveToolManager* Manager = GetToolManager();
	return Manager && Manager->HasActiveTool(EToolSide::Mouse);
}

UInteractiveTool* UToolsFrameworkSubsystem::GetActiveTool()
{
	return HaveActiveTool() ? GetToolManager()->GetActiveTool(EToolSide::Mouse) : nullptr;
}

bool UToolsFrameworkSubsystem::IsActiveToolAcceptCancelType()
{
	const UInteractiveTool* Tool = GetActiveTool();
	return Tool && Tool->HasAccept();
}

bool UToolsFrameworkSubsystem::CanAcceptActiveTool()
{
	UInteractiveToolManager* Manager = GetToolManager();
	return Manager && Manager->CanAcceptActiveTool(EToolSide::Mouse);
}

bool UToolsFrameworkSubsystem::AcceptActiveTool()
{
	if (CanAcceptActiveTool())
	{
		GetToolManager()->DeactivateTool(EToolSide::Mouse, EToolShutdownType::Accept);
	}
	InternalConsistencyChecks();
	return false;
}

bool UToolsFrameworkSubsystem::CancelOrCompleteActiveTool()
{
	if (HaveActiveTool())
	{
		GetToolManager()->DeactivateTool(EToolSide::Mouse, EToolShutdownType::Cancel);
		OnToolShutdown.Broadcast(GetActiveTool(), EToolShutdownType::Cancel); // lets the UI hide its accept/cancel buttons
	}
	InternalConsistencyChecks();
	return false;
}

bool UToolsFrameworkSubsystem::ShutdownActiveTool(EToolShutdownType ShutdownTypeIn)
{
	if (HaveActiveTool())
	{
		// A tool that cannot accept (or cancel) is completed instead, and the UI is told the type actually used.
		UInteractiveToolManager* Manager = GetToolManager();
		const bool bUnsupported =
			(ShutdownTypeIn == EToolShutdownType::Cancel && !Manager->CanCancelActiveTool(EToolSide::Mouse)) ||
			(ShutdownTypeIn == EToolShutdownType::Accept && !Manager->CanAcceptActiveTool(EToolSide::Mouse));
		const EToolShutdownType ShutdownType = bUnsupported ? EToolShutdownType::Completed : ShutdownTypeIn;

		Manager->DeactivateTool(EToolSide::Mouse, ShutdownType);
		OnToolShutdown.Broadcast(GetActiveTool(), ShutdownType);
	}
	InternalConsistencyChecks();
	return false;
}

void UToolsFrameworkSubsystem::InternalConsistencyChecks()
{
	// A runtime transaction left open after a tool ends would merge every later edit into one undo step.
	ensureMsgf(!SceneHistory || !SceneHistory->IsBuildingTransaction(),
		TEXT("ToolsFramework: a scene history transaction is still open after the tool ended (missing EndUndoTransaction?)"));
}

TArray<UObject*> UToolsFrameworkSubsystem::GetActiveToolPropertySets()
{
	UInteractiveTool* Tool = GetActiveTool();
	return Tool ? Tool->GetToolProperties() : TArray<UObject*>();
}

void UToolsFrameworkSubsystem::SetCurrentCoordinateSystem(EToolContextCoordinateSystem CoordSystem)
{
	CurrentCoordinateSystem = CoordSystem;
}

void UToolsFrameworkSubsystem::CycleCurrentCoordinateSystem()
{
	SetCurrentCoordinateSystem(IsWorldCoordinateSystem() ? EToolContextCoordinateSystem::Local : EToolContextCoordinateSystem::World);
}

#if WITH_EDITOR

void UToolsFrameworkSubsystem::UpdateEditorViewportState(FEditorViewportClient* ViewportClient)
{
	if (!ViewportClient || !ToolsContext)
	{
		return;
	}

	LastEditorViewportClient = ViewportClient;
	if (!ViewportClient->Viewport)
	{
		return;
	}

	// The camera orientation and the gizmo context both come from the viewport's scene view,
	// so perspective, orbit and ortho viewports need no special cases.
	FSceneViewFamilyContext ViewFamily(FSceneViewFamily::ConstructionValues(
		ViewportClient->Viewport,
		ViewportClient->GetScene(),
		ViewportClient->EngineShowFlags));
	const FSceneView* SceneView = ViewportClient->CalcSceneView(&ViewFamily);
	if (!SceneView)
	{
		return;
	}

	EditorViewCameraState.bIsOrthographic = ViewportClient->IsOrtho();
	EditorViewCameraState.Position = ViewportClient->GetViewTransform().GetLocation();
	EditorViewCameraState.Orientation = FRotationMatrix::MakeFromXZ(SceneView->GetViewDirection(), SceneView->GetViewUp()).ToQuat();
	EditorViewCameraState.HorizontalFOVDegrees = ViewportClient->ViewFOV;
	EditorViewCameraState.AspectRatio = ViewportClient->AspectRatio;

	if (UGizmoViewContext* GizmoViewContext = ToolsContext->ContextObjectStore->FindContext<UGizmoViewContext>())
	{
		GizmoViewContext->ResetFromSceneView(*SceneView);
	}
}

bool UToolsFrameworkSubsystem::EditorInputKey(FEditorViewportClient* ViewportClient, FKey Key, EInputEvent Event)
{
	if (!ToolsContext || !ViewportClient)
	{
		return false;
	}

	// Only handle input if we have an active tool
	if (!HaveActiveTool())
	{
		return false;
	}

	UpdateEditorViewportState(ViewportClient);

	// Update mouse state based on key events (similar to Epic's implementation)
	if ((Event == IE_Pressed || Event == IE_Released) && Key.IsMouseButton())
	{
		bool bIsPressed = (Event == IE_Pressed);
		bool bIsReleased = (Event == IE_Released);

		if (Key == EKeys::LeftMouseButton)
		{
			EditorMouseState.Mouse.Left.SetStates(bIsPressed, bIsPressed, bIsReleased);
		}
		else if (Key == EKeys::RightMouseButton)
		{
			EditorMouseState.Mouse.Right.SetStates(bIsPressed, bIsPressed, bIsReleased);
		}
		else if (Key == EKeys::MiddleMouseButton)
		{
			EditorMouseState.Mouse.Middle.SetStates(bIsPressed, bIsPressed, bIsReleased);
		}
	}

	if (Event == IE_Pressed || Event == IE_Released || Event == IE_DoubleClick)
	{
		FInputDeviceState InputState = EditorMouseState;
		InputState.InputDevice = EInputDevices::Mouse;

		// Get current mouse position from the viewport, not the viewport client
		FIntPoint MousePos = FIntPoint::ZeroValue;
		if (ViewportClient->Viewport)
		{
			ViewportClient->Viewport->GetMousePos(MousePos);
		}
		InputState.Mouse.Position2D = FVector2D(MousePos.X, MousePos.Y);

		// Calculate world ray for current mouse position
		FViewport* Viewport = ViewportClient->Viewport;
		if (Viewport)
		{
			FSceneViewFamilyContext ViewFamily(FSceneViewFamily::ConstructionValues(
				Viewport,
				ViewportClient->GetScene(),
				ViewportClient->EngineShowFlags));

			FSceneView* SceneView = ViewportClient->CalcSceneView(&ViewFamily);
			if (SceneView)
			{
				FVector Origin, Direction;
				SceneView->DeprojectFVector2D(FVector2D(MousePos.X, MousePos.Y), Origin, Direction);
				InputState.Mouse.WorldRay = FRay(Origin, Direction);
			}
		}

		ApplySlateModifiers(InputState);

		// Handle mouse buttons
		if (Key.IsMouseButton())
		{
			bool bIsPressed = (Event == IE_Pressed);
			bool bIsReleased = (Event == IE_Released);
			bool bIsDoubleClick = (Event == IE_DoubleClick);

			if (Key == EKeys::LeftMouseButton)
			{
				InputState.Mouse.Left.SetStates(bIsPressed, bIsPressed, bIsReleased, bIsDoubleClick);
				// Update persistent state
				EditorMouseState.Mouse.Left.SetStates(bIsPressed, bIsPressed, bIsReleased, bIsDoubleClick);
			}
			else if (Key == EKeys::RightMouseButton)
			{
				InputState.Mouse.Right.SetStates(bIsPressed, bIsPressed, bIsReleased, bIsDoubleClick);
				EditorMouseState.Mouse.Right.SetStates(bIsPressed, bIsPressed, bIsReleased, bIsDoubleClick);
			}
			else if (Key == EKeys::MiddleMouseButton)
			{
				InputState.Mouse.Middle.SetStates(bIsPressed, bIsPressed, bIsReleased, bIsDoubleClick);
				EditorMouseState.Mouse.Middle.SetStates(bIsPressed, bIsPressed, bIsReleased, bIsDoubleClick);
			}

			/*UE_LOG(LogTemp, Log, TEXT("EditorInputKey: %s %s at (%f, %f)"),
				*Key.ToString(),
				Event == IE_Pressed ? TEXT("Pressed") : (Event == IE_Released ? TEXT("Released") : TEXT("DoubleClick")),
				InputState.Mouse.Position2D.X, InputState.Mouse.Position2D.Y);*/

			return ToolsContext->InputRouter->PostInputEvent(InputState);
		}
		else if (Key.IsGamepadKey())
		{
			// Handle gamepad if needed
		}
		else
		{
			// Handle keyboard input
			InputState.InputDevice = EInputDevices::Keyboard;
			InputState.Keyboard.ActiveKey.Button = Key;
			bool bPressed = (Event == IE_Pressed);
			InputState.Keyboard.ActiveKey.SetStates(bPressed, bPressed, !bPressed);
			return ToolsContext->InputRouter->PostInputEvent(InputState);
		}
	}

	return false;
}

bool UToolsFrameworkSubsystem::EditorMouseMove(FEditorViewportClient* ViewportClient, int32 x, int32 y)
{
	if (!ToolsContext || !ViewportClient)
	{
		return false;
	}

	// Only handle input if we have an active tool
	if (!HaveActiveTool())
	{
		return false;
	}

	UpdateEditorViewportState(ViewportClient);

	FInputDeviceState InputState = EditorMouseState;
	InputState.InputDevice = EInputDevices::Mouse;
	InputState.Mouse.Position2D = FVector2D(x, y);

	// Update persistent mouse position
	EditorMouseState.Mouse.Position2D = FVector2D(x, y);

	// Calculate world ray for mouse position
	FViewport* Viewport = ViewportClient->Viewport;
	if (Viewport)
	{
		FSceneViewFamilyContext ViewFamily(FSceneViewFamily::ConstructionValues(
			Viewport,
			ViewportClient->GetScene(),
			ViewportClient->EngineShowFlags));

		FSceneView* SceneView = ViewportClient->CalcSceneView(&ViewFamily);
		if (SceneView)
		{
			FVector Origin, Direction;
			SceneView->DeprojectFVector2D(FVector2D(x, y), Origin, Direction);
			InputState.Mouse.WorldRay = FRay(Origin, Direction);
		}
	}

	ApplySlateModifiers(InputState);

	// Check if we have active mouse capture
	bool bIsTrackingMouse = ToolsContext->InputRouter->HasActiveMouseCapture();
	if (bIsTrackingMouse)
	{
		ToolsContext->InputRouter->PostInputEvent(InputState);
	}
	else
	{
		ToolsContext->InputRouter->PostHoverInputEvent(InputState);
	}

	return bIsTrackingMouse;
}

bool UToolsFrameworkSubsystem::EditorCapturedMouseMove(FEditorViewportClient* ViewportClient, int32 x, int32 y)
{
	if (!ToolsContext || !ViewportClient)
	{
		return false;
	}

	// Only handle input if we have an active tool
	if (!HaveActiveTool())
	{
		return false;
	}

	FVector2D OldPosition = EditorMouseState.Mouse.Position2D;
	EditorMouseState.Mouse.Position2D = FVector2D(x, y);

	if (ToolsContext->InputRouter->HasActiveMouseCapture())
	{
		UpdateEditorViewportState(ViewportClient);

		FInputDeviceState InputState = EditorMouseState;
		InputState.InputDevice = EInputDevices::Mouse;
		InputState.Mouse.Position2D = FVector2D(x, y);

		// Calculate world ray for mouse position
		FViewport* Viewport = ViewportClient->Viewport;
		if (Viewport)
		{
			FSceneViewFamilyContext ViewFamily(FSceneViewFamily::ConstructionValues(
				Viewport,
				ViewportClient->GetScene(),
				ViewportClient->EngineShowFlags));

			FSceneView* SceneView = ViewportClient->CalcSceneView(&ViewFamily);
			if (SceneView)
			{
				FVector Origin, Direction;
				SceneView->DeprojectFVector2D(FVector2D(x, y), Origin, Direction);
				InputState.Mouse.WorldRay = FRay(Origin, Direction);
			}
		}

		ApplySlateModifiers(InputState);

		InputState.Mouse.Delta2D = FVector2D(x, y) - OldPosition;

		/*UE_LOG(LogTemp, Log, TEXT("EditorCapturedMouseMove: pos=(%f, %f), delta=(%f, %f)"),
			InputState.Mouse.Position2D.X, InputState.Mouse.Position2D.Y,
			InputState.Mouse.Delta2D.X, InputState.Mouse.Delta2D.Y);*/

		ToolsContext->InputRouter->PostInputEvent(InputState);
		return true;
	}

	return false;
}

void UToolsFrameworkSubsystem::RenderTools(const FSceneView* View, FViewport* Viewport, FPrimitiveDrawInterface* PDI)
{
	if (!ToolsContext || !ToolsContext->ToolManager || !PDI)
	{
		return;
	}

	// Create render context with valid PDI
	FToolsFrameworkRenderImpl RenderContext(PDI, View, CurrentViewCameraState);

	UE_LOG(LogTemp, VeryVerbose, TEXT("RenderTools: Calling ToolManager->Render with PDI: %p"), PDI);

	// Render tools and gizmos
	ToolsContext->ToolManager->Render(&RenderContext);
	if (ToolsContext->GizmoManager)
	{
		ToolsContext->GizmoManager->Render(&RenderContext);
	}
}

void UToolsFrameworkSubsystem::DrawHUDTools(FCanvas* Canvas, IToolsContextRenderAPI* RenderAPI)
{
	if (!ToolsContext || !ToolsContext->ToolManager || !Canvas || !RenderAPI)
	{
		return;
	}

	UE_LOG(LogTemp, VeryVerbose, TEXT("DrawHUDTools: Calling ToolManager->DrawHUD"));

	// Forward DrawHUD call to active tools
	ToolsContext->ToolManager->DrawHUD(Canvas, RenderAPI);
}

#endif // WITH_EDITOR

void UToolsFrameworkSubsystem::DrawHUDToolsRuntime(AHUD* HUD, UCanvas* Canvas)
{
	// NOTE: Runtime HUD drawing is not currently supported through the standard AHUD system
	// Tools should use Debug Drawing (DrawDebugString, etc.) for runtime HUD text
	// which works in both editor and runtime
	//
	// Canvas HUD drawing only works in the Editor through the EdMode DrawHUD pipeline
}

void UToolsFrameworkSubsystem::InitializeViewportOverlayAPI()
{
	if (!ToolsContext || ViewportWidgetAPI.IsValid())
	{
		return;
	}

	if (!TargetWorld)
	{
		return;
	}

#if WITH_EDITOR
	if (TargetWorld->WorldType == EWorldType::Editor)
	{
		// Editor overlay support is handled via ToolsFrameworkEdMode/Toolkit
		return;
	}
#endif

	UContextObjectStore* ContextStore = ToolsContext->ContextObjectStore;
	if (!ContextStore)
	{
		return;
	}

	UScriptableToolViewportWidgetAPI* NewViewportAPI = NewObject<UScriptableToolViewportWidgetAPI>(this);
	if (!ensure(NewViewportAPI))
	{
		return;
	}

	TWeakObjectPtr<UToolsFrameworkSubsystem> WeakThis(this);
	NewViewportAPI->Initialize(
		[WeakThis](TSharedRef<SWidget> InWidget)
		{
			if (UToolsFrameworkSubsystem* Subsystem = WeakThis.Get())
			{
				Subsystem->AddViewportOverlayWidget(InWidget);
			}
		},
		[WeakThis](TSharedRef<SWidget> InWidget)
		{
			if (UToolsFrameworkSubsystem* Subsystem = WeakThis.Get())
			{
				Subsystem->RemoveViewportOverlayWidget(InWidget);
			}
		});

	if (ContextStore->AddContextObject(NewViewportAPI))
	{
		ViewportWidgetAPI = NewViewportAPI;
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("ToolsFrameworkSubsystem: Failed to register viewport overlay API with context store"));
		NewViewportAPI->Shutdown();
	}
}

void UToolsFrameworkSubsystem::ShutdownViewportOverlayAPI()
{
#if WITH_EDITOR
	if (TargetWorld->WorldType == EWorldType::Editor)
	{
		// Editor overlay support is handled via ToolsFrameworkEdMode/Toolkit
		return;
	}
#endif

	if (!ViewportWidgetAPI.IsValid())
	{
		return;
	}

	UScriptableToolViewportWidgetAPI* ViewportAPI = ViewportWidgetAPI.Get();
	if (ViewportAPI)
	{
		ViewportAPI->Shutdown();

		if (ToolsContext && ToolsContext->ContextObjectStore)
		{
			ToolsContext->ContextObjectStore->RemoveContextObject(ViewportAPI);
		}
	}

	ViewportWidgetAPI.Reset();
}

void UToolsFrameworkSubsystem::AddViewportOverlayWidget(TSharedRef<SWidget> InWidget)
{
#if WITH_EDITOR
	if (TargetWorld && TargetWorld->WorldType == EWorldType::Editor)
	{
		return;
	}
#endif

	if (UGameViewportClient* ViewportClient = GetGameViewportForOverlay())
	{
		ViewportClient->AddViewportWidgetContent(InWidget);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("ToolsFrameworkSubsystem: Unable to add overlay widget - no active GameViewport"));
	}
}

void UToolsFrameworkSubsystem::RemoveViewportOverlayWidget(TSharedRef<SWidget> InWidget)
{
#if WITH_EDITOR
	if (TargetWorld && TargetWorld->WorldType == EWorldType::Editor)
	{
		return;
	}
#endif

	if (UGameViewportClient* ViewportClient = GetGameViewportForOverlay())
	{
		ViewportClient->RemoveViewportWidgetContent(InWidget);
	}
}

UGameViewportClient* UToolsFrameworkSubsystem::GetGameViewportForOverlay() const
{
	if (TargetWorld)
	{
		if (UGameViewportClient* ViewportClient = TargetWorld->GetGameViewport())
		{
			return ViewportClient;
		}
	}

	return (GEngine ? GEngine->GameViewport : nullptr);
}

#if WITH_EDITOR

void UToolsFrameworkSubsystem::ActivateToolsFrameworkEditorMode()
{
	// Only activate in Editor worlds
	if (!TargetWorld || TargetWorld->WorldType != EWorldType::Editor)
	{
		return;
	}

	// Get the Level Editor's mode manager
	FLevelEditorModule& LevelEditorModule = FModuleManager::GetModuleChecked<FLevelEditorModule>("LevelEditor");
	TSharedPtr<ILevelEditor> LevelEditor = LevelEditorModule.GetFirstLevelEditor();
	if (!LevelEditor.IsValid())
	{
		return;
	}

	FEditorModeTools* ModeManager = &LevelEditor->GetEditorModeManager();
	if (!ModeManager)
	{
		return;
	}

	//// Activate our custom mode if it's not already active
	//if (!ModeManager->IsModeActive(UToolsFrameworkEdMode::EM_ToolsFrameworkMode))
	//{
	//	ModeManager->ActivateMode(UToolsFrameworkEdMode::EM_ToolsFrameworkMode);
	//	UE_LOG(ToolsFramework, Log, TEXT("ToolsFramework Editor Mode activated for input bridging"));
	//}
}

void UToolsFrameworkSubsystem::DeactivateToolsFrameworkEditorMode()
{
	// Only deactivate in Editor worlds
	if (!TargetWorld || TargetWorld->WorldType != EWorldType::Editor)
	{
		return;
	}

	// Get the Level Editor's mode manager
	FLevelEditorModule* LevelEditorModule = FModuleManager::GetModulePtr<FLevelEditorModule>("LevelEditor");
	if (!LevelEditorModule)
	{
		return; // Level editor may be shutting down
	}

	TSharedPtr<ILevelEditor> LevelEditor = LevelEditorModule->GetFirstLevelEditor();
	if (!LevelEditor.IsValid())
	{
		return;
	}

	FEditorModeTools* ModeManager = &LevelEditor->GetEditorModeManager();
	if (!ModeManager)
	{
		return;
	}

	//// Deactivate our custom mode if it's active
	//if (ModeManager->IsModeActive(UToolsFrameworkEdMode::EM_ToolsFrameworkMode))
	//{
	//	ModeManager->DeactivateMode(UToolsFrameworkEdMode::EM_ToolsFrameworkMode);
	//	UE_LOG(ToolsFramework, Log, TEXT("ToolsFramework Editor Mode deactivated"));
	//}
}
#endif

bool UToolsFrameworkSubsystem::RegisterTool(FString ToolName, TSubclassOf<UInteractiveToolBuilder> ToolBuilderClass)
{
	if (!ToolsContext || !ToolsContext->ToolManager)
	{
		UE_LOG(LogTemp, Error, TEXT("RegisterTool: ToolsContext or ToolManager is null"));
		return false;
	}

	if (!ToolBuilderClass)
	{
		UE_LOG(LogTemp, Error, TEXT("RegisterTool: ToolBuilderClass is null"));
		return false;
	}

	// Create an instance of the tool builder
	UInteractiveToolBuilder* Builder = NewObject<UInteractiveToolBuilder>(this, ToolBuilderClass);
	if (!Builder)
	{
		UE_LOG(LogTemp, Error, TEXT("RegisterTool: Failed to create tool builder instance"));
		return false;
	}

	// First Unregister and then Register the tool with the manager
	ToolsContext->ToolManager->UnregisterToolType(*ToolName);
	ToolsContext->ToolManager->RegisterToolType(*ToolName, Builder);
	UE_LOG(LogTemp, Warning, TEXT("RegisterTool: Successfully registered tool '%s'"), *ToolName);

	return true;
}

bool UToolsFrameworkSubsystem::RegisterScriptableTool(FString ToolName, TSubclassOf<UScriptableModularBehaviorTool> ToolBlueprint)
{
	if (!ToolsContext || !ToolsContext->ToolManager)
	{
		UE_LOG(LogTemp, Error, TEXT("RegisterScriptableTool: ToolsContext or ToolManager is null"));
		return false;
	}

	if (!ToolBlueprint)
	{
		UE_LOG(LogTemp, Error, TEXT("RegisterScriptableTool: ToolBlueprint is null"));
		return false;
	}

	// TODO: Might want to look into GetNewCustomToolBulderInstance function to respect the blueprint setup. It's in ScriptableToolSet.cpp
	UBaseScriptableToolBuilder* Builder = NewObject<UBaseScriptableToolBuilder>(this);
	Builder->ToolClass = ToolBlueprint;

	// First Unregister and then Register the tool with the manager
	ToolsContext->ToolManager->UnregisterToolType(*ToolName);
	ToolsContext->ToolManager->RegisterToolType(*ToolName, Builder);
	UE_LOG(LogTemp, Log, TEXT("RegisterScriptableTool: Successfully registered scriptable tool '%s'"), *ToolName);

	return true;
}

bool UToolsFrameworkSubsystem::UnregisterTool(FString ToolName)
{
	if (!ToolsContext || !ToolsContext->ToolManager)
	{
		UE_LOG(LogTemp, Error, TEXT("UnregisterTool: ToolsContext or ToolManager is null"));
		return false;
	}

	// Cancel the tool if it's currently active
	if (HaveActiveTool())
	{
		UInteractiveTool* ActiveTool = GetActiveTool();
		if (ActiveTool && ActiveTool->GetClass()->GetName().Contains(ToolName))
		{
			ShutdownActiveTool();
		}
	}

	// Unregister the tool
	ToolsContext->ToolManager->UnregisterToolType(*ToolName);
	UE_LOG(LogTemp, Warning, TEXT("UnregisterTool: Successfully unregistered tool '%s'"), *ToolName);

	return true;
}

TArray<FString> UToolsFrameworkSubsystem::GetRegisteredToolNames()
{
	TArray<FString> ToolNames;

	if (!ToolsContext || !ToolsContext->ToolManager)
	{
		UE_LOG(LogTemp, Error, TEXT("GetRegisteredToolNames: ToolsContext or ToolManager is null"));
		return ToolNames;
	}

	// Get all registered tool types - this might need to be implemented differently
	// depending on the InteractiveToolManager API
	UE_LOG(LogTemp, Warning, TEXT("GetRegisteredToolNames: Function called but InteractiveToolManager doesn't expose registered tool list"));

	return ToolNames;
}

bool UToolsFrameworkSubsystem::IsInEditor() const
{
#if WITH_EDITOR
	if (TargetWorld)
	{
		return TargetWorld->WorldType == EWorldType::Editor;
	}
#endif
	return false;
}

bool UToolsFrameworkSubsystem::CanUndo() const
{
#if WITH_EDITOR
	// Use runtime check: GEditor transactions for strictly Editor worlds, SceneHistory for PIE/Game
	if (IsInEditor())
	{
		return GEditor && GEditor->Trans && GEditor->Trans->CanUndo();
	}
	else
	{
		// PIE, Game, or other runtime worlds - use custom scene history
		return SceneHistory ? SceneHistory->CanUndo() : false;
	}
#else
	// Packaged builds always use scene history
	return SceneHistory ? SceneHistory->CanUndo() : false;
#endif
}

bool UToolsFrameworkSubsystem::CanRedo() const
{
#if WITH_EDITOR
	// Use runtime check: GEditor transactions for strictly Editor worlds, SceneHistory for PIE/Game
	if (IsInEditor())
	{
		return GEditor && GEditor->Trans && GEditor->Trans->CanRedo();
	}
	else
	{
		// PIE, Game, or other runtime worlds - use custom scene history
		return SceneHistory ? SceneHistory->CanRedo() : false;
	}
#else
	// Packaged builds always use scene history
	return SceneHistory ? SceneHistory->CanRedo() : false;
#endif
}

void UToolsFrameworkSubsystem::Undo()
{
#if WITH_EDITOR
	if (IsInEditor())
	{
		GEditor->UndoTransaction();
	}
	else
	{
		if (SceneHistory)
		{
			SceneHistory->Undo();
			UE_LOG(LogTemp, Log, TEXT("[Scene History] Performed Undo"));
		}
	}
#else
	if (SceneHistory)
	{
		SceneHistory->Undo();
		UE_LOG(LogTemp, Log, TEXT("[Scene History] Performed Undo"));
	}
#endif
}

void UToolsFrameworkSubsystem::Redo()
{
#if WITH_EDITOR
	if (IsInEditor())
	{
		GEditor->RedoTransaction();
	}
	else
	{
		if (SceneHistory)
		{
			SceneHistory->Redo();
			UE_LOG(LogTemp, Log, TEXT("[Scene History] Performed Redo"));
		}
	}
#else
	if (SceneHistory)
	{
		SceneHistory->Redo();
		UE_LOG(LogTemp, Log, TEXT("[Scene History] Performed Redo"));
	}
#endif
}

void UToolsFrameworkSubsystem::ClearHistory()
{
	if (SceneHistory)
	{
		SceneHistory->ClearHistory();
		UE_LOG(LogTemp, Log, TEXT("[Scene History] Cleared transaction history"));
	}
}

FText UToolsFrameworkSubsystem::GetUndoDescription() const
{
	if (SceneHistory)
	{
		return SceneHistory->GetUndoDescription();
	}
	return FText::GetEmpty();
}

FText UToolsFrameworkSubsystem::GetRedoDescription() const
{
	if (SceneHistory)
	{
		return SceneHistory->GetRedoDescription();
	}
	return FText::GetEmpty();
}

void UToolsFrameworkSubsystem::BeginUndoTransaction(FText TransactionName)
{
	if (ToolsContext && ToolsContext->ToolManager)
	{
		ToolsContext->ToolManager->BeginUndoTransaction(TransactionName);
	}
}

void UToolsFrameworkSubsystem::AppendChangeBP(UObject* TargetObject, TSubclassOf<UBlueprintableToolCommandChange> Change, const FText& Description)
{
	if (ToolsContext && ToolsContext->ToolManager && Change)
	{
		// we need to ensure that the lifetime of this object is not tied to the subsystem, instead it's strictly tied to number of references.
		auto BpChange = NewObject<UBlueprintableToolCommandChange>(GetTransientPackage(), Change);
		auto BpChangeUnique = MakeUnique<FAdapterToolCommandChange>(BpChange);

		ToolsContext->ToolManager->GetContextTransactionsAPI()->AppendChange(TargetObject, MoveTemp(BpChangeUnique), Description);
	}
}

void UToolsFrameworkSubsystem::EndUndoTransaction()
{
	if (ToolsContext && ToolsContext->ToolManager)
	{
		ToolsContext->ToolManager->EndUndoTransaction();
	}
}

void UToolsFrameworkSubsystem::OnSceneHistoryStateChange()
{
	// Called when history state changes - can be used to update UI, etc.
	UE_LOG(LogTemp, Log, TEXT("[Scene History] History state changed"));
}