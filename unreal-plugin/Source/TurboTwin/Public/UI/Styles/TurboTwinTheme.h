// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Styling/SlateTypes.h"
#include "TurboTwinTheme.generated.h"

/**
 * Colors and styles of the TurboTwin viewport UI.
 *
 * The defaults are the TurboTwin web console's design tokens (webclient/src/theme/tokens.ts),
 * so the Unreal viewer and the web console read as one product. Widgets take the theme from
 * UTurboTwinThemeLibrary::GetTheme() unless SetTheme() gave them one of their own.
 */
USTRUCT(BlueprintType)
struct FTurboTwinTheme
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Theme")
	FLinearColor BgDeepest = FLinearColor(FColor(0x0a, 0x0a, 0x0a));
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Theme")
	FLinearColor BgDefault = FLinearColor(FColor(0x0d, 0x0d, 0x0d));
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Theme")
	FLinearColor BgPaper = FLinearColor(FColor(0x16, 0x16, 0x16));
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Theme")
	FLinearColor BgElevated = FLinearColor(FColor(0x1a, 0x1a, 0x1a));
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Theme")
	FLinearColor BgHover = FLinearColor(FColor(0x1f, 0x1f, 0x1f));
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Theme")
	FLinearColor BgActive = FLinearColor(FColor(0x25, 0x25, 0x25));
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Theme")
	FLinearColor PrimaryMain = FLinearColor(FColor(0xe0, 0x70, 0x12));
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Theme")
	FLinearColor PrimaryLight = FLinearColor(FColor(0xf0, 0x85, 0x26));
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Theme")
	FLinearColor PrimaryDark = FLinearColor(FColor(0xc4, 0x5f, 0x0a));
	/** The second accent (teal), for what sits next to the primary: links, secondary highlights. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Theme")
	FLinearColor SecondaryMain = FLinearColor(FColor(0x14, 0xb8, 0xa6));
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Theme")
	FLinearColor TextPrimary = FLinearColor(FColor(0xfa, 0xfa, 0xfa));
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Theme")
	FLinearColor TextSecondary = FLinearColor(FColor(0xa1, 0xa1, 0xaa));
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Theme")
	FLinearColor TextMuted = FLinearColor(FColor(0x71, 0x71, 0x7a));
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Theme")
	FLinearColor BorderDefault = FLinearColor(FColor(0x3f, 0x3f, 0x46));
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Theme")
	FLinearColor BorderSubtle = FLinearColor(FColor(0x27, 0x27, 0x2a));

	/** Status colors: connected and on (success), a warning alert (warning), a critical alert or an error (error). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Theme|Status")
	FLinearColor StatusSuccess = FLinearColor(FColor(0x22, 0xc5, 0x5e));
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Theme|Status")
	FLinearColor StatusWarning = FLinearColor(FColor(0xf5, 0x9e, 0x0b));
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Theme|Status")
	FLinearColor StatusError = FLinearColor(FColor(0xef, 0x44, 0x44));
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Theme|Status")
	FLinearColor StatusInfo = FLinearColor(FColor(0x3b, 0x82, 0xf6));

	/** Optional custom button styles. If not set, they will be generated from colors. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Theme")
	FButtonStyle PrimaryButtonStyle;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Theme")
	FButtonStyle SecondaryButtonStyle;
};
