// Copyright 2026 Arvikasoft.

#include "Query/StdbCacheQuery.h"

#include "Helpers/STDBHelperUtilities.h"
#include "ModuleBindings/TTcSpacetimeDBClient.g.h"

#include "ModuleBindings/Tables/TTcDigitalTwinTable.g.h"
#include "ModuleBindings/Tables/TTcTwinPropertyTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyDoubleTable.g.h"
#include "ModuleBindings/Tables/TTcTwinAssetBindingTable.g.h"
#include "ModuleBindings/Tables/TTcModelAssetBindingTable.g.h"

#include "ModuleBindings/Types/TTcDigitalTwinType.g.h"
#include "ModuleBindings/Types/TTcTwinPropertyType.g.h"
#include "ModuleBindings/Types/TTcPrimitivePropertyDoubleType.g.h"

namespace
{
	/** A queryable cache table: ordered columns + a provider that stringifies all
	 *  rows (each row aligned to Columns) from the live client cache at call time. */
	struct FStdbTableSchema
	{
		FString Name;
		TArray<FString> Columns;
		TFunction<TArray<TArray<FString>>()> FetchRows;
	};

	FString CellU64(uint64 V) { return FString::Printf(TEXT("%llu"), V); }
	FString CellDbl(double V) { return FString::SanitizeFloat(V); }
	FString CellSrc(ETTcVisualAssetSourceType V) { return FString::FromInt(static_cast<int32>(V)); }
	FString CellOptU64(const FStdbCoreModuleBindingsOptionalUInt64& O)
	{
		return O.IsSet() ? FString::Printf(TEXT("%llu"), O.Value) : TEXT("(null)");
	}

	UTTcDbConnection* CoreConn() { return FSTDBHelperUtilities::GetCoreConnection(); }

	const TArray<FStdbTableSchema>& Schemas()
	{
		static TArray<FStdbTableSchema> S;
		if (S.Num() == 0)
		{
			S.Add({ TEXT("digital_twin"),
				{ TEXT("twin_id"), TEXT("dtmi") },
				[]()
				{
					TArray<TArray<FString>> Out;
					UTTcDbConnection* C = CoreConn();
					if (!C || !C->Db || !C->Db->DigitalTwin) { return Out; }
					for (const FTTcDigitalTwinType& R : C->Db->DigitalTwin->Iter())
					{
						Out.Add({ R.TwinId, R.Dtmi });
					}
					return Out;
				} });

			S.Add({ TEXT("twin_property"),
				{ TEXT("property_id"), TEXT("twin_id"), TEXT("name"), TEXT("dtdl_property_id") },
				[]()
				{
					TArray<TArray<FString>> Out;
					UTTcDbConnection* C = CoreConn();
					if (!C || !C->Db || !C->Db->TwinProperty) { return Out; }
					for (const FTTcTwinPropertyType& R : C->Db->TwinProperty->Iter())
					{
						Out.Add({ CellU64(R.PropertyId), R.TwinId, R.Name, CellU64(R.DtdlPropertyId) });
					}
					return Out;
				} });

			S.Add({ TEXT("primitive_property_double"),
				{ TEXT("property_id"), TEXT("twin_id"), TEXT("value") },
				[]()
				{
					TArray<TArray<FString>> Out;
					UTTcDbConnection* C = CoreConn();
					if (!C || !C->Db || !C->Db->PrimitivePropertyDouble) { return Out; }
					for (const FTTcPrimitivePropertyDoubleType& R : C->Db->PrimitivePropertyDouble->Iter())
					{
						Out.Add({ CellU64(R.PropertyId), R.TwinId, CellDbl(R.Value) });
					}
					return Out;
				} });

			// Format-free bindings (one row per key; no format/scale).
			S.Add({ TEXT("twin_asset_binding"),
				{ TEXT("twin_id"), TEXT("asset_path"), TEXT("asset_source"), TEXT("asset_module_asset_id") },
				[]()
				{
					TArray<TArray<FString>> Out;
					UTTcDbConnection* C = CoreConn();
					if (!C || !C->Db || !C->Db->TwinAssetBinding) { return Out; }
					for (const FTTcTwinAssetBindingType& R : C->Db->TwinAssetBinding->Iter())
					{
						Out.Add({ R.TwinId, R.AssetPath, CellSrc(R.AssetSource), CellOptU64(R.AssetModuleAssetId) });
					}
					return Out;
				} });

			S.Add({ TEXT("model_asset_binding"),
				{ TEXT("dtmi"), TEXT("asset_path"), TEXT("asset_source"), TEXT("asset_module_asset_id") },
				[]()
				{
					TArray<TArray<FString>> Out;
					UTTcDbConnection* C = CoreConn();
					if (!C || !C->Db || !C->Db->ModelAssetBinding) { return Out; }
					for (const FTTcModelAssetBindingType& R : C->Db->ModelAssetBinding->Iter())
					{
						Out.Add({ R.Dtmi, R.AssetPath, CellSrc(R.AssetSource), CellOptU64(R.AssetModuleAssetId) });
					}
					return Out;
				} });

			// Virtual/computed table: resolves each twin's "radius" the same way the
			// camera does (twin_property name="radius" -> primitive_property_double),
			// so a single query lists 0-radius twins. has_def / has_value explain WHY:
			//   has_def=NO            -> the radius property wasn't materialized for the twin
			//   has_def=YES,value=NO  -> definition present but no value row (value gap)
			//   radius_value<=0       -> present but non-positive
			// Use:  SELECT * FROM twin_radius WHERE radius_value <= 0
			S.Add({ TEXT("twin_radius"),
				{ TEXT("twin_id"), TEXT("dtmi"), TEXT("has_def"), TEXT("has_value"), TEXT("radius_value") },
				[]()
				{
					TArray<TArray<FString>> Out;
					UTTcDbConnection* C = CoreConn();
					if (!C || !C->Db || !C->Db->DigitalTwin || !C->Db->TwinProperty || !C->Db->PrimitivePropertyDouble) { return Out; }
					for (const FTTcDigitalTwinType& Twin : C->Db->DigitalTwin->Iter())
					{
						const TArray<FTTcTwinPropertyType> TwinProps = C->Db->TwinProperty->TwinId->Filter(Twin.TwinId);
						const FTTcTwinPropertyType* RadiusProp = nullptr;
						for (const FTTcTwinPropertyType& TP : TwinProps)
						{
							if (TP.Name == TEXT("radius")) { RadiusProp = &TP; break; }
						}

						bool bHasValue = false;
						double Value = 0.0;
						if (RadiusProp)
						{
							const TArray<FTTcPrimitivePropertyDoubleType> DoubleProps = C->Db->PrimitivePropertyDouble->TwinId->Filter(Twin.TwinId);
							for (const FTTcPrimitivePropertyDoubleType& DP : DoubleProps)
							{
								if (DP.PropertyId == RadiusProp->PropertyId) { bHasValue = true; Value = DP.Value; break; }
							}
						}

						Out.Add({
							Twin.TwinId,
							Twin.Dtmi,
							RadiusProp ? TEXT("YES") : TEXT("NO"),
							bHasValue ? TEXT("YES") : TEXT("NO"),
							CellDbl(bHasValue ? Value : 0.0)
						});
					}
					return Out;
				} });
		}
		return S;
	}

