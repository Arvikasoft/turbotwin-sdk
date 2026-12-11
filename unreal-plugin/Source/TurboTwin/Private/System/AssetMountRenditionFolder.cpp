// Copyright 2026 Arvikasoft.

// UTurboTwinAssetMountSubsystem's stage folder (RequestRenditionFolder): a rendition's primary
// under its real filename, next to the sibling files of its version. Format-neutral.

#include "System/AssetMountSubsystem.h"

#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Helpers/STDBHelperUtilities.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ModuleBindings/TTaSpacetimeDBClient.g.h"
#include "ModuleBindings/Tables/TTaMyAssetFileTable.g.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

// A named namespace, not an anonymous one: a unity build puts this file and
// AssetMountSubsystem.cpp in one translation unit, where same-named anonymous helpers collide.
namespace AssetMountFolder
{
	// RenditionKey and FindPrimaryFile copy AssetMountSubsystem.cpp's anonymous-namespace
	// helpers, which no other file can see. Keep the copies in step: no private header
	// shares them yet.

	/** Key of a per-(asset, format) map entry. */
	FString RenditionKey(int64 AssetId, const FString& Format)
	{
		return FString::Printf(TEXT("%lld|%s"), AssetId, *Format.ToLower());
	}

	/** A version's primary AssetFile (explicit is_primary wins, else the first file), or unset. */
	TOptional<FTTaAssetFileType> FindPrimaryFile(uint64 VersionId)
	{
		UTTaDbConnection* Conn = FSTDBHelperUtilities::GetAssetConnection();
		if (!Conn || !Conn->Db || !Conn->Db->MyAssetFile)
		{
			return {};
		}
		const TArray<FTTaAssetFileType> Files = Conn->Db->MyAssetFile->Iter().FilterByPredicate(
			[VersionId](const FTTaAssetFileType& F) { return F.VersionId == VersionId; });
		if (Files.Num() == 0)
		{
			return {};
		}
		const FTTaAssetFileType* Primary = Files.FindByPredicate(
			[](const FTTaAssetFileType& F) { return F.IsPrimary; });
		return Primary ? *Primary : Files[0];
	}

	/** The URL in a get_blob_download_url reply: the module's {success, data:{url}} envelope.
	 *  Empty when there is none, with the envelope's error (if any) in @p OutError.
	 *  Duplicates the inline parse in HandleBlobPresignResult; keep the two in step,
	 *  as no shared helper holds the parse yet. */
	FString ParsePresignEnvelope(const FString& Result, FString& OutError)
	{
		FString Url;
		TSharedPtr<FJsonObject> JsonObj;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Result);
		if (FJsonSerializer::Deserialize(Reader, JsonObj) && JsonObj.IsValid())
		{
			bool bEnvelopeOk = false;
			if (JsonObj->TryGetBoolField(TEXT("success"), bEnvelopeOk) && bEnvelopeOk)
			{
				const TSharedPtr<FJsonObject>* Data = nullptr;
				if (JsonObj->TryGetObjectField(TEXT("data"), Data) && Data && Data->IsValid())
				{
					(*Data)->TryGetStringField(TEXT("url"), Url);
				}
			}
			else
			{
				JsonObj->TryGetStringField(TEXT("error"), OutError);
			}
		}
		return Url;
	}

	/** Is an asset_file filename safe to write into a staging folder: one plain leaf, no
	 *  directory part and no "..", so a row cannot write outside the folder. */
	bool IsPlainFileLeaf(const FString& Filename)
	{
		return !Filename.IsEmpty() && Filename != TEXT(".") && Filename != TEXT("..")
			&& FPaths::GetCleanFilename(Filename) == Filename && !Filename.Contains(TEXT(":"));
	}

	/** {asset cache dir}/{format}/: the parent of every v{version} folder of the asset and format. */
	FString MakeFormatDir(const FString& AssetCacheDir, const FString& Format)
	{
		return AssetCacheDir / Format.ToLower();
	}

	/** {asset cache dir}/{format}/v{version}/. */
	FString MakeStageDir(const FString& AssetCacheDir, const FString& Format, uint64 VersionId)
	{
		return MakeFormatDir(AssetCacheDir, Format) / FString::Printf(TEXT("v%llu"), VersionId);
	}
}

