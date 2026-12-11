// Copyright 2026 Arvikasoft.

using System.IO;
using UnrealBuildTool;

public class STDBIntegration : ModuleRules
{
	public STDBIntegration(ReadOnlyTargetRules Target) : base(Target)
	{
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

        // A plugin built outside a project against a monolithic target (RunUAT BuildPlugin, the
        // game target) gets no shared PCHs from UnrealBuildTool. The module then compiles
        // against its own PCH, which holds what the engine's shared PCH supplies elsewhere.
        if (!Target.bUseSharedPCHs)
        {
            PrivatePCHHeaderFile = "Private/STDBIntegrationPCH.h";
        }

        // Disable Unity Build to avoid delegate type conflicts between Core and Telemetry bindings
        bUseUnity = false;

        PublicDependencyModuleNames.AddRange(new string[]
        {
            "Core",
            "CoreUObject",
            "Engine",
            "Json",
            "HTTP",
            "Projects",
            "SpacetimeDbSdk",
            "STDBCoreModuleBindings", // Generated SpacetimeDB bindings
            "STDBTelemetryModuleBindings", // Generated SpacetimeDB Telemetry bindings
            "STDBOrgModuleBindings", // Generated SpacetimeDB Org bindings
            "STDBMultiplayerModuleBindings", // Generated SpacetimeDB Multiplayer bindings
            "STDBAssetModuleBindings", // Generated SpacetimeDB Asset bindings
            "TurboTwinCommon", //Common functionality
            "UMG",
            "WorkOSAuth" // OAuth 2.0 authentication module
        });

        PrivateDependencyModuleNames.AddRange(new string[]
        {
            // UCoordinateConversionLibrary: engine <-> WGS84 for the geodetic
            // camera pose written to avatar_state.
            "GeoreferencingHelper"
        });
    }
}
