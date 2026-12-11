// Copyright 2026 Arvikasoft.
//
// TurboTwin.CI.AssetPaks.*: the five unreal-ci-testing test paks (PakTestCases.h, found by their
// published asset name, not the source asset's) downloaded from
// the live dev cloud and mounted the way a twin's visual mounts them (RequestMount: the pak rendition
// from the asset module, the download, the BLAKE3 check, the mount), then the same checks as
// TurboTwin.Assets.LocalPak.*: the packages in the pak, and in a cooked build the CookedManifest.
//
// Packaged builds only (ClientContext): the game signs in and connects on its own. The nightly
// starts it with -TurboTwinProject=unreal-ci-testing and the CI user's token pair in
// TURBOTWIN_CI_ACCESS_TOKEN / TURBOTWIN_CI_REFRESH_TOKEN (WorkOSAuth README), minted by the
// platform. The test project's ini already names the test server and org. Until the
// nightly passes a project, each test passes with a SKIPPED warning, so the step stays green.
//
// The CI user is a Project Reader on unreal-ci-testing only; the test only reads.

#include "PakTestCases.h"
#include "CIAssetLive.h"
#include "HAL/FileManager.h"
#include "Misc/PackageName.h"
#include "TurboTwinConfigOverrides.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace CIAssetPaksTest
{
	using PakTestCases::FPakCase;

	using CIAssetLive::ConnectTimeoutSeconds;
	using CIAssetLive::FindMountSubsystem;
	using CIAssetLive::FindAssetId;

	/** One pak's resolve, download and mount. */
	constexpr double MountTimeoutSeconds = 240.0;

	/** Waits for the connection, finds the asset by name, mounts it, checks it, then unmounts it. */
	class FLiveMount : public IAutomationLatentCommand
	{
	public:
		FLiveMount(FAutomationTestBase& InTest, const FPakCase& InCase)
			: Test(InTest), Case(InCase), StartedAt(FPlatformTime::Seconds()) {}

		virtual bool Update() override
		{
			switch (Stage)
			{
			case EStage::Connect: return UpdateConnect();
			case EStage::Mount: return UpdateMount();
			case EStage::Manifest: return !Manifest->Update() ? false : Finish();
			}
			return true;
		}

	private:
		enum class EStage : uint8 { Connect, Mount, Manifest };

		bool UpdateConnect()
		{
			UTurboTwinAssetMountSubsystem* Mounts = FindMountSubsystem();
			if (!Mounts || !Mounts->AreAssetTablesApplied())
			{
				if (FPlatformTime::Seconds() - StartedAt > ConnectTimeoutSeconds)
				{
					Test.AddError(FString::Printf(TEXT("no asset-module connection within %.0f s: the sign-in or the connect to '%s' failed (see LogWorkOSAuth and LogTurboTwinAssetMount)"),
						ConnectTimeoutSeconds, *TurboTwinConfig::GetProjectName()));
					return true;
				}
				return false;
			}

			int32 Matches = 0;
			AssetId = FindAssetId(Case.Published, Matches);
			if (!Test.TestTrue(FString::Printf(TEXT("the CI user sees the asset '%s'"), Case.Published), AssetId >= 0))
			{
				return true;
			}
			Test.TestEqual(FString::Printf(TEXT("one asset is named '%s'"), Case.Published), Matches, 1);

			Mounts->Unmount(AssetId); // left mounted by an earlier test in this process
			Stage = EStage::Mount;
			StartedAt = FPlatformTime::Seconds();
			TSharedRef<TOptional<TPair<bool, FString>>> Out = MountResult;
			Mounts->RequestMount(AssetId, FOnAssetMountReady::CreateLambda([Out](bool bOk, const FString& Error)
			{
				*Out = TPair<bool, FString>(bOk, Error);
			}));
			return false;
		}

		bool UpdateMount()
		{
			if (!MountResult->IsSet())
			{
				if (FPlatformTime::Seconds() - StartedAt > MountTimeoutSeconds)
				{
					Test.AddError(FString::Printf(TEXT("%s (asset %lld): not mounted within %.0f s"), Case.Published, AssetId, MountTimeoutSeconds));
					return Finish();
				}
				return false;
			}

			UTurboTwinAssetMountSubsystem* Mounts = FindMountSubsystem();
			const bool bOk = MountResult->GetValue().Key;
			if (!Test.TestTrue(FString::Printf(TEXT("%s (asset %lld) downloads and mounts: %s"), Case.Published, AssetId, *MountResult->GetValue().Value), bOk)
				|| !Mounts)
			{
				return Finish();
			}

			FString Root;
			if (!Test.TestTrue(TEXT("the mounted pak has a content root"), Mounts->GetMountedPakRootPath(AssetId, Root)))
			{
				return Finish();
			}
			Test.AddInfo(FString::Printf(TEXT("%s: asset %lld, %.1f s, content root %s"), Case.Published, AssetId, FPlatformTime::Seconds() - StartedAt, *Root));
			for (const TCHAR* File : Case.Files)
			{
				FString Filename;
				const bool bInPak = FPackageName::TryConvertLongPackageNameToFilename(Root + File, Filename, FPackageName::GetAssetPackageExtension())
					&& IFileManager::Get().FileExists(*Filename);
				Test.TestTrue(FString::Printf(TEXT("%s is in the pak"), File), bInPak);
			}

			if (!FPlatformProperties::RequiresCookedData())
			{
				Test.AddInfo(TEXT("Not a cooked build: cooked packages do not load here, so the manifest is not checked"));
				return Finish();
			}
			Stage = EStage::Manifest;
			Manifest.Emplace(Test, Case, Root);
			return false;
		}

		bool Finish()
		{
			if (AssetId >= 0)
			{
				if (UTurboTwinAssetMountSubsystem* Mounts = FindMountSubsystem())
				{
					Mounts->Unmount(AssetId);
				}
			}
			return true;
		}

		FAutomationTestBase& Test;
		FPakCase Case;
		EStage Stage = EStage::Connect;
		double StartedAt = 0.0;
		int64 AssetId = -1;
		TSharedRef<TOptional<TPair<bool, FString>>> MountResult = MakeShared<TOptional<TPair<bool, FString>>>();
		TOptional<PakTestCases::FManifestCheck> Manifest;
	};

	bool RunLiveCase(FAutomationTestBase& Test, const FPakCase& Case)
	{
		if (TurboTwinConfig::GetProjectName().IsEmpty())
		{
			Test.AddWarning(TEXT("SKIPPED: no -TurboTwinProject= on the command line, so no live sign-in (the nightly passes one once the platform mints the CI user's tokens, #2272)."));
			return true;
		}
		ADD_LATENT_AUTOMATION_COMMAND(FLiveMount(Test, Case));
		return true;
	}
}

#define TURBOTWIN_CI_ASSET_PAK_TEST(TestClass, Case) \
	IMPLEMENT_SIMPLE_AUTOMATION_TEST(TestClass, "TurboTwin.CI.AssetPaks." #Case, \
		EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter) \
	bool TestClass::RunTest(const FString& Parameters) { return CIAssetPaksTest::RunLiveCase(*this, PakTestCases::Case); }

TURBOTWIN_CI_ASSET_PAK_TEST(FCIAssetPaksStaticMeshTest, StaticMesh)
TURBOTWIN_CI_ASSET_PAK_TEST(FCIAssetPaksSkeletalMeshTest, SkeletalMesh)
TURBOTWIN_CI_ASSET_PAK_TEST(FCIAssetPaksPointCloudTest, PointCloud)
TURBOTWIN_CI_ASSET_PAK_TEST(FCIAssetPaksBlueprintTest, Blueprint)
TURBOTWIN_CI_ASSET_PAK_TEST(FCIAssetPaksSkinnedMeshTest, SkinnedMesh)

#undef TURBOTWIN_CI_ASSET_PAK_TEST

#endif
