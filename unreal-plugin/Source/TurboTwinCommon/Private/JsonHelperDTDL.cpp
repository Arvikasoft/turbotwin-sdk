// Copyright 2026 Arvikasoft.

#include "JsonHelperDTDL.h"
#include "Kismet/KismetStringLibrary.h"

namespace JsonHelperDTDL {

	bool GetDTDLModelFieldFromDTDLJson(const FString& Json, FDTDLModel& Model)
	{
		bool Success = false;
		TSharedPtr<FJsonObject> Object = JsonHelperCommon::GetJsonSetup(Json, Success);
		if (Success) {
			const TSharedPtr<FJsonObject>* model;
			if (Object->TryGetObjectField(TEXT("model"), model)) {
				Success = JsonHelperDTDL::ExtractModel(*model, Model);
			}
		}

		return Success;
	}

	bool GetDTDLModelFieldFromJson(const FString& Json, FDTDLModel& Model)
	{
		bool Success = false;
		TSharedPtr<FJsonObject> Object = JsonHelperCommon::GetJsonSetup(Json, Success);
		if (Success) {
			Success = JsonHelperDTDL::ExtractModel(Object, Model);
		}

		return Success;
	}

	void GetObjectArrayFieldFromJson(const FString& Json, const FString& Key, TArray<FDTDLModel>& ModelsList, bool& Success, bool bIsBaseDTDLModel)
	{
		TSharedPtr<FJsonObject> Object = JsonHelperCommon::GetJsonSetup(Json, Success);
		if (!Success) {
			return;
		}
		TArray<TSharedPtr<FJsonValue>> FieldArray = Object->GetArrayField(Key);

		// Check if source is from web response
		if (bIsBaseDTDLModel) {
			for (int32 i = 0; i < FieldArray.Num(); i++) {
				TSharedPtr<FJsonObject> obj = FieldArray[i]->AsObject();
				const TSharedPtr<FJsonObject>* model;
				if (obj->TryGetObjectField(TEXT("model"), model)) {
					FDTDLModel tData;
					tData.Index = i;
					bool bExtractSuccess = JsonHelperDTDL::ExtractModel(*model, tData);
					if (bExtractSuccess) {
						ModelsList.Add(tData);
					}
					else {
						Success = false;
					}

				}
			}
		}
		// If source is coming from graph file
		else {
			for (int32 i = 0; i < FieldArray.Num(); i++) {
				TSharedPtr<FJsonObject> obj = FieldArray[i]->AsObject();
				FDTDLModel tData;
				tData.Id = obj->GetStringField(TEXT("@id"));
				tData.Type = obj->GetStringField(TEXT("@type"));
				tData.Extends = obj->GetStringField(TEXT("extends"));

				/**Getting display name property*/
				tData.DisplayName.Empty();

				TPair<FString, FString> lang;
				TSharedPtr<FJsonObject> object = obj->GetObjectField(TEXT("displayName"));

				for (const auto& Obj : object->Values)
				{
					lang.Key = *Obj.Key;
					lang.Value = Obj.Value->AsString();
					tData.DisplayName.Add(lang);
				}

				/**Getting context property*/
				tData.ContextV3.Empty();

				FString context = obj->GetStringField(TEXT("@context"));

				if (context == "") {
					FJsonSerializableArray Array;
					Success = obj->TryGetStringArrayField(TEXT("@context"), Array);
					for (int32 j = 0; j < Array.Num(); j++) {
						tData.ContextV3.Add(Array[j]);
					}
				}
				else {
					tData.ContextV3.Add(context);
				}

				tData.Index = i;
				tData.bIsLocal = true;
				TArray<TSharedPtr<FJsonValue>> propFieldArray = obj->GetArrayField(TEXT("contents"));
				for (int32 j = 0; j < propFieldArray.Num(); j++) {
					TSharedPtr<FJsonObject> propObj = propFieldArray[j]->AsObject();
					FDTDLProperty Property;
					Property.Type = propObj->GetStringField(TEXT("@type"));
					Property.Name = propObj->GetStringField(TEXT("name"));
					Property.Schema = propObj->GetStringField(TEXT("schema"));
					Property.Writable = propObj->GetBoolField(TEXT("writable"));
					//tData.Contents.Add(Property);
				}
				ModelsList.Add(tData);
			}
		}

	}

	bool GetRelationshipListFromJson(const FString& Json, const FString& Key, TArray<FDTDLRelationship>& Relationships, bool bIsOutgoing)
	{
		bool Success;
		TSharedPtr<FJsonObject> Object = JsonHelperCommon::GetJsonSetup(Json, Success);
		if (!Success) {
			return false;
		}

		const TArray<TSharedPtr<FJsonValue>>* FieldArray;
		Object->TryGetArrayField(Key, FieldArray);

		Relationships.Empty();
		if (bIsOutgoing) {
			for (auto& JsonValue : *FieldArray) {
				if (JsonValue.IsValid()) {
					TSharedPtr<FJsonObject> obj = JsonValue->AsObject();
					FDTDLRelationship Relationship;
					if (!obj->TryGetStringField(TEXT("$relationshipId"), Relationship.RelationshipId)) {
						return false;
					}
					if (!obj->TryGetStringField(TEXT("$sourceId"), Relationship.SourceId)) {
						return false;
					}
					if (!obj->TryGetStringField(TEXT("$targetId"), Relationship.TargetId)) {
						return false;
					}
					if (!obj->TryGetStringField(TEXT("$relationshipName"), Relationship.RelationshipName)) {
						return false;
					}
					obj->TryGetBoolField(TEXT("$writable"), Relationship.Writable);

					Relationships.Add(Relationship);
				}
			}
		}
		else {
			for (auto& JsonValue : *FieldArray) {
				if (JsonValue.IsValid()) {
					TSharedPtr<FJsonObject> obj = JsonValue->AsObject();
					FDTDLRelationship Relationship;
					if (!obj->TryGetStringField(TEXT("$relationshipId"), Relationship.RelationshipId)) {
						return false;
					}
					if (!obj->TryGetStringField(TEXT("$sourceId"), Relationship.SourceId)) {
						return false;
					}
					if (!obj->TryGetStringField(TEXT("$relationshipName"), Relationship.RelationshipName)) {
						return false;
					}
					if (!obj->TryGetStringField(TEXT("$relationshipLink"), Relationship.RelationshipLink)) {
						return false;
					}
					obj->TryGetBoolField(TEXT("$writable"), Relationship.Writable);

					Relationships.Add(Relationship);
				}
			}
		}
		return true;
	}

