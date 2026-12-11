// Copyright 2026 Arvikasoft.

#include "Highlight/TwinRelationshipCascadeSubsystem.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCascadeWireframeNaniteTest, "TurboTwin.Cascade.WireframeOnNanite",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

// A Nanite target falls back to Highlight only when the Wireframe material cannot draw
// on Nanite. A project's opaque or masked grid material (no Wireframe flag) keeps its look.
bool FCascadeWireframeNaniteTest::RunTest(const FString& Parameters)
{
	const auto Renders = &UTwinRelationshipCascadeSubsystem::WireframeMaterialRendersOnNanite;

	UMaterial* Grid = NewObject<UMaterial>();
	TestTrue(TEXT("opaque, no Wireframe flag: drawn as authored"), Renders(Grid));

	UMaterial* Masked = NewObject<UMaterial>();
	Masked->BlendMode = BLEND_Masked;
	TestTrue(TEXT("masked: drawn as authored"), Renders(Masked));

	UMaterial* WireFlag = NewObject<UMaterial>();
	WireFlag->Wireframe = true;
	TestFalse(TEXT("Wireframe flag: Nanite ignores it, falls back"), Renders(WireFlag));

	UMaterial* Translucent = NewObject<UMaterial>();
	Translucent->BlendMode = BLEND_Translucent;
	TestFalse(TEXT("translucent: Nanite drops it, falls back"), Renders(Translucent));
	TestFalse(TEXT("an instance of a translucent parent falls back"),
		Renders(UMaterialInstanceDynamic::Create(Translucent, GetTransientPackage())));
	TestTrue(TEXT("an instance of an opaque parent is drawn"),
		Renders(UMaterialInstanceDynamic::Create(Grid, GetTransientPackage())));

	TestFalse(TEXT("unset material: falls back"), Renders(nullptr));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
