// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Math/Color.h"

/**
 * @brief Per-model color generator that mirrors the webclient's
 *        `generateColorForModel` (see `webclient/src/utils/colorMaps.ts`).
 *
 * Hue for a model in the core `dtdl_interface` table is its rank in the
 * byte-sorted registry times the golden angle (`registerModelHues` in the
 * webclient, `ModelHues` in the bevy client), so registered models are
 * spread apart instead of colliding on a hash. A dtmi not in the registry
 * hashes its direct parent DTMI (the "family") for hue, so siblings share a
 * hue and differ only in a bounded saturation/lightness offset hashed from
 * the leaf DTMI. Models with no parent hash the leaf for hue.
 *
 * Same inputs must produce identical colors in both clients. For models
 * with multiple direct parents (DTDL allows it), the caller must pass the
 * lexicographically smallest parent DTMI so web and Unreal pick the same
 * family.
 */
/** A model colour in integer HSL, as the shared vectors (`modelColorVectors.json`) give it. */
struct TURBOTWIN_API FModelHsl
{
	int32 Hue = 0;
	int32 Saturation = 0;
	int32 Lightness = 0;
	int32 BorderLightness = 0;
};

struct TURBOTWIN_API FModelColor
{
	FLinearColor Bg = FLinearColor::White;
	FLinearColor Border = FLinearColor::White;

	/**
	 * Generate a bg/border color pair for a DTMI.
	 *
	 * @param Dtmi       The model DTMI string (e.g. "dtmi:com:turbotwin:Pump;1").
	 * @param ParentDtmi The direct parent DTMI for hue. Pass empty string for
	 *                   root models (the leaf hashes its own hue, no shade).
	 * @param bDark      Pass true to match the webclient's dark-mode palette
	 *                   (S=65%, L_bg=55%, L_border=70%); false for light mode
	 *                   (S=70%, L_bg=50%, L_border=35%).
	 */
	static FModelColor Generate(const FString& Dtmi, const FString& ParentDtmi, bool bDark);

	/**
	 * The colour rule without the live table: @p Models is the project's model set
	 * (any order), which gives the rank hues. Generate calls it with the core
	 * `dtdl_interface` rows; the automation test calls it with the shared vectors.
	 */
	static FModelHsl ComputeHsl(const FString& Dtmi, const FString& ParentDtmi, bool bDark, const TArray<FString>& Models);

	/**
	 * Resolve the deterministic direct parent DTMI for color hashing.
	 * Lex-smallest across multi-extends so web and Unreal pick the same
	 * family. Returns empty string for root models.
	 */
	static FString ResolveParentDtmi(const FString& Dtmi);

	/** The parent the colour uses: the smallest by code unit (case-sensitive, like web and Bevy), or empty. */
	static FString PickParent(const TArray<FString>& Parents);
};
