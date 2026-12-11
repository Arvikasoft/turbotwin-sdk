// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"

/**
 * @brief Editor-side subprocess launcher for the installed TurboTwin launcher's
 * `package-on-demand` CLI: the Assets tab's per-row "Publish pak" button.
 *
 * The launcher binary is the ONLY component holding blob-upload credentials
 * (build-time SAS) and launcher-profile auth, so the editor never talks to the
 * asset module's upload path itself; it stages one asset's pak + sidecars into
 * a scratch directory and spawns
 * `turbotwin-launcher package-on-demand --asset-module <org>-assets --path <dir>`
 * on it. Staging a single-pak directory is what makes the publish per-asset:
 * `package-on-demand` uploads every pak in the directory it is given, and the
 * export root usually holds the whole library.
 *
 * Known launcher-CLI facts this wraps around:
 * - One-shot commands default to the most recently used launcher PROFILE, and
 *   a wrong-org token fails as an opaque "Timed out connecting" after 15s.
 *   UTurboTwinImportSettings::LauncherProfile is forwarded as `--profile` when
 *   set, and the failure notification names the trap.
 * - The CLI prints nothing when stdout is not a real console, so there is no
 *   progress text to parse; the exit code is the only signal.
 *
 * Plain static functions like FTurboTwinPakExportLauncher: each call is a
 * fire-and-forget subprocess run with no per-instance state.
 */
class FTurboTwinPakPublishLauncher
{
public:
	/**
	 * @brief Publish one exported pak to the per-org asset module.
	 * @param PakStem Pak filename without extension under
	 *        UTurboTwinSettings::GetPakDirectory() (the slug minus its
	 *        trailing `_{AssetId}` uniquifier). All `{PakStem}.*` sidecars are
	 *        staged alongside the pak.
	 */
	static void LaunchForStem(const FString& PakStem);

	/**
	 * @brief Publish a batch of exported paks in ONE `package-on-demand` run
	 * (the Assets tab's "Publish All"): every stem's `{Stem}.*` files are
	 * staged into a single scratch directory the CLI uploads in one pass —
	 * one subprocess, one notification. Stems missing their pak or sidecars
	 * are dropped with a warning toast; the rest still publish.
	 */
	static void LaunchForStems(const TArray<FString>& PakStems, const FString& PakDirOverride = FString(), const FString& ScopeOverride = FString());

	/**
	 * @brief Publish one exported level pak (`{MapStem}.pak` plus sidecars under the
	 * `Levels/` subfolder of UTurboTwinSettings::GetPakDirectory(), where the
	 * `-Map=` export writes) to the connected org's asset module. Same staging
	 * and subprocess as LaunchForStem; only the source folder and the scope differ.
	 * @param bOrgScope false: a NEW level asset is minted in the editor's project scope
	 *        (GetLevelProjectScope()), listed only by that project. true: org-global
	 *        ("turbotwin"), for a level several projects share. A republish keeps the
	 *        asset's current scope either way (the .asset.json lineage wins).
	 */
	static void LaunchForLevel(const FString& MapStem, bool bOrgScope);

	/** @brief The editor's project as an asset scope: the org's project_name, lowercase. Empty with no project. */
	static FString GetLevelProjectScope();

	/** @brief Adds "Publish level pak to project X" and "... to organization" entries, both
	 *  disabled when @p bCanPublish is false (no local pak). */
	static void AddLevelPublishEntries(class FMenuBuilder& Menu, const FString& MapStem, bool bCanPublish);

	/**
	 * @brief What a publish subprocess is currently uploading, or empty when idle.
	 *
	 * "site_terrain_v1_hi" for a single, "7 paks" for a batch. Drives the Assets
	 * tab's persistent toolbar indicator — the completion toast is transient and easy
	 * to miss (repeatedly observed in practice), this is the always-visible version.
	 * Game-thread + Slate-binding safe (critical-section guarded).
	 */
	static FText GetActivePublishLabel();
};
