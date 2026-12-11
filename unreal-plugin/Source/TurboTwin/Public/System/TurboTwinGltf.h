// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"

struct FUSDMeshData;
namespace TurboTwinRigid { struct FClipSet; }

/**
 * The runtime glb/gltf loader: the engine's runtime Interchange with its glTF translator, the
 * same importer the editor's pak export uses, so a runtime glb lands where the pak of the same
 * source lands. In a game (or PIE) Interchange builds meshes from their mesh descriptions and
 * makes each material a dynamic instance of a parent in /InterchangeAssets/gltf, which the
 * TurboTwinEditor cook hook ships (Cook/TurboTwinCookRoots.cpp).
 */
namespace TurboTwinGltf
{
	/** Is @p Format "glb" or "gltf"? */
	TURBOTWIN_API bool IsFormat(const FString& Format);

	/**
	 * Is a primary glb/gltf file of @p SizeBytes small enough to import at runtime? Every viewer
	 * holds the whole decoded mesh and its textures in RAM. A cooked pak streams, so this does not
	 * apply to one.
	 */
	/** @brief Can this build import a glb or gltf at runtime? Not a cooked build without a renderer
	 *  (-nullrhi, a headless packaged run): the engine asserts when it sets up the render data of a
	 *  mesh built at runtime there (FStaticMeshRenderData::InitResources), which ends the process. */
	TURBOTWIN_API bool IsAvailable();

	TURBOTWIN_API bool IsFileSizeAllowed(int64 SizeBytes);

	/**
	 * Most mesh nodes a model may have and still import as one component per node. Above it the
	 * model imports combined (one mesh, as surfaces always do) with one Warning: it still draws,
	 * but regions and per-part material overrides do not apply. Each part is a draw call per pass
	 * and a collision cook; a model this big belongs in a pak.
	 */
	constexpr int32 MaxNodeParts = 300;

	/** One glTF node as the file lists it: its own name ("" when unnamed) and mesh index (-1 for none). */
	struct FGltfNode
	{
		FString Name;
		int32 Mesh = -1;
	};

	/** Reads the "nodes" array of @p FilePath (.glb or .gltf) without importing it, and whether it has
	 *  any animation. False when unreadable. */
	TURBOTWIN_API bool ReadNodes(const FString& FilePath, TArray<FGltfNode>& OutNodes, bool* bOutHasAnimations = nullptr);

	/**
	 * The rigid DoF clips of @p FilePath (RigidNodeClips.h), read with the engine's glTF reader:
	 * every animation by its name (DoF key: non-alphanumeric characters as underscores), each
	 * channel's keys in Unreal axes and centimetres, with the node tree and rest transforms. A
	 * clip that targets a skin joint or morph weights is left out, with a Warning: only rigid
	 * parts play. CUBICSPLINE is read through its key values as LINEAR, with a Warning. Null when
	 * the file has no clip left.
	 */
	TURBOTWIN_API TSharedPtr<const TurboTwinRigid::FClipSet> ReadRigidClips(const FString& FilePath);

	/** Do @p NumMeshNodes mesh nodes import one component each (true), or combined? See MaxNodeParts. */
	TURBOTWIN_API bool UsePerNodeImport(int32 NumMeshNodes);

	/**
	 * The prim path of the glTF node an Interchange scene node uid names, written the way the web
	 * viewer paths a node (bevy-client sections, node_path), so a region or a material override
	 * authored once works in both clients: "/" + the names root to leaf, a node's own name as the
	 * file has it (no sanitising, duplicates kept), an unnamed node named "GltfNode<index>" when it
	 * is the node itself and skipped when it is an ancestor, the scene root left out. Interchange
	 * uids chain "\Scene\<asset>_scene_<i>\<asset>_node_<i>\..." (GLTFCore GenerateNames), which is
	 * where the node indices come from. Empty when the uid names no node of @p Nodes.
	 */
	TURBOTWIN_API FString NodePath(const FString& SceneNodeUid, const TArray<FGltfNode>& Nodes);

	/**
	 * Import @p FilePath (a .glb, or a .gltf with its sibling files next to it) into @p ContentPath
	 * on Interchange's worker threads. @p OnComplete runs once, on the game thread, and never
	 * inside this call. On success MeshData.bIsValid is set and holds one entry per imported static
	 * mesh with its materials, at identity (the import already bakes the node transforms and the
	 * glTF axes into the mesh). On success it runs only after every mesh's collision is cooked,
	 * so a twin or surface that spawns with the meshes is clickable and walkable at once.
	 *
	 * @p bPerNode imports one mesh per glTF mesh node, each baked with its node's transform (so
	 * still at identity, where the combined mesh puts the same vertices) and with the node's
	 * NodePath as its PrimPath; a model over MaxNodeParts imports combined. Otherwise, and for
	 * surfaces, every node is combined into one mesh named after the file.
	 *
	 * The meshes are unreferenced once @p OnComplete returns: the caller keeps @p MeshData in a
	 * UPROPERTY for as long as it draws them. Call on the game thread.
	 */
	TURBOTWIN_API void LoadFile(const FString& FilePath, const FString& ContentPath, bool bPerNode,
		TFunction<void(bool /*bSuccess*/, FUSDMeshData&& /*MeshData*/, const FString& /*Error*/)> OnComplete);
}
