// Copyright 2026 Arvikasoft.

#include "Helpers/DtdlHelperFunctionLibrary.h"
#include "Helpers/STDBHelperUtilities.h"

// Include table headers for inheritance chain
#include "ModuleBindings/Tables/TTcDtdlInheritanceChainTable.g.h"
#include "ModuleBindings/Tables/TTcDtdlExtendsTable.g.h"

// Include table headers for model contents
#include "ModuleBindings/Tables/TTcDtdlPropertyTable.g.h"
#include "ModuleBindings/Tables/TTcDtdlTelemetryTable.g.h"
#include "ModuleBindings/Tables/TTcDtdlRelationshipTable.g.h"
#include "ModuleBindings/Tables/TTcDtdlComponentTable.g.h"
#include "ModuleBindings/Tables/TTcDtdlInterfaceTable.g.h"
#include "ModuleBindings/Types/TTcStringMapType.g.h"

// Include client header for connection types
#include "ModuleBindings/TTcSpacetimeDBClient.g.h"

// ============================================================================
// Core Inheritance Functions
// ============================================================================

bool UDtdlHelperFunctionLibrary::IsModelCompatibleWith(
	const FString& ChildDtmi,
	const FString& RequiredDtmi,
	const FString& OptionalConnectionName)
{
	// Same model is always compatible
	if (ChildDtmi == RequiredDtmi)
	{
		return true;
	}

	UTTcDbConnection* Conn = FSTDBHelperUtilities::GetCoreConnection(OptionalConnectionName);
	if (!Conn || !Conn->Db || !Conn->Db->DtdlInheritanceChain)
	{
		return false;
	}

	// O(1) lookup using composite key: "child:ancestor"
	FString CompositeKey = FString::Printf(TEXT("%s:%s"), *ChildDtmi, *RequiredDtmi);
	FTTcDtdlInheritanceChainType Result = Conn->Db->DtdlInheritanceChain->ChildAncestorKey->Find(CompositeKey);

	// Check if we found a valid entry (non-default)
	FTTcDtdlInheritanceChainType Default;
	return Result != Default;
}

TArray<FString> UDtdlHelperFunctionLibrary::GetModelAncestors(
	const FString& Dtmi,
	const FString& OptionalConnectionName)
{
	TArray<FString> Ancestors;

	UTTcDbConnection* Conn = FSTDBHelperUtilities::GetCoreConnection(OptionalConnectionName);
	if (!Conn || !Conn->Db || !Conn->Db->DtdlInheritanceChain)
	{
		return Ancestors;
	}

	// Get all chain entries for this model
	TArray<FTTcDtdlInheritanceChainType> ChainEntries = Conn->Db->DtdlInheritanceChain->ChildDtmi->Filter(Dtmi);

	// Sort by depth (closest ancestors first)
	ChainEntries.Sort([](const FTTcDtdlInheritanceChainType& A, const FTTcDtdlInheritanceChainType& B)
	{
		return A.Depth < B.Depth;
	});

	// Extract ancestor DTMIs
	for (const FTTcDtdlInheritanceChainType& Entry : ChainEntries)
	{
		Ancestors.Add(Entry.AncestorDtmi);
	}

	return Ancestors;
}

TArray<FString> UDtdlHelperFunctionLibrary::GetDirectParents(
	const FString& Dtmi,
	const FString& OptionalConnectionName)
{
	TArray<FString> Parents;

	UTTcDbConnection* Conn = FSTDBHelperUtilities::GetCoreConnection(OptionalConnectionName);
	if (!Conn || !Conn->Db || !Conn->Db->DtdlInheritanceChain)
	{
		return Parents;
	}

	// Get all chain entries and filter for depth = 1
	TArray<FTTcDtdlInheritanceChainType> ChainEntries = Conn->Db->DtdlInheritanceChain->ChildDtmi->Filter(Dtmi);

	for (const FTTcDtdlInheritanceChainType& Entry : ChainEntries)
	{
		if (Entry.Depth == 1)
		{
			Parents.Add(Entry.AncestorDtmi);
		}
	}

	return Parents;
}

