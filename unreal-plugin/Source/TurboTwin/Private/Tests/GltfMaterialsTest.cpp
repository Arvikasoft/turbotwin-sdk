// Copyright 2026 Arvikasoft.

// The runtime glTF material mapping (TurboTwinGltfMaterials): which master a glTF parent maps
// to, the parameter copy, and slots for a mesh that has none. An engine upgrade that renames
// Interchange's glTF parents or parameters should break these, not a packaged build.

#include "System/TurboTwinGltfMaterials.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/AutomationTest.h"
#include "StaticMeshResources.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace TurboTwinGltfMaterials;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGltfMaterialVariantTest, "TurboTwin.Assets.GltfMaterials.Variant",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FGltfMaterialVariantTest::RunTest(const FString& Parameters)
{
	bool bKnown = false;
	TestTrue(TEXT("opaque"), VariantForParent(TEXT("MI_Default_Opaque"), bKnown) == EVariant::Opaque && bKnown);
	TestTrue(TEXT("opaque, two-sided"), VariantForParent(TEXT("MI_Default_Opaque_DS"), bKnown) == EVariant::OpaqueTwoSided && bKnown);
	TestTrue(TEXT("mask"), VariantForParent(TEXT("MI_Default_Mask"), bKnown) == EVariant::Masked && bKnown);
	TestTrue(TEXT("mask, two-sided"), VariantForParent(TEXT("MI_Default_Mask_DS"), bKnown) == EVariant::MaskedTwoSided && bKnown);
	TestTrue(TEXT("blend"), VariantForParent(TEXT("MI_Default_Blend"), bKnown) == EVariant::Translucent && bKnown);
	TestTrue(TEXT("blend, two-sided"), VariantForParent(TEXT("MI_Default_Blend_DS"), bKnown) == EVariant::TranslucentTwoSided && bKnown);

	// Anything else lands on opaque, never on no material.
	for (const TCHAR* Unknown : { TEXT("MI_Unlit_Opaque"), TEXT("MI_SpecularGlossiness_Blend"), TEXT("MI_ClearCoat_Opaque_DS"), TEXT("MI_Default_Weird"), TEXT("M_Something"), TEXT("") })
	{
		TestTrue(FString::Printf(TEXT("'%s' is opaque and unknown"), Unknown), VariantForParent(Unknown, bKnown) == EVariant::Opaque && !bKnown);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGltfMaterialCopyTest, "TurboTwin.Assets.GltfMaterials.Copy",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FGltfMaterialCopyTest::RunTest(const FString& Parameters)
{
	struct FExpect { EVariant Variant; EBlendMode Blend; bool bTwoSided; };
	for (const FExpect& E : { FExpect{ EVariant::Opaque, BLEND_Opaque, false }, FExpect{ EVariant::Masked, BLEND_Masked, false },
		FExpect{ EVariant::Translucent, BLEND_Translucent, false }, FExpect{ EVariant::OpaqueTwoSided, BLEND_Opaque, true },
		FExpect{ EVariant::MaskedTwoSided, BLEND_Masked, true }, FExpect{ EVariant::TranslucentTwoSided, BLEND_Translucent, true } })
	{
		const UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, MaterialPath(E.Variant));
		if (TestNotNull(FString::Printf(TEXT("%s loads"), MaterialPath(E.Variant)), Material))
		{
			TestTrue(FString::Printf(TEXT("%s blend and sidedness"), MaterialPath(E.Variant)),
				Material->GetBlendMode() == E.Blend && Material->IsTwoSided() == E.bTwoSided);
		}
	}
	UMaterialInterface* Master = LoadObject<UMaterialInterface>(nullptr, MaterialPath(EVariant::Opaque));
	if (!TestNotNull(TEXT("the opaque master material loads"), Master))
	{
		return false;
	}
	UTexture* Black = LoadObject<UTexture>(nullptr, TEXT("/Engine/EngineResources/Black.Black"));
	if (!TestNotNull(TEXT("an engine texture to bind"), Black))
	{
		return false;
	}

	// A source instance standing in for Interchange's: a texture, a factor, and a scalar the
	// master does not have (the copy must skip it, not fail).
	UMaterialInstanceDynamic* Source = UMaterialInstanceDynamic::Create(Master, GetTransientPackage());
	Source->SetTextureParameterValue(TEXT("BaseColorTexture"), Black);
	Source->SetVectorParameterValue(TEXT("BaseColorFactor"), FLinearColor(0.25f, 0.5f, 0.75f, 1.f));
	Source->SetScalarParameterValue(TEXT("RoughnessFactor"), 0.3f);

	UMaterialInstanceDynamic* Copy = MakeInstance(Source, GetTransientPackage());
	if (!TestNotNull(TEXT("an instance is made"), Copy))
	{
		return false;
	}
	UTexture* Texture = nullptr;
	TestTrue(TEXT("texture copied"), Copy->GetTextureParameterValue(FName(TEXT("BaseColorTexture")), Texture) && Texture == Black);
	FLinearColor Factor;
	TestTrue(TEXT("factor copied"), Copy->GetVectorParameterValue(FName(TEXT("BaseColorFactor")), Factor) && Factor.Equals(FLinearColor(0.25f, 0.5f, 0.75f, 1.f)));
	float Roughness = 0.f;
	TestTrue(TEXT("roughness copied"), Copy->GetScalarParameterValue(FName(TEXT("RoughnessFactor")), Roughness) && FMath::IsNearlyEqual(Roughness, 0.3f));

	// No material, or the engine default: master defaults, but not metallic.
	for (UMaterialInterface* None : { static_cast<UMaterialInterface*>(nullptr), static_cast<UMaterialInterface*>(UMaterial::GetDefaultMaterial(MD_Surface)) })
	{
		UMaterialInstanceDynamic* Default = MakeInstance(None, GetTransientPackage());
		float Metallic = 1.f;
		TestTrue(TEXT("a material-less slot gets the master, metallic 0"),
			Default && Default->GetScalarParameterValue(FName(TEXT("MetallicFactor")), Metallic) && FMath::IsNearlyZero(Metallic));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGltfMaterialSlotsTest, "TurboTwin.Assets.GltfMaterials.Slots",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FGltfMaterialSlotsTest::RunTest(const FString& Parameters)
{
	UStaticMesh* Mesh = NewObject<UStaticMesh>(GetTransientPackage());
	TestEqual(TEXT("a fresh mesh has no slots"), Mesh->GetStaticMaterials().Num(), 0);
	EnsureSlots(*Mesh, 2);
	TestEqual(TEXT("grown to two"), Mesh->GetStaticMaterials().Num(), 2);
	EnsureSlots(*Mesh, 1);
	TestEqual(TEXT("never shrinks"), Mesh->GetStaticMaterials().Num(), 2);
	TestTrue(TEXT("new slots are empty, ready for the master"), Mesh->GetStaticMaterials()[1].MaterialInterface == nullptr);

	// A material-less glb: the runtime fast build leaves its sections on INDEX_NONE.
	UStaticMesh* Bare = NewObject<UStaticMesh>(GetTransientPackage());
	Bare->SetRenderData(MakeUnique<FStaticMeshRenderData>());
	Bare->GetRenderData()->AllocateLODResources(1);
	Bare->GetRenderData()->LODResources[0].Sections.AddDefaulted_GetRef().MaterialIndex = INDEX_NONE;
	EnsureSlots(*Bare, 1);
	TestEqual(TEXT("a section with no slot draws slot 0"), Bare->GetRenderData()->LODResources[0].Sections[0].MaterialIndex, 0);
	return true;
}

#endif
