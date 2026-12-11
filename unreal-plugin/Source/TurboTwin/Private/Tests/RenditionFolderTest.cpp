// Copyright 2026 Arvikasoft.

// The pure rules of the per-version rendition stage folder (AssetMountRenditionFolder.cpp):
// which asset_file filenames may be written into it, and where it lives. The download itself
// needs asset rows and has no probe in the test project (a multi-file gltf cannot be uploaded
// from the web yet), so it is checked by hand.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// Defined in AssetMountRenditionFolder.cpp (same module, external linkage).
namespace AssetMountFolder
{
	bool IsPlainFileLeaf(const FString& Filename);
	FString MakeStageDir(const FString& AssetCacheDir, const FString& Format, uint64 VersionId);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRenditionFolderFilenameTest, "TurboTwin.Assets.RenditionFolder.Filename",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FRenditionFolderFilenameTest::RunTest(const FString& Parameters)
{
	TestTrue(TEXT("a plain name"), AssetMountFolder::IsPlainFileLeaf(TEXT("truck.bin")));
	TestTrue(TEXT("a name with spaces"), AssetMountFolder::IsPlainFileLeaf(TEXT("Milk Truck.png")));
	TestFalse(TEXT("empty"), AssetMountFolder::IsPlainFileLeaf(FString()));
	TestFalse(TEXT("dot"), AssetMountFolder::IsPlainFileLeaf(TEXT(".")));
	TestFalse(TEXT("dot dot"), AssetMountFolder::IsPlainFileLeaf(TEXT("..")));
	TestFalse(TEXT("a parent hop"), AssetMountFolder::IsPlainFileLeaf(TEXT("../evil.bin")));
	TestFalse(TEXT("a subfolder"), AssetMountFolder::IsPlainFileLeaf(TEXT("textures/a.png")));
	TestFalse(TEXT("a backslash subfolder"), AssetMountFolder::IsPlainFileLeaf(TEXT("textures\\a.png")));
	TestFalse(TEXT("an absolute path"), AssetMountFolder::IsPlainFileLeaf(TEXT("C:\\Windows\\a.dll")));
	TestFalse(TEXT("a drive-relative path"), AssetMountFolder::IsPlainFileLeaf(TEXT("C:a.dll")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRenditionFolderPathTest, "TurboTwin.Assets.RenditionFolder.Path",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FRenditionFolderPathTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("one folder per format and version"),
		AssetMountFolder::MakeStageDir(TEXT("Cache/PakCache/42"), TEXT("gltf"), 7), FString(TEXT("Cache/PakCache/42/gltf/v7")));
	TestEqual(TEXT("the format is lowercased"),
		AssetMountFolder::MakeStageDir(TEXT("Cache/PakCache/42"), TEXT("USDZ"), 7), FString(TEXT("Cache/PakCache/42/usdz/v7")));
	TestNotEqual(TEXT("a new version gets a new folder"),
		AssetMountFolder::MakeStageDir(TEXT("C"), TEXT("gltf"), 7), AssetMountFolder::MakeStageDir(TEXT("C"), TEXT("gltf"), 8));
	return true;
}

#endif