TArray<FString> UDtdlHelperFunctionLibrary::GetModelDescendants(
	const FString& AncestorDtmi,
	const FString& OptionalConnectionName)
{
	TArray<FString> Descendants;

	UTTcDbConnection* Conn = FSTDBHelperUtilities::GetCoreConnection(OptionalConnectionName);
	if (!Conn || !Conn->Db || !Conn->Db->DtdlInheritanceChain)
	{
		return Descendants;
	}

	// Reverse lookup: find all models that have this as an ancestor
	TArray<FTTcDtdlInheritanceChainType> ChainEntries = Conn->Db->DtdlInheritanceChain->AncestorDtmi->Filter(AncestorDtmi);

	for (const FTTcDtdlInheritanceChainType& Entry : ChainEntries)
	{
		// Skip self-reference (depth 0)
		if (Entry.Depth > 0)
		{
			Descendants.AddUnique(Entry.ChildDtmi);
		}
	}

	return Descendants;
}

// ============================================================================
// Property Functions
// ============================================================================

TArray<FTTcDtdlPropertyType> UDtdlHelperFunctionLibrary::GetAllPropertiesForModel(
	const FString& Dtmi,
	bool bIncludeAncestors,
	const FString& OptionalConnectionName)
{
	TArray<FTTcDtdlPropertyType> Properties;

	UTTcDbConnection* Conn = FSTDBHelperUtilities::GetCoreConnection(OptionalConnectionName);
	if (!Conn || !Conn->Db || !Conn->Db->DtdlProperty)
	{
		return Properties;
	}

	// Get DTMIs to query (model only, or model + ancestors)
	TArray<FString> DtmisToQuery = GetDtmisToQuery(Dtmi, bIncludeAncestors, OptionalConnectionName);

	// Collect properties from each DTMI
	for (const FString& QueryDtmi : DtmisToQuery)
	{
		TArray<FTTcDtdlPropertyType> ModelProperties = Conn->Db->DtdlProperty->ParentDtmi->Filter(QueryDtmi);
		Properties.Append(ModelProperties);
	}

	return Properties;
}

bool UDtdlHelperFunctionLibrary::ModelHasProperty(
	const FString& Dtmi,
	const FString& PropertyName,
	bool bIncludeAncestors,
	const FString& OptionalConnectionName)
{
	TArray<FTTcDtdlPropertyType> Properties = GetAllPropertiesForModel(Dtmi, bIncludeAncestors, OptionalConnectionName);

	for (const FTTcDtdlPropertyType& Prop : Properties)
	{
		if (Prop.Name == PropertyName)
		{
			return true;
		}
	}

	return false;
}

// ============================================================================
// Telemetry Functions
// ============================================================================

TArray<FTTcDtdlTelemetryType> UDtdlHelperFunctionLibrary::GetAllTelemetryForModel(
	const FString& Dtmi,
	bool bIncludeAncestors,
	const FString& OptionalConnectionName)
{
	TArray<FTTcDtdlTelemetryType> Telemetries;

	UTTcDbConnection* Conn = FSTDBHelperUtilities::GetCoreConnection(OptionalConnectionName);
	if (!Conn || !Conn->Db || !Conn->Db->DtdlTelemetry)
	{
		return Telemetries;
	}

	// Get DTMIs to query (model only, or model + ancestors)
	TArray<FString> DtmisToQuery = GetDtmisToQuery(Dtmi, bIncludeAncestors, OptionalConnectionName);

	// Collect telemetries from each DTMI
	for (const FString& QueryDtmi : DtmisToQuery)
	{
		TArray<FTTcDtdlTelemetryType> ModelTelemetries = Conn->Db->DtdlTelemetry->ParentDtmi->Filter(QueryDtmi);
		Telemetries.Append(ModelTelemetries);
	}

	return Telemetries;
}

bool UDtdlHelperFunctionLibrary::ModelHasTelemetry(
	const FString& Dtmi,
	const FString& TelemetryName,
	bool bIncludeAncestors,
	const FString& OptionalConnectionName)
{
	TArray<FTTcDtdlTelemetryType> Telemetries = GetAllTelemetryForModel(Dtmi, bIncludeAncestors, OptionalConnectionName);

	for (const FTTcDtdlTelemetryType& Telemetry : Telemetries)
	{
		if (Telemetry.Name == TelemetryName)
		{
			return true;
		}
	}

	return false;
}

// ============================================================================
// Relationship Functions
// ============================================================================

