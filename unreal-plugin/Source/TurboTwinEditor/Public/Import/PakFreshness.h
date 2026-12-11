// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Hash/Blake3.h"
#include "Import/TurboTwinAssetImportSubsystem.h"

/** @brief How a row's local pak relates to its source rendition, its import folder and the live pak. */
enum class EPakFreshness : uint8
{
	/** No local pak on disk. */
	NoPak,
	/** A newer source file (glb, usd, ...) was uploaded after the import: re-download and
	 *  reimport, then re-export and publish. The local pak is cooked from the old source. */
	SourceUpdated,
	/** The import folder changed after the pak was cooked: re-export before publishing. */
	PakStale,
	/** The local pak's background hash is still running. */
	HashPending,
	/** The local pak is what is live. */
	UpToDate,
	/** The live pak is a different file cooked from the same source as the local pak: nothing
	 *  to publish unless the content was changed in Unreal. */
	LiveSameSource,
	/** The live pak records no source (published before source stamping) and went live after
	 *  this export, so nothing tells which is better: no call to action, publish only on
	 *  purpose. Clears once a stamped pak is published or a newer source lands. */
	LiveSourceUnknown,
	/** The live pak is cooked from an older source, predates this export, or nothing is
	 *  live: publish. */
	Ready,
};

/**
 * @brief Classify @p Entry's pak from its freshness fields. Pure, no file or UObject access.
 *
 * First match wins, in enum order. The source rendition decides, never the publish time: a
 * pak is out of date when a newer source was uploaded, not when another machine published
 * later. SourceUpdated outranks PakStale because the reimport rewrites the folder anyway.
 * Pak hashes compare as parsed BLAKE3 bytes, so case does not matter; a malformed hash on
 * either side is unknown and never a match.
 */
inline EPakFreshness ClassifyPakFreshness(const FEditorAssetEntry& Entry)
{
	if (Entry.PakExportedAtUtc == FDateTime::MinValue())
	{
		return EPakFreshness::NoPak;
	}
	if (Entry.bSourceUpdateAvailable)
	{
		return EPakFreshness::SourceUpdated;
	}
	if (Entry.ContentChangedAtUtc > Entry.PakExportedAtUtc)
	{
		return EPakFreshness::PakStale;
	}
	if (Entry.LocalPakHash.IsEmpty())
	{
		return EPakFreshness::HashPending;
	}
	if (Entry.PakVersion >= 0)
	{
		// Validate before parsing: FBlake3Hash's hex constructor checks the length and
		// asserts on a non-hex character.
		auto TryParse = [](const FString& Hex, FBlake3Hash& OutHash)
		{
			if (Hex.Len() != 2 * static_cast<int32>(sizeof(FBlake3Hash::ByteArray)))
			{
				return false;
			}
			for (const TCHAR Char : Hex)
			{
				if (!FChar::IsHexDigit(Char))
				{
					return false;
				}
			}
			OutHash = FBlake3Hash(FStringView(Hex));
			return true;
		};
		FBlake3Hash Local;
		FBlake3Hash Live;
		const bool bLiveKnown = TryParse(Entry.LivePakHash, Live);
		if (bLiveKnown && TryParse(Entry.LocalPakHash, Local) && Local == Live)
		{
			return EPakFreshness::UpToDate;
		}
		// The local pak is cooked from ImportedSourceHash (not SourceUpdated, not PakStale), so
		// a live pak stamped with the same source carries the same source content.
		if (!Entry.LivePakSourceHash.IsEmpty()
			&& Entry.LivePakSourceHash.Equals(Entry.ImportedSourceHash, ESearchCase::IgnoreCase))
		{
			return EPakFreshness::LiveSameSource;
		}
		// Legacy live pak: without a source the publish time is the only hint left, and it
		// only earns a neutral state, never a warning. An unknown live hash proves no
		// difference, so it stays Ready.
		if (bLiveKnown && Entry.LivePakSourceHash.IsEmpty() && Entry.PublishedAtUtc > Entry.PakExportedAtUtc)
		{
			return EPakFreshness::LiveSourceUnknown;
		}
	}
	return EPakFreshness::Ready;
}

/**
 * @brief True when @p Entry's live pak records no source yet and the current import can vouch
 *        for one: the import is this org's and still matches the newest source upload, so its
 *        ImportedSourceHash is what UTurboTwinAssetImportSubsystem::RecordLivePakSource writes.
 */
inline bool CanRecordLivePakSource(const FEditorAssetEntry& Entry)
{
	return Entry.PakVersion >= 0 && Entry.LivePakFileId != 0 && Entry.LivePakSourceHash.IsEmpty()
		&& !Entry.ImportedSourceHash.IsEmpty() && !Entry.bSourceUpdateAvailable && !Entry.bForeignRecord;
}
