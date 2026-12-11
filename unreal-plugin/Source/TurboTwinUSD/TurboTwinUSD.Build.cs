// Copyright 2026 Arvikasoft.

// WIRE CONTRACT: every cooked TurboTwin pak imports /Script/TurboTwinUSD.CookedUsdManifest. A
// packaged game resolves that import by its exact path; CoreRedirects do not apply there. Never
// rename this module, never move or rename UCookedUsdManifest or its three structs
// (FCookedUsdPrimEntry, FCookedSkeletalPrimEntry, FCookedDofEntry), and never add a dependency
// on another TurboTwin module. Pinned by TurboTwin.Assets.CookedManifestContract.

using UnrealBuildTool;

public class TurboTwinUSD : ModuleRules
{
	public TurboTwinUSD(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		// Engine modules only.
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine" });
	}
}
