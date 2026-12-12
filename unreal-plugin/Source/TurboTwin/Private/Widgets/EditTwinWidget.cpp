// Copyright 2026 Arvikasoft.


#include "Widgets/EditTwinWidget.h"
#include "Kismet/KismetStringLibrary.h"
#include "Misc/DefaultValueHelper.h"
#include "Kismet/GameplayStatics.h"
#include "DigitalTwinManager.h"
#include "Handlers/WorkspaceSubsystem.h"
#include "Handlers/TwinFunctionLibrary.h"
#include "JsonHelperCommon.h"
#include "Widgets/TwinPropertiesButtonsWidget.h"

#include "ModuleBindings/Tables/TTcTwinPropertyTable.g.h"
#include "STDBFunctionLibrary.h"
#include "STDBConnectionManager.h"
#include "Widgets/TwinPropertyListWidget.h"
#include "Widgets/RelationshipWidget.h"

void UEditTwinWidget::NativePreConstruct()
{
	Super::NativePreConstruct();

	PropertiesListBox = (UTwinPropertyListWidget*)GetWidgetFromName(TEXT("Property_List"));
	Relationships = (URelationshipWidget*)GetWidgetFromName(TEXT("RelationshipBoxWidget"));
	TwinId = (UEditableTextBox*)GetWidgetFromName(TEXT("Twin_ID_Edit"));
	CoordX = (UEditableTextBox*)GetWidgetFromName(TEXT("Coord_X_Edit"));
	CoordY = (UEditableTextBox*)GetWidgetFromName(TEXT("Coord_Y_Edit"));
	CoordZ = (UEditableTextBox*)GetWidgetFromName(TEXT("Coord_Z_Edit"));
	Extends = (UEditableTextBox*)GetWidgetFromName(TEXT("Extends_Edit"));
	RelationshipBoxRef = (UScrollBox*)GetWidgetFromName(TEXT("RelationshipBox"));
	TwinPropertiesButtonsWidgetRef = (UTwinPropertiesButtonsWidget*)GetWidgetFromName(TEXT("TwinPropertiesButtonsWidget"));
	if (TwinPropertiesButtonsWidgetRef)
	{
		TwinPropertiesButtonsWidgetRef->OnBackCloseButtonClicked.AddDynamic(this, &UEditTwinWidget::OnCancelClicked);
		TwinPropertiesButtonsWidgetRef->OnSaveButtonClicked.AddDynamic(this, &UEditTwinWidget::OnSaveClicked);
	}
}

