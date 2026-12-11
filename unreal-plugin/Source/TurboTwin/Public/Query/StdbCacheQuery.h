// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"

/** Stringified result of a cache query: column headers + row-major cells. */
struct FStdbQueryResult
{
	/** Selected column names, in output order. */
	TArray<FString> Columns;

	/** One entry per result row; each inner array is aligned to Columns. */
	TArray<TArray<FString>> Rows;

	bool bSuccess = false;
	FString Error;
	FString TableName;
};

/**
 * Minimal, read-only query engine over the SpacetimeDB *client cache* — the
 * locally-replicated tables on the core connection (the same data the camera
 * resolves from). This is NOT real SQL and never hits the server; it only sees
 * rows the editor is currently subscribed to.
 *
 * Grammar (single table, no JOINs):
 *
 *     SELECT <* | col[, col ...]> FROM <table> [WHERE <col> <op> <value>] [LIMIT <n>]
 *
 * Operators: =  !=  <  >  <=  >=  ~   (~ = case-insensitive "contains").
 * Comparisons are numeric when both operands parse as numbers, otherwise
 * case-insensitive string. Values may be bare, 'single'- or "double"-quoted.
 *
 * Registered tables expose a curated, reliably-stringifiable column subset (the
 * generated row structs leave uint64/optional fields un-reflected, so columns
 * are hand-declared per table rather than via UStruct reflection).
 */
class TURBOTWIN_API FStdbCacheQuery
{
public:
	/** Parse + run a query. Never throws; failures are reported via Result.Error. */
	static FStdbQueryResult Execute(const FString& Query);

	/** Names of all queryable tables (for the UI hint). */
	static TArray<FString> GetTableNames();

	/** Column names of a registered table, or empty if unknown. */
	static TArray<FString> GetTableColumns(const FString& TableName);
};
