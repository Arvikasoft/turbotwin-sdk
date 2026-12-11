// Copyright 2026 Arvikasoft.

#include "TurboTwinEditor.h"
#include "CookedMeshCache.h"
#include "Misc/CommandLine.h"
#include "Misc/EngineVersionComparison.h"
#include "Settings/ProjectPackagingSettings.h"
#include "LevelEditor.h"
#include "EditorUtilitySubsystem.h"
#include "EditorUtilityWidgetBlueprint.h"
#include "ToolMenus.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "Editor/UnrealEdEngine.h"
#include "UnrealEdGlobals.h"
#include "Editor.h"
#include "Engine/Selection.h"
#include "EditorModeManager.h"
#include "ToolsFrameworkSubsystem.h"
#include "TurboTwinToolEdMode.h"
#include "WorkspaceMenuStructure.h"
#include "WorkspaceMenuStructureModule.h"
#include "Widgets/Docking/SDockTab.h"
#include "Styling/AppStyle.h"

// Runtime module includes
#include "Events/TurboTwinEditorEvents.h"
#include "TwinActor.h"
#include "TurboTwinEditorPakLoader.h"
#include "TurboTwinPakLoader.h"
#include "Export/PakExportLauncher.h"
#include "Export/PakPublishLauncher.h"
#include "Cook/TurboTwinCookRoots.h"
#include "ProjectSettings/TurboTwinSettings.h"
#include "ContentBrowserModule.h"
#include "IContentBrowserSingleton.h"
#include "Engine/World.h"
#include "Slate/STurboTwinSqlWidget.h"
#include "Styling/SlateIconFinder.h"

// Virtual content mount + AssetRegistry rescan for USDToNanite imports.
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Misc/CoreDelegates.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"

#include "Containers/Ticker.h"

// Slate widgets for editor content
#include "Slate/SAllDesignTimeWidget.h"
// Slate includes for auth tab placeholder
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"
#include "TurboTwinSubsystem.h"
#include "Widgets/SEditorAuthPanel.h"
#include "Widgets/SAssetListWidget.h"
#include "Widgets/SLevelListWidget.h"
#include "Widgets/Layout/SExpandableArea.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SImportConfigPanel.h"

#define LOCTEXT_NAMESPACE "FTurboTwinEditorModule"

const FName FTurboTwinEditorModule::TurboTwinEditorTabName(TEXT("TurboTwinEditorTab"));

// Flip at module startup so cooked (unversioned) pak content can be loaded
// in editor sessions. Declared extern because they live in CoreUObject.
extern COREUOBJECT_API int32 GAllowUnversionedContentInEditor;
extern COREUOBJECT_API int32 GAllowCookedDataInEditorBuilds;

// Content Browser "Export level to pak" extender. File-static rather than a module member so
// the public module header stays untouched; removed by handle in ShutdownModule.
static FDelegateHandle GLevelPakAssetMenuExtenderHandle;

static TSharedRef<FExtender> ExtendAssetMenuWithLevelPakExport(const TArray<FAssetData>& SelectedAssets)
{
    TSharedRef<FExtender> Extender = MakeShared<FExtender>();
    if (SelectedAssets.Num() == 1 && SelectedAssets[0].AssetClassPath == UWorld::StaticClass()->GetClassPathName())
    {
        const FString PackagePath = SelectedAssets[0].PackageName.ToString();
        Extender->AddMenuExtension("GetAssetActions", EExtensionHook::After, nullptr,
            FMenuExtensionDelegate::CreateLambda([PackagePath](FMenuBuilder& MenuBuilder)
            {
                // Own section with a "TurboTwin" heading, like the Content Browser's
                // COMMON / EXPLORE groups, instead of loose entries at the top.
                MenuBuilder.BeginSection("TurboTwinLevelPak", LOCTEXT("TurboTwinLevelPakSection", "TurboTwin"));
                MenuBuilder.AddMenuEntry(
                    LOCTEXT("ExportLevelToPakContext", "Export level to pak"),
                    LOCTEXT("ExportLevelToPakContext_ToolTip", "Cook this level into a level pak under {ProjectDir}/TurboTwin/Paks/Levels/, holding only what the packaged base build does not already ship. Package the project first."),
                    FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Convert"),
                    FUIAction(FExecuteAction::CreateLambda([PackagePath]() { FTurboTwinPakExportLauncher::LaunchForMap(PackagePath); }))
                );
                // Publish is offered only once an export of this map exists on disk.
                const FString MapStem = FPackageName::GetShortName(PackagePath);
                const FString LevelPak = FPaths::Combine(GetDefault<UTurboTwinSettings>()->GetPakDirectory(), TEXT("Levels"), MapStem + TEXT(".pak"));
                if (FPaths::FileExists(LevelPak))
                {
                    FTurboTwinPakPublishLauncher::AddLevelPublishEntries(MenuBuilder, MapStem, /*bCanPublish=*/true);
                }
                MenuBuilder.EndSection();
            }));
    }
    return Extender;
}

