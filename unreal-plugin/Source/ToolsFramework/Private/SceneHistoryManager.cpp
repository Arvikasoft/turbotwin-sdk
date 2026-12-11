// Copyright 2026 Arvikasoft.

#include "SceneHistoryManager.h"

bool FSceneHistoryStep::IsStale() const
{
	return !Changes.ContainsByPredicate([](const FSceneHistoryChange& Entry)
	{
		return Entry.Change && !Entry.Change->HasExpired(Entry.Target);
	});
}

void USceneHistoryManager::BeginTransaction(const FText& Description)
{
	if (OpenDepth++ > 0)
	{
		return; // nested: the outermost step collects these changes
	}

	Steps.SetNum(NumApplied);
	PendingStep = FSceneHistoryStep();
	PendingStep.Label = Description;
}

void USceneHistoryManager::AppendChange(UObject* TargetObject, TUniquePtr<FCommandChange> Change, const FText& Description)
{
	const bool bOwnStep = OpenDepth == 0;
	if (bOwnStep)
	{
		BeginTransaction(Description);
	}

	UE_LOG(LogTemp, Log, TEXT("[SCENE HISTORY] Appending Change: %s"), *Description.ToString());
	FSceneHistoryChange& Entry = PendingStep.Changes.AddDefaulted_GetRef();
	Entry.Target = TargetObject;
	Entry.Change = TSharedPtr<FCommandChange>(Change.Release());

	if (bOwnStep)
	{
		EndTransaction();
	}
}

void USceneHistoryManager::EndTransaction()
{
	if (!ensure(OpenDepth > 0) || --OpenDepth > 0)
	{
		return;
	}

	if (PendingStep.Changes.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("[SCENE HISTORY] Dropped a transaction with no changes: %s"), *PendingStep.Label.ToString());
	}
	else
	{
		Steps.Add(MoveTemp(PendingStep));
		const int32 Overflow = MaxHistorySize > 0 ? Steps.Num() - MaxHistorySize : 0;
		if (Overflow > 0)
		{
			Steps.RemoveAt(0, Overflow);
		}
	}

	PendingStep = FSceneHistoryStep();
	NumApplied = Steps.Num();
}

void USceneHistoryManager::StepHistory(bool bUndo)
{
	bool bMoved = false;
	while (bUndo ? CanUndo() : CanRedo())
	{
		const int32 Index = bUndo ? NumApplied - 1 : NumApplied;
		NumApplied += bUndo ? -1 : 1;
		const FSceneHistoryStep& Step = Steps[Index];
		UE_LOG(LogTemp, Log, TEXT("[SCENE HISTORY] %s: %s"), bUndo ? TEXT("Undo") : TEXT("Redo"), *Step.Label.ToString());

		// Checked before playing the step, since playing it can change what counts as expired.
		const bool bStale = Step.IsStale();

		// Undo reverts in reverse recording order; redo replays in recording order.
		const int32 Count = Step.Changes.Num();
		for (int32 i = 0; i < Count; ++i)
		{
			const FSceneHistoryChange& Entry = Step.Changes[bUndo ? Count - 1 - i : i];
			if (!Entry.Change || !Entry.Target)
			{
				UE_LOG(LogTemp, Error, TEXT("[SCENE HISTORY] Skipped a change with no target in '%s'"), *Step.Label.ToString());
				continue;
			}
			if (bUndo)
			{
				Entry.Change->Revert(Entry.Target);
			}
			else
			{
				Entry.Change->Apply(Entry.Target);
			}
		}

		bMoved = true;
		if (!bStale)
		{
			break; // a stale step changes nothing, so keep going until one that does
		}
	}

	if (bMoved)
	{
		OnHistoryStateChange.Broadcast();
	}
}

void USceneHistoryManager::ClearHistory()
{
	Steps.Reset();
	PendingStep = FSceneHistoryStep();
	NumApplied = 0;
	OpenDepth = 0;
	OnHistoryStateChange.Broadcast();
}

FText USceneHistoryManager::GetUndoDescription() const
{
	return CanUndo() ? Steps[NumApplied - 1].Label : FText::GetEmpty();
}

FText USceneHistoryManager::GetRedoDescription() const
{
	return CanRedo() ? Steps[NumApplied].Label : FText::GetEmpty();
}