TArray<FTTcDtdlRelationshipType> UDtdlHelperFunctionLibrary::GetAllRelationshipsForModel(
	const FString& Dtmi,
	bool bIncludeAncestors,
	const FString& OptionalConnectionName)
{
	TArray<FTTcDtdlRelationshipType> Relationships;

	UTTcDbConnection* Conn = FSTDBHelperUtilities::GetCoreConnection(OptionalConnectionName);
	if (!Conn || !Conn->Db || !Conn->Db->DtdlRelationship)
	{
		return Relationships;
	}

	// Get DTMIs to query (model only, or model + ancestors)
	TArray<FString> DtmisToQuery = GetDtmisToQuery(Dtmi, bIncludeAncestors, OptionalConnectionName);

	// Collect relationships from each DTMI
	for (const FString& QueryDtmi : DtmisToQuery)
	{
		TArray<FTTcDtdlRelationshipType> ModelRelationships = Conn->Db->DtdlRelationship->ParentDtmi->Filter(QueryDtmi);
		Relationships.Append(ModelRelationships);
	}

	return Relationships;
}

bool UDtdlHelperFunctionLibrary::ModelHasRelationship(
	const FString& Dtmi,
	const FString& RelationshipName,
	bool bIncludeAncestors,
	const FString& OptionalConnectionName)
{
	TArray<FTTcDtdlRelationshipType> Relationships = GetAllRelationshipsForModel(Dtmi, bIncludeAncestors, OptionalConnectionName);

	for (const FTTcDtdlRelationshipType& Relationship : Relationships)
	{
		if (Relationship.Name == RelationshipName)
		{
			return true;
		}
	}

	return false;
}

// ============================================================================
// Component Functions
// ============================================================================

TArray<FTTcDtdlComponentType> UDtdlHelperFunctionLibrary::GetAllComponentsForModel(
	const FString& Dtmi,
	bool bIncludeAncestors,
	const FString& OptionalConnectionName)
{
	TArray<FTTcDtdlComponentType> Components;

	UTTcDbConnection* Conn = FSTDBHelperUtilities::GetCoreConnection(OptionalConnectionName);
	if (!Conn || !Conn->Db || !Conn->Db->DtdlComponent)
	{
		return Components;
	}

	// Get DTMIs to query (model only, or model + ancestors)
	TArray<FString> DtmisToQuery = GetDtmisToQuery(Dtmi, bIncludeAncestors, OptionalConnectionName);

	// Collect components from each DTMI
	for (const FString& QueryDtmi : DtmisToQuery)
	{
		TArray<FTTcDtdlComponentType> ModelComponents = Conn->Db->DtdlComponent->ParentDtmi->Filter(QueryDtmi);
		Components.Append(ModelComponents);
	}

	return Components;
}

bool UDtdlHelperFunctionLibrary::ModelHasComponent(
	const FString& Dtmi,
	const FString& ComponentName,
	bool bIncludeAncestors,
	const FString& OptionalConnectionName)
{
	TArray<FTTcDtdlComponentType> Components = GetAllComponentsForModel(Dtmi, bIncludeAncestors, OptionalConnectionName);

	for (const FTTcDtdlComponentType& Component : Components)
	{
		if (Component.Name == ComponentName)
		{
			return true;
		}
	}

	return false;
}

// ============================================================================
// Private Helper Functions
// ============================================================================

TArray<FString> UDtdlHelperFunctionLibrary::GetDtmisToQuery(
	const FString& Dtmi,
	bool bIncludeAncestors,
	const FString& OptionalConnectionName)
{
	if (bIncludeAncestors)
	{
		// Get all ancestors (including self at depth 0)
		return GetModelAncestors(Dtmi, OptionalConnectionName);
	}
	else
	{
		// Just the model itself
		TArray<FString> Result;
		Result.Add(Dtmi);
		return Result;
	}
}

// ============================================================================
// Property With Source Functions
// ============================================================================

bool UDtdlHelperFunctionLibrary::GetPropertyWithSource(
	const FString& Dtmi,
	const FString& PropertyName,
	bool bIncludeAncestors,
	FPropertyWithSource& OutPropertyWithSource,
	const FString& OptionalConnectionName)
{
	UTTcDbConnection* Conn = FSTDBHelperUtilities::GetCoreConnection(OptionalConnectionName);
	if (!Conn || !Conn->Db || !Conn->Db->DtdlProperty || !Conn->Db->DtdlInheritanceChain)
	{
		return false;
	}

	// Get chain entries sorted by depth (closest first)
	TArray<FTTcDtdlInheritanceChainType> ChainEntries = Conn->Db->DtdlInheritanceChain->ChildDtmi->Filter(Dtmi);
	ChainEntries.Sort([](const FTTcDtdlInheritanceChainType& A, const FTTcDtdlInheritanceChainType& B)
	{
		return A.Depth < B.Depth;
	});

	// Search through ancestors in order (closest first)
	for (const FTTcDtdlInheritanceChainType& Entry : ChainEntries)
	{
		// Skip ancestors if not requested and this isn't the model itself
		if (!bIncludeAncestors && Entry.Depth > 0)
		{
			break;
		}

		TArray<FTTcDtdlPropertyType> Properties = Conn->Db->DtdlProperty->ParentDtmi->Filter(Entry.AncestorDtmi);
		for (const FTTcDtdlPropertyType& Prop : Properties)
		{
			if (Prop.Name == PropertyName)
			{
				OutPropertyWithSource.Property = Prop;
				OutPropertyWithSource.SourceDtmi = Entry.AncestorDtmi;
				OutPropertyWithSource.Depth = Entry.Depth;
				return true;
			}
		}
	}

	return false;
}

