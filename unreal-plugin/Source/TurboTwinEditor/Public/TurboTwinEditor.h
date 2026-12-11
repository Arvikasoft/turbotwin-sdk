// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Modules/ModuleManager.h"

class SAllDesignTimeWidget;
class SDockTab;
class FSpawnTabArgs;

/**
 * This is the module definition for the editor mode. You can implement custom functionality
 * as your plugin module starts up and shuts down. See IModuleInterface for more extensibility options.
 */

class FTurboTwinEditorModule : public IModuleInterface
{
public:
	/** Tab identifier for the TurboTwin editor tab */
	static const FName TurboTwinEditorTabName;

	/** IModuleInterface implementation */
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;


private:
	/** Spawns the TurboTwin editor tab content */
	TSharedRef<SDockTab> SpawnTurboTwinEditorTab(const FSpawnTabArgs& SpawnTabArgs);

	/** Creates the SAllDesignTimeWidget with all content widgets */
	TSharedRef<SAllDesignTimeWidget> CreateEditorContent();
    /** Adds the pull-down menu to the editor menu bar */
    void AddMenuExtension(FMenuBarBuilder& MenuBarBuilder);

    /** Populates the custom menu */
    void PopulateMenu(FMenuBuilder& MenuBuilder);

    /** Handles the menu action */
    void OnRunDesignTimeEditing();

    /**
   * Trigger funcion when selection in editor is set, relay event to TwinActor in runtime module
   * @param NewSelection - Newly selected UObjects
   */
    void OnActorSelectionChanged(const TArray<UObject*>& NewSelection, bool bForceRefresh);

    /**
    * Trigger funcion bound to runtime module TurboTwinEditorEvents so runtime code can request selection in editor
    * @param Actor - Actor to select
    */
    void OnSelectActorInEditorHandler(AActor* Actor);

    /**
    * Trigger funcion when selection in editor is set, relay event to TwinActor in runtime module
    * @param Actor - Actor to change label on
    * @param NewLabel - The new label to set on the actor
    */
    void OnSetActorLabelInEditorHandler(AActor* Actor, const FString& NewLabel);

    /** Menu extender */
    TSharedPtr<FExtender> MenuExtender;

    /** Last selection selection of objects */
    TArray<UObject*> LastSelection;

    /** Reference to the editor container widget */
    TSharedPtr<SAllDesignTimeWidget> EditorContainerWidget;

    /** Handle for the deferred AssetRegistry rescan triggered after engine init. */
    FDelegateHandle PostEngineInitForUSDImportsHandle;
    /** BeginPIE hook that evicts UCookedMeshCache — the manifest cache is engine-lifetime, so
     *  without this a re-exported pak's fresh manifest is shadowed by the previous PIE
     *  session's cached data until the editor restarts. */
    FDelegateHandle BeginPIECacheEvictHandle;
};
