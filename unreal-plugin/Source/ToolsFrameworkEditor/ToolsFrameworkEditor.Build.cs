// Copyright 2026 Arvikasoft.

using UnrealBuildTool;

public class ToolsFrameworkEditor : ModuleRules
{
	public ToolsFrameworkEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] {
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"UnrealEd",
			"EditorFramework",
			"LevelEditor",
			"Slate",
			"SlateCore",
			"InteractiveToolsFramework",
			"ScriptableToolsFramework",
			"ToolsFramework", // Dependency on the runtime module
            "UMG",
        });

		PrivateDependencyModuleNames.AddRange(new string[] {
			"Projects",
		});
	}
}
