// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"

#define MAKE_TEXTBLOCK(StringLiteral, FontStyle) \
    SNew(STextBlock) \
    .Text(FText::FromString(TEXT(StringLiteral))) \
    .Font(FontStyle)

#define MAKE_TEXTBLOCK_FROM_FSTRING(String, FontStyle) \
    SNew(STextBlock) \
    .Text(FText::FromString(String)) \
    .Font(FontStyle)

/**
 * 
 */
class TURBOTWINCOMMON_API UiUtilities
{
public:
	UiUtilities();
	~UiUtilities();

    static EVisibility GetVisibilityFromBoolean(bool Visible);
    static inline TSharedPtr<FSlateBrush> SetIconFromPath(const TCHAR* Path, UTexture2D* Texture, FVector2D Size = FVector2D(12, 12))
	{
		Texture = LoadObject<UTexture2D>(nullptr, Path);
		if (Texture)
		{
			TSharedRef<FSlateBrush> Brush = MakeShared<FSlateBrush>();
			Brush->SetResourceObject(Texture);
			Brush->ImageSize = FVector2D(12, 12);
			return Brush;
		}
		return nullptr;
	}
};