	const FStdbTableSchema* FindSchema(const FString& Name)
	{
		for (const FStdbTableSchema& Sc : Schemas())
		{
			if (Sc.Name.Equals(Name, ESearchCase::IgnoreCase))
			{
				return &Sc;
			}
		}
		return nullptr;
	}

	/** Collapse all out-of-quote whitespace (incl. newlines from the multiline box)
	 *  to single spaces so clause keywords are reliably space-delimited. Whitespace
	 *  inside 'single'/"double" quotes is preserved. */
	FString NormalizeWhitespace(const FString& In)
	{
		FString Out;
		Out.Reserve(In.Len());
		TCHAR Quote = 0;
		bool bPrevSpace = false;
		for (const TCHAR Ch : In)
		{
			if (Quote != 0)
			{
				Out.AppendChar(Ch);
				if (Ch == Quote) { Quote = 0; }
				bPrevSpace = false;
			}
			else if (Ch == TEXT('\'') || Ch == TEXT('"'))
			{
				Quote = Ch;
				Out.AppendChar(Ch);
				bPrevSpace = false;
			}
			else if (FChar::IsWhitespace(Ch))
			{
				if (!bPrevSpace) { Out.AppendChar(TEXT(' ')); bPrevSpace = true; }
			}
			else
			{
				Out.AppendChar(Ch);
				bPrevSpace = false;
			}
		}
		Out.TrimStartAndEndInline();
		return Out;
	}

	void StripQuotes(FString& V)
	{
		if (V.Len() >= 2)
		{
			const TCHAR First = V[0];
			if ((First == TEXT('\'') || First == TEXT('"')) && V[V.Len() - 1] == First)
			{
				V = V.Mid(1, V.Len() - 2);
			}
		}
	}

