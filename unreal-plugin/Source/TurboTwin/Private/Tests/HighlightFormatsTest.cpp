// Copyright 2026 Arvikasoft.

// Highlight and transparency across asset formats: a tileset's components change while a
// highlight runs, and a point cloud component refuses the transparency material.

#include "Highlight/TwinHighlightSubsystem.h"
#include "Highlight/TwinRelationshipCascadeSubsystem.h"
#include "System/TurboTwinPointCloud.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/AutomationTest.h"

#if WITH_TURBOTWIN_POINT_CLOUD
#include "LidarPointCloudComponent.h"
#endif

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHighlightRefreshMeshesTest, "TurboTwin.Highlight.RefreshMeshes",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FHighlightRefreshMeshesTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, /*bInformEngineOfWorld=*/false);
	AActor* Model = World->SpawnActor<AActor>();
	AActor* Elsewhere = World->SpawnActor<AActor>();
	const auto AddMesh = [](AActor* Owner)
	{
		UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(Owner);
		Mesh->RegisterComponent();
		return Mesh;
	};

	UStaticMeshComponent* First = AddMesh(Model);
	TArray<TWeakObjectPtr<UMeshComponent>> Meshes;
	UTwinHighlightSubsystem::RefreshHighlightedMeshes(*Model, Meshes);
	TestEqual(TEXT("the first pass finds the model's mesh"), Meshes.Num(), 1);

	// A tile streamed in after the highlight began.
	UStaticMeshComponent* Later = AddMesh(Model);
	UTwinHighlightSubsystem::RefreshHighlightedMeshes(*Model, Meshes);
	TestEqual(TEXT("a mesh added later is highlighted too"), Meshes.Num(), 2);
	TestTrue(TEXT("the later mesh is in the list"), Meshes.Contains(Later));

	// A mesh that left the visual model keeps no highlight stencil.
	UStaticMeshComponent* Gone = AddMesh(Elsewhere);
	Gone->SetCustomDepthStencilValue(2u);
	Gone->SetRenderCustomDepth(true);
	Meshes.Add(Gone);
	UTwinHighlightSubsystem::RefreshHighlightedMeshes(*Model, Meshes);
	TestFalse(TEXT("a mesh that left is dropped"), Meshes.Contains(Gone));
	TestFalse(TEXT("its stencil is cleared"), Gone->bRenderCustomDepth);
	TestTrue(TEXT("the model's own meshes stay"), Meshes.Contains(First) && Meshes.Contains(Later));

	World->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPointCloudRefusesMaterialTest, "TurboTwin.Highlight.PointCloudRefusesMaterial",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPointCloudRefusesMaterialTest::RunTest(const FString& Parameters)
{
	UMaterialInterface* Transparent = LoadObject<UMaterialInterface>(nullptr, TEXT("/TurboTwin/Materials/M_Transparant.M_Transparant"));
	if (!TestNotNull(TEXT("the transparency material loads"), Transparent))
	{
		return false;
	}
	TestFalse(TEXT("a static mesh takes it"), TurboTwinPointCloud::RefusesMaterial(NewObject<UStaticMeshComponent>(), Transparent));
#if WITH_TURBOTWIN_POINT_CLOUD
	// Swapping it in anyway does nothing, and in the editor opens a modal dialog.
	TestTrue(TEXT("a point cloud refuses it"), TurboTwinPointCloud::RefusesMaterial(NewObject<ULidarPointCloudComponent>(), Transparent));
#endif
	return true;
}

