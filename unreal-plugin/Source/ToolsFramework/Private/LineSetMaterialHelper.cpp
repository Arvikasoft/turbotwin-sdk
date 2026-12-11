// Copyright 2026 Arvikasoft.

#include "LineSetMaterialHelper.h"
#include "Drawing/ScriptableToolLineSet.h"
#include "Drawing/LineSetComponent.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/Class.h"
#include "UObject/UnrealType.h"

bool FLineSetMaterialHelper::SetLineMaterial(UScriptableToolLineSet* LineSet, UMaterialInterface* Material)
{
	if (!LineSet || !Material)
	{
		return false;
	}

	ULineSetComponent* LineSetComp = GetLineSetComponent(LineSet);
	if (!LineSetComp)
	{
		UE_LOG(LogTemp, Warning, TEXT("FLineSetMaterialHelper::SetLineMaterial - Could not find LineSetComponent"));
		return false;
	}

	LineSetComp->SetLineMaterial(Material);
	return true;
}

ULineSetComponent* FLineSetMaterialHelper::GetLineSetComponent(UScriptableToolLineSet* LineSet)
{
	if (!LineSet)
	{
		return nullptr;
	}

	// Use reflection to access the protected LineSet member
	// The property is declared as: UPROPERTY() TObjectPtr<ULineSetComponent> LineSet
	FProperty* LineSetProp = LineSet->GetClass()->FindPropertyByName(TEXT("LineSet"));
	if (!LineSetProp)
	{
		UE_LOG(LogTemp, Warning, TEXT("FLineSetMaterialHelper::GetLineSetComponent - Could not find LineSet property"));
		return nullptr;
	}

	// Get the property value
	FObjectProperty* ObjectProp = CastField<FObjectProperty>(LineSetProp);
	if (!ObjectProp)
	{
		UE_LOG(LogTemp, Warning, TEXT("FLineSetMaterialHelper::GetLineSetComponent - LineSet property is not an object property"));
		return nullptr;
	}

	UObject* LineSetObj = ObjectProp->GetObjectPropertyValue_InContainer(LineSet);
	return Cast<ULineSetComponent>(LineSetObj);
}

UMaterialInterface* FLineSetMaterialHelper::CreateDepthTestDisabledMaterial(UObject* Outer, FLinearColor BaseColor)
{
	// Load the engine's LineSetOverlaidComponentMaterial - specifically designed for LineSetComponent
	// with depth test disabled (renders through objects)
	static const TCHAR* OverlayMaterialPath = TEXT("/MeshModelingToolsetExp/Materials/LineSetOverlaidComponentMaterial");

	UMaterialInterface* BaseMaterial = LoadObject<UMaterialInterface>(nullptr, OverlayMaterialPath);
	if (!BaseMaterial)
	{
		UE_LOG(LogTemp, Warning, TEXT("FLineSetMaterialHelper::CreateDepthTestDisabledMaterial - Could not load LineSetOverlaidComponentMaterial"));
		return nullptr;
	}

	UE_LOG(LogTemp, Log, TEXT("FLineSetMaterialHelper::CreateDepthTestDisabledMaterial - Loaded LineSetOverlaidComponentMaterial"));
	return BaseMaterial;
}
