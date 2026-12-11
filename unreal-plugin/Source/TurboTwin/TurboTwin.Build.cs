// Copyright 2026 Arvikasoft.

using System;
using System.IO;
using UnrealBuildTool;
using UnrealBuildTool.Rules;

public class TurboTwin : ModuleRules
{
	public TurboTwin(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		// A plugin built outside a project against a monolithic target (RunUAT BuildPlugin, the
		// game target) gets no shared PCHs from UnrealBuildTool. The module then compiles
		// against its own PCH, which holds what the engine's shared PCH supplies elsewhere.
		if (!Target.bUseSharedPCHs)
		{
			PrivatePCHHeaderFile = "Private/TurboTwinPCH.h";
		}

		// Desktop/mobile platforms that support native plugins (GeoReferencing, PROJ, SpacetimeDB).
		// Cesium is NOT a dep of this module — it's handled (optionally) by GeoreferencingHelper.
		bool bNativePlatform =
			Target.Platform == UnrealTargetPlatform.Win64 ||
			Target.Platform == UnrealTargetPlatform.Mac ||
			Target.Platform == UnrealTargetPlatform.Linux ||
			Target.Platform == UnrealTargetPlatform.Android ||
			Target.Platform == UnrealTargetPlatform.IOS;

		PrivateIncludePaths.AddRange(
			new string[] {
				// ... add other private include paths required here ...
			}
			);

		// Core dependencies (all platforms)
		PublicDependencyModuleNames.AddRange(
			new string[]
			{
				"Core",
				"CoreUObject",
				"Engine",
				"InputCore",
				"EnhancedInput",
				"ApplicationCore",
				"UMG",
				"DeveloperSettings",
				"TurboTwinCommon",
				"TurboTwinAssets",
				"TurboTwinUSD",
				"TypedElementFramework",
				"TypedElementRuntime",
				"GeometryFramework",
				"GeometryScriptingCore",
            }
			);

		// Native-only dependencies (excluded from non-desktop platforms)
		if (bNativePlatform)
		{
			PublicDependencyModuleNames.AddRange(new string[] {
				"GeoReferencing",
				"GeoreferencingHelper",
				"STDBIntegration",
				"WorkOSAuth",
				"STDBCoreModuleBindings",
				"STDBTelemetryModuleBindings",
				"STDBMultiplayerModuleBindings",
				"STDBAssetModuleBindings",
				"STDBOrgModuleBindings",
				"SpacetimeDbSdk",
			});
			PublicDefinitions.Add("STDB_AVAILABLE=1");
			PublicDefinitions.Add("GEOREF_AVAILABLE=1");
		}
		else
		{
			PublicDefinitions.Add("STDB_AVAILABLE=0");
			PublicDefinitions.Add("GEOREF_AVAILABLE=0");
		}

		// Editor-only modules needed for ToolsFrameworkSubsystem editor functions
        if (Target.bBuildEditor)
        {
            PublicDependencyModuleNames.AddRange(new string[] {
                "UnrealEd",
                "EditorFramework",
                "WorkspaceMenuStructure",
            });
        }


		PrivateDependencyModuleNames.AddRange(
			new string[]
			{
				"Slate",
				"SlateCore",
				"Json",
				"JsonUtilities",
				"HTTP",
				// Loopback tileset proxy (System/TurboTwinTilesetProxy): its own listen socket.
				"Sockets",
				// Push-to-talk microphone capture (Voice/TurboTwinVoiceCaptureSubsystem).
				"AudioCapture",
				"AudioMixer",
                "ScriptableToolsFramework",
				"InteractiveToolsFramework",
                "ToolsFramework",
				"ModelingComponents",
				// Screenshot capture + PNG encoding (System/ThumbnailSubsystem.cpp, System/TurboTwinSavedViewsSubsystem.cpp).
				"ImageWrapper",
				"RHI",
				"RenderCore",
				// Pak loading (FTurboTwinPakLoader) — used by editor and packaged runtime.
				"PakFile",
				"AssetRegistry",
				// Runtime glb/gltf import (System/TurboTwinGltf.cpp): UInterchangeManager, the source
				// data and the generic pipelines. The glTF translator registers itself from the
				// Interchange plugin's InterchangeImport module, so it needs no link here.
				"InterchangeCore",
				"InterchangeEngine",
				"InterchangePipelines",
				// The glTF reader of the Interchange plugin: a runtime glb's rigid clips (TurboTwinGltf.cpp
				// ReadRigidClips), read straight from the file because Interchange imports no animation
				// at runtime.
				"GLTFCore",
				// One-off effects (Effects/TurboTwinEffectSubsystem): particles and the Perlin noise camera shake.
				"Niagara",
				"EngineCameras",
			}
            );


		DynamicallyLoadedModuleNames.AddRange(
			new string[]
			{
				// ... add any modules that your module loads dynamically here ...
			}
			);

		// Point clouds are opt-in per project, like TurboTwinEditor.Build.cs: linking the plugin's
		// module where the project has not enabled it for this target bakes a hard import to a DLL
		// that never gets loaded. Without it, clouds stay unloadable and laz is never picked.
		bool bLidarEnabledForTarget = false;
		if (Target.ProjectFile != null)
		{
			ProjectDescriptor Project = ProjectDescriptor.FromFile(Target.ProjectFile);
			if (Project.Plugins != null)
			{
				foreach (PluginReferenceDescriptor PluginRef in Project.Plugins)
				{
					if (PluginRef.Name == "LidarPointCloud")
					{
						bLidarEnabledForTarget = PluginRef.bEnabled && PluginRef.IsEnabledForTarget(Target.Type);
						break;
					}
				}
			}
		}

		if (bLidarEnabledForTarget && Plugins.GetPlugin("LidarPointCloud") != null)
		{
			PrivateDependencyModuleNames.Add("LidarPointCloudRuntime");
			PrivateDefinitions.Add("WITH_TURBOTWIN_POINT_CLOUD=1");
		}
		else
		{
			PrivateDefinitions.Add("WITH_TURBOTWIN_POINT_CLOUD=0");
		}
    }
}
