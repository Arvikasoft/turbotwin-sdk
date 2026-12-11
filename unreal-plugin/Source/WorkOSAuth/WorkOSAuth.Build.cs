// Copyright 2026 Arvikasoft.

using UnrealBuildTool;

public class WorkOSAuth : ModuleRules
{
    public WorkOSAuth(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

        // A plugin built outside a project against a monolithic target (RunUAT BuildPlugin, the
        // game target) gets no shared PCHs from UnrealBuildTool. The module then compiles
        // against its own PCH, which holds what the engine's shared PCH supplies elsewhere.
        if (!Target.bUseSharedPCHs)
        {
            PrivatePCHHeaderFile = "Private/WorkOSAuthPCH.h";
        }

        PublicDependencyModuleNames.AddRange(new string[]
        {
            "Core",
            "CoreUObject",
            "Engine",
            "Json",
            "JsonUtilities",
            "HTTP",
            "Sockets",
            "TurboTwinCommon" // Shared TurboTwinConfig:: helpers for cmdline overrides
        });
    }
}
