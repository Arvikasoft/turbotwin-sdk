// Copyright 2026 Arvikasoft.

using System.IO;
using UnrealBuildTool;

public class TurboTwinCommon : ModuleRules
{
	public TurboTwinCommon(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		// A plugin built outside a project against a monolithic target (RunUAT BuildPlugin, the
		// game target) gets no shared PCHs from UnrealBuildTool. The module then compiles
		// against its own PCH, which holds what the engine's shared PCH supplies elsewhere.
		if (!Target.bUseSharedPCHs)
		{
			PrivatePCHHeaderFile = "Private/TurboTwinCommonPCH.h";
		}

        PublicIncludePaths.AddRange(
			new string[] {
				// ... add public include paths required here ...
			}
			);
				
		
		PrivateIncludePaths.AddRange(
			new string[] {
				// ... add other private include paths required here ...
			}
			);
			
		
		PublicDependencyModuleNames.AddRange(
			new string[]
			{
				"Core",
				"HTTP",
				"DeveloperSettings",
				"InteractiveToolsFramework",
				"ScriptableToolsFramework",
				"ToolsFramework",
				"STDBCoreModuleBindings",
				"STDBTelemetryModuleBindings",
				"SlateCore" // Styles/TurboTwinIcons.h returns FSlateBrush
            }
			);
			
		
		PrivateDependencyModuleNames.AddRange(
			new string[]
			{
				"CoreUObject",
				"Engine",
				"Slate",
                "Json", 
				"JsonUtilities",
				"UMG"
				// ... add private dependencies that you statically link with here ...	
			}
			);
		
		
		DynamicallyLoadedModuleNames.AddRange(
			new string[]
			{
				// ... add any modules that your module loads dynamically here ...
			}
			);
	}
}
