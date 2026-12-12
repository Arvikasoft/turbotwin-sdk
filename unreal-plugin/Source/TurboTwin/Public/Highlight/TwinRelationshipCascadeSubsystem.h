// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "ProjectSettings/TurboTwinSettings.h"
#include "ModuleBindings/Types/TTcRelationshipCascadeRuleType.g.h"
#include "ModuleBindings/TTcSpacetimeDBClient.g.h"
#include "TwinRelationshipCascadeSubsystem.generated.h"

class UTwinHighlightSubsystem;
class UTurboTwinToolsFrameworkSubsystem;
class ATwinActor;

/**
 * @brief Runtime cascade rule, marshalled from the Spacetime
 * relationship_cascade_rule table. Replaces the former ini-backed
 * FRelationshipCascadeRule struct that lived in TurboTwinSettings.h.
 */
USTRUCT()
struct FCascadeRule
{
	GENERATED_BODY()

	FString RelationshipName;

	/** Optional DTMI filter. Empty = global (matches any twin). */
	FString TriggerDtmi;

	ERelationshipTargetingType Direction = ERelationshipTargetingType::Outgoing;

	TArray<ECascadeTrigger> Triggers;

	ECascadeEffect Effect = ECascadeEffect::Transparent;

	float Opacity = 0.15f;
	bool bUseOverrideOpacity = false;

	FLinearColor OverrideColor = FLinearColor::White;
	bool bUseOverrideColor = false;

	int32 MaxDepth = 0;

	/**
	 * The rule's only target is the trigger twin itself (wire direction SelfOnly).
	 * No relationship is followed: RelationshipName is empty and Direction and
	 * MaxDepth are unused.
	 */
	bool bSelfOnly = false;
};

/** @brief Per-mesh snapshot of original slot materials, used to restore after a swap-based effect. */
USTRUCT()
struct FCachedMeshMaterials
{
	GENERATED_BODY()

	/** Mesh component whose slots were swapped. */
	TWeakObjectPtr<UMeshComponent> MeshComp;

	/** Original material pointer for each slot, indexed by slot number at swap time. */
	UPROPERTY()
	TArray<TObjectPtr<UMaterialInterface>> OriginalMaterials;
};

/**
 * @brief Ref-counted slot-swap override for a single target twin.
 *
 * Both Transparent and Wireframe drive their visual through a per-slot material
 * swap on the target's visual model meshes. When multiple triggers (overlapping
 * highlights, a selection, or a SetTransparency command) want the same target
 * swapped at once, they share ONE of these entries: the true pre-swap materials
 * are snapshotted exactly once (when RefCount goes 0->1) and restored exactly
 * once (when it returns to 0). This is what prevents the inverted/orphaned state
 * that arose when each trigger snapshotted the already-swapped material.
 */
USTRUCT()
struct FSlotSwapTargetState
{
	GENERATED_BODY()

	/** Number of active triggers currently requesting a swap on this twin. */
	int32 RefCount = 0;

	/** True per-mesh original materials captured at RefCount 0->1; restored at 1->0. */
	UPROPERTY()
	TArray<FCachedMeshMaterials> OriginalMaterials;

	/** Currently applied swap MID (last writer wins on the visible result); kept alive for GC. */
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> ActiveSwapMID;

	/** What point cloud components draw while a Transparent swap is active (they cannot draw
	 *  ActiveSwapMID); null for other swaps, which leave clouds as they are. */
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> ActivePointCloudMID;
};

/**
 * The slot swap behind the Transparent and Wireframe cascades and the SetTransparency command, as free
 * functions so tests can drive them without a twin in a scene.
 */
namespace TwinSlotSwap
{
	/** Swap every material slot of @p MeshComp to @p SwapMID. */
	TURBOTWIN_API void SwapAllSlotsToMID(UMeshComponent* MeshComp, UMaterialInstanceDynamic* SwapMID);

	/** The material @p MeshComp draws during @p State's swap: ActivePointCloudMID for a point cloud. */
	TURBOTWIN_API UMaterialInstanceDynamic* SwapMIDFor(const UMeshComponent* MeshComp, const FSlotSwapTargetState& State);

	/** Swap an already snapshotted @p MeshComp to its material for @p State; false when it has none it can draw. */
	TURBOTWIN_API bool ApplySwap(UMeshComponent* MeshComp, const FSlotSwapTargetState& State);

	/**
	 * Snapshot @p MeshComp into @p State, then swap it. False, with nothing changed, for a component
	 * without slots or with no material it can draw for this swap (a point cloud under Wireframe).
	 */
	TURBOTWIN_API bool SnapshotAndSwap(UMeshComponent* MeshComp, FSlotSwapTargetState& State);