void FTurboTwinEditorModule::StartupModule()
{
    UE_LOG(LogTemp, Log, TEXT("TurboTwin editor module started successfully!"));

    // Ship the engine content runtime loaders name only by path (glTF parent materials).
    TurboTwinCookRoots::Register();

    // Evict the cooked-manifest cache on every PIE start. UCookedMeshCache is an ENGINE
    // subsystem: its manifest data outlives PIE sessions, so after a pak re-export the next
    // Play served the previous session's cached manifest (stale materials/meshes) until the
    // editor was restarted. Eviction is cheap — the next load re-reads from disk.
    BeginPIECacheEvictHandle = FEditorDelegates::BeginPIE.AddLambda([](bool /*bIsSimulating*/)
    {
        if (GEngine)
        {
            if (UCookedMeshCache* MeshCache = GEngine->GetEngineSubsystem<UCookedMeshCache>())
            {
                MeshCache->EvictAll();
            }
        }
    });

    // Pak-export cook subprocess support: -TTCookTurboTwinImports (passed by
    // UTurboTwinPakExportCommandlet's RunBatchedCook) lifts the project's
    // +DirectoriesToNeverCook=(Path="/Game/TurboTwinImports") guard for THIS cook only, so
    // the export's -Package= targets inside that folder actually cook. Done here by editing
    // the CDO array with a PARSED path comparison — the previous `-ini:` targeted-removal
    // required byte-matching the ini entry's raw text, and its inner quotes did not survive
    // the subprocess command line (the cook then silently skipped every target).
    if (IsRunningCommandlet() && FParse::Param(FCommandLine::Get(), TEXT("TTCookTurboTwinImports")))
    {
        UProjectPackagingSettings* Packaging = GetMutableDefault<UProjectPackagingSettings>();
        const int32 Removed = Packaging->DirectoriesToNeverCook.RemoveAll(
            [](const FDirectoryPath& Dir)
            {
                return Dir.Path.Equals(TEXT("/Game/TurboTwinImports"), ESearchCase::IgnoreCase);
            });
        UE_LOG(LogTemp, Display,
            TEXT("[TurboTwinEditor] -TTCookTurboTwinImports: removed %d DirectoriesToNeverCook entr%s for /Game/TurboTwinImports."),
            Removed, Removed == 1 ? TEXT("y") : TEXT("ies"));
    }

    // Register the /USDToNaniteImports/ virtual content root. The target
    // directory differs by context:
    //
    //   Cook commandlet (IsRunningCommandlet): point at
    //     <ProjectIntermediate>/USDToNaniteImports/Content/ where Phase 1
    //     imports live.
    //
    //   Running editor / PIE: point at <Project>/Intermediate/USDToNaniteImports/
    //     where FTurboTwinEditorPakLoader's UnrealPak -Extract step lays out
    //     pak contents on disk. The on-disk extract is the editor's reliable
    //     read path; the per-pak sub-mounts the runtime loader sets up are
    //     present too (and longer-prefix-win for FPackageName), but the pak
    //     overlay's read interception is unreliable in editor builds, so the
    //     extract fallback carries the load. Extracts live under Intermediate
    //     (not Content) so the AssetRegistry's initial scan of <Project>/Content/
    //     — which runs BEFORE GAllowUnversionedContentInEditor is flipped below
    //     — doesn't see cooked unversioned packages and flag them unloadable.
    //
    // Without this broader mount in the running editor, FAssetRegistry can't
    // resolve /USDToNaniteImports/Models/ at all and FStreamableManager
    // returns invalid handles ("Manifest async load returned no data").
    {
        const FString ImportContentRoot = IsRunningCommandlet()
            ? FPaths::ProjectIntermediateDir() / TEXT("USDToNaniteImports/Content/")
            : FPaths::ProjectIntermediateDir() / TEXT("USDToNaniteImports/");
        IFileManager::Get().MakeDirectory(*ImportContentRoot, /*Tree=*/true);

        // Quarantine the extract tree SYNCHRONOUSLY, BEFORE the mount is
        // registered: registering exposes the whole tree to the AssetRegistry's
        // background gatherer immediately, and the async quarantine inside
        // MountAllPaks runs far too late for files left by earlier sessions.
        // The gatherer reading stale unversioned packages garbage-allocated
        // ~2-4 GB per file and OOM-crashed the editor AT STARTUP (once with
        // ~85 GB committed by frame 0). Bounded summary probes over a few dozen
        // files — sub-second, and a no-op once the tree is clean.
        if (!IsRunningCommandlet())
        {
            const int32 StartupQuarantined = FTurboTwinPakLoader::QuarantineUnreadablePackages(
                { ImportContentRoot, FPaths::ProjectIntermediateDir() / TEXT("Game") });
            if (StartupQuarantined > 0)
            {
                UE_LOG(LogTemp, Warning,
                    TEXT("[TurboTwinEditor] Startup sweep quarantined %d unreadable extracted package(s) before mount registration."),
                    StartupQuarantined);
            }
        }

        FPackageName::RegisterMountPoint(TEXT("/USDToNaniteImports/"), ImportContentRoot);

        // One-time migration to the Intermediate/ extract layout. Marked
        // complete by a sentinel file so it runs exactly once per project,
        // independent of whether the legacy Content/ dir still exists (it may
        // have been hand-deleted earlier). On first run:
        //   - Remove leftover extracts under <Project>/Content/USDToNaniteImports/Models/
        //     (poisons AssetRegistry's default Content scan before this module
        //      can flip GAllowUnversionedContentInEditor).
        //   - Wipe per-pak extract markers under Intermediate/TurboTwinPakStamps/
        //     so the next MountAllPaks re-extracts into the new location
        //     (markers don't record destination path, so a layout flip leaves
        //      them lying about whether the on-disk extract exists).
        if (!IsRunningCommandlet())
        {
            const FString MigrationSentinel = FPaths::ProjectIntermediateDir() / TEXT("TurboTwinPakStamps/.extract-location-v2");
            if (!FPaths::FileExists(MigrationSentinel))
            {
                IFileManager& FileMgr = IFileManager::Get();

                const FString LegacyExtractRoot = FPaths::ProjectContentDir() / TEXT("USDToNaniteImports/Models");
                if (FPaths::DirectoryExists(LegacyExtractRoot))
                {
                    if (FileMgr.DeleteDirectory(*LegacyExtractRoot, /*RequireExists=*/false, /*Tree=*/true))
                    {
                        UE_LOG(LogTemp, Display,
                            TEXT("[TurboTwinEditor] Removed legacy extract dir %s (migrated to Intermediate)"),
                            *LegacyExtractRoot);
                    }
                    else
                    {
                        UE_LOG(LogTemp, Warning,
                            TEXT("[TurboTwinEditor] Could not remove legacy extract dir %s — delete it manually to silence AssetRegistry warnings"),
                            *LegacyExtractRoot);
                    }
                }

                const FString MarkerDir = FPaths::ProjectIntermediateDir() / TEXT("TurboTwinPakStamps");
                if (FPaths::DirectoryExists(MarkerDir))
                {
                    TArray<FString> MarkerFiles;
                    FileMgr.FindFiles(MarkerFiles, *(MarkerDir / TEXT("*.stamp")), /*Files=*/true, /*Directories=*/false);
                    int32 MarkersDeleted = 0;
                    for (const FString& Marker : MarkerFiles)
                    {
                        if (FileMgr.Delete(*(MarkerDir / Marker)))
                        {
                            ++MarkersDeleted;
                        }
                    }
                    if (MarkersDeleted > 0)
                    {
                        UE_LOG(LogTemp, Display,
                            TEXT("[TurboTwinEditor] Invalidated %d extract marker(s); next pak load will re-extract into %s"),
                            MarkersDeleted, *ImportContentRoot);
                    }
                }

                FileMgr.MakeDirectory(*FPaths::GetPath(MigrationSentinel), /*Tree=*/true);
                FFileHelper::SaveStringToFile(FString(), *MigrationSentinel);
            }
        }

        // AssetRegistry isn't ready in StartupModule. Defer the rescan so the
        // running editor / cook subprocess can discover packages under the
        // new mount.
#if UE_VERSION_OLDER_THAN(5, 8, 0)
        FSimpleMulticastDelegate& PostEngineInitDelegate = FCoreDelegates::OnPostEngineInit;
#else
        FSimpleMulticastDelegate& PostEngineInitDelegate = FCoreDelegates::GetOnPostEngineInit();
#endif
        PostEngineInitForUSDImportsHandle = PostEngineInitDelegate.AddLambda([]()
        {
            if (FModuleManager::Get().IsModuleLoaded(TEXT("AssetRegistry")))
            {
                FAssetRegistryModule& AssetRegistryModule =
                    FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry"));
                // false: forced re-reads of unchanged old unversioned packages
                // garbage-alloc multi-GB per file (see
                // FTurboTwinPakLoader::RescanAssetRegistry).
                AssetRegistryModule.Get().ScanPathsSynchronous(
                    { TEXT("/USDToNaniteImports") }, /*bForceRescanExistingAssets=*/false);
            }
        });
    }

    // Two flags needed to load cooked pak content in editor (FPakPlatformFile is
    // chained below by FTurboTwinPakLoader::EnsurePakPlatformFileInitialized,
    // so -UsePaks on the command line is no longer required):
    //   GAllowUnversionedContentInEditor — accepts unversioned cooked packages
    //   GAllowCookedDataInEditorBuilds — gates the async-loader + linker paths
    //     that actually deserialize cooked exports. Without this, even when the
    //     file is visible, LoadObject fails.
    GAllowUnversionedContentInEditor = 1;
    GAllowCookedDataInEditorBuilds = 1;

    // In editor we still need the pre-PIE bulk mount: it runs the per-pak
    // UnrealPak -Extract step that lays the cooked uassets onto disk under
    // Intermediate/USDToNaniteImports/Models/<stem>/<stem>/. The on-demand runtime
    // (UTurboTwinPakRuntime) on its own would register per-pak UFS roots that
    // shadow the broader /USDToNaniteImports/ mount and route LoadObject
    // through the editor pak overlay — which fails with "summary invalid"
    // assertions because the editor pak reader doesn't handle cooked
    // packages reliably. Running MountAllPaks early keeps the extract fallback
    // in place; the runtime then short-circuits on already-mounted paks for
    // its refcount bookkeeping. Packaged builds never run this lambda
    // (editor-only module), so the runtime drives pak mounts on its own there.
    //
    // FCoreDelegates::MountPak is not bound at engine-init time in the editor
    // unless -UsePaks is on the command line. A source-engine editor happened to
    // bind it anyway by auto-mounting {Project}/Content/Paks at startup, but an
    // installed (Rocket) engine editor does neither: the delegate stays unbound
    // forever and every FTurboTwinPakLoader mount fails with "MountPak delegate
    // not bound". Rather than poll for a binding that may never appear, we force
    // the pak platform file up via FTurboTwinPakLoader::EnsurePakPlatformFileInitialized
    // (the same helper MountSinglePak calls, so the runtime per-twin and on-demand
    // mount paths are protected too) and then run the bulk mount. The ticker just
    // defers this off the StartupModule call stack to the first frame; if the
    // force-init somehow fails it keeps retrying.
    FTSTicker::GetCoreTicker().AddTicker(TEXT("TurboTwinEditorPakLoaderInit"), 0.5f,
        [](float /*DeltaTime*/) -> bool
        {
            if (!FTurboTwinPakLoader::EnsurePakPlatformFileInitialized())
            {
                return true; // keep retrying until MountPak is bound
            }
            FTurboTwinEditorPakLoader::MountAllPaks();
            FTurboTwinEditorPakLoader::StartWatching();
            return false; // one-shot
        });

    // Register UTurboTwinToolEdMode and set as default
    FLevelEditorModule& LevelEditorModule = FModuleManager::LoadModuleChecked<FLevelEditorModule>("LevelEditor");
    LevelEditorModule.OnLevelEditorCreated().AddLambda([](TSharedPtr<ILevelEditor> LevelEditor)
        {
            // Set TurboTwinToolEdMode as the default mode
            GLevelEditorModeTools().SetDefaultMode(UTurboTwinToolEdMode::EM_TurboTwinToolMode);
            UE_LOG(LogTemp, Warning, TEXT("[TurboTwin] Set TurboTwinToolEdMode as default mode"));
        });

    // Create menu extender
    MenuExtender = MakeShareable(new FExtender);
    MenuExtender->AddMenuBarExtension(
        "Help",
        EExtensionHook::After,
        nullptr,
        FMenuBarExtensionDelegate::CreateRaw(this, &FTurboTwinEditorModule::AddMenuExtension)
    );

    // Get LevelEditor module and add the menu extender
    LevelEditorModule.GetMenuExtensibilityManager()->AddExtender(MenuExtender);

    // Content Browser context action on a single selected level: "Export level to pak".
    {
        FContentBrowserMenuExtender_SelectedAssets LevelPakExtender =
            FContentBrowserMenuExtender_SelectedAssets::CreateStatic(&ExtendAssetMenuWithLevelPakExport);
        GLevelPakAssetMenuExtenderHandle = LevelPakExtender.GetHandle();
        FModuleManager::LoadModuleChecked<FContentBrowserModule>(TEXT("ContentBrowser"))
            .GetAllAssetViewContextMenuExtenders().Add(LevelPakExtender);
    }

    // Register the TurboTwin editor tab
    FGlobalTabmanager::Get()->RegisterNomadTabSpawner(TurboTwinEditorTabName,
        FOnSpawnTab::CreateRaw(this, &FTurboTwinEditorModule::SpawnTurboTwinEditorTab))
        .SetDisplayName(LOCTEXT("TurboTwinEditorTabTitle", "TurboTwin Editor"))
        .SetTooltipText(LOCTEXT("TurboTwinEditorTabTooltip", "Open the TurboTwin Editor panel"))
        .SetGroup(WorkspaceMenu::GetMenuStructure().GetDeveloperToolsMiscCategory())
        .SetIcon(FSlateIcon(FAppStyle::GetAppStyleSetName(), "LevelEditor.Tabs.Viewports"));

    // Bind to actor selection changed event
    LevelEditorModule.OnActorSelectionChanged().AddRaw(this, &FTurboTwinEditorModule::OnActorSelectionChanged);

    // Bind to runtime calling event to select an actor in editor
    UTurboTwinEditorEvents::OnSelectActorInEditor.AddRaw(this, &FTurboTwinEditorModule::OnSelectActorInEditorHandler);
    UTurboTwinEditorEvents::OnSetActorLabelInEditor.AddRaw(this, &FTurboTwinEditorModule::OnSetActorLabelInEditorHandler);
}

