// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"

class FPakFile;

/**
 * Shared cook/pak/sidecar primitives factored out of the proven bodies in
 * USDToNaniteCommandlet.cpp (batched cook :962-991, filelist+deep-mount
 * :1058,1119-1224, UnrealPak :1226-1241, WritePakSidecars :95-167, engine-path
 * helpers :40-54) and DatasmithToNaniteCommandlet.cpp (the reconciled
 * -cookincremental/-NullRHI flags + batch-cap-50 rationale :307-351).
 *
 * Deliberately a NAMED namespace, not anonymous: USDToNaniteCommandlet.cpp and
 * DatasmithToNaniteCommandlet.cpp each already define anonymous-namespace
 * helpers with these exact names (GetEngineBinariesHostDir, HostExeName,
 * WritePakSidecars, ...). Under a unity build, an anonymous namespace here
 * would collide with those in any translation unit that groups them together
 * (the unity-build anon-namespace lesson) and break consumer-project builds.
 *
 * Locked scope for this increment: USDToNaniteCommandlet.cpp and
 * DatasmithToNaniteCommandlet.cpp are NOT retargeted onto this namespace —
 * they keep their own inline/forked copies untouched. The sole consumer is
 * UTurboTwinPakExportCommandlet (a later task in this increment).
 */
namespace TurboTwinPakExport
{
	/** Options for a batched cook + pak run. */
	struct FPakCookOptions
	{
		/** Directory paks + sidecars are written to
		 *  (e.g. `{ProjectDir}/TurboTwin/Paks/OnDemand/`). */
		FString PakOutputDir;

		/** Strip engine-version metadata (`-Unversioned`) so paks load on any
		 *  compatible engine build. */
		bool bUnversioned = false;
	};

	/** Outcome of a batched cook + pak run. */
	struct FPakCookResult
	{
		int32 PaksCreated = 0;
		int32 Errors = 0;
	};

	/**
	 * Cross-asset lineage written into `.asset.json` so `launcher
	 * package-on-demand` can resolve a pak back to its store asset — stem-name
	 * resolution would MISS, since import slugs are not asset names.
	 */
	struct FTurboTwinAssetLineage
	{
		/** 0 is a deliberate sentinel on level paks (-Map= export): a fresh level pak has no
		 *  store asset before its first publish, and `package-on-demand` maps 0 to "no
		 *  lineage" and resolves by name (the map stem is the asset name). Do not "fix" it. */
		uint64 AssetId = 0;
		TOptional<uint64> SourceRenditionId;
		/** my_asset.Name and the asset module the ImportRecord was written under; emitted as
		 *  `asset_name` / `source_module` when non-empty (legacy records leave them empty).
		 *  The launcher converges on `asset_name` (the pak stem is the SANITIZED slug name)
		 *  and refuses a publish whose `source_module` is not the target module unless
		 *  `--allow-cross-module` is passed. */
		FString AssetName;
		FString SourceModule;
		/** Pak carries payload actor classes (executable content). Emitted as
		 *  `"payload": true` so the launcher writes AssetMetadata key="payload"
		 *  (the enforced audit trail of the pak payload trust model). */
		bool bHasPayloadActors = false;
		/** `map`: level paks only, the map's long package path. `base_build`: level and model
		 *  paks, the base build's pak chunk fingerprint (FTurboTwinPakLoader::
		 *  ComputePakSetFingerprint). Each is emitted when non-empty, independently. The
		 *  launcher writes a level's pair as AssetMetadata key="level" and a model pak's
		 *  base_build inside its key="mount" JSON; the runtime warns when `base_build`
		 *  differs from its own fingerprint and mounts anyway. */
		FString Map;
		FString BaseBuild;
		/** `source_hash`: model paks only, UTurboTwinImportRecord::ContentHash (BLAKE3 of the
		 *  source rendition file the import came from). The launcher writes it into the pak's
		 *  key="mount" JSON, and the Assets tab compares it with the source rendition's current
		 *  file to flag a live pak cooked from an outdated source. Emitted when non-empty. */
		FString SourceHash;
	};

