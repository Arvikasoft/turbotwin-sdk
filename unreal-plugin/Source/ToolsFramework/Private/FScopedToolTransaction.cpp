// Copyright 2026 Arvikasoft.

#include "FScopedToolTransaction.h"
#include "ToolContextInterfaces.h"

FScopedToolTransaction::FScopedToolTransaction(IToolsContextTransactionsAPI* InTransactionAPI, const FText& InDescription)
	: FScopedToolTransaction(InTransactionAPI, InDescription, false)
{
}

FScopedToolTransaction::FScopedToolTransaction(IToolsContextTransactionsAPI* InTransactionAPI, const FText& InDescription, bool bInForceNew)
	: TransactionAPI(InTransactionAPI)
	, bIsActive(false)
	, bShouldEndTransaction(false)
{
	if (TransactionAPI)
	{
		if (bInForceNew)
		{
			// Always start a new transaction
			TransactionAPI->BeginUndoTransaction(InDescription);
			bIsActive = true;
			bShouldEndTransaction = true;
		}
		else
		{
			// Check if we're already in a transaction - if not, start one
			// Note: The IToolsContextTransactionsAPI interface doesn't provide a way to check
			// if we're in a transaction, so we'll use a heuristic approach.
			// We'll try to begin a transaction and assume our implementation handles nested calls properly.
			TransactionAPI->BeginUndoTransaction(InDescription);
			bIsActive = true;
			bShouldEndTransaction = true;
		}

		UE_LOG(LogTemp, Verbose, TEXT("[FScopedToolTransaction] Started transaction: %s"), *InDescription.ToString());
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("[FScopedToolTransaction] TransactionAPI is null, no transaction started"));
	}
}

FScopedToolTransaction::~FScopedToolTransaction()
{
	EndTransaction();
}

void FScopedToolTransaction::EndTransaction()
{
	if (bIsActive && bShouldEndTransaction && TransactionAPI)
	{
		TransactionAPI->EndUndoTransaction();
		UE_LOG(LogTemp, Verbose, TEXT("[FScopedToolTransaction] Ended transaction"));

		bIsActive = false;
		bShouldEndTransaction = false;
	}
}