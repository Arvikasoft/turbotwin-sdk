// Copyright 2026 Arvikasoft.

#include "Effects/TurboTwinEffectDefinition.h"

const FPrimaryAssetType UTurboTwinEffectDefinition::AssetType(TEXT("TurboTwinEffect"));

FPrimaryAssetId UTurboTwinEffectDefinition::GetPrimaryAssetId() const
{
	if (EffectName.IsNone() || HasAnyFlags(RF_ClassDefaultObject))
	{
		return FPrimaryAssetId();
	}
	return FPrimaryAssetId(AssetType, EffectName);
}