void UTurboTwinAssetMountSubsystem::RequestRenditionFolder(int64 AssetId, const FString& Format, FOnAssetMountReady Callback)
{
	const FString Key = AssetMountFolder::RenditionKey(AssetId, Format);

	// Fast path: staged, still the version the store serves (0 = the rows are mid-reconnect), still on disk.
	const FRenditionFile* Folder = RenditionFolders.Find(Key);
	const uint64 CurrentVersion = GetCurrentVersionId(AssetId, Format);
	if (Folder && !IncompleteFolders.Contains(Key) && (CurrentVersion == 0 || Folder->VersionId == CurrentVersion) && FPaths::FileExists(Folder->Path))
	{
		Callback.ExecuteIfBound(true, FString());
		return;
	}

	// A request for a newer version joins a staging of the older one, the same limit as
	// JoinInFlight: a republish during the download hands this waiter the older version.
	if (FFolderStaging* Existing = FolderStagings.Find(Key))
	{
		Existing->Waiters.Add(MoveTemp(Callback));
		return;
	}

	FFolderStaging& Staging = FolderStagings.Add(Key);
	Staging.AssetId = AssetId;
	Staging.Format = Format;
	Staging.Waiters.Add(MoveTemp(Callback));

	// StageRenditionFolder moved the primary out of the content-addressed cache, so the
	// download's cache check cannot find it. A primary already staged for the current version
	// (an earlier session) stands in for the verified file: RequestRenditionFile's fast path
	// takes it, and nothing is downloaded again.
	// Trusted by existence, like the content-addressed leaf, but not BLAKE3-checked
	// again each session as a cached file is (VerifyRenditionFile: the staged leaf is not the
	// hash). It was hash-checked when it was downloaded, before it was staged.
	if (CurrentVersion != 0)
	{
		const TOptional<FTTaAssetFileType> Primary = AssetMountFolder::FindPrimaryFile(CurrentVersion);
		if (Primary && AssetMountFolder::IsPlainFileLeaf(Primary->Filename))
		{
			const FString AssetCacheDir = FPaths::GetPath(ResolveCachePath(AssetId, Primary->Hash, Primary->Filename));
			const FString StagedPrimary = AssetMountFolder::MakeStageDir(AssetCacheDir, Format, CurrentVersion) / Primary->Filename;
			if (FPaths::FileExists(StagedPrimary))
			{
				RenditionFiles.Add(Key, FRenditionFile{ StagedPrimary, CurrentVersion });
			}
		}
	}

	RequestRenditionFile(AssetId, Format, FOnAssetMountReady::CreateWeakLambda(this,
		[this, Key](bool bSuccess, const FString& Error)
		{
			if (!bSuccess)
			{
				FinishFolderStaging(Key, false, Error); // a permanent failure is already noted by ResolveInFlight
				return;
			}
			StageRenditionFolder(Key);
		}));
}

bool UTurboTwinAssetMountSubsystem::GetRenditionFolderPrimary(int64 AssetId, const FString& Format, FString& OutPrimaryPath) const
{
	const FRenditionFile* Folder = RenditionFolders.Find(AssetMountFolder::RenditionKey(AssetId, Format));
	if (!Folder || !FPaths::FileExists(Folder->Path))
	{
		return false;
	}
	OutPrimaryPath = Folder->Path;
	return true;
}

