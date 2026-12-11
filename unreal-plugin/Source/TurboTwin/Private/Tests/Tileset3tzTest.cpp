// Copyright 2026 Arvikasoft.

#include "System/Tileset3tz.h"
#include "Misc/AutomationTest.h"
#include "Tileset3tzFixture.inl"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTileset3tzParseTest, "TurboTwin.Runtime.Tileset3tz.Parse",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTileset3tzHostileTest, "TurboTwin.Runtime.Tileset3tz.Hostile",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTileset3tzLookupTest, "TurboTwin.Runtime.Tileset3tz.Lookup",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

namespace
{
	// Layout of Tileset3tzFixture::Archive (see the fixture file).
	constexpr int32 Tileset3tzIndexEntryAt = 197;
	constexpr int32 Tileset3tzIndexLocalNameAt = 197 + 30;
	constexpr int32 Tileset3tzFirstRecordAt = 242;
	constexpr int32 Tileset3tzRecordSize = 24;
	constexpr int32 Tileset3tzFirstRecordOffsetAt = Tileset3tzFirstRecordAt + 16;
	constexpr int32 Tileset3tzIndexCentralAt = 492;
	constexpr int32 Tileset3tzIndexCentralNameAt = Tileset3tzIndexCentralAt + 46;
	constexpr int32 Tileset3tzEocdAt = 553;
	/** Archive offset of the first byte of Tileset3tzFixture::Zip64Tail. */
	constexpr uint64 Tileset3tzZip64TailStart = 5368710240ull;

	/** A copy of the fixture archive that a test may patch. */
	TArray<uint8> Tileset3tzArchiveCopy()
	{
		return TArray<uint8>(Tileset3tzFixture::Archive, static_cast<int32>(UE_ARRAY_COUNT(Tileset3tzFixture::Archive)));
	}

	/** The bytes of @p Bytes from @p At to the end: a tail that starts at archive offset @p At. */
	TConstArrayView<uint8> Tileset3tzTailFrom(const TArray<uint8>& Bytes, int32 At)
	{
		return MakeConstArrayView(Bytes.GetData() + At, Bytes.Num() - At);
	}

	void Tileset3tzPutLe64(TArray<uint8>& Bytes, int32 At, uint64 Value)
	{
		FMemory::Memcpy(Bytes.GetData() + At, &Value, sizeof(Value));
	}

	bool Tileset3tzDataIs(TConstArrayView<uint8> Data, const ANSICHAR* Text)
	{
		const int32 Len = FCStringAnsi::Strlen(Text);
		return Data.Num() == Len && FMemory::Memcmp(Data.GetData(), Text, static_cast<SIZE_T>(Len)) == 0;
	}

	/** TestEqual has no uint64 overload on every platform; it has an int64 one. */
	void Tileset3tzTestEqual(FAutomationTestBase& Test, const TCHAR* What, uint64 Actual, uint64 Expected)
	{
		Test.TestEqual(What, static_cast<int64>(Actual), static_cast<int64>(Expected));
	}
}

