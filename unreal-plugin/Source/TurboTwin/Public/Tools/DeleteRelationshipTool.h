// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "BaseTools/ScriptableModularBehaviorTool.h"
#include "ModuleBindings/TTcSpacetimeDBClient.g.h"
#include "DeleteRelationshipTool.generated.h"

/**
 * Tool for deleting relationships between twins
 * Integrates with Spacetime to persist deletions
 */
UCLASS()
class TURBOTWIN_API UDeleteRelationshipTool : public UScriptableModularBehaviorTool
{
	GENERATED_BODY()

public:
	virtual void Setup() override;
	virtual void Shutdown(EToolShutdownType ShutdownType) override;

	/** Disconnects ToolDrawableGeometry on destroy so Live Coding GC won't ensure. */
	virtual void BeginDestroy() override;

	// ===== Parameters to be set before tool begins =====

	/**
	 * Source twin ID for the relationship to delete
	 * Required when Deleting all relationships or specific relationship
	 */
	UPROPERTY(BlueprintReadWrite, Category = "DeleteRelationship")
	FString SourceTwinId;

	/**
	 * Target twin ID for the relationship to delete
	 * Required when Deleting a specific relationship
	 */
	UPROPERTY(BlueprintReadWrite, Category = "DeleteRelationship")
	FString TargetTwinId;

	/**
	 * Relationship name of the relationship to delete
	 * Required when Deleting a specific relationship
	 */
	UPROPERTY(BlueprintReadWrite, Category = "DeleteRelationship")
	FString RelationshipName;

	/**
	 * Executes the appropriate reducer based on bDeleteAllRelationships flag
	 */
	UFUNCTION(BlueprintCallable, Category = DeleteRelationship)
	void ExecuteDeletion(bool bDeleteAllRelationships = false);

private:
	/** Cached connection for delegate cleanup in Shutdown */
	UPROPERTY()
	TObjectPtr<UTTcDbConnection> CachedConnection;

	// ===== Spacetime Callbacks =====

	/**
	 * Callback when DeleteRelationshipByTwins reducer completes
	 */
	UFUNCTION()
	void OnRelationshipDeletedByTwins(
		const FTTcReducerEventContext& Context,
		const FString& SourceId,
		const FString& TargetId,
		const FString& InRelationshipName
	);

	/**
	 * Callback when DeleteAllRelationshipsForTwin reducer completes
	 */
	UFUNCTION()
	void OnAllRelationshipsDeleted(
		const FTTcReducerEventContext& Context,
		const FString& TwinId
	);

};