	/** Find the comparison operator in a WHERE expression. Returns the char index
	 *  and fills OutOp / OutLen (longest match: != <= >= before = < > ~). */
	bool FindWhereOperator(const FString& Expr, int32& OutIndex, FString& OutOp)
	{
		for (int32 i = 0; i < Expr.Len(); ++i)
		{
			const TCHAR C = Expr[i];
			const TCHAR N = (i + 1 < Expr.Len()) ? Expr[i + 1] : TEXT('\0');
			if (C == TEXT('!') && N == TEXT('=')) { OutIndex = i; OutOp = TEXT("!="); return true; }
			if (C == TEXT('<') && N == TEXT('=')) { OutIndex = i; OutOp = TEXT("<="); return true; }
			if (C == TEXT('>') && N == TEXT('=')) { OutIndex = i; OutOp = TEXT(">="); return true; }
			if (C == TEXT('=') || C == TEXT('<') || C == TEXT('>') || C == TEXT('~'))
			{
				OutIndex = i; OutOp = FString::Printf(TEXT("%c"), C); return true;
			}
		}
		return false;
	}

	bool BothNumeric(const FString& A, const FString& B, double& OutA, double& OutB)
	{
		if (A.IsNumeric() && B.IsNumeric())
		{
			OutA = FCString::Atod(*A);
			OutB = FCString::Atod(*B);
			return true;
		}
		return false;
	}

	bool EvalWhere(const FString& Cell, const FString& Op, const FString& Value)
	{
		if (Op == TEXT("~"))
		{
			return Cell.Contains(Value, ESearchCase::IgnoreCase);
		}

		double NumCell, NumVal;
		const bool bNum = BothNumeric(Cell, Value, NumCell, NumVal);

		if (Op == TEXT("="))
		{
			return bNum ? (NumCell == NumVal) : Cell.Equals(Value, ESearchCase::IgnoreCase);
		}
		if (Op == TEXT("!="))
		{
			return bNum ? (NumCell != NumVal) : !Cell.Equals(Value, ESearchCase::IgnoreCase);
		}

		// Ordered comparisons: numeric when possible, else lexical.
		const int32 Cmp = bNum ? (NumCell < NumVal ? -1 : (NumCell > NumVal ? 1 : 0))
		                       : FCString::Stricmp(*Cell, *Value);
		if (Op == TEXT("<"))  { return Cmp < 0; }
		if (Op == TEXT(">"))  { return Cmp > 0; }
		if (Op == TEXT("<=")) { return Cmp <= 0; }
		if (Op == TEXT(">=")) { return Cmp >= 0; }
		return false;
	}
}

TArray<FString> FStdbCacheQuery::GetTableNames()
{
	TArray<FString> Names;
	for (const FStdbTableSchema& Sc : Schemas())
	{
		Names.Add(Sc.Name);
	}
	return Names;
}

TArray<FString> FStdbCacheQuery::GetTableColumns(const FString& TableName)
{
	if (const FStdbTableSchema* Sc = FindSchema(TableName))
	{
		return Sc->Columns;
	}
	return {};
}

