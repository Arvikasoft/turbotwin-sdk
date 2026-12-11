// Copyright 2026 Arvikasoft.

// Which rendition a twin or project surface loads (asset test matrix, rule rows):
// UTurboTwinAssetMountSubsystem::ChooseStoreFormat for asset-module bindings and
// surfaces, UTwinVisualModelComponent::ResolveDiskBinding for legacy disk USD.

#include "System/AssetMountSubsystem.h"
#include "Components/TwinVisualModelComponent.h"
#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace RenditionChoiceTest
{
	/** An asset whose published renditions are exactly @p Formats. */
	TFunction<bool(const FString&)> Published(TArray<FString> Formats)
	{
		return [Formats = MoveTemp(Formats)](const FString& Format)
		{
			return Formats.ContainsByPredicate([&Format](const FString& F) { return F.Equals(Format, ESearchCase::IgnoreCase); });
		};
	}

	FString Choose(const TArray<FString>& Priority, const TFunction<bool(const FString&)>& IsUsable,
		bool bPointCloud = true, FString* OutUnloadableFormat = nullptr, bool bTileset = true)
	{
		return UTurboTwinAssetMountSubsystem::ChooseStoreFormat(Priority,
			[&IsUsable](const FString& Format) { return IsUsable(Format); }, bPointCloud, bTileset, OutUnloadableFormat);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRenditionChoiceStoreTest, "TurboTwin.Assets.RenditionChoice.Store",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FRenditionChoiceStoreTest::RunTest(const FString& Parameters)
{
	using namespace RenditionChoiceTest;
	const TArray<FString>& Default = UTurboTwinAssetMountSubsystem::GetDefaultFormatPriority();

	// The one C++ row for the compiled order. The webclient's CLIENT_DEFAULTS mirror of it
	// is pinned by webclient/src/components/Assets/renditionDefaults.test.mjs.
	TestTrue(TEXT("compiled default order"), Default == TArray<FString>{ TEXT("pak"), TEXT("3dtiles"), TEXT("glb"), TEXT("gltf"), TEXT("laz"), TEXT("usd"), TEXT("usda"), TEXT("usdc"), TEXT("usdz") });

	// Format priority: both pak and laz published -> pak.
	TestEqual(TEXT("pak beats laz"), Choose(Default, Published({ TEXT("laz"), TEXT("pak") })), FString(TEXT("pak")));
	TestEqual(TEXT("only laz -> laz"), Choose(Default, Published({ TEXT("laz") })), FString(TEXT("laz")));
	TestEqual(TEXT("las is a point cloud too"), Choose({ TEXT("las") }, Published({ TEXT("las") })), FString(TEXT("las")));

	// A rendition_preference row reverses the order for the unreal client: the same asset loads as laz.
	TestEqual(TEXT("preference row wins"), Choose({ TEXT("laz"), TEXT("pak") }, Published({ TEXT("pak"), TEXT("laz") })), FString(TEXT("laz")));
	// The list is an allowlist: a published format the row leaves out is never picked.
	TestEqual(TEXT("format outside the list"), Choose({ TEXT("laz") }, Published({ TEXT("pak") })), FString());

	// Unpublished rendition (no current_version_id -> not usable): skipped for the next entry.
	TestEqual(TEXT("unpublished pak skipped"), Choose(Default, Published({ TEXT("laz") })), FString(TEXT("laz")));
	TestEqual(TEXT("nothing published"), Choose(Default, Published({})), FString());

	// A tileset beats the point cloud it was tiled from, and a pak beats both.
	TestEqual(TEXT("3dtiles beats laz"), Choose(Default, Published({ TEXT("laz"), TEXT("3dtiles") })), FString(TEXT("3dtiles")));
	TestEqual(TEXT("pak beats 3dtiles"), Choose(Default, Published({ TEXT("3dtiles"), TEXT("pak") })), FString(TEXT("pak")));

	// No runtime loader from the store: icon is never chosen,
	// even when a priority row lists it first. The twin falls back to its default mesh.
	const TArray<FString> Everything = { TEXT("icon") };
	TestEqual(TEXT("unloadable formats only"), Choose(Everything, Published(Everything)), FString());

	// Case-insensitive on the priority entries (rows store lowercase, but don't depend on it).
	TestEqual(TEXT("PAK in the list"), Choose({ TEXT("PAK") }, Published({ TEXT("pak") })), FString(TEXT("PAK")));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRenditionChoicePointCloudPluginTest, "TurboTwin.Assets.RenditionChoice.NoLidarPlugin",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FRenditionChoicePointCloudPluginTest::RunTest(const FString& Parameters)
{
	using namespace RenditionChoiceTest;
	const TArray<FString>& Default = UTurboTwinAssetMountSubsystem::GetDefaultFormatPriority();

	TestTrue(TEXT("pak loads without the plugin"), UTurboTwinAssetMountSubsystem::CanLoadRendition(TEXT("pak"), false, false));
	TestFalse(TEXT("laz needs the plugin"), UTurboTwinAssetMountSubsystem::CanLoadRendition(TEXT("laz"), false, true));
	TestTrue(TEXT("laz with the plugin"), UTurboTwinAssetMountSubsystem::CanLoadRendition(TEXT("laz"), true, false));

	// Point cloud only, no LiDAR plugin: nothing loads, and the caller learns why.
	FString Missing;
	TestEqual(TEXT("laz only, no plugin"), Choose(Default, Published({ TEXT("laz") }), false, &Missing), FString());
	TestEqual(TEXT("names the point cloud"), Missing, FString(TEXT("laz")));

	// A pak is still found, and the point cloud is still named (it was skipped on the way).
	TestEqual(TEXT("pak after a skipped laz"), Choose({ TEXT("laz"), TEXT("pak") }, Published({ TEXT("laz"), TEXT("pak") }), false, &Missing), FString(TEXT("pak")));
	TestEqual(TEXT("skipped laz named"), Missing, FString(TEXT("laz")));

	// Not published: no reason to mention the plugin.
	TestEqual(TEXT("no point cloud published"), Choose(Default, Published({ TEXT("glb") }), false, &Missing), FString(TEXT("glb")));
	TestTrue(TEXT("nothing to name"), Missing.IsEmpty());

	// Any published format this build has no loader for is named, not only a point cloud.
	TestEqual(TEXT("icon listed first, pak loads"), Choose({ TEXT("icon"), TEXT("pak") }, Published({ TEXT("icon"), TEXT("pak") }), true, &Missing), FString(TEXT("pak")));
	TestEqual(TEXT("skipped icon named"), Missing, FString(TEXT("icon")));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRenditionChoiceNoCesiumTest, "TurboTwin.Assets.RenditionChoice.NoCesium",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FRenditionChoiceNoCesiumTest::RunTest(const FString& Parameters)
{
	using namespace RenditionChoiceTest;
	const TArray<FString>& Default = UTurboTwinAssetMountSubsystem::GetDefaultFormatPriority();

	TestFalse(TEXT("3dtiles needs Cesium"), UTurboTwinAssetMountSubsystem::CanLoadRendition(TEXT("3dtiles"), true, false));
	TestTrue(TEXT("3dtiles with Cesium"), UTurboTwinAssetMountSubsystem::CanLoadRendition(TEXT("3DTiles"), false, true));

	// A tiled point cloud in a project without Cesium falls back to its laz, and the tileset is named.
	FString Missing;
	TestEqual(TEXT("laz after a skipped 3dtiles"), Choose({ TEXT("3dtiles"), TEXT("laz") }, Published({ TEXT("3dtiles"), TEXT("laz") }), true, &Missing, false), FString(TEXT("laz")));
	TestEqual(TEXT("skipped 3dtiles named"), Missing, FString(TEXT("3dtiles")));

	// Tiles only, no Cesium: nothing loads.
	TestEqual(TEXT("3dtiles only, no Cesium"), Choose(Default, Published({ TEXT("3dtiles") }), true, &Missing, false), FString());
	TestEqual(TEXT("names the tileset"), Missing, FString(TEXT("3dtiles")));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRenditionChoiceFailedLoadTest, "TurboTwin.Assets.RenditionChoice.FailedLoad",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FRenditionChoiceFailedLoadTest::RunTest(const FString& Parameters)
{
	using namespace RenditionChoiceTest;
	const TArray<FString>& Default = UTurboTwinAssetMountSubsystem::GetDefaultFormatPriority();

	// A game instance subsystem must have a game instance outer (Within = GameInstance).
	UGameInstance* GI = NewObject<UGameInstance>(GEngine);
	UTurboTwinAssetMountSubsystem* Mount = NewObject<UTurboTwinAssetMountSubsystem>(GI);
	const int64 NoSuchAsset = -1001; // no rows, so its version reads 0 whether or not the editor is connected

	// HasLoadFailed's bookkeeping. HasUsableRendition's wiring is not under test: it needs asset rows.
	const TFunction<bool(const FString&)> IsPublished = Published({ TEXT("pak"), TEXT("3dtiles"), TEXT("laz") });
	const TFunction<bool(const FString&)> Usable = [&](const FString& Format)
	{
		return IsPublished(Format) && !Mount->HasLoadFailed(NoSuchAsset, Format);
	};

	TestEqual(TEXT("nothing failed: pak"), Choose(Default, Usable), FString(TEXT("pak")));

	Mount->NoteLoadFailed(NoSuchAsset, TEXT("pak"));
	TestEqual(TEXT("pak failed: 3dtiles next"), Choose(Default, Usable), FString(TEXT("3dtiles")));

	Mount->NoteLoadFailed(NoSuchAsset, TEXT("3dtiles"));
	TestEqual(TEXT("3dtiles failed: laz next"), Choose(Default, Usable), FString(TEXT("laz")));

	Mount->NoteLoadFailed(NoSuchAsset, TEXT("LAZ"));
	TestEqual(TEXT("laz failed too (case-insensitive): nothing left"), Choose(Default, Usable), FString());

	TestFalse(TEXT("another asset is not affected"), Mount->HasLoadFailed(NoSuchAsset - 1, TEXT("pak")));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRenditionChoiceDiskTest, "TurboTwin.Assets.RenditionChoice.DiskBinding",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FRenditionChoiceDiskTest::RunTest(const FString& Parameters)
{
	const TArray<FString>& Default = UTurboTwinAssetMountSubsystem::GetDefaultFormatPriority();
	FString Path;
	FString Format;

	// The legacy rows' shape: no extension -> usd, path unchanged (LoadUSDAsset adds ".usd").
	TestTrue(TEXT("extension-less path"), UTwinVisualModelComponent::ResolveDiskBinding(TEXT("Models/Truck"), Default, Path, Format));
	TestEqual(TEXT("path unchanged"), Path, FString(TEXT("Models/Truck")));
	TestEqual(TEXT("assumed usd"), Format, FString(TEXT("usd")));

	// An embedded usd-family extension wins and comes off the path.
	TestTrue(TEXT("embedded .usdz"), UTwinVisualModelComponent::ResolveDiskBinding(TEXT("Models/Truck.USDZ"), Default, Path, Format));
	TestEqual(TEXT("extension stripped"), Path, FString(TEXT("Models/Truck")));
	TestEqual(TEXT("format lowercase"), Format, FString(TEXT("usdz")));

	// No disk loader for anything else.
	TestFalse(TEXT("disk glb"), UTwinVisualModelComponent::ResolveDiskBinding(TEXT("Models/Truck.glb"), Default, Path, Format));
	TestFalse(TEXT("disk fbx"), UTwinVisualModelComponent::ResolveDiskBinding(TEXT("Models/Truck.fbx"), Default, Path, Format));

	// The priority list is an allowlist for disk too: a row without usd keeps disk USD out.
	TestFalse(TEXT("usd not in the list"), UTwinVisualModelComponent::ResolveDiskBinding(TEXT("Models/Truck"), { TEXT("pak"), TEXT("laz") }, Path, Format));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRenditionChoiceStoreUsdTest, "TurboTwin.Assets.RenditionChoice.StoreUsd",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FRenditionChoiceStoreUsdTest::RunTest(const FString& Parameters)
{
	using namespace RenditionChoiceTest;
	const TArray<FString>& Default = UTurboTwinAssetMountSubsystem::GetDefaultFormatPriority();
	const bool bUsd = UTurboTwinAssetMountSubsystem::IsUsdRuntimeAvailable();

	for (const TCHAR* Usd : { TEXT("usd"), TEXT("usda"), TEXT("usdc"), TEXT("USDZ") })
	{
		TestTrue(FString::Printf(TEXT("%s is the usd family"), Usd), UTurboTwinAssetMountSubsystem::IsUsdFormat(Usd));
		TestTrue(FString::Printf(TEXT("%s loads exactly when the build can open USD"), Usd),
			UTurboTwinAssetMountSubsystem::CanLoadRendition(Usd) == bUsd);
	}
	TestFalse(TEXT("glb is not usd"), UTurboTwinAssetMountSubsystem::IsUsdFormat(TEXT("glb")));

	FString Missing;
	if (bUsd)
	{
		// An upload stores its extension as the format, so the aliases in the list are what
		// make a .usdz or .usdc upload load.
		TestEqual(TEXT("store usd"), Choose(Default, Published({ TEXT("usd") })), FString(TEXT("usd")));
		TestEqual(TEXT("store usdz upload"), Choose(Default, Published({ TEXT("usdz") })), FString(TEXT("usdz")));
		TestEqual(TEXT("store usdc upload"), Choose(Default, Published({ TEXT("usdc") })), FString(TEXT("usdc")));
		TestEqual(TEXT("pak beats usdz"), Choose(Default, Published({ TEXT("usdz"), TEXT("pak") })), FString(TEXT("pak")));
		TestEqual(TEXT("usdz outside the list"), Choose({ TEXT("pak"), TEXT("usd") }, Published({ TEXT("usdz") })), FString());
	}
	else
	{
		// No USD in this build: nothing loads, and the caller learns why.
		TestEqual(TEXT("store usd only"), Choose(Default, Published({ TEXT("usd") }), true, &Missing), FString());
		TestEqual(TEXT("store usd named"), Missing, FString(TEXT("usd")));
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRenditionChoiceStoreGltfTest, "TurboTwin.Assets.RenditionChoice.StoreGltf",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FRenditionChoiceStoreGltfTest::RunTest(const FString& Parameters)
{
	using namespace RenditionChoiceTest;
	const TArray<FString>& Default = UTurboTwinAssetMountSubsystem::GetDefaultFormatPriority();

	// glb and gltf load from the store (runtime Interchange), with or without the LiDAR plugin.
	TestTrue(TEXT("glb without the plugin"), UTurboTwinAssetMountSubsystem::CanLoadRendition(TEXT("glb"), false, false));
	TestTrue(TEXT("gltf, any case"), UTurboTwinAssetMountSubsystem::CanLoadRendition(TEXT("GLTF"), false, false));

	// A row's order wins; the compiled default puts them after pak and 3dtiles.
	TestEqual(TEXT("glb listed first, glb loads"), Choose({ TEXT("glb"), TEXT("pak") }, Published({ TEXT("glb"), TEXT("pak") })), FString(TEXT("glb")));
	TestEqual(TEXT("pak listed first, pak loads"), Choose({ TEXT("pak"), TEXT("glb") }, Published({ TEXT("glb"), TEXT("pak") })), FString(TEXT("pak")));
	TestEqual(TEXT("gltf loads"), Choose({ TEXT("gltf") }, Published({ TEXT("gltf") })), FString(TEXT("gltf")));
	TestEqual(TEXT("glb past an unloadable icon"), Choose({ TEXT("icon"), TEXT("glb") }, Published({ TEXT("icon"), TEXT("glb") })), FString(TEXT("glb")));
	TestEqual(TEXT("glb in the default order"), Choose(Default, Published({ TEXT("glb") })), FString(TEXT("glb")));
	TestEqual(TEXT("pak beats glb by default"), Choose(Default, Published({ TEXT("glb"), TEXT("pak") })), FString(TEXT("pak")));
	TestEqual(TEXT("3dtiles beats glb by default"), Choose(Default, Published({ TEXT("glb"), TEXT("3dtiles") })), FString(TEXT("3dtiles")));
	TestEqual(TEXT("glb beats laz by default"), Choose(Default, Published({ TEXT("laz"), TEXT("glb") })), FString(TEXT("glb")));

	return true;
}

#endif
