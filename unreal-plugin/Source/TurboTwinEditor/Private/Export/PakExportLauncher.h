// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"

/**
 * @brief Editor-side subprocess launcher for UTurboTwinPakExportCommandlet (pak-export
 * flow's manual-first trigger: the Assets tab's "Export pak" actions).
 *
 * Subprocess lifecycle:
 *  - Pre-launch: FTurboTwinEditorPakLoader::UnmountAllPaks() then
 *    CollectGarbage(RF_NoFlags, true), so a subprocess that saves or overwrites content the
 *    running editor still holds open does not hit Error Code 32 (sharing violation). Skipped
 *    when no pak is mounted.
 *  - CreateProc of `UnrealEditor-Cmd.exe -run=TurboTwinPakExport (-Slugs=a,b,c | -All | -Map=<pkg>)
 *    -Unattended -stdout -NullRHI` on Async(EAsyncExecution::Thread), pipe-reading stdout
 *    (not ExecProcess) so progress can be parsed live.
 *  - Progress parse: "[N/M] Paking: <slug>" lines drive a
 *    pending/throbber FNotificationInfo, updated via AsyncTask(GameThread). "PAK CREATED"
 *    lines (PakCookShared.cpp's RunUnrealPakCreate) are tallied for the completion message.
 *  - Teardown: drain remaining stdout -> GetProcReturnCode -> CloseProc/ClosePipe -> back on
 *    the game thread, FTurboTwinEditorPakLoader::MountAllPaks() (success or failure), then
 *    resolve the notification success/fail state.
 *
 * The teardown Mount does NOT make a freshly exported pak usable: MountAllPaks() only scans
 * the `Bundled/` tree, never `.../TurboTwin/Paks/OnDemand/`, where this commandlet writes. A
 * pak this launcher produced becomes usable once `launcher package-on-demand` publishes it and
 * UTurboTwinAssetMountSubsystem mounts it from Spacetime `AssetMetadata` at runtime. The Unmount /
 * Mount pair only protects and restores whatever Bundled-tree paks are mounted already. A
 * pipe-creation or CreateProc failure returns without re-mounting.
 *
 * Plain static functions, not a UCLASS/subsystem — each call is a fire-and-forget subprocess
 * run with no per-instance state to own.
 */
class FTurboTwinPakExportLauncher
{
public:
	/**
	 * @brief Export specific import slugs (Assets-tab per-row "Export pak" button).
	 * @param Slugs Import-slug folder names (see UTurboTwinPakExportCommandlet's `-Slugs=`
	 *        parameter doc) passed through verbatim as `-Slugs=a,b,c`. No-op (logged) if empty.
	 * @param Format Rendition format whose ImportRecord must drive the export (`-Format=`;
	 *        the Assets tab passes its dropdown selection). Empty keeps the commandlet's
	 *        legacy alphabetical record pick — which once cooked a glb import in place of
	 *        the intended usd one and shifted every placement.
	 */
	static void LaunchForSlugs(const TArray<FString>& Slugs, const TArray<FString>& ExcludedPayloadClasses = {}, const FString& Format = FString());

	/**
	 * @brief Export one map as a level pak (TurboTwin menu "Export level to pak..." and the
	 * Content Browser context action on a level) via the commandlet's `-Map=`. The pak lands
	 * in UTurboTwinSettings::GetPakDirectory() as `<MapStem>.pak` with its `.mount` and
	 * `.asset.json` sidecars. No editor publish entry point takes a map stem yet (the Assets
	 * tab needs an import record slug); publish with `turbotwin-launcher package-on-demand`.
	 *
	 * Refuses with a failing toast when @p PackagePath is not a UWorld asset's long package
	 * name, or is the level open in the editor. Warns (does not block) when the connected
	 * asset module's `my_asset` already holds a non-pak asset named `<MapStem>`, since
	 * package-on-demand converges by name. The progress toast says the first export cooks
	 * the full closure while `Saved/LevelPaks/<MapStem>/` does not exist yet.
	 * @param PackagePath Long package name of the map, e.g. "/Game/Maps/SiteA".
	 */
	static void LaunchForMap(const FString& PackagePath);

	/**
	 * @brief What the export subprocess is cooking right now, or empty when idle: the slug,
	 * "N assets" or the map stem at launch, then "{n}/{m} {slug}" as progress lines arrive.
	 * Drives the Assets tab toolbar indicator next to the publish one (same rationale as
	 * FTurboTwinPakPublishLauncher::GetActivePublishLabel). Critical-section guarded.
	 */
	static FText GetActiveExportLabel();

private:
	/**
	 * @brief Shared subprocess run: one-export-at-a-time lock, unmount bookend, progress toast,
	 * `-run=TurboTwinPakExport <CommandletArgs>` with live stdout parse, remount bookend.
	 * @param CommandletArgs Mode arguments after `-run=TurboTwinPakExport` (e.g. `-Slugs=a,b`, `-Map=/Game/X`).
	 * @param StartText      Initial toast text.
	 * @param SubText        Toast sub text kept through progress updates; empty for none.
	 * @param InitialTotalGuess Upfront N for the "[N/M]" display, 0 when unknown.
	 * @param ActiveLabel    Initial GetActiveExportLabel text for this run.
	 * @param PublishLevelStem When set (map mode), the success toast lingers with a
	 *        "Publish to <project>" and "Publish to organization" buttons (FTurboTwinPakPublishLauncher::LaunchForLevel).
	 */
	static void RunCommandlet(const FString& CommandletArgs, const FText& StartText, const FText& SubText, int32 InitialTotalGuess, const FString& ActiveLabel, const FString& PublishLevelStem = FString());
};