void UTurboTwinAssetMountSubsystem::StageRenditionFolder(const FString& Key)
{
	FFolderStaging* Staging = FolderStagings.Find(Key);
	if (!Staging)
	{
		return;
	}
	const int64 AssetId = Staging->AssetId;
	const FString Format = Staging->Format;

	// The version the verified primary was downloaded for, not whatever is current now.
	const FRenditionFile* File = RenditionFiles.Find(Key);
	const TOptional<FTTaAssetFileType> Primary = File && File->VersionId != 0 ? AssetMountFolder::FindPrimaryFile(File->VersionId) : TOptional<FTTaAssetFileType>();
	UTTaDbConnection* Conn = FSTDBHelperUtilities::GetAssetConnection();
	if (!File || !Primary || !Conn || !Conn->Db || !Conn->Db->MyAssetFile)
	{
		FinishFolderStaging(Key, false, FString::Printf(
			TEXT("asset %lld: the %s file rows went away before its folder could be staged."), AssetId, *Format));
		return;
	}
	// Copied: RenditionFiles.Add below may move the entry File points at.
	const uint64 VersionId = File->VersionId;
	const FString VerifiedPath = File->Path;
	if (!AssetMountFolder::IsPlainFileLeaf(Primary->Filename))
	{
		FailedLoads.Add(Key, VersionId); // NoteLoadFailed, against the version tried: this row will not change
		FinishFolderStaging(Key, false, FString::Printf(
			TEXT("asset %lld: the %s primary filename '%s' is not a plain file name."), AssetId, *Format, *Primary->Filename));
		return;
	}

	// {asset cache dir}/{format}/v{version}/. The primary leaf is content-addressed but the
	// real-filename siblings are not, so the per-version folder is the staleness guard. The
	// asset cache dir comes from the cache path rule, not from VerifiedPath, which already
	// is the staged primary when this version was staged before.
	const FString AssetCacheDir = FPaths::GetPath(ResolveCachePath(AssetId, Primary->Hash, Primary->Filename));
	const FString FormatDir = AssetMountFolder::MakeFormatDir(AssetCacheDir, Format);
	const FString StageDir = AssetMountFolder::MakeStageDir(AssetCacheDir, Format, VersionId);
	{
		// No decoded mesh reads an evicted folder: an import holds its result in memory once
		// it finishes, and RequestGltfMesh starts no new staging while one runs for the key.
		TArray<FString> Dirs;
		IFileManager::Get().FindFiles(Dirs, *(FormatDir / TEXT("v*")), /*Files=*/false, /*Directories=*/true);
		for (const FString& Dir : Dirs)
		{
			const FString Full = FormatDir / Dir;
			if (!Full.Equals(StageDir, ESearchCase::IgnoreCase))
			{
				IFileManager::Get().DeleteDirectory(*Full, /*RequireExists=*/false, /*Tree=*/true);
				UE_LOG(LogTurboTwinAssetMount, Log, TEXT("RequestRenditionFolder(%lld): evicted superseded folder %s."), AssetId, *Full);
			}
		}
	}

	// The primary under its real filename (and extension): relative URIs resolve against its
	// folder, the importer names what it makes after the file, and a reader is picked by the
	// extension. Moved, not copied, so it is on disk once: a rename on the same volume, atomic
	// like every other cache write. RenditionFiles follows it, so GetRenditionFilePath and
	// RequestRenditionFile's fast path find it, and RequestRenditionFolder looks here next session.
	IFileManager::Get().MakeDirectory(*StageDir, /*Tree=*/true);
	const FString StagedPrimary = StageDir / Primary->Filename;
	if (!VerifiedPath.Equals(StagedPrimary, ESearchCase::IgnoreCase))
	{
		if (!IFileManager::Get().Move(*StagedPrimary, *VerifiedPath, /*Replace=*/true))
		{
			FinishFolderStaging(Key, false, FString::Printf(
				TEXT("asset %lld: could not move %s to %s."), AssetId, *VerifiedPath, *StagedPrimary));
			return;
		}
		RenditionFiles.Add(Key, FRenditionFile{ StagedPrimary, VersionId });
	}

	Staging->VersionId = VersionId;
	Staging->StageDir = StageDir;
	Staging->PrimaryPath = StagedPrimary;
	Staging->Pending.Reset();
	for (const FTTaAssetFileType& Sibling : Conn->Db->MyAssetFile->Iter())
	{
		if (Sibling.VersionId != VersionId || Sibling.FileId == Primary->FileId)
		{
			continue;
		}
		if (!AssetMountFolder::IsPlainFileLeaf(Sibling.Filename))
		{
			UE_LOG(LogTurboTwinAssetMount, Warning,
				TEXT("RequestRenditionFolder(%lld): skipped version file '%s', not a plain file name."), AssetId, *Sibling.Filename);
			continue;
		}
		if (Sibling.ChunkCount > 0)
		{
			UE_LOG(LogTurboTwinAssetMount, Warning,
				TEXT("RequestRenditionFolder(%lld): skipped version file %s, it is chunked and only whole files are staged."), AssetId, *Sibling.Filename);
			continue;
		}
		if (FPaths::FileExists(StageDir / Sibling.Filename))
		{
			continue; // per-version folder, so existence is enough
		}
		// Flat layout, staged by Filename; RelativePath is ignored (as in the editor's
		// EnsureVersionFilesThenImport), so a gltf whose URIs point into a subfolder misses those
		// files. Stage at StageDir / RelativePath, each segment leaf-checked, if exporters need it.
		FPendingFolderFile Pending;
		Pending.Filename = Sibling.Filename;
		Pending.DownloadUrl = Sibling.DownloadUrl.bHasValue ? Sibling.DownloadUrl.Value : FString();
		Pending.BlobPath = Sibling.BlobPath;
		Pending.SizeBytes = static_cast<int64>(Sibling.SizeBytes);
		Staging->Pending.Add(MoveTemp(Pending));
	}

	UE_LOG(LogTurboTwinAssetMount, Log, TEXT("RequestRenditionFolder(%lld): staging %s with %d version file(s) to fetch in %s."),
		AssetId, *Primary->Filename, Staging->Pending.Num(), *StageDir);
	FetchNextFolderFile(Key);
}

