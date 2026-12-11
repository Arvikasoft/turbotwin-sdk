// Copyright 2026 Arvikasoft.

#include "Import/TurboTwinGlbImportPipeline.h"

#include "InterchangeAnimSequenceFactoryNode.h"
#include "Nodes/InterchangeBaseNode.h"
#include "Nodes/InterchangeBaseNodeContainer.h"

void UTurboTwinGlbImportPipeline::ExecutePipeline(UInterchangeBaseNodeContainer* InBaseNodeContainer, const TArray<UInterchangeSourceData*>& InSourceDatas, const FString& ContentBasePath)
{
	Super::ExecutePipeline(InBaseNodeContainer, InSourceDatas, ContentBasePath);
	if (!InBaseNodeContainer)
	{
		return;
	}

	// Super's last step was the rename (ImplementUseSourceNameForAssetOption).
	// CreateAnimSequenceFactoryNode targets the skeletal animation track node a
	// factory node was built from; that node's label is the glTF animation name.
	InBaseNodeContainer->IterateNodesOfType<UInterchangeAnimSequenceFactoryNode>(
		[InBaseNodeContainer](const FString&, UInterchangeAnimSequenceFactoryNode* FactoryNode)
		{
			TArray<FString> TargetUids;
			FactoryNode->GetTargetNodeUids(TargetUids);
			for (const FString& Uid : TargetUids)
			{
				const UInterchangeBaseNode* Track = InBaseNodeContainer->GetNode(Uid);
				if (Track && !Track->GetDisplayLabel().IsEmpty())
				{
					FactoryNode->SetDisplayLabel(Track->GetDisplayLabel());
					break;
				}
			}
		});
}
