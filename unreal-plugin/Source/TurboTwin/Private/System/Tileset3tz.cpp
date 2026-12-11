// Copyright 2026 Arvikasoft.

#include "System/Tileset3tz.h"

#include "Algo/BinarySearch.h"
#include "Misc/SecureHash.h"

namespace TurboTwin3tz
{
	namespace
	{
		// Every multi-byte field of a ZIP is little-endian, and the readers below copy bytes as they are.
		static_assert(PLATFORM_LITTLE_ENDIAN, "The 3tz reader copies little-endian fields without a byte swap.");

		// Signatures as the little-endian u32 of their four bytes ("PK" + two more).
		constexpr uint32 SigLocal = 0x04034b50;
		constexpr uint32 SigCentral = 0x02014b50;
		constexpr uint32 SigEocd = 0x06054b50;
		constexpr uint32 SigZip64Record = 0x06064b50;
		constexpr uint32 SigZip64Locator = 0x07064b50;

		// Sizes of the fixed parts.
		constexpr uint64 LocalSize = 30;
		constexpr uint64 CentralSize = 46;
		constexpr uint64 EocdSize = 22;
		constexpr uint64 Zip64RecordSize = 56;
		constexpr uint64 Zip64LocatorSize = 20;
		constexpr uint64 RecordSize = 24;

		/** A 32-bit size or offset with this value has its real value in the ZIP64 extra block. */
		constexpr uint32 Saturated32 = 0xFFFFFFFF;

		/** Name of the index entry. */
		constexpr ANSICHAR IndexName[] = "@3dtilesIndex1@";
		constexpr uint16 IndexNameLen = 15;

		/**
		 * The one bounds rule: [At, At + Len) lies inside Num bytes. It has no sum, so nothing can overflow.
		 * Every read of archive bytes goes through Slice, which applies it; no other code may index the
		 * input, because a Shipping build compiles the array view's own range check out.
		 */
		bool Fits(uint64 Num, uint64 At, uint64 Len)
		{
			return At <= Num && Len <= Num - At;
		}

		/** The bytes [At, At + Len) of @p View; false when they do not fit. */
		bool Slice(TConstArrayView<uint8> View, uint64 At, uint64 Len, TConstArrayView<uint8>& Out)
		{
			if (!Fits(static_cast<uint64>(View.Num()), At, Len))
			{
				return false;
			}
			Out = TConstArrayView<uint8>(View.GetData() + At, static_cast<int32>(Len));
			return true;
		}

		template <typename T>
		bool ReadLe(TConstArrayView<uint8> View, uint64 At, T& Out)
		{
			TConstArrayView<uint8> Bytes;
			if (!Slice(View, At, sizeof(T), Bytes))
			{
				return false;
			}
			FMemory::Memcpy(&Out, Bytes.GetData(), sizeof(T));
			return true;
		}

		bool Le16(TConstArrayView<uint8> View, uint64 At, uint16& Out) { return ReadLe(View, At, Out); }
		bool Le32(TConstArrayView<uint8> View, uint64 At, uint32& Out) { return ReadLe(View, At, Out); }
		bool Le64(TConstArrayView<uint8> View, uint64 At, uint64& Out) { return ReadLe(View, At, Out); }

		/** True when the four bytes at @p At are the signature @p Sig. */
		bool HasSig(TConstArrayView<uint8> View, uint64 At, uint32 Sig)
		{
			uint32 Found = 0;
			return Le32(View, At, Found) && Found == Sig;
		}

		/** True when the @p Len bytes at @p At equal @p Expected. */
		bool BytesAre(TConstArrayView<uint8> View, uint64 At, const void* Expected, uint64 Len)
		{
			TConstArrayView<uint8> Bytes;
			return Slice(View, At, Len, Bytes) && (Len == 0 || FMemory::Memcmp(Bytes.GetData(), Expected, Len) == 0);
		}

		/**
		 * A value of the ZIP64 extra block (id 0x0001) inside the extra field @p Extra.
		 * @param Rank Position of the value among the values that are present. The block holds a u64 only
		 *             for each saturated 32-bit field, in the order uncompressed size, compressed size,
		 *             local header offset.
		 */
		bool Zip64ExtraValue(TConstArrayView<uint8> Extra, uint64 Rank, uint64& Out)
		{
			uint64 At = 0;
			uint16 Id = 0;
			uint16 Len = 0;
			// At stays at or below the view's size (an int32) after every pass, so these sums cannot overflow.
			while (Le16(Extra, At, Id) && Le16(Extra, At + 2, Len))
			{
				TConstArrayView<uint8> Body;
				if (!Slice(Extra, At + 4, Len, Body))
				{
					return false;
				}
				if (Id == 0x0001)
				{
					return Le64(Body, Rank * 8, Out);
				}
				At += 4 + uint64(Len);
			}
			return false;
		}

