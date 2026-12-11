// Copyright 2026 Arvikasoft.

using UnrealBuildTool;

public class ToolsFramework : ModuleRules
{
    public ToolsFramework(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

        // A plugin built outside a project against a monolithic target (RunUAT BuildPlugin, the
        // game target) gets no shared PCHs from UnrealBuildTool. The module then compiles
        // against its own PCH, which holds what the engine's shared PCH supplies elsewhere.
        if (!Target.bUseSharedPCHs)
        {
            PrivatePCHHeaderFile = "Private/ToolsFrameworkPCH.h";
        }

        PublicDependencyModuleNames.AddRange(new string[] {
            "Core",
            "CoreUObject",
            "Engine",
            "Slate",
            "SlateCore",
            "InputCore",
            "RenderCore",
            "InteractiveToolsFramework",
            "ScriptableToolsFramework",
            "ModelingComponents", // For ULineSetComponent access in LineSetMaterialHelper
            "UMG",
        });

        // Editor-only modules needed for ToolsFrameworkSubsystem editor functions
        if (Target.bBuildEditor)
        {
            PublicDependencyModuleNames.AddRange(new string[] {
                "UnrealEd",
                "EditorFramework",
                "LevelEditor",
            });
        }
    }
}