void FTurboTwinEditorModule::ShutdownModule()
{
    TurboTwinCookRoots::Unregister();

    if (BeginPIECacheEvictHandle.IsValid())
    {
        FEditorDelegates::BeginPIE.Remove(BeginPIECacheEvictHandle);
        BeginPIECacheEvictHandle.Reset();
    }
    if (PostEngineInitForUSDImportsHandle.IsValid())
    {
#if UE_VERSION_OLDER_THAN(5, 8, 0)
        FCoreDelegates::OnPostEngineInit.Remove(PostEngineInitForUSDImportsHandle);
#else
        FCoreDelegates::GetOnPostEngineInit().Remove(PostEngineInitForUSDImportsHandle);
#endif
        PostEngineInitForUSDImportsHandle.Reset();
    }

    FTurboTwinEditorPakLoader::StopWatching();

    if (GLevelPakAssetMenuExtenderHandle.IsValid())
    {
        if (FContentBrowserModule* ContentBrowserModule = FModuleManager::GetModulePtr<FContentBrowserModule>(TEXT("ContentBrowser")))
        {
            ContentBrowserModule->GetAllAssetViewContextMenuExtenders().RemoveAll(
                [](const FContentBrowserMenuExtender_SelectedAssets& Delegate)
                {
                    return Delegate.GetHandle() == GLevelPakAssetMenuExtenderHandle;
                });
        }
        GLevelPakAssetMenuExtenderHandle.Reset();
    }

    // Unregister the TurboTwin editor tab
    FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(TurboTwinEditorTabName);

    // Remove the menu extender
    if (MenuExtender.IsValid())
    {
        FLevelEditorModule* LevelEditorModule = FModuleManager::GetModulePtr<FLevelEditorModule>("LevelEditor");
        if (LevelEditorModule)
        {
            LevelEditorModule->GetMenuExtensibilityManager()->RemoveExtender(MenuExtender);
            LevelEditorModule->OnActorSelectionChanged().RemoveAll(this);
        }
    }

    // Unbind from runtime event dispatcher
    UTurboTwinEditorEvents::OnSelectActorInEditor.RemoveAll(this);

    // Clear widget references
    EditorContainerWidget.Reset();

    UE_LOG(LogTemp, Log, TEXT("TurboTwin editor module shutdown."));
}