		EParse Fail(FString& OutError, const TCHAR* Why)
		{
			OutError = Why;
			return EParse::Error;
		}
	}

	EParse ParseTail(TConstArrayView<uint8> Tail, uint64 TailStart, FIndex& OutIndex, uint64& OutNeedFrom, FString& OutError)
	{
		OutIndex = FIndex();
		OutNeedFrom = 0;
		OutError.Reset();
		const uint64 Num = static_cast<uint64>(Tail.Num());

		// 1. The end of central directory record: the last signature whose record and comment end
		// exactly at the archive's end.
		if (Num < EocdSize)
		{
			return Fail(OutError, TEXT("not a zip"));
		}
		uint64 Pos = Num - EocdSize;
		// The comment length is a u16, so no record further back than this can end at the archive's end.
		const uint64 EocdFloor = Pos > MAX_uint16 ? Pos - MAX_uint16 : 0;
		for (;;)
		{
			uint16 EocdCommentLen = 0;
			if (HasSig(Tail, Pos, SigEocd) && Le16(Tail, Pos + 20, EocdCommentLen) && Pos + EocdSize + EocdCommentLen == Num)
			{
				break;
			}
			if (Pos == EocdFloor)
			{
				return Fail(OutError, TEXT("not a zip"));
			}
			--Pos;
		}
		uint32 CdSize32 = 0;
		uint32 CdOffset32 = 0;
		if (!Le32(Tail, Pos + 12, CdSize32) || !Le32(Tail, Pos + 16, CdOffset32))
		{
			return Fail(OutError, TEXT("not a zip"));
		}

		// 2. Where the central directory ends, as an offset into the tail: at the end of central
		// directory record, or at the ZIP64 record when the 32-bit fields are saturated.
		// The ZIP64 record is read only when a 32-bit field is saturated, as the packers write
		// it. An archive with a ZIP64 record for its entry count alone gets "no 3tz index". Upgrade: follow
		// the locator whenever it is there, if an archive from another packer has to load.
		uint64 CdEndRel = Pos;
		if (CdSize32 == Saturated32 || CdOffset32 == Saturated32)
		{
			uint64 RecordAbs = 0;
			if (Pos < Zip64LocatorSize || !HasSig(Tail, Pos - Zip64LocatorSize, SigZip64Locator) || !Le64(Tail, Pos - 12, RecordAbs))
			{
				return Fail(OutError, TEXT("saturated EOCD without a ZIP64 locator"));
			}
			if (RecordAbs < TailStart)
			{
				// The next read must also hold the directory's last header, which ends where the record starts.
				const uint64 Back = CentralSize + IndexNameLen + MAX_uint16;
				OutNeedFrom = RecordAbs > Back ? RecordAbs - Back : 0;
				return EParse::NeedMoreTail;
			}
			// The record must lie before its locator.
			const uint64 RecordRel = RecordAbs - TailStart;
			if (!Fits(Pos - Zip64LocatorSize, RecordRel, Zip64RecordSize))
			{
				return Fail(OutError, TEXT("ZIP64 record out of the tail"));
			}
			if (!HasSig(Tail, RecordRel, SigZip64Record))
			{
				return Fail(OutError, TEXT("bad ZIP64 record signature"));
			}
			CdEndRel = RecordRel;
		}

		// 3. The index is the last central directory entry and has no comment, so the one central
		// header with the index name that ends exactly where the directory ends is it.
		const uint64 InEnd = FMath::Min(CdEndRel, Num);
		if (InEnd < CentralSize + IndexNameLen)
		{
			return Fail(OutError, TEXT("no 3tz index"));
		}
		uint64 CentralAt = InEnd - (CentralSize + IndexNameLen);
		// The extra length is a u16, so no header further back than this can end where the directory ends.
		const uint64 CentralFloor = CentralAt > MAX_uint16 ? CentralAt - MAX_uint16 : 0;
		uint16 ExtraLen = 0;
		for (;;)
		{
			uint16 NameLen = 0;
			uint16 CommentLen = 0;
			if (HasSig(Tail, CentralAt, SigCentral)
				&& Le16(Tail, CentralAt + 28, NameLen) && NameLen == IndexNameLen
				&& Le16(Tail, CentralAt + 30, ExtraLen)
				&& Le16(Tail, CentralAt + 32, CommentLen) && CommentLen == 0
				&& CentralAt + CentralSize + NameLen + ExtraLen == CdEndRel
				&& BytesAre(Tail, CentralAt + CentralSize, IndexName, IndexNameLen))
			{
				break;
			}
			if (CentralAt == CentralFloor)
			{
				return Fail(OutError, TEXT("no 3tz index"));
			}
			--CentralAt;
		}
		uint16 Method = 0;
		uint32 Comp32 = 0;
		uint32 Uncomp32 = 0;
		uint32 Local32 = 0;
		TConstArrayView<uint8> Extra;
		if (!Le16(Tail, CentralAt + 10, Method) || !Le32(Tail, CentralAt + 20, Comp32) || !Le32(Tail, CentralAt + 24, Uncomp32)
			|| !Le32(Tail, CentralAt + 42, Local32) || !Slice(Tail, CentralAt + CentralSize + IndexNameLen, ExtraLen, Extra))
		{
			return Fail(OutError, TEXT("no 3tz index"));
		}
		if (Method != 0)
		{
			return Fail(OutError, TEXT("the index must be stored"));
		}
		const uint64 UncompSaturated = Uncomp32 == Saturated32 ? 1 : 0;
		const uint64 CompSaturated = Comp32 == Saturated32 ? 1 : 0;
		uint64 CompSize = Comp32;
		uint64 LocalOffset = Local32;
		if (Comp32 == Saturated32 && !Zip64ExtraValue(Extra, UncompSaturated, CompSize))
		{
			return Fail(OutError, TEXT("saturated index size without a ZIP64 value"));
		}
		if (Local32 == Saturated32 && !Zip64ExtraValue(Extra, UncompSaturated + CompSaturated, LocalOffset))
		{
			return Fail(OutError, TEXT("saturated index offset without a ZIP64 value"));
		}

		// 4. The index entry itself may start before the tail.
		if (LocalOffset < TailStart)
		{
			OutNeedFrom = LocalOffset;
			return EParse::NeedMoreTail;
		}

		// 5. The local header of the index entry, then its data: the records.
		const uint64 EntryRel = LocalOffset - TailStart;
		TConstArrayView<uint8> Entry;
		uint16 LocalNameLen = 0;
		uint16 LocalExtraLen = 0;
		if (EntryRel > Num || !Slice(Tail, EntryRel, Num - EntryRel, Entry)
			|| !HasSig(Entry, 0, SigLocal)
			|| !Le16(Entry, 26, LocalNameLen) || !Le16(Entry, 28, LocalExtraLen)
			|| LocalNameLen != IndexNameLen || !BytesAre(Entry, LocalSize, IndexName, IndexNameLen))
		{
			return Fail(OutError, TEXT("the index entry has a bad local header"));
		}
		TConstArrayView<uint8> Payload;
		if (!Slice(Entry, LocalSize + LocalNameLen + LocalExtraLen, CompSize, Payload))
		{
			return Fail(OutError, TEXT("the index is cut off"));
		}
		if (CompSize % RecordSize != 0)
		{
			return Fail(OutError, TEXT("the index length is not a multiple of 24"));
		}

		// 6. Records by key for the lookup; every entry offset, and the index entry's own as the last
		// bound, for the entry lengths.
		FIndex Index;
		const int32 RecordCount = Payload.Num() / static_cast<int32>(RecordSize);
		Index.Records.Reserve(RecordCount);
		Index.Offsets.Reserve(RecordCount + 1);
		for (uint64 RecordAt = 0; RecordAt < CompSize; RecordAt += RecordSize)
		{
			FIndexRecord Record;
			if (!Le64(Payload, RecordAt, Record.KeyLo) || !Le64(Payload, RecordAt + 8, Record.KeyHi) || !Le64(Payload, RecordAt + 16, Record.Offset))
			{
				return Fail(OutError, TEXT("the index is cut off"));
			}
			Index.Records.Add(Record);
			Index.Offsets.Add(Record.Offset);
		}
		Index.Offsets.Add(LocalOffset);
		Index.Records.Sort([](const FIndexRecord& A, const FIndexRecord& B)
		{
			return A.KeyLo != B.KeyLo ? A.KeyLo < B.KeyLo : A.KeyHi < B.KeyHi;
		});
		Index.Offsets.Sort();
		OutIndex = MoveTemp(Index);
		return EParse::Ok;
	}