bool FTileset3tzParseTest::RunTest(const FString& Parameters)
{
	const TArray<uint8> Archive = Tileset3tzArchiveCopy();
	TurboTwin3tz::FIndex Index;
	uint64 NeedFrom = 0;
	FString Error;

	// The whole archive: three records, ascending by the MD5 of their path, and four entry offsets.
	TestTrue(TEXT("A whole archive parses."),
		TurboTwin3tz::ParseTail(Archive, 0, Index, NeedFrom, Error) == TurboTwin3tz::EParse::Ok);
	TestEqual(TEXT("The index has one record per tile entry."), Index.Records.Num(), 3);
	if (Index.Records.Num() == 3)
	{
		Tileset3tzTestEqual(*this, TEXT("Records are ascending by key: first content/r_0.glb."), Index.Records[0].Offset, 149);
		Tileset3tzTestEqual(*this, TEXT("Records are ascending by key: then tileset.json."), Index.Records[1].Offset, 0);
		Tileset3tzTestEqual(*this, TEXT("Records are ascending by key: then content/r.glb."), Index.Records[2].Offset, 98);
		TestTrue(TEXT("Keys are ascending."), Index.Records[0].KeyLo < Index.Records[1].KeyLo && Index.Records[1].KeyLo < Index.Records[2].KeyLo);
	}
	TestEqual(TEXT("Offsets hold every record offset and the index entry's own."), Index.Offsets.Num(), 4);
	if (Index.Offsets.Num() == 4)
	{
		Tileset3tzTestEqual(*this, TEXT("Offsets are ascending: 0."), Index.Offsets[0], 0);
		Tileset3tzTestEqual(*this, TEXT("Offsets are ascending: 98."), Index.Offsets[1], 98);
		Tileset3tzTestEqual(*this, TEXT("Offsets are ascending: 149."), Index.Offsets[2], 149);
		Tileset3tzTestEqual(*this, TEXT("Offsets end with the index entry."), Index.Offsets[3], Tileset3tzIndexEntryAt);
	}

	// A tail that starts one byte behind the index entry: the reader asks for the entry's start.
	TestTrue(TEXT("A tail that starts inside the index entry needs more tail."),
		TurboTwin3tz::ParseTail(Tileset3tzTailFrom(Archive, Tileset3tzIndexEntryAt + 1), Tileset3tzIndexEntryAt + 1, Index, NeedFrom, Error) == TurboTwin3tz::EParse::NeedMoreTail);
	Tileset3tzTestEqual(*this, TEXT("The longer tail starts at the index entry."), NeedFrom, Tileset3tzIndexEntryAt);
	TestEqual(TEXT("No index comes out without Ok."), Index.Records.Num(), 0);
	TestTrue(TEXT("A tail that starts at the index entry parses."),
		TurboTwin3tz::ParseTail(Tileset3tzTailFrom(Archive, Tileset3tzIndexEntryAt), Tileset3tzIndexEntryAt, Index, NeedFrom, Error) == TurboTwin3tz::EParse::Ok);
	TestEqual(TEXT("The shortest tail gives the same records."), Index.Records.Num(), 3);

	// Over 4 GiB: the index entry's offset comes from the ZIP64 extra block and lies before the tail.
	const TArray<uint8> Zip64Tail(Tileset3tzFixture::Zip64Tail, static_cast<int32>(UE_ARRAY_COUNT(Tileset3tzFixture::Zip64Tail)));
	TestTrue(TEXT("A ZIP64 tail without the index entry needs more tail."),
		TurboTwin3tz::ParseTail(Zip64Tail, Tileset3tzZip64TailStart, Index, NeedFrom, Error) == TurboTwin3tz::EParse::NeedMoreTail);
	Tileset3tzTestEqual(*this, TEXT("The longer tail starts at the 64-bit offset of the index entry."), NeedFrom, 5368709220ull);

	// A tail that starts inside the ZIP64 record (tail offset 73). The longer tail must also hold the
	// index header, which ends where the record starts and is at most 46 + 15 + 65535 bytes long.
	const uint64 LongerStart = Tileset3tzZip64TailStart + 73 - (46 + 15 + 65535);
	TestTrue(TEXT("A tail that starts behind the ZIP64 record needs more tail."),
		TurboTwin3tz::ParseTail(Tileset3tzTailFrom(Zip64Tail, 74), Tileset3tzZip64TailStart + 74, Index, NeedFrom, Error) == TurboTwin3tz::EParse::NeedMoreTail);
	Tileset3tzTestEqual(*this, TEXT("The longer tail starts the longest index header before the ZIP64 record."), NeedFrom, LongerStart);
	// That longer tail: zeros for the archive bytes up to the fixture's first byte, and the small
	// archive's index entry (local header, name, records) at the offset the index header names.
	TArray<uint8> Longer;
	Longer.AddZeroed(46 + 15 + 65535 - 73);
	FMemory::Memcpy(Longer.GetData() + static_cast<int32>(5368709220ull - LongerStart), Archive.GetData() + Tileset3tzIndexEntryAt, 30 + 15 + 3 * Tileset3tzRecordSize);
	Longer.Append(Zip64Tail);
	TestTrue(TEXT("The longer tail holds the index header and the index entry, and parses."),
		TurboTwin3tz::ParseTail(Longer, LongerStart, Index, NeedFrom, Error) == TurboTwin3tz::EParse::Ok);
	TestEqual(TEXT("The ZIP64 index header counts 48 bytes: two records."), Index.Records.Num(), 2);

	// Not an archive.
	TestTrue(TEXT("No bytes are not a zip."),
		TurboTwin3tz::ParseTail(TConstArrayView<uint8>(), 0, Index, NeedFrom, Error) == TurboTwin3tz::EParse::Error);
	TestFalse(TEXT("An error says what is wrong."), Error.IsEmpty());
	TestTrue(TEXT("21 bytes are too few for a zip."),
		TurboTwin3tz::ParseTail(Tileset3tzTailFrom(Archive, Archive.Num() - 21), static_cast<uint64>(Archive.Num() - 21), Index, NeedFrom, Error) == TurboTwin3tz::EParse::Error);
	TestTrue(TEXT("An archive that lost its last byte has no end record at its end."),
		TurboTwin3tz::ParseTail(MakeConstArrayView(Archive.GetData(), Archive.Num() - 1), 0, Index, NeedFrom, Error) == TurboTwin3tz::EParse::Error);

	// The index entry is found by its exact name, in the central directory and in its local header.
	TArray<uint8> Renamed = Tileset3tzArchiveCopy();
	Renamed[Tileset3tzIndexCentralNameAt] ^= 0x01;
	TestTrue(TEXT("An archive whose last central entry is not named as the index has no index."),
		TurboTwin3tz::ParseTail(Renamed, 0, Index, NeedFrom, Error) == TurboTwin3tz::EParse::Error);
	Renamed = Tileset3tzArchiveCopy();
	Renamed[Tileset3tzIndexLocalNameAt] ^= 0x01;
	TestTrue(TEXT("The local header of the index entry must carry the index name."),
		TurboTwin3tz::ParseTail(Renamed, 0, Index, NeedFrom, Error) == TurboTwin3tz::EParse::Error);

	// The fixture's records lie in key order in the file. Swap the first two: the reader must sort them.
	TArray<uint8> Shuffled = Tileset3tzArchiveCopy();
	FMemory::Memswap(Shuffled.GetData() + Tileset3tzFirstRecordAt, Shuffled.GetData() + Tileset3tzFirstRecordAt + Tileset3tzRecordSize, Tileset3tzRecordSize);
	TestTrue(TEXT("An index whose records are out of key order parses."),
		TurboTwin3tz::ParseTail(Shuffled, 0, Index, NeedFrom, Error) == TurboTwin3tz::EParse::Ok);
	if (Index.Records.Num() == 3)
	{
		Tileset3tzTestEqual(*this, TEXT("Records are sorted by key, not kept in file order."), Index.Records[0].Offset, 149);
	}

	// The longest comment and the longest extra field a ZIP can carry (their lengths are u16): the end
	// record and the index header then lie as far back as the reader looks for them.
	TArray<uint8> Padded = Tileset3tzArchiveCopy();
	Padded[Tileset3tzEocdAt + 20] = 0xFF;
	Padded[Tileset3tzEocdAt + 21] = 0xFF;
	Padded.AddZeroed(MAX_uint16);
	TestTrue(TEXT("An end record with the longest comment behind it is found."),
		TurboTwin3tz::ParseTail(Padded, 0, Index, NeedFrom, Error) == TurboTwin3tz::EParse::Ok);
	Padded = Tileset3tzArchiveCopy();
	Padded[Tileset3tzIndexCentralAt + 30] = 0xFF;
	Padded[Tileset3tzIndexCentralAt + 31] = 0xFF;
	Padded.InsertZeroed(Tileset3tzEocdAt, MAX_uint16);
	TestTrue(TEXT("An index header with the longest extra field behind it is found."),
		TurboTwin3tz::ParseTail(Padded, 0, Index, NeedFrom, Error) == TurboTwin3tz::EParse::Ok);

	// The index header with its sizes and its offset saturated: the ZIP64 block then holds the
	// uncompressed size, the compressed size and the local header offset, in that order.
	TArray<uint8> WideIndex = Tileset3tzArchiveCopy();
	FMemory::Memset(WideIndex.GetData() + Tileset3tzIndexCentralAt + 20, 0xFF, 8);
	FMemory::Memset(WideIndex.GetData() + Tileset3tzIndexCentralAt + 42, 0xFF, 4);
	WideIndex[Tileset3tzIndexCentralAt + 30] = 28;
	const uint8 Tileset3tzWideIndexExtra[] = { 0x01, 0x00, 0x18, 0x00, 0x99, 0, 0, 0, 0, 0, 0, 0, 0x48, 0, 0, 0, 0, 0, 0, 0, 0xC5, 0, 0, 0, 0, 0, 0, 0 };
	WideIndex.Insert(Tileset3tzWideIndexExtra, 28, Tileset3tzEocdAt);
	TestTrue(TEXT("An index header with saturated sizes and offset parses from its ZIP64 block."),
		TurboTwin3tz::ParseTail(WideIndex, 0, Index, NeedFrom, Error) == TurboTwin3tz::EParse::Ok);
	TestEqual(TEXT("The compressed size is the second value of the block: three records."), Index.Records.Num(), 3);
	if (Index.Offsets.Num() == 4)
	{
		Tileset3tzTestEqual(*this, TEXT("The local header offset is the third value of the block."), Index.Offsets[3], Tileset3tzIndexEntryAt);
	}

	return true;
}