void FTurboTwinEditorModule::AddMenuExtension(FMenuBarBuilder& MenuBarBuilder)
{
    MenuBarBuilder.AddPullDownMenu(
        LOCTEXT("TurboTwinMenu", "TurboTwin"),
        LOCTEXT("TurboTwinMenu_ToolTip", "Open the TurboTwin menu"),
        FNewMenuDelegate::CreateRaw(this, &FTurboTwinEditorModule::PopulateMenu),
        "TurboTwinMenu"
    );
}

void FTurboTwinEditorModule::PopulateMenu(FMenuBuilder& MenuBuilder)
{
    MenuBuilder.BeginSection("TurboTwinSection", LOCTEXT("TurboTwinSection", "TurboTwin"));
    {
        MenuBuilder.AddMenuEntry(
            LOCTEXT("OpenTurboTwinEditor", "Open TurboTwin Editor"),
            LOCTEXT("OpenTurboTwinEditor_ToolTip", "Opens the TurboTwin Editor Utility Widget"),
            FSlateIcon(),
            FUIAction(FExecuteAction::CreateRaw(this, &FTurboTwinEditorModule::OnRunDesignTimeEditing))
        );

        MenuBuilder.AddMenuEntry(
            LOCTEXT("SqlCacheQuery", "SQL Cache Query"),
            LOCTEXT("SqlCacheQuery_ToolTip", "Open a window to run read-only mini-SQL queries against the SpacetimeDB client cache (subscribed rows), with an auto-generated paginated results grid."),
            FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Search"),
            FUIAction(FExecuteAction::CreateLambda([]() { STurboTwinSqlWidget::ShowDialog(); }))
        );
    }
    MenuBuilder.EndSection();
}

