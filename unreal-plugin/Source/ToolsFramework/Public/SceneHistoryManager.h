// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Misc/Change.h"
#include "SceneHistoryManager.generated.h"

/** One recorded edit: the change object and the UObject it acts on (held by the UPROPERTY so GC keeps it). */
USTRUCT()
struct TOOLSFRAMEWORK_API FSceneHistoryChange
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UObject> Target = nullptr;

	/** Shared rather than unique so the struct stays copyable, as USTRUCTs must be. */
	TSharedPtr<FCommandChange> Change;
};

/** One undo step: every change recorded between BeginTransaction and its matching EndTransaction. */
USTRUCT()
struct TOOLSFRAMEWORK_API FSceneHistoryStep
{
	GENERATED_BODY()

	UPROPERTY()
	FText Label;

	UPROPERTY()
	TArray<FSceneHistoryChange> Changes;

	/** @return true when none of the changes can still affect its target, so undo/redo passes over this step. */
	bool IsStale() const;
};

/**
 * Undo/redo stack for runtime tool edits (editor worlds use the engine's transaction system instead).
 * Changes are grouped into steps with BeginTransaction/EndTransaction; nested pairs fold into the outermost step.
 */
UCLASS(BlueprintType)
class TOOLSFRAMEWORK_API USceneHistoryManager : public UObject
{
	GENERATED_BODY()

public:

	/** Start recording a step. Recording a new step drops any steps that were undone and not redone. */
	void BeginTransaction(const FText& Description);

	/** Record a change into the open step; outside a transaction the change becomes a step of its own. */
	void AppendChange(UObject* TargetObject, TUniquePtr<FCommandChange> Change, const FText& Description);

	/** Finish the outermost open step and push it onto the stack. */
	void EndTransaction();

	/** @return true between BeginTransaction and its matching EndTransaction. */
	UFUNCTION(BlueprintCallable, Category = "Scene History")
	bool IsBuildingTransaction() const { return OpenDepth > 0; }

	/** Revert the most recent applied step (and any stale steps just before it). */
	UFUNCTION(BlueprintCallable, Category = "Scene History")
	void Undo() { StepHistory(true); }

	/** Re-apply the next undone step (and any stale steps just after it). */
	UFUNCTION(BlueprintCallable, Category = "Scene History")
	void Redo() { StepHistory(false); }

	/** @return true if at least one step is applied and can be reverted. */
	UFUNCTION(BlueprintCallable, Category = "Scene History")
	bool CanUndo() const { return NumApplied > 0; }

	/** @return true if at least one undone step can be re-applied. */
	UFUNCTION(BlueprintCallable, Category = "Scene History")
	bool CanRedo() const { return NumApplied < Steps.Num(); }

	/** Forget every recorded step, including any step still being recorded. */
	UFUNCTION(BlueprintCallable, Category = "Scene History")
	void ClearHistory();

	/** Label of the step Undo would revert, or empty. */
	UFUNCTION(BlueprintCallable, Category = "Scene History")
	FText GetUndoDescription() const;

	/** Label of the step Redo would re-apply, or empty. */
	UFUNCTION(BlueprintCallable, Category = "Scene History")
	FText GetRedoDescription() const;

	/** Broadcast after Undo, Redo or ClearHistory changes what is applied. */
	DECLARE_MULTICAST_DELEGATE(FOnSceneHistoryChanged);
	FOnSceneHistoryChanged OnHistoryStateChange;

protected:

	/** Undo (true) or redo (false) one step, carrying on past stale steps. */
	void StepHistory(bool bUndo);

	/** Recorded steps, oldest first. The first NumApplied are applied; the rest were undone and can be redone. */
	UPROPERTY()
	TArray<FSceneHistoryStep> Steps;

	int32 NumApplied = 0;

	/** The step being recorded while OpenDepth > 0. */
	UPROPERTY()
	FSceneHistoryStep PendingStep;

	int32 OpenDepth = 0;

	/** The oldest steps are dropped beyond this count (0 keeps everything). */
	UPROPERTY(EditAnywhere, Category = "Scene History", meta = (ClampMin = "0"))
	int32 MaxHistorySize = 100;
};
