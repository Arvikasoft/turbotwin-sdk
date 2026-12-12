// Copyright 2026 Arvikasoft.

/**
 * @file TwinPropertyListWidget.h
 * @brief UWidget wrapper for displaying and editing DTDL primitive properties.
 */

#pragma once

#include "CoreMinimal.h"
#include "Components/Widget.h"
#include "StructsEnums/STDBTypeHolder.h"
#include "ModuleBindings/Types/TTcArrayValueType.g.h"
#include "ModuleBindings/Types/TTcMapValueType.g.h"
#include "ModuleBindings/Types/TTcEnumValueType.g.h"
#include "ModuleBindings/TTcSpacetimeDBClient.g.h"
#include "TurboTwinListener.h"
#include "TwinPropertyListWidget.generated.h"

// Forward declarations for Slate types
template<typename ItemType> class SListView;
class SAbstractPropertyWidget;
enum class ETTcPrimitiveSchemaTypeType : uint8;

// Forward declarations for Spacetime property types
struct FTTcPrimitivePropertyStringType;
struct FTTcPrimitivePropertyIntegerType;
struct FTTcPrimitivePropertyDoubleType;
struct FTTcPrimitivePropertyFloatType;
struct FTTcPrimitivePropertyBoolType;
struct FTTcPrimitivePropertyLongType;
struct FTTcPrimitivePropertyShortType;
struct FTTcPrimitivePropertyByteType;
struct FTTcPrimitivePropertyUnsignedIntegerType;
struct FTTcPrimitivePropertyUnsignedLongType;
struct FTTcPrimitivePropertyUnsignedShortType;
struct FTTcPrimitivePropertyUnsignedByteType;
struct FTTcPrimitivePropertyDateTimeType;
struct FTTcPrimitivePropertyDateType;
struct FTTcPrimitivePropertyTimeType;
struct FTTcPrimitivePropertyDurationType;
struct FTTcPrimitivePropertyDecimalType;
struct FTTcPrimitivePropertyUuidType;
struct FTTcPrimitivePropertyBytesType;
struct FTTcComplexPropertyType;
class USTDBSubscriptionManager;

/**
 * Delegate broadcast when a property value is committed (e.g., Enter pressed).
 * @param PropertyName Display name of the committed property.
 * @param PropertyType DTDL primitive schema type.
 * @param StringValue String representation of the committed value.
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnTwinPropertyCommitted, const FString&, PropertyName, ETTcPrimitiveSchemaTypeType, PropertyType, const FString&, StringValue);

/**
 * @class UTwinPropertyListWidget
 * @brief UWidget that displays a list of editable primitive property widgets.
 *
 * Builds a Slate list view of primitive and array widgets backed by FSTDBTypeHolder data.
 * Supports all DTDL primitive schema types including Boolean, Byte, Integer, Float,
 * Double, Long, Short, String, DateTime, Date, Time, Decimal, Duration, UUID, and Bytes,
 * plus arrays of each type.
 *
 * Usage:
 * - Call PopulatePropertiesInUi() to display properties in the UI.
 * - Call GetPropertiesFromUi() to retrieve the current UI state as a property holder.
 */
UCLASS()
class TURBOTWIN_API UTwinPropertyListWidget : public UWidget, public ITurboTwinListener
{
	GENERATED_BODY()

public:
	//~ Begin ITurboTwinListener Interface
	virtual FString GetSubscriptionFilter() const override { return TwinId; }

