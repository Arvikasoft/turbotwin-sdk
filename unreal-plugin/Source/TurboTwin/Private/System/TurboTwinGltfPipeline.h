// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "InterchangePipelineBase.h"

#include "TurboTwinGltfPipeline.generated.h"

/**
 * Which Interchange factory node made each runtime glTF mesh, keyed by the mesh's path name (unique:
 * every import has its own /Temp content path). Filled by UTurboTwinGltfRuntimeMeshPipeline, read
 * by TurboTwinGltf::LoadFile, which turns the key into the node's prim path. A registry because
 * Interchange duplicates the pipelines it is given, so the caller never sees the pipeline object
 * that ran.
 */
namespace TurboTwinGltfNodeKeys
{
	void Record(const FString& AssetPath, const FString& NodeKey);
	/** The key recorded for @p AssetPath, removed; empty when none. */
	FString Take(const FString& AssetPath);
	/** Drops every key under @p ContentPath (an import that failed before its meshes were read). */
	void ForgetUnder(const FString& ContentPath);
}

/**
 * @brief Records each runtime glTF mesh's factory node (TurboTwinGltfNodeKeys), and keeps the
 * meshes alive in an editor build (PIE).
 *
 * In PIE Interchange takes its runtime path: the static mesh factory builds the render data
 * straight from the mesh descriptions and keeps no source geometry. The editor build of
 * Interchange then calls UStaticMesh::Build() on every imported mesh
 * (UInterchangeStaticMeshFactory::BuildObject_GameThread, WITH_EDITOR only), which finds no
 * mesh description, logs "Bad MeshDescription" and leaves the mesh with no render data.
 * This pipeline runs between the two (ExecutePostFactoryPipeline) and drops the empty source
 * models, so UStaticMesh::CanBuild() is false and the editor rebuild skips the mesh.
 * A packaged game compiles that rebuild out and never needs that part; the node keys it needs in
 * every build.
 */
UCLASS(Transient)
class UTurboTwinGltfRuntimeMeshPipeline : public UInterchangePipelineBase
{
	GENERATED_BODY()

protected:
	virtual void ExecutePostFactoryPipeline(const UInterchangeBaseNodeContainer* BaseNodeContainer, const FString& NodeKey, UObject* CreatedAsset, bool bIsAReimport) override;
};
