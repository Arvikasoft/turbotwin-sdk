// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"

/**
 * Editor-only pak loader. Mounts pre-built .pak files from
 * {ProjectDir}/TurboTwin/Paks (the fixed path returned by
 * UTurboTwinSettings::GetEffectiveEditorPakDirectory) so the editor sees
 * cooked content without re-importing USD (or other source assets) each
 * session.
 *
 * Also loads any shader archives shipped in the mounted paks so cooked
 * materials render correctly at edit time.
 *
 * Runtime mounts through FTurboTwinPakLoader and UTurboTwinPakRuntime.
 */
class FTurboTwinEditorPakLoader
{
public:
	/**
	 * Mount every *.pak in {ProjectDir}/TurboTwin/Paks, scan AssetRegistry, and load
	 * any shader archives the paks contain. Shows an editor progress bar.
	 * Safe to call repeatedly — already-mounted paks are skipped.
	 * @return number of paks newly mounted
	 */
	static int32 MountAllPaks();

	/** Unmount every pak mounted by a previous MountAllPaks() call. */
	static void UnmountAllPaks();

	/**
	 * Wipe the editor's cached pak state so the next mount runs from scratch:
	 * unmount every pak, delete the on-disk extracts under
	 * {Project}/Intermediate/USDToNaniteImports/Models/, and delete the per-pak
	 * marker files under {Project}/Intermediate/TurboTwinPakStamps/. The .pak
	 * files themselves at {Project}/TurboTwin/Paks/ are left untouched, so
	 * MountAllPaks (or an editor restart) will re-mount + re-extract from
	 * the same source. Use when an extracted asset gets stale or after the
	 * pak loader behavior has changed.
	 */
	static void ClearAllPaks();

	/**
	 * Start watching {ProjectDir}/TurboTwin/Paks for added/modified/removed .pak
	 * files. Changes trigger automatic (re-)mounting. Call once after
	 * PostEngineInit. Safe to call repeatedly — only registers once.
	 */
	static void StartWatching();

	/** Stop directory watching — call on editor shutdown. */
	static void StopWatching();

	/** Unmount a single pak by path. Public so the directory watcher callback can use it. */
	static void UnmountSinglePak(const FString& PakPath);
};