void UEditTwinWidget::LoadTwinContents(const FDTDLTwin& TwinRef, bool bIsForDiff, bool bIsForDiffBefore)
{
	PropertiesList = (UVerticalBox*)GetWidgetFromName(TEXT("Params_List"));
	if (!PropertiesList || !RelationshipBoxRef)
		return;

	PropertiesList->ClearChildren();
	RelationshipBoxRef->ClearChildren();
	CurrentComponent = "";
	bool bIsDark = false;

	TimerValues.Empty();
	for (FStringParam Param : TwinRef.Properties) {
		if (Param.ComponentId == "TurboTwinComponent") {
			TPair<FString, float> ValueParam;
			ValueParam.Key = Param.ValueName;
			ValueParam.Value = FCString::Atof(*Param.Value);
			TimerValues.Add(ValueParam);
		}
	}

	for (int32 i = 0; i < TwinRef.Properties.Num(); i++) {
		FStringParam Elem = TwinRef.Properties[i];
		bool bIsCombo = Elem.ValueType == EDTDLValueType::Enum;
		FString PropName = Elem.PropertyName;
		if (Elem.ValueName != "") {
			PropName = Elem.ValueName;
		}

		if (Elem.ComponentId != "" && CurrentComponent != Elem.ComponentId && Elem.ComponentId != "TurboTwinComponent") {
			CurrentComponent = Elem.ComponentId;
			CreatePropValueWidget("", "", Elem.ComponentId, bIsCombo, bIsDark, Elem.AvailableEnumValues, bIsForDiff, bIsForDiffBefore, Elem.ValueSchema);
			bIsDark = !bIsDark;
		}

		if (Elem.ComponentId != "TurboTwinComponent") {
			if (Elem.ValueType == EDTDLValueType::Array || Elem.ValueType == EDTDLValueType::Map) {
				CreateItemGroupWidget(Elem);
			}
			else {
				TArray<FString> Values;
				CreatePropValueWidget(PropName, Elem.Value, "", bIsCombo, bIsDark, Values, bIsForDiff, bIsForDiffBefore, Elem.ValueSchema);
				bIsDark = !bIsDark;
			}
		}
	}

	for (int32 i = 0; i < TwinRef.ExProperties.Num(); i++) {
		FStringParam Elem = TwinRef.ExProperties[i];
		bool bIsCombo = Elem.ValueType == EDTDLValueType::Enum;
		FString PropName = Elem.PropertyName;
		if (Elem.ValueName != "") {
			PropName = Elem.ValueName;
		}
		if (Elem.ComponentId != "" && CurrentComponent != Elem.ComponentId && Elem.ComponentId != "TurboTwinComponent") {
			CurrentComponent = Elem.ComponentId;
			CreatePropValueWidget("", "", Elem.ComponentId, bIsCombo, bIsDark, Elem.AvailableEnumValues, bIsForDiff, bIsForDiffBefore, Elem.ValueSchema);
			bIsDark = !bIsDark;
		}

		if (Elem.ComponentId != "TurboTwinComponent") {
			if (Elem.ValueType == EDTDLValueType::Array || Elem.ValueType == EDTDLValueType::Map) {
				CreateItemGroupWidget(Elem);
			}
			else {
				CreatePropValueWidget(PropName, Elem.Value, "", bIsCombo, bIsDark, Elem.AvailableEnumValues, bIsForDiff, bIsForDiffBefore, Elem.ValueSchema);
				bIsDark = !bIsDark;
			}
		}
	}

	/** Adding Outgoing Relationships */
	UUserWidget* OutgoingGroupWidget = CreateWidget(this, ItemGroupWidgetClass);
	UItemGroupWidget* OutgoingGroup = Cast<UItemGroupWidget>(OutgoingGroupWidget);
	OutgoingGroup->SetupGroup("Outgoing Relationships", ETwinPropertyItemType::RelationshipItem, true);
	OutgoingGroup->ItemGroupWidgetClass = ItemGroupWidgetClass;
	OutgoingGroup->_TwinId = TwinRef.TwinId;
	OutgoingGroup->ToggleDeleteButton(ESlateVisibility::Collapsed);

	for (FDTDLRelationship RelationshipRef : TwinRef.OutgoingRelationships) {
		UUserWidget* ItemGroupWidget = CreateWidget(this, ItemGroupWidgetClass);
		UItemGroupWidget* ItemGroup = Cast<UItemGroupWidget>(ItemGroupWidget);
		if (ItemGroup != nullptr) {
			RelationshipRef.Type = "Outgoing";
			ItemGroup->SetupRelationshipGroup(RelationshipRef, TwinRef.TwinId, false);
			ItemGroup->ToggleDeleteButton(ESlateVisibility::Visible);
			OutgoingGroup->AddGroup(ItemGroup);
		}
	}
	if (RelationshipBoxRef)
	{
		RelationshipBoxRef->AddChild(OutgoingGroup);
	}

	/** Adding Incoming Relationships */
	UUserWidget* IncomingGroupWidget = CreateWidget(this, ItemGroupWidgetClass);
	UItemGroupWidget* IncomingGroup = Cast<UItemGroupWidget>(IncomingGroupWidget);
	IncomingGroup->SetupGroup("Incoming Relationships", ETwinPropertyItemType::RelationshipItem, false);
	IncomingGroup->ItemGroupWidgetClass = ItemGroupWidgetClass;
	IncomingGroup->_TwinId = TwinRef.TwinId;
	IncomingGroup->ToggleDeleteButton(ESlateVisibility::Collapsed);

	for (FDTDLRelationship RelationshipRef : TwinRef.IncomingRelationships) {
		UUserWidget* ItemGroupWidget = CreateWidget(this, ItemGroupWidgetClass);
		UItemGroupWidget* ItemGroup = Cast<UItemGroupWidget>(ItemGroupWidget);
		if (ItemGroup != nullptr) {
			RelationshipRef.Type = "Incoming";
			ItemGroup->SetupRelationshipGroup(RelationshipRef, TwinRef.TwinId, false);
			ItemGroup->ToggleDeleteButton(ESlateVisibility::Collapsed);
			IncomingGroup->AddGroup(ItemGroup);
		}
	}
	if (RelationshipBoxRef)
	{
		RelationshipBoxRef->AddChild(IncomingGroup);
	}
}