void UTurboTwinAssetMountSubsystem::FetchNextFolderFile(const FString& Key)
{
	FFolderStaging* Staging = FolderStagings.Find(Key);
	if (!Staging)
	{
		return; // torn down
	}
	Staging->HttpRequest.Reset();
	if (Staging->Pending.Num() == 0)
	{
		RenditionFolders.Add(Key, FRenditionFile{ Staging->PrimaryPath, Staging->VersionId });
		if (Staging->bSiblingFailed)
		{
			IncompleteFolders.Add(Key);
		}
		else
		{
			IncompleteFolders.Remove(Key);
		}
		FinishFolderStaging(Key, true, FString());
		return;
	}

	const FPendingFolderFile Next = Staging->Pending.Pop();
	if (!Next.DownloadUrl.IsEmpty())
	{
		DownloadFolderFile(Key, Next.Filename, Next.DownloadUrl, Next.SizeBytes);
		return;
	}
	if (Next.BlobPath.IsEmpty())
	{
		UE_LOG(LogTurboTwinAssetMount, Warning,
			TEXT("RequestRenditionFolder(%lld): version file %s has neither download_url nor blob_path, skipped."), Staging->AssetId, *Next.Filename);
		FetchNextFolderFile(Key);
		return;
	}
	PresignFolderFile(Key, Next.Filename, Next.BlobPath, Next.SizeBytes);
}

