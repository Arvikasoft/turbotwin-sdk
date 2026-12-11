// Copyright 2026 Arvikasoft.

#include "System/TurboTwinGltfPipeline.h"

#include "Engine/StaticMesh.h"
#include "Misc/ScopeLock.h"

namespace TurboTwinGltfNodeKeys
{
	static FCriticalSection Lock;
	static TMap<FString, FString> ByAssetPath;

	void Record(const FString& AssetPath, const FString& NodeKey)
	{
		FScopeLock Guard(&Lock);
		ByAssetPath.Add(AssetPath, NodeKey);
	}

	FString Take(const FString& AssetPath)
	{
		FScopeLock Guard(&Lock);
		FString NodeKey;
		ByAssetPath.RemoveAndCopyValue(AssetPath, NodeKey);
		return NodeKey;
	}

	void ForgetUnder(const FString& ContentPath)
	{
		FScopeLock Guard(&Lock);
		const FString Prefix = ContentPath + TEXT("/");
		for (auto It = ByAssetPath.CreateIterator(); It; ++It)
		{
			if (It.Key().StartsWith(Prefix))
			{
				It.RemoveCurrent();
			}
		}
	}
}

void UTurboTwinGltfRuntimeMeshPipeline::ExecutePostFactoryPipeline(const UInterchangeBaseNodeContainer* /*BaseNodeContainer*/, const FString& NodeKey, UObject* CreatedAsset, bool /*bIsAReimport*/)
{
	UStaticMesh* StaticMesh = Cast<UStaticMesh>(CreatedAsset);
	if (!StaticMesh)
	{
		return;
	}
	TurboTwinGltfNodeKeys::Record(StaticMesh->GetPathName(), NodeKey);
#if WITH_EDITOR
	// Only a mesh the runtime path built: render data present, no source geometry behind it.
	if (StaticMesh->GetRenderData() && StaticMesh->GetNumSourceModels() > 0 && !StaticMesh->IsMeshDescriptionValid(0))
	{
		StaticMesh->SetNumSourceModels(0);
	}
#endif
}