void FTurboTwinEditorModule::OnRunDesignTimeEditing()
{
    // Invoke the TurboTwin editor tab (spawns if not open, focuses if open)
    FGlobalTabmanager::Get()->TryInvokeTab(TurboTwinEditorTabName);
}

TSharedRef<SDockTab> FTurboTwinEditorModule::SpawnTurboTwinEditorTab(const FSpawnTabArgs& SpawnTabArgs)
{
    // Create the editor content
    TSharedRef<SAllDesignTimeWidget> EditorContent = CreateEditorContent();
    EditorContainerWidget = EditorContent;

    return SNew(SDockTab)
        .TabRole(ETabRole::NomadTab)
        [
            EditorContent
        ];
}

TSharedRef<SAllDesignTimeWidget> FTurboTwinEditorModule::CreateEditorContent()
{
    // Auth tab: editor-time login + asset-module connection (no PIE required).
    TSharedRef<SWidget> AuthWidget = SNew(SEditorAuthPanel);

    return SNew(SAllDesignTimeWidget)
        .AuthContent()
        [
            AuthWidget
        ]
        .AssetsContent()
        [
            SNew(SVerticalBox)
            + SVerticalBox::Slot()
            .FillHeight(1.0f)
            [
                SNew(SAssetListWidget)
            ]
            // Levels: its own collapsible section under the assets list.
            + SVerticalBox::Slot()
            .AutoHeight()
            [
                SNew(SExpandableArea)
                .AreaTitle(NSLOCTEXT("TurboTwinEditor", "LevelsArea", "Levels"))
                .BodyContent()
                [
                    SNew(SBox)
                    .HeightOverride(260.0f)
                    [
                        SNew(SLevelListWidget)
                    ]
                ]
            ]
        ]
        .ImportContent()
        [
            SNew(SImportConfigPanel)
        ];
}


