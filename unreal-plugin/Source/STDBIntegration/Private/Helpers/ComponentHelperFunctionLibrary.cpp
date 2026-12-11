// Copyright 2026 Arvikasoft.
//
// Component instance queries against the core-module cache. Reads only: the
// twin_component rows for a twin, the dtdl_component schema they point at, and the
// twin_property / twin_telemetry_link rows scoped to one instance. Value lookups
// cover the four primitive tables most Blueprints ask for; use
// USTDBFunctionLibrary::GetTwinPrimitiveProperties(..., ComponentName) for the
// full typed set.

#include "Helpers/ComponentHelperFunctionLibrary.h"
#include "Helpers/STDBHelperUtilities.h"
#include "Helpers/DtdlHelperFunctionLibrary.h"

#include "ModuleBindings/TTcSpacetimeDBClient.g.h"
#include "ModuleBindings/Tables/TTcTwinComponentTable.g.h"
#include "ModuleBindings/Tables/TTcTwinPropertyTable.g.h"
#include "ModuleBindings/Tables/TTcTwinTelemetryLinkTable.g.h"
#include "ModuleBindings/Tables/TTcDtdlComponentTable.g.h"
#include "ModuleBindings/Tables/TTcDtdlInterfaceTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyDoubleTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyIntegerTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyBoolTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyStringTable.g.h"

namespace
{
	UTTcRemoteTables* CoreDb(const FString& OptionalConnectionName)
	{
		UTTcDbConnection* Conn = FSTDBHelperUtilities::GetCoreConnection(OptionalConnectionName);
		return Conn ? Conn->Db : nullptr;
	}
}

bool UComponentHelperFunctionLibrary::ParseComponentPath(const FString& Path, FString& OutComponentName, FString& OutItemName)
{
	return Path.Split(TEXT("."), &OutComponentName, &OutItemName);
}

// ============================================================================
// Category 1: Component Instance Queries
// ============================================================================

TArray<FTTcTwinComponentType> UComponentHelperFunctionLibrary::GetComponentsForTwin(
	const FString& TwinId,
	const FString& OptionalConnectionName)
{
	UTTcRemoteTables* Db = CoreDb(OptionalConnectionName);
	if (!Db || !Db->TwinComponent || !Db->TwinComponent->TwinId)
	{
		return {};
	}
	return Db->TwinComponent->TwinId->Filter(TwinId);
}

bool UComponentHelperFunctionLibrary::GetComponentByName(
	const FString& TwinId,
	const FString& ComponentName,
	FTTcTwinComponentType& OutComponent,
	const FString& OptionalConnectionName)
{
	for (const FTTcTwinComponentType& Comp : GetComponentsForTwin(TwinId, OptionalConnectionName))
	{
		if (Comp.ComponentName == ComponentName)
		{
			OutComponent = Comp;
			return true;
		}
	}
	return false;
}

bool UComponentHelperFunctionLibrary::HasComponent(
	const FString& TwinId,
	const FString& ComponentName,
	const FString& OptionalConnectionName)
{
	FTTcTwinComponentType Unused;
	return GetComponentByName(TwinId, ComponentName, Unused, OptionalConnectionName);
}

int32 UComponentHelperFunctionLibrary::GetComponentCount(
	const FString& TwinId,
	const FString& OptionalConnectionName)
{
	return GetComponentsForTwin(TwinId, OptionalConnectionName).Num();
}

TArray<FString> UComponentHelperFunctionLibrary::GetComponentNames(
	const FString& TwinId,
	const FString& OptionalConnectionName)
{
	TArray<FString> Names;
	for (const FTTcTwinComponentType& Comp : GetComponentsForTwin(TwinId, OptionalConnectionName))
	{
		Names.Add(Comp.ComponentName);
	}
	return Names;
}

// ============================================================================
// Category 2: Component Schema Resolution
// ============================================================================

bool UComponentHelperFunctionLibrary::GetComponentSchema(
	const FString& TwinId,
	const FString& ComponentName,
	FTTcDtdlComponentType& OutDtdlComponent,
	const FString& OptionalConnectionName)
{
	FTTcTwinComponentType Comp;
	if (!GetComponentByName(TwinId, ComponentName, Comp, OptionalConnectionName))
	{
		return false;
	}
	UTTcRemoteTables* Db = CoreDb(OptionalConnectionName);
	if (!Db || !Db->DtdlComponent || !Db->DtdlComponent->Id)
	{
		return false;
	}
	OutDtdlComponent = Db->DtdlComponent->Id->Find(Comp.DtdlComponentId);
	return OutDtdlComponent.Id != 0;
}

