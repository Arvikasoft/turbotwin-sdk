// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "ScriptableToolBuilder.h"
#include "BaseTools/ScriptableModularBehaviorTool.h"
#include "InteractiveToolsContext.h"
#include "ToolsFrameworkSubsystem.generated.h"

class UInteractiveToolsContext;
class UInteractiveToolManager;
class UInputRouter;
class FToolsFrameworkQueries;
class FToolsFrameworkTransactions;
class USceneHistoryManager;
class UScriptableToolViewportWidgetAPI;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(
	FOnToolShutdownEvent,
	UInteractiveTool*, Tool,
	EToolShutdownType, ShutdownType);


/**
 * NOTE: this subystem is now Abstract and will not be instantiated.
 * This is required to keep the ToolsFramework from having project dependency.
 * The subsystem that we are deriving from this class will be used in the project.
 */
UCLASS(Abstract)
class TOOLSFRAMEWORK_API UToolsFrameworkSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:

	// Get the subsystem for a specific world (proper per-world access)
	static UToolsFrameworkSubsystem* GetForWorld(const UWorld* World);
	static UToolsFrameworkSubsystem* GetForWorld(const UObject* WorldContext);

	//
	// UTickableWorldSubsystem overrides
	//
public:
	// Create only for supported worlds (Game/PIE and Editor, but not Preview/UI worlds)
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;

	// Enable ticking in the editor when created for the Editor world
	virtual bool IsTickableInEditor() const override { return true; }

	// Restrict world types this subsystem supports
	virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override
	{
		RETURN_QUICK_DECLARE_CYCLE_STAT(UToolsFrameworkSubsystem, STATGROUP_Tickables);
	}

	//
	// Functions to setup/shutdown/operate the RuntimeToolsFramework
	//
public:
	void InitializeToolsContext(UWorld* TargetWorld);
	virtual void ShutdownToolsContext();


	//
	// Access to various data structures created/tracked by the Subsystem
	//

	IToolsContextTransactionsAPI* GetTransactionsAPI();

	UFUNCTION(BlueprintCallable, Category = "Scene History")
	USceneHistoryManager* GetSceneHistory() { return SceneHistory; }

	// Check if we're running in the editor context
	bool IsInEditor() const;

	/** @return true if the subsystem is in the process of shutting down */
	bool IsShuttingDown() const { return bIsShuttingDown; }

	/** Settings objects of the active tool, for UI that edits tool settings. */
	TArray<UObject*> GetActiveToolPropertySets();

	// ----- Tools (Blueprint API; all on the mouse tool side) -----

	/** Starts the registered tool with this name. @return the new tool, or null if it could not start. */
	UFUNCTION(BlueprintCallable, Category = "Tools Framework")
	UInteractiveTool* BeginToolByName(FString Name);

	UFUNCTION(BlueprintCallable, Category = "Tools Framework")
	bool CanActivateToolByName(FString Name);

	UFUNCTION(BlueprintCallable, Category = "Tools Framework")
	UInteractiveTool* GetActiveTool();

	UFUNCTION(BlueprintCallable, Category = "Tools Framework")
	bool HaveActiveTool();

	/** @return true when the active tool ends with Accept/Cancel instead of a plain Completed. */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Tools Framework")
	bool IsActiveToolAcceptCancelType();

	UFUNCTION(BlueprintCallable, Category = "Tools Framework")
	bool AcceptActiveTool();

	UFUNCTION(BlueprintCallable, Category = "Tools Framework")
	bool CanAcceptActiveTool();

	UE_DEPRECATED(5.6, "Use ShutdownActiveTool(EToolShutdownType) instead")
		UFUNCTION(BlueprintCallable, meta = (DeprecatedFunction, DeprecationMessage = "Use ShutdownActiveTool with EToolShutdownType parameter instead"), Category = "Tools Framework")
	bool CancelOrCompleteActiveTool();

	UFUNCTION(BlueprintCallable, Category = "Tools Framework")
	bool ShutdownActiveTool(EToolShutdownType ShutdownTypeIn = EToolShutdownType::Completed);

	// Blueprint-callable tool registration functions
	UFUNCTION(BlueprintCallable, Category = "Tools Framework")
	bool RegisterTool(FString ToolName, TSubclassOf<UInteractiveToolBuilder> ToolBuilderClass);

	UFUNCTION(BlueprintCallable, Category = "Tools Framework")
	bool RegisterScriptableTool(FString ToolName, TSubclassOf<UScriptableModularBehaviorTool> ToolBlueprint);

	UFUNCTION(BlueprintCallable, Category = "Tools Framework")
	bool UnregisterTool(FString ToolName);

	UFUNCTION(BlueprintCallable, Category = "Tools Framework")
	TArray<FString> GetRegisteredToolNames();

	UPROPERTY(BlueprintAssignable, Category = "Tools Framework")
	FOnToolShutdownEvent OnToolShutdown;

	// ----- Gizmo space: world or local -----

	UFUNCTION(BlueprintCallable, Category = "Tools Framework")
	bool IsWorldCoordinateSystem() { return CurrentCoordinateSystem == EToolContextCoordinateSystem::World; }

	/** Toggles between world and local. */
	UFUNCTION(BlueprintCallable, Category = "Tools Framework")
	void CycleCurrentCoordinateSystem();

	// C++ only: Blueprint cannot take EToolContextCoordinateSystem (not a uint8 enum).
	EToolContextCoordinateSystem GetCurrentCoordinateSystem() const { return CurrentCoordinateSystem; }
	void SetCurrentCoordinateSystem(EToolContextCoordinateSystem CoordSystem);

	UPROPERTY()
	EToolContextCoordinateSystem CurrentCoordinateSystem = EToolContextCoordinateSystem::World;

	//
	// Undo/Redo Blueprint API
	//

	UFUNCTION(BlueprintCallable, Category = "Scene History")
	bool CanUndo() const;

	UFUNCTION(BlueprintCallable, Category = "Scene History")
	bool CanRedo() const;

	UFUNCTION(BlueprintCallable, Category = "Scene History")
	void Undo();

	UFUNCTION(BlueprintCallable, Category = "Scene History")
	void Redo();

	UFUNCTION(BlueprintCallable, Category = "Scene History")
	void ClearHistory();

	UFUNCTION(BlueprintCallable, Category = "Scene History")
	FText GetUndoDescription() const;

	UFUNCTION(BlueprintCallable, Category = "Scene History")
	FText GetRedoDescription() const;

	UFUNCTION(BlueprintCallable, Category = "Transactions")
	void BeginUndoTransaction(FText TransactionName);

	UFUNCTION(BlueprintCallable, Category = "Transactions")
	void AppendChangeBP(UObject* TargetObject, TSubclassOf<UBlueprintableToolCommandChange> Change, const FText& Description);

	UFUNCTION(BlueprintCallable, Category = "Transactions")
	void EndUndoTransaction();

	//
	// mouse state queries/functions
	//

public:
	UFUNCTION(BlueprintCallable, Category = "Tools Framework")
	bool IsCapturingMouse() const;

#if WITH_EDITOR
	// Editor input integration
	bool EditorInputKey(class FEditorViewportClient* ViewportClient, FKey Key, EInputEvent Event);
	bool EditorMouseMove(class FEditorViewportClient* ViewportClient, int32 x, int32 y);
	bool EditorCapturedMouseMove(class FEditorViewportClient* ViewportClient, int32 x, int32 y);
	void UpdateEditorViewportState(class FEditorViewportClient* ViewportClient);

	// Editor rendering integration
	void RenderTools(const class FSceneView* View, class FViewport* Viewport, class FPrimitiveDrawInterface* PDI);

	// Editor HUD rendering integration
	void DrawHUDTools(class FCanvas* Canvas, class IToolsContextRenderAPI* RenderAPI);

	// Editor Mode management for input bridging
	void ActivateToolsFrameworkEditorMode();
	void DeactivateToolsFrameworkEditorMode();
#endif

	// Runtime HUD drawing (called from HUD PostRender)
	UFUNCTION()
	void DrawHUDToolsRuntime(AHUD* HUD, UCanvas* Canvas);

	// Get the ToolManager for direct access (used by AToolsFrameworkHUD)
	UInteractiveToolManager* GetToolManager() const { return ToolsContext ? ToolsContext->ToolManager : nullptr; }

protected:
	void OnLeftMouseDown();
	void OnLeftMouseUp();

	// Runtime input handling without ContextActor
	void TickRuntimeDirectInput(float DeltaTime);
	void BindRuntimeInputs();
	void UnbindRuntimeInputs();

	// Runtime input callbacks
	UFUNCTION()
	void OnRuntimeLeftMouseDown();

	UFUNCTION()
	void OnRuntimeLeftMouseUp();


	UFUNCTION()
	void OnRuntimeLeftMouseDoubleClick();

	UFUNCTION()
	void OnRuntimeRightMouseDown();

	UFUNCTION()
	void OnRuntimeRightMouseUp();

	UFUNCTION()
	void OnRuntimeRightMouseDoubleClick();

	UFUNCTION()
	void OnRuntimeMiddleMouseDown();

	UFUNCTION()
	void OnRuntimeMiddleMouseUp();

	// Generic keyboard input callbacks for runtime
	UFUNCTION()
	void OnRuntimeKeyPressed(FKey Key);

	UFUNCTION()
	void OnRuntimeKeyReleased(FKey Key);

	void PostRuntimeKeyboardEvent(FKey Key, bool bPressed);

public:
#if WITH_EDITOR
	// Make EditorViewCameraState accessible
	FViewCameraState GetEditorViewCameraState() const { return EditorViewCameraState; }
#endif

public:
	/** The tools framework instance this subsystem drives for its world. */
	UPROPERTY()
	UInteractiveToolsContext* ToolsContext;

	/** Runtime undo/redo; editor worlds use the editor's own transactions instead. */
	UPROPERTY()
	USceneHistoryManager* SceneHistory;

	UPROPERTY()
	UWorld* TargetWorld;


protected:
	void InitializeViewportOverlayAPI();
	void ShutdownViewportOverlayAPI();
	void AddViewportOverlayWidget(TSharedRef<SWidget> InWidget);
	void RemoveViewportOverlayWidget(TSharedRef<SWidget> InWidget);
	UGameViewportClient* GetGameViewportForOverlay() const;

	TWeakObjectPtr<UScriptableToolViewportWidgetAPI> ViewportWidgetAPI;

	TSharedPtr<FToolsFrameworkQueries> ContextQueriesAPI;
	TSharedPtr<FToolsFrameworkTransactions> ContextTransactionsAPI;

	void OnToolStarted(UInteractiveToolManager* Manager, UInteractiveTool* Tool);
	void OnToolEnded(UInteractiveToolManager* Manager, UInteractiveTool* Tool);
	void OnSceneHistoryStateChange();

	/** Flags (via ensure) a runtime transaction left open after a tool ends. */
	void InternalConsistencyChecks();

	/** Set while tearing down, so tool shutdown records no undo steps that would outlive their objects. */
	bool bIsShuttingDown = false;

	// ----- Runtime input/camera, refreshed each tick while a tool is active -----

	/** Button state to post next; press/release flags are cleared after each post. */
	FInputDeviceState CurrentMouseState;
	bool bPendingMouseStateChange = false;
	FVector2D PrevMousePosition = FVector2D::ZeroVector;
	FViewCameraState CurrentViewCameraState;

#if WITH_EDITOR
	// Editor-specific state
	FInputDeviceState EditorMouseState;
	FViewCameraState EditorViewCameraState;
	class FEditorViewportClient* LastEditorViewportClient = nullptr;
#endif

	// Runtime input component for handling mouse/keyboard input when no ContextActor
	UPROPERTY()
	class UInputComponent* RuntimeInputComponent = nullptr;

};