void UEditTwinWidget::LoadTwinContentsEx(bool bIsForDiff, bool bIsForDiffBefore)
{
	PropertiesList = (UVerticalBox*)GetWidgetFromName(TEXT("Params_List"));
	if (!PropertiesList || !RelationshipBoxRef)
		return;

	PropertiesList->ClearChildren();
	RelationshipBoxRef->ClearChildren();
	CurrentComponent = "";
	bool bIsDark = false;

	TimerValues.Empty();
	for (FStringParam Param : Twin.Properties) {
		if (Param.ComponentId == "TurboTwinComponent") {
			TPair<FString, float> ValueParam;
			ValueParam.Key = Param.ValueName;
			ValueParam.Value = FCString::Atof(*Param.Value);
			TimerValues.Add(ValueParam);
		}
	}

	for (int32 i = 0; i < Twin.Properties.Num(); i++) {
		FStringParam Elem = Twin.Properties[i];
		bool bIsCombo = Elem.ValueType == EDTDLValueType::Enum;
		FString PropName = Elem.PropertyName;
		if (Elem.ValueName != "") {
			PropName = Elem.ValueName;
		}

		if (Elem.ComponentId != "" && CurrentComponent != Elem.ComponentId && Elem.ComponentId != "TurboTwinComponent") {
			CurrentComponent = Elem.ComponentId;
			CreatePropValueWidget("", "", Elem.ComponentId, bIsCombo, bIsDark, Elem.AvailableEnumValues, bIsForDiff, bIsForDiffBefore, Elem.ValueSchema);
			bIsDark = !bIsDark;
		}

		if (Elem.ComponentId != "TurboTwinComponent") {
			if (Elem.ValueType == EDTDLValueType::Array || Elem.ValueType == EDTDLValueType::Map) {
				CreateItemGroupWidget(Elem);
			}
			else {
				TArray<FString> Values;
				CreatePropValueWidget(PropName, Elem.Value, "", bIsCombo, bIsDark, Values, bIsForDiff, bIsForDiffBefore, Elem.ValueSchema);
				bIsDark = !bIsDark;
			}
		}
	}

	for (int32 i = 0; i < Twin.ExProperties.Num(); i++) {
		FStringParam Elem = Twin.ExProperties[i];
		bool bIsCombo = Elem.ValueType == EDTDLValueType::Enum;
		FString PropName = Elem.PropertyName;
		if (Elem.ValueName != "") {
			PropName = Elem.ValueName;
		}
		if (Elem.ComponentId != "" && CurrentComponent != Elem.ComponentId && Elem.ComponentId != "TurboTwinComponent") {
			CurrentComponent = Elem.ComponentId;
			CreatePropValueWidget("", "", Elem.ComponentId, bIsCombo, bIsDark, Elem.AvailableEnumValues, bIsForDiff, bIsForDiffBefore, Elem.ValueSchema);
			bIsDark = !bIsDark;
		}

		if (Elem.ComponentId != "TurboTwinComponent") {
			if (Elem.ValueType == EDTDLValueType::Array || Elem.ValueType == EDTDLValueType::Map) {
				CreateItemGroupWidget(Elem);
			}
			else {
				CreatePropValueWidget(PropName, Elem.Value, "", bIsCombo, bIsDark, Elem.AvailableEnumValues, bIsForDiff, bIsForDiffBefore, Elem.ValueSchema);
				bIsDark = !bIsDark;
			}
		}
	}

	/** Adding Outgoing Relationships */
	UUserWidget* OutgoingGroupWidget = CreateWidget(this, ItemGroupWidgetClass);
	UItemGroupWidget* OutgoingGroup = Cast<UItemGroupWidget>(OutgoingGroupWidget);
	OutgoingGroup->SetupGroup("Outgoing Relationships", ETwinPropertyItemType::RelationshipItem, true);
	OutgoingGroup->ItemGroupWidgetClass = ItemGroupWidgetClass;
	OutgoingGroup->_TwinId = Twin.TwinId;
	OutgoingGroup->ToggleDeleteButton(ESlateVisibility::Collapsed);

	for (FDTDLRelationship RelationshipRef : Twin.OutgoingRelationships) {
		UUserWidget* ItemGroupWidget = CreateWidget(this, ItemGroupWidgetClass);
		UItemGroupWidget* ItemGroup = Cast<UItemGroupWidget>(ItemGroupWidget);
		if (ItemGroup != nullptr) {
			RelationshipRef.Type = "Outgoing";
			ItemGroup->SetupRelationshipGroup(RelationshipRef, Twin.TwinId, false);
			ItemGroup->ToggleDeleteButton(ESlateVisibility::Visible);
			OutgoingGroup->AddGroup(ItemGroup);
		}
	}
	if (RelationshipBoxRef)
	{
		RelationshipBoxRef->AddChild(OutgoingGroup);
	}

	/** Adding Incoming Relationships */
	UUserWidget* IncomingGroupWidget = CreateWidget(this, ItemGroupWidgetClass);
	UItemGroupWidget* IncomingGroup = Cast<UItemGroupWidget>(IncomingGroupWidget);
	IncomingGroup->SetupGroup("Incoming Relationships", ETwinPropertyItemType::RelationshipItem, false);
	IncomingGroup->ItemGroupWidgetClass = ItemGroupWidgetClass;
	IncomingGroup->_TwinId = Twin.TwinId;
	IncomingGroup->ToggleDeleteButton(ESlateVisibility::Collapsed);

	for (FDTDLRelationship RelationshipRef : Twin.IncomingRelationships) {
		UUserWidget* ItemGroupWidget = CreateWidget(this, ItemGroupWidgetClass);
		UItemGroupWidget* ItemGroup = Cast<UItemGroupWidget>(ItemGroupWidget);
		if (ItemGroup != nullptr) {
			RelationshipRef.Type = "Incoming";
			ItemGroup->SetupRelationshipGroup(RelationshipRef, Twin.TwinId, false);
			ItemGroup->ToggleDeleteButton(ESlateVisibility::Collapsed);
			IncomingGroup->AddGroup(ItemGroup);
		}
	}
	if (RelationshipBoxRef)
	{
		RelationshipBoxRef->AddChild(IncomingGroup);
	}
}

void UEditTwinWidget::SetCoordinates(const FVector& Coordinates, bool bReplace)
{
	FVector LongLat = Coordinates;

	CoordX = (UEditableTextBox*)GetWidgetFromName(TEXT("Coord_X_Edit"));
	CoordY = (UEditableTextBox*)GetWidgetFromName(TEXT("Coord_Y_Edit"));
	CoordZ = (UEditableTextBox*)GetWidgetFromName(TEXT("Coord_Z_Edit"));

	FString CoordVal = FString::SanitizeFloat(LongLat.X);
	if (CoordX) {
		CoordX->SetText(FText::FromString(CoordVal));
	}

	CoordVal = FString::SanitizeFloat(LongLat.Y);
	if (CoordY) {
		CoordY->SetText(FText::FromString(CoordVal));
	}

	CoordVal = FString::SanitizeFloat(LongLat.Z);
	if (CoordZ) {
		CoordZ->SetText(FText::FromString(CoordVal));
	}
}

void UEditTwinWidget::UpdateParams(const FDTDLTwin& TwinRef, bool bNoEditing, bool bIsForDiff, bool bIsForDiffBefore)
{
	bReadOnly = bNoEditing;
	TwinReference = TwinRef;

	AActor* DigitalTwinActor = UGameplayStatics::GetActorOfClass(this, ADigitalTwinManager::StaticClass());
	DTwinManager = Cast<ADigitalTwinManager>(DigitalTwinActor);

	// Spacetime auto-syncs data - use the passed-in TwinRef directly

	TwinId = (UEditableTextBox*)GetWidgetFromName(TEXT("Twin_ID_Edit"));
	if (TwinId != nullptr) {
		TwinId->SetIsReadOnly(bReadOnly);
		TwinId->SetText(FText::FromString(TwinRef.TwinId));
		TwinId->SetToolTipText(FText::FromString(TwinRef.TwinId));
	}

	Extends = (UEditableTextBox*)GetWidgetFromName(TEXT("Extends_Edit"));
	if (Extends != nullptr) {
		Extends->SetIsReadOnly(bReadOnly);
		Extends->SetText(FText::FromString(TwinRef.ModelId));
		Extends->SetToolTipText(FText::FromString(TwinRef.ModelId));
	}

	FVector Coords = UTwinFunctionLibrary::GetCoordinatesFromDTDLTwin(TwinRef);
	SetCoordinates(Coords, true);

	//GetWorld()->GetTimerManager().SetTimer(UpdateTimer, this, &UEditTwinWidget::OnUpdate, 0.1f, true);
	LoadTwinContents(TwinReference, bIsForDiff, bIsForDiffBefore);
}

void UEditTwinWidget::CopyDataFromOtherTwin(const FDTDLTwin& OtherTwin)
{
	if (OtherTwin.TwinId != "" && DTwinManager != nullptr) {
		UTwinFunctionLibrary::DuplicateTwin(OtherTwin.TwinId, TwinReference, DTwinManager);
		LoadTwinContents(TwinReference, false, false);
	}
}

void UEditTwinWidget::OnUpdateTwinCoordinates_Implementation(const FVector& Coordinates)
{
	SetCoordinates(Coordinates, true);
}

void UEditTwinWidget::SetIsNew(FString ExtendedModelId)
{
	/** Empty property list */
	PropertiesList = (UVerticalBox*)GetWidgetFromName(TEXT("Params_List"));

	/** Setting default values for new twin */
	bIsNew = true;
	bReadOnly = false;
	//TwinReference.ModelId = ExtendedModelId;

	/** Loading twin contents */
	//LoadTwinContents(TwinReference, false, false);

	/** Setting main params for new twin */
	TwinId = (UEditableTextBox*)GetWidgetFromName(TEXT("Twin_ID_Edit"));
	if (TwinId != nullptr) {
		TwinId->SetIsReadOnly(false);
	}

	//Extends = (UEditableTextBox*)GetWidgetFromName(TEXT("Extends_Edit"));

	//if (Extends != nullptr) {
	//	//Extends->SetText(FText::FromString(ExtendedModelId));
	//}

	//TArray<AActor*> DigitalTwinActors;
	//UGameplayStatics::GetAllActorsOfClass(this, ADigitalTwinManager::StaticClass(), DigitalTwinActors);

	//if (DigitalTwinActors.Num() > 0) {
	//	/** Trying get reference to DigitalTwinManager object in the scene for further use */
	//	DTwinManager = Cast<ADigitalTwinManager>(DigitalTwinActors[0]);

	//	/** Setting coordinates to 0 by default for newly created twin */
	//	if (DTwinManager != nullptr) {
	//		SetCoordinates(DTwinManager->GetGeographicalOrigin(), true);
	//	}
	//}
}

void UEditTwinWidget::LoadTwinProperties(
	FString InConnectionName,
	FString DigitalTwinId,
	FString ParentDtmi,
	bool bIsForDiff,
	bool bIsForDiffBefore
)
{
	if (!PropertiesListBox || !Relationships)
	{
		UE_LOG(LogTemp, Error, TEXT("LoadTwinProperties: UI widgets not initialized"));
		return;
	}

	//PropertiesList->ClearChildren();
	RelationshipBoxRef->ClearChildren();

	FSTDBTypeHolder Properties;
	USTDBFunctionLibrary::GetTwinPrimitiveProperties(
		DigitalTwinId,
		ParentDtmi,
		Properties,
		InConnectionName
	);

	PropertiesListBox->PopulatePropertiesInUi(
		Properties,
		bIsForDiff
	);

	// If this is not a new twin.
	if (!DigitalTwinId.IsEmpty())
	{
		if (UEditableTextBox* TwinIdBox =
			Cast<UEditableTextBox>(GetWidgetFromName(TEXT("Twin_ID_Edit"))))
		{
			TwinIdBox->SetText(FText::FromString(DigitalTwinId));
		}

		if (UEditableTextBox* ExtendsBox =
			Cast<UEditableTextBox>(GetWidgetFromName(TEXT("Extends_Edit"))))
		{
			ExtendsBox->SetText(
				FText::FromString(
					USTDBFunctionLibrary::GetTwinDtmi(DigitalTwinId, InConnectionName)
				)
			);
		}

	}

	SetCoordinates(
		USTDBFunctionLibrary::GetTwinMetadataLocation(
			DigitalTwinId,
			InConnectionName
		),
		true
	);

	TArray<FTTcTwinRelationshipInstanceType> AllRelationships =
		Relationships->FetchRelationships(InConnectionName, DigitalTwinId);

	Relationships->PopulateRelationships(
		AllRelationships
	);
}

void UEditTwinWidget::CreatePropValueWidget(FString PropName, FString PropValue, const FString& ComponentName, bool bIsCombo, bool IsDark,
	TArray<FString>& ComboValues, bool bIsForDiff, bool bIsForDiffBefore, FString Schema)
{
	UUserWidget* PropValueWidget = CreateWidget(this, PropertyWidgetClass);
	UPropertyValueWidget* PropWidget = Cast<UPropertyValueWidget>(PropValueWidget);
	if (PropWidget != nullptr) {
		if (bIsCombo) {
			PropWidget->FillCombo(ComboValues);
		}
		float TimerValue = TimerValues.FindRef(PropName);
		PropWidget->Schema = Schema;
		PropWidget->SetupWidget(PropName, PropValue, ComponentName, bIsCombo, IsDark, bReadOnly, TimerValue, bIsForDiff, bIsForDiffBefore, bIsEditorModeCeePlusPlus);
		PropertiesList->AddChild(PropWidget);
	}
}

void UEditTwinWidget::CreateItemGroupWidget(const FStringParam& ParamRef)
{
	for (int32 i = 0; i < PropertiesList->GetChildrenCount(); i++) {
		UItemGroupWidget* ItemGroup = Cast<UItemGroupWidget>(PropertiesList->GetChildAt(i));
		if (ItemGroup != nullptr && ItemGroup->GroupName == ParamRef.PropertyName) {
			ItemGroup->CreateArrayItem(ParamRef);
			return;
		}
	}

	UUserWidget* ItemGroupWidget = CreateWidget(this, ItemGroupWidgetClass);
	UItemGroupWidget* ItemGroup = Cast<UItemGroupWidget>(ItemGroupWidget);
	if (ItemGroup != nullptr && RelationshipBoxRef) {
		if (ParamRef.ValueType == EDTDLValueType::Array) {
			ItemGroup->SetupGroup(ParamRef.PropertyName, ETwinPropertyItemType::ArrayItem, true);
			ItemGroup->CreateArrayItem(ParamRef);
		}
		else if (ParamRef.ValueType == EDTDLValueType::Map) {
			ItemGroup->SetupGroup(ParamRef.PropertyName, ETwinPropertyItemType::MapItem, true);
			ItemGroup->CreateArrayItem(ParamRef);
		}
		RelationshipBoxRef->AddChild(ItemGroup);
	}
}

void UEditTwinWidget::CreateRelationshipGroupWidget(const FDTDLRelationship& Relationship, const FString& _TwinId)
{
	UUserWidget* ItemGroupWidget = CreateWidget(this, ItemGroupWidgetClass);
	UItemGroupWidget* ItemGroup = Cast<UItemGroupWidget>(ItemGroupWidget);
	if (ItemGroup != nullptr && RelationshipBoxRef) {
		ItemGroup->SetupRelationshipGroup(Relationship, _TwinId, false);
		RelationshipBoxRef->AddChild(ItemGroup);
	}
}