	FString NormalizePath(const FString& Path)
	{
		FString Out = Path.Replace(TEXT("\\"), TEXT("/"), ESearchCase::CaseSensitive);
		int32 Lead = 0;
		while (Lead < Out.Len() && Out[Lead] == TEXT('/'))
		{
			++Lead;
		}
		Out.RightChopInline(Lead, EAllowShrinking::No);
		return Out;
	}

	bool FindEntry(const FIndex& Index, const FString& NormalizedPath, uint64& OutOffset, uint64& OutLength)
	{
		OutOffset = 0;
		OutLength = 0;

		// The key is the MD5 of the path's UTF-8 bytes, as two little-endian u64.
		const FTCHARToUTF8 Utf8(*NormalizedPath);
		uint8 Digest[16];
		FMD5 Md5;
		Md5.Update(reinterpret_cast<const uint8*>(Utf8.Get()), static_cast<uint64>(Utf8.Length()));
		Md5.Final(Digest);
		uint64 KeyLo = 0;
		uint64 KeyHi = 0;
		FMemory::Memcpy(&KeyLo, Digest, sizeof(KeyLo));
		FMemory::Memcpy(&KeyHi, Digest + sizeof(KeyLo), sizeof(KeyHi));

		// Lower bound in the records, which are ascending by (KeyLo, KeyHi).
		int32 Lo = 0;
		int32 Hi = Index.Records.Num();
		while (Lo < Hi)
		{
			const int32 Mid = Lo + (Hi - Lo) / 2;
			const FIndexRecord& Probe = Index.Records[Mid];
			if (Probe.KeyLo < KeyLo || (Probe.KeyLo == KeyLo && Probe.KeyHi < KeyHi))
			{
				Lo = Mid + 1;
			}
			else
			{
				Hi = Mid;
			}
		}
		// Only the first record with an equal MD5 is tried. A second path with the same MD5
		// gets an error from ExtractEntry's name check, never another entry's bytes. Return every
		// equal-hash record if such an archive ever appears.
		if (!Index.Records.IsValidIndex(Lo) || Index.Records[Lo].KeyLo != KeyLo || Index.Records[Lo].KeyHi != KeyHi)
		{
			return false;
		}
		const uint64 Offset = Index.Records[Lo].Offset;

		// The entry ends where the next one starts. The index entry is the last one, so a record with
		// nothing behind it points at or behind the index: not a tile.
		const int32 Next = Algo::UpperBound(Index.Offsets, Offset);
		if (!Index.Offsets.IsValidIndex(Next))
		{
			return false;
		}
		const uint64 Length = Index.Offsets[Next] - Offset;
		OutOffset = Offset;
		// An entry over MaxEntrySpan is refused (length 0), because an entry is read and
		// handed out as one block of memory. Read and serve it in pieces if tiles ever get that large.
		OutLength = Length > static_cast<uint64>(MaxEntrySpan) ? 0 : Length;
		return true;
	}