bool UComponentHelperFunctionLibrary::GetComponentSchemaInterface(
	const FString& TwinId,
	const FString& ComponentName,
	FTTcDtdlInterfaceType& OutDtdlInterface,
	const FString& OptionalConnectionName)
{
	const FString SchemaDtmi = GetComponentSchemaDtmi(TwinId, ComponentName, OptionalConnectionName);
	UTTcRemoteTables* Db = CoreDb(OptionalConnectionName);
	if (SchemaDtmi.IsEmpty() || !Db || !Db->DtdlInterface || !Db->DtdlInterface->Dtmi)
	{
		return false;
	}
	OutDtdlInterface = Db->DtdlInterface->Dtmi->Find(SchemaDtmi);
	return !OutDtdlInterface.Dtmi.IsEmpty();
}

FString UComponentHelperFunctionLibrary::GetComponentSchemaDtmi(
	const FString& TwinId,
	const FString& ComponentName,
	const FString& OptionalConnectionName)
{
	FTTcDtdlComponentType Schema;
	return GetComponentSchema(TwinId, ComponentName, Schema, OptionalConnectionName) ? Schema.SchemaDtmi : FString();
}

TArray<FTTcDtdlPropertyType> UComponentHelperFunctionLibrary::GetComponentPropertyDefinitions(
	const FString& TwinId,
	const FString& ComponentName,
	const FString& OptionalConnectionName)
{
	const FString SchemaDtmi = GetComponentSchemaDtmi(TwinId, ComponentName, OptionalConnectionName);
	if (SchemaDtmi.IsEmpty())
	{
		return {};
	}
	return UDtdlHelperFunctionLibrary::GetAllPropertiesForModel(SchemaDtmi, true, OptionalConnectionName);
}

// ============================================================================
// Category 3: Component Property Queries
// ============================================================================

TArray<FTTcTwinPropertyType> UComponentHelperFunctionLibrary::GetComponentProperties(
	const FString& TwinId,
	const FString& ComponentName,
	const FString& OptionalConnectionName)
{
	FTTcTwinComponentType Comp;
	UTTcRemoteTables* Db = CoreDb(OptionalConnectionName);
	if (!GetComponentByName(TwinId, ComponentName, Comp, OptionalConnectionName)
		|| !Db || !Db->TwinProperty || !Db->TwinProperty->TwinId)
	{
		return {};
	}
	TArray<FTTcTwinPropertyType> Result;
	for (const FTTcTwinPropertyType& Prop : Db->TwinProperty->TwinId->Filter(TwinId))
	{
		if (Prop.ComponentInstanceId.IsSet() && Prop.ComponentInstanceId.Value == Comp.Id)
		{
			Result.Add(Prop);
		}
	}
	return Result;
}

bool UComponentHelperFunctionLibrary::GetComponentPropertyByName(
	const FString& TwinId,
	const FString& ComponentName,
	const FString& PropertyName,
	FTTcTwinPropertyType& OutProperty,
	const FString& OptionalConnectionName)
{
	for (const FTTcTwinPropertyType& Prop : GetComponentProperties(TwinId, ComponentName, OptionalConnectionName))
	{
		if (Prop.Name == PropertyName)
		{
			OutProperty = Prop;
			return true;
		}
	}
	return false;
}

bool UComponentHelperFunctionLibrary::HasComponentProperty(
	const FString& TwinId,
	const FString& ComponentName,
	const FString& PropertyName,
	const FString& OptionalConnectionName)
{
	FTTcTwinPropertyType Unused;
	return GetComponentPropertyByName(TwinId, ComponentName, PropertyName, Unused, OptionalConnectionName);
}

int32 UComponentHelperFunctionLibrary::GetComponentPropertyCount(
	const FString& TwinId,
	const FString& ComponentName,
	const FString& OptionalConnectionName)
{
	return GetComponentProperties(TwinId, ComponentName, OptionalConnectionName).Num();
}

// ============================================================================
// Category 4: Component Property Values
// ============================================================================

namespace
{
	// Resolves "<component>.<property>" to the twin_property PropertyId that keys
	// the primitive_property_* rows. 0 = not found.
	uint64 ResolvePropertyId(const FString& TwinId, const FString& PropertyPath, const FString& OptionalConnectionName)
	{
		FString ComponentName, PropertyName;
		if (!PropertyPath.Split(TEXT("."), &ComponentName, &PropertyName))
		{
			return 0;
		}
		FTTcTwinPropertyType Prop;
		return UComponentHelperFunctionLibrary::GetComponentPropertyByName(TwinId, ComponentName, PropertyName, Prop, OptionalConnectionName)
			? Prop.PropertyId : 0;
	}
}

FString UComponentHelperFunctionLibrary::GetComponentPropertyValueAsString(
	const FString& TwinId,
	const FString& PropertyPath,
	const FString& OptionalConnectionName)
{
	bool bOk = false;
	const FString S = [&]() -> FString
	{
		const uint64 PropertyId = ResolvePropertyId(TwinId, PropertyPath, OptionalConnectionName);
		UTTcRemoteTables* Db = CoreDb(OptionalConnectionName);
		if (PropertyId == 0 || !Db || !Db->PrimitivePropertyString || !Db->PrimitivePropertyString->PropertyId)
		{
			return FString();
		}
		return Db->PrimitivePropertyString->PropertyId->Find(PropertyId).Value;
	}();
	if (!S.IsEmpty()) return S;

	const double D = GetComponentPropertyValueDouble(TwinId, PropertyPath, bOk, OptionalConnectionName);
	if (bOk) return FString::SanitizeFloat(D);
	const int64 I = GetComponentPropertyValueInteger(TwinId, PropertyPath, bOk, OptionalConnectionName);
	if (bOk) return FString::Printf(TEXT("%lld"), I);
	const bool B = GetComponentPropertyValueBool(TwinId, PropertyPath, bOk, OptionalConnectionName);
	if (bOk) return B ? TEXT("true") : TEXT("false");
	return FString();
}

double UComponentHelperFunctionLibrary::GetComponentPropertyValueDouble(
	const FString& TwinId,
	const FString& PropertyPath,
	bool& bSuccess,
	const FString& OptionalConnectionName)
{
	bSuccess = false;
	const uint64 PropertyId = ResolvePropertyId(TwinId, PropertyPath, OptionalConnectionName);
	UTTcRemoteTables* Db = CoreDb(OptionalConnectionName);
	if (PropertyId == 0 || !Db || !Db->PrimitivePropertyDouble || !Db->PrimitivePropertyDouble->PropertyId)
	{
		return 0.0;
	}
	const FTTcPrimitivePropertyDoubleType Row = Db->PrimitivePropertyDouble->PropertyId->Find(PropertyId);
	bSuccess = Row.PropertyId == PropertyId;
	return Row.Value;
}

int64 UComponentHelperFunctionLibrary::GetComponentPropertyValueInteger(
	const FString& TwinId,
	const FString& PropertyPath,
	bool& bSuccess,
	const FString& OptionalConnectionName)
{
	bSuccess = false;
	const uint64 PropertyId = ResolvePropertyId(TwinId, PropertyPath, OptionalConnectionName);
	UTTcRemoteTables* Db = CoreDb(OptionalConnectionName);
	if (PropertyId == 0 || !Db || !Db->PrimitivePropertyInteger || !Db->PrimitivePropertyInteger->PropertyId)
	{
		return 0;
	}
	const FTTcPrimitivePropertyIntegerType Row = Db->PrimitivePropertyInteger->PropertyId->Find(PropertyId);
	bSuccess = Row.PropertyId == PropertyId;
	return Row.Value;
}

bool UComponentHelperFunctionLibrary::GetComponentPropertyValueBool(
	const FString& TwinId,
	const FString& PropertyPath,
	bool& bSuccess,
	const FString& OptionalConnectionName)
{
	bSuccess = false;
	const uint64 PropertyId = ResolvePropertyId(TwinId, PropertyPath, OptionalConnectionName);
	UTTcRemoteTables* Db = CoreDb(OptionalConnectionName);
	if (PropertyId == 0 || !Db || !Db->PrimitivePropertyBool || !Db->PrimitivePropertyBool->PropertyId)
	{
		return false;
	}
	const FTTcPrimitivePropertyBoolType Row = Db->PrimitivePropertyBool->PropertyId->Find(PropertyId);
	bSuccess = Row.PropertyId == PropertyId;
	return Row.Value;
}

// ============================================================================
// Category 5: Bulk Operations
// ============================================================================

TMap<FString, FTTcTwinPropertyArray> UComponentHelperFunctionLibrary::GetAllComponentPropertiesForTwin(
	const FString& TwinId,
	const FString& OptionalConnectionName)
{
	TMap<FString, FTTcTwinPropertyArray> Result;
	for (const FTTcTwinComponentType& Comp : GetComponentsForTwin(TwinId, OptionalConnectionName))
	{
		Result.FindOrAdd(Comp.ComponentName).Properties = GetComponentProperties(TwinId, Comp.ComponentName, OptionalConnectionName);
	}
	return Result;
}

// ============================================================================
// Category 6: Component Telemetry
// ============================================================================

TArray<FTTcTwinTelemetryLinkType> UComponentHelperFunctionLibrary::GetComponentTelemetryLinks(
	const FString& TwinId,
	const FString& ComponentName,
	const FString& OptionalConnectionName)
{
	FTTcTwinComponentType Comp;
	UTTcRemoteTables* Db = CoreDb(OptionalConnectionName);
	if (!GetComponentByName(TwinId, ComponentName, Comp, OptionalConnectionName)
		|| !Db || !Db->TwinTelemetryLink || !Db->TwinTelemetryLink->TwinId)
	{
		return {};
	}
	TArray<FTTcTwinTelemetryLinkType> Result;
	for (const FTTcTwinTelemetryLinkType& Link : Db->TwinTelemetryLink->TwinId->Filter(TwinId))
	{
		if (Link.ComponentInstanceId.IsSet() && Link.ComponentInstanceId.Value == Comp.Id)
		{
			Result.Add(Link);
		}
	}
	return Result;
}

bool UComponentHelperFunctionLibrary::GetComponentTelemetryLinkByName(
	const FString& TwinId,
	const FString& ComponentName,
	const FString& TelemetryName,
	FTTcTwinTelemetryLinkType& OutLink,
	const FString& OptionalConnectionName)
{
	for (const FTTcTwinTelemetryLinkType& Link : GetComponentTelemetryLinks(TwinId, ComponentName, OptionalConnectionName))
	{
		if (Link.TelemetryName == TelemetryName)
		{
			OutLink = Link;
			return true;
		}
	}
	return false;
}

bool UComponentHelperFunctionLibrary::HasComponentTelemetry(
	const FString& TwinId,
	const FString& ComponentName,
	const FString& TelemetryName,
	const FString& OptionalConnectionName)
{
	FTTcTwinTelemetryLinkType Unused;
	return GetComponentTelemetryLinkByName(TwinId, ComponentName, TelemetryName, Unused, OptionalConnectionName);
}

FString UComponentHelperFunctionLibrary::GetComponentTelemetryStreamName(
	const FString& TwinId,
	const FString& TelemetryPath,
	const FString& OptionalConnectionName)
{
	FString ComponentName, TelemetryName;
	FTTcTwinTelemetryLinkType Link;
	if (!ParseComponentPath(TelemetryPath, ComponentName, TelemetryName)
		|| !GetComponentTelemetryLinkByName(TwinId, ComponentName, TelemetryName, Link, OptionalConnectionName))
	{
		return FString();
	}
	return Link.StreamName;
}

TArray<FTTcDtdlTelemetryType> UComponentHelperFunctionLibrary::GetComponentTelemetryDefinitions(
	const FString& TwinId,
	const FString& ComponentName,
	const FString& OptionalConnectionName)
{
	const FString SchemaDtmi = GetComponentSchemaDtmi(TwinId, ComponentName, OptionalConnectionName);
	if (SchemaDtmi.IsEmpty())
	{
		return {};
	}
	return UDtdlHelperFunctionLibrary::GetAllTelemetryForModel(SchemaDtmi, true, OptionalConnectionName);
}

TMap<FString, FTTcTwinTelemetryLinkArray> UComponentHelperFunctionLibrary::GetAllComponentTelemetryForTwin(
	const FString& TwinId,
	const FString& OptionalConnectionName)
{
	TMap<FString, FTTcTwinTelemetryLinkArray> Result;
	for (const FTTcTwinComponentType& Comp : GetComponentsForTwin(TwinId, OptionalConnectionName))
	{
		Result.FindOrAdd(Comp.ComponentName).Links = GetComponentTelemetryLinks(TwinId, Comp.ComponentName, OptionalConnectionName);
	}
	return Result;
}
