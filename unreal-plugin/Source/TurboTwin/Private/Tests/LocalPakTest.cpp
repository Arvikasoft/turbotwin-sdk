// Copyright 2026 Arvikasoft.
//
// The five test paks of unreal-ci-testing from disk, one per content type, mounted the way the
// asset flow mounts a downloaded pak (FTurboTwinPakLoader::MountSinglePak reads the .mount sidecar
// and registers the content root). No server or sign-in: TurboTwin.CI.AssetPaks (CIAssetPaksTest.cpp)
// downloads the same assets from the dev cloud. The cases are in PakTestCases.h.
//
// Fixtures: TestData/Paks/<name>.pak + .mount next to the project (the editor's unreal-project/),
// or in the folder TURBOTWIN_TEST_PAK_DIR names. The nightly points the packaged build at the
// checkout's folder, so the build it uploads carries no test paks. Exported from unreal-ci-testing
// and cooked for UE 5.8: re-export them after an engine upgrade, as every published
// pak must be.
//
// The editor cannot load cooked packages, so there each test checks the mount and the files in it.
// A cooked build (the packaged nightly step) also loads the pak's CookedManifest through
// UCookedMeshCache, as a twin's visual does, and checks what it resolves to.

#include "PakTestCases.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "TurboTwinPakLoader.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace LocalPakTest
{
	using PakTestCases::FPakCase;

	FString FixtureDir()
	{
		const FString FromEnv = FPlatformMisc::GetEnvironmentVariable(TEXT("TURBOTWIN_TEST_PAK_DIR"));
		return FromEnv.IsEmpty() ? FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("TestData") / TEXT("Paks")) : FromEnv;
	}

	/** Waits for the manifest check, then unmounts the pak. */
	class FCheckManifest : public IAutomationLatentCommand
	{
	public:
		FCheckManifest(FAutomationTestBase& Test, const FPakCase& Case, const FString& InPakPath)
			: Check(Test, Case, FString(Case.Root)), PakPath(InPakPath) {}

		virtual bool Update() override
		{
			if (!Check.Update())
			{
				return false;
			}
			FTurboTwinPakLoader::UnmountSinglePak(PakPath);
			return true;
		}

	private:
		PakTestCases::FManifestCheck Check;
		FString PakPath;
	};

	/** Mount the fixture, check its root and files; in a cooked build queue the manifest check. */
	bool RunPakCase(FAutomationTestBase& Test, const FPakCase& Case)
	{
		const FString PakPath = FixtureDir() / FString(Case.Name) + TEXT(".pak");
		if (!Test.TestTrue(FString::Printf(TEXT("the fixture pak is at %s"), *PakPath), FPaths::FileExists(PakPath))
			|| !Test.TestTrue(TEXT("the pak file system is available"), FTurboTwinPakLoader::EnsurePakPlatformFileInitialized()))
		{
			return false;
		}
		if (FTurboTwinPakLoader::GetMountedPakPaths().Contains(PakPath))
		{
			FTurboTwinPakLoader::UnmountSinglePak(PakPath); // left mounted by an earlier failed run
		}

		FString AbsoluteMount;
		if (!Test.TestTrue(TEXT("MountSinglePak mounts the fixture"), FTurboTwinPakLoader::MountSinglePak(PakPath, &AbsoluteMount)))
		{
			return false;
		}

		const FString Root = FTurboTwinPakLoader::DeriveUfsRoot(AbsoluteMount);
		Test.AddInfo(FString::Printf(TEXT("%s mounted at %s, content root %s"), Case.Name, *AbsoluteMount, *Root));
		Test.TestEqual(TEXT("the content root comes from the .mount sidecar"), Root, FString(Case.Root));
		for (const TCHAR* File : Case.Files)
		{
			Test.TestTrue(FString::Printf(TEXT("%s is in the pak"), File), IFileManager::Get().FileExists(*(AbsoluteMount / FString(File) + TEXT(".uasset"))));
		}

		if (!FPlatformProperties::RequiresCookedData())
		{
			Test.AddInfo(TEXT("Editor: cooked packages do not load here; the packaged build loads the manifest"));
			FTurboTwinPakLoader::UnmountSinglePak(PakPath);
			return true;
		}
		ADD_LATENT_AUTOMATION_COMMAND(FCheckManifest(Test, Case, PakPath));
		return true;
	}
}

#define TURBOTWIN_LOCAL_PAK_TEST(TestClass, Case) \
	IMPLEMENT_SIMPLE_AUTOMATION_TEST(TestClass, "TurboTwin.Assets.LocalPak." #Case, \
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter) \
	bool TestClass::RunTest(const FString& Parameters) { return LocalPakTest::RunPakCase(*this, PakTestCases::Case); }

TURBOTWIN_LOCAL_PAK_TEST(FLocalPakStaticMeshTest, StaticMesh)
TURBOTWIN_LOCAL_PAK_TEST(FLocalPakSkeletalMeshTest, SkeletalMesh)
TURBOTWIN_LOCAL_PAK_TEST(FLocalPakPointCloudTest, PointCloud)
TURBOTWIN_LOCAL_PAK_TEST(FLocalPakBlueprintTest, Blueprint)
TURBOTWIN_LOCAL_PAK_TEST(FLocalPakSkinnedMeshTest, SkinnedMesh)

#undef TURBOTWIN_LOCAL_PAK_TEST

#endif