#if WITH_TURBOTWIN_POINT_CLOUD
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPointCloudFadeTest, "TurboTwin.Highlight.PointCloudFade",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPointCloudFadeTest::RunTest(const FString& Parameters)
{
	UMaterialInterface* Transparent = LoadObject<UMaterialInterface>(nullptr, TEXT("/TurboTwin/Materials/M_Transparant.M_Transparant"));
	UMaterialInterface* Wireframe = LoadObject<UMaterialInterface>(nullptr, TEXT("/TurboTwin/Materials/M_Wireframe.M_Wireframe"));
	UMaterialInterface* Fade = LoadObject<UMaterialInterface>(nullptr, TEXT("/TurboTwin/Materials/M_PointCloudFade.M_PointCloudFade"));
	if (!TestNotNull(TEXT("M_Transparant loads"), Transparent) || !TestNotNull(TEXT("M_Wireframe loads"), Wireframe)
		|| !TestNotNull(TEXT("M_PointCloudFade loads"), Fade))
	{
		return false;
	}
	// The usage flag is set on the asset, so nothing has to set it at run time.
	TestTrue(TEXT("the fade material is compiled for point clouds"), Fade->GetUsageByFlag(MATUSAGE_LidarPointCloud));
	const auto Assigned = [](ULidarPointCloudComponent* Cloud) { return TurboTwinPointCloud::GetAssignedMaterial(*Cloud); };

	// A Transparent swap at 30 %: clouds get the fade at the same opacity.
	FSlotSwapTargetState State;
	State.ActiveSwapMID = UMaterialInstanceDynamic::Create(Transparent, GetTransientPackage());
	State.ActiveSwapMID->SetScalarParameterValue(TEXT("Opacity"), 0.3f);
	State.ActivePointCloudMID = TwinSlotSwap::MakePointCloudFadeMID(State.ActiveSwapMID, Transparent, Fade, GetTransientPackage());
	if (!TestNotNull(TEXT("a Transparent swap makes a point cloud fade"), State.ActivePointCloudMID.Get()))
	{
		return false;
	}
	float Opacity = 0.f;
	TestTrue(TEXT("the fade has the swap's opacity"),
		State.ActivePointCloudMID->GetScalarParameterValue(FName(TEXT("Opacity")), Opacity) && FMath::IsNearlyEqual(Opacity, 0.3f));

	ULidarPointCloudComponent* Plain = NewObject<ULidarPointCloudComponent>();
	ULidarPointCloudComponent* Custom = NewObject<ULidarPointCloudComponent>();
	UMaterialInstanceDynamic* Own = UMaterialInstanceDynamic::Create(Fade, Custom);
	Custom->SetMaterial(0, Own);
	TestTrue(TEXT("a plain cloud fades"), TwinSlotSwap::SnapshotAndSwap(Plain, State) && Assigned(Plain) == State.ActivePointCloudMID);
	TestTrue(TEXT("a cloud with its own material fades"), TwinSlotSwap::SnapshotAndSwap(Custom, State) && Assigned(Custom) == State.ActivePointCloudMID);

	// A cloud that streams in after the swap began.
	ULidarPointCloudComponent* Later = NewObject<ULidarPointCloudComponent>();
	const TArray<UMeshComponent*> Streamed = { Plain, Custom, Later };
	TwinSlotSwap::RefreshSwap(State, Streamed);
	TestTrue(TEXT("a cloud that streams in later fades too"), Assigned(Later) == State.ActivePointCloudMID);
	TestEqual(TEXT("each cloud is snapshotted once"), State.OriginalMaterials.Num(), 3);

	TwinSlotSwap::RestoreSlotSwapState(State);
	TestNull(TEXT("the plain cloud draws the plugin's own material again"), Assigned(Plain));
	TestTrue(TEXT("the custom cloud gets its own material back"), Assigned(Custom) == Own);
	TestNull(TEXT("the later cloud is restored too"), Assigned(Later));

	// A colour override fades a cloud at the swap's opacity but keeps its colours: the fade has no Color.
	UMaterialInstanceDynamic* Tinted = UMaterialInstanceDynamic::Create(Transparent, GetTransientPackage());
	Tinted->SetVectorParameterValue(TEXT("Color"), FLinearColor::Red);
	UMaterialInstanceDynamic* TintedFade = TwinSlotSwap::MakePointCloudFadeMID(Tinted, Transparent, Fade, GetTransientPackage());
	FLinearColor Color;
	TestTrue(TEXT("a colour override still fades a cloud"), TintedFade != nullptr);
	TestFalse(TEXT("but does not tint it"), TintedFade && TintedFade->GetVectorParameterValue(FName(TEXT("Color")), Color));

	// A Wireframe swap leaves clouds as they are, on purpose.
	FSlotSwapTargetState Wire;
	Wire.ActiveSwapMID = UMaterialInstanceDynamic::Create(Wireframe, GetTransientPackage());
	Wire.ActivePointCloudMID = TwinSlotSwap::MakePointCloudFadeMID(Wire.ActiveSwapMID, Transparent, Fade, GetTransientPackage());
	TestNull(TEXT("a Wireframe swap makes no point cloud material"), Wire.ActivePointCloudMID.Get());
	TestFalse(TEXT("so a cloud is left out of it"), TwinSlotSwap::SnapshotAndSwap(Plain, Wire));
	TestNull(TEXT("and keeps the plugin's own material"), Assigned(Plain));
	return true;
}
#endif

#endif