	/** One `UnrealPak -List` entry of a base build pak, keyed by full mount path. */
	struct FBasePakEntry
	{
		/** Upper-case hex SHA1 as UnrealPak prints it. */
		FString Sha1;
		/** Entry is stored compressed: its SHA1 covers the compressed bytes, so compare through
		 *  HashCompressedBaseEntry instead (see BuildBaseFileSet). */
		bool bCompressed = false;
		/** The base pak that holds the entry. */
		FString PakPath;
	};

	/**
	 * Host's `Engine/Binaries/<subdir>/` path (e.g. ".../Binaries/Win64/").
	 * Byte-identical logic to the copies at USDToNaniteCommandlet.cpp:40-44 and
	 * DatasmithToNaniteCommandlet.cpp:26-29 — those two keep their own private
	 * copies (locked scope); this is THE shared copy for new code.
	 */
	FString EngineBinariesHostDir();

	/** Append the host's executable suffix (".exe" on Windows, "" elsewhere). */
	FString HostExeName(const FString& StemNoSuffix);

	/**
	 * Batched cook of `PackageTargets` (each already the target path, e.g.
	 * "/Game/TurboTwinImports/Foo_123/Foo_123/CookedManifest" — WITHOUT the
	 * "-Package=" prefix; this function adds it) via subprocess
	 * UnrealEditor-Cmd, chunked into batches of 50
	 * (DatasmithToNaniteCommandlet.cpp:310-314: 150-package batches reliably
	 * deadlock at cook-subprocess startup; 50 is verified working).
	 *
	 * Reconciled flag set (combines USDToNaniteCommandlet's
	 * batched `-Package=` shape with Datasmith's `-cookincremental -NullRHI`):
	 *   -run=Cook -TargetPlatform=Windows -NoIoStore -cookincremental
	 *   -Unattended -NullRHI [-Unversioned]
	 *
	 * Returns false on the first batch that fails to exit 0 (logged) and does
	 * not attempt subsequent batches; true once every batch has exited 0.
	 *
	 * @param ExtraCookArgs Verbatim extra tokens appended to every batch's command
	 *        line (space-separated from the fixed flag set above), e.g. an
	 *        `-ini:` override. Empty by default — added for
	 *        UTurboTwinPakExportCommandlet, whose cook targets live under a
	 *        `+DirectoriesToNeverCook` path (DefaultGame.ini) that would otherwise
	 *        silently deny its own explicitly-requested `-Package=` targets; the
	 *        commandlet passes `-ini:Game:[/Script/UnrealEd.ProjectPackagingSettings]:DirectoriesToNeverCook=`
	 *        to clear the list for that subprocess only. Minimal signature addition
	 *        over Task 1's original two-parameter form — default-empty, so existing
	 *        behavior is unchanged when omitted.
	 */
	bool RunBatchedCook(const TArray<FString>& PackageTargets, bool bUnversioned, const FString& ExtraCookArgs = FString());

	/**
	 * Recursively lists cooked files under `CookedRoot`, strips the
	 * duplicated-leaf "<Stem>/" prefix IF present (USD/Datasmith import produces
	 * `<CookedRoot>/<Stem>/...`; editor Assets-tab imports are single-slug, so the
	 * strip is a no-op for TurboTwinPakExport), and writes one
	 * `"<absolute src>" "<Mount + leaf-relative>"` line per file to a
	 * response file at `Intermediate/{Stem}_filelist.txt` (path returned via
	 * `OutResponseFilePath`) for UnrealPak `-Create`'s response-file input.
	 *
	 * Verbatim transplant of the pak (non-IoStore) half of
	 * USDToNaniteCommandlet.cpp:1151-1224. The IoStore response-file half is
	 * dead code (IoStore is gated off there — see :1002-1015) and is NOT
	 * reproduced here.
	 *
	 * Returns false (and logs) if `CookedRoot` doesn't exist or has no cooked
	 * files.
	 *
	 * @param bStripStemPrefix false for level paks: a map's content folder may share the map's
	 *        name and must keep its path.
	 * @param Filter Optional; called with each entry's mount path and absolute source file,
	 *        returns false to leave the entry out. Returns false (and logs) when the filter
	 *        leaves nothing.
	 */
	bool BuildPakFileList(const FString& CookedRoot, const FString& Stem, const FString& Mount, FString& OutResponseFilePath,
		bool bStripStemPrefix = true, const TFunction<bool(const FString& MountPath, const FString& SourceFile)>& Filter = nullptr);

	/**
	 * Finds the root of an isolated `-OutputDir=` cook, the folder that holds
	 * `<ProjectName>/Content`, `Engine/...`, trying `<OutputDir>/Windows` first and then
	 * `<OutputDir>` itself. Paths relative to that root, prefixed with `../../../`, are the
	 * standard pak mount paths. Logs every candidate and returns false when neither exists.
	 */
	bool FindIsolatedCookRoot(const FString& OutputDir, const FString& ProjectName, FString& OutCookRoot);

	/**
	 * Base build file set: runs `UnrealPak -List -ExtractToMountPoint` on every `pakchunk*.pak`
	 * found recursively under `BaseBuildDir` and parses each entry into full mount path
	 * (`../../../<Project>/Content/...`) to FBasePakEntry. Hard error (logged, false) when the
	 * directory is missing, holds no pakchunk paks, or a listing fails.
	 */
	bool BuildBaseFileSet(const FString& BaseBuildDir, TMap<FString, FBasePakEntry>& OutEntries);

	/**
	 * Upper-case hex SHA1 of a compressed base entry's DECOMPRESSED bytes, read in process from
	 * `Entry.PakPath`, so it compares against a SHA1 of the cooked file on disk. Each pak is
	 * opened once and kept in `OpenPaks` (the caller owns the map and includes
	 * IPlatformFilePak.h). Returns false (logged) when the pak or the entry cannot be read, or
	 * the entry is encrypted.
	 */
	bool HashCompressedBaseEntry(const FString& MountPath, const FBasePakEntry& Entry,
		TMap<FString, TRefCountPtr<FPakFile>>& OpenPaks, FString& OutSha1);

	/**
	 * Runs UnrealPak.exe as a subprocess:
	 *   "<UnrealPak>" -Create="<ResponseFile>" -MountPoint="<Mount>"
	 * Deletes a stale pak at `PakOutPath` first. Verbatim transplant of
	 * USDToNaniteCommandlet.cpp:1226-1233. The in-process ExecuteUnrealPak
	 * path is IoStore-only dead code (USDToNaniteCommandlet.cpp:1002-1015) and
	 * is deliberately NOT used here.
	 */
	/** @p ExtraArgs is appended verbatim to the UnrealPak command line (for example
	 *  "-compress -compressionformats=Oodle" so a level pak matches the base's compression). */
	bool RunUnrealPakCreate(const FString& PakOutPath, const FString& ResponseFile, const FString& Mount, const FString& ExtraArgs = FString());

	/**
	 * Writes the cook->launcher sidecars next to a produced pak:
	 *  - `<Stem>.bounds.json`: `BoundsCm` if set (union AABB, centimeters,
	 *    same JSON shape as WritePakSidecars). Unlike
	 *    USDToNaniteCommandlet.cpp's WritePakSidecars, there is NO file-static
	 *    `GCookedGroupBoundsByStem` fallback channel here — that process-global
	 *    channel is deliberately NOT replicated. When `BoundsCm` is unset, a
	 *    zero box is written and a warning logged; callers must supply bounds
	 *    explicitly.
	 *  - `<Stem>.hierarchy.json`: only written if absent on disk, with
	 *    `HierarchyStubIfAbsent` as the literal file content (caller decides
	 *    stub vs a real hierarchy JSON).
	 *  - `<Stem>.asset.json`: only written when `Lineage` is set —
	 *    `{"asset_id": N}` plus `"source_rendition_id": M` when
	 *    `Lineage->SourceRenditionId` is also set, `map` for a level pak and
	 *    `base_build` for any pak exported against a staged base.
	 * No `.dtmi.json` is written from this path (this path has no
	 * dtmi input).
	 *
	 * Failures are non-fatal (logged only) — mirrors WritePakSidecars'
	 * contract that the pak itself ships either way.
	 */
	void WriteSidecars(
		const FString& PakOutputDir,
		const FString& Stem,
		TOptional<FBox> BoundsCm,
		const FString& HierarchyStubIfAbsent,
		TOptional<FTurboTwinAssetLineage> Lineage);

} // namespace TurboTwinPakExport