	/** Put every snapshotted component back exactly as it was. */
	TURBOTWIN_API void RestoreSlotSwapState(const FSlotSwapTargetState& State);

	/** Drop dead entries and swap the components of @p Meshes that @p State does not hold yet. */
	TURBOTWIN_API void RefreshSwap(FSlotSwapTargetState& State, const TArray<UMeshComponent*>& Meshes);

	/**
	 * The point cloud material for a swap: an instance of @p FadeMaterial with @p SwapMID's Opacity
	 * when @p SwapMID is a Transparent swap (its parent is @p TransparentBase), else null.
	 */
	TURBOTWIN_API UMaterialInstanceDynamic* MakePointCloudFadeMID(const UMaterialInstanceDynamic* SwapMID,
		const UMaterialInterface* TransparentBase, UMaterialInterface* FadeMaterial, UObject* Outer);
}

/**
 * @brief Ref-counted hide override for a single target twin.
 *
 * Same reference-counting contract as FSlotSwapTargetState: the original
 * visibility is captured at RefCount 0->1 and restored at 1->0, so overlapping
 * Hide cascades on one twin no longer invert each other.
 */
USTRUCT()
struct FHideTargetState
{
	GENERATED_BODY()

	/** Number of active triggers currently hiding this twin. */
	int32 RefCount = 0;

	/** Original visibility captured at RefCount 0->1. */
	bool bWasVisible = true;

	/** The visual model actor that was hidden. */
	TWeakObjectPtr<AActor> VisualModelActor;
};

/**
 * @brief Tracking for a single cascaded visual effect applied to a related twin.
 *
 * Shared-state effects (Transparent, Wireframe, Hide) no longer own their
 * snapshot here: that lives in the ref-counted FSlotSwapTargetState /
 * FHideTargetState stores keyed by twin id. This struct only records which
 * target + effect type so a clear knows which shared entry to release. The
 * Highlight effect is the exception: it owns a per-target highlight handle.
 */
USTRUCT()
struct FCascadedEffect
{
	GENERATED_BODY()

	/** The twin this effect is applied to (used to release the shared target state on clear). */
	FString TwinId;

	/** What type of effect was applied. */
	ECascadeEffect EffectType = ECascadeEffect::Transparent;

	/** For Highlight effect only: handle from UTwinHighlightSubsystem. */
	int32 HighlightHandle = -1;
};

/** @brief A group of cascaded effects triggered by a single source (highlight or selection). */
USTRUCT()
struct FCascadeGroup
{
	GENERATED_BODY()

	/** UPROPERTY so GC reaches the TObjectPtr-typed material refs nested inside each effect. */
	UPROPERTY()
	TArray<FCascadedEffect> Effects;
};

/**
 * @brief World subsystem that cascades visual effects to related twins
 * when a twin is highlighted or selected.
 *
 * Rules are loaded from the Spacetime core module's relationship_cascade_rule
 * table at session-ready time and kept in sync via OnInsert/OnUpdate/OnDelete
 * table event callbacks.
 *
 * For Highlight triggers: listens to UTwinHighlightSubsystem delegates.
 * For Select triggers: listens to UTurboTwinToolsFrameworkSubsystem::OnSelectionModified.
 */
UCLASS()
class TURBOTWIN_API UTwinRelationshipCascadeSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	// --- Command-driven transparency (player SetTransparency command) ---

	/**
	 * Fade a single twin to a given opacity for an optional duration, independent
	 * of relationship cascade rules. Driven by the SetTransparency player command.
	 * Reuses the same material slot-swap as the Transparent cascade effect.
	 *
	 * A second call on an already-faded twin re-applies cleanly at the new opacity.
	 * @param TwinId Twin to fade.
	 * @param Opacity Target opacity, clamped to 0.0..1.0 (0 = fully transparent).
	 * @param DurationSeconds Auto-revert after this long; <= 0 = stays until ClearCommandTransparency.
	 */
	void SetCommandTransparency(const FString& TwinId, float Opacity, float DurationSeconds);

	/** Restore a twin faded via SetCommandTransparency to its original materials. */
	void ClearCommandTransparency(const FString& TwinId);

	/**
	 * Whether a Wireframe cascade material draws on a Nanite mesh as authored: its base
	 * material leaves the Wireframe flag off (Nanite ignores it) and its blend mode is
	 * opaque or masked (Nanite drops a translucent one to the coarse fallback mesh). A
	 * null material does not. A Nanite target falls back to the Highlight effect only
	 * when this is false, so a Nanite-safe material, like a grid, keeps its look.
	 */
	static bool WireframeMaterialRendersOnNanite(const UMaterialInterface* Material);

