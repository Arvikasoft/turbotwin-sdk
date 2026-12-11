// Copyright 2026 Arvikasoft.

#pragma once

#include "InterchangeGenericAssetsPipeline.h"
#include "TurboTwinGlbImportPipeline.generated.h"

/**
 * @brief The generic Interchange pipeline, with the supplier's clip names kept.
 *
 * UInterchangeGenericAssetsPipeline renames every AnimSequence after the source
 * file (its bUseSourceNameForAsset option): a file-name prefix on each clip, and
 * a file with a single clip gets `<file>_Anim` outright. The cooked manifest keys
 * DoF clips by sequence name and UTwinDofDriver looks them up by the glTF
 * animation name from the rig manifest (`dof.mill_spin` -> `dof_mill_spin`), so a
 * renamed clip never animates. This pipeline puts each AnimSequence factory
 * node's label back to that of the track node it was built from, which the glTF
 * translator named after the animation.
 */
UCLASS()
class UTurboTwinGlbImportPipeline : public UInterchangeGenericAssetsPipeline
{
	GENERATED_BODY()

protected:
	virtual void ExecutePipeline(UInterchangeBaseNodeContainer* InBaseNodeContainer, const TArray<UInterchangeSourceData*>& InSourceDatas, const FString& ContentBasePath) override;
};