TArray<FPropertyWithSource> UDtdlHelperFunctionLibrary::GetAllPropertiesWithSources(
	const FString& Dtmi,
	bool bIncludeAncestors,
	const FString& OptionalConnectionName)
{
	TArray<FPropertyWithSource> Result;

	UTTcDbConnection* Conn = FSTDBHelperUtilities::GetCoreConnection(OptionalConnectionName);
	if (!Conn || !Conn->Db || !Conn->Db->DtdlProperty || !Conn->Db->DtdlInheritanceChain)
	{
		return Result;
	}

	// Get chain entries sorted by depth
	TArray<FTTcDtdlInheritanceChainType> ChainEntries = Conn->Db->DtdlInheritanceChain->ChildDtmi->Filter(Dtmi);
	ChainEntries.Sort([](const FTTcDtdlInheritanceChainType& A, const FTTcDtdlInheritanceChainType& B)
	{
		return A.Depth < B.Depth;
	});

	// Collect properties from each ancestor
	for (const FTTcDtdlInheritanceChainType& Entry : ChainEntries)
	{
		// Skip ancestors if not requested and this isn't the model itself
		if (!bIncludeAncestors && Entry.Depth > 0)
		{
			break;
		}

		TArray<FTTcDtdlPropertyType> Properties = Conn->Db->DtdlProperty->ParentDtmi->Filter(Entry.AncestorDtmi);
		for (const FTTcDtdlPropertyType& Prop : Properties)
		{
			FPropertyWithSource PropWithSource;
			PropWithSource.Property = Prop;
			PropWithSource.SourceDtmi = Entry.AncestorDtmi;
			PropWithSource.Depth = Entry.Depth;
			Result.Add(PropWithSource);
		}
	}

	return Result;
}

// ============================================================================
// Telemetry With Source Functions
// ============================================================================

bool UDtdlHelperFunctionLibrary::GetTelemetryWithSource(
	const FString& Dtmi,
	const FString& TelemetryName,
	bool bIncludeAncestors,
	FTelemetryWithSource& OutTelemetryWithSource,
	const FString& OptionalConnectionName)
{
	UTTcDbConnection* Conn = FSTDBHelperUtilities::GetCoreConnection(OptionalConnectionName);
	if (!Conn || !Conn->Db || !Conn->Db->DtdlTelemetry || !Conn->Db->DtdlInheritanceChain)
	{
		return false;
	}

	// Get chain entries sorted by depth (closest first)
	TArray<FTTcDtdlInheritanceChainType> ChainEntries = Conn->Db->DtdlInheritanceChain->ChildDtmi->Filter(Dtmi);
	ChainEntries.Sort([](const FTTcDtdlInheritanceChainType& A, const FTTcDtdlInheritanceChainType& B)
	{
		return A.Depth < B.Depth;
	});

	// Search through ancestors in order (closest first)
	for (const FTTcDtdlInheritanceChainType& Entry : ChainEntries)
	{
		// Skip ancestors if not requested and this isn't the model itself
		if (!bIncludeAncestors && Entry.Depth > 0)
		{
			break;
		}

		TArray<FTTcDtdlTelemetryType> Telemetries = Conn->Db->DtdlTelemetry->ParentDtmi->Filter(Entry.AncestorDtmi);
		for (const FTTcDtdlTelemetryType& Telemetry : Telemetries)
		{
			if (Telemetry.Name == TelemetryName)
			{
				OutTelemetryWithSource.Telemetry = Telemetry;
				OutTelemetryWithSource.SourceDtmi = Entry.AncestorDtmi;
				OutTelemetryWithSource.Depth = Entry.Depth;
				return true;
			}
		}
	}

	return false;
}