	bool ExtractModel(const TSharedPtr<FJsonObject>& model, FDTDLModel& tData)
	{
		/** Exetarcting id from model */
		if (!ExtractId(model, tData)) {
			return false;
		}

		/** Extracting model type data */
		if (!ExtractTypes(model, tData)) {
			return false;
		}

		/** Extracting model extends list */
		if (!ExtractExtends(model, tData)) {
			return false;
		}

		/**Getting context property*/
		if (!ParseContexts(model, tData)) {
			return false;
		}

		bool NameFound;
		tData.Name = JsonHelperDTDL::ExtractModelName(tData.Id, NameFound);

		/**Getting display name property*/
		bool DisplayNameExist;
		TPair<FString, FString> DisplayName = ParseDisplayName(model, DisplayNameExist);
		if (DisplayNameExist) {
			tData.DisplayName.Add(DisplayName);
		}

		/**Contents extraction*/
		tData.bIsLocal = false;
		const TArray<TSharedPtr<FJsonValue>>* propFieldArray;
		if (model->TryGetArrayField(TEXT("contents"), propFieldArray)) {
			ExtractContents((*propFieldArray), tData);
		}
		return true;
	}

	bool ExtractId(const TSharedPtr<FJsonObject>& model, FDTDLModel& tData)
	{
		return model->TryGetStringField(TEXT("@id"), tData.Id);
	}

	bool ExtractTypes(const TSharedPtr<FJsonObject>& model, FDTDLModel& tData)
	{
		FString type;
		FJsonSerializableArray types;
		if (model->TryGetStringField(TEXT("@type"), type)) {
			tData.Type = type;
			return true;
		}
		else if (model->TryGetStringArrayField(TEXT("@type"), types)) {
			tData.Types = types;
			return true;
		}
		return false;
	}

	bool ExtractExtends(const TSharedPtr<FJsonObject>& model, FDTDLModel& tData)
	{
		FString extends;
		FJsonSerializableArray extendsArray;
		tData.ModelType = EModelType::None;
		if ((model)->TryGetStringField(TEXT("extends"), extends)) {

			if (extends.IsEmpty()) {
				//Empty extends not allowed
				return false;
			}
			tData.Extends = extends;
			tData.ModelType = EModelType::Leaf;
			return true;
		}
		//Should set tData.Extends.
		else if ((model)->TryGetStringArrayField(TEXT("extends"), extendsArray)) {
			for (int32 j = 0; j < extendsArray.Num(); j++) {
				tData.ExtendsList.Add(extendsArray[j]);
			}
			tData.ModelType = EModelType::Leaf;
			return true;
		}
		else {

			tData.ModelType = EModelType::Root;
			return true;
		}

		return true;
	}

	FString ExtractModelName(const FString& Line, bool& Success)
	{

		//TODO Better Error handling

		Success = true;

		int32 sIndex, eIndex;
		Line.FindLastChar(':', sIndex);
		Line.FindLastChar(';', eIndex);
		FString ReturnValue = UKismetStringLibrary::GetSubstring(Line, sIndex + 1, eIndex - sIndex - 1);
		if (ReturnValue.IsEmpty()) {
			Success = false;
		}
		return ReturnValue;
	}

	bool ExtractContents(const TArray<TSharedPtr<FJsonValue>> FieldArray, FDTDLModel& Model)
	{
		Model.ResetModel();
		for (int32 i = 0; i < FieldArray.Num(); i++) {
			const TSharedPtr<FJsonObject>* Obj;
			if (FieldArray[i]->TryGetObject(Obj)) {
				EContentType ContentType = GetContentType((*Obj));
				if (ContentType == EContentType::Property) {

					FDTDLProperty Property;
					if (!ExtractProperty((*Obj), Property)) {
						return false;
					}
					bool NameFound;
					Property.ParentId = JsonHelperDTDL::ExtractModelName(Model.Id, NameFound);
					Model.Contents.Properties.Add(Property);
				}
				else if (ContentType == EContentType::Relationship) {

					FDTDLRelationship Relationship;
					if (!ExtractRelationship((*Obj), Relationship)) {
						return false;
					}
					bool NameFound;
					Relationship.ParentId = JsonHelperDTDL::ExtractModelName(Model.Id, NameFound);
					Model.Contents.Relationships.Add(Relationship);
				}
				else if (ContentType == EContentType::DTDL_Component) {

					FDTDLComponent Component;
					if (!ExtractComponent((*Obj), Component)) {
						return false;
					}
					bool NameFound;
					Component.ParentId = JsonHelperDTDL::ExtractModelName(Model.Id, NameFound);
					Model.Contents.Components.Add(Component);
				}
				else  if (ContentType == EContentType::Telemetry) {

					FDTDLProperty Telemetry;
					if (!ExtractTelemetry((*Obj), Telemetry)) {
						return false;
					}
					bool NameFound;
					Telemetry.ParentId = JsonHelperDTDL::ExtractModelName(Model.Id, NameFound);
					Model.Contents.Telemetries.Add(Telemetry);
				}
			}
		}
		return true;
	}