private:
	// --- Trigger Handlers ---

	void OnHighlightCreated(int32 Handle, const FString& TwinId);
	void OnHighlightCleared(int32 Handle, const FString& TwinId);
	void OnSelectionModified(UTurboTwinToolsFrameworkSubsystem* ToolsSub);

	// --- Spacetime Table Subscription ---

	/** Called when TurboTwin session is ready — loads initial rules and binds table events. */
	UFUNCTION()
	void HandleSessionReady(const FString& ConnectionName);

	/** Table event handlers for live rule updates. */
	UFUNCTION()
	void HandleCascadeRuleInsert(const FTTcEventContext& Context, const FTTcRelationshipCascadeRuleType& NewRow);

	UFUNCTION()
	void HandleCascadeRuleUpdate(const FTTcEventContext& Context, const FTTcRelationshipCascadeRuleType& OldRow, const FTTcRelationshipCascadeRuleType& NewRow);

	UFUNCTION()
	void HandleCascadeRuleDelete(const FTTcEventContext& Context, const FTTcRelationshipCascadeRuleType& DeletedRow);

	/** Rebuild ActiveRules by iterating the Spacetime table cache. */
	void RebuildActiveRules();

	/** Marshal a generated Spacetime row type into our internal FCascadeRule. */
	static FCascadeRule MarshalCascadeRule(const FTTcRelationshipCascadeRuleType& Row);

	// --- Core Logic ---

	/**
	 * Evaluate all cascade rules for a trigger twin and apply matching effects.
	 * @param TriggerTwinId The twin that was highlighted or selected
	 * @param ActiveTrigger The trigger type to match against rule Triggers arrays
	 * @return A cascade group with all applied effects (empty if no rules matched)
	 */
	FCascadeGroup EvaluateCascadeRules(const FString& TriggerTwinId, ECascadeTrigger ActiveTrigger);

	/**
	 * Breadth-first traversal of relationships from StartTwinId, collecting
	 * target twin IDs (StartTwinId itself is never a target). Uses a visited set
	 * for loop detection — DTDL relationships can form cycles. Depth: MaxDepth 0
	 * = direct neighbours only, N = N + 1 hops, -1 = unlimited. CurrentDepth is
	 * the depth StartTwinId sits at (0 from EvaluateCascadeRules).
	 */
	void TraverseRelationships(
		const FString& StartTwinId,
		const FCascadeRule& Rule,
		TSet<FString>& Visited,
		int32 CurrentDepth,
		TArray<FString>& OutTargetTwinIds);

	// --- Effect Application ---

	FCascadedEffect ApplyTransparentEffect(const FString& TwinId, const FCascadeRule& Rule);
	FCascadedEffect ApplyHighlightEffect(const FString& TwinId, const FLinearColor& Color);
	FCascadedEffect ApplyHideEffect(const FString& TwinId);
	FCascadedEffect ApplyWireframeEffect(const FString& TwinId, const FCascadeRule& Rule);

	// --- Effect Cleanup ---

	void ClearCascadeGroup(FCascadeGroup& Group);
	void ClearCascadedEffect(FCascadedEffect& Effect);

	// --- Ref-counted shared target state ---
	//
	// Transparent, Wireframe and Hide all mutate state that is shared per target
	// twin (its material slots / its visibility). These helpers reference-count
	// that state so the true original is snapshotted once and restored once,
	// regardless of how many overlapping triggers request the effect.

	/**
	 * Acquire (or bump) the slot-swap override on a twin, applying SwapMID to every
	 * material slot of its visual model meshes.
	 * @return true if the twin now carries a swap (newly applied or already active),
	 *         false if it has no meshes/slots to swap (caller treats as a no-op).
	 */
	bool AcquireSlotSwap(const FString& TwinId, UMaterialInstanceDynamic* SwapMID);

	/** Release one reference to a twin's slot-swap override; restores originals at refcount 0. */
	void ReleaseSlotSwap(const FString& TwinId);

	/**
	 * Acquire (or bump) the hide override on a twin.
	 * @return true if the twin is now hidden (newly or already), false if it has no
	 *         visual model actor (caller treats as a no-op).
	 */
	bool AcquireHide(const FString& TwinId);

	/** Release one reference to a twin's hide override; restores visibility at refcount 0. */
	void ReleaseHide(const FString& TwinId);

	/**
	 * Build a transparent slot-swap MID from CascadeTransparentMaterial (lazy-loaded
	 * and cached). Shared by the Transparent cascade effect and the SetTransparency
	 * command. Opacity/Color are only written when the matching override flag is set.
	 * @return nullptr if the base material is unset or MID creation fails (caller skips the swap).
	 */
	UMaterialInstanceDynamic* MakeTransparentSwapMID(bool bOverrideOpacity, float Opacity, bool bOverrideColor, const FLinearColor& Color);

	/**
	 * The point cloud counterpart of a Transparent @p SwapMID: an instance of M_PointCloudFade
	 * (dithered, compiled for point clouds) with the same Opacity. Null for any other swap
	 * (Wireframe) or when the material is missing.
	 */
	UMaterialInstanceDynamic* MakePointCloudFadeMID(const UMaterialInstanceDynamic* SwapMID);

	// --- Helpers ---

	/** Resolve a twin ID to its ATwinActor in the scene. */
	ATwinActor* ResolveTwinActor(const FString& TwinId) const;

	/** Get mesh components from a twin's visual model actor. */
	TArray<UMeshComponent*> GetVisualModelMeshes(ATwinActor* TwinActor) const;

	/** CascadeWireframeMaterial, loaded on first use; null when unset or unloadable. */
	UMaterialInterface* GetWireframeBaseMaterial();

	/** Create a wireframe overlay MID from CascadeWireframeMaterial. */
	UMaterialInstanceDynamic* CreateWireframeMID(const FLinearColor& Color);

	/**
	 * Score how well a rule's TriggerDtmi matches a twin's DTMI.
	 * @return -1 = no match, 0 = global (empty TriggerDtmi), 1+ = ancestor depth, INT32_MAX = exact
	 */
	int32 GetDtmiMatchDepth(const FString& TwinDtmi, const FString& RuleDtmi) const;

	// --- State ---

	/** Active cascade rules loaded from Spacetime. */
	TArray<FCascadeRule> ActiveRules;

	/** The core connection whose RelationshipCascadeRule events are bound; rebind when it changes. */
	TWeakObjectPtr<UTTcDbConnection> BoundConnection;

	/**
	 * Cascade groups triggered by highlights, keyed by the source highlight handle.
	 * Each FCascadedEffect only back-references its target twin + effect type; the
	 * actual shared swap/hide state lives in SlotSwapTargets / HideTargets below.
	 */
	UPROPERTY()
	TMap<int32, FCascadeGroup> HighlightCascades;

	/** Cascade groups triggered by selection, keyed by the selected twin ID. */
	UPROPERTY()
	TMap<FString, FCascadeGroup> SelectionCascades;

	/**
	 * Command-driven transparency fades, keyed by twin id, holding only each fade's
	 * optional auto-revert timer. The fade itself is one reference into the shared
	 * SlotSwapTargets store (acquired in SetCommandTransparency, released in
	 * ClearCommandTransparency). FTimerHandle needs no GC, so no UPROPERTY.
	 */
	TMap<FString, FTimerHandle> CommandTransparencies;

	/**
	 * Ref-counted slot-swap overrides (Transparent + Wireframe), keyed by target
	 * twin id. The single source of truth for a twin's swapped materials: the true
	 * originals are captured once at refcount 0->1 and restored once at 1->0, so
	 * overlapping triggers (and command fades) can no longer invert or orphan the
	 * state. UPROPERTY so GC reaches the nested original-material TObjectPtrs and
	 * the active swap MID.
	 */
	UPROPERTY()
	TMap<FString, FSlotSwapTargetState> SlotSwapTargets;

	/**
	 * Swaps the components a swapped twin gained since its swap began: tiles a tileset streamed in,
	 * or a visual model that reloaded. Runs on a timer while any twin is swapped.
	 */
	void RefreshSlotSwaps();

	/** Drives RefreshSlotSwaps; set while SlotSwapTargets is not empty. */
	FTimerHandle SlotSwapRefreshTimer;

	/** Ref-counted hide overrides, keyed by target twin id (same contract as SlotSwapTargets). */
	UPROPERTY()
	TMap<FString, FHideTargetState> HideTargets;

	/** Previous selection set for diffing on selection change. */
	TSet<FString> PreviousSelectedTwinIds;

	/** Cached wireframe material (M_Wireframe) for creating wireframe MIDs. */
	UPROPERTY()
	TObjectPtr<UMaterialInterface> WireframeBaseMaterial;

	/** Cached M_Transparant base material used for Transparent effect slot swaps. */
	UPROPERTY()
	TObjectPtr<UMaterialInterface> TransparentSwapMaterial;

	/** M_PointCloudFade, loaded on first use. */
	UPROPERTY()
	TObjectPtr<UMaterialInterface> PointCloudFadeMaterial;

	/** Delegate handles for cleanup on deinitialize. */
	FDelegateHandle HighlightCreatedHandle;
	FDelegateHandle HighlightClearedHandle;
	FDelegateHandle SelectionModifiedHandle;

	/** Hard cap on traversal to prevent runaway recursion. */
	static constexpr int32 MaxTraversalNodes = 100;
};