TArray<FTelemetryWithSource> UDtdlHelperFunctionLibrary::GetAllTelemetryWithSources(
	const FString& Dtmi,
	bool bIncludeAncestors,
	const FString& OptionalConnectionName)
{
	TArray<FTelemetryWithSource> Result;

	UTTcDbConnection* Conn = FSTDBHelperUtilities::GetCoreConnection(OptionalConnectionName);
	if (!Conn || !Conn->Db || !Conn->Db->DtdlTelemetry || !Conn->Db->DtdlInheritanceChain)
	{
		return Result;
	}

	// Get chain entries sorted by depth
	TArray<FTTcDtdlInheritanceChainType> ChainEntries = Conn->Db->DtdlInheritanceChain->ChildDtmi->Filter(Dtmi);
	ChainEntries.Sort([](const FTTcDtdlInheritanceChainType& A, const FTTcDtdlInheritanceChainType& B)
	{
		return A.Depth < B.Depth;
	});

	// Collect telemetry from each ancestor
	for (const FTTcDtdlInheritanceChainType& Entry : ChainEntries)
	{
		// Skip ancestors if not requested and this isn't the model itself
		if (!bIncludeAncestors && Entry.Depth > 0)
		{
			break;
		}

		TArray<FTTcDtdlTelemetryType> Telemetries = Conn->Db->DtdlTelemetry->ParentDtmi->Filter(Entry.AncestorDtmi);
		for (const FTTcDtdlTelemetryType& Telemetry : Telemetries)
		{
			FTelemetryWithSource TelemetryWithSource;
			TelemetryWithSource.Telemetry = Telemetry;
			TelemetryWithSource.SourceDtmi = Entry.AncestorDtmi;
			TelemetryWithSource.Depth = Entry.Depth;
			Result.Add(TelemetryWithSource);
		}
	}

	return Result;
}

// ============================================================================
// Relationship With Source Functions
// ============================================================================

bool UDtdlHelperFunctionLibrary::GetRelationshipWithSource(
	const FString& Dtmi,
	const FString& RelationshipName,
	bool bIncludeAncestors,
	FRelationshipWithSource& OutRelationshipWithSource,
	const FString& OptionalConnectionName)
{
	UTTcDbConnection* Conn = FSTDBHelperUtilities::GetCoreConnection(OptionalConnectionName);
	if (!Conn || !Conn->Db || !Conn->Db->DtdlRelationship || !Conn->Db->DtdlInheritanceChain)
	{
		return false;
	}

	// Get chain entries sorted by depth (closest first)
	TArray<FTTcDtdlInheritanceChainType> ChainEntries = Conn->Db->DtdlInheritanceChain->ChildDtmi->Filter(Dtmi);
	ChainEntries.Sort([](const FTTcDtdlInheritanceChainType& A, const FTTcDtdlInheritanceChainType& B)
	{
		return A.Depth < B.Depth;
	});

	// Search through ancestors in order (closest first)
	for (const FTTcDtdlInheritanceChainType& Entry : ChainEntries)
	{
		// Skip ancestors if not requested and this isn't the model itself
		if (!bIncludeAncestors && Entry.Depth > 0)
		{
			break;
		}

		TArray<FTTcDtdlRelationshipType> Relationships = Conn->Db->DtdlRelationship->ParentDtmi->Filter(Entry.AncestorDtmi);
		for (const FTTcDtdlRelationshipType& Relationship : Relationships)
		{
			if (Relationship.Name == RelationshipName)
			{
				OutRelationshipWithSource.Relationship = Relationship;
				OutRelationshipWithSource.SourceDtmi = Entry.AncestorDtmi;
				OutRelationshipWithSource.Depth = Entry.Depth;
				return true;
			}
		}
	}

	return false;
}