	bool ExtractRelationship(const TSharedPtr<FJsonObject> JsonObj, FDTDLRelationship& Relationship) {


		if (!JsonObj->TryGetStringField(TEXT("@type"), Relationship.Type)) {
			return false;
		}
		if (Relationship.Type != "Relationship") {
			return false;
		}

		ParsePropertyName(JsonObj, Relationship.Name);
		ParsePropertyWritable(JsonObj, Relationship.Writable);


		bool DisplayNameExist;
		TPair<FString, FString> DisplayName = ParseDisplayName(JsonObj, DisplayNameExist);
		if (DisplayNameExist) {
			Relationship.DisplayName.Add(DisplayName);
		}

		FString value;
		if (JsonObj->TryGetStringField(TEXT("target"), value)) {
			Relationship.Target = value;
		}

		return true;

	}

	bool ExtractComponent(const TSharedPtr<FJsonObject> JsonObj, FDTDLComponent& Component) {

		if (!JsonObj->TryGetStringField(TEXT("@type"), Component.Type)) {
			return false;
		}
		if (Component.Type != "Component") {
			return false;
		}

		JsonObj->TryGetStringField(TEXT("@id"), Component.Id);

		ParsePropertyName(JsonObj, Component.Name);

		bool DisplayNameExist;
		TPair<FString, FString> DisplayName = ParseDisplayName(JsonObj, DisplayNameExist);
		if (DisplayNameExist) {
			Component.DisplayName.Add(DisplayName);
		}

		FString value;
		if (JsonObj->TryGetStringField(TEXT("schema"), value)) {
			Component.Schema = value;
		}

		return true;

	}

	bool ExtractTelemetry(const TSharedPtr<FJsonObject> JsonObj, FDTDLComponent& Component) {

		if (!JsonObj->TryGetStringField(TEXT("@type"), Component.Type)) {
			return false;
		}
		if (Component.Type != "Component") {
			return false;
		}

		ParsePropertyName(JsonObj, Component.Name);

		bool DisplayNameExist;
		TPair<FString, FString> DisplayName = ParseDisplayName(JsonObj, DisplayNameExist);
		if (DisplayNameExist) {
			Component.DisplayName.Add(DisplayName);
		}

		FString value;
		if (JsonObj->TryGetStringField(TEXT("schema"), value)) {
			Component.Schema = value;
		}

		return true;

	}

	bool ExtractProperty(const TSharedPtr<FJsonObject> JsonObj, FDTDLProperty& Property) {

		if (!JsonObj->TryGetStringField(TEXT("@type"), Property.Type)) {
			return false;
		}
		if (Property.Type != "Property") {
			return false;
		}

		ParsePropertyName(JsonObj, Property.Name);
		ParsePropertyType(JsonObj, Property);
		ParsePropertyWritable(JsonObj, Property.Writable);


		bool DisplayNameExist;
		TPair<FString, FString> DisplayName = ParseDisplayName(JsonObj, DisplayNameExist);
		if (DisplayNameExist) {
			Property.DisplayName.Add(DisplayName);
		}

		FString value;
		if (JsonObj->TryGetStringField(TEXT("schema"), value)) {
			Property.Schema = value;
			Property.SchemaType = ESchemaType::Primitive;
			if (value == "point") {
				Property.SchemaType = ESchemaType::Geo;
			}
		}
		else {
			const TSharedPtr<FJsonObject>* schemaObj;
			if (JsonObj->TryGetObjectField(TEXT("schema"), schemaObj)) {
				ParseSchema((*schemaObj), Property);
			}
		}

		return true;
	}

	bool ExtractTelemetry(const TSharedPtr<FJsonObject> JsonObj, FDTDLProperty& Property) {

		if (!JsonObj->TryGetStringField(TEXT("@type"), Property.Type)) {
			return false;
		}
		if (Property.Type != "Telemetry") {
			return false;
		}

		ParsePropertyName(JsonObj, Property.Name);
		ParsePropertyType(JsonObj, Property);
		//ParsePropertyWritable(JsonObj, Property.Writable);


		bool DisplayNameExist;
		TPair<FString, FString> DisplayName = ParseDisplayName(JsonObj, DisplayNameExist);
		if (DisplayNameExist) {
			Property.DisplayName.Add(DisplayName);
		}

		FString value;
		if (JsonObj->TryGetStringField(TEXT("schema"), value)) {
			Property.Schema = value;
			Property.SchemaType = ESchemaType::Primitive;
			if (value == "point") {
				Property.SchemaType = ESchemaType::Geo;
			}
		}
		else {
			const TSharedPtr<FJsonObject>* schemaObj;
			if (JsonObj->TryGetObjectField(TEXT("schema"), schemaObj)) {
				ParseSchema((*schemaObj), Property);
			}
		}

		return true;
	}

	bool ParseSchema(const TSharedPtr<FJsonObject>& schemaObj, FDTDLProperty& Property)
	{
		FString type;
		if (schemaObj->TryGetStringField(TEXT("@type"), type)) {
			if (type == "Enum") {
				Property.SchemaType = ESchemaType::Enum;
				ParseEnumSchema(schemaObj, Property);
				return true;
			}
			else if (type == "Map") {
				Property.SchemaType = ESchemaType::Map;
				ParseMapSchema(schemaObj, Property);
				return true;
			}
			else if (type == "Array") {
				Property.SchemaType = ESchemaType::Array;
				ParseArraySchema(schemaObj, Property);
				return true;
			}
		}
		return false;
	}

