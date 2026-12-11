// Copyright 2026 Arvikasoft.

#include "Import/TurboTwinImportRecord.h"

#include "AssetRegistry/AssetData.h"
#include "UObject/AssetRegistryTagsContext.h"

namespace TurboTwinImportRecordTags
{
	const FName ContentHash(TEXT("TTContentHash"));
	const FName SourceModule(TEXT("TTSourceModule"));
	const FName ImportedObjectPaths(TEXT("TTImportedObjectPaths"));
	/** '|' is in INVALID_OBJECTNAME_CHARACTERS, so it never occurs inside an object path. */
	const TCHAR* const PathDelimiter = TEXT("|");
}

void UTurboTwinImportRecord::GetAssetRegistryTags(FAssetRegistryTagsContext Context) const
{
	Super::GetAssetRegistryTags(Context);
	Context.AddTag(FAssetRegistryTag(TurboTwinImportRecordTags::ContentHash, ContentHash, FAssetRegistryTag::TT_Hidden));
	Context.AddTag(FAssetRegistryTag(TurboTwinImportRecordTags::SourceModule, SourceModule, FAssetRegistryTag::TT_Hidden));
	Context.AddTag(FAssetRegistryTag(TurboTwinImportRecordTags::ImportedObjectPaths,
		FString::Join(ImportedObjectPaths, TurboTwinImportRecordTags::PathDelimiter), FAssetRegistryTag::TT_Hidden));
}

bool UTurboTwinImportRecord::ReadRegistryTags(const FAssetData& AssetData, FString& OutContentHash, TArray<FString>* OutImportedObjectPaths, FString* OutSourceModule)
{
	FString Hash;
	if (!AssetData.GetTagValue(TurboTwinImportRecordTags::ContentHash, Hash))
	{
		return false;
	}
	OutContentHash = MoveTemp(Hash);
	if (OutImportedObjectPaths)
	{
		AssetData.GetTagValueRef<FString>(TurboTwinImportRecordTags::ImportedObjectPaths)
			.ParseIntoArray(*OutImportedObjectPaths, TurboTwinImportRecordTags::PathDelimiter, /*InCullEmpty=*/true);
	}
	if (OutSourceModule)
	{
		*OutSourceModule = AssetData.GetTagValueRef<FString>(TurboTwinImportRecordTags::SourceModule);
	}
	return true;
}