	bool ExtractEntry(TConstArrayView<uint8> Span, const FString& NormalizedPath, TConstArrayView<uint8>& OutData, FString& OutError)
	{
		OutData = TConstArrayView<uint8>();
		OutError.Reset();

		uint16 Flags = 0;
		uint16 Method = 0;
		uint32 Comp32 = 0;
		uint16 NameLen = 0;
		uint16 ExtraLen = 0;
		if (!Fits(static_cast<uint64>(Span.Num()), 0, LocalSize) || !HasSig(Span, 0, SigLocal)
			|| !Le16(Span, 6, Flags) || !Le16(Span, 8, Method) || !Le32(Span, 18, Comp32)
			|| !Le16(Span, 26, NameLen) || !Le16(Span, 28, ExtraLen))
		{
			OutError = TEXT("bad local file header");
			return false;
		}

		// The index maps a hash, not a name: the name in the header says whose bytes these are.
		const FTCHARToUTF8 Utf8(*NormalizedPath);
		if (Utf8.Length() != NameLen || !BytesAre(Span, LocalSize, Utf8.Get(), NameLen))
		{
			OutError = TEXT("another entry at this offset");
			return false;
		}
		if (Comp32 == 0 && (Flags & 0x0008) != 0)
		{
			OutError = TEXT("streamed entry: its size is not in the local header");
			return false;
		}
		// Stored entries only (method 0); the packers write stored entries only. Inflate
		// here when an archive from another packer has to load.
		if (Method != 0)
		{
			OutError = FString::Printf(TEXT("compression method %d is not supported, only stored entries are"), static_cast<int32>(Method));
			return false;
		}

		uint64 CompSize = Comp32;
		if (Comp32 == Saturated32)
		{
			// A local header's ZIP64 block holds the uncompressed size, then the compressed size.
			TConstArrayView<uint8> Extra;
			if (!Slice(Span, LocalSize + NameLen, ExtraLen, Extra) || !Zip64ExtraValue(Extra, 1, CompSize))
			{
				OutError = TEXT("saturated entry size without a ZIP64 value");
				return false;
			}
		}
		if (!Slice(Span, LocalSize + NameLen + ExtraLen, CompSize, OutData))
		{
			OutError = TEXT("the entry is cut off");
			return false;
		}
		return true;
	}
}
