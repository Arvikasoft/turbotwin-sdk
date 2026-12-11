// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "UObject/NoExportTypes.h"
#include "Engine/World.h"
#include "TransactionTestHelper.generated.h"

class UToolsFrameworkSubsystem;

/**
 * Helper class for testing transactions in Blueprint
 * This demonstrates how to use the transaction system from Blueprint/C++
 */
UCLASS(Blueprintable, BlueprintType)
class TOOLSFRAMEWORK_API UTransactionTestHelper : public UObject
{
	GENERATED_BODY()

public:
	/**
	 * Initialize the test helper with a world context
	 */
	UFUNCTION(BlueprintCallable, Category = "Transaction Test")
	void Initialize(UObject* WorldContext);

	/**
	 * Register the move object tool for testing
	 */
	UFUNCTION(BlueprintCallable, Category = "Transaction Test")
	bool RegisterTestTools();

	/**
	 * Start the move object tool
	 */
	UFUNCTION(BlueprintCallable, Category = "Transaction Test")
	bool StartMoveObjectTool();

	/**
	 * Check if we can undo
	 */
	UFUNCTION(BlueprintCallable, Category = "Transaction Test")
	bool CanUndo() const;

	/**
	 * Check if we can redo
	 */
	UFUNCTION(BlueprintCallable, Category = "Transaction Test")
	bool CanRedo() const;

	/**
	 * Perform undo
	 */
	UFUNCTION(BlueprintCallable, Category = "Transaction Test")
	void Undo();

	/**
	 * Perform redo
	 */
	UFUNCTION(BlueprintCallable, Category = "Transaction Test")
	void Redo();

	/**
	 * Get description of what can be undone
	 */
	UFUNCTION(BlueprintCallable, Category = "Transaction Test")
	FText GetUndoDescription() const;

	/**
	 * Get description of what can be redone
	 */
	UFUNCTION(BlueprintCallable, Category = "Transaction Test")
	FText GetRedoDescription() const;

	/**
	 * Clear all transaction history
	 */
	UFUNCTION(BlueprintCallable, Category = "Transaction Test")
	void ClearHistory();

	/**
	 * Create a test object to move around
	 */
	UFUNCTION(BlueprintCallable, Category = "Transaction Test")
	class AActor* CreateTestObject();

	/**
	 * Get current status info for UI display
	 */
	UFUNCTION(BlueprintCallable, Category = "Transaction Test")
	FString GetStatusInfo() const;

private:
	UPROPERTY()
	TObjectPtr<UWorld> CachedWorld;

	UToolsFrameworkSubsystem* GetToolsSubsystem() const;
};

/**
 * Widget for testing transactions (can be used in UMG)
 */
UCLASS(Blueprintable)
class TOOLSFRAMEWORK_API UTransactionTestWidget : public UObject
{
	GENERATED_BODY()

public:
	UPROPERTY(BlueprintReadWrite, Category = "Transaction Test")
	TObjectPtr<UTransactionTestHelper> TestHelper;

	UFUNCTION(BlueprintCallable, Category = "Transaction Test")
	void InitializeWidget(UObject* WorldContext);
};