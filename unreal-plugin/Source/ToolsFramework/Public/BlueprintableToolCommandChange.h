// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "InteractiveToolChange.h"
#include "BlueprintableToolCommandChange.generated.h"


/**
 * UObject-based blueprintable version of a tool command change.
 * You can inherit from this in Blueprints and override Apply/Revert.
 */
UCLASS(Blueprintable, Abstract)
class TOOLSFRAMEWORK_API UBlueprintableToolCommandChange : public UObject
{
	GENERATED_BODY()

public:

	/** Called to apply the change (redo) */
	UFUNCTION(BlueprintImplementableEvent, Category = "Tool Command Change")
	void Apply(UObject* Target);

	/** Called to revert the change (undo) */
	UFUNCTION(BlueprintImplementableEvent, Category = "Tool Command Change")
	void Revert(UObject* Target);

	/** Optional: Description */
	UFUNCTION(BlueprintNativeEvent, Category = "Tool Command Change")
	FString ToString() const;
	virtual FString ToString_Implementation() const { return TEXT("BlueprintableToolCommandChange"); }

	UFUNCTION(BlueprintImplementableEvent, Category = "Tool Command Change")
	bool HasExpired(UObject* Object) const;

	// Optional: Expired logic, GC hooks, etc., could be added here
};


class FAdapterToolCommandChange : public FToolCommandChange
{
public:
	FAdapterToolCommandChange(UBlueprintableToolCommandChange* InBPChange)
		: BPChange(InBPChange)
	{
	}

	virtual void Apply(UObject* Object) override
	{
		if (BPChange)
		{
			BPChange->Apply(Object);
		}
	}

	virtual void Revert(UObject* Object) override
	{
		if (BPChange)
		{
			BPChange->Revert(Object);
		}
	}

	virtual FString ToString() const override
	{
		return BPChange ? BPChange->ToString() : TEXT("FAdapterToolCommandChange");
	}

	virtual void AddReferencedObjects(FReferenceCollector& Collector) override
	{
		Collector.AddReferencedObject(BPChange);
	}

protected:
	// Not a reflected type — kept alive via AddReferencedObjects above, not UPROPERTY
	TObjectPtr<UBlueprintableToolCommandChange> BPChange;
};