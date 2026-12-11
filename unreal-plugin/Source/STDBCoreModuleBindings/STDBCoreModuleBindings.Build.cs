// Copyright 2026 Arvikasoft.

using UnrealBuildTool;

public class STDBCoreModuleBindings : ModuleRules
{
    public STDBCoreModuleBindings(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

        PublicDependencyModuleNames.AddRange(new string[] {
            "Core",
            "CoreUObject",
            "Engine",
            "SpacetimeDbSdk"
        });

        PrivateDependencyModuleNames.AddRange(new string[] {
        });
    }
}