FStdbQueryResult FStdbCacheQuery::Execute(const FString& RawQuery)
{
	FStdbQueryResult Res;

	FString Q = NormalizeWhitespace(RawQuery);
	while (Q.EndsWith(TEXT(";"))) { Q.LeftChopInline(1); }
	Q.TrimStartAndEndInline();
	if (Q.IsEmpty())
	{
		Res.Error = TEXT("Empty query. Try:  SELECT * FROM digital_twin LIMIT 10");
		return Res;
	}

	// Lowercased copy for case-insensitive keyword location (same length → indices align).
	const FString Lower = Q.ToLower();
	if (!Lower.StartsWith(TEXT("select ")))
	{
		Res.Error = TEXT("Query must start with SELECT.");
		return Res;
	}

	const int32 FromIdx = Lower.Find(TEXT(" from "), ESearchCase::CaseSensitive);
	if (FromIdx == INDEX_NONE)
	{
		Res.Error = TEXT("Missing FROM clause.");
		return Res;
	}

	int32 WhereIdx = Lower.Find(TEXT(" where "), ESearchCase::CaseSensitive, ESearchDir::FromStart, FromIdx);
	int32 LimitIdx = Lower.Find(TEXT(" limit "), ESearchCase::CaseSensitive, ESearchDir::FromStart, FromIdx);

	// Select list: between "select " and " from ".
	const int32 SelStart = 7; // len("select ")
	const FString SelectList = Q.Mid(SelStart, FromIdx - SelStart).TrimStartAndEnd();

	// Table: from end of " from " up to WHERE/LIMIT/end.
	const int32 TableStart = FromIdx + 6; // len(" from ")
	int32 TableEnd = Q.Len();
	if (WhereIdx != INDEX_NONE) { TableEnd = FMath::Min(TableEnd, WhereIdx); }
	if (LimitIdx != INDEX_NONE) { TableEnd = FMath::Min(TableEnd, LimitIdx); }
	const FString TableName = Q.Mid(TableStart, TableEnd - TableStart).TrimStartAndEnd();

	const FStdbTableSchema* Schema = FindSchema(TableName);
	if (!Schema)
	{
		Res.Error = FString::Printf(TEXT("Unknown table '%s'. Available: %s"),
			*TableName, *FString::Join(FStdbCacheQuery::GetTableNames(), TEXT(", ")));
		return Res;
	}
	Res.TableName = Schema->Name;

	// WHERE clause (optional): everything between " where " and " limit "/end.
	FString WhereCol, WhereOp, WhereVal;
	bool bHasWhere = false;
	if (WhereIdx != INDEX_NONE)
	{
		const int32 WhStart = WhereIdx + 7; // len(" where ")
		int32 WhEnd = Q.Len();
		if (LimitIdx != INDEX_NONE && LimitIdx > WhereIdx) { WhEnd = LimitIdx; }
		const FString WhereExpr = Q.Mid(WhStart, WhEnd - WhStart).TrimStartAndEnd();

		int32 OpIdx = INDEX_NONE;
		if (!FindWhereOperator(WhereExpr, OpIdx, WhereOp))
		{
			Res.Error = TEXT("WHERE needs an operator: =, !=, <, >, <=, >=, or ~ (contains).");
			return Res;
		}
		WhereCol = WhereExpr.Left(OpIdx).TrimStartAndEnd();
		WhereVal = WhereExpr.Mid(OpIdx + WhereOp.Len()).TrimStartAndEnd();
		StripQuotes(WhereVal);

		if (Schema->Columns.IndexOfByKey(WhereCol) == INDEX_NONE)
		{
			Res.Error = FString::Printf(TEXT("WHERE column '%s' not in %s. Columns: %s"),
				*WhereCol, *Schema->Name, *FString::Join(Schema->Columns, TEXT(", ")));
			return Res;
		}
		bHasWhere = true;
	}

	// LIMIT clause (optional).
	int32 Limit = INT32_MAX;
	if (LimitIdx != INDEX_NONE)
	{
		const FString LimStr = Q.Mid(LimitIdx + 7).TrimStartAndEnd();
		if (!LimStr.IsNumeric())
		{
			Res.Error = FString::Printf(TEXT("LIMIT expects a number, got '%s'."), *LimStr);
			return Res;
		}
		Limit = FMath::Max(0, FCString::Atoi(*LimStr));
	}

	// Resolve the projection (column names + their source indices).
	TArray<int32> ProjIdx;
	if (SelectList == TEXT("*"))
	{
		Res.Columns = Schema->Columns;
		for (int32 i = 0; i < Schema->Columns.Num(); ++i) { ProjIdx.Add(i); }
	}
	else
	{
		TArray<FString> Parts;
		SelectList.ParseIntoArray(Parts, TEXT(","), /*CullEmpty=*/true);
		for (FString& P : Parts)
		{
			P.TrimStartAndEndInline();
			const int32 Idx = Schema->Columns.IndexOfByKey(P);
			if (Idx == INDEX_NONE)
			{
				Res.Error = FString::Printf(TEXT("Unknown column '%s' in %s. Columns: %s"),
					*P, *Schema->Name, *FString::Join(Schema->Columns, TEXT(", ")));
				return Res;
			}
			Res.Columns.Add(P);
			ProjIdx.Add(Idx);
		}
		if (ProjIdx.Num() == 0)
		{
			Res.Error = TEXT("SELECT list is empty.");
			return Res;
		}
	}

	const int32 WhereColIdx = bHasWhere ? Schema->Columns.IndexOfByKey(WhereCol) : INDEX_NONE;

	// Fetch + filter + project + limit. FetchRows reads the live cache now.
	const TArray<TArray<FString>> AllRows = Schema->FetchRows();
	for (const TArray<FString>& Row : AllRows)
	{
		if (bHasWhere)
		{
			const FString Cell = Row.IsValidIndex(WhereColIdx) ? Row[WhereColIdx] : FString();
			if (!EvalWhere(Cell, WhereOp, WhereVal)) { continue; }
		}

		TArray<FString> OutRow;
		OutRow.Reserve(ProjIdx.Num());
		for (const int32 Idx : ProjIdx)
		{
			OutRow.Add(Row.IsValidIndex(Idx) ? Row[Idx] : FString());
		}
		Res.Rows.Add(MoveTemp(OutRow));

		if (Res.Rows.Num() >= Limit) { break; }
	}

	Res.bSuccess = true;
	return Res;
}
