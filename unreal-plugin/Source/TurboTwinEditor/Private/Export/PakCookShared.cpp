// Copyright 2026 Arvikasoft.

#include "PakCookShared.h"

#include "GenericPlatform/GenericPlatformProcess.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformFileManager.h"
#include "IPlatformFilePak.h"
#include "Misc/Compression.h"
#include "Misc/EngineVersion.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/SecureHash.h"

namespace TurboTwinPakExport
{
	FString EngineBinariesHostDir()
	{
		// FPlatformProcess::GetBinariesSubdirectory() returns "Win64" / "Linux" / "Mac".
		// Byte-identical to USDToNaniteCommandlet.cpp:40-44 / DatasmithToNaniteCommandlet.cpp:26-29.
		return FPaths::Combine(FPaths::EngineDir(), TEXT("Binaries"), FPlatformProcess::GetBinariesSubdirectory());
	}

	FString HostExeName(const FString& StemNoSuffix)
	{
#if PLATFORM_WINDOWS
		return StemNoSuffix + TEXT(".exe");
#else
		return StemNoSuffix;
#endif
	}

	bool RunBatchedCook(const TArray<FString>& PackageTargets, bool bUnversioned, const FString& ExtraCookArgs)
	{
		if (PackageTargets.Num() == 0)
		{
			return true;
		}

		const FString EditorCmd = FPaths::Combine(EngineBinariesHostDir(), HostExeName(TEXT("UnrealEditor-Cmd")));
		const TCHAR* UnversionedFlag = bUnversioned ? TEXT(" -Unversioned") : TEXT("");
		const FString ExtraArgsFormatted = ExtraCookArgs.IsEmpty() ? FString() : (FString(TEXT(" ")) + ExtraCookArgs);

		// Batch cap per DatasmithToNaniteCommandlet.cpp:310-314: 150-package
		// batches reliably deadlock at cook-subprocess startup (0 CPU / 4
		// threads, never past module init — reproducible against the 3491-mesh
		// Snowdon dataset). 50 is verified working. Hard cap here,
		// no flag — tune by editing.
		constexpr int32 BatchSize = 50;
		const int32 NumBatches = (PackageTargets.Num() + BatchSize - 1) / BatchSize;

		UE_LOG(LogTemp, Display, TEXT("[PakCookShared] Cooking %d package target(s) in %d batch(es) of %d..."),
			PackageTargets.Num(), NumBatches, BatchSize);

		for (int32 BatchIdx = 0; BatchIdx < NumBatches; ++BatchIdx)
		{
			const int32 Start = BatchIdx * BatchSize;
			const int32 End = FMath::Min(Start + BatchSize, PackageTargets.Num());

			FString PackageArgs;
			PackageArgs.Reserve((End - Start) * 128);
			for (int32 i = Start; i < End; ++i)
			{
				PackageArgs += FString::Printf(TEXT(" -Package=%s"), *PackageTargets[i]);
			}

			// Reconciled flag set: USDToNaniteCommandlet's
			// batched -Package= shape + Datasmith's -cookincremental (reuse
			// previously-cooked packages across batches — without it each batch does a
			// FULL COOK + global-shader recompile) and -NullRHI (no GPU needed for a
			// cook commandlet; safe everywhere).
			//
			// -legacyiterative is LOAD-BEARING on UE 5.8 and is what actually preserves
			// cross-batch output; -cookincremental alone does NOT. Incremental-cook
			// dependency tracking is stored in ZenStore only, and -NoIoStore means no
			// ZenStore, so the cooker logs "INCREMENTAL COOK DEPENDENCIES: Disabled ...
			// Falling back to legacy iterative cook mode" and then demands the legacy flag
			// by name: "FULL COOK: Incremental Cook Dependencies are disabled, and
			// -legacyiterative was not specified. Deleting previously cooked packages"
			// (CookOnTheFlyServer.cpp:10402-10408 and :10679; the gate is
			// bIncrementalOrLegacyIterative at :10585). Without it every batch opens with a
			// CleanSandbox that deletes the PREVIOUS batch's cooked output, so an export of
			// N>50 assets silently keeps only the final batch and the rest fail the pak step
			// with "cooked output not found" (54 assets gave 4 paks and 50 errors).
			// An export that fits in one batch never shows this. Under UE
			// 5.6 -cookincremental was sufficient (its single combined message read "Neither
			// -legacyiterative nor -cookincremental were specified"); 5.8 split that gate.
			// Both flags are kept: -cookincremental is inert while -NoIoStore holds, and
			// becomes the better path if this ever cooks with ZenStore/IoStore enabled.
			//
			// The ModelContextProtocol override: the engine's MCP plugin autostarts its HTTP
			// server from a config bool that the cook child inherits, and the parent editor
			// already holds the port — the child's bind failure logs at Error level, which
			// alone makes the cook exit nonzero ('Cook batch failed (exit 1)' with a clean
			// cook). A cook subprocess never needs an MCP server; scalar SET override, no
			// quoting involved. Harmless when the plugin is absent.
			//
			// The bShareMaterialShaderCode override: with
			// sharing ON (the consumer project default) the cook strips shader maps out of
			// material uassets into a root-level ShaderArchive the pak file list never
			// includes, so every pak material fails to compile in packaged builds and
			// renders as the default material. Sharing OFF inlines the shader maps into
			// each cooked material; the pak is self-contained and no runtime shader-library
			// work is needed. The cost: no shader dedup across the materials of one pak;
			// a shared shader archive per pak would cut the size if that ever matters.
			const FString CookArgs = FString::Printf(
				TEXT("\"%s\" -run=Cook -TargetPlatform=Windows%s -NoIoStore -cookincremental -legacyiterative%s -Unattended -NullRHI")
				TEXT(" -ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocolEngine.ModelContextProtocolSettings]:bAutoStartServer=False")
				TEXT(" -ini:Game:[/Script/UnrealEd.ProjectPackagingSettings]:bShareMaterialShaderCode=False%s"),
				*FPaths::GetProjectFilePath(), *PackageArgs, UnversionedFlag, *ExtraArgsFormatted);

			UE_LOG(LogTemp, Display, TEXT("[PakCookShared] Cook batch %d/%d (%d target(s))..."),
				BatchIdx + 1, NumBatches, End - Start);

			int32 CookRet = -1;
			FPlatformProcess::ExecProcess(*EditorCmd, *CookArgs, &CookRet, nullptr, nullptr);
			if (CookRet != 0)
			{
				UE_LOG(LogTemp, Error, TEXT("[PakCookShared] Cook batch %d/%d failed (exit %d)"),
					BatchIdx + 1, NumBatches, CookRet);
				return false;
			}
		}

		UE_LOG(LogTemp, Display, TEXT("[PakCookShared] All %d cook batch(es) succeeded."), NumBatches);
		return true;
	}

	bool BuildPakFileList(const FString& CookedRoot, const FString& Stem, const FString& Mount, FString& OutResponseFilePath,
		bool bStripStemPrefix, const TFunction<bool(const FString& MountPath, const FString& SourceFile)>& Filter)
	{
		if (!FPaths::DirectoryExists(CookedRoot))
		{
			UE_LOG(LogTemp, Error, TEXT("[PakCookShared] BuildPakFileList: cooked output not found: %s"), *CookedRoot);
			return false;
		}

		TArray<FString> CookedFiles;
		IFileManager::Get().FindFilesRecursive(CookedFiles, *CookedRoot, TEXT("*"), true, false);

		if (CookedFiles.Num() == 0)
		{
			UE_LOG(LogTemp, Error, TEXT("[PakCookShared] BuildPakFileList: no cooked files under: %s"), *CookedRoot);
			return false;
		}

		// Strip the duplicated-leaf "<Stem>/" prefix so the entry's path
		// inside the pak is just the leaf-relative portion (cook output lives
		// under <CookedRoot>/<Stem>/... — the duplicated-leaf folder produced
		// by import).
		const FString StemPrefix = Stem + TEXT("/");

		TArray<FString> Lines;
		Lines.Reserve(CookedFiles.Num());
		for (const FString& File : CookedFiles)
		{
			FString Rel = File.Mid(CookedRoot.Len());
			while (Rel.StartsWith(TEXT("/")) || Rel.StartsWith(TEXT("\\"))) { Rel.RemoveAt(0); }
			Rel.ReplaceInline(TEXT("\\"), TEXT("/"));

			if (bStripStemPrefix && Rel.StartsWith(StemPrefix, ESearchCase::IgnoreCase))
			{
				Rel.RightChopInline(StemPrefix.Len());
			}

			const FString MountPath = Mount + Rel;

			FString Src = File;
			Src.ReplaceInline(TEXT("\\"), TEXT("/"));
			if (Filter && !Filter(MountPath, Src))
			{
				continue;
			}
			Lines.Add(FString::Printf(TEXT("\"%s\" \"%s\""), *Src, *MountPath));
		}

		if (Lines.Num() == 0)
		{
			UE_LOG(LogTemp, Error, TEXT("[PakCookShared] BuildPakFileList: every cooked file under %s was filtered out -- nothing to pack."), *CookedRoot);
			return false;
		}

		OutResponseFilePath = FPaths::Combine(
			FPaths::ProjectIntermediateDir(), FString::Printf(TEXT("%s_filelist.txt"), *Stem));

		if (!FFileHelper::SaveStringArrayToFile(Lines, *OutResponseFilePath))
		{
			UE_LOG(LogTemp, Error, TEXT("[PakCookShared] BuildPakFileList: failed to write response file: %s"), *OutResponseFilePath);
			return false;
		}

		return true;
	}

	bool RunUnrealPakCreate(const FString& PakOutPath, const FString& ResponseFile, const FString& Mount, const FString& ExtraArgs)
	{
		if (FPaths::FileExists(PakOutPath))
		{
			IFileManager::Get().Delete(*PakOutPath);
		}

		const FString UnrealPak = FPaths::Combine(EngineBinariesHostDir(), HostExeName(TEXT("UnrealPak")));
		const FString PakArgs = FString::Printf(
			TEXT("\"%s\" -Create=\"%s\" -MountPoint=\"%s\"%s%s"),
			*PakOutPath, *ResponseFile, *Mount, ExtraArgs.IsEmpty() ? TEXT("") : TEXT(" "), *ExtraArgs);

		int32 PakRet = -1;
		FPlatformProcess::ExecProcess(*UnrealPak, *PakArgs, &PakRet, nullptr, nullptr);

		if (PakRet == 0 && FPaths::FileExists(PakOutPath))
		{
			const int64 PakSize = IFileManager::Get().FileSize(*PakOutPath);
			UE_LOG(LogTemp, Display, TEXT("[PakCookShared]   PAK CREATED: %s (%.1f KB)"), *PakOutPath, PakSize / 1024.0);
			return true;
		}

		UE_LOG(LogTemp, Error, TEXT("[PakCookShared]   UnrealPak failed for %s (exit %d)"), *PakOutPath, PakRet);
		return false;
	}

	bool FindIsolatedCookRoot(const FString& OutputDir, const FString& ProjectName, FString& OutCookRoot)
	{
		// UE 5.8 engine source: CookCommandlet.cpp:335 reads -OutputDir= into the
		// override; UCookOnTheFlyServer::GetOutputDirectoryOverride (CookOnTheFlyServer.cpp:7285)
		// uses it verbatim for a single-platform cook (it only appends [Platform] under
		// cook-on-the-fly, and only substitutes the token when the text contains it), and
		// FCookSandbox (Cooker/CookSandbox.cpp:18) wraps it as the -sandbox= root, which maps
		// the project dir to <root>/<ProjectName>/ and the engine dir to <root>/Engine/. So the
		// expected layout is <OutputDir>/<ProjectName>/Content with NO platform folder; the
		// <OutputDir>/Windows form is tried first anyway in case a caller adds [Platform].
		const FString Candidates[] = { FPaths::Combine(OutputDir, TEXT("Windows")), OutputDir };
		for (const FString& Candidate : Candidates)
		{
			if (FPaths::DirectoryExists(FPaths::Combine(Candidate, ProjectName, TEXT("Content"))))
			{
				OutCookRoot = Candidate;
				return true;
			}
		}
		UE_LOG(LogTemp, Error, TEXT("[PakCookShared] isolated cook output not found: looked for %s and %s"),
			*FPaths::Combine(Candidates[0], ProjectName, TEXT("Content")), *FPaths::Combine(Candidates[1], ProjectName, TEXT("Content")));
		return false;
	}

	bool BuildBaseFileSet(const FString& BaseBuildDir, TMap<FString, FBasePakEntry>& OutEntries)
	{
		static const TCHAR* Fix = TEXT("run File > Package Project first, or pass -BaseBuild=");
		if (!FPaths::DirectoryExists(BaseBuildDir))
		{
			UE_LOG(LogTemp, Error, TEXT("[PakCookShared] base build not found: %s -- %s"), *BaseBuildDir, Fix);
			return false;
		}

		TArray<FString> Paks;
		IFileManager::Get().FindFilesRecursive(Paks, *BaseBuildDir, TEXT("pakchunk*.pak"), true, false);
		if (Paks.Num() == 0)
		{
			UE_LOG(LogTemp, Error, TEXT("[PakCookShared] no pakchunk*.pak under base build %s -- %s"), *BaseBuildDir, Fix);
			return false;
		}

		// Entry hash (UE 5.8 PakFileUtilities.cpp): an uncompressed entry stores SHA1 of the
		// source bytes (PrepareCopyFileToPak, :1082), so it compares against a SHA1 of the
		// cooked file. A compressed entry stores SHA1 of the COMPRESSED buffer (PrepareCopyCompressedFileToPak, :1132),
		// so its listed hash is not comparable; the caller hashes the decompressed bytes through
		// HashCompressedBaseEntry instead. (Encrypted entries hash the encrypted bytes and log
		// as mismatches; not expected here.)
		const FString UnrealPak = FPaths::Combine(EngineBinariesHostDir(), HostExeName(TEXT("UnrealPak")));
		for (const FString& Pak : Paks)
		{
			// -ExtractToMountPoint prefixes each path with the pak's mount ("../../../"),
			// giving full mount paths. Line shape (PakFileUtilities.cpp:3456):
			//   "<path>" offset: N, size: M bytes, sha1: HEX, compression: <Method>.
			const FString Args = FString::Printf(TEXT("\"%s\" -List -ExtractToMountPoint -ExcludeDeleted"), *Pak);
			int32 Ret = -1;
			FString StdOut;
			FPlatformProcess::ExecProcess(*UnrealPak, *Args, &Ret, &StdOut, nullptr);
			if (Ret != 0)
			{
				UE_LOG(LogTemp, Error, TEXT("[PakCookShared] UnrealPak -List failed for %s (exit %d)"), *Pak, Ret);
				return false;
			}

			TArray<FString> Lines;
			StdOut.ParseIntoArrayLines(Lines);
			int32 Parsed = 0;
			for (const FString& Line : Lines)
			{
				const int32 ShaAt = Line.Find(TEXT(", sha1: "));
				const int32 CompAt = Line.Find(TEXT(", compression: "));
				const int32 Open = Line.Find(TEXT("\""));
				const int32 Close = Open == INDEX_NONE ? INDEX_NONE : Line.Find(TEXT("\""), ESearchCase::CaseSensitive, ESearchDir::FromStart, Open + 1);
				if (ShaAt == INDEX_NONE || CompAt == INDEX_NONE || Close == INDEX_NONE || Close > ShaAt)
				{
					continue;
				}
				FString Method = Line.Mid(CompAt + 15);
				Method.TrimStartAndEndInline();
				Method.RemoveFromEnd(TEXT("."));

				FBasePakEntry& Entry = OutEntries.Add(Line.Mid(Open + 1, Close - Open - 1));
				Entry.Sha1 = Line.Mid(ShaAt + 8, 40);
				Entry.bCompressed = !Method.Equals(TEXT("None"), ESearchCase::IgnoreCase);
				Entry.PakPath = Pak;
				++Parsed;
			}
			UE_LOG(LogTemp, Display, TEXT("[PakCookShared] base pak %s: %d entr%s"), *Pak, Parsed, Parsed == 1 ? TEXT("y") : TEXT("ies"));
		}
		return true;
	}

	bool HashCompressedBaseEntry(const FString& MountPath, const FBasePakEntry& Entry,
		TMap<FString, TRefCountPtr<FPakFile>>& OpenPaks, FString& OutSha1)
	{
		IPlatformFile& Lower = FPlatformFileManager::Get().GetPlatformFile();

		// Opened standalone, never mounted: mounting a base pak into this editor process would
		// shadow the project's loose content.
		TRefCountPtr<FPakFile>& Pak = OpenPaks.FindOrAdd(Entry.PakPath);
		if (!Pak.IsValid())
		{
			Pak = new FPakFile(&Lower, *Entry.PakPath, /*bIsSigned=*/false);
		}
		FPakEntry PakEntry;
		if (!Pak->IsValid() || Pak->Find(MountPath, &PakEntry) != FPakFile::EFindResult::Found || PakEntry.IsEncrypted())
		{
			UE_LOG(LogTemp, Warning, TEXT("[PakCookShared] cannot read base entry %s from %s"), *MountPath, *Entry.PakPath);
			return false;
		}

		// Block by block, as FPakCompressedReaderPolicy::Serialize does (IPlatformFilePak.cpp): that
		// policy and FPakPlatformFile::CreatePakFileHandle are private to the PakFile module.
		const FPakInfo& Info = Pak->GetInfo();
		const FName Method = Info.GetCompressionMethod(PakEntry.CompressionMethodIndex);
		const int64 BlockBase = Info.HasRelativeCompressedChunkOffsets() ? PakEntry.Offset : 0;
		TArray64<uint8> Bytes;
		Bytes.SetNumUninitialized(PakEntry.UncompressedSize);
		TArray64<uint8> Compressed;
		FSharedPakReader Reader = Pak->GetSharedReader(&Lower);
		if (!Reader)
		{
			UE_LOG(LogTemp, Warning, TEXT("[PakCookShared] cannot open %s for reading"), *Entry.PakPath);
			return false;
		}
		for (int32 BlockIdx = 0; BlockIdx < PakEntry.CompressionBlocks.Num(); ++BlockIdx)
		{
			const FPakCompressedBlock& Block = PakEntry.CompressionBlocks[BlockIdx];
			const int64 Pos = int64(BlockIdx) * PakEntry.CompressionBlockSize;
			const int64 UncompressedBlockSize = FMath::Min<int64>(PakEntry.UncompressedSize - Pos, PakEntry.CompressionBlockSize);
			Compressed.SetNumUninitialized(Block.CompressedEnd - Block.CompressedStart);
			Reader->Seek(BlockBase + Block.CompressedStart);
			Reader->Serialize(Compressed.GetData(), Compressed.Num());
			if (Reader->IsError() || !FCompression::UncompressMemory(Method, Bytes.GetData() + Pos, UncompressedBlockSize, Compressed.GetData(), Compressed.Num()))
			{
				UE_LOG(LogTemp, Warning, TEXT("[PakCookShared] cannot decompress base entry %s from %s (%s)"), *MountPath, *Entry.PakPath, *Method.ToString());
				return false;
			}
		}
		OutSha1 = FSHA1::HashBuffer(Bytes.GetData(), Bytes.Num()).ToString();
		return true;
	}

	void WriteSidecars(
		const FString& PakOutputDir,
		const FString& Stem,
		TOptional<FBox> BoundsCm,
		const FString& HierarchyStubIfAbsent,
		TOptional<FTurboTwinAssetLineage> Lineage)
	{
		// --- bounds.json (always emitted) ---
		{
			// Unlike USDToNaniteCommandlet.cpp's WritePakSidecars, there is no
			// file-static GCookedGroupBoundsByStem fallback channel here — that
			// process-global channel is deliberately not replicated. Callers
			// supply bounds explicitly via BoundsCm.
			FBox Box(ForceInit);
			if (BoundsCm.IsSet())
			{
				Box = BoundsCm.GetValue();
			}
			else
			{
				UE_LOG(LogTemp, Warning, TEXT("[PakCookShared]  bounds for '%s': no bounds provided — writing zero box"), *Stem);
			}
			const FVector Mn = Box.IsValid ? Box.Min : FVector::ZeroVector;
			const FVector Mx = Box.IsValid ? Box.Max : FVector::ZeroVector;
			const FString BoundsJson = FString::Printf(
				TEXT("{\n  \"min\": [%.6f, %.6f, %.6f],\n  \"max\": [%.6f, %.6f, %.6f],\n  \"units\": \"centimeters\"\n}\n"),
				Mn.X, Mn.Y, Mn.Z, Mx.X, Mx.Y, Mx.Z);
			const FString OutPath = FPaths::Combine(PakOutputDir, FString::Printf(TEXT("%s.bounds.json"), *Stem));
			if (!FFileHelper::SaveStringToFile(BoundsJson, *OutPath))
			{
				UE_LOG(LogTemp, Warning, TEXT("[PakCookShared]  bounds sidecar write failed: %s"), *OutPath);
			}
		}

		// --- hierarchy.json (only written if absent — caller-supplied stub or real JSON) ---
		{
			const FString OutPath = FPaths::Combine(PakOutputDir, FString::Printf(TEXT("%s.hierarchy.json"), *Stem));
			if (!IFileManager::Get().FileExists(*OutPath))
			{
				if (!FFileHelper::SaveStringToFile(HierarchyStubIfAbsent, *OutPath))
				{
					UE_LOG(LogTemp, Warning, TEXT("[PakCookShared]  hierarchy sidecar write failed: %s"), *OutPath);
				}
			}
		}

		// --- asset.json (lineage; only emitted when Lineage is set) ---
		if (Lineage.IsSet())
		{
			// Record the cooking engine's
			// compatibility version (major.minor — the unit cooked content is
			// compatible across). The launcher copies it into the mount
			// metadata; UTurboTwinAssetMountSubsystem refuses a recorded
			// mismatch before download. Mismatched cooked content misparses
			// (editor out-of-memory crashes) or crashes on Blueprint bytecode.
			const FEngineVersion& EV = FEngineVersion::Current();
			const FString EngineVer = FString::Printf(TEXT("%u.%u"), EV.GetMajor(), EV.GetMinor());

			const FTurboTwinAssetLineage& Lin = Lineage.GetValue();
			FString AssetJson = FString::Printf(TEXT("{\n  \"asset_id\": %llu"), Lin.AssetId);
			if (Lin.SourceRenditionId.IsSet())
			{
				AssetJson += FString::Printf(TEXT(",\n  \"source_rendition_id\": %llu"), Lin.SourceRenditionId.GetValue());
			}
			AssetJson += FString::Printf(TEXT(",\n  \"engine_version\": \"%s\""), *EngineVer);
			// JSON string escapes only: the default ReplaceCharWithEscapedChar set also
			// escapes the apostrophe, which JSON rejects (names like "Pump 'A'" exist).
			static const TArray<TCHAR> JsonEscapeChars = { TEXT('\n'), TEXT('\r'), TEXT('\t'), TEXT('\"'), TEXT('\\') };
			if (!Lin.AssetName.IsEmpty())
			{
				AssetJson += FString::Printf(TEXT(",\n  \"asset_name\": \"%s\""), *Lin.AssetName.ReplaceCharWithEscapedChar(&JsonEscapeChars));
			}
			if (!Lin.SourceModule.IsEmpty())
			{
				AssetJson += FString::Printf(TEXT(",\n  \"source_module\": \"%s\""), *Lin.SourceModule.ReplaceCharWithEscapedChar(&JsonEscapeChars));
			}
			if (Lin.bHasPayloadActors)
			{
				AssetJson += TEXT(",\n  \"payload\": true");
			}
			// Level pak fields. Such a sidecar carries asset_id 0 on purpose: a sentinel the
			// launcher maps to "no lineage" (see FTurboTwinAssetLineage::AssetId).
			if (!Lin.Map.IsEmpty())
			{
				AssetJson += FString::Printf(TEXT(",\n  \"map\": \"%s\""), *Lin.Map.ReplaceCharWithEscapedChar(&JsonEscapeChars));
			}
			if (!Lin.BaseBuild.IsEmpty())
			{
				AssetJson += FString::Printf(TEXT(",\n  \"base_build\": \"%s\""), *Lin.BaseBuild.ReplaceCharWithEscapedChar(&JsonEscapeChars));
			}
			if (!Lin.SourceHash.IsEmpty())
			{
				AssetJson += FString::Printf(TEXT(",\n  \"source_hash\": \"%s\""), *Lin.SourceHash.ReplaceCharWithEscapedChar(&JsonEscapeChars));
			}
			AssetJson += TEXT("\n}\n");
			const FString OutPath = FPaths::Combine(PakOutputDir, FString::Printf(TEXT("%s.asset.json"), *Stem));
			if (!FFileHelper::SaveStringToFile(AssetJson, *OutPath))
			{
				UE_LOG(LogTemp, Warning, TEXT("[PakCookShared]  asset lineage sidecar write failed: %s"), *OutPath);
			}
		}
	}

} // namespace TurboTwinPakExport
