// Copyright 2026 Arvikasoft.
//
// The five unreal-ci-testing test paks, one per content type, and the cooked-manifest check, shared
// by TurboTwin.Assets.LocalPak.* (the paks from disk) and TurboTwin.CI.AssetPaks.* (the same assets
// downloaded from the dev cloud), so both check the same packages and the same manifest counts.

#pragma once

#include "CoreMinimal.h"
#include "CookedMeshCache.h"
#include "Engine/Engine.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "USDMeshCacheTypes.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace PakTestCases
{
	/** One test asset: its fixture pak, the asset it was exported from, and what its manifest must resolve to in a cooked build. */
	struct FPakCase
	{
		const TCHAR* Name;            // the fixture pak's file stem (the source asset it was exported from)
		const TCHAR* Published;       // the pak asset's name in unreal-ci-testing (the source asset keeps Name and has no pak)
		const TCHAR* Root;            // the fixture's content root, from its .mount sidecar
		TArray<const TCHAR*> Files;   // packages that must be in the pak
		int32 StaticMeshes = 0;
		int32 SkeletalMeshes = 0;
		int32 PointClouds = 0;
		int32 PayloadClasses = 0;
	};

	// Static mesh: the house, exported with full materials.
	inline const FPakCase StaticMesh{ TEXT("house-5-3"), TEXT("pak-static-mesh"), TEXT("/Game/TurboTwinImports/house-5-3_127124/"),
		{ TEXT("CookedManifest"), TEXT("output"), TEXT("main"), TEXT("roof"), TEXT("door"), TEXT("window"), TEXT("border") },
		/*Static*/ 1, /*Skeletal*/ 0, /*PointClouds*/ 0, /*Payload*/ 0 };

	// Skeletal mesh: the haul truck, a static frame and a skeletal wheel with its DoF assets.
	inline const FPakCase SkeletalMesh{ TEXT("haul_truck_v1_hi"), TEXT("pak-skeletal-mesh"), TEXT("/Game/TurboTwinImports/haul_truck_v1_hi_127150/"),
		{ TEXT("CookedManifest"), TEXT("Frame"), TEXT("Wheel_FL"), TEXT("Wheel_FL_Skeleton"), TEXT("dof_steering"), TEXT("dof_wheel_spin") },
		/*Static*/ 1, /*Skeletal*/ 1, /*PointClouds*/ 0, /*Payload*/ 0 };

	// Point cloud: Autzen, thinned.
	inline const FPakCase PointCloud{ TEXT("autzen-thin"), TEXT("pak-point-cloud"), TEXT("/Game/TurboTwinImports/autzen-thin_127131/"),
		{ TEXT("CookedManifest"), TEXT("autzen-thin_127131") },
		/*Static*/ 0, /*Skeletal*/ 0, /*PointClouds*/ 1, /*Payload*/ 0 };

	// Blueprint: a payload pak whose actor class (BP_SinWaveLight) the twin spawns.
	inline const FPakCase Blueprint{ TEXT("pak-blueprint"), TEXT("pak-blueprint"), TEXT("/Game/TurboTwinImports/pak-blueprint_900000001/"),
		{ TEXT("CookedManifest"), TEXT("BP_SinWaveLight") },
		/*Static*/ 0, /*Skeletal*/ 0, /*PointClouds*/ 0, /*Payload*/ 1 };

	// Skinned mesh: the Fox sample, a skinned mesh with Run, Survey and Walk.
	inline const FPakCase SkinnedMesh{ TEXT("Fox-rig-test"), TEXT("pak-skinned-mesh"), TEXT("/Game/TurboTwinImports/Fox-rig-test_127161/"),
		{ TEXT("CookedManifest"), TEXT("output"), TEXT("output_Skeleton"), TEXT("Run"), TEXT("Survey"), TEXT("Walk") },
		/*Static*/ 0, /*Skeletal*/ 1, /*PointClouds*/ 0, /*Payload*/ 0 };

	constexpr double ManifestTimeoutSeconds = 60.0;

	/**
	 * Loads <Root>CookedManifest through UCookedMeshCache, as a twin's visual does, and checks the
	 * counts against the case. Cooked builds only: the editor cannot load cooked packages.
	 * Call Update() every frame until it returns true.
	 */
	class FManifestCheck
	{
	public:
		FManifestCheck(FAutomationTestBase& InTest, const FPakCase& InCase, const FString& InRoot)
			: Test(InTest), Case(InCase), Root(InRoot) {}

		bool Update()
		{
			if (!bStarted)
			{
				bStarted = true;
				StartedAt = FPlatformTime::Seconds();
				UCookedMeshCache* Cache = GEngine ? GEngine->GetEngineSubsystem<UCookedMeshCache>() : nullptr;
				if (!Cache)
				{
					Test.AddError(TEXT("UCookedMeshCache is not available"));
					return true;
				}
				TSharedRef<TOptional<TPair<bool, FUSDMeshData>>> Out = Result;
				Cache->BeginLoadManifest(Root + TEXT("CookedManifest.CookedManifest"),
					FOnCookedManifestLoaded::CreateLambda([Out](bool bOk, const FUSDMeshData& MeshData)
					{
						*Out = TPair<bool, FUSDMeshData>(bOk, MeshData);
					}));
			}
			if (!Result->IsSet())
			{
				if (FPlatformTime::Seconds() - StartedAt > ManifestTimeoutSeconds)
				{
					Test.AddError(FString::Printf(TEXT("%s: the manifest did not load within %.0f s"), Case.Name, ManifestTimeoutSeconds));
					return true;
				}
				return false;
			}

			const bool bOk = Result->GetValue().Key;
			const FUSDMeshData& Data = Result->GetValue().Value;
			Test.AddInfo(FString::Printf(TEXT("%s: manifest %s, %d static, %d skeletal, %d point cloud(s), %d payload class(es)"),
				Case.Name, bOk ? TEXT("loaded") : TEXT("failed"), Data.MeshEntries.Num(), Data.SkeletalMeshEntries.Num(),
				Data.PointClouds.Num(), Data.PayloadActorClasses.Num()));
			Test.TestTrue(FString::Printf(TEXT("%s: the manifest loads"), Case.Name), bOk && Data.bIsValid);
			Test.TestEqual(FString::Printf(TEXT("%s: static meshes"), Case.Name), Data.MeshEntries.Num(), Case.StaticMeshes);
			Test.TestEqual(FString::Printf(TEXT("%s: skeletal meshes"), Case.Name), Data.SkeletalMeshEntries.Num(), Case.SkeletalMeshes);
			Test.TestEqual(FString::Printf(TEXT("%s: point clouds"), Case.Name), Data.PointClouds.Num(), Case.PointClouds);
			Test.TestEqual(FString::Printf(TEXT("%s: payload classes"), Case.Name), Data.PayloadActorClasses.Num(), Case.PayloadClasses);
			for (const TSoftClassPtr<AActor>& Class : Data.PayloadActorClasses)
			{
				Test.TestNotNull(FString::Printf(TEXT("%s: payload class %s loads"), Case.Name, *Class.ToString()), Class.LoadSynchronous());
			}
			return true;
		}

	private:
		FAutomationTestBase& Test;
		FPakCase Case;
		FString Root;
		bool bStarted = false;
		double StartedAt = 0.0;
		TSharedRef<TOptional<TPair<bool, FUSDMeshData>>> Result = MakeShared<TOptional<TPair<bool, FUSDMeshData>>>();
	};
}

#endif
