// Copyright 2026 Arvikasoft.

using UnrealBuildTool;

public class GeoreferencingHelper : ModuleRules
{
    public GeoreferencingHelper(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		// A plugin built outside a project against a monolithic target (RunUAT BuildPlugin, the
		// game target) gets no shared PCHs from UnrealBuildTool. The module then compiles
		// against its own PCH, which holds what the engine's shared PCH supplies elsewhere.
		if (!Target.bUseSharedPCHs)
		{
			PrivatePCHHeaderFile = "Private/GeoreferencingHelperPCH.h";
		}

		// This module is excluded from non-desktop platforms via PlatformAllowList in .uplugin.
		// All code here can safely assume GeoReferencing and native deps are available.

		// Compile Cesium support only when the project ACTUALLY enables CesiumForUnreal
		// (in the .uproject) AND the plugin is installed on disk. We deliberately do NOT
		// key off mere disk-presence: Cesium can be installed in the engine yet disabled
		// for this project, in which case linking CesiumRuntime would bake a hard import
		// to a DLL that never gets loaded -> module fails to load at editor startup.
		bool bCesiumPresent = Plugins.GetPlugin("CesiumForUnreal") != null;
		bool bCesiumEnabledInProject = false;
		if (Target.ProjectFile != null)
		{
			ProjectDescriptor Project = ProjectDescriptor.FromFile(Target.ProjectFile);
			if (Project.Plugins != null)
			{
				foreach (PluginReferenceDescriptor PluginRef in Project.Plugins)
				{
					if (PluginRef.Name == "CesiumForUnreal")
					{
						bCesiumEnabledInProject = PluginRef.bEnabled;
						break;
					}
				}
			}
		}
		bool IsCesiumInstalled = bCesiumPresent && bCesiumEnabledInProject;

		if (bCesiumPresent)
		{
            PublicDefinitions.Add("CESIUM_PRESENT=1");

			// Cesium's public headers reach nonstd/expected.hpp, which without C++
			// exceptions falls back to MSVC SEH and includes a bare <windows.h> (no
			// NOMINMAX). The min/max macros that leaks then break every later Unreal
			// header using std::numeric_limits<>::min(), e.g. SlateCore HittestGrid.h.
			// UBT enables exceptions for editor targets on its own, so this only ever
			// bit packaged builds. CesiumRuntime.Build.cs sets the same flag.
			bEnableExceptions = true;
        }
        else
        {
            PublicDefinitions.Add("CESIUM_PRESENT=0");
        }

        if (IsCesiumInstalled)
		{
			PublicDefinitions.Add("CESIUM_INSTALLED=1");
            PublicDependencyModuleNames.AddRange(
				new string[]
				{
					"Core",
					"HTTP",
					"CesiumRuntime",
					"GeoReferencing",
                    "GeometryFramework"
				}
			);
		}
		else
		{
			PublicDefinitions.Add("CESIUM_INSTALLED=0");
            PublicDependencyModuleNames.AddRange(
				new string[]
				{
					"Core",
					"HTTP",
                    "GeoReferencing",
                    "GeometryFramework"
				}
			);
		}

		PrivateDependencyModuleNames.AddRange(
			new string[]
			{
				"CoreUObject",
				"Engine",
				"Slate",
				"SlateCore",
				"Projects",
				"DeveloperSettings",
				"TurboTwinCommon"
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