TArray<FRelationshipWithSource> UDtdlHelperFunctionLibrary::GetAllRelationshipsWithSources(
	const FString& Dtmi,
	bool bIncludeAncestors,
	const FString& OptionalConnectionName)
{
	TArray<FRelationshipWithSource> Result;

	UTTcDbConnection* Conn = FSTDBHelperUtilities::GetCoreConnection(OptionalConnectionName);
	if (!Conn || !Conn->Db || !Conn->Db->DtdlRelationship || !Conn->Db->DtdlInheritanceChain)
	{
		return Result;
	}

	// Get chain entries sorted by depth
	TArray<FTTcDtdlInheritanceChainType> ChainEntries = Conn->Db->DtdlInheritanceChain->ChildDtmi->Filter(Dtmi);
	ChainEntries.Sort([](const FTTcDtdlInheritanceChainType& A, const FTTcDtdlInheritanceChainType& B)
	{
		return A.Depth < B.Depth;
	});

	// Collect relationships from each ancestor
	for (const FTTcDtdlInheritanceChainType& Entry : ChainEntries)
	{
		// Skip ancestors if not requested and this isn't the model itself
		if (!bIncludeAncestors && Entry.Depth > 0)
		{
			break;
		}

		TArray<FTTcDtdlRelationshipType> Relationships = Conn->Db->DtdlRelationship->ParentDtmi->Filter(Entry.AncestorDtmi);
		for (const FTTcDtdlRelationshipType& Relationship : Relationships)
		{
			FRelationshipWithSource RelationshipWithSource;
			RelationshipWithSource.Relationship = Relationship;
			RelationshipWithSource.SourceDtmi = Entry.AncestorDtmi;
			RelationshipWithSource.Depth = Entry.Depth;
			Result.Add(RelationshipWithSource);
		}
	}

	return Result;
}

// ============================================================================
// Component With Source Functions
// ============================================================================

bool UDtdlHelperFunctionLibrary::GetComponentWithSource(
	const FString& Dtmi,
	const FString& ComponentName,
	bool bIncludeAncestors,
	FComponentWithSource& OutComponentWithSource,
	const FString& OptionalConnectionName)
{
	UTTcDbConnection* Conn = FSTDBHelperUtilities::GetCoreConnection(OptionalConnectionName);
	if (!Conn || !Conn->Db || !Conn->Db->DtdlComponent || !Conn->Db->DtdlInheritanceChain)
	{
		return false;
	}

	// Get chain entries sorted by depth (closest first)
	TArray<FTTcDtdlInheritanceChainType> ChainEntries = Conn->Db->DtdlInheritanceChain->ChildDtmi->Filter(Dtmi);
	ChainEntries.Sort([](const FTTcDtdlInheritanceChainType& A, const FTTcDtdlInheritanceChainType& B)
	{
		return A.Depth < B.Depth;
	});

	// Search through ancestors in order (closest first)
	for (const FTTcDtdlInheritanceChainType& Entry : ChainEntries)
	{
		// Skip ancestors if not requested and this isn't the model itself
		if (!bIncludeAncestors && Entry.Depth > 0)
		{
			break;
		}

		TArray<FTTcDtdlComponentType> Components = Conn->Db->DtdlComponent->ParentDtmi->Filter(Entry.AncestorDtmi);
		for (const FTTcDtdlComponentType& Component : Components)
		{
			if (Component.Name == ComponentName)
			{
				OutComponentWithSource.Component = Component;
				OutComponentWithSource.SourceDtmi = Entry.AncestorDtmi;
				OutComponentWithSource.Depth = Entry.Depth;
				return true;
			}
		}
	}

	return false;
}

TArray<FComponentWithSource> UDtdlHelperFunctionLibrary::GetAllComponentsWithSources(
	const FString& Dtmi,
	bool bIncludeAncestors,
	const FString& OptionalConnectionName)
{
	TArray<FComponentWithSource> Result;

	UTTcDbConnection* Conn = FSTDBHelperUtilities::GetCoreConnection(OptionalConnectionName);
	if (!Conn || !Conn->Db || !Conn->Db->DtdlComponent || !Conn->Db->DtdlInheritanceChain)
	{
		return Result;
	}

	// Get chain entries sorted by depth
	TArray<FTTcDtdlInheritanceChainType> ChainEntries = Conn->Db->DtdlInheritanceChain->ChildDtmi->Filter(Dtmi);
	ChainEntries.Sort([](const FTTcDtdlInheritanceChainType& A, const FTTcDtdlInheritanceChainType& B)
	{
		return A.Depth < B.Depth;
	});

	// Collect components from each ancestor
	for (const FTTcDtdlInheritanceChainType& Entry : ChainEntries)
	{
		// Skip ancestors if not requested and this isn't the model itself
		if (!bIncludeAncestors && Entry.Depth > 0)
		{
			break;
		}

		TArray<FTTcDtdlComponentType> Components = Conn->Db->DtdlComponent->ParentDtmi->Filter(Entry.AncestorDtmi);
		for (const FTTcDtdlComponentType& Component : Components)
		{
			FComponentWithSource ComponentWithSource;
			ComponentWithSource.Component = Component;
			ComponentWithSource.SourceDtmi = Entry.AncestorDtmi;
			ComponentWithSource.Depth = Entry.Depth;
			Result.Add(ComponentWithSource);
		}
	}

	return Result;
}

