// Copyright 2026 Arvikasoft.

#include "STDBPropertyEventHandler.h"
#include "STDBSubscriptionManager.h"
#include "TurboTwinListener.h"
#include "Components/Widget.h"
#include "ModuleBindings/Tables/TTcDtdlPropertyTable.g.h"
#include "ModuleBindings/Tables/TTcTwinPropertyTable.g.h"
#include "ModuleBindings/Tables/TTcTwinComponentTable.g.h"
#include "ModuleBindings/Types/TTcComplexValueType.g.h"

// Property value tables, read row-by-row by ReplayTwinPropertiesToListener. The forward
// declarations in TTcSpacetimeDBClient.g.h are not enough to reach the TwinId index.
#include "ModuleBindings/Tables/TTcPrimitivePropertyBoolTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyByteTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyBytesTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyDateTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyDateTimeTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyDecimalTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyDoubleTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyDurationTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyFloatTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyIntegerTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyLongTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyShortTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyStringTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyTimeTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyUnsignedByteTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyUnsignedIntegerTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyUnsignedLongTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyUnsignedShortTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyUuidTable.g.h"
#include "ModuleBindings/Tables/TTcComplexPropertyTable.g.h"

// --- Macro to generate handler IMPLEMENTATIONS ---
// This macro is correct and safe to use in the .cpp file.
#define IMPLEMENT_PRIMITIVE_PROPERTY_HANDLERS(DataType, PropertyValueField) \
void USTDBPropertyEventHandler::Handle##DataType##Insert(const FTTcEventContext& Context, const FTTc##DataType##Type& NewRow) \
{ \
    UE_LOG(LogTemp, Verbose, TEXT("[PropFlow] %s INSERT received - TwinId='%s', PropertyId=%llu"), TEXT(#DataType), *NewRow.TwinId, NewRow.PropertyId); \
    if (!this->OwnerManager) { UE_LOG(LogTemp, Error, TEXT("[PropFlow] Handler %s (Insert): OwnerManager is NULL!"), TEXT(#DataType)); return; } \
    FName PropertyName = GetPropertyNameFromTwinPropertyId(NewRow.PropertyId); \
    UE_LOG(LogTemp, Verbose, TEXT("[PropFlow] %s INSERT - Resolved PropertyName='%s'"), TEXT(#DataType), *PropertyName.ToString()); \
    this->DispatchUpdate(NewRow.TwinId, FTTc##DataType##Type::StaticStruct(), PropertyName, &NewRow, false); \
} \
void USTDBPropertyEventHandler::Handle##DataType##Update(const FTTcEventContext& Context, const FTTc##DataType##Type& OldRow, const FTTc##DataType##Type& NewRow) \
{ \
    UE_LOG(LogTemp, Verbose, TEXT("[PropFlow] %s UPDATE received - TwinId='%s', PropertyId=%llu"), TEXT(#DataType), *NewRow.TwinId, NewRow.PropertyId); \
    if (!this->OwnerManager) { UE_LOG(LogTemp, Error, TEXT("[PropFlow] Handler %s (Update): OwnerManager is NULL!"), TEXT(#DataType)); return; } \
    FName PropertyName = GetPropertyNameFromTwinPropertyId(NewRow.PropertyId); \
    UE_LOG(LogTemp, Verbose, TEXT("[PropFlow] %s UPDATE - Resolved PropertyName='%s'"), TEXT(#DataType), *PropertyName.ToString()); \
    this->DispatchUpdate(NewRow.TwinId, FTTc##DataType##Type::StaticStruct(), PropertyName, &NewRow, false); \
} \
void USTDBPropertyEventHandler::Handle##DataType##Delete(const FTTcEventContext& Context, const FTTc##DataType##Type& DeletedRow) \
{ \
    UE_LOG(LogTemp, Verbose, TEXT("[PropFlow] %s DELETE received - TwinId='%s', PropertyId=%llu"), TEXT(#DataType), *DeletedRow.TwinId, DeletedRow.PropertyId); \
    if (!this->OwnerManager) { UE_LOG(LogTemp, Error, TEXT("[PropFlow] Handler %s (Delete): OwnerManager is NULL!"), TEXT(#DataType)); return; } \
    FName PropertyName = GetPropertyNameFromTwinPropertyId(DeletedRow.PropertyId); \
    UE_LOG(LogTemp, Verbose, TEXT("[PropFlow] %s DELETE - Resolved PropertyName='%s'"), TEXT(#DataType), *PropertyName.ToString()); \
    this->DispatchUpdate(DeletedRow.TwinId, FTTc##DataType##Type::StaticStruct(), PropertyName, &DeletedRow, true); \
}

// --- Initialize Function ---
void USTDBPropertyEventHandler::Initialize(USTDBSubscriptionManager* InOwnerManager)
{
    OwnerManager = InOwnerManager;
}

// --- Private Helper: Get Name from ID ---
// PropertyId from primitive_property_* tables references twin_property.PropertyId (NOT dtdl_property.Id).
// The twin_property row carries the human-readable Name field.
FName USTDBPropertyEventHandler::GetPropertyNameFromTwinPropertyId(uint64 PropertyId)
{
    FName PropertyName = FName(TEXT("UnknownProperty")); // Default
    bool PropertyFound = false;
    if (OwnerManager)
    {
        UTTcRemoteTables* DatabaseCache = OwnerManager->GetDatabaseCache();
        if (DatabaseCache && DatabaseCache->TwinProperty && DatabaseCache->TwinProperty->PropertyId)
        {
            const FTTcTwinPropertyType FoundProp = DatabaseCache->TwinProperty->PropertyId->Find(PropertyId);
            if (!FoundProp.Name.IsEmpty())
            {
                FString Name = FoundProp.Name;
                // A component-scoped row reports the content path "<component>.<property>",
                // the same shape the update_property_* reducers accept, so a listener can
                // tell a component's `value` from the twin's own `value`.
                if (FoundProp.ComponentInstanceId.IsSet() && DatabaseCache->TwinComponent && DatabaseCache->TwinComponent->Id)
                {
                    const FTTcTwinComponentType Comp = DatabaseCache->TwinComponent->Id->Find(FoundProp.ComponentInstanceId.Value);
                    if (!Comp.ComponentName.IsEmpty())
                    {
                        Name = Comp.ComponentName + TEXT(".") + Name;
                    }
                }
                PropertyName = FName(Name);
                PropertyFound = true;
            }
        }
    }
    if (!PropertyFound)
    {
        // Expected cache miss: a property value row arrived for a PropertyId whose
        // twin_property definition isn't subscribed/synced (normal with per-twin /
        // on-demand subscriptions). Handled gracefully via the "UnknownProperty"
        // fallback, so this is Verbose, not an error.
        UE_LOG(LogTemp, Verbose, TEXT("GetPropertyNameFromTwinPropertyId: Could not find twin property name for ID %llu"), PropertyId);
    }
    return PropertyName;
}

void USTDBPropertyEventHandler::DispatchUpdate(const FString& TwinId, const UStruct* DataType, const FName& PropertyName, const void* DataPtr, bool bIsDelete)
{
    UE_LOG(LogTemp, Verbose, TEXT("[PropFlow] DispatchUpdate START - TwinId='%s', Property='%s', Type='%s', IsDelete=%s"),
        *TwinId, *PropertyName.ToString(), *DataType->GetName(), bIsDelete ? TEXT("true") : TEXT("false"));

    if (!OwnerManager)
    {
        UE_LOG(LogTemp, Error, TEXT("[PropFlow] DispatchUpdate ABORT - OwnerManager is NULL"));
        return;
    }

    // Use unified listener registry - O(1) lookup for all listener types
    // TODO: Pass Dtmi for TwinsByModelType support (requires looking up twin's model)
    TArray<UObject*> Targets = OwnerManager->GetTwinUpdateListeners(TwinId);

    // Also check legacy registries for backward compatibility
    // TwinActorRegistry
    if (TWeakObjectPtr<AActor>* ActorPtr = OwnerManager->TwinActorRegistry.Find(TwinId))
    {
        if (ActorPtr->IsValid())
        {
            Targets.AddUnique(ActorPtr->Get());
        }
    }

    // RegisteredWidgets (legacy O(n) scan - will be removed after migration)
    // The filter comes from the manager so an externally registered widget (one that supplied
    // its TwinId at registration instead of overriding GetSubscriptionFilter) still matches.
    for (UWidget* Widget : OwnerManager->RegisteredWidgets)
    {
        if (Widget && Widget->GetClass()->ImplementsInterface(UTurboTwinListener::StaticClass()))
        {
            if (OwnerManager->DoesEffectiveFilterMatch(Widget, TwinId))
            {
                Targets.AddUnique(Widget);
            }
        }
    }

    if (Targets.Num() == 0)
    {
        UE_LOG(LogTemp, Verbose, TEXT("[PropFlow] DispatchUpdate - No listeners for TwinId='%s'"), *TwinId);
        return;
    }

    UE_LOG(LogTemp, Verbose, TEXT("[PropFlow] Dispatching to %d listener(s): Twin='%s', Property='%s', Type='%s'"),
        Targets.Num(), *TwinId, *PropertyName.ToString(), *DataType->GetName());

    // Dispatch to all matching targets
    for (UObject* Target : Targets)
    {
        UE_LOG(LogTemp, Verbose, TEXT("[PropFlow] Calling handler on target '%s' (class: %s)"),
            *Target->GetName(), *Target->GetClass()->GetName());

        if (bIsDelete)
        {
            UE_LOG(LogTemp, Verbose, TEXT("[PropFlow]   -> DELETE handler (TODO: implement)"));
            continue;
        }

        DispatchPropertyValueToListener(Target, TwinId, DataType, PropertyName, DataPtr);
    }

    UE_LOG(LogTemp, Verbose, TEXT("[PropFlow] DispatchUpdate COMPLETE - dispatched to %d targets"), Targets.Num());
}

void USTDBPropertyEventHandler::DispatchPropertyValueToListener(UObject* Target, const FString& TwinId, const UStruct* DataType, const FName& PropertyName, const void* DataPtr)
{
    if (!IsValid(Target) || !DataType || !DataPtr)
    {
        return;
    }

    if (!Target->GetClass()->ImplementsInterface(UTurboTwinListener::StaticClass()))
    {
        return;
    }

    {
        // Check types and call the correct update handler via ITurboTwinListener interface
        // TwinId is passed as first parameter to all callbacks for broadcast listener support
        if (DataType == FTTcPrimitivePropertyBoolType::StaticStruct()) {
            const FTTcPrimitivePropertyBoolType* Data = static_cast<const FTTcPrimitivePropertyBoolType*>(DataPtr);
            UE_LOG(LogTemp, Verbose, TEXT("[PropFlow]   -> Calling OnBoolPropertyChanged('%s', '%s', %s)"),
                *TwinId, *PropertyName.ToString(), Data->Value ? TEXT("true") : TEXT("false"));
            ITurboTwinListener::Execute_OnBoolPropertyChanged(Target, TwinId, PropertyName, Data->Value);
        }
        else if (DataType == FTTcPrimitivePropertyByteType::StaticStruct()) {
            const FTTcPrimitivePropertyByteType* Data = static_cast<const FTTcPrimitivePropertyByteType*>(DataPtr);
            UE_LOG(LogTemp, Verbose, TEXT("[PropFlow]   -> Calling OnBytePropertyChanged('%s', '%s', %d)"),
                *TwinId, *PropertyName.ToString(), static_cast<int32>(Data->Value));
            if (ITurboTwinListener* TwinInterface = Cast<ITurboTwinListener>(Target)) {
                TwinInterface->OnBytePropertyChanged(TwinId, PropertyName, Data->Value);
            }
        }
        else if (DataType == FTTcPrimitivePropertyBytesType::StaticStruct()) {
            const FTTcPrimitivePropertyBytesType* Data = static_cast<const FTTcPrimitivePropertyBytesType*>(DataPtr);
            UE_LOG(LogTemp, Verbose, TEXT("[PropFlow]   -> Calling OnBytesPropertyChanged('%s', '%s', %d bytes)"),
                *TwinId, *PropertyName.ToString(), Data->Value.Num());
            if (ITurboTwinListener* TwinInterface = Cast<ITurboTwinListener>(Target)) {
                TwinInterface->OnBytesPropertyChanged(TwinId, PropertyName, Data->Value);
            }
        }
        else if (DataType == FTTcPrimitivePropertyDateType::StaticStruct()) {
            const FTTcPrimitivePropertyDateType* Data = static_cast<const FTTcPrimitivePropertyDateType*>(DataPtr);
            FString DateString = Data->Value.ToFDateTime().ToString(TEXT("%Y-%m-%d"));
            UE_LOG(LogTemp, Verbose, TEXT("[PropFlow]   -> Calling OnDatePropertyChanged('%s', '%s', '%s')"),
                *TwinId, *PropertyName.ToString(), *DateString);
            ITurboTwinListener::Execute_OnDatePropertyChanged(Target, TwinId, PropertyName, DateString);
        }
        else if (DataType == FTTcPrimitivePropertyDateTimeType::StaticStruct()) {
            const FTTcPrimitivePropertyDateTimeType* Data = static_cast<const FTTcPrimitivePropertyDateTimeType*>(DataPtr);
            UE_LOG(LogTemp, Verbose, TEXT("[PropFlow]   -> Calling OnDateTimePropertyChanged('%s', '%s')"),
                *TwinId, *PropertyName.ToString());
            ITurboTwinListener::Execute_OnDateTimePropertyChanged(Target, TwinId, PropertyName, Data->Value);
        }
        else if (DataType == FTTcPrimitivePropertyDecimalType::StaticStruct()) {
            const FTTcPrimitivePropertyDecimalType* Data = static_cast<const FTTcPrimitivePropertyDecimalType*>(DataPtr);
            FString DecimalString = FString(Data->Value);
            UE_LOG(LogTemp, Verbose, TEXT("[PropFlow]   -> Calling OnDecimalPropertyChanged('%s', '%s', '%s')"),
                *TwinId, *PropertyName.ToString(), *DecimalString);
            ITurboTwinListener::Execute_OnDecimalPropertyChanged(Target, TwinId, PropertyName, DecimalString);
        }
        else if (DataType == FTTcPrimitivePropertyDoubleType::StaticStruct()) {
            const FTTcPrimitivePropertyDoubleType* Data = static_cast<const FTTcPrimitivePropertyDoubleType*>(DataPtr);
            UE_LOG(LogTemp, Verbose, TEXT("[PropFlow]   -> Calling OnDoublePropertyChanged('%s', '%s', %f)"),
                *TwinId, *PropertyName.ToString(), Data->Value);
            ITurboTwinListener::Execute_OnDoublePropertyChanged(Target, TwinId, PropertyName, Data->Value);
        }
        else if (DataType == FTTcPrimitivePropertyDurationType::StaticStruct()) {
            const FTTcPrimitivePropertyDurationType* Data = static_cast<const FTTcPrimitivePropertyDurationType*>(DataPtr);
            FString DurationString = Data->Value.ToString();
            UE_LOG(LogTemp, Verbose, TEXT("[PropFlow]   -> Calling OnDurationPropertyChanged('%s', '%s', '%s')"),
                *TwinId, *PropertyName.ToString(), *DurationString);
            ITurboTwinListener::Execute_OnDurationPropertyChanged(Target, TwinId, PropertyName, DurationString);
        }
        else if (DataType == FTTcPrimitivePropertyFloatType::StaticStruct()) {
            const FTTcPrimitivePropertyFloatType* Data = static_cast<const FTTcPrimitivePropertyFloatType*>(DataPtr);
            UE_LOG(LogTemp, Verbose, TEXT("[PropFlow]   -> Calling OnFloatPropertyChanged('%s', '%s', %f)"),
                *TwinId, *PropertyName.ToString(), Data->Value);
            ITurboTwinListener::Execute_OnFloatPropertyChanged(Target, TwinId, PropertyName, Data->Value);
        }
        else if (DataType == FTTcPrimitivePropertyIntegerType::StaticStruct()) {
            const FTTcPrimitivePropertyIntegerType* Data = static_cast<const FTTcPrimitivePropertyIntegerType*>(DataPtr);
            UE_LOG(LogTemp, Verbose, TEXT("[PropFlow]   -> Calling OnIntegerPropertyChanged('%s', '%s', %d)"),
                *TwinId, *PropertyName.ToString(), Data->Value);
            ITurboTwinListener::Execute_OnIntegerPropertyChanged(Target, TwinId, PropertyName, Data->Value);
        }
        else if (DataType == FTTcPrimitivePropertyLongType::StaticStruct()) {
            const FTTcPrimitivePropertyLongType* Data = static_cast<const FTTcPrimitivePropertyLongType*>(DataPtr);
            UE_LOG(LogTemp, Verbose, TEXT("[PropFlow]   -> Calling OnLongPropertyChanged('%s', '%s', %lld)"),
                *TwinId, *PropertyName.ToString(), Data->Value);
            ITurboTwinListener::Execute_OnLongPropertyChanged(Target, TwinId, PropertyName, Data->Value);
        }
        else if (DataType == FTTcPrimitivePropertyShortType::StaticStruct()) {
            const FTTcPrimitivePropertyShortType* Data = static_cast<const FTTcPrimitivePropertyShortType*>(DataPtr);
            UE_LOG(LogTemp, Verbose, TEXT("[PropFlow]   -> Calling OnShortPropertyChanged('%s', '%s', %d)"),
                *TwinId, *PropertyName.ToString(), static_cast<int32>(Data->Value));
            if (ITurboTwinListener* TwinInterface = Cast<ITurboTwinListener>(Target)) {
                TwinInterface->OnShortPropertyChanged(TwinId, PropertyName, Data->Value);
            }
        }
        else if (DataType == FTTcPrimitivePropertyStringType::StaticStruct()) {
            const FTTcPrimitivePropertyStringType* Data = static_cast<const FTTcPrimitivePropertyStringType*>(DataPtr);
            UE_LOG(LogTemp, Verbose, TEXT("[PropFlow]   -> Calling OnStringPropertyChanged('%s', '%s', '%s')"),
                *TwinId, *PropertyName.ToString(), *Data->Value);
            ITurboTwinListener::Execute_OnStringPropertyChanged(Target, TwinId, PropertyName, Data->Value);
        }
        else if (DataType == FTTcPrimitivePropertyTimeType::StaticStruct()) {
            const FTTcPrimitivePropertyTimeType* Data = static_cast<const FTTcPrimitivePropertyTimeType*>(DataPtr);
            FString TimeString = Data->Value.ToFDateTime().ToString(TEXT("%H:%M:%S"));
            UE_LOG(LogTemp, Verbose, TEXT("[PropFlow]   -> Calling OnTimePropertyChanged('%s', '%s', '%s')"),
                *TwinId, *PropertyName.ToString(), *TimeString);
            ITurboTwinListener::Execute_OnTimePropertyChanged(Target, TwinId, PropertyName, TimeString);
        }
        else if (DataType == FTTcPrimitivePropertyUnsignedByteType::StaticStruct()) {
            const FTTcPrimitivePropertyUnsignedByteType* Data = static_cast<const FTTcPrimitivePropertyUnsignedByteType*>(DataPtr);
            UE_LOG(LogTemp, Verbose, TEXT("[PropFlow]   -> Calling OnUnsignedBytePropertyChanged('%s', '%s', %u)"),
                *TwinId, *PropertyName.ToString(), static_cast<uint32>(Data->Value));
            if (ITurboTwinListener* TwinInterface = Cast<ITurboTwinListener>(Target)) {
                TwinInterface->OnUnsignedBytePropertyChanged(TwinId, PropertyName, Data->Value);
            }
        }
        else if (DataType == FTTcPrimitivePropertyUnsignedIntegerType::StaticStruct()) {
            const FTTcPrimitivePropertyUnsignedIntegerType* Data = static_cast<const FTTcPrimitivePropertyUnsignedIntegerType*>(DataPtr);
            UE_LOG(LogTemp, Verbose, TEXT("[PropFlow]   -> Calling OnUnsignedIntegerPropertyChanged('%s', '%s', %u)"),
                *TwinId, *PropertyName.ToString(), Data->Value);
            if (ITurboTwinListener* TwinInterface = Cast<ITurboTwinListener>(Target)) {
                TwinInterface->OnUnsignedIntegerPropertyChanged(TwinId, PropertyName, Data->Value);
            }
        }
        else if (DataType == FTTcPrimitivePropertyUnsignedLongType::StaticStruct()) {
            const FTTcPrimitivePropertyUnsignedLongType* Data = static_cast<const FTTcPrimitivePropertyUnsignedLongType*>(DataPtr);
            UE_LOG(LogTemp, Verbose, TEXT("[PropFlow]   -> Calling OnUnsignedLongPropertyChanged('%s', '%s', %llu)"),
                *TwinId, *PropertyName.ToString(), Data->Value);
            if (ITurboTwinListener* TwinInterface = Cast<ITurboTwinListener>(Target)) {
                TwinInterface->OnUnsignedLongPropertyChanged(TwinId, PropertyName, Data->Value);
            }
        }
        else if (DataType == FTTcPrimitivePropertyUnsignedShortType::StaticStruct()) {
            const FTTcPrimitivePropertyUnsignedShortType* Data = static_cast<const FTTcPrimitivePropertyUnsignedShortType*>(DataPtr);
            UE_LOG(LogTemp, Verbose, TEXT("[PropFlow]   -> Calling OnUnsignedShortPropertyChanged('%s', '%s', %u)"),
                *TwinId, *PropertyName.ToString(), static_cast<uint32>(Data->Value));
            if (ITurboTwinListener* TwinInterface = Cast<ITurboTwinListener>(Target)) {
                TwinInterface->OnUnsignedShortPropertyChanged(TwinId, PropertyName, Data->Value);
            }
        }
        else if (DataType == FTTcPrimitivePropertyUuidType::StaticStruct()) {
            const FTTcPrimitivePropertyUuidType* Data = static_cast<const FTTcPrimitivePropertyUuidType*>(DataPtr);
            UE_LOG(LogTemp, Verbose, TEXT("[PropFlow]   -> Calling OnUuidPropertyChanged('%s', '%s')"),
                *TwinId, *PropertyName.ToString());
            ITurboTwinListener::Execute_OnUuidPropertyChanged(Target, TwinId, PropertyName, Data->Value);
        }
        else
        {
            UE_LOG(LogTemp, Warning, TEXT("[PropFlow]   -> UNHANDLED property data type: %s"), *DataType->GetName());
        }
    }
}

// --- Implement handlers using the macro ---
// This generates the function bodies for all the UFUNCTIONs declared in your .h file.
IMPLEMENT_PRIMITIVE_PROPERTY_HANDLERS(PrimitivePropertyBool, Value)
IMPLEMENT_PRIMITIVE_PROPERTY_HANDLERS(PrimitivePropertyByte, Value)
IMPLEMENT_PRIMITIVE_PROPERTY_HANDLERS(PrimitivePropertyBytes, Value)
IMPLEMENT_PRIMITIVE_PROPERTY_HANDLERS(PrimitivePropertyDate, Value)
IMPLEMENT_PRIMITIVE_PROPERTY_HANDLERS(PrimitivePropertyDateTime, Value)
IMPLEMENT_PRIMITIVE_PROPERTY_HANDLERS(PrimitivePropertyDecimal, Value)
IMPLEMENT_PRIMITIVE_PROPERTY_HANDLERS(PrimitivePropertyDouble, Value)
IMPLEMENT_PRIMITIVE_PROPERTY_HANDLERS(PrimitivePropertyDuration, Value)
IMPLEMENT_PRIMITIVE_PROPERTY_HANDLERS(PrimitivePropertyFloat, Value)
IMPLEMENT_PRIMITIVE_PROPERTY_HANDLERS(PrimitivePropertyInteger, Value)
IMPLEMENT_PRIMITIVE_PROPERTY_HANDLERS(PrimitivePropertyLong, Value)
IMPLEMENT_PRIMITIVE_PROPERTY_HANDLERS(PrimitivePropertyShort, Value)
IMPLEMENT_PRIMITIVE_PROPERTY_HANDLERS(PrimitivePropertyString, Value)
IMPLEMENT_PRIMITIVE_PROPERTY_HANDLERS(PrimitivePropertyTime, Value)
IMPLEMENT_PRIMITIVE_PROPERTY_HANDLERS(PrimitivePropertyUnsignedByte, Value)
IMPLEMENT_PRIMITIVE_PROPERTY_HANDLERS(PrimitivePropertyUnsignedInteger, Value)
IMPLEMENT_PRIMITIVE_PROPERTY_HANDLERS(PrimitivePropertyUnsignedLong, Value)
IMPLEMENT_PRIMITIVE_PROPERTY_HANDLERS(PrimitivePropertyUnsignedShort, Value)
IMPLEMENT_PRIMITIVE_PROPERTY_HANDLERS(PrimitivePropertyUuid, Value)

// --- Final Cleanup ---
#undef IMPLEMENT_PRIMITIVE_PROPERTY_HANDLERS

// --- Complex Property Handlers ---

void USTDBPropertyEventHandler::HandleComplexPropertyInsert(const FTTcEventContext& Context, const FTTcComplexPropertyType& NewRow)
{
    if (!OwnerManager) { UE_LOG(LogTemp, Error, TEXT("HandleComplexPropertyInsert: OwnerManager is NULL!")); return; }
    // Use the Name field directly from the row — more reliable than dtdl_property cache lookup
    const FName PropertyName = NewRow.Name.IsEmpty() ? GetPropertyNameFromTwinPropertyId(NewRow.PropertyId) : FName(*NewRow.Name);
    DispatchComplexPropertyUpdate(NewRow.TwinId, PropertyName, NewRow.Value, false);
}

void USTDBPropertyEventHandler::HandleComplexPropertyUpdate(const FTTcEventContext& Context, const FTTcComplexPropertyType& OldRow, const FTTcComplexPropertyType& NewRow)
{
    if (!OwnerManager) { UE_LOG(LogTemp, Error, TEXT("HandleComplexPropertyUpdate: OwnerManager is NULL!")); return; }
    const FName PropertyName = NewRow.Name.IsEmpty() ? GetPropertyNameFromTwinPropertyId(NewRow.PropertyId) : FName(*NewRow.Name);
    DispatchComplexPropertyUpdate(NewRow.TwinId, PropertyName, NewRow.Value, false);
}

void USTDBPropertyEventHandler::HandleComplexPropertyDelete(const FTTcEventContext& Context, const FTTcComplexPropertyType& DeletedRow)
{
    if (!OwnerManager) { UE_LOG(LogTemp, Error, TEXT("HandleComplexPropertyDelete: OwnerManager is NULL!")); return; }
    const FName PropertyName = DeletedRow.Name.IsEmpty() ? GetPropertyNameFromTwinPropertyId(DeletedRow.PropertyId) : FName(*DeletedRow.Name);
    DispatchComplexPropertyUpdate(DeletedRow.TwinId, PropertyName, DeletedRow.Value, true);
}

void USTDBPropertyEventHandler::DispatchComplexPropertyUpdate(const FString& TwinId, const FName& PropertyName, const FTTcComplexValueType& Value, bool bIsDelete)
{
    if (!OwnerManager) return;

    // Collect all targets that implement ITurboTwinListener and match the TwinId

    // 1. Unified listener registry (specific twin + broadcast + by-model-type). Without this,
    //    anything registered through RegisterToTwin or RegisterTwinListener would silently miss
    //    every array / map / object / geospatial property while still receiving primitives.
    TArray<UObject*> Targets = OwnerManager->GetTwinUpdateListeners(TwinId);

    // 2. Check TwinActorRegistry for matching Actor (legacy)
    TWeakObjectPtr<AActor>* ActorPtr = OwnerManager->TwinActorRegistry.Find(TwinId);
    if (ActorPtr && ActorPtr->IsValid())
    {
        AActor* Actor = ActorPtr->Get();
        if (Actor && Actor->GetClass()->ImplementsInterface(UTurboTwinListener::StaticClass()))
        {
            Targets.AddUnique(Actor);
        }
    }

    // 3. Check RegisteredWidgets for matching widgets (legacy O(n) scan)
    //    The filter comes from the manager so an externally registered widget still matches.
    for (UWidget* Widget : OwnerManager->RegisteredWidgets)
    {
        if (Widget && Widget->GetClass()->ImplementsInterface(UTurboTwinListener::StaticClass()))
        {
            if (OwnerManager->DoesEffectiveFilterMatch(Widget, TwinId))
            {
                Targets.AddUnique(Widget);
            }
        }
    }

    if (Targets.Num() == 0)
    {
        return; // No targets registered for this TwinId
    }

    UE_LOG(LogTemp, Log, TEXT("Dispatching Complex Property Update: Twin %s, Property '%s', Tag %d to %d targets"), *TwinId, *PropertyName.ToString(), static_cast<int32>(Value.Tag), Targets.Num());

    // Dispatch to all matching targets
    for (UObject* Target : Targets)
    {
        if (bIsDelete)
        {
            // TODO: Call complex property deleted handler
            continue;
        }

        DispatchComplexPropertyValueToListener(Target, TwinId, PropertyName, Value);
    }
}

void USTDBPropertyEventHandler::DispatchComplexPropertyValueToListener(UObject* Target, const FString& TwinId, const FName& PropertyName, const FTTcComplexValueType& Value)
{
    if (!IsValid(Target) || !Target->GetClass()->ImplementsInterface(UTurboTwinListener::StaticClass()))
    {
        return;
    }

    {
        // Dispatch based on complex value tag
        switch (Value.Tag)
        {
            case ETTcComplexValueTag::Array:
                ITurboTwinListener::Execute_OnComplexPropertyArrayReceived(Target, TwinId, PropertyName, Value.GetAsArray());
                break;
            case ETTcComplexValueTag::Enum:
                ITurboTwinListener::Execute_OnComplexPropertyEnumReceived(Target, TwinId, PropertyName, Value.GetAsEnum());
                break;
            case ETTcComplexValueTag::Map:
                ITurboTwinListener::Execute_OnComplexPropertyMapReceived(Target, TwinId, PropertyName, Value.GetAsMap());
                break;
            case ETTcComplexValueTag::Object:
                ITurboTwinListener::Execute_OnComplexPropertyObjectReceived(Target, TwinId, PropertyName, Value.GetAsObject());
                break;
            case ETTcComplexValueTag::Geospatial:
                ITurboTwinListener::Execute_OnComplexPropertyGeospatialReceived(Target, TwinId, PropertyName, Value.GetAsGeospatial());
                break;
            case ETTcComplexValueTag::ScaledDecimal:
                ITurboTwinListener::Execute_OnComplexPropertyScaledDecimalReceived(Target, TwinId, PropertyName, Value.GetAsScaledDecimal());
                break;
            default:
                UE_LOG(LogTemp, Warning, TEXT("DispatchComplexPropertyValueToListener: Unknown complex value tag %d"), static_cast<int32>(Value.Tag));
                break;
        }
    }
}

// --- Initial-State Replay ---

/**
 * Replays every cached row of one primitive property table for the twin being replayed.
 *
 * DataType is both the RemoteTables member name (DatabaseCache->PrimitivePropertyBool) and
 * the row struct stem (FTTcPrimitivePropertyBoolType), which is why one token is enough.
 * The row goes out through DispatchPropertyValueToListener, the same body the live table
 * callbacks use, so the listener sees an ordinary property change.
 */
#define TT_REPLAY_PRIMITIVE_PROPERTY_TABLE(DataType) \
    if (DatabaseCache->DataType && DatabaseCache->DataType->TwinId) \
    { \
        const TArray<FTTc##DataType##Type> Rows = DatabaseCache->DataType->TwinId->Filter(TwinId); \
        for (const FTTc##DataType##Type& Row : Rows) \
        { \
            if (!IsValid(Listener)) \
            { \
                return ReplayedCount; \
            } \
            const FName PropertyName = GetPropertyNameFromTwinPropertyId(Row.PropertyId); \
            DispatchPropertyValueToListener(Listener, TwinId, FTTc##DataType##Type::StaticStruct(), PropertyName, &Row); \
            ++ReplayedCount; \
        } \
    }

int32 USTDBPropertyEventHandler::ReplayTwinPropertiesToListener(UObject* Listener, const FString& TwinId)
{
    int32 ReplayedCount = 0;

    if (!IsValid(Listener) || TwinId.IsEmpty())
    {
        return ReplayedCount;
    }

    if (!Listener->GetClass()->ImplementsInterface(UTurboTwinListener::StaticClass()))
    {
        return ReplayedCount;
    }

    if (!OwnerManager)
    {
        UE_LOG(LogTemp, Warning, TEXT("[PropReplay] ReplayTwinPropertiesToListener: OwnerManager is NULL, nothing replayed for TwinId='%s'"), *TwinId);
        return ReplayedCount;
    }

    UTTcRemoteTables* DatabaseCache = OwnerManager->GetDatabaseCache();
    if (!DatabaseCache)
    {
        // Normal before the first subscription applies: there is no cache to read yet, so the
        // listener simply receives the snapshot as live inserts once the subscription lands.
        UE_LOG(LogTemp, Verbose, TEXT("[PropReplay] No database cache yet, nothing to replay for TwinId='%s'"), *TwinId);
        return ReplayedCount;
    }

    TT_REPLAY_PRIMITIVE_PROPERTY_TABLE(PrimitivePropertyBool)
    TT_REPLAY_PRIMITIVE_PROPERTY_TABLE(PrimitivePropertyByte)
    TT_REPLAY_PRIMITIVE_PROPERTY_TABLE(PrimitivePropertyBytes)
    TT_REPLAY_PRIMITIVE_PROPERTY_TABLE(PrimitivePropertyDate)
    TT_REPLAY_PRIMITIVE_PROPERTY_TABLE(PrimitivePropertyDateTime)
    TT_REPLAY_PRIMITIVE_PROPERTY_TABLE(PrimitivePropertyDecimal)
    TT_REPLAY_PRIMITIVE_PROPERTY_TABLE(PrimitivePropertyDouble)
    TT_REPLAY_PRIMITIVE_PROPERTY_TABLE(PrimitivePropertyDuration)
    TT_REPLAY_PRIMITIVE_PROPERTY_TABLE(PrimitivePropertyFloat)
    TT_REPLAY_PRIMITIVE_PROPERTY_TABLE(PrimitivePropertyInteger)
    TT_REPLAY_PRIMITIVE_PROPERTY_TABLE(PrimitivePropertyLong)
    TT_REPLAY_PRIMITIVE_PROPERTY_TABLE(PrimitivePropertyShort)
    TT_REPLAY_PRIMITIVE_PROPERTY_TABLE(PrimitivePropertyString)
    TT_REPLAY_PRIMITIVE_PROPERTY_TABLE(PrimitivePropertyTime)
    TT_REPLAY_PRIMITIVE_PROPERTY_TABLE(PrimitivePropertyUnsignedByte)
    TT_REPLAY_PRIMITIVE_PROPERTY_TABLE(PrimitivePropertyUnsignedInteger)
    TT_REPLAY_PRIMITIVE_PROPERTY_TABLE(PrimitivePropertyUnsignedLong)
    TT_REPLAY_PRIMITIVE_PROPERTY_TABLE(PrimitivePropertyUnsignedShort)
    TT_REPLAY_PRIMITIVE_PROPERTY_TABLE(PrimitivePropertyUuid)

    // Complex properties (array / enum / map / object / geospatial / scaled decimal) are
    // current state exactly like primitives, so they replay too. Name resolution mirrors the
    // live complex handlers: the row's own Name field first, the twin_property lookup second.
    if (DatabaseCache->ComplexProperty && DatabaseCache->ComplexProperty->TwinId)
    {
        const TArray<FTTcComplexPropertyType> Rows = DatabaseCache->ComplexProperty->TwinId->Filter(TwinId);
        for (const FTTcComplexPropertyType& Row : Rows)
        {
            if (!IsValid(Listener))
            {
                return ReplayedCount;
            }

            const FName PropertyName = Row.Name.IsEmpty() ? GetPropertyNameFromTwinPropertyId(Row.PropertyId) : FName(*Row.Name);
            DispatchComplexPropertyValueToListener(Listener, TwinId, PropertyName, Row.Value);
            ++ReplayedCount;
        }
    }

    UE_LOG(LogTemp, Log, TEXT("[PropReplay] Replayed %d current property value(s) of Twin '%s' to listener '%s'"),
        ReplayedCount, *TwinId, *Listener->GetName());

    return ReplayedCount;
}

#undef TT_REPLAY_PRIMITIVE_PROPERTY_TABLE

// --- Reducer Result Handler for UpdatePropertyDouble ---
void USTDBPropertyEventHandler::HandleUpdatePropertyDoubleReducerResult(const FTTcReducerEventContext& Context, const FString& TwinId, const FString& PropertyName, double Value)
{
    // Log the reducer result - this tells us if the server accepted or rejected the update
    // Context.Event.Status is of type FSpacetimeDBStatus with Tag property (ESpacetimeDBStatusTag)
    const FSpacetimeDBStatus& Status = Context.Event.Status;

    FString StatusStr;
    if (Status.IsCommitted())
    {
        StatusStr = TEXT("COMMITTED (Success)");
    }
    else if (Status.IsFailed())
    {
        FString ErrorMessage = Status.GetAsFailed();
        StatusStr = FString::Printf(TEXT("FAILED: %s"), *ErrorMessage);
    }
    else if (Status.IsOutOfEnergy())
    {
        StatusStr = TEXT("OUT_OF_ENERGY");
    }
    else
    {
        StatusStr = FString::Printf(TEXT("UNKNOWN (%d)"), static_cast<int32>(Status.Tag));
    }

    UE_LOG(LogTemp, Warning, TEXT(">>> REDUCER RESULT: UpdatePropertyDouble - Status=%s, TwinId='%s', PropertyName='%s', Value=%f"),
        *StatusStr, *TwinId, *PropertyName, Value);

    if (Status.IsFailed())
    {
        UE_LOG(LogTemp, Error, TEXT(">>> REDUCER FAILED! UpdatePropertyDouble for TwinId='%s', Property='%s'"), *TwinId, *PropertyName);
    }
}