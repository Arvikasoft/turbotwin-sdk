// Copyright 2026 Arvikasoft.

using System.IO;
using UnrealBuildTool;

public class TurboTwinAssets : ModuleRules
{
	public TurboTwinAssets(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		// A plugin built outside a project against a monolithic target (RunUAT BuildPlugin, the
		// game target) gets no shared PCHs from UnrealBuildTool. The module then compiles
		// against its own PCH, which holds what the engine's shared PCH supplies elsewhere.
		if (!Target.bUseSharedPCHs)
		{
			PrivatePCHHeaderFile = "Private/TurboTwinAssetsPCH.h";
		}

		PublicDependencyModuleNames.AddRange(
			new string[]
			{
				"Core",
				"CoreUObject",
				"Engine",
				"PhysicsCore",
				"TurboTwinUSD", // UCookedUsdManifest, the cooked-pak contract
			}
		);

		PrivateDependencyModuleNames.AddRange(
			new string[]
			{
				"Slate",
				"SlateCore",
				"DeveloperSettings",
				"AssetRegistry",
			}
		);

		// USD plugin is optional - only link against it if installed in the engine
		bool bNativePlatform =
			Target.Platform == UnrealTargetPlatform.Win64 ||
			Target.Platform == UnrealTargetPlatform.Mac ||
			Target.Platform == UnrealTargetPlatform.Linux;

		string EngineDir = Path.GetFullPath(Target.RelativeEnginePath);
		string USDImporterDir = Path.Combine(EngineDir, "Plugins", "Importers", "USDImporter");
		bool bHasUSD = bNativePlatform && Directory.Exists(USDImporterDir);

		if (bHasUSD)
		{
			PublicDependencyModuleNames.AddRange(
				new string[]
				{
					"USDClasses",
					"USDStage",
					"UnrealUSDWrapper"
				}
			);
			PublicDefinitions.Add("WITH_USD_SUPPORT=1");
		}
		else
		{
			PublicDefinitions.Add("WITH_USD_SUPPORT=0");
		}
	}
}
