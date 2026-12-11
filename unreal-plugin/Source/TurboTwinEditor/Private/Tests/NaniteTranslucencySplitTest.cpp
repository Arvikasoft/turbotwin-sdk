// Copyright 2026 Arvikasoft.

#include "Import/NaniteTranslucencySplit.h"
#include "Import/TurboTwinImportRecord.h"
#include "Engine/StaticMesh.h"
#include "Materials/Material.h"
#include "MeshDescription.h"
#include "Misc/AutomationTest.h"
#include "Misc/EngineVersionComparison.h"
#include "StaticMeshAttributes.h"
#include "UObject/Package.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNaniteTranslucencySplitTest, "TurboTwin.Import.NaniteTranslucencySplit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

namespace
{
	UMaterial* MakeMaterial(EBlendMode BlendMode)
	{
		UMaterial* Material = NewObject<UMaterial>(GetTransientPackage());
		Material->BlendMode = BlendMode;
		return Material;
	}

	/** A Nanite mesh with one triangle per slot, in its own package like an import's output. */
	UStaticMesh* MakeNaniteMesh(const FString& Dir, const FString& Name, TArray<UMaterialInterface*> SlotMaterials)
	{
		UStaticMesh* Mesh = NewObject<UStaticMesh>(CreatePackage(*(Dir / Name)), *Name, RF_Public | RF_Standalone);
		Mesh->SetNumSourceModels(1);
		FMeshDescription* Desc = Mesh->CreateMeshDescription(0);
		FStaticMeshAttributes Attributes(*Desc);
		Attributes.Register();
		for (int32 Slot = 0; Slot < SlotMaterials.Num(); ++Slot)
		{
			const FName SlotName(*FString::Printf(TEXT("Slot%d"), Slot));
			Mesh->GetStaticMaterials().Add(FStaticMaterial(SlotMaterials[Slot], SlotName));
			const FPolygonGroupID Group = Desc->CreatePolygonGroup();
			Attributes.GetPolygonGroupMaterialSlotNames()[Group] = SlotName;
			TArray<FVertexInstanceID> Corners;
			for (int32 Corner = 0; Corner < 3; ++Corner)
			{
				const FVertexID Vertex = Desc->CreateVertex();
				Attributes.GetVertexPositions()[Vertex] = FVector3f(Slot * 100.f + (Corner == 1 ? 10.f : 0.f), Corner == 2 ? 10.f : 0.f, 0.f);
				Corners.Add(Desc->CreateVertexInstance(Vertex));
			}
			Desc->CreateTriangle(Group, Corners);
		}
		Mesh->CommitMeshDescription(0);
#if UE_VERSION_OLDER_THAN(5, 7, 0)
		Mesh->NaniteSettings.bEnabled = true;
#else
		Mesh->GetNaniteSettings().bEnabled = true;
#endif
		return Mesh;
	}
}

bool FNaniteTranslucencySplitTest::RunTest(const FString& Parameters)
{
	const FString Dir = TEXT("/Temp/NaniteSplitTest_") + FGuid::NewGuid().ToString();
	UMaterialInterface* Paint = MakeMaterial(BLEND_Opaque);
	UMaterialInterface* Glass = MakeMaterial(BLEND_Translucent);
	UStaticMesh* Truck = MakeNaniteMesh(Dir, TEXT("Truck"), { Paint, Glass });
	UStaticMesh* Pane = MakeNaniteMesh(Dir, TEXT("Pane"), { Glass });
	UStaticMesh* Body = MakeNaniteMesh(Dir, TEXT("Body"), { Paint });
	const FString TruckPath = Truck->GetPathName();

	TArray<UObject*> Objects = { Truck, Pane, Body, Paint };
	TArray<FTurboTwinImportedMeshPlacement> Placements;
	FTurboTwinImportedMeshPlacement& TruckPlacement = Placements.AddDefaulted_GetRef();
	TruckPlacement.ObjectPath = TruckPath;
	TruckPlacement.RelativeTransform = FTransform(FVector(5.0, 0.0, 0.0));

	TurboTwinNaniteSplit::SplitTranslucentNaniteMeshes(Objects, Placements);

	UStaticMesh* PaintHalf = FindObject<UStaticMesh>(nullptr, *(Dir / TEXT("Truck_Opaque.Truck_Opaque")));
	UStaticMesh* GlassHalf = FindObject<UStaticMesh>(nullptr, *(Dir / TEXT("Truck_Translucent.Truck_Translucent")));
	if (!TestTrue(TEXT("the mixed mesh is split in two"), PaintHalf && GlassHalf))
	{
		return false;
	}
	TestFalse(TEXT("the mixed source leaves the import"), Objects.Contains(Truck));
	TestTrue(TEXT("both halves join the import"), Objects.Contains(PaintHalf) && Objects.Contains(GlassHalf));
	TestTrue(TEXT("the opaque half keeps Nanite"), PaintHalf->GetNaniteSettings().bEnabled);
	TestFalse(TEXT("the glass half drops Nanite"), GlassHalf->GetNaniteSettings().bEnabled);
	TestTrue(TEXT("the opaque half holds only the paint"), PaintHalf->GetStaticMaterials().Num() == 1 && PaintHalf->GetStaticMaterials()[0].MaterialInterface == Paint);
	TestTrue(TEXT("the glass half holds only the glass"), GlassHalf->GetStaticMaterials().Num() == 1 && GlassHalf->GetStaticMaterials()[0].MaterialInterface == Glass);
	TestFalse(TEXT("an all-glass mesh drops Nanite"), Pane->GetNaniteSettings().bEnabled);
	TestTrue(TEXT("an all-opaque mesh keeps Nanite"), Body->GetNaniteSettings().bEnabled);

	TestEqual(TEXT("each half gets the source's placement"), Placements.Num(), 2);
	for (const FTurboTwinImportedMeshPlacement& Placement : Placements)
	{
		TestTrue(TEXT("placements point at the halves"), Placement.ObjectPath == PaintHalf->GetPathName() || Placement.ObjectPath == GlassHalf->GetPathName());
		TestEqual(TEXT("placements keep the source's transform"), Placement.RelativeTransform.GetLocation().X, 5.0);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