void FTurboTwinEditorModule::OnActorSelectionChanged(const TArray<UObject*>& NewSelection, bool bForceRefresh)
{

    //Prevent duplicate events
    if (LastSelection == NewSelection)
    {
        return;
    }
    LastSelection = NewSelection;

    bool TwinActorFound = false;
    for (UObject* SelectedObject : NewSelection)
    {
        //If this is a twin Actor trigger OnActorSelect
        ATwinActor* SelectedTwinActor = Cast<ATwinActor>(SelectedObject);
        if (SelectedTwinActor)
        {
            // Call a method on the TwinActor to handle selection
            int32 SelectedActors = 1;
            if (GEditor) {
                SelectedActors = GEditor->GetSelectedActorCount();
            }
            SelectedTwinActor->OnActorSelected(SelectedActors);
            TwinActorFound = true;
        }
    }
    if (!TwinActorFound)
    {
        // Iterate over all twin actors and notify them of deselection
        for (TObjectIterator<ATwinActor> TwinActor; TwinActor; ++TwinActor)
        {
            if (TwinActor->GetWorld() && !TwinActor->IsActorBeingDestroyed())
            {
                TwinActor->OnSelectionNone();
            }
        }
    }
}

void FTurboTwinEditorModule::OnSelectActorInEditorHandler(AActor* Actor)
{
    if (!Actor || !IsValid(Actor))
    {
        UE_LOG(LogTemp, Warning, TEXT("OnSelectActorInEditorHandler: Invalid TwinActor"));
        return;
    }

    // Get the world from the parent actor (NOT from the widget!)
    UWorld* ActorWorld = Actor->GetWorld();
    if (!ActorWorld)
    {
        UE_LOG(LogTemp, Warning, TEXT("ButtonClicked: ParentTwinActor has no world"));
        return;
    }

    // Get the ToolsFrameworkSubsystem for THIS specific world
    UToolsFrameworkSubsystem* ToolsSubsystem = UToolsFrameworkSubsystem::GetForWorld(ActorWorld);
    if (!ToolsSubsystem)
    {
        UE_LOG(LogTemp, Warning, TEXT("ButtonClicked: No ToolsFrameworkSubsystem found for world %s"),
            *ActorWorld->GetName());
        return;
    }

    // Get the active tool from the subsystem (this ensures we get the correct tool instance)
    UInteractiveTool* ActiveTool = ToolsSubsystem->GetActiveTool();
    if (!ActiveTool)
    {
        UE_LOG(LogTemp, Warning, TEXT("ButtonClicked: No active tool in world %s"),
            *ActorWorld->GetName());
        return;
    }

    // Check if the active tool implements ITwinInteractionInterface
    ITwinInteractionInterface* TwinInteractionTool = Cast<ITwinInteractionInterface>(ActiveTool);
    if (TwinInteractionTool)
    {
        UE_LOG(LogTemp, Log, TEXT("ButtonClicked: Calling TwinIconClicked on tool in world %s"),
            *ActorWorld->GetName());
        TwinInteractionTool->TwinIconClicked(Actor, true);
    }
    else
    {
        UE_LOG(LogTemp, Warning, TEXT("ButtonClicked: Active tool doesn't implement ITwinInteractionInterface"));
    }

}

void FTurboTwinEditorModule::OnSetActorLabelInEditorHandler(AActor* Actor, const FString& NewLabel)
{
    if (Actor && GEditor && !NewLabel.IsEmpty())
    {
        // This is now safely in the editor module, so calling SetActorLabel is legal
        Actor->SetActorLabel(NewLabel);
    }
}


#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FTurboTwinEditorModule, TurboTwinEditor)