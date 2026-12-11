// Copyright 2026 Arvikasoft.

#include "Styles/TurboTwinIcons.h"

#include "Brushes/SlateImageBrush.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Styling/StyleDefaults.h"

DEFINE_LOG_CATEGORY_STATIC(LogTurboTwinIcons, Log, All);

namespace
{
	/** The SVG text of every concept, compiled in so a packaged build needs no staged loose files. */
	const TCHAR* FindSvg(FName Concept)
	{
		struct FEntry { const TCHAR* Name; const TCHAR* Svg; };
		static const FEntry Entries[] = {
#define TT_ICON_SVG(Name, Svg) { TEXT(Name), TEXT(Svg) },
#include "Styles/TurboTwinIconSvgs.g.inl"
#undef TT_ICON_SVG
		};
		for (const FEntry& Entry : Entries)
		{
			if (Concept == FName(Entry.Name))
			{
				return Entry.Svg;
			}
		}
		return nullptr;
	}

	/** Saved/TurboTwinIcons, switched to the user temp dir once a write there fails. */
	FString& CurrentIconDir()
	{
		static FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("TurboTwinIcons"));
		return Dir;
	}

	/** Makes Path hold Svg: rewritten only on a change (so a running editor and a game process never
	 *  fight over it), through a .tmp file and a move so a reader never sees half a file. */
	bool WriteSvg(const FString& Path, const TCHAR* Svg)
	{
		FString OnDisk;
		if (FFileHelper::LoadFileToString(OnDisk, *Path) && OnDisk.Equals(Svg, ESearchCase::CaseSensitive)) // FString == ignores case; path commands do not
		{
			return true;
		}
		const FString Tmp = Path + TEXT(".tmp");
		return FFileHelper::SaveStringToFile(FString(Svg), *Tmp)
			&& IFileManager::Get().Move(*Path, *Tmp, /*Replace*/ true, /*EvenIfReadOnly*/ true);
	}
}

FString TurboTwinIcons::IconDir()
{
	return CurrentIconDir();
}

const FSlateBrush* TurboTwinIcons::Get(FName Concept)
{
	// Brushes live until process exit (Slate keeps raw pointers to them), about 80 small structs.
	static TMap<FName, TUniquePtr<FSlateVectorImageBrush>> Brushes;
	if (const TUniquePtr<FSlateVectorImageBrush>* Found = Brushes.Find(Concept))
	{
		return Found->Get();
	}

	const TCHAR* Svg = FindSvg(Concept);
	if (!Svg)
	{
		UE_LOG(LogTurboTwinIcons, Warning, TEXT("Unknown icon concept '%s'; add it to the SDK icon vocabulary and regenerate"), *Concept.ToString());
		return FStyleDefaults::GetNoBrush();
	}

	const FString File = Concept.ToString() + TEXT(".svg");
	FString Path = IconDir() / File;
	if (!WriteSvg(Path, Svg))
	{
		// A read-only install or a full disk: fall back to the user temp dir for this and later icons.
		const FString Fallback = FPaths::ConvertRelativePathToFull(FString(FPlatformProcess::UserTempDir()) / TEXT("TurboTwinIcons"));
		UE_LOG(LogTurboTwinIcons, Warning, TEXT("Could not write icon %s; using %s"), *Path, *Fallback);
		CurrentIconDir() = Fallback;
		Path = Fallback / File;
		if (!WriteSvg(Path, Svg))
		{
			UE_LOG(LogTurboTwinIcons, Warning, TEXT("Could not write icon %s; it will draw blank"), *Path);
		}
	}

	TUniquePtr<FSlateVectorImageBrush>& Brush = Brushes.Add(Concept, MakeUnique<FSlateVectorImageBrush>(Path, FVector2D(16.0, 16.0), FLinearColor::White));
	return Brush.Get();
}

FSlateBrush TurboTwinIcons::Sized(const FSlateBrush* Brush, FVector2D Size)
{
	FSlateBrush Copy = Brush ? *Brush : *FStyleDefaults::GetNoBrush();
	Copy.SetImageSize(Size);
	return Copy;
}

#define TT_ICON(Group, Concept, Name) \
	const FSlateBrush* TurboTwinIcons::Group::Concept() { return TurboTwinIcons::Get(TEXT(Name)); }
#include "Styles/TurboTwinIconList.g.h"
#undef TT_ICON
