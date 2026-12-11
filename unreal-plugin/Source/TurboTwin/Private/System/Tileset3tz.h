// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"

/**
 * @brief Reader for the packed 3D Tiles archive (.3tz): a ZIP of stored entries whose last entry,
 * "@3dtilesIndex1@", maps MD5(path) to the offset of that entry's local file header.
 *
 * Bytes in, structs out: no I/O, no engine state, no log. The archive comes from an uploader, so
 * every read of the input is range-checked and a bad archive is an error, never a crash.
 */
namespace TurboTwin3tz
{
	/** Bytes read from the end of the archive on the first read. */
	inline constexpr int64 TailBytes = 512 * 1024;
	/** Largest entry (local header + data), and largest second tail read, handed out in one piece. */
	inline constexpr int64 MaxEntrySpan = 64 * 1024 * 1024;

	/** One index record. The key is the MD5 of the entry path as two little-endian u64. */
	struct FIndexRecord
	{
		uint64 KeyLo = 0;
		uint64 KeyHi = 0;
		uint64 Offset = 0;
	};

	/** The parsed index of one archive. */
	struct FIndex
	{
		/** Ascending by (KeyLo, KeyHi). */
		TArray<FIndexRecord> Records;
		/** Every record offset and the index entry's own offset, ascending. */
		TArray<uint64> Offsets;
	};

	enum class EParse : uint8
	{
		Ok,
		NeedMoreTail,
		Error
	};

	/**
	 * @brief Parse the end of an archive.
	 * @param Tail        Archive bytes [TailStart, TailStart + Tail.Num()); they must end at the archive's end.
	 * @param OutNeedFrom On NeedMoreTail: a needed record starts before TailStart; read [OutNeedFrom, end) and call again.
	 * @param OutError    On Error: what is wrong with the archive.
	 */
	EParse ParseTail(TConstArrayView<uint8> Tail, uint64 TailStart, FIndex& OutIndex, uint64& OutNeedFrom, FString& OutError);

	/** @brief '\' becomes '/', then every leading '/' is removed. Nothing else: the caller percent-decodes. */
	FString NormalizePath(const FString& Path);

	/**
	 * @brief The entry whose MD5 equals that of @p NormalizedPath.
	 * @param OutLength Bytes from its local header to the next entry; 0 when that is more than MaxEntrySpan.
	 * @return False when there is no such entry, or when no entry follows it (not a tile).
	 */
	bool FindEntry(const FIndex& Index, const FString& NormalizedPath, uint64& OutOffset, uint64& OutLength);

	/**
	 * @brief Check one entry and return a view of its data inside @p Span.
	 * @param Span The bytes FindEntry named. Checked: local header, entry name, "stored".
	 */
	bool ExtractEntry(TConstArrayView<uint8> Span, const FString& NormalizedPath, TConstArrayView<uint8>& OutData, FString& OutError);
}
