// Copyright 2026 Arvikasoft.

using System.IO;
using UnrealBuildTool;

public class TurboTwinEditor : ModuleRules
{
	public TurboTwinEditor(ReadOnlyTargetRules Target) : base(Target)
	{
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

        PrivateDependencyModuleNames.AddRange(new string[]
        {
            "TurboTwin", //include runtime module
            "TurboTwinAssets", // the asset actor, mesh caches and runtime USD loading
            "TurboTwinUSD", // UCookedUsdManifest, which the cook commandlet writes
            "STDBIntegration", //include SpacetimeDB integration for GetSTDBModels
            "STDBCoreModuleBindings", //include STDB bindings for FTTcDtdlInterfaceType
            "Core",
            "CoreUObject",
            "Engine",
            "Slate",
            "SlateCore",
            "UnrealEd",
            "DeveloperToolSettings", // UProjectPackagingSettings — the -TTCookTurboTwinImports never-cook lift
            "LevelEditor",
            "Blutility",
            "UMG",
            "UMGEditor",
            "ToolMenus",
            "InputCore",
            "EditorFramework",
            "EditorInteractiveToolsFramework",
            "InteractiveToolsFramework",
			"WorkspaceMenuStructure",
            "ToolsFrameworkEditor",
            "ToolsFramework",
            "Json",
            "JsonUtilities",
            "HTTP",               // FHttpModule/IHttpRequest — Import/TurboTwinAssetImportSubsystem's
                                   // rendition download (header resolves via the shared PCH either way,
                                   // but Http.lib must be declared here or the link fails).
            "MeshDescription",
            "StaticMeshDescription",
            "AssetRegistry",
            "AssetTools",
            "ContentBrowser",
            "EditorScriptingUtilities",
            "PakFile",
            "PakFileUtilities", // ExecuteUnrealPak: in-process IoStore container creation
                                // so the call inherits this editor process's
                                // registered virtual mounts (/USDToNaniteImports/)
                                // and loaded plugins, which UnrealPak.exe lacks.
            "RenderCore",
            "Projects",
            "DirectoryWatcher",
            "WorkOSAuth",              // editor-time login (UWorkOSAuthSubsystem)
            "STDBAssetModuleBindings", // UTTaDbConnection in asset-module delegates
            "TurboTwinCommon",         // TurboTwinConfig::GetOrganizationName/GetProjectName
            "EditorSubsystem",         // UEditorSubsystem base
            "SpacetimeDbSdk",          // FSpacetimeDBIdentity + UDbConnectionBase::TryGetIdentity linkage (transitive via STDBIntegration is not enough)
            "PropertyEditor",          // FPropertyEditorModule::CreateDetailView — Import tab's settings details view (Task 3)
            "DeveloperSettings",       // UDeveloperSettings base — UTurboTwinImportSettings (precedent: TurboTwin.Build.cs:40)
            "InterchangeCore",         // UInterchangeSourceData (InterchangeManager.h's transitive dependency)
            "InterchangeEngine",       // UInterchangeManager / FImportAssetParameters — GLB import
            "InterchangePipelines",    // UInterchangeGenericAssetsPipeline/MeshPipeline/MaterialPipeline
            "InterchangeFactoryNodes", // UInterchangeAnimSequenceFactoryNode — UTurboTwinGlbImportPipeline
        });

        // USD plugin is optional — only link if installed in the engine
        string EngineDir = Path.GetFullPath(Target.RelativeEnginePath);
        string USDImporterDir = Path.Combine(EngineDir, "Plugins", "Importers", "USDImporter");
        bool bHasUSD = Directory.Exists(USDImporterDir);

        if (bHasUSD)
        {
            PrivateDependencyModuleNames.AddRange(new string[]
            {
                "USDClasses",
                "USDStage",
                "USDStageImporter",
                "UnrealUSDWrapper",
                "USDUtilities", // USDValueConversion.h: pxr-free write of the prim kind (UnrealToUsd::ConvertValue)
            });
            PublicDefinitions.Add("WITH_USD_EDITOR_SUPPORT=1");
        }
        else
        {
            PublicDefinitions.Add("WITH_USD_EDITOR_SUPPORT=0");
        }

        // Point cloud import is opt-in per project, like Cesium in GeoreferencingHelper.Build.cs:
        // linking the plugin's module in a project that has not enabled it bakes a hard import to
        // a DLL that never gets loaded. Without it, laz/las renditions stop at Downloaded.
        bool bLidarEnabledInProject = false;
        if (Target.ProjectFile != null)
        {
            ProjectDescriptor Project = ProjectDescriptor.FromFile(Target.ProjectFile);
            if (Project.Plugins != null)
            {
                foreach (PluginReferenceDescriptor PluginRef in Project.Plugins)
                {
                    if (PluginRef.Name == "LidarPointCloud")
                    {
                        bLidarEnabledInProject = PluginRef.bEnabled;
                        break;
                    }
                }
            }
        }

        if (bLidarEnabledInProject && Plugins.GetPlugin("LidarPointCloud") != null)
        {
            PrivateDependencyModuleNames.Add("LidarPointCloudRuntime");
            PrivateDefinitions.Add("WITH_TURBOTWIN_POINT_CLOUD_IMPORT=1");
        }
        else
        {
            PrivateDefinitions.Add("WITH_TURBOTWIN_POINT_CLOUD_IMPORT=0");
        }
    }
}