	// BlueprintNativeEvent implementations (Blueprint-compatible types)
	virtual void OnStringPropertyChanged_Implementation(const FString& InTwinId, FName PropertyName, const FString& NewValue) override;
	virtual void OnDoublePropertyChanged_Implementation(const FString& InTwinId, FName PropertyName, double NewValue) override;
	virtual void OnBoolPropertyChanged_Implementation(const FString& InTwinId, FName PropertyName, bool NewValue) override;
	virtual void OnIntegerPropertyChanged_Implementation(const FString& InTwinId, FName PropertyName, int32 NewValue) override;
	virtual void OnFloatPropertyChanged_Implementation(const FString& InTwinId, FName PropertyName, float NewValue) override;
	virtual void OnLongPropertyChanged_Implementation(const FString& InTwinId, FName PropertyName, int64 NewValue) override;
	virtual void OnDatePropertyChanged_Implementation(const FString& InTwinId, FName PropertyName, const FString& NewValue) override;
	virtual void OnDateTimePropertyChanged_Implementation(const FString& InTwinId, FName PropertyName, const FSpacetimeDBTimestamp& NewValue) override;
	virtual void OnTimePropertyChanged_Implementation(const FString& InTwinId, FName PropertyName, const FString& NewValue) override;
	virtual void OnDurationPropertyChanged_Implementation(const FString& InTwinId, FName PropertyName, const FString& NewValue) override;
	virtual void OnDecimalPropertyChanged_Implementation(const FString& InTwinId, FName PropertyName, const FString& NewValue) override;
	virtual void OnUuidPropertyChanged_Implementation(const FString& InTwinId, FName PropertyName, const FString& NewValue) override;

	// Non-Blueprint virtual method implementations (non-Blueprint-compatible types)
	virtual void OnShortPropertyChanged(const FString& InTwinId, FName PropertyName, int16 NewValue) override;
	virtual void OnBytePropertyChanged(const FString& InTwinId, FName PropertyName, int8 NewValue) override;
	virtual void OnBytesPropertyChanged(const FString& InTwinId, FName PropertyName, const TArray<uint8>& NewValue) override;
	virtual void OnUnsignedIntegerPropertyChanged(const FString& InTwinId, FName PropertyName, uint32 NewValue) override;
	virtual void OnUnsignedLongPropertyChanged(const FString& InTwinId, FName PropertyName, uint64 NewValue) override;
	virtual void OnUnsignedShortPropertyChanged(const FString& InTwinId, FName PropertyName, uint16 NewValue) override;
	virtual void OnUnsignedBytePropertyChanged(const FString& InTwinId, FName PropertyName, uint8 NewValue) override;
	//~ End ITurboTwinListener Interface

private:
	/** Root Slate widget for this UWidget. */
	TSharedPtr<SWidget> _Widget;

	/** List view of abstract property widgets. */
	TSharedPtr<SListView<TSharedPtr<SAbstractPropertyWidget>>> _ListView;

	/** Stored properties backing the UI. */
	FSTDBTypeHolder _Properties;

	/** Child Slate property widgets currently displayed. */
	TArray<TSharedPtr<SAbstractPropertyWidget>> _ChildWidgets;

	/**
	 * Builds the Slate widget hierarchy.
	 * @return Root Slate widget reference.
	 */
	virtual TSharedRef<SWidget> RebuildWidget() override;

	/**
	 * Releases Slate resources when the widget is destroyed or hidden.
	 * @param bReleaseChildren Whether to release child resources.
	 */
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;

public:
	/**
	 * Constructs a property list widget with demo data.
	 * @param ObjectInitializer UObject initializer hook.
	 */
	UTwinPropertyListWidget(const FObjectInitializer& ObjectInitializer);

	/**
	 * Populates the UI with the provided properties.
	 * Clears existing widgets and builds new ones from the property holder.
	 * @param InProperties Data to display.
	 * @param InReadOnly Whether the generated widgets should be read-only.
	 */
	UFUNCTION(BlueprintCallable, Category = "Twin Properties", meta = (DisplayName = "Populate Properties"))
	void PopulatePropertiesInUi(
		UPARAM(DisplayName = "Properties") const FSTDBTypeHolder& InProperties,
		UPARAM(DisplayName = "Read Only") bool InReadOnly = false);

	/**
	 * Collects current UI values into a property holder.
	 * Array widgets are refreshed before extraction to capture latest edits.
	 * @return Properties snapshot built from the UI state.
	 */
	UFUNCTION(BlueprintCallable, Category = "Twin Properties", meta = (DisplayName = "Get Properties"))
	FSTDBTypeHolder GetPropertiesFromUi() const;

	/**
	 * Clears all properties and widgets from the UI.
	 * Resets the internal property holder and removes all child widgets.
	 */
	UFUNCTION(BlueprintCallable, Category = "Twin Properties", meta = (DisplayName = "Clear All"))
	void ClearAll();

	/**
	 * Sets the twin ID for property updates.
	 * @param InTwinId The twin ID to use for Spacetime property updates.
	 */
	UFUNCTION(BlueprintCallable, Category = "Twin Properties", meta = (DisplayName = "Set Twin ID"))
	void SetTwinId(const FString& InTwinId) { TwinId = InTwinId; }