// ============================================================================
// Filtering and Validation Functions
// ============================================================================

TArray<FString> UDtdlHelperFunctionLibrary::FilterModelsCompatibleWith(
	const TArray<FString>& Dtmis,
	const FString& RequiredDtmi,
	const FString& OptionalConnectionName)
{
	TArray<FString> CompatibleDtmis;

	for (const FString& Dtmi : Dtmis)
	{
		if (IsModelCompatibleWith(Dtmi, RequiredDtmi, OptionalConnectionName))
		{
			CompatibleDtmis.Add(Dtmi);
		}
	}

	return CompatibleDtmis;
}

FString UDtdlHelperFunctionLibrary::GetClosestCommonAncestor(
	const FString& Dtmi1,
	const FString& Dtmi2,
	const FString& OptionalConnectionName)
{
	// Get ancestors for both models (sorted by depth, closest first)
	TArray<FString> Ancestors1 = GetModelAncestors(Dtmi1, OptionalConnectionName);
	TArray<FString> Ancestors2 = GetModelAncestors(Dtmi2, OptionalConnectionName);

	// Find the first common ancestor (sorted by depth means closest first)
	for (const FString& Ancestor1 : Ancestors1)
	{
		if (Ancestors2.Contains(Ancestor1))
		{
			return Ancestor1;
		}
	}

	return FString();
}

TArray<FString> UDtdlHelperFunctionLibrary::ValidateTwinProperties(
	const FString& Dtmi,
	const TArray<FString>& PropertyNames,
	const FString& OptionalConnectionName)
{
	TArray<FString> InvalidProperties;

	// Get all valid properties for the model
	TArray<FTTcDtdlPropertyType> ValidProperties = GetAllPropertiesForModel(Dtmi, true, OptionalConnectionName);

	// Build a set of valid property names for fast lookup
	TSet<FString> ValidPropertyNames;
	for (const FTTcDtdlPropertyType& Prop : ValidProperties)
	{
		ValidPropertyNames.Add(Prop.Name);
	}

	// Check each property name
	for (const FString& PropertyName : PropertyNames)
	{
		if (!ValidPropertyNames.Contains(PropertyName))
		{
			InvalidProperties.Add(PropertyName);
		}
	}

	return InvalidProperties;
}

// ============================================================================
// Hierarchy Visualization Functions
// ============================================================================

int32 UDtdlHelperFunctionLibrary::GetAncestorDepth(
	const FString& Dtmi,
	const FString& OptionalConnectionName)
{
	UTTcDbConnection* Conn = FSTDBHelperUtilities::GetCoreConnection(OptionalConnectionName);
	if (!Conn || !Conn->Db || !Conn->Db->DtdlInheritanceChain)
	{
		return 0;
	}

	TArray<FTTcDtdlInheritanceChainType> ChainEntries = Conn->Db->DtdlInheritanceChain->ChildDtmi->Filter(Dtmi);

	uint32 MaxDepth = 0;
	for (const FTTcDtdlInheritanceChainType& Entry : ChainEntries)
	{
		if (Entry.Depth > MaxDepth)
		{
			MaxDepth = Entry.Depth;
		}
	}

	return static_cast<int32>(MaxDepth);
}

int32 UDtdlHelperFunctionLibrary::GetDescendantsDepth(
	const FString& AncestorDtmi,
	const FString& OptionalConnectionName)
{
	UTTcDbConnection* Conn = FSTDBHelperUtilities::GetCoreConnection(OptionalConnectionName);
	if (!Conn || !Conn->Db || !Conn->Db->DtdlInheritanceChain)
	{
		return 0;
	}

	// Reverse lookup: find all models that have this as an ancestor
	TArray<FTTcDtdlInheritanceChainType> ChainEntries = Conn->Db->DtdlInheritanceChain->AncestorDtmi->Filter(AncestorDtmi);

	uint32 MaxDepth = 0;
	for (const FTTcDtdlInheritanceChainType& Entry : ChainEntries)
	{
		if (Entry.Depth > MaxDepth)
		{
			MaxDepth = Entry.Depth;
		}
	}

	return static_cast<int32>(MaxDepth);
}