bool FTileset3tzHostileTest::RunTest(const FString& Parameters)
{
	TurboTwin3tz::FIndex Index;
	uint64 NeedFrom = 0;
	FString Error;

	// A ZIP64 locator that points behind itself: the record would be read over the locator and past the tail.
	TArray<uint8> Zip64Tail(Tileset3tzFixture::Zip64Tail, static_cast<int32>(UE_ARRAY_COUNT(Tileset3tzFixture::Zip64Tail)));
	Tileset3tzPutLe64(Zip64Tail, Zip64Tail.Num() - 22 - 12, Tileset3tzZip64TailStart + 4096);
	TestTrue(TEXT("A ZIP64 record that does not lie before its locator is an error."),
		TurboTwin3tz::ParseTail(Zip64Tail, Tileset3tzZip64TailStart, Index, NeedFrom, Error) == TurboTwin3tz::EParse::Error);
	TestEqual(TEXT("The error names the record that is out of place."), Error, FString(TEXT("ZIP64 record out of the tail")));
	// One byte behind the real record (tail offset 73): the record would end inside its locator.
	Tileset3tzPutLe64(Zip64Tail, Zip64Tail.Num() - 22 - 12, Tileset3tzZip64TailStart + 74);
	TestTrue(TEXT("A ZIP64 record that overlaps its locator is an error."),
		TurboTwin3tz::ParseTail(Zip64Tail, Tileset3tzZip64TailStart, Index, NeedFrom, Error) == TurboTwin3tz::EParse::Error);
	TestEqual(TEXT("The record must end before its locator starts."), Error, FString(TEXT("ZIP64 record out of the tail")));
	// A locator that names a record near the archive's start, before the tail: the longer tail is clamped to byte 0.
	Tileset3tzPutLe64(Zip64Tail, Zip64Tail.Num() - 22 - 12, 5);
	TestTrue(TEXT("A ZIP64 record before the tail needs more tail."),
		TurboTwin3tz::ParseTail(Zip64Tail, 10, Index, NeedFrom, Error) == TurboTwin3tz::EParse::NeedMoreTail);
	Tileset3tzTestEqual(*this, TEXT("The longer tail never starts before the archive's first byte."), NeedFrom, 0);

	// Only the end record: its central directory is not in the tail.
	TArray<uint8> Archive = Tileset3tzArchiveCopy();
	TestTrue(TEXT("An end record whose central directory is not in the tail is an error."),
		TurboTwin3tz::ParseTail(Tileset3tzTailFrom(Archive, Tileset3tzEocdAt), Tileset3tzEocdAt, Index, NeedFrom, Error) == TurboTwin3tz::EParse::Error);

	// A record that points behind the index entry (the first record is content/r_0.glb).
	Tileset3tzPutLe64(Archive, Tileset3tzFirstRecordOffsetAt, 0xFFFFFFFFull);
	TestTrue(TEXT("Record offsets are not judged when the index is parsed."),
		TurboTwin3tz::ParseTail(Archive, 0, Index, NeedFrom, Error) == TurboTwin3tz::EParse::Ok);
	uint64 Offset = 0;
	uint64 Length = 0;
	TestFalse(TEXT("A record with no entry behind it is not a tile."),
		TurboTwin3tz::FindEntry(Index, TEXT("content/r_0.glb"), Offset, Length));
	TestTrue(TEXT("The other records still resolve."),
		TurboTwin3tz::FindEntry(Index, TEXT("tileset.json"), Offset, Length));

	return true;
}

