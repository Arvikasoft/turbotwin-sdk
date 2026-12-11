// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"

class UTexture2D;

/**
 * @brief Lazily-generated flat-top hexagon alpha mask, shared module-wide.
 *
 * The mask matches the webclient's `HEX_CLIP` polygon
 * (25%/75% horizontal edges, vertices at the left and right midpoints), so
 * a Dynamic-mode marker in Unreal renders as the same hex shape as the map
 * marker in the webclient. The texture is white with anti-aliased alpha at
 * the polygon edge; tint the FSlateBrush to colorize.
 */
namespace FHexagonMaskTexture
{
	/** Returns the shared mask texture, generating it on first call. Kept
	    GC-rooted for the lifetime of the module. */
	TURBOTWIN_API UTexture2D* Get();
}