	/**
	 * Sets whether this is a new twin (not yet in database).
	 * When true, property commits will be skipped (twin doesn't exist in Spacetime yet).
	 * @param bInIsNew True if this is a new twin being created.
	 */
	UFUNCTION(BlueprintCallable, Category = "Twin Properties", meta = (DisplayName = "Set Is New Twin"))
	void SetIsNewTwin(bool bInIsNew) { bIsNewTwin = bInIsNew; }

	/**
	 * Sets the connection name for Spacetime updates.
	 * @param InConnectionName The Spacetime connection name to use.
	 */
	UFUNCTION(BlueprintCallable, Category = "Twin Properties", meta = (DisplayName = "Set Connection Name"))
	void SetConnectionName(const FString& InConnectionName) { ConnectionName = InConnectionName; }

	/**
	 * Subscribes to Spacetime property table updates for real-time sync.
	 * Call after setting TwinId and ConnectionName.
	 */
	UFUNCTION(BlueprintCallable, Category = "Twin Properties", meta = (DisplayName = "Subscribe To Property Updates"))
	void SubscribeToPropertyUpdates();

	/**
	 * Unsubscribes from Spacetime property table updates.
	 * Called automatically on widget destruction.
	 */
	UFUNCTION(BlueprintCallable, Category = "Twin Properties", meta = (DisplayName = "Unsubscribe From Property Updates"))
	void UnsubscribeFromPropertyUpdates();

	/** Delegate broadcast when a property value is committed (e.g., Enter pressed). */
	UPROPERTY(BlueprintAssignable, Category = "Twin Properties")
	FOnTwinPropertyCommitted OnPropertyCommitted;

private:
	/** Twin ID for Spacetime property updates. */
	FString TwinId;

	/** Spacetime connection name for property updates. */
	FString ConnectionName;

	/** Whether this is a new twin (not yet in database). When true, property commits are skipped. */
	bool bIsNewTwin = false;

	/**
	 * Handler for child widget value commits.
	 * Sends the update to Spacetime and broadcasts OnPropertyCommitted.
	 * @param PropertyName Display name of the property.
	 * @param Type DTDL primitive schema type.
	 * @param StringValue String representation of the committed value.
	 */
	void HandleChildPropertyCommitted(const FString& PropertyName, ETTcPrimitiveSchemaTypeType Type, const FString& StringValue);

	/**
	 * Handler for map widget entry commits.
	 * Sends the complete map data update to Spacetime.
	 * @param PropertyName Display name of the map property.
	 * @param MapData Complete map data after the entry update.
	 */
	void HandleChildMapCommitted(const FString& PropertyName, const FTTcMapValueType& MapData);

	/**
	 * Handler for array widget entry commits.
	 * Sends the complete array data update to Spacetime.
	 * @param PropertyName Display name of the array property.
	 * @param ArrayData Complete array data after the modification.
	 */
	void HandleChildArrayCommitted(const FString& PropertyName, const FTTcArrayValueType& ArrayData);

	/**
	 * Handler for enum dropdown selection changes.
	 * Sends the selected enum value to Spacetime.
	 * @param PropertyName Display name of the enum property.
	 * @param SelectedValue The newly selected value string.
	 */
	void HandleChildEnumSelectionChanged(const FString& PropertyName, const FString& SelectedValue);

	/**
	 * Legacy handler for enum widget entry commits (SEnumSubWidget).
	 * Kept for backwards compatibility but no longer used by default.
	 * @param PropertyName Display name of the enum property.
	 * @param EnumData Complete enum data after the modification (first entry used as selected value).
	 */
	void HandleChildEnumCommitted(const FString& PropertyName, const TArray<FTTcEnumValueType>& EnumData);

private:
	// These methods use Slate types that UHT cannot process, so they're excluded from reflection

	/**
	 * Safely extracts array data and name from an array widget.
	 * Logs the extracted elements for debugging purposes.
	 * @param ArrayWidget Source array widget to extract from.
	 * @param OutArrayData [out] Filled with the array's typed data.
	 * @param OutArrayName [out] Filled with the array's display name.
	 */
	void GetArrayDataSafely(class SArraySubWidget* ArrayWidget, FTTcArrayValueType& OutArrayData, FString& OutArrayName) const;