void UEditTwinWidget::OnUpdate()
{
	// Spacetime auto-syncs - no need to poll for updates
	// Coordinates are fetched from Spacetime directly when needed
	if (DTwinManager != nullptr) {
		SetCoordinates(UTwinFunctionLibrary::GetCoordinatesFromDTDLTwin(TwinReference), true);
	}
}

void UEditTwinWidget::OnSaveClicked()
{
	if (!PropertiesListBox)
	{
		UE_LOG(LogTemp, Error, TEXT("PropertiesListBox is null!"));
		return;
	}

	if (!TwinId)
	{
		UE_LOG(LogTemp, Error, TEXT("TwinId widget is null!"));
		return;
	}

	TArray<FTTcTwinPropertyDataType> PropertyData;
	FString CurrentTwinId = TwinId->GetText().ToString();

	TwinData.Twin.TwinId = CurrentTwinId;

	if (Extends != nullptr) {
		TwinData.Twin.Dtmi = Extends->GetText().ToString();
	}

	// 1. Get properties from UI
	FSTDBTypeHolder TypeHolder = PropertiesListBox->GetPropertiesFromUi();

	// 2. Generic Lambda to process each list
	// We access 'v.Value' assuming the wrapper struct has a field named 'Value'.
	auto ProcessProperties = [&](const auto& SourceArray, auto FactoryFunc)
		{
			for (const auto& PropItem : SourceArray)
			{
				FTTcTwinPropertyDataType NewProp;
				NewProp.Name = PropItem.Name;
				NewProp.TwinId = CurrentTwinId;

				// Pass the inner raw data (PropItem.Data.Value) to the factory
				FTTcPrimitiveValueType PrimitiveVal = FactoryFunc(PropItem.Data);

				NewProp.Value = FTTcPropertyValueType::Primitive(PrimitiveVal);
				PropertyData.Add(NewProp);
			}
		};

	// 3. Map Data (Accessing .Value inside the wrappers)

	// --- Integers ---
	ProcessProperties(TypeHolder.IntegerTypes, [](const auto& v) { return FTTcPrimitiveValueType::Integer(v.Value); });
	ProcessProperties(TypeHolder.UnsignedIntegerTypes, [](const auto& v) { return FTTcPrimitiveValueType::UnsignedInteger(v.Value); });
	ProcessProperties(TypeHolder.LongTypes, [](const auto& v) { return FTTcPrimitiveValueType::Long(v.Value); });
	ProcessProperties(TypeHolder.UnsignedLongTypes, [](const auto& v) { return FTTcPrimitiveValueType::UnsignedLong(v.Value); });
	ProcessProperties(TypeHolder.ShortTypes, [](const auto& v) { return FTTcPrimitiveValueType::Short(v.Value); });
	ProcessProperties(TypeHolder.UnsignedShortTypes, [](const auto& v) { return FTTcPrimitiveValueType::UnsignedShort(v.Value); });
	ProcessProperties(TypeHolder.ByteTypes, [](const auto& v) { return FTTcPrimitiveValueType::Byte(v.Value); });
	ProcessProperties(TypeHolder.UnsignedByteTypes, [](const auto& v) { return FTTcPrimitiveValueType::UnsignedByte(v.Value); });

	// --- Floating Point ---
	ProcessProperties(TypeHolder.FloatTypes, [](const auto& v) { return FTTcPrimitiveValueType::Float(v.Value); });
	ProcessProperties(TypeHolder.DoubleTypes, [](const auto& v) { return FTTcPrimitiveValueType::Double(v.Value); });
	ProcessProperties(TypeHolder.DecimalTypes, [](const auto& v) { return FTTcPrimitiveValueType::Decimal(v.Value); });

	// --- Boolean ---
	ProcessProperties(TypeHolder.BoolTypes, [](const auto& v) { return FTTcPrimitiveValueType::Boolean(v.Value); });

	// --- Strings & UUID ---
	ProcessProperties(TypeHolder.StringTypes, [](const auto& v) { return FTTcPrimitiveValueType::String(v.Value); });
	ProcessProperties(TypeHolder.UuidTypes, [](const auto& v) { return FTTcPrimitiveValueType::Uuid(v.Value); });

	// --- Time & Date ---
	ProcessProperties(TypeHolder.DateTypes, [](const auto& v) { return FTTcPrimitiveValueType::Date(v.Value); });
	ProcessProperties(TypeHolder.DateTimeTypes, [](const auto& v) { return FTTcPrimitiveValueType::DateTime(v.Value); });
	ProcessProperties(TypeHolder.TimeTypes, [](const auto& v) { return FTTcPrimitiveValueType::Time(v.Value); });
	ProcessProperties(TypeHolder.DurationTypes, [](const auto& v) { return FTTcPrimitiveValueType::Duration(v.Value); });

	// --- Binary ---
	ProcessProperties(TypeHolder.BytesTypes, [](const auto& v) { return FTTcPrimitiveValueType::Bytes(v.Value); });


	// 4. Assign and Finish
	TwinData.Properties = PropertyData;

	// 5. Actually save to Spacetime
	if (bIsNew)
	{
		// For new twins, create in Spacetime first
		FString ModelDtmi = Extends ? Extends->GetText().ToString() : TEXT("");

		// Get coordinates from UI
		double Longitude = CoordX ? FCString::Atod(*CoordX->GetText().ToString()) : 0.0;
		double Latitude = CoordY ? FCString::Atod(*CoordY->GetText().ToString()) : 0.0;
		double Elevation = CoordZ ? FCString::Atod(*CoordZ->GetText().ToString()) : 0.0;

		// Resolve connection name
		FString EffectiveConnectionName = ConnectionName;
		if (EffectiveConnectionName.IsEmpty())
		{
			// Try to get from active connections or use default
			USTDBConnectionManager* ConnMgr = GEngine ? GEngine->GetEngineSubsystem<USTDBConnectionManager>() : nullptr;
			if (ConnMgr)
			{
				TArray<FString> ActiveConns = ConnMgr->GetActiveConnectionIds();
				if (ActiveConns.Num() > 0)
				{
					EffectiveConnectionName = ActiveConns[0];
				}
			}
			if (EffectiveConnectionName.IsEmpty())
			{
				EffectiveConnectionName = TEXT("mainconnection");
			}
		}

		UE_LOG(LogTemp, Log, TEXT("Creating new twin in STDB: TwinId=%s, Model=%s, Connection=%s"),
			*CurrentTwinId, *ModelDtmi, *EffectiveConnectionName);

		bool bSuccess = USTDBFunctionLibrary::CreateTwinWithMetadata(
			CurrentTwinId,
			ModelDtmi,
			Latitude,
			Longitude,
			Elevation,
			GetLocationMode(),
			GetStreamName(),
			EffectiveConnectionName
		);

		if (bSuccess)
		{
			UE_LOG(LogTemp, Log, TEXT("Twin created successfully in STDB: %s"), *CurrentTwinId);

			// Save property values for the new twin
			if (PropertyData.Num() > 0)
			{
				UE_LOG(LogTemp, Log, TEXT("Saving %d property values for new twin: %s"), PropertyData.Num(), *CurrentTwinId);
				USTDBFunctionLibrary::UpdateTwinProperties(CurrentTwinId, TypeHolder, EffectiveConnectionName);
			}

			OnSaveTwinCompleted(true);

			// Close the widget (same as back button)
			UnhighlightRequested.Broadcast();
			RemoveFromParent();
		}
		else
		{
			UE_LOG(LogTemp, Error, TEXT("Failed to create twin in STDB: %s"), *CurrentTwinId);
		}
	}
	else
	{
		// For existing twins, properties are already saved via Enter key
		// Just notify completion and close
		OnSaveTwinCompleted(false);

		// Close the widget (same as back button)
		UnhighlightRequested.Broadcast();
		RemoveFromParent();
	}

	// Log count for verification
	UE_LOG(LogTemp, Log, TEXT("Processed %d properties for Twin: %s"), PropertyData.Num(), *CurrentTwinId);
}

void UEditTwinWidget::OnCancelClicked()
{
	UnhighlightRequested.Broadcast();
}