// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "ToolsFrameworkSubsystem.h"
#include "InteractiveToolManager.h"
#include "TurboTwinToolsFrameworkSubsystem.generated.h"


class FActorSceneSelectionChange;
class UTwinInteractionTool;
class UPostProcessComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UMeshComponent;

/** Saved per-mesh slot materials, restored when a twin is deselected. */
USTRUCT()
struct FSelectionMeshMaterials
{
	GENERATED_BODY()

	TWeakObjectPtr<UMeshComponent> MeshComp;

	UPROPERTY()
	TArray<TObjectPtr<UMaterialInterface>> OriginalMaterials;
};

/** All swap state for one selected actor. */
USTRUCT()
struct FSelectionMaterialState
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> SwapMID;

	UPROPERTY()
	TArray<FSelectionMeshMaterials> SavedSlots;
};

/**
 * 
 */
UCLASS()
class TURBOTWIN_API UTurboTwinToolsFrameworkSubsystem : public UToolsFrameworkSubsystem
{
	GENERATED_BODY()
	
public:	
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	// Create only for supported worlds (Game/PIE and Editor, but not Preview/UI worlds)
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	// Restrict world types this subsystem supports
	virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;

	void BeginSelectionChange();
	void EndSelectionChange();

	//UFUNCTION(BlueprintCallable, Category = "TurboTwinToolsFrameworkSubsystem")
	//AActor* FindNearestHitObject(FVector RayOrigin, FVector RayDirection, FVector& WorldHitPoint, float& HitDistance, int& NearestTriangle, FVector& TriBaryCoords, float MaxDistance = 0);

	//UFUNCTION(BlueprintCallable, Category = "TurboTwinToolsFrameworkSubsystem")
	//bool IntersectRay(AActor* SourceActor, FVector RayOrigin, FVector RayDirection, FVector& WorldHitPoint, float& HitDistance, int& NearestTriangle, FVector& TriBaryCoords, float MaxDistance);

	// All Selected Scene Objects
	UFUNCTION(BlueprintCallable, Category = "TurboTwinToolsFrameworkSubsystem")
	TArray<AActor*> GetSelection() const { return SelectedSceneObjects; }

	UFUNCTION(BlueprintCallable, Category = "TurboTwinToolsFrameworkSubsystem")
	void ClearSelection();
	
	// Clears all highlight materials from scene objects without modifying selection and making it a transaction
	// NOTE: Only to be used in tool shudown or similar scenarios
	UFUNCTION()
	void ClearAllHighlight();

	// Restores all highlight materials for currently selected scene objects
	// NOTE: Only to be used in tool setup to restore highlights after tool restart
	UFUNCTION()
	void RestoreAllHighlight();

	/** Start the main interaction tool. Called when Spacetime session is established. */
	void StartMainTool();

	/** Shutdown the active tool and clear selection. Called when Spacetime session ends. */
	void ShutdownMainToolOnSessionEnd();

	UFUNCTION(BlueprintCallable, Category = "TurboTwinToolsFrameworkSubsystem")
	void SetSelected(AActor* SceneObject, bool bDeselect = false, bool bDeselectOthers = true);
	
	UFUNCTION(BlueprintCallable, Category = "URuntimeMeshSceneSubsystem")
	void ToggleSelected(AActor* SceneObject);

	UFUNCTION(BlueprintCallable, Category = "TurboTwinToolsFrameworkSubsystem")
	void SetSelection(const TArray<AActor*>& SceneObjects);

	// Context-based tool switching API
	UFUNCTION(BlueprintCallable, Category = "TurboTwinToolsFrameworkSubsystem")
	UInteractiveTool* BeginContextualTool(FString ToolName);

	UFUNCTION(BlueprintCallable, Category = "TurboTwinToolsFrameworkSubsystem")
	void EndContextualTool(EToolShutdownType ShutdownTypeIn);

	/** True while a tool other than the main interaction tool is active. The main tool runs for
	 *  the whole session, so HaveActiveTool() alone cannot say whether Escape would cancel a tool. */
	bool HasCancellableTool();

	// Tool registration and auto-start
	UFUNCTION(BlueprintCallable, Category = "TurboTwinToolsFrameworkSubsystem")
	void RegisterAndStartMainTool(TSubclassOf<UInteractiveToolBuilder> ToolBuilderClass, FString ToolName);