TArray<FString> UDtdlHelperFunctionLibrary::GetRootAncestors(
	const FString& Dtmi,
	const FString& OptionalConnectionName)
{
	TArray<FString> RootAncestors;

	UTTcDbConnection* Conn = FSTDBHelperUtilities::GetCoreConnection(OptionalConnectionName);
	if (!Conn || !Conn->Db || !Conn->Db->DtdlInheritanceChain)
	{
		return RootAncestors;
	}

	// Get all ancestors
	TArray<FTTcDtdlInheritanceChainType> ChainEntries = Conn->Db->DtdlInheritanceChain->ChildDtmi->Filter(Dtmi);

	// Find ancestors that have no parents themselves (depth = 0 when queried as child)
	for (const FTTcDtdlInheritanceChainType& Entry : ChainEntries)
	{
		// Check if this ancestor is a root (has no parents of its own)
		TArray<FString> AncestorParents = GetDirectParents(Entry.AncestorDtmi, OptionalConnectionName);
		if (AncestorParents.Num() == 0)
		{
			RootAncestors.AddUnique(Entry.AncestorDtmi);
		}
	}

	return RootAncestors;
}

TArray<FString> UDtdlHelperFunctionLibrary::GetAllRootModels(
	const FString& OptionalConnectionName)
{
	TArray<FString> RootModels;

	UTTcDbConnection* Conn = FSTDBHelperUtilities::GetCoreConnection(OptionalConnectionName);
	if (!Conn || !Conn->Db || !Conn->Db->DtdlInterface)
	{
		return RootModels;
	}

	// Iterate through all interfaces and find those with no parents
	TArray<FTTcDtdlInterfaceType> AllInterfaces = Conn->Db->DtdlInterface->Iter();
	for (const FTTcDtdlInterfaceType& Interface : AllInterfaces)
	{
		TArray<FString> Parents = GetDirectParents(Interface.Dtmi, OptionalConnectionName);
		if (Parents.Num() == 0)
		{
			RootModels.Add(Interface.Dtmi);
		}
	}

	return RootModels;
}

TArray<FInheritanceTreeNode> UDtdlHelperFunctionLibrary::BuildInheritanceTree(
	const FString& RootDtmi,
	const FString& OptionalConnectionName)
{
	TArray<FInheritanceTreeNode> TreeNodes;

	UTTcDbConnection* Conn = FSTDBHelperUtilities::GetCoreConnection(OptionalConnectionName);
	if (!Conn || !Conn->Db || !Conn->Db->DtdlInheritanceChain || !Conn->Db->DtdlInterface)
	{
		return TreeNodes;
	}

	// BFS to build tree from root down
	TQueue<TPair<FString, int32>> Queue; // (DTMI, Depth)
	TSet<FString> Visited;

	Queue.Enqueue(TPair<FString, int32>(RootDtmi, 0));
	Visited.Add(RootDtmi);

	while (!Queue.IsEmpty())
	{
		TPair<FString, int32> Current;
		Queue.Dequeue(Current);

		FString CurrentDtmi = Current.Key;
		int32 CurrentDepth = Current.Value;

		// Create node
		FInheritanceTreeNode Node;
		Node.Dtmi = CurrentDtmi;
		Node.Depth = CurrentDepth;

		// Get display name from DtdlInterface if available
		FTTcDtdlInterfaceType Interface = Conn->Db->DtdlInterface->Dtmi->Find(CurrentDtmi);
		FTTcDtdlInterfaceType DefaultInterface;
		if (Interface != DefaultInterface)
		{
			// Find English display name in localization entries
			for (const FTTcStringMapType& Entry : Interface.DisplayName.Entries)
			{
				if (Entry.Key == TEXT("en"))
				{
					Node.DisplayName = Entry.Value;
					break;
				}
			}
			// Fallback: use first entry if no English found
			if (Node.DisplayName.IsEmpty() && Interface.DisplayName.Entries.Num() > 0)
			{
				Node.DisplayName = Interface.DisplayName.Entries[0].Value;
			}
		}

		// Find direct children (models that extend this one directly)
		TArray<FTTcDtdlInheritanceChainType> DescendantEntries = Conn->Db->DtdlInheritanceChain->AncestorDtmi->Filter(CurrentDtmi);
		for (const FTTcDtdlInheritanceChainType& Entry : DescendantEntries)
		{
			// Only direct children (depth = 1 from this ancestor's perspective)
			if (Entry.Depth == 1)
			{
				Node.Children.Add(Entry.ChildDtmi);

				// Add to queue if not visited
				if (!Visited.Contains(Entry.ChildDtmi))
				{
					Visited.Add(Entry.ChildDtmi);
					Queue.Enqueue(TPair<FString, int32>(Entry.ChildDtmi, CurrentDepth + 1));
				}
			}
		}

		TreeNodes.Add(Node);
	}

	return TreeNodes;
}
