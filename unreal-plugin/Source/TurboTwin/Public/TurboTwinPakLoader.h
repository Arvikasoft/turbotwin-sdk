// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"

/**
 * Unified pak loader. Used by both the editor and packaged runtime to mount
 * pre-built per-model .pak files dropped into UTurboTwinSettings::GetPakDirectory()
 * (defaults to {ProjectDir}/TurboTwin/Paks).
 *
 * The mount, asset-registry rescan, and shader-library opening steps are
 * shared. The editor needs an extra UnrealPak.exe -Extract step (handled by
 * FTurboTwinEditorPakLoader) because cooked paks bake project-relative mount
 * paths that the editor's UFS mapping can't resolve.
 */
class TURBOTWIN_API FTurboTwinPakLoader
{
public:
	/** (PakPath, AbsoluteMountPoint) — populated by MountAllPaks for newly mounted paks. */
	struct FNewlyMountedPak
	{
		FString PakPath;
		FString AbsoluteMountPoint;
	};

	/**
	 * @brief Ensure FCoreDelegates::MountPak is bound, creating the pak platform
	 *        file if needed.
	 *
	 * The engine binds MountPak only when FPakPlatformFile is chained at init: in
	 * a packaged build, with -UsePaks, or (for a source-engine editor) by
	 * auto-mounting {Project}/Content/Paks. An installed (Rocket) engine editor
	 * does none of these, leaving MountPak unbound so every mount below fails.
	 * MountSinglePak calls this lazily so any caller (per-twin AcquirePakForStem,
	 * the on-demand asset mount subsystem, the editor bulk mount) is protected
	 * regardless of startup ordering. No-op once MountPak is bound; the one-time
	 * init is attempted at most once per process.
	 *
	 * @return True if FCoreDelegates::MountPak is bound after the call.
	 */
	static bool EnsurePakPlatformFileInitialized();

	/**
	 * @brief Mount every *.pak in the default bundled pak directory.
	 *
	 * Thin wrapper that resolves the bundled directory from UTurboTwinSettings
	 * and forwards to MountAllInDirectory. Safe to call repeatedly —
	 * already-mounted paks are skipped. Returns the number of paks newly
	 * mounted by this call.
	 *
	 * Skipped during cook commandlets — mount failures get treated as cook
	 * errors there.
	 *
	 * @param OutNewlyMounted Optional. Populated with PakPath + absolute
	 *        mount point of every pak this call mounted. The editor uses
	 *        this to drive UnrealPak.exe -Extract.
	 */
	static int32 MountAllPaks(TArray<FNewlyMountedPak>* OutNewlyMounted = nullptr);

	/**
	 * @brief Mount every *.pak found directly inside @p Dir.
	 *
	 * Pulled out of the original MountAllPaks body so callers can target a
	 * specific tree (e.g. a split between TurboTwin/Paks/Bundled/ and
	 * Saved/TurboTwin/PakCache/, or per-org cache roots). The scan is
	 * non-recursive: only *.pak files at the top of @p Dir are considered,
	 * matching the existing behavior of MountAllPaks.
	 *
	 * Each pak still needs its sibling `.mount` sidecar on disk (Bundled paks);
	 * paks delivered by the asset module use MountSinglePak directly with the
	 * mount JSON pulled from AssetMetadata.
	 *
	 * In the editor a project-root pak (UFS root /Game/, a level pak) is
	 * unmounted again and skipped, so it never shadows loose project content.
	 *
	 * @param Dir            Absolute directory to scan. Created if missing.
	 * @param OutNewlyMounted Optional. Populated with PakPath + absolute
	 *                        mount point of every pak this call mounted.
	 * @return                Count of paks newly mounted by this call.
	 */
	static int32 MountAllInDirectory(const FString& Dir, TArray<FNewlyMountedPak>* OutNewlyMounted = nullptr);

	/**
	 * @brief Mount a single pak by absolute path, reading the on-disk `.mount`
	 *        sidecar.
	 *
	 * Loads the sibling `.mount` text file, wraps it into the uniform
	 * `{"mount_point": "<file contents>"}` JSON shape, and delegates to the
	 * JSON-based overload. Idempotent — already-mounted paks are no-ops
	 * returning true.
	 *
	 * @param PakPath          Absolute path to the .pak.
	 * @param OutAbsoluteMount Optional. On success, populated with the absolute
	 *                         mount point baked into the pak (no trailing slash).
	 * @param bRegisterUFSRoot True (default) to register the per-pak UFS root.
	 *                         MountAllPaks passes !GIsEditor to preserve the
	 *                         legacy "broader mount + extract" editor flow.
	 * @return                 True on success or already-mounted; false on
	 *                         missing sidecar / mount rejection.
	 */
	static bool MountSinglePak(const FString& PakPath, FString* OutAbsoluteMount = nullptr, bool bRegisterUFSRoot = true, int32 InPakOrder = 100);

	/**
	 * @brief Mount a single pak by absolute path using mount info supplied as JSON.
	 *
	 * Asset-module / on-demand path: the cached pak on disk has no `.mount`
	 * sidecar, so the mount info is supplied by the caller from the
	 * `AssetMetadata` row with `key="mount"`. The Bundled-paks code path
	 * (`MountSinglePak(PakPath, ...)`) reads the sidecar from disk and packs
	 * it into the same JSON shape before calling this overload, so the two
	 * code paths converge here.
	 *
	 * Expected JSON shape:
	 *   `{ "mount_point": "<engine-virtual-mount-with-/Content/-segment>" }`
	 *
	 * Idempotent — already-mounted paks are no-ops returning true.
	 *
	 * @param PakPath          Absolute path to the .pak.
	 * @param MountInfoJson    JSON blob containing at least `mount_point`.
	 * @param OutAbsoluteMount Optional. On success, populated with the absolute
	 *                         mount point baked into the pak (no trailing slash).
	 * @param bRegisterUFSRoot True (default) to register the per-pak UFS root.
	 * @return                 True on success or already-mounted; false on
	 *                         malformed JSON / mount rejection.
	 */
	static bool MountSinglePak(const FString& PakPath, const FString& MountInfoJson, FString* OutAbsoluteMount, bool bRegisterUFSRoot = true, int32 InPakOrder = 100);

	/** Mount priority for OnDemand / asset-module paks: must beat the default
	 *  (100) used by bundled drop-in paks, so a version-resolved download always
	 *  outranks a stale bundled copy of the same asset. */
	static constexpr int32 OnDemandPakOrder = 200;

	/** Unmount a single pak by absolute path. */
	static void UnmountSinglePak(const FString& PakPath);

	/** Unmount every pak previously mounted by MountAllPaks(). */
	static void UnmountAllPaks();

	/**
	 * Force the AssetRegistry to (re-)scan the cooked-content namespace so
	 * assets from newly mounted paks become discoverable.
	 */
	static void RescanAssetRegistry();

	/**
	 * Open ShaderArchive-*.ushaderbytecode files shipped alongside cooked
	 * content (e.g. ShaderArchive-TurboTwinStandalone-PCD3D_SM6.ushaderbytecode).
	 * Skips Global / current-project archives, which the engine already
	 * loads on its own.
	 */
	static void LoadShaderLibraries();

	/** Returns the set of pak paths currently mounted by this loader. */
	static const TSet<FString>& GetMountedPakPaths();

	/**
	 * @brief Derive the UFS root (/<root>/.../ with trailing slash) from a pak's
	 *        baked mount point: everything after the last "/Content/", prefixed "/".
	 *
	 * e.g. ".../TurboTwinPaks/Content/USDToNaniteImports/Models/foo/foo" ->
	 * "/USDToNaniteImports/Models/foo/foo/". A project-root mount
	 * (".../<Project>/Content", a level pak) returns "/Game/". Returns empty
	 * when there is no "/Content/" segment. Used by the on-demand path to build a pak's
	 * CookedManifest object path independent of how (or whether) the per-pak UFS
	 * root was registered, so it works identically in editor and packaged.
	 */
	static FString DeriveUfsRoot(const FString& MountPoint);

	/**
	 * @brief Validate one package file's summary from a bounded in-memory copy
	 *        (truncation + unversioned/engine-version-misparse checks) — safe
	 *        where the AssetRegistry's and async loader's readers are not.
	 *
	 * Available in PACKAGED builds too: a packaged client has no extract
	 * quarantine, so this is the only thing standing between an old
	 * unversioned pak and a hard crash in the async loader.
	 */
	static bool IsReadablePackageFile(const FString& FilePath, FString& OutReason);

	/**
	 * @brief The "base fingerprint": SHA1 over the given pak files' bytes, taken
	 *        in file-name order, as lowercase hex. A level pak's `base_build`
	 *        carries the fingerprint of the base it was exported against; the
	 *        packaged app compares it with GetBaseFingerprint. One
	 *        implementation for both sides. SHA1 rather than BLAKE3 so the
	 *        PowerShell check script can recompute it. Empty when a file
	 *        cannot be read.
	 */
	static FString ComputePakSetFingerprint(TArray<FString> PakPaths);

	/**
	 * @brief This app's own base fingerprint: ComputePakSetFingerprint over
	 *        `<Project>/Content/Paks/pakchunk*.pak` (physical files, never inside
	 *        a pak). Cached in `Saved/TurboTwin/BasePakFingerprint.txt` keyed by
	 *        each chunk's name, size and modification time, so only the first
	 *        session after an install hashes (a few seconds for a 350 MB base);
	 *        later sessions read it back. Computed on the calling thread when
	 *        not yet resolved; StartBaseFingerprintAsync warms it up front.
	 *        Empty in the editor and in a build without pak chunks, which the
	 *        caller treats as "unknown, skip the comparison".
	 */
	static FString GetBaseFingerprint();

	/** Resolve GetBaseFingerprint on a background thread so the first comparison
	 *  finds it ready. Idempotent; a caller that arrives mid-hash waits for it. */
	static void StartBaseFingerprintAsync();

#if WITH_EDITOR
	/**
	 * @brief The mount-registration/scan key for an extracted pak's UfsRoot:
	 *        normally the first path segment ("/USDToNaniteImports/"), but for
	 *        /Game/-rooted paks (5.8 cook output) the first TWO segments
	 *        ("/Game/TurboTwinImports/") — "/Game/" itself is the project's
	 *        Content root and must never be re-registered, while a nested key
	 *        wins by longest match and can point at the Intermediate extract
	 *        dir. Empty when no safe key exists (root is exactly "/Game/").
	 */
	static FString DeriveScanRootKey(const FString& UfsRoot);

	/**
	 * @brief Delete every *.uasset and *.umap under the given dirs that fails
	 *        IsReadablePackageFile, so the AssetRegistry scan never opens them.
	 *        Returns the number of files removed.
	 */
	static int32 QuarantineUnreadablePackages(const TArray<FString>& DestDirs);

	/**
	 * @brief Extract a pak with UnrealPak into DestDir via a staging dir
	 *        OUTSIDE any registered content root, quarantining unreadable
	 *        packages BEFORE the files become visible under a mount.
	 *
	 * Extracting straight into DestDir exposes each file to the
	 * AssetRegistry's background gatherer the instant it is written (the
	 * extract roots are registered mounts), and a gatherer read of an
	 * unreadable package garbage-allocates multi-GB before any post-extract
	 * quarantine can delete it (this caused repeated editor OOMs). Blocking
	 * call — run on a background thread.
	 */
	static bool ExtractPakAirlocked(const FString& PakPath, const FString& DestDir);

	/**
	 * @brief Editor-only: extract a mounted pak's cooked uassets to disk so the
	 *        editor can LoadPackage them. Extraction runs on a background thread.
	 *
	 * The editor's package loader cannot reliably read cooked uassets straight out
	 * of a mounted pak overlay, so the bundled flow (FTurboTwinEditorPakLoader)
	 * runs UnrealPak -Extract into <Project>/Intermediate/<subpath> and relies on
	 * the broader /<root>/ UFS mount pointing there. This is the single-pak
	 * equivalent for an on-demand asset-module pak. Idempotent via a per-pak marker file;
	 * never compiled into packaged builds, where pak overlay reads work natively.
	 *
	 * Threading mirrors the bundled flow: the UFS root registration happens
	 * synchronously on the calling (game) thread before this returns, the
	 * UnrealPak -Extract subprocess runs on a background thread, and OnComplete
	 * fires back on the game thread after the AssetRegistry scan of the extracted
	 * root. A synchronous extract here froze the game thread for the entire
	 * UnrealPak run (minutes for large paks — and multiplied across every pak a
	 * PIE session downloads), which also starved HTTP ticking and timed out all
	 * other in-flight pak downloads.
	 *
	 * A project-root pak (UFS root "/Game/", a level pak) is skipped: it is
	 * unmounted and OnComplete(false) fires, because an extract mirror mounted
	 * over /Game/ would shadow the project's own loose content.
	 *
	 * @param PakPath            Absolute path to the downloaded .pak on disk.
	 * @param AbsoluteMountPoint The pak's baked mount point (MountSinglePak's
	 *                           OutAbsoluteMount).
	 * @param OnComplete         Called on the game thread; true when the content
	 *                           is on disk + discoverable. Must be safe against
	 *                           the caller having been torn down in the meantime
	 *                           (e.g. capture a TWeakObjectPtr, not `this`).
	 */
	static void ExtractPakForEditorAsync(const FString& PakPath, const FString& AbsoluteMountPoint, TFunction<void(bool)> OnComplete);

	/**
	 * @brief True when a /Game/-rooted extract mount key's packages already
	 *        exist as LOOSE editable content (authoring machine). Registering
	 *        the extract mount then would shadow the loose assets with cooked
	 *        copies — skip mount + extraction and let the loose content serve.
	 */
	static bool LooseContentShadowsMount(const FString& RootMountKey);
#endif

private:
	static TSet<FString> MountedPakPaths;

	/** Per-pak absolute baked mount point (no trailing slash), captured at the
	 *  first successful mount. An idempotent MountSinglePak (e.g. a PIE restart
	 *  re-issuing RequestMount for an already-mounted pak) has no live IPakFile to
	 *  query, so it returns this cached value via OutAbsoluteMount — letting a
	 *  fresh UGameInstanceSubsystem rebuild its per-instance UFS-root bookkeeping.
	 *  Kept in lockstep with MountedPakPaths (same add/remove sites). */
	static TMap<FString, FString> MountedPakAbsoluteMounts;

	/** Per-pak record of the FPackageName mount point we registered after MountPak.
	 *  Tracked so UnmountSinglePak can pair the matching UnRegisterMountPoint. */
	struct FRegisteredMount
	{
		FString RootPath;     // e.g. /USDToNaniteImports/Models/<category>/<asset>/<asset>/
		FString ContentPath;  // absolute mount path baked into the pak (with trailing slash)
	};
	static TMap<FString, FRegisteredMount> PakMountRegistrations;
};
