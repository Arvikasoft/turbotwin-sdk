// Copyright 2026 Arvikasoft.

using UnrealBuildTool;

public class STDBTelemetryModuleBindings : ModuleRules
{
    public STDBTelemetryModuleBindings(ReadOnlyTargetRules Target) : base(Target)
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
