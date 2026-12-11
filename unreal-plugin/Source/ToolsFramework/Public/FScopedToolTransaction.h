// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "ToolContextInterfaces.h"

/**
 * RAII wrapper for tool transactions that automatically manages Begin/End transaction lifecycle.
 * This ensures proper cleanup even if exceptions occur or early returns happen.
 *
 * Usage:
 *   FScopedToolTransaction Transaction(TransactionAPI, LOCTEXT("MyAction", "Perform My Action"));
 *   // ... perform operations that append changes ...
 *   // Transaction is automatically ended when going out of scope
 */
class TOOLSFRAMEWORK_API FScopedToolTransaction
{
public:
	/**
	 * Begin a new transaction with the given description
	 * @param InTransactionAPI The transaction API to use
	 * @param InDescription Description of the transaction for undo/redo display
	 */
	explicit FScopedToolTransaction(IToolsContextTransactionsAPI* InTransactionAPI, const FText& InDescription);

	/**
	 * Begin a new transaction if not already in one
	 * @param InTransactionAPI The transaction API to use
	 * @param InDescription Description of the transaction for undo/redo display
	 * @param bInForceNew If true, always begin a new transaction even if already in one
	 */
	FScopedToolTransaction(IToolsContextTransactionsAPI* InTransactionAPI, const FText& InDescription, bool bInForceNew);

	/** Destructor automatically ends the transaction */
	~FScopedToolTransaction();

	// Non-copyable and non-movable to ensure RAII semantics
	FScopedToolTransaction(const FScopedToolTransaction&) = delete;
	FScopedToolTransaction& operator=(const FScopedToolTransaction&) = delete;
	FScopedToolTransaction(FScopedToolTransaction&&) = delete;
	FScopedToolTransaction& operator=(FScopedToolTransaction&&) = delete;

	/**
	 * Manually end the transaction early (optional - destructor will handle it otherwise)
	 * Safe to call multiple times
	 */
	void EndTransaction();

	/** Check if this scoped transaction is actively managing a transaction */
	bool IsActive() const { return bIsActive; }

	/** Get the transaction API being used */
	IToolsContextTransactionsAPI* GetTransactionAPI() const { return TransactionAPI; }

private:
	IToolsContextTransactionsAPI* TransactionAPI;
	bool bIsActive;
	bool bShouldEndTransaction; // True if we started the transaction and should end it
};

/**
 * Convenience macro for creating a scoped transaction with automatic LOCTEXT generation
 * Usage: SCOPED_TOOL_TRANSACTION(TransactionAPI, "ActionName", "Action Description");
 */
#define SCOPED_TOOL_TRANSACTION(TransactionAPI, ActionName, ActionDescription) \
	FScopedToolTransaction ANONYMOUS_VARIABLE(ScopedTransaction)(TransactionAPI, LOCTEXT(ActionName, ActionDescription))

/**
 * Convenience macro for conditional scoped transactions
 * Usage: SCOPED_TOOL_TRANSACTION_IF(bCondition, TransactionAPI, "ActionName", "Action Description");
 */
#define SCOPED_TOOL_TRANSACTION_IF(Condition, TransactionAPI, ActionName, ActionDescription) \
	TOptional<FScopedToolTransaction> ANONYMOUS_VARIABLE(OptionalTransaction); \
	if (Condition) { ANONYMOUS_VARIABLE(OptionalTransaction).Emplace(TransactionAPI, LOCTEXT(ActionName, ActionDescription)); }