void UTurboTwinAssetMountSubsystem::PresignFolderFile(const FString& Key, const FString& Filename, const FString& BlobPath, int64 ExpectedSize)
{
	const FFolderStaging* Staging = FolderStagings.Find(Key);
	if (!Staging)
	{
		return;
	}
	UTTaDbConnection* Conn = FSTDBHelperUtilities::GetAssetConnection();
	if (!Conn || !Conn->Procedures)
	{
		UE_LOG(LogTurboTwinAssetMount, Warning,
			TEXT("RequestRenditionFolder(%lld): no asset-module connection to presign %s, skipped."), Staging->AssetId, *Filename);
		FolderStagings[Key].bSiblingFailed = true;
		FetchNextFolderFile(Key);
		return;
	}

	// A per-call waiter, as for the primary (PresignAndDownload): the dynamic callback carries no context.
	UTurboTwinBlobPresignWaiter* Waiter = NewObject<UTurboTwinBlobPresignWaiter>(this);
	Waiter->AssetId = Staging->AssetId;
	Waiter->BlobPath = BlobPath;
	Waiter->Filename = Filename;
	Waiter->ExpectedSize = ExpectedSize;
	Waiter->FolderKey = Key;
	Waiter->Owner = this;
	FolderPresignWaiters.Add(Key, Waiter);

	FTTaOnGetBlobDownloadUrlComplete Callback;
	Callback.BindDynamic(Waiter, &UTurboTwinBlobPresignWaiter::OnComplete);
	UE_LOG(LogTurboTwinAssetMount, Log,
		TEXT("RequestRenditionFolder(%lld): minting a read presign for version file %s."), Staging->AssetId, *Filename);
	Conn->Procedures->GetBlobDownloadUrl(BlobPath, Callback);
}

void UTurboTwinAssetMountSubsystem::HandleFolderPresignResult(const UTurboTwinBlobPresignWaiter& Waiter, const FString& Result, bool bSuccess)
{
	// Only the waiter this staging is waiting on: a re-sent presign silenced the old one.
	if (FolderPresignWaiters.FindRef(Waiter.FolderKey).Get() != &Waiter)
	{
		return;
	}
	const FString Key = Waiter.FolderKey;
	const FString Filename = Waiter.Filename;
	const int64 ExpectedSize = Waiter.ExpectedSize;
	FolderPresignWaiters.Remove(Key); // may free Waiter: nothing below reads it
	if (!FolderStagings.Contains(Key))
	{
		return;
	}

	FString EnvelopeError;
	const FString Url = bSuccess ? AssetMountFolder::ParsePresignEnvelope(Result, EnvelopeError) : FString();
	if (Url.IsEmpty())
	{
		UE_LOG(LogTurboTwinAssetMount, Warning,
			TEXT("RequestRenditionFolder(%lld): presign for version file %s failed (%s), skipped."),
			FolderStagings[Key].AssetId, *Filename, EnvelopeError.IsEmpty() ? TEXT("no reply or no URL") : *EnvelopeError);
		FolderStagings[Key].bSiblingFailed = true;
		FetchNextFolderFile(Key);
		return;
	}
	DownloadFolderFile(Key, Filename, Url, ExpectedSize);
}

