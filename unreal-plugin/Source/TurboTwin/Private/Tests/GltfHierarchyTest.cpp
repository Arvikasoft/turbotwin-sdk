// Copyright 2026 Arvikasoft.

// A twin's glb/gltf imports one mesh per glTF mesh node (TurboTwinGltf::LoadFile, bPerNode):
// node paths named as the web viewer names them, the part cap, and placement equal to the
// combined import. The import tests read the format fixtures in the monorepo
// (tools/verify-gates/fixtures/formats, or the folder TURBOTWIN_TEST_FORMAT_FIXTURES names) and
// report themselves skipped when it is not there.

#include "System/TurboTwinGltf.h"
#include "GltfTestFixtures.h"

#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/Material.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "USDMeshCacheTypes.h"
#include "TwinAssetActor.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace TurboTwinGltf;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGltfNodePathTest, "TurboTwin.Assets.Gltf.NodePath",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FGltfNodePathTest::RunTest(const FString& Parameters)
{
	// The milk truck's tree: Yup2Zup(5) > Cesium_Milk_Truck(4) > Node(1) > Wheels(0), and node 3
	// unnamed with Wheels.001(2) under it; node 6 unnamed with a mesh; 7 a duplicate name.
	const TArray<FGltfNode> Nodes = {
		{ TEXT("Wheels"), 0 }, { TEXT("Node"), -1 }, { TEXT("Wheels.001"), 0 }, { TEXT(""), -1 },
		{ TEXT("Cesium_Milk_Truck"), 1 }, { TEXT("Yup2Zup"), -1 }, { TEXT(""), 2 }, { TEXT("Wheels"), 0 } };
	const FString Scene = TEXT("\\Scene\\truck_scene_0");
	auto Uid = [&Scene](std::initializer_list<int32> Chain)
	{
		FString Out = Scene;
		for (int32 Index : Chain)
		{
			Out += FString::Printf(TEXT("\\truck_node_%d"), Index);
		}
		return Out;
	};
	TestEqual(TEXT("named chain, scene root left out"), NodePath(Uid({ 5, 4, 1, 0 }), Nodes), FString(TEXT("/Yup2Zup/Cesium_Milk_Truck/Node/Wheels")));
	TestEqual(TEXT("unnamed ancestor skipped"), NodePath(Uid({ 5, 4, 3, 2 }), Nodes), FString(TEXT("/Yup2Zup/Cesium_Milk_Truck/Wheels.001")));
	TestEqual(TEXT("unnamed node itself is GltfNode<index>"), NodePath(Uid({ 5, 6 }), Nodes), FString(TEXT("/Yup2Zup/GltfNode6")));
	TestEqual(TEXT("duplicate name kept as the file has it"), NodePath(Uid({ 5, 7 }), Nodes), FString(TEXT("/Yup2Zup/Wheels")));
	TestEqual(TEXT("asset names containing digits do not confuse the index"), NodePath(TEXT("\\Scene\\a12_scene_0\\a12_node_0"), Nodes), FString(TEXT("/Wheels")));
	TestEqual(TEXT("no node index: empty"), NodePath(TEXT("\\Scene\\truck_scene_0"), Nodes), FString());
	TestEqual(TEXT("index out of range: empty"), NodePath(Uid({ 42 }), Nodes), FString());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGltfPartCapTest, "TurboTwin.Assets.Gltf.PartCap",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FGltfPartCapTest::RunTest(const FString& Parameters)
{
	TestTrue(TEXT("one part"), UsePerNodeImport(1));
	TestTrue(TEXT("at the cap"), UsePerNodeImport(MaxNodeParts));
	TestFalse(TEXT("one over the cap falls back to combined"), UsePerNodeImport(MaxNodeParts + 1));
	TestFalse(TEXT("a CAD export with thousands of nodes"), UsePerNodeImport(5000));
	return true;
}

namespace GltfHierarchyTest
{
	struct FImport
	{
		bool bDone = false;
		bool bOk = false;
		FUSDMeshData Data;
		TArray<TStrongObjectPtr<UStaticMesh>> Keep; // GC must not take the meshes while the test waits
	};

	TSharedRef<FImport> Start(const FString& File, const FString& Tag, bool bPerNode)
	{
		static int32 Serial = 0;
		TSharedRef<FImport> Result = MakeShared<FImport>();
		const FString ContentPath = FString::Printf(TEXT("/Temp/TurboTwinGltfTest/%s_%s_%d"), *Tag, bPerNode ? TEXT("node") : TEXT("all"), ++Serial);
		LoadFile(File, ContentPath, bPerNode, [Result](bool bSuccess, FUSDMeshData&& MeshData, const FString&)
		{
			Result->bOk = bSuccess;
			Result->Data = MoveTemp(MeshData);
			for (const FUSDMeshEntry& Entry : Result->Data.MeshEntries)
			{
				Result->Keep.Emplace(Entry.StaticMesh);
			}
			Result->bDone = true;
		});
		return Result;
	}

	FBox Bounds(const FUSDMeshData& Data)
	{
		FBox Box(ForceInit);
		for (const FUSDMeshEntry& Entry : Data.MeshEntries)
		{
			if (Entry.StaticMesh)
			{
				Box += Entry.StaticMesh->GetBoundingBox().TransformBy(Entry.RelativeTransform);
			}
		}
		return Box;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGltfHierarchyImportTest, "TurboTwin.Assets.Gltf.HierarchyBounds",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FGltfHierarchyImportTest::RunTest(const FString& Parameters)
{
	using namespace GltfHierarchyTest;
	const FString Fixtures = GltfTestFixtures::Find();
	if (Fixtures.IsEmpty())
	{
		AddWarning(GltfTestFixtures::SkippedWarning());
		return true;
	}
	struct FCase
	{
		FString Tag;
		FString File;
		TSharedPtr<FImport> PerNode;
		TSharedPtr<FImport> Combined;
	};
	TArray<FCase> Cases = {
		{ TEXT("house"), FPaths::Combine(Fixtures, TEXT("glb/house-5-3.glb")) },
		{ TEXT("truck"), FPaths::Combine(Fixtures, TEXT("gltf-embedded/CesiumMilkTruck-embedded.gltf")) } };
	for (FCase& Case : Cases)
	{
		Case.PerNode = Start(Case.File, Case.Tag, /*bPerNode=*/true);
		Case.Combined = Start(Case.File, Case.Tag, /*bPerNode=*/false);
	}

	const double Deadline = FPlatformTime::Seconds() + 120.0;
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Cases, Deadline]()
	{
		for (const FCase& Case : Cases)
		{
			if ((!Case.PerNode->bDone || !Case.Combined->bDone) && FPlatformTime::Seconds() < Deadline)
			{
				return false;
			}
		}
		for (const FCase& Case : Cases)
		{
			if (!TestTrue(Case.Tag + TEXT(": both imports finished and succeeded"), Case.PerNode->bOk && Case.Combined->bOk))
			{
				continue;
			}
			TestEqual(Case.Tag + TEXT(": the combined import is one mesh"), Case.Combined->Data.MeshEntries.Num(), 1);
			const FBox Parts = Bounds(Case.PerNode->Data);
			const FBox Whole = Bounds(Case.Combined->Data);
			TestTrue(FString::Printf(TEXT("%s: the parts' bounds %s equal the combined mesh's %s within 0.1 cm"), *Case.Tag, *Parts.ToString(), *Whole.ToString()),
				Parts.Min.Equals(Whole.Min, 0.1) && Parts.Max.Equals(Whole.Max, 0.1));
			TSet<FString> Paths;
			for (const FUSDMeshEntry& Entry : Case.PerNode->Data.MeshEntries)
			{
				TestTrue(Case.Tag + TEXT(": path starts with / : ") + Entry.PrimPath, Entry.PrimPath.StartsWith(TEXT("/")));
				TestFalse(Case.Tag + TEXT(": path is unique: ") + Entry.PrimPath, Paths.Contains(Entry.PrimPath));
				Paths.Add(Entry.PrimPath);
			}
			if (Case.Tag == TEXT("truck"))
			{
				TestEqual(TEXT("truck: one mesh per mesh node"), Case.PerNode->Data.MeshEntries.Num(), 3);
				TestTrue(TEXT("truck: the body's path"), Paths.Contains(TEXT("/Yup2Zup/Cesium_Milk_Truck")));
				TestTrue(TEXT("truck: front wheels' path"), Paths.Contains(TEXT("/Yup2Zup/Cesium_Milk_Truck/Node/Wheels")));
				TestTrue(TEXT("truck: rear wheels' path"), Paths.Contains(TEXT("/Yup2Zup/Cesium_Milk_Truck/Node.001/Wheels.001")));
				// A material override by prim path reaches that part only.
				UWorld* World = UWorld::CreateWorld(EWorldType::Game, /*bInformEngineOfWorld=*/false);
				if (ATwinAssetActor* Actor = ATwinAssetActor::SpawnInstance(World, Case.PerNode->Data, FTransform::Identity))
				{
					UMaterialInterface* Override = UMaterial::GetDefaultMaterial(MD_Surface);
					const FString Rear = TEXT("/Yup2Zup/Cesium_Milk_Truck/Node.001/Wheels.001");
					TestTrue(TEXT("truck: override on the rear wheels applied"), Actor->SetMaterialOverride(Rear, 0, Override));
					for (const FString& Path : Paths)
					{
						for (UStaticMeshComponent* Component : Actor->GetMeshComponentsByPrimPath(Path))
						{
							TestEqual(FString::Printf(TEXT("truck: %s has the override only if it is the rear wheels"), *Path),
								Component->GetMaterial(0) == Override, Path == Rear);
						}
					}
				}
				else
				{
					AddError(TEXT("truck: could not spawn the instance actor"));
				}
				World->DestroyWorld(/*bInformEngineOfWorld=*/false);
			}
		}
		return true;
	}));
	return true;
}

#endif