	/**
	 * Logs all elements of an array for debugging.
	 * Each element is printed with its index and formatted value.
	 * @param ArrayData Array data to log.
	 * @param ArrayName Name of the array being logged.
	 */
	void LogArrayElements(const FTTcArrayValueType& ArrayData, const FString& ArrayName) const;

	// ====== Spacetime Property Table Subscription Handlers ======

	/** Whether we're currently subscribed to property updates */
	bool bSubscribedToPropertyUpdates = false;

	/** Core connection the table delegates are bound to; replaced on EndSession/reconnect */
	TWeakObjectPtr<UTTcDbConnection> BoundConnection;

	/** Rebinds to the new core connection after a (re)connect, via UTurboTwinSubsystem::OnSessionReady */
	UFUNCTION()
	void HandleSessionReady(const FString& InConnectionName);

	/** Spacetime subscription handle for complex_property table */
	UPROPERTY()
	TObjectPtr<UTTcSubscriptionHandle> ComplexPropertySubscriptionHandle;

	/**
	 * Finds and updates a child widget by property name.
	 * @param PropertyName The name of the property to update.
	 * @param NewValue The new string value.
	 * @return True if a matching widget was found and updated.
	 */
	bool UpdateChildWidgetValue(const FString& PropertyName, const FString& NewValue);

	/**
	 * Gets the property name from a property ID using the DTDL property cache.
	 * @param PropertyId The unique property ID.
	 * @return The property name, or empty string if not found.
	 */
	FString GetPropertyNameFromId(uint64 PropertyId) const;