	bool ParseJsonStringsToModel(TArray<FString> JsonStrings, TArray<FDTDLModel>& OutModels) {

		for (int i = 0; i < JsonStrings.Num(); i++) {
			bool bSuccess;
			GetObjectArrayFieldFromJson(JsonStrings[i], "value", OutModels, bSuccess, true);
			if (!bSuccess) {
				return false;
			}
		}

		PopulateModelInheritedProps(OutModels);
		return true;
	}

	void GetModelInheritedProps(const FString& ModelId, FDTDLModel& ModelRef)
	{
		//UFileTreeSubsystem* FileTreeSubsystem = GEngine->GetEngineSubsystem<UFileTreeSubsystem>();
		//if (FileTreeSubsystem != nullptr) {
		//    bool bPathFound;
		//    FString ModelPath = FileTreeSubsystem->GetModelPathByModelId(ModelId, EDataSource::STDB, bPathFound);
		//    FString FileContent;
		//    JsonHelperCommon::ReadJsonFromFile(ModelPath, FileContent);
		//    if (FileContent.Len() > 0) {
		//        FDTDLModel Model;
		//        GetDTDLModelFieldFromJson(FileContent, Model);
		//        //Handlers::ModelHandler::JsonToModel(FileContent, Model);
		//        for (int32 i = 0; i < Model.Contents.Properties.Num(); i++) {
		//            ModelRef.InheritedContents.Properties.Add(Model.Contents.Properties[i]);
		//        }

		//        for (int32 i = 0; i < Model.Contents.Components.Num(); i++) {
		//            ModelRef.InheritedContents.Components.Add(Model.Contents.Components[i]);
		//        }

		//        for (int32 i = 0; i < Model.Contents.Relationships.Num(); i++) {
		//            ModelRef.InheritedContents.Relationships.Add(Model.Contents.Relationships[i]);
		//        }

		//        if (Model.Extends != "") {
		//            GetModelInheritedProps(Model.Extends, ModelRef);
		//        }
		//    }
		//}
	}

	bool PopulateModelInheritedProps(TArray<FDTDLModel>& ModelRefs) {

		//TODO: Need error handling

		//Id Map for easy lookup
		TMap<FString, FDTDLModel*> ModelMap;
		TMultiMap<FString, FString> ExtendMap;
		TArray<FString> RootModelsIds;
		TArray<FString> UnhandeldModels;
		for (FDTDLModel& Model : ModelRefs)
		{
			ModelMap.Add(Model.Id, &Model);
			if (!Model.Extends.IsEmpty()) {
				ExtendMap.Add(Model.Extends, Model.Id);
				UnhandeldModels.Add(Model.Extends);
			}
			else if (!Model.ExtendsList.IsEmpty()) {
				for (FString ExtendId : Model.ExtendsList) {
					ExtendMap.Add(ExtendId, Model.Id);
					UnhandeldModels.Add(ExtendId);
				}

			}
			else {
				RootModelsIds.Add(Model.Id);
				UnhandeldModels.Add(Model.Id);
			}
		}

		for (FString& RootModelId : RootModelsIds) {
			//Start with models with no extends and go up tree
			FDTDLModel* RootModel = *ModelMap.Find(RootModelId);
			GetModelInheritedPropsRecursive(*RootModel, ModelMap, ExtendMap, UnhandeldModels);

		}

		return true;

	}

	bool GetModelInheritedPropsRecursive(const FDTDLModel& CurrentModel, const TMap<FString, FDTDLModel*> ModelMap, const TMultiMap<FString, FString> ExtendsMap, TArray<FString>& UnhandeldModels) {

		//TODO: Need error handling

		//Extends, find all models that extend from this current model
		TArray<FString> ExtendedModels;
		ExtendsMap.MultiFind(CurrentModel.Id, ExtendedModels);

		//Find and iterate over extended models to add current model content as inherited content.
		for (FString ExtenedId : ExtendedModels) {
			FDTDLModel* ExtendModel = *ModelMap.Find(ExtenedId);

			//Add propertties and inherited properties
			for (auto& Propertie : CurrentModel.Contents.Properties) {
				if (!ExtendModel->InheritedContents.Properties.Contains(Propertie)) {
					ExtendModel->InheritedContents.Properties.Add(Propertie);
				}
			}
			for (auto& Propertie : CurrentModel.InheritedContents.Properties) {
				if (!ExtendModel->InheritedContents.Properties.Contains(Propertie)) {
					ExtendModel->InheritedContents.Properties.Add(Propertie);
				}
			}

			//Add relationships and inherited relationships
			for (auto& Relationship : CurrentModel.Contents.Relationships) {
				if (!ExtendModel->InheritedContents.Relationships.Contains(Relationship)) {
					ExtendModel->InheritedContents.Relationships.Add(Relationship);
				}
			}
			for (auto& Relationship : CurrentModel.InheritedContents.Relationships) {
				if (!ExtendModel->InheritedContents.Relationships.Contains(Relationship)) {
					ExtendModel->InheritedContents.Relationships.Add(Relationship);
				}
			}

			//Add components and inherited components
			for (auto& Component : CurrentModel.Contents.Components) {
				if (!ExtendModel->InheritedContents.Components.Contains(Component)) {
					ExtendModel->InheritedContents.Components.Add(Component);
				}
			}
			for (auto& Component : CurrentModel.InheritedContents.Components) {
				if (!ExtendModel->InheritedContents.Components.Contains(Component)) {
					ExtendModel->InheritedContents.Components.Add(Component);
				}
			}

			//Recursive find extended of this extended model and add content
			GetModelInheritedPropsRecursive(*ExtendModel, ModelMap, ExtendsMap, UnhandeldModels);
		}

		//Model is handeld, remove from array
		UnhandeldModels.RemoveSingle(CurrentModel.Id);


		//@TODO: Temporary removed, was setting model type based on extends, but model is CurrentModel is const
		//Check if model extends
		//if (CurrentModel.Extends.IsEmpty() && CurrentModel.ExtendsList.IsEmpty()) {
		//	//Mo extends, is root.
		//	CurrentModel.ModelType = EModelType::Root;
		//}
		//else {
		//
		//	//Set model hierchy type leaf or branch
		//	if (ExtendedModels.Num() > 0) {
		//		CurrentModel.ModelType = EModelType::Branch;
		//	}
		//	else {
		//		CurrentModel.ModelType = EModelType::Leaf;
		//	}
		//
		//}

		return true;

	}