bool FTileset3tzLookupTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("Backslashes become slashes and the leading one goes."),
		TurboTwin3tz::NormalizePath(TEXT("\\tiles\\0\\0.glb")), FString(TEXT("tiles/0/0.glb")));
	TestEqual(TEXT("Every leading slash goes."), TurboTwin3tz::NormalizePath(TEXT("//a/b")), FString(TEXT("a/b")));

	TArray<uint8> Archive = Tileset3tzArchiveCopy();
	TurboTwin3tz::FIndex Index;
	uint64 NeedFrom = 0;
	FString Error;
	if (!TestTrue(TEXT("The archive parses."),
		TurboTwin3tz::ParseTail(Archive, 0, Index, NeedFrom, Error) == TurboTwin3tz::EParse::Ok))
	{
		return true;
	}

	// Each entry: where it is, how long it is up to the next entry, and its data.
	struct FExpected
	{
		const TCHAR* Path;
		uint64 Offset;
		uint64 Length;
		const ANSICHAR* Data;
	};
	const FExpected Expected[] = {
		{ TEXT("tileset.json"), 0, 98, R"({"asset":{"version":"1.1"},"geometricError":1,"root":{}})" },
		{ TEXT("content/r.glb"), 98, 51, "glTFroot" },
		{ TEXT("content/r_0.glb"), 149, 48, "abc" },
	};
	for (const FExpected& Entry : Expected)
	{
		uint64 Offset = 0;
		uint64 Length = 0;
		TestTrue(FString::Printf(TEXT("%s is in the index."), Entry.Path), TurboTwin3tz::FindEntry(Index, Entry.Path, Offset, Length));
		Tileset3tzTestEqual(*this, *FString::Printf(TEXT("%s starts at its local header."), Entry.Path), Offset, Entry.Offset);
		Tileset3tzTestEqual(*this, *FString::Printf(TEXT("%s ends where the next entry starts."), Entry.Path), Length, Entry.Length);

		TConstArrayView<uint8> Data;
		TestTrue(FString::Printf(TEXT("%s extracts."), Entry.Path), TurboTwin3tz::ExtractEntry(
			MakeConstArrayView(Archive.GetData() + Entry.Offset, static_cast<int32>(Entry.Length)), Entry.Path, Data, Error));
		TestTrue(FString::Printf(TEXT("%s gives its own bytes."), Entry.Path), Tileset3tzDataIs(Data, Entry.Data));
	}

	uint64 UnknownOffset = 0;
	uint64 UnknownLength = 0;
	TestFalse(TEXT("A path that is not in the archive is not found."),
		TurboTwin3tz::FindEntry(Index, TEXT("content/none.glb"), UnknownOffset, UnknownLength));

	// The span of content/r.glb, bytes [98, 149).
	TConstArrayView<uint8> Data;
	const int32 SpanAt = 98;
	const int32 SpanLen = 51;
	TestFalse(TEXT("An entry is refused under another entry's path."),
		TurboTwin3tz::ExtractEntry(MakeConstArrayView(Archive.GetData() + SpanAt, SpanLen), TEXT("tileset.json"), Data, Error));
	TestFalse(TEXT("A refusal says why."), Error.IsEmpty());
	TestFalse(TEXT("A span that is one byte short is refused."),
		TurboTwin3tz::ExtractEntry(MakeConstArrayView(Archive.GetData() + SpanAt, SpanLen - 1), TEXT("content/r.glb"), Data, Error));
	TestEqual(TEXT("A refused entry gives no data."), Data.Num(), 0);
	Archive[SpanAt + 8] = 8;
	TestFalse(TEXT("A deflated entry is refused: only stored entries are read."),
		TurboTwin3tz::ExtractEntry(MakeConstArrayView(Archive.GetData() + SpanAt, SpanLen), TEXT("content/r.glb"), Data, Error));

	// The same entry as a streamed one: flag bit 3 set and no size in the local header.
	Archive = Tileset3tzArchiveCopy();
	Archive[SpanAt + 6] = 0x08;
	FMemory::Memzero(Archive.GetData() + SpanAt + 18, 4);
	TestFalse(TEXT("A streamed entry is refused: its size is not in the local header."),
		TurboTwin3tz::ExtractEntry(MakeConstArrayView(Archive.GetData() + SpanAt, SpanLen), TEXT("content/r.glb"), Data, Error));

	// content/r.glb with its sizes in a ZIP64 extra block: uncompressed size first, then compressed size.
	TArray<uint8> Wide(Tileset3tzFixture::Archive + SpanAt, SpanLen);
	FMemory::Memset(Wide.GetData() + 18, 0xFF, 8);
	Wide[28] = 20;
	const uint8 Tileset3tzWideExtra[] = { 0x01, 0x00, 0x10, 0x00, 0x99, 0, 0, 0, 0, 0, 0, 0, 0x08, 0, 0, 0, 0, 0, 0, 0 };
	Wide.Insert(Tileset3tzWideExtra, 20, 30 + 13);
	TestTrue(TEXT("A saturated entry size is read from the second value of the ZIP64 block."),
		TurboTwin3tz::ExtractEntry(Wide, TEXT("content/r.glb"), Data, Error));
	TestTrue(TEXT("The ZIP64 entry gives its own bytes."), Tileset3tzDataIs(Data, "glTFroot"));

	// The first record is content/r_0.glb. One bit more in the second half of its key: the first half
	// still matches the path, and the lookup still lands on this record.
	Archive = Tileset3tzArchiveCopy();
	Archive[Tileset3tzFirstRecordAt + 8] |= 0x01;
	TestTrue(TEXT("An archive with a changed record key parses."),
		TurboTwin3tz::ParseTail(Archive, 0, Index, NeedFrom, Error) == TurboTwin3tz::EParse::Ok);
	TestFalse(TEXT("A record that differs in the second half of the key is another entry."),
		TurboTwin3tz::FindEntry(Index, TEXT("content/r_0.glb"), UnknownOffset, UnknownLength));

	// tileset.json and content/r.glb moved 256 MiB apart: the span between them is over the limit.
	Archive = Tileset3tzArchiveCopy();
	Tileset3tzPutLe64(Archive, Tileset3tzFirstRecordOffsetAt + Tileset3tzRecordSize, 0x10000000ull);
	Tileset3tzPutLe64(Archive, Tileset3tzFirstRecordOffsetAt + 2 * Tileset3tzRecordSize, 0x20000000ull);
	TestTrue(TEXT("An archive with far record offsets parses."),
		TurboTwin3tz::ParseTail(Archive, 0, Index, NeedFrom, Error) == TurboTwin3tz::EParse::Ok);
	uint64 FarOffset = 0;
	uint64 FarLength = 1;
	TestTrue(TEXT("An entry over the span limit is still found."),
		TurboTwin3tz::FindEntry(Index, TEXT("tileset.json"), FarOffset, FarLength));
	Tileset3tzTestEqual(*this, TEXT("An entry over the span limit has length 0."), FarLength, 0);

	return true;
}

#endif