	// Property table update handlers (bound to Spacetime table OnUpdate delegates)
	// NOTE: Renamed to OnTableXxx to avoid conflict with ITurboTwinListener interface methods
	UFUNCTION()
	void OnTableStringPropertyUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyStringType& OldRow, const FTTcPrimitivePropertyStringType& NewRow);

	UFUNCTION()
	void OnTableIntegerPropertyUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyIntegerType& OldRow, const FTTcPrimitivePropertyIntegerType& NewRow);

	UFUNCTION()
	void OnTableDoublePropertyUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyDoubleType& OldRow, const FTTcPrimitivePropertyDoubleType& NewRow);

	UFUNCTION()
	void OnTableFloatPropertyUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyFloatType& OldRow, const FTTcPrimitivePropertyFloatType& NewRow);

	UFUNCTION()
	void OnTableBoolPropertyUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyBoolType& OldRow, const FTTcPrimitivePropertyBoolType& NewRow);

	UFUNCTION()
	void OnTableLongPropertyUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyLongType& OldRow, const FTTcPrimitivePropertyLongType& NewRow);

	UFUNCTION()
	void OnTableShortPropertyUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyShortType& OldRow, const FTTcPrimitivePropertyShortType& NewRow);

	UFUNCTION()
	void OnTableBytePropertyUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyByteType& OldRow, const FTTcPrimitivePropertyByteType& NewRow);

	UFUNCTION()
	void OnTableUnsignedIntegerPropertyUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyUnsignedIntegerType& OldRow, const FTTcPrimitivePropertyUnsignedIntegerType& NewRow);

	UFUNCTION()
	void OnTableUnsignedLongPropertyUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyUnsignedLongType& OldRow, const FTTcPrimitivePropertyUnsignedLongType& NewRow);

	UFUNCTION()
	void OnTableUnsignedShortPropertyUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyUnsignedShortType& OldRow, const FTTcPrimitivePropertyUnsignedShortType& NewRow);

	UFUNCTION()
	void OnTableUnsignedBytePropertyUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyUnsignedByteType& OldRow, const FTTcPrimitivePropertyUnsignedByteType& NewRow);

	UFUNCTION()
	void OnTableDateTimePropertyUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyDateTimeType& OldRow, const FTTcPrimitivePropertyDateTimeType& NewRow);

	UFUNCTION()
	void OnTableDatePropertyUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyDateType& OldRow, const FTTcPrimitivePropertyDateType& NewRow);

	UFUNCTION()
	void OnTableTimePropertyUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyTimeType& OldRow, const FTTcPrimitivePropertyTimeType& NewRow);

	UFUNCTION()
	void OnTableDurationPropertyUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyDurationType& OldRow, const FTTcPrimitivePropertyDurationType& NewRow);

	UFUNCTION()
	void OnTableDecimalPropertyUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyDecimalType& OldRow, const FTTcPrimitivePropertyDecimalType& NewRow);

	UFUNCTION()
	void OnTableUuidPropertyUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyUuidType& OldRow, const FTTcPrimitivePropertyUuidType& NewRow);

	UFUNCTION()
	void OnTableBytesPropertyUpdate(const FTTcEventContext& Context, const FTTcPrimitivePropertyBytesType& OldRow, const FTTcPrimitivePropertyBytesType& NewRow);

	// Property table insert handlers (bound to Spacetime table OnInsert delegates)
	// NOTE: Initial subscription data arrives via OnInsert, not OnUpdate, so we need both
	UFUNCTION()
	void HandleStringPropertyInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyStringType& NewRow);

	UFUNCTION()
	void HandleIntegerPropertyInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyIntegerType& NewRow);

	UFUNCTION()
	void HandleDoublePropertyInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyDoubleType& NewRow);

	UFUNCTION()
	void HandleFloatPropertyInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyFloatType& NewRow);

	UFUNCTION()
	void HandleBoolPropertyInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyBoolType& NewRow);

	UFUNCTION()
	void HandleLongPropertyInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyLongType& NewRow);

	UFUNCTION()
	void HandleShortPropertyInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyShortType& NewRow);

	UFUNCTION()
	void HandleBytePropertyInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyByteType& NewRow);

	UFUNCTION()
	void HandleUnsignedIntegerPropertyInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyUnsignedIntegerType& NewRow);

	UFUNCTION()
	void HandleUnsignedLongPropertyInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyUnsignedLongType& NewRow);

	UFUNCTION()
	void HandleUnsignedShortPropertyInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyUnsignedShortType& NewRow);

	UFUNCTION()
	void HandleUnsignedBytePropertyInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyUnsignedByteType& NewRow);

	UFUNCTION()
	void HandleDateTimePropertyInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyDateTimeType& NewRow);

	UFUNCTION()
	void HandleDatePropertyInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyDateType& NewRow);

	UFUNCTION()
	void HandleTimePropertyInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyTimeType& NewRow);

	UFUNCTION()
	void HandleDurationPropertyInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyDurationType& NewRow);

	UFUNCTION()
	void HandleDecimalPropertyInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyDecimalType& NewRow);

	UFUNCTION()
	void HandleUuidPropertyInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyUuidType& NewRow);

	UFUNCTION()
	void HandleBytesPropertyInsert(const FTTcEventContext& Context, const FTTcPrimitivePropertyBytesType& NewRow);

	UFUNCTION()
	void HandleComplexPropertyUpdate(const FTTcEventContext& Context, const FTTcComplexPropertyType& OldRow, const FTTcComplexPropertyType& NewRow);

	UFUNCTION()
	void HandleComplexPropertyInsert(const FTTcEventContext& Context, const FTTcComplexPropertyType& NewRow);

	UFUNCTION()
	void HandleSubscriptionError(FTTcErrorContext Context);

	/**
	 * Updates a child map widget by property name.
	 * @param PropertyName The name of the map property to update.
	 * @param NewMapData The new map data.
	 * @return True if a matching widget was found and updated.
	 */
	bool UpdateChildMapWidgetValue(const FString& PropertyName, const FTTcMapValueType& NewMapData);

	/**
	 * Updates a child array widget by property name.
	 * @param PropertyName The name of the array property to update.
	 * @param NewArrayData The new array data.
	 * @return True if a matching widget was found and updated.
	 */
	bool UpdateChildArrayWidgetValue(const FString& PropertyName, const FTTcArrayValueType& NewArrayData);

	/**
	 * Updates a child enum widget by property name.
	 * @param PropertyName The name of the enum property to update.
	 * @param NewEnumValue The new enum value (single selected value from Spacetime).
	 * @return True if a matching widget was found and updated.
	 */
	bool UpdateChildEnumWidgetValue(const FString& PropertyName, const FTTcEnumValueType& NewEnumValue);
};