	//Simple property parsing

	bool ParsePropertyType(const TSharedPtr<FJsonObject>& obj, FDTDLProperty& Property)
	{
		FString value;
		FJsonSerializableArray types;
		if (obj->TryGetStringField(TEXT("@type"), value)) {
			Property.Type = value;
		}
		else if (obj->TryGetStringArrayField(TEXT("@type"), types)) {
			Property.Types = types;
		}
		else {
			return false;
		}
		return true;
	}

	bool ParsePropertyName(const TSharedPtr<FJsonObject>& obj, FString& PropertyName)
	{
		FString value;
		if (obj->TryGetStringField(TEXT("name"), value)) {
			PropertyName = value;
			return true;
		}
		return false;
	}

	bool ParsePropertyWritable(const TSharedPtr<FJsonObject>& obj, bool& PropertyWritable)
	{
		bool bWritable;
		if (obj->TryGetBoolField(TEXT("writable"), bWritable)) {
			PropertyWritable = bWritable;
			return true;
		}
		return false;
	}

	bool ParsePropertySchema(const TSharedPtr<FJsonObject>& obj, FDTDLProperty& Property)
	{
		FString value;
		if (obj->TryGetStringField(TEXT("schema"), value)) {
			Property.Schema = value;
			return true;
		}
		return false;
	}

	//Custom schema parsing 

	bool ParseEnumSchema(const TSharedPtr<FJsonObject>& schemaObj, FDTDLProperty& Property)
	{

		if (!schemaObj->TryGetStringField(TEXT("@type"), Property.EnumSchema.Type)) {
			return false;
		}
		if (Property.EnumSchema.Type != "Enum") {
			return false;
		}

		schemaObj->TryGetStringField(TEXT("@id"), Property.EnumSchema.Id);
		schemaObj->TryGetStringField(TEXT("valueSchema"), Property.EnumSchema.valueSchema);

		TArray<TSharedPtr<FJsonValue>> EnumArray = schemaObj->GetArrayField(TEXT("enumValues"));
		for (auto& JsonValue : EnumArray) {
			if (JsonValue.IsValid()) {
				TSharedPtr<FJsonObject> enumObject = JsonValue->AsObject();
				FDTDLEnum Enum;
				enumObject->TryGetStringField(TEXT("name"), Enum.Name);
				enumObject->TryGetStringField(TEXT("displayName"), Enum.DisplayName);
				enumObject->TryGetStringField(TEXT("enumValue"), Enum.EnumValue);
				Property.EnumSchema.EnumValues.Add(Enum);
			}
		}

		Property.Schema = "";
		return true;
	}

	bool ParseMapSchema(const TSharedPtr<FJsonObject>& schemaObj, FDTDLProperty& Property) {

		if (!schemaObj->TryGetStringField(TEXT("@type"), Property.MapSchema.Type)) {
			return false;
		}
		if (Property.MapSchema.Type != "Map") {
			return false;
		}
		
		if (schemaObj->HasField(TEXT("mapKey")) && schemaObj->HasField(TEXT("mapValue"))) {
			const TSharedPtr<FJsonObject>* mapKeyObject;
			const TSharedPtr<FJsonObject>* mapValueObject;

			if (schemaObj->TryGetObjectField(TEXT("mapKey"), mapKeyObject)
				&& schemaObj->TryGetObjectField(TEXT("mapValue"), mapValueObject)) {
				FDTDLMap MapKey;
				FDTDLMap MapValue;
				FString schema = "";
				MapKey.MapKeyName = mapKeyObject->Get()->GetStringField(TEXT("name"));
				if (mapKeyObject->Get()->TryGetStringField(TEXT("schema"), schema)) {
					MapKey.MapKeySchema = schema;
				}
				schema = "";
				MapValue.MapValueName = mapValueObject->Get()->GetStringField(TEXT("name"));
				if (mapValueObject->Get()->TryGetStringField(TEXT("schema"), schema)) {
					MapValue.MapValueSchema = schema;
				}
				schema = "";
				Property.MapSchema.MapKey = MapKey;
				Property.MapSchema.MapValue = MapValue;
				Property.Schema = schema;
			}
		}

		return true;
	}

	bool ParseArraySchema(const TSharedPtr<FJsonObject>& schemaObj, FDTDLProperty& Property)
	{

		if (!schemaObj->TryGetStringField(TEXT("@type"), Property.ArraySchema.Type)) {
			return false;
		}
		if (Property.ArraySchema.Type != "Array") {
			return false;
		}

		Property.ArraySchema.elementSchema = schemaObj->GetStringField(TEXT("elementSchema"));
		Property.Schema = "";

		return true;

	}

	bool ParseContexts(const TSharedPtr<FJsonObject>& model, FDTDLModel& tData)
	{
		tData.ContextV3.Empty();
		FString context;
		if (model->TryGetStringField(TEXT("@context"), context)) {

			tData.ContextV3.Add(context);
		}
		else {
			FJsonSerializableArray Array;
			if (model->TryGetStringArrayField(TEXT("@context"), Array)) {
				for (int32 j = 0; j < Array.Num(); j++) {
					tData.ContextV3.Add(Array[j]);
				}
			}
		}
		if (tData.ContextV3.IsEmpty()) {
			return false;
		}
		return true;
	}

	EContentType GetContentType(const TSharedPtr<FJsonObject> obj)
	{
		FString value;
		FJsonSerializableArray types;
		if (obj->TryGetStringField(TEXT("@type"), value)) {
			if (value == "Relationship") {
				return EContentType::Relationship;
			}
			else if (value == "Component") {
				return EContentType::DTDL_Component;
			}
			else if (value == "Telemetry")
			{
				return EContentType::Telemetry;
			}

			return EContentType::Property;
		}
		else {
			if (obj->TryGetStringArrayField(TEXT("@type"), types)) {
				value = types[0];
				if (value == "Relationship") {
					return EContentType::Relationship;
				}
				else if (value == "Component") {
					return EContentType::DTDL_Component;
				}
				else if (value == "Telemetry")
				{
					return EContentType::Telemetry;
				}

				return EContentType::Property;
			}
		}
		return EContentType::Property;
	}

	TPair<FString, FString> ParseDisplayName(const TSharedPtr<FJsonObject>& model, bool& DisplayNameExists)
	{
		TPair<FString, FString> lang;
		DisplayNameExists = false;

		// In case of object
		const TSharedPtr<FJsonObject>* Object;
		if (model->TryGetObjectField(TEXT("displayName"), Object))
		{
			FString EnValue;
			if ((*Object)->TryGetStringField(TEXT("en"), EnValue))
			{
				lang.Key = "en";
				lang.Value = EnValue;
				DisplayNameExists = true;
				return lang;
			}
		}

		FString SimpleDisplayName;
		if (model->TryGetStringField(TEXT("displayName"), SimpleDisplayName))
		{
			lang.Key = "en"; // Default to English
			lang.Value = SimpleDisplayName;
			DisplayNameExists = true;
		}

		return lang;
	}

	FString TURBOTWINCOMMON_API ConvertModelToJSON(const FDTDLModel Model)
	{
		FString JSONOutput;
		TSharedPtr<FJsonObject> RequestObj = MakeShareable(new FJsonObject);

		// @id
		RequestObj->SetStringField(TEXT("@id"), Model.Id);

		// @type (or Types array)
		if (!Model.Type.IsEmpty())
		{
			RequestObj->SetStringField(TEXT("@type"), Model.Type);
		}
		else
		{
			TArray<TSharedPtr<FJsonValue>> TypeArray;
			for (const FString& T : Model.Types)
			{
				TypeArray.Add(MakeShareable(new FJsonValueString(T)));
			}
			RequestObj->SetArrayField(TEXT("@type"), TypeArray);
		}

		// extends
		if (!Model.Extends.IsEmpty())
		{
			RequestObj->SetStringField(TEXT("extends"), Model.Extends);
		}

		// contents
		TArray<TSharedPtr<FJsonValue>> ContentsArray;

		// Properties
		for (const FDTDLProperty& Prop : Model.Contents.Properties)
		{
			ContentsArray.Add(MakeShareable(new FJsonValueObject(BuildPropertyObject(Prop))));
		}

		// Relationships
		for (const FDTDLRelationship& Rel : Model.Contents.Relationships)
		{
			ContentsArray.Add(MakeShareable(new FJsonValueObject(BuildRelationshipObject(Rel))));
		}

		// Components
		for (const FDTDLComponent& Comp : Model.Contents.Components)
		{
			ContentsArray.Add(MakeShareable(new FJsonValueObject(BuildComponentObject(Comp))));
		}

		// Telemetries (also FDTDLProperty-based)
		for (const FDTDLProperty& Tel : Model.Contents.Telemetries)
		{
			ContentsArray.Add(MakeShareable(new FJsonValueObject(BuildPropertyObject(Tel))));
		}

		// Geospatials (also FDTDLProperty-based)
		for (const FDTDLProperty& Geo : Model.Contents.Geospatials)
		{
			ContentsArray.Add(MakeShareable(new FJsonValueObject(BuildPropertyObject(Geo))));
		}

		RequestObj->SetArrayField(TEXT("contents"), ContentsArray);

		// displayName
		if (TSharedPtr<FJsonValue> DisplayNameVal = CreateDisplayNameVal(Model.DisplayName))
		{
			if (DisplayNameVal->Type == EJson::String)
			{
				// Single string scenario
				RequestObj->SetStringField(TEXT("displayName"), DisplayNameVal->AsString());
			}
			else if (DisplayNameVal->Type == EJson::Object)
			{
				// Localizable object scenario
				RequestObj->SetObjectField(TEXT("displayName"), DisplayNameVal->AsObject());
			}
		}

		// @context
		if (Model.ContextV3.Num() > 0)
		{
			TArray<TSharedPtr<FJsonValue>> ContextArray;
			for (const FString& Ctx : Model.ContextV3)
			{
				ContextArray.Add(MakeShareable(new FJsonValueString(Ctx)));
			}
			RequestObj->SetArrayField(TEXT("@context"), ContextArray);
		}

		// Serialize to string
		TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&JSONOutput);
		FJsonSerializer::Serialize(RequestObj.ToSharedRef(), Writer);

		return JSONOutput;
	}

	// Build a JSON object for a Property/Telemetry/Geospatial (they share the same struct)
	TURBOTWINCOMMON_API TSharedPtr<FJsonObject> BuildPropertyObject(const FDTDLProperty& Prop)
	{
		TSharedPtr<FJsonObject> PropObj = MakeShareable(new FJsonObject);

		// comment (simple string)
		//@Todo - update this to be able to handle Localized map, similar to Display name
		if (!Prop.Comment.IsEmpty())
		{
			PropObj->SetStringField(TEXT("comment"), Prop.Comment);
		}

		// description
		//@Todo - update this to be able to handle Localized map, similar to Display name
		if (!Prop.Description.IsEmpty())
		{
			PropObj->SetStringField(TEXT("description"), Prop.Description);
		}

		// displayName
		if (TSharedPtr<FJsonValue> DisplayNameVal = CreateDisplayNameVal(Prop.DisplayName))
		{
			if (DisplayNameVal->Type == EJson::String)
			{
				// Single string scenario
				PropObj->SetStringField(TEXT("displayName"), DisplayNameVal->AsString());
			}
			else if (DisplayNameVal->Type == EJson::Object)
			{
				// Localizable object scenario
				PropObj->SetObjectField(TEXT("displayName"), DisplayNameVal->AsObject());
			}
		}

		// @type
		if (!Prop.Type.IsEmpty())
		{
			PropObj->SetStringField(TEXT("@type"), Prop.Type);
		}
		else
		{
			TArray<TSharedPtr<FJsonValue>> TypeArray;
			for (const FString& TypeEntry : Prop.Types)
			{
				TypeArray.Add(MakeShareable(new FJsonValueString(TypeEntry)));
			}
			PropObj->SetArrayField(TEXT("@type"), TypeArray);
		}

		// name
		PropObj->SetStringField(TEXT("name"), Prop.Name);

		// schema
		SetSchemaField(Prop, PropObj);

		// writable
		PropObj->SetBoolField(TEXT("writable"), Prop.Writable);

		return PropObj;
	}

	// Build a JSON object for a Relationship
	TURBOTWINCOMMON_API TSharedPtr<FJsonObject> BuildRelationshipObject(const FDTDLRelationship& Rel)
	{
		TSharedPtr<FJsonObject> RelObj = MakeShareable(new FJsonObject);

		// Optional comment (string)
		//@Todo - update this to be able to handle Localized map, similar to Display name
		if (!Rel.Comment.IsEmpty())
		{
			RelObj->SetStringField(TEXT("comment"), Rel.Comment);
		}

		// Optional description (could be single string or localizable)
		//@Todo - update this to be able to handle Localized map, similar to Display name
		if (!Rel.Description.IsEmpty())
		{
			RelObj->SetStringField(TEXT("description"), Rel.Description);
		}

		// displayName (string or localizable)
		if (TSharedPtr<FJsonValue> DisplayNameVal = CreateDisplayNameVal(Rel.DisplayName))
		{
			if (DisplayNameVal->Type == EJson::String)
			{
				// Single string scenario
				RelObj->SetStringField(TEXT("displayName"), DisplayNameVal->AsString());
			}
			else if (DisplayNameVal->Type == EJson::Object)
			{
				// Localizable object scenario
				RelObj->SetObjectField(TEXT("displayName"), DisplayNameVal->AsObject());
			}
		}

		// @type
		if (!Rel.Type.IsEmpty())
		{
			RelObj->SetStringField(TEXT("@type"), Rel.Type);
		}

		// name (required in DTDL for a relationship)
		RelObj->SetStringField(TEXT("name"), Rel.Name);

		// target (if not empty)
		if (!Rel.Target.IsEmpty())
		{
			RelObj->SetStringField(TEXT("target"), Rel.Target);
		}

		// writable
		RelObj->SetBoolField(TEXT("writable"), Rel.Writable);

		// id
		if (!Rel.RelationshipId.IsEmpty())
		{
			RelObj->SetStringField(TEXT("@id"), Rel.RelationshipId);
		}

		//@Todo Add maxMultiplicity and minMultiplicity.
		
		return RelObj;
	}

	// Build a JSON object for a Component
	TURBOTWINCOMMON_API TSharedPtr<FJsonObject> BuildComponentObject(const FDTDLComponent& Comp)
	{
		TSharedPtr<FJsonObject> CompObj = MakeShareable(new FJsonObject);

		// Optional comment
		//@Todo - update this to be able to handle Localized map, similar to Display name
		if (!Comp.Comment.IsEmpty())
		{
			CompObj->SetStringField(TEXT("comment"), Comp.Comment);
		}

		// Optional description
		//@Todo - update this to be able to handle Localized map, similar to Display name
		if (!Comp.Description.IsEmpty())
		{
			CompObj->SetStringField(TEXT("description"), Comp.Description);
		}

		// displayName (either a single string or a localizable object)
		if (TSharedPtr<FJsonValue> DisplayNameVal = CreateDisplayNameVal(Comp.DisplayName))
		{
			if (DisplayNameVal->Type == EJson::String)
			{
				CompObj->SetStringField(TEXT("displayName"), DisplayNameVal->AsString());
			}
			else if (DisplayNameVal->Type == EJson::Object)
			{
				CompObj->SetObjectField(TEXT("displayName"), DisplayNameVal->AsObject());
			}
		}

		// @id (optional)
		if (!Comp.Id.IsEmpty())
		{
			CompObj->SetStringField(TEXT("@id"), Comp.Id);
		}
		
		// @type (must be component)
		if (!Comp.Type.IsEmpty())
		{
			CompObj->SetStringField(TEXT("@type"), Comp.Type);
		}
		else
		{
			CompObj->SetStringField(TEXT("@type"), "Component");
		}

		// name (required)
		CompObj->SetStringField(TEXT("name"), Comp.Name);

		// schema (the referenced interface)
		if (!Comp.Schema.IsEmpty())
		{
			CompObj->SetStringField(TEXT("schema"), Comp.Schema);
		}

		return CompObj;
	}

	FString TURBOTWINCOMMON_API GetRelationshipPropertyStringByName(const FString& Json, const FString& PropertyName)
	{
		FString SourceId;
		bool Success;
		TSharedPtr<FJsonObject> Object = JsonHelperCommon::GetJsonSetup(Json, Success);
		if (!Success) {
			return "Invalid JSON Object";
		}

		const TArray<TSharedPtr<FJsonValue>>* FieldArray;
		Object->TryGetArrayField(TEXT("value"), FieldArray);

		for (auto& JsonValue : *FieldArray) {
			if (JsonValue.IsValid()) {
				TSharedPtr<FJsonObject> obj = JsonValue->AsObject();
				if (obj->TryGetStringField(PropertyName, SourceId)) {
					return SourceId;
				}
			}
		}

		return "Not found";
	}

	// Helper: build a language object from a TMap<FString, FString>
	TURBOTWINCOMMON_API TSharedPtr<FJsonValue> CreateDisplayNameVal(const TMap<FString, FString>& DisplayNames)
	{
		// No entries means no displayName
		if (DisplayNames.Num() == 0)
		{
			return nullptr;
		}

		// If exactly one entry, just store it as a single string
		if (DisplayNames.Num() == 1)
		{
			for (const TPair<FString, FString>& Pair : DisplayNames)
			{
				return MakeShareable(new FJsonValueString(Pair.Value));
			}
		}

		// Otherwise, store it as an object keyed by language codes
		TSharedPtr<FJsonObject> DisplayNameObj = MakeShareable(new FJsonObject);
		for (const TPair<FString, FString>& Pair : DisplayNames)
		{
			DisplayNameObj->SetStringField(Pair.Key, Pair.Value);
		}
		return MakeShareable(new FJsonValueObject(DisplayNameObj));
	}

	// Helper: create an object describing an Enum schema
	TURBOTWINCOMMON_API TSharedPtr<FJsonObject> CreateEnumObject(const FDTDLSchema& EnumSchema)
	{
		TSharedPtr<FJsonObject> EnumObj = MakeShareable(new FJsonObject);
		EnumObj->SetStringField(TEXT("@type"), EnumSchema.Type);
		EnumObj->SetStringField(TEXT("valueSchema"), EnumSchema.valueSchema);

		TArray<TSharedPtr<FJsonValue>> EnumValues;
		for (const FDTDLEnum& EnumValue : EnumSchema.EnumValues)
		{
			TSharedPtr<FJsonObject> EValObj = MakeShareable(new FJsonObject);
			EValObj->SetStringField(TEXT("name"), EnumValue.Name);
			EValObj->SetStringField(TEXT("displayName"), EnumValue.DisplayName);
			EValObj->SetStringField(TEXT("enumValue"), EnumValue.EnumValue);
			EnumValues.Add(MakeShareable(new FJsonValueObject(EValObj)));
		}
		EnumObj->SetArrayField(TEXT("enumValues"), EnumValues);

		return EnumObj;
	}

	// Helper: create an object describing a Map schema
	TURBOTWINCOMMON_API TSharedPtr<FJsonObject> CreateMapObject(const FDTDLSchema& MapSchema)
	{
		TSharedPtr<FJsonObject> MapObj = MakeShareable(new FJsonObject);
		MapObj->SetStringField(TEXT("@type"), "Map");

		TSharedPtr<FJsonObject> KeyObj = MakeShareable(new FJsonObject);
		KeyObj->SetStringField(TEXT("name"), MapSchema.MapKey.MapKeyName);
		KeyObj->SetStringField(TEXT("schema"), MapSchema.MapKey.MapKeySchema);

		TSharedPtr<FJsonObject> ValObj = MakeShareable(new FJsonObject);
		ValObj->SetStringField(TEXT("name"), MapSchema.MapValue.MapValueName);
		ValObj->SetStringField(TEXT("schema"), MapSchema.MapValue.MapValueSchema);

		MapObj->SetObjectField(TEXT("mapKey"), KeyObj);
		MapObj->SetObjectField(TEXT("mapValue"), ValObj);

		return MapObj;
	}

	// Helper: create an object describing an Array schema
	TURBOTWINCOMMON_API TSharedPtr<FJsonObject> CreateArrayObject(const FDTDLSchema& ArraySchema)
	{
		TSharedPtr<FJsonObject> ArrayObj = MakeShareable(new FJsonObject);
		ArrayObj->SetStringField(TEXT("@type"), "Array");
		ArrayObj->SetStringField(TEXT("elementSchema"), ArraySchema.elementSchema);
		return ArrayObj;
	}

	// Decide how to handle the 'schema' property based on ESchemaType
	TURBOTWINCOMMON_API void SetSchemaField(const FDTDLProperty& Prop, TSharedPtr<FJsonObject> JsonObj)
	{
		switch (Prop.SchemaType)
		{
		case ESchemaType::Primitive:
		case ESchemaType::Geo:
		{
			// Just set 'schema' to the string in Prop.Schema in case of Primitive or Geo.
			JsonObj->SetStringField(TEXT("schema"), Prop.Schema);
			break;
		}
		case ESchemaType::Enum:
		{
			JsonObj->SetObjectField(TEXT("schema"), CreateEnumObject(Prop.EnumSchema));
			break;
		}
		case ESchemaType::Map:
		{
			JsonObj->SetObjectField(TEXT("schema"), CreateMapObject(Prop.MapSchema));
			break;
		}
		case ESchemaType::Array:
		{
			JsonObj->SetObjectField(TEXT("schema"), CreateArrayObject(Prop.ArraySchema));
			break;
		}
		default:
		{
			break;
		}
		}
	}

	

}