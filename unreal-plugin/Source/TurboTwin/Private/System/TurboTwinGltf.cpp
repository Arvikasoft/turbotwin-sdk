// Copyright 2026 Arvikasoft.

#include "System/TurboTwinGltf.h"
#include "System/TurboTwinGltfMaterials.h"
#include "System/TurboTwinGltfPipeline.h"

#include "Async/Async.h"
#include "Engine/StaticMesh.h"
#include "StaticMeshResources.h"
#include "HAL/FileManager.h"
#include "InterchangeGenericAnimationPipeline.h"
#include "InterchangeGenericAssetsPipeline.h"
#include "InterchangeGenericMaterialPipeline.h"
#include "InterchangeGenericMeshPipeline.h"
#include "InterchangeGenericTexturePipeline.h"
#include "InterchangeglTFPipeline.h"
#include "InterchangeManager.h"
#include "InterchangeSourceData.h"
#include "Dom/JsonObject.h"
#include "GLTFAccessor.h"
#include "GLTFAnimation.h"
#include "GLTFAsset.h"
#include "GLTFNode.h"
#include "GLTFReader.h"
#include "HAL/PlatformTime.h"
#include "Misc/App.h"
#include "Misc/EngineVersionComparison.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "PhysicsEngine/BodySetup.h"
#include "RigidNodeClips.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/StrongObjectPtr.h"
#include "USDMeshCacheTypes.h"

DEFINE_LOG_CATEGORY_STATIC(LogTurboTwinGltf, Log, All);

namespace TurboTwinGltf
{
	using FOnLoaded = TFunction<void(bool, FUSDMeshData&&, const FString&)>;

	/** Runs @p OnComplete on a later game-thread tick, so it never fires inside LoadFile. */
	static void CompleteLater(FOnLoaded OnComplete, bool bSuccess, FUSDMeshData&& MeshData, const FString& Error)
	{
		AsyncTask(ENamedThreads::GameThread, [OnComplete = MoveTemp(OnComplete), bSuccess, MeshData = MoveTemp(MeshData), Error]() mutable
		{
			OnComplete(bSuccess, MoveTemp(MeshData), Error);
		});
	}

	/** The JSON of @p FilePath: a .gltf whole, a .glb's first chunk (header 12 bytes, chunk header 8). */
	static bool ReadGltfJson(const FString& FilePath, FString& OutJson)
	{
		if (!FilePath.EndsWith(TEXT(".glb"), ESearchCase::IgnoreCase))
		{
			return FFileHelper::LoadFileToString(OutJson, *FilePath);
		}
		const TUniquePtr<FArchive> Reader(IFileManager::Get().CreateFileReader(*FilePath));
		if (!Reader || Reader->TotalSize() < 20)
		{
			return false;
		}
		uint32 Header[5] = {};
		Reader->Serialize(Header, sizeof(Header));
		constexpr uint32 GlbMagic = 0x46546C67;  // "glTF"
		constexpr uint32 JsonChunk = 0x4E4F534A; // "JSON"
		const uint32 ChunkLength = Header[3];
		if (Header[0] != GlbMagic || Header[4] != JsonChunk || ChunkLength == 0 || 20 + int64(ChunkLength) > Reader->TotalSize())
		{
			return false;
		}
		TArray<uint8> Bytes;
		Bytes.SetNumUninitialized(ChunkLength);
		Reader->Serialize(Bytes.GetData(), ChunkLength);
		FUTF8ToTCHAR Converted(reinterpret_cast<const ANSICHAR*>(Bytes.GetData()), ChunkLength);
		OutJson = FString(Converted.Length(), Converted.Get());
		return !Reader->IsError();
	}

	bool ReadNodes(const FString& FilePath, TArray<FGltfNode>& OutNodes, bool* bOutHasAnimations)
	{
		OutNodes.Reset();
		if (bOutHasAnimations)
		{
			*bOutHasAnimations = false;
		}
		FString Json;
		TSharedPtr<FJsonObject> Root;
		if (!ReadGltfJson(FilePath, Json) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Root) || !Root.IsValid())
		{
			return false;
		}
		const TArray<TSharedPtr<FJsonValue>>* Animations = nullptr;
		if (bOutHasAnimations && Root->TryGetArrayField(TEXT("animations"), Animations))
		{
			*bOutHasAnimations = Animations->Num() > 0;
		}
		const TArray<TSharedPtr<FJsonValue>>* Nodes = nullptr;
		if (!Root->TryGetArrayField(TEXT("nodes"), Nodes))
		{
			return true; // a file with no nodes has nothing to split
		}
		for (const TSharedPtr<FJsonValue>& Value : *Nodes)
		{
			FGltfNode& Node = OutNodes.AddDefaulted_GetRef();
			if (const TSharedPtr<FJsonObject> Object = Value.IsValid() ? Value->AsObject() : nullptr)
			{
				Object->TryGetStringField(TEXT("name"), Node.Name);
				Object->TryGetNumberField(TEXT("mesh"), Node.Mesh);
			}
		}
		return true;
	}

	bool UsePerNodeImport(int32 NumMeshNodes)
	{
		return NumMeshNodes <= MaxNodeParts;
	}

	/** The glTF node index of each segment of an Interchange scene node uid, root to leaf (the scene segment has none). */
	static TArray<int32> NodeChain(const FString& SceneNodeUid, int32 NumNodes)
	{
		TArray<int32> Chain;
		TArray<FString> Segments;
		SceneNodeUid.ParseIntoArray(Segments, TEXT("\\"));
		for (const FString& Segment : Segments)
		{
			const int32 At = Segment.Find(TEXT("_node_"), ESearchCase::CaseSensitive, ESearchDir::FromEnd);
			const FString Digits = At == INDEX_NONE ? FString() : Segment.RightChop(At + 6);
			if (!Digits.IsEmpty() && Digits.IsNumeric())
			{
				const int32 Index = FCString::Atoi(*Digits);
				if (Index >= 0 && Index < NumNodes)
				{
					Chain.Add(Index);
				}
			}
		}
		return Chain;
	}

	FString NodePath(const FString& SceneNodeUid, const TArray<FGltfNode>& Nodes)
	{
		const TArray<int32> Chain = NodeChain(SceneNodeUid, Nodes.Num());
		if (Chain.IsEmpty())
		{
			return FString();
		}
		FString Path;
		for (int32 i = 0; i < Chain.Num(); ++i)
		{
			const FString& Name = Nodes[Chain[i]].Name;
			const bool bLeaf = i == Chain.Num() - 1;
			if (Name.IsEmpty() && !bLeaf)
			{
				continue; // the web viewer skips unnamed ancestors
			}
			Path += TEXT("/");
			Path += Name.IsEmpty() ? FString::Printf(TEXT("GltfNode%d"), Chain[i]) : Name;
		}
		return Path;
	}

	TSharedPtr<const TurboTwinRigid::FClipSet> ReadRigidClips(const FString& FilePath)
	{
		const double Start = FPlatformTime::Seconds();
		GLTF::FAsset Asset;
		GLTF::FFileReader Reader;
		Reader.ReadFile(FilePath, /*bInLoadImageData=*/false, /*bInLoadMetadata=*/false, Asset);
		if (Asset.Animations.IsEmpty() || Asset.Nodes.IsEmpty())
		{
			return nullptr;
		}
		// The units Interchange bakes the parts in: GLTFCore already gives Unreal axes, in metres
		// (ConvertVec3 / ConvertQuat), and the translator scales translations by 100
		// (InterchangeGltfPrivate.h GltfUnitConversionMultiplier).
		constexpr float Centimetres = 100.f;

		TSharedRef<TurboTwinRigid::FClipSet> Set = MakeShared<TurboTwinRigid::FClipSet>();
		Set->Nodes.SetNum(Asset.Nodes.Num());
		for (int32 Index = 0; Index < Asset.Nodes.Num(); ++Index)
		{
			FTransform Rest = Asset.Nodes[Index].Transform;
			Rest.SetTranslation(Rest.GetTranslation() * Centimetres);
			Set->Nodes[Index].Rest = Rest;
			for (const int32 Child : Asset.Nodes[Index].Children)
			{
				if (Set->Nodes.IsValidIndex(Child))
				{
					Set->Nodes[Child].Parent = Index;
				}
			}
		}
		TSet<int32> Joints;
		for (const GLTF::FSkinInfo& Skin : Asset.Skins)
		{
			Joints.Append(Skin.Joints);
		}

		for (int32 AnimIndex = 0; AnimIndex < Asset.Animations.Num(); ++AnimIndex)
		{
			const GLTF::FAnimation& Animation = Asset.Animations[AnimIndex];
			FString Key = Animation.Name;
			for (TCHAR& C : Key)
			{
				C = FChar::IsAlnum(C) ? C : TEXT('_'); // UTwinDofDriver::SanitizeClipKey
			}
			TurboTwinRigid::FClip Clip;
			Clip.Key = Key;
			FString Skip;
			bool bCubic = false;
			for (const GLTF::FAnimation::FChannel& Source : Animation.Channels)
			{
				// The target is a reference into Asset.Nodes: its index is its place there.
				const int32 Node = static_cast<int32>(&Source.Target.Node - Asset.Nodes.GetData());
				if (!Animation.Samplers.IsValidIndex(Source.Sampler) || !Set->Nodes.IsValidIndex(Node))
				{
					continue;
				}
				if (Source.Target.Path == GLTF::FAnimation::EPath::Weights)
				{
					Skip = TEXT("it animates morph target weights");
					break;
				}
				if (Joints.Contains(Node) || Asset.Nodes[Node].Type == GLTF::FNode::EType::Joint)
				{
					Skip = FString::Printf(TEXT("it animates the skin joint node %d"), Node);
					break;
				}
				const GLTF::FAnimation::FSampler& Sampler = Animation.Samplers[Source.Sampler];
				TurboTwinRigid::FChannel& Channel = Clip.Channels.AddDefaulted_GetRef();
				Channel.Node = Node;
				Channel.bStep = Sampler.Interpolation == GLTF::FAnimation::EInterpolation::Step;
				Sampler.Input.GetFloatArray(Channel.Times);
				TArray<FVector4f> Values;
				switch (Source.Target.Path)
				{
				case GLTF::FAnimation::EPath::Translation:
				{
					Channel.Path = TurboTwinRigid::EPath::Translation;
					TArray<FVector3f> Raw;
					Sampler.Output.GetCoordArray(Raw); // Unreal axes
					for (const FVector3f& V : Raw)
					{
						Values.Add(FVector4f(V * Centimetres, 0.f));
					}
					break;
				}
				case GLTF::FAnimation::EPath::Rotation:
					Channel.Path = TurboTwinRigid::EPath::Rotation;
					Sampler.Output.GetQuatArray(Values); // Unreal axes and handedness
					break;
				default:
				{
					Channel.Path = TurboTwinRigid::EPath::Scale;
					TArray<FVector3f> Raw;
					Sampler.Output.GetVec3Array(Raw);
					for (const FVector3f& V : Raw)
					{
						Values.Add(FVector4f(V.X, V.Z, V.Y, 0.f)); // ConvertVec3: Y and Z swap
					}
					break;
				}
				}
				if (Sampler.Interpolation == GLTF::FAnimation::EInterpolation::CubicSpline)
				{
					// CUBICSPLINE stores in-tangent, value, out-tangent per key; this reads the
					// values only, as LINEAR, so such a clip loses its ease between keys.
					bCubic = true;
					TArray<FVector4f> KeyValues;
					for (int32 V = 1; V < Values.Num(); V += 3)
					{
						KeyValues.Add(Values[V]);
					}
					Values = MoveTemp(KeyValues);
				}
				Channel.Values = MoveTemp(Values);
				if (Channel.Times.Num() > 0)
				{
					Clip.Duration = FMath::Max(Clip.Duration, Channel.Times.Last());
				}
			}
			if (!Skip.IsEmpty())
			{
				UE_LOG(LogTurboTwinGltf, Warning, TEXT("%s: clip '%s' is not a DoF: %s, and only rigid parts play."), *FilePath, *Animation.Name, *Skip);
				continue;
			}
			if (Key.IsEmpty() || Clip.Channels.IsEmpty())
			{
				UE_LOG(LogTurboTwinGltf, Verbose, TEXT("%s: animation %d has no name or no channel, so it is not a DoF."), *FilePath, AnimIndex);
				continue;
			}
			if (bCubic)
			{
				UE_LOG(LogTurboTwinGltf, Warning, TEXT("%s: clip '%s' is CUBICSPLINE; played through its keys as LINEAR."), *FilePath, *Animation.Name);
			}
			// One node, one DoF (as the web viewer): a shared node is allowed, the later clip wins.
			for (const TurboTwinRigid::FClip& Earlier : Set->Clips)
			{
				for (const TurboTwinRigid::FChannel& A : Earlier.Channels)
				{
					if (Clip.Channels.ContainsByPredicate([&A](const TurboTwinRigid::FChannel& B) { return B.Node == A.Node; }))
					{
						UE_LOG(LogTurboTwinGltf, Warning, TEXT("%s: clips '%s' and '%s' both move node %d; where both play, '%s' (later in the file) wins."),
							*FilePath, *Earlier.Key, *Clip.Key, A.Node, *Clip.Key);
						break;
					}
				}
			}
			Set->Clips.Add(MoveTemp(Clip));
		}
		UE_LOG(LogTurboTwinGltf, Log, TEXT("%s: %d DoF clip(s) read in %.2f s."), *FilePath, Set->Clips.Num(), FPlatformTime::Seconds() - Start);
		return Set->Clips.IsEmpty() ? nullptr : TSharedPtr<const TurboTwinRigid::FClipSet>(Set);
	}

	/** Mesh nodes of @p Nodes, and how many of them reuse a mesh another node already uses. */
	static void CountMeshNodes(const TArray<FGltfNode>& Nodes, int32& OutMeshNodes, int32& OutRepeats, TMap<int32, int32>& OutUses)
	{
		OutMeshNodes = 0;
		OutRepeats = 0;
		for (const FGltfNode& Node : Nodes)
		{
			if (Node.Mesh >= 0)
			{
				++OutMeshNodes;
				if (++OutUses.FindOrAdd(Node.Mesh) > 1)
				{
					++OutRepeats;
				}
			}
		}
	}

	/**
	 * One entry per imported static mesh. Each material slot is swapped for an instance of the
	 * runtime master material (TurboTwinGltfMaterials), so textures show; a mesh whose primitives
	 * have no material, which Interchange leaves with no slots, gets one real slot per section.
	 * Slots sharing a glTF material share one instance. A per-node import names each entry by
	 * its node's NodePath; a combined one by the mesh.
	 */
	static FUSDMeshData MakeMeshData(const FString& FilePath, const TArray<UObject*>& ImportedObjects, const TArray<FGltfNode>& Nodes, bool bPerNode)
	{
		FUSDMeshData MeshData;
		MeshData.SourceFilePath = FilePath;
		TMap<UMaterialInterface*, UMaterialInterface*> InstanceBySource;
		int32 Triangles = 0;
		for (UObject* Object : ImportedObjects)
		{
			UStaticMesh* Mesh = Cast<UStaticMesh>(Object);
			if (!Mesh)
			{
				continue;
			}
			FUSDMeshEntry& Entry = MeshData.MeshEntries.AddDefaulted_GetRef();
			const FString NodeKey = TurboTwinGltfNodeKeys::Take(Mesh->GetPathName());
			const FString SceneNodeUid = NodeKey.RightChop(NodeKey.StartsWith(TEXT("Factory_")) ? 8 : 0);
			const FString Path = bPerNode ? NodePath(SceneNodeUid, Nodes) : FString();
			Entry.PrimPath = Path.IsEmpty() ? Mesh->GetName() : Path;
			if (bPerNode)
			{
				const TArray<int32> Chain = NodeChain(SceneNodeUid, Nodes.Num());
				Entry.GltfNode = Chain.IsEmpty() ? INDEX_NONE : Chain.Last();
			}
			Entry.StaticMesh = Mesh;
			if (Mesh->GetRenderData() && Mesh->GetRenderData()->LODResources.Num() > 0)
			{
				Triangles += Mesh->GetRenderData()->LODResources[0].GetNumTriangles();
			}

			const FStaticMeshRenderData* RenderData = Mesh->GetRenderData();
			int32 NumSlots = 1;
			if (RenderData && RenderData->LODResources.Num() > 0)
			{
				for (const FStaticMeshSection& Section : RenderData->LODResources[0].Sections)
				{
					NumSlots = FMath::Max(NumSlots, Section.MaterialIndex + 1);
				}
			}
			const int32 NumImported = Mesh->GetStaticMaterials().Num();
			TurboTwinGltfMaterials::EnsureSlots(*Mesh, NumSlots);

			TArray<FString> Slots;
			for (FStaticMaterial& Slot : Mesh->GetStaticMaterials())
			{
				UMaterialInterface* From = Slot.MaterialInterface;
				UMaterialInterface** Cached = InstanceBySource.Find(From);
				UMaterialInterface* Runtime = Cached ? *Cached : TurboTwinGltfMaterials::MakeInstance(From, Mesh);
				if (!Cached)
				{
					InstanceBySource.Add(From, Runtime);
				}
				if (Runtime)
				{
					Slot.MaterialInterface = Runtime;
				}
				Entry.Materials.Add(Slot.MaterialInterface);
				Slots.Add(FString::Printf(TEXT("%s -> %s"), From ? *From->GetName() : TEXT("none"),
					Slot.MaterialInterface ? *Slot.MaterialInterface->GetName() : TEXT("none")));
			}
			UE_LOG(LogTurboTwinGltf, Verbose, TEXT("%s: %d imported slot(s), %d drawn. %s"),
				*Mesh->GetName(), NumImported, Entry.Materials.Num(), *FString::Join(Slots, TEXT("; ")));
		}
		UE_LOG(LogTurboTwinGltf, Log, TEXT("%s: %d mesh component(s), %d triangles, %s."),
			*FilePath, MeshData.MeshEntries.Num(), Triangles, bPerNode ? TEXT("one per node") : TEXT("combined"));
		MeshData.bIsValid = MeshData.MeshEntries.Num() > 0;
		return MeshData;
	}

	/**
	 * Cooks the collision of every mesh in @p MeshData, then runs @p Then on the game thread.
	 * A packaged build has no cooked collision for a runtime mesh, and
	 * UBodySetup::CreatePhysicsMeshes cooks one at runtime only when the body's outer is in a
	 * game world (IsRuntime in BodySetup.cpp). These meshes live in a /Temp package, so twins and
	 * surfaces got no hits: no click, no walk, no clamp. The editor cooks on demand, which is why
	 * PIE worked. CreatePhysicsMeshesAsync cooks from the mesh's CPU data without that check, so
	 * every glTF mesh is cooked here before anything spawns with it.
	 */
	static void CookCollision(const FUSDMeshData& MeshData, TFunction<void()> Then)
	{
		struct FPending
		{
			int32 Left = 0;
			TFunction<void()> Then;
			TArray<TStrongObjectPtr<UStaticMesh>> Keep; // unrooted after the import; GC must wait
		};
		const TSharedRef<FPending> Pending = MakeShared<FPending>();
		Pending->Then = MoveTemp(Then);
		TArray<UBodySetup*> Bodies;
		for (const FUSDMeshEntry& Entry : MeshData.MeshEntries)
		{
			UBodySetup* Body = Entry.StaticMesh ? Entry.StaticMesh->GetBodySetup() : nullptr;
			// TriMeshGeometries, not bCreatedPhysicsMeshes: that flag is also set by a failed creation.
			if (Body && !Body->bNeverNeedsCookedCollisionData && Body->TriMeshGeometries.IsEmpty())
			{
				Bodies.Add(Body);
				Pending->Keep.Emplace(Entry.StaticMesh);
			}
		}
		if (Bodies.IsEmpty())
		{
			Pending->Then();
			return;
		}
		Pending->Left = Bodies.Num();
		for (UBodySetup* Body : Bodies)
		{
			Body->CreatePhysicsMeshesAsync(FOnAsyncPhysicsCookFinished::CreateLambda(
				[Pending, Name = Body->GetOuter()->GetName(), Body, Start = FPlatformTime::Seconds()](bool bSuccess)
				{
					// A failed cook still shows the mesh; it only cannot be clicked or walked on.
					const double Seconds = FPlatformTime::Seconds() - Start;
					if (bSuccess && Body->TriMeshGeometries.Num() > 0)
					{
						UE_LOG(LogTurboTwinGltf, Log, TEXT("%s: collision cooked in %.2f s (%d triangle meshes)."),
							*Name, Seconds, Body->TriMeshGeometries.Num());
					}
					else
					{
						UE_LOG(LogTurboTwinGltf, Warning, TEXT("%s: collision cook failed after %.2f s; the mesh draws but cannot be clicked or walked on."),
							*Name, Seconds);
					}
					if (--Pending->Left == 0)
					{
						Pending->Then();
					}
				}));
		}
	}

	/**
	 * The pak export's pipeline knobs that decide geometry (TurboTwinAssetImportSubsystem.cpp
	 * StartImport, at the settings' defaults), so a runtime glb lands where the pak of the same
	 * source lands. Material import option is left alone: at runtime the material pipeline turns
	 * ImportAsMaterials into dynamic instances, and the glTF pipeline that runs after it
	 * (UInterchangeGLTFPipeline, see LoadFile) reparents them on /InterchangeAssets/gltf.
	 */
	static UInterchangeGenericAssetsPipeline* MakePipeline(bool bCombine)
	{
		UInterchangeGenericAssetsPipeline* Pipeline = NewObject<UInterchangeGenericAssetsPipeline>(GetTransientPackage(), NAME_None, RF_Transient);
		if (!Pipeline || !Pipeline->MeshPipeline || !Pipeline->MaterialPipeline || !Pipeline->CommonMeshesProperties)
		{
			return nullptr;
		}
#if UE_VERSION_OLDER_THAN(5, 8, 0)
		Pipeline->MeshPipeline->bCombineStaticMeshes = true;
#else
		// Not combined: one mesh per mesh node, still baked (bBakeMeshes, the default) with its
		// node's transform, so it sits where the combined mesh puts the same vertices.
		Pipeline->MeshPipeline->CombineStaticMeshesBehavior = bCombine ? EInterchangeCombineStaticMeshesBehavior::All : EInterchangeCombineStaticMeshesBehavior::DoNotCombine;
#endif
		// A runtime Nanite build costs seconds of worker time per mesh and the fast build path does not need it.
		Pipeline->MeshPipeline->bBuildNanite = false;
		if (Pipeline->MaterialPipeline->TexturePipeline)
		{
			// The CDO refuses NPOT textures and drops them silently in automated mode (see the editor import).
			Pipeline->MaterialPipeline->TexturePipeline->bAllowNonPowerOfTwo = true;
		}
		// Static only. A skinned or animated glb imports as plain static geometry with no
		// clips, where its pak keeps skeletal meshes and DOF clips: a rigged asset needs a pak
		// to animate.
		Pipeline->CommonMeshesProperties->ForceAllMeshAsType = EInterchangeForceMeshType::IFMT_StaticMesh;
		if (Pipeline->AnimationPipeline)
		{
			Pipeline->AnimationPipeline->bImportAnimations = false;
		}
		return Pipeline;
	}

	bool IsFormat(const FString& Format)
	{
		return Format.Equals(TEXT("glb"), ESearchCase::IgnoreCase) || Format.Equals(TEXT("gltf"), ESearchCase::IgnoreCase);
	}

	bool IsAvailable()
	{
		return FApp::CanEverRender() || !FPlatformProperties::RequiresCookedData();
	}

	bool IsFileSizeAllowed(int64 SizeBytes)
	{
		// One fixed limit for every machine, on the primary file because that is known
		// before the download (a gltf's sibling buffers and textures are not counted). Decoded meshes
		// and textures take a few times the file in RAM, on every viewer. Base it on the decoded size
		// and free memory if viewers struggle, or publish a pak, which streams.
		constexpr int64 MaxFileBytes = 512LL * 1024 * 1024;
		return SizeBytes <= MaxFileBytes;
	}

	void LoadFile(const FString& FilePath, const FString& ContentPath, bool bPerNode, FOnLoaded OnComplete)
	{
		if (!IsInGameThread())
		{
			CompleteLater(MoveTemp(OnComplete), false, FUSDMeshData(), TEXT("glTF import must start on the game thread."));
			return;
		}
		if (!IFileManager::Get().FileExists(*FilePath))
		{
			CompleteLater(MoveTemp(OnComplete), false, FUSDMeshData(), FString::Printf(TEXT("%s does not exist."), *FilePath));
			return;
		}
		// Interchange returns without ever calling back for a path outside a mounted content root.
		if (!FPackageName::IsValidPath(ContentPath))
		{
			CompleteLater(MoveTemp(OnComplete), false, FUSDMeshData(), FString::Printf(TEXT("%s is not a valid content path."), *ContentPath));
			return;
		}

		// Per node only within the cap: past it the model draws combined, as it did before.
		TArray<FGltfNode> Nodes;
		bool bHasAnimations = false;
		if (bPerNode)
		{
			int32 MeshNodes = 0, Repeats = 0;
			TMap<int32, int32> Uses;
			if (!ReadNodes(FilePath, Nodes, &bHasAnimations))
			{
				UE_LOG(LogTurboTwinGltf, Warning, TEXT("%s: could not read its node list, imported combined (no regions or per-part overrides)."), *FilePath);
				bPerNode = false;
			}
			else
			{
				CountMeshNodes(Nodes, MeshNodes, Repeats, Uses);
				UE_LOG(LogTurboTwinGltf, Verbose, TEXT("%s: %d mesh nodes over %d meshes; %d node(s) reuse a mesh, each a baked copy."),
					*FilePath, MeshNodes, Uses.Num(), Repeats);
				if (!UsePerNodeImport(MeshNodes))
				{
					UE_LOG(LogTurboTwinGltf, Warning, TEXT("%s: %d mesh nodes, over the cap of %d parts; imported combined (no regions or per-part overrides). Publish a pak for a model this big."),
						*FilePath, MeshNodes, MaxNodeParts);
					bPerNode = false;
				}
			}
		}

		// Rigid clips play on the parts only, so a combined import has none.
		TSharedPtr<const TurboTwinRigid::FClipSet> Clips;
		if (bHasAnimations && bPerNode)
		{
			Clips = ReadRigidClips(FilePath);
		}
		else if (bHasAnimations)
		{
			UE_LOG(LogTurboTwinGltf, Log, TEXT("%s: has animations, but imported combined, so its DoF clips are not played."), *FilePath);
		}

		UInterchangeSourceData* SourceData = UInterchangeManager::CreateSourceData(FilePath);
		UInterchangeGenericAssetsPipeline* Pipeline = MakePipeline(!bPerNode);
		if (!SourceData || !Pipeline)
		{
			CompleteLater(MoveTemp(OnComplete), false, FUSDMeshData(), TEXT("failed to create the Interchange source data or pipeline."));
			return;
		}

		// The engine's own glTF stack is the generic pipeline plus this one (BaseEngine.ini,
		// PerTranslatorPipelines of InterchangeGLTFTranslator). Without it every material
		// instance gets a generic /InterchangeAssets/Materials parent, not the glTF one in
		// /InterchangeAssets/gltf/MaterialInstances that the cook hook ships.
		UInterchangeGLTFPipeline* GltfPipeline = NewObject<UInterchangeGLTFPipeline>(GetTransientPackage(), NAME_None, RF_Transient);
		if (!GltfPipeline)
		{
			CompleteLater(MoveTemp(OnComplete), false, FUSDMeshData(), TEXT("failed to create the Interchange glTF pipeline."));
			return;
		}

		// Rooted until the import is done: ImportAssetAsync resolves OverridePipelines by soft path
		// and duplicates the object it finds there, possibly on a later frame, so a collected
		// transient pipeline would leave the import with none (same as the editor's glb import).
		// UTurboTwinGltfRuntimeMeshPipeline last, so it sees the meshes the factory made: it records
		// each mesh's node (TurboTwinGltfNodeKeys) and, in PIE, keeps the editor's post-import
		// rebuild from emptying them.
		TArray<UInterchangePipelineBase*> Pipelines = { Pipeline, GltfPipeline,
			NewObject<UTurboTwinGltfRuntimeMeshPipeline>(GetTransientPackage(), NAME_None, RF_Transient) };
		TArray<TWeakObjectPtr<UInterchangePipelineBase>> WeakPipelines;
		for (UInterchangePipelineBase* Each : Pipelines)
		{
			Each->AddToRoot();
			WeakPipelines.Add(Each);
		}
		auto Unroot = [WeakPipelines]()
		{
			for (const TWeakObjectPtr<UInterchangePipelineBase>& Weak : WeakPipelines)
			{
				if (UInterchangePipelineBase* Rooted = Weak.Get())
				{
					Rooted->RemoveFromRoot();
				}
			}
		};

		// Shared by the import callback and the refused-import check below; whichever runs first
		// completes. Interchange never calls back when it refuses a file before starting (no
		// translator, no pipeline stack: ImportInternal's EarlyExit hands back a fresh, done
		// result with no delegate), so the returned result is the only sign of that case.
		TSharedRef<bool> bCalled = MakeShared<bool>(false);
		TSharedRef<FOnLoaded> SharedOnComplete = MakeShared<FOnLoaded>(MoveTemp(OnComplete));

		FImportAssetParameters Params;
		Params.bIsAutomated = true;
		for (UInterchangePipelineBase* Each : Pipelines)
		{
			Params.OverridePipelines.Add(FSoftObjectPath(Each));
		}
		Params.OnAssetsImportDoneNative.BindLambda(
			[FilePath, ContentPath, Nodes = MoveTemp(Nodes), bPerNode, Clips, SharedOnComplete, bCalled, Unroot](const TArray<UObject*>& ImportedObjects)
			{
				if (*bCalled)
				{
					return;
				}
				*bCalled = true;
				Unroot();
				FUSDMeshData MeshData = MakeMeshData(FilePath, ImportedObjects, Nodes, bPerNode);
				MeshData.RigidClips = Clips;
				TurboTwinGltfNodeKeys::ForgetUnder(ContentPath); // keys of anything that was not a mesh entry
				const bool bSuccess = MeshData.bIsValid;
				const FString Error = bSuccess ? FString() : FString::Printf(
					TEXT("Interchange imported %d objects and no static mesh from %s (see LogInterchange* above)."), ImportedObjects.Num(), *FilePath);
				if (!bSuccess)
				{
					// Deferred: the import may finish inside ImportAssetAsync, and OnComplete never runs inside LoadFile.
					CompleteLater(MoveTemp(*SharedOnComplete), false, MoveTemp(MeshData), Error);
					return;
				}
				const TSharedRef<FUSDMeshData> Shared = MakeShared<FUSDMeshData>(MoveTemp(MeshData));
				CookCollision(*Shared, [SharedOnComplete, Shared]()
				{
					CompleteLater(MoveTemp(*SharedOnComplete), true, MoveTemp(*Shared), FString());
				});
			});

		UE_LOG(LogTurboTwinGltf, Log, TEXT("Importing %s -> %s"), *FilePath, *ContentPath);
		const UE::Interchange::FAssetImportResultRef Result =
			UInterchangeManager::GetInterchangeManager().ImportAssetAsync(ContentPath, SourceData, Params);
		if (!*bCalled && Result->GetStatus() == UE::Interchange::FImportResult::EStatus::Done)
		{
			*bCalled = true;
			Unroot();
			CompleteLater(MoveTemp(*SharedOnComplete), false, FUSDMeshData(),
				FString::Printf(TEXT("Interchange refused the import of %s (see LogInterchangeEngine)."), *FilePath));
		}
	}
}