void UTurboTwinAssetMountSubsystem::DownloadFolderFile(const FString& Key, const FString& Filename, const FString& Url, int64 ExpectedSize)
{
	FFolderStaging* Staging = FolderStagings.Find(Key);
	if (!Staging)
	{
		return;
	}

	// A sibling is buffered in RAM and checked by size only, not BLAKE3, and has no
	// resume or retry; stream and hash it like the primary if large textures or rot show up.
	const TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Req = FHttpModule::Get().CreateRequest();
	Req->SetVerb(TEXT("GET"));
	Req->SetURL(Url);
	Req->SetActivityTimeout(30.f);

	TWeakObjectPtr<UTurboTwinAssetMountSubsystem> Self(this);
	const FString Target = Staging->StageDir / Filename;
	const int64 AssetId = Staging->AssetId;
	Req->OnProcessRequestComplete().BindLambda(
		[Self, Key, Filename, Target, AssetId, ExpectedSize](FHttpRequestPtr, FHttpResponsePtr Response, bool bSuccess)
		{
			UTurboTwinAssetMountSubsystem* SelfPtr = Self.Get();
			if (!SelfPtr || !SelfPtr->FolderStagings.Contains(Key))
			{
				return; // torn down
			}
			const int32 Code = Response.IsValid() ? Response->GetResponseCode() : 0;
			bool bOk = bSuccess && Response.IsValid() && Code >= 200 && Code < 300
				&& (ExpectedSize <= 0 || Response->GetContent().Num() == ExpectedSize);
			if (bOk)
			{
				// A present staged file is never a truncated partial.
				const FString TmpPath = Target + TEXT(".tmp");
				bOk = FFileHelper::SaveArrayToFile(Response->GetContent(), *TmpPath)
					&& IFileManager::Get().Move(*Target, *TmpPath, /*Replace=*/true);
				if (!bOk)
				{
					IFileManager::Get().Delete(*TmpPath, /*RequireExists=*/false);
				}
			}
			if (!bOk)
			{
				// The mesh still loads; a missing texture or buffer degrades it, the importer says how.
				UE_LOG(LogTurboTwinAssetMount, Warning,
					TEXT("RequestRenditionFolder(%lld): download of version file %s failed (HTTP %d), skipped."), AssetId, *Filename, Code);
				SelfPtr->FolderStagings[Key].bSiblingFailed = true;
			}
			SelfPtr->FetchNextFolderFile(Key);
		});
	Staging->HttpRequest = Req;
	UE_LOG(LogTurboTwinAssetMount, Log, TEXT("RequestRenditionFolder(%lld): downloading version file %s."), AssetId, *Filename);
	Req->ProcessRequest();
}

void UTurboTwinAssetMountSubsystem::FinishFolderStaging(const FString& Key, bool bSuccess, const FString& Error)
{
	FFolderStaging Finished;
	if (!FolderStagings.RemoveAndCopyValue(Key, Finished))
	{
		return;
	}
	for (FOnAssetMountReady& Waiter : Finished.Waiters)
	{
		Waiter.ExecuteIfBound(bSuccess, Error);
	}
}

void UTurboTwinAssetMountSubsystem::ResendFolderPresigns()
{
	// Same as the primary's presigns in HandleAssetConnectionReady: a reply lost to a
	// disconnect never comes, and the staging's chain would wait forever.
	TMap<FString, TObjectPtr<UTurboTwinBlobPresignWaiter>> LostSiblings = MoveTemp(FolderPresignWaiters);
	FolderPresignWaiters.Reset();
	for (const TPair<FString, TObjectPtr<UTurboTwinBlobPresignWaiter>>& Pair : LostSiblings)
	{
		UTurboTwinBlobPresignWaiter* Waiter = Pair.Value;
		if (!Waiter || !FolderStagings.Contains(Pair.Key))
		{
			continue;
		}
		Waiter->Owner.Reset();
		UE_LOG(LogTurboTwinAssetMount, Warning,
			TEXT("RequestRenditionFolder(%lld): presign reply for %s lost to an asset-module disconnect, re-sending on the new connection."),
			Waiter->AssetId, *Waiter->Filename);
		PresignFolderFile(Pair.Key, Waiter->Filename, Waiter->BlobPath, Waiter->ExpectedSize);
	}
}

void UTurboTwinAssetMountSubsystem::TeardownRenditionFolders()
{
	// The InFlight drain in Deinitialize already failed most stagings through their primary's
	// waiter; fail what is left (a sibling mid-download).
	TMap<FString, FFolderStaging> DrainedFolders = MoveTemp(FolderStagings);
	FolderStagings.Reset();
	for (TPair<FString, FFolderStaging>& Pair : DrainedFolders)
	{
		if (Pair.Value.HttpRequest.IsValid())
		{
			Pair.Value.HttpRequest->CancelRequest();
		}
		for (FOnAssetMountReady& Waiter : Pair.Value.Waiters)
		{
			Waiter.ExecuteIfBound(false, TEXT("Subsystem deinitialized while request was in flight."));
		}
	}
	RenditionFolders.Empty();
	IncompleteFolders.Empty();
	FolderPresignWaiters.Empty();
}