	UFUNCTION(BlueprintCallable, Category = "TurboTwinToolsFrameworkSubsystem")
	void RegisterAndStartMainToolScriptable(TSubclassOf<UScriptableModularBehaviorTool> ToolClass, FString ToolName);

	DECLARE_MULTICAST_DELEGATE_OneParam(FActorSceneSelectionChangedEvent, UTurboTwinToolsFrameworkSubsystem*);
	FActorSceneSelectionChangedEvent OnSelectionModified;

	/** Set the selection post-process outline color (used by PP_SelectionOutline material). */
	UFUNCTION(BlueprintCallable, Category = "TurboTwinToolsFrameworkSubsystem")
	void SetSelectionOutlineColor(const FLinearColor& Color);

	/**
	 * Push twin-highlight visual parameters to the global highlight post-process
	 * material. Called by UTwinHighlightSubsystem each tick — last writer wins on
	 * color/intensity when multiple highlights are active simultaneously. No-op
	 * if TwinHighlightPostProcessMaterial is unset in project settings.
	 */
	void SetTwinHighlightParams(const FLinearColor& Color, float Intensity, float Opacity, float FresnelPower);

	/** Weights the outline and highlight blendables 1 while anything is selected or highlighted, 0 otherwise. */
	void UpdatePostProcessWeights();

protected:
	void SetSelectionInternal(const TArray<AActor*>& SceneObjects);

//#if WITH_EDITOR
//private:
//	FDelegateHandle OnMapOpenedHandle;
//	void OnEditorMapLoaded(const FString& Filename, bool bAsTemplate);
//#endif

private:

	TUniquePtr<FActorSceneSelectionChange> ActiveSelectionChange;

	UPROPERTY()
	TArray<AActor*> SelectedSceneObjects;

	void ClearHighlightMaterial(AActor* SceneObject);
	void HighlightMaterial(AActor* SceneObject);
	void SetCustomDepthOnMeshes(AActor* SceneObject, bool bEnable);
	void EnsurePostProcessSetup();

	/** Slot-swap the configured SelectionMaterial onto the actor's visual model meshes. No-op if SelectionMaterial is unset. */
	void ApplySelectionMaterial(AActor* SceneObject);

	/** Restore originals captured by ApplySelectionMaterial. No-op if no state recorded. */
	void RestoreSelectionMaterial(AActor* SceneObject);

	UPROPERTY()
	TObjectPtr<UPostProcessComponent> SelectionPPComponent;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> SelectionPPMaterial;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> SelectionPPMaterialMID;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> HighlightPPMaterial;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> HighlightPPMaterialMID;

	/** Cached selection-material base, lazy-loaded from settings on first selection swap. */
	UPROPERTY()
	TObjectPtr<UMaterialInterface> SelectionSwapBaseMaterial;

	/** Per-actor saved materials for restoring on deselect. */
	UPROPERTY()
	TMap<TObjectPtr<AActor>, FSelectionMaterialState> SelectionMaterialStates;

	// Tool switching state
	FString MainToolName = "TwinInteractionTool";
	FString PreviousToolName;
	bool bInContextualTool = false;

	friend class FActorSceneSelectionChange;
	//friend class FEdModeAwareToolActivationChange; TODO: Something to revisit later
};

/**
 * FActorSelectionChange represents an reversible change to a UActorSelectionSet
 */
class TURBOTWIN_API FActorSceneSelectionChange : public FToolCommandChange
{
public:
	TArray<AActor*> OldSelection;
	TArray<AActor*> NewSelection;

	virtual void Apply(UObject* Object) override;
	virtual void Revert(UObject* Object) override;
	virtual bool HasExpired(UObject* Object) const override;
	
	virtual FString ToString() const override { return TEXT("FActorSceneSelectionChange"); }
};

// TODO: Something to revisit later
//class FEdModeAwareToolActivationChange : public FActivateToolChange
//{
//public:
//	
//	FEdModeAwareToolActivationChange(EToolSide SideIn, FString ToolTypeIn)
//		: FActivateToolChange(SideIn, ToolTypeIn) {
//	}
//	FEdModeAwareToolActivationChange(EToolSide SideIn, FString ToolTypeIn, EToolShutdownType ShutdownTypeIn)
//		: FActivateToolChange(SideIn, ToolTypeIn, ShutdownTypeIn) {
//	}
//
//	virtual bool HasExpired(UObject* Object) const override;
//};
