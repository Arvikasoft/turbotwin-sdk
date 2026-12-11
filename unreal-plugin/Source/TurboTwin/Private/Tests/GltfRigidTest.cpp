// Copyright 2026 Arvikasoft.

// Rigid DoF clips of a runtime glb (RigidNodeClips, TurboTwinGltf::ReadRigidClips, and the
// player in ATwinAssetActor): sampling, the DoF state rules, and the pose on the haul truck
// fixture, where the basis change from glTF to Unreal would show a sign or axis mistake.

#include "System/TurboTwinGltf.h"
#include "GltfTestFixtures.h"

#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Components/StaticMeshComponent.h"
#include "Misc/AutomationTest.h"
#include "RigidNodeClips.h"
#include "USDMeshCacheTypes.h"
#include "TwinAssetActor.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace TurboTwinRigid;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGltfRigidSampleTest, "TurboTwin.Assets.Gltf.RigidSample",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FGltfRigidSampleTest::RunTest(const FString& Parameters)
{
	FChannel Linear;
	Linear.Path = EPath::Translation;
	Linear.Times = { 0.f, 1.f, 3.f };
	Linear.Values = { FVector4f(0, 0, 0, 0), FVector4f(10, 0, 0, 0), FVector4f(10, 20, 0, 0) };
	TestTrue(TEXT("linear between keys"), Sample(Linear, 0.5f).Equals(FVector4f(5, 0, 0, 0)));
	TestTrue(TEXT("linear, second span"), Sample(Linear, 2.f).Equals(FVector4f(10, 10, 0, 0)));
	TestTrue(TEXT("clamped before"), Sample(Linear, -1.f).Equals(FVector4f(0, 0, 0, 0)));
	TestTrue(TEXT("clamped after"), Sample(Linear, 9.f).Equals(FVector4f(10, 20, 0, 0)));

	FChannel Step = Linear;
	Step.bStep = true;
	TestTrue(TEXT("step holds the earlier key"), Sample(Step, 0.99f).Equals(FVector4f(0, 0, 0, 0)));
	TestTrue(TEXT("step at a key takes it"), Sample(Step, 1.f).Equals(FVector4f(10, 0, 0, 0)));

	FChannel Rotation;
	Rotation.Path = EPath::Rotation;
	Rotation.Times = { 0.f, 1.f };
	const FQuat4f Quarter(FVector3f::UpVector, UE_HALF_PI);
	Rotation.Values = { FVector4f(0, 0, 0, 1), FVector4f(Quarter.X, Quarter.Y, Quarter.Z, Quarter.W) };
	const FVector4f Half = Sample(Rotation, 0.5f);
	TestTrue(TEXT("rotation slerps: half of 90 degrees is 45"),
		FMath::IsNearlyEqual(FQuat4f(Half.X, Half.Y, Half.Z, Half.W).GetAngle(), UE_PI / 4.f, 1e-4f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGltfRigidStateTest, "TurboTwin.Assets.Gltf.RigidDofState",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FGltfRigidStateTest::RunTest(const FString& Parameters)
{
	const float Duration = 4.f;
	FDofState Snap;
	SetValue(Snap, 0.5f, 0.f, Duration);
	TestEqual(TEXT("no transition: snaps"), Snap.CurrentTime, 2.f);
	TestFalse(TEXT("a snapped value does not keep the tick"), Advance(Snap, 0.1f, Duration));

	FDofState Ease;
	SetValue(Ease, 1.f, 2.f, Duration); // a full sweep takes 2 s
	TestTrue(TEXT("easing keeps the tick"), Advance(Ease, 0.5f, Duration));
	TestTrue(TEXT("constant speed: a quarter of the way after 0.5 s"), FMath::IsNearlyEqual(Ease.CurrentTime, 1.f, 1e-3f));
	for (int32 i = 0; i < 10; ++i)
	{
		Advance(Ease, 0.5f, Duration);
	}
	TestTrue(TEXT("arrives and stops"), FMath::IsNearlyEqual(Ease.CurrentTime, 4.f, 1e-3f) && !Advance(Ease, 0.1f, Duration));

	FDofState Spin;
	SetRate(Spin, -1.f, 0.f);
	Advance(Spin, 0.25f, Duration);
	TestTrue(TEXT("a negative rate wraps to a positive time"), FMath::IsNearlyEqual(Spin.CurrentTime, 3.f, 1e-3f));

	FDofState Idle;
	SetRate(Idle, 2.f, 1.f);
	for (int32 i = 0; i < 200; ++i)
	{
		Advance(Idle, 0.05f, Duration);
	}
	TestEqual(TEXT("past the idle timeout the rate eases to 0"), Idle.PlayRate, 0.f);
	return true;
}

namespace GltfRigidTest
{
	// The haul truck fixture's nodes (rigged-glb/haul_truck_v1_hi.glb).
	constexpr int32 WheelFL = 0, PivotL = 1, Bucket = 4, Tray = 5, Frame = 8;

	/** Every node's motion between the rest pose and @p Clip at its end: RestInverse * Global. */
	TArray<FMatrix> DeltasAtEnd(const FClipSet& Set, const FString& Clip)
	{
		TArray<float> Rest, Times;
		Rest.Init(-1.f, Set.Clips.Num());
		Times = Rest;
		const int32 Index = Set.FindClip(Clip);
		if (Index != INDEX_NONE)
		{
			Times[Index] = Set.Clips[Index].Duration;
		}
		TArray<FMatrix> RestGlobal, Global;
		Set.Pose(Rest, RestGlobal);
		Set.Pose(Times, Global);
		TArray<FMatrix> Deltas;
		for (int32 Node = 0; Node < Global.Num(); ++Node)
		{
			Deltas.Add(RestGlobal[Node].Inverse() * Global[Node]);
		}
		return Deltas;
	}

	TArray<FMatrix> RestGlobals(const FClipSet& Set)
	{
		TArray<float> Rest;
		Rest.Init(-1.f, Set.Clips.Num());
		TArray<FMatrix> Global;
		Set.Pose(Rest, Global);
		return Global;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGltfRigidHaulTruckTest, "TurboTwin.Assets.Gltf.RigidHaulTruck",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FGltfRigidHaulTruckTest::RunTest(const FString& Parameters)
{
	using namespace GltfRigidTest;
	const FString Fixtures = GltfTestFixtures::Find();
	if (Fixtures.IsEmpty())
	{
		AddWarning(GltfTestFixtures::SkippedWarning());
		return true;
	}
	const TSharedPtr<const FClipSet> Set = TurboTwinGltf::ReadRigidClips(FPaths::Combine(Fixtures, TEXT("rigged-glb/haul_truck_v1_hi.glb")));
	if (!TestTrue(TEXT("the haul truck has clips"), Set.IsValid()))
	{
		return false;
	}
	TestEqual(TEXT("nine nodes"), Set->Nodes.Num(), 9);
	for (const TCHAR* Key : { TEXT("dof_steering"), TEXT("dof_wheel_spin"), TEXT("dof_tray"), TEXT("dof_fill") })
	{
		TestTrue(FString::Printf(TEXT("clip %s, keyed as the DoF driver sanitises it"), Key), Set->FindClip(Key) != INDEX_NONE);
	}
	const TBitArray<> Moved = Set->MovedNodes();
	TestFalse(TEXT("the frame no clip moves stays put"), Moved[Frame]);
	TestTrue(TEXT("the bucket moves (its own clip and the tray's)"), Moved[Bucket]);

	// At rest every part is where 2b-3 baked it: no motion at all.
	for (const FMatrix& Delta : DeltasAtEnd(*Set, TEXT("none")))
	{
		TestTrue(TEXT("rest pose: identity"), Delta.Equals(FMatrix::Identity, 1e-4));
	}

	const TArray<FMatrix> Rest = RestGlobals(*Set);

	// Steering: the front wheel turns about its pivot (a point on the axis stays), about Unreal Z
	// (glTF Y is up), by 30 degrees.
	{
		const TArray<FMatrix> Deltas = DeltasAtEnd(*Set, TEXT("dof_steering"));
		const FVector Pivot = Rest[PivotL].GetOrigin();
		TestTrue(FString::Printf(TEXT("steering: the pivot %s stays"), *Pivot.ToString()),
			FVector(Deltas[WheelFL].TransformPosition(Pivot)).Equals(Pivot, 0.01));
		TestTrue(TEXT("steering: the up axis stays (a yaw)"), FVector(Deltas[WheelFL].TransformVector(FVector::UpVector)).Equals(FVector::UpVector, 1e-3));
		const double Yaw = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector(Deltas[WheelFL].TransformVector(FVector::ForwardVector)).GetSafeNormal() | FVector::ForwardVector, -1.0, 1.0)));
		TestTrue(FString::Printf(TEXT("steering: turned %.1f degrees, about 30"), Yaw), FMath::IsNearlyEqual(Yaw, 30.0, 0.5));
		TestTrue(TEXT("steering: the frame does not move"), Deltas[Frame].Equals(FMatrix::Identity, 1e-4));
	}

	// Fill: the bucket scales about its own origin, from (0.45, 0.06, 0.45) to 1 in glTF, so the
	// most growth is on glTF Y, which is Unreal Z.
	{
		const TArray<FMatrix> Deltas = DeltasAtEnd(*Set, TEXT("dof_fill"));
		const FVector Origin = Rest[Bucket].GetOrigin();
		TestTrue(FString::Printf(TEXT("fill: the bucket's origin %s stays"), *Origin.ToString()),
			FVector(Deltas[Bucket].TransformPosition(Origin)).Equals(Origin, 0.01));
		const FVector Scale = Deltas[Bucket].GetScaleVector();
		TestTrue(FString::Printf(TEXT("fill: scale %s is about (2.22, 2.22, 16.7): Unreal Z grows most"), *Scale.ToString()),
			Scale.Equals(FVector(1.0 / 0.45, 1.0 / 0.45, 1.0 / 0.06), 0.05));
		TestTrue(TEXT("fill: the tray does not move"), Deltas[Tray].Equals(FMatrix::Identity, 1e-4));
	}

	// Tray: only the tray and the bucket on it move.
	{
		const TArray<FMatrix> Deltas = DeltasAtEnd(*Set, TEXT("dof_tray"));
		for (int32 Node = 0; Node < Deltas.Num(); ++Node)
		{
			const bool bMoves = !Deltas[Node].Equals(FMatrix::Identity, 1e-4);
			TestEqual(FString::Printf(TEXT("tray: node %d moves only if it is the tray or the bucket"), Node), bMoves, Node == Tray || Node == Bucket);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGltfRigidSkinnedTest, "TurboTwin.Assets.Gltf.RigidSkinnedSkipped",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FGltfRigidSkinnedTest::RunTest(const FString& Parameters)
{
	const FString Fixtures = GltfTestFixtures::Find();
	if (Fixtures.IsEmpty())
	{
		AddWarning(GltfTestFixtures::SkippedWarning());
		return true;
	}
	// The Fox's clips all animate skin joints: none is a rigid DoF.
	TestFalse(TEXT("a skinned model has no rigid clip"), TurboTwinGltf::ReadRigidClips(FPaths::Combine(Fixtures, TEXT("skinned-glb/Fox.glb"))).IsValid());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGltfRigidPlayerTest, "TurboTwin.Assets.Gltf.RigidPlayer",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FGltfRigidPlayerTest::RunTest(const FString& Parameters)
{
	const FString Fixtures = GltfTestFixtures::Find();
	if (Fixtures.IsEmpty())
	{
		AddWarning(GltfTestFixtures::SkippedWarning());
		return true;
	}
	struct FResult
	{
		bool bDone = false;
		bool bOk = false;
		FUSDMeshData Data;
		TArray<TStrongObjectPtr<UStaticMesh>> Keep;
	};
	TSharedRef<FResult> Result = MakeShared<FResult>();
	TurboTwinGltf::LoadFile(FPaths::Combine(Fixtures, TEXT("rigged-glb/haul_truck_v1_hi.glb")), TEXT("/Temp/TurboTwinGltfTest/haul_rigid"), /*bPerNode=*/true,
		[Result](bool bSuccess, FUSDMeshData&& MeshData, const FString&)
		{
			Result->bOk = bSuccess;
			Result->Data = MoveTemp(MeshData);
			for (const FUSDMeshEntry& Entry : Result->Data.MeshEntries)
			{
				Result->Keep.Emplace(Entry.StaticMesh);
			}
			Result->bDone = true;
		});
	const double Deadline = FPlatformTime::Seconds() + 120.0;
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Result, Deadline]()
	{
		if (!Result->bDone && FPlatformTime::Seconds() < Deadline)
		{
			return false;
		}
		if (!TestTrue(TEXT("the haul truck imported"), Result->bOk) || !TestTrue(TEXT("with its clips"), Result->Data.RigidClips.IsValid()))
		{
			return true;
		}
		TestEqual(TEXT("seven parts"), Result->Data.MeshEntries.Num(), 7);
		UWorld* World = UWorld::CreateWorld(EWorldType::Game, /*bInformEngineOfWorld=*/false);
		if (ATwinAssetActor* Actor = ATwinAssetActor::SpawnInstance(World, Result->Data, FTransform::Identity))
		{
			TestTrue(TEXT("the DoF names include the clips"), Actor->GetDofNames().Contains(TEXT("dof_tray")));
			TArray<UStaticMeshComponent*> Components;
			Actor->GetComponents<UStaticMeshComponent>(Components);
			for (const UStaticMeshComponent* Component : Components)
			{
				TestTrue(TEXT("before any DoF value, every part rests where it was baked"), Component->GetRelativeTransform().Equals(FTransform::Identity, 1e-3));
			}
			Actor->SetDofValue(TEXT("dof_tray"), 1.f, 0.f); // snap: posed at once
			for (const FUSDMeshEntry& Entry : Result->Data.MeshEntries)
			{
				for (const UStaticMeshComponent* Component : Actor->GetMeshComponentsByPrimPath(Entry.PrimPath))
				{
					const bool bMoved = !Component->GetRelativeTransform().Equals(FTransform::Identity, 1e-3);
					const bool bTrayOrBucket = Entry.PrimPath.EndsWith(TEXT("/Tray")) || Entry.PrimPath.EndsWith(TEXT("/Bucket_Fill"));
					TestEqual(FString::Printf(TEXT("tray raised: %s moves only if it is the tray or the bucket"), *Entry.PrimPath), bMoved, bTrayOrBucket);
				}
			}
		}
		else
		{
			AddError(TEXT("could not spawn the instance actor"));
		}
		World->DestroyWorld(/*bInformEngineOfWorld=*/false);
		return true;
	}));
	return true;
}

#endif
