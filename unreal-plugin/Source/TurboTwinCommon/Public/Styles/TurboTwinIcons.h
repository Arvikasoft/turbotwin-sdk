// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Styling/SlateBrush.h"

/**
 * @brief The TurboTwin icon vocabulary as Slate brushes: one brush per concept, the same glyph the web clients show.
 *
 * Rule: every twin content kind, view, common action
 * and status uses the vocabulary icon, TurboTwinIcons::Content::Twin(), ::View::Camera(),
 * ::Action::Delete(), ::Status::Warning(). Never load a per-widget texture, a Brush_* asset or an
 * FAppStyle "Icons.*" brush for one of these concepts.
 *
 * Adding a concept: add it to packages/turbotwin-sdk/src/icons/vocabulary.ts first, build the SDK
 * (npm run build in packages/turbotwin-sdk), then run node scripts/generate-unreal-icons.mjs. That
 * rewrites Content/Slate/Icons/<group>.<concept>.svg, Styles/TurboTwinIconList.g.h (the accessors
 * below) and Private/Styles/TurboTwinIconSvgs.g.inl.
 *
 * Packaging: loose files under a plugin's Content folder are not staged into a packaged build (a loose
 * SVG the plugin once loaded from Content/Textures/SVG was absent from the packaged builds' UFS manifests),
 * and DirectoriesToAlwaysStageAsUFS would need a line in every project on the plugin. So the SVG text
 * is compiled in (TurboTwinIconSvgs.g.inl) and written to IconDir() under the project's Saved folder
 * the first time a brush is built. No project config is needed.
 *
 * Brushes are white (TintColor white) 16x16 vector brushes, built once on first use and kept for the
 * process lifetime. Tint with the widget's ColorAndOpacity. Call from the game thread.
 */
namespace TurboTwinIcons
{
	/** @brief The brush for "group.concept" (e.g. "action.delete"); FStyleDefaults::GetNoBrush() with a warning when unknown. Never null. */
	TURBOTWINCOMMON_API const FSlateBrush* Get(FName Concept);

	/** @brief A copy of Brush with another ImageSize, for the few 24 or 32 px icons (UImage::SetBrush, or a member brush for SImage). */
	TURBOTWINCOMMON_API FSlateBrush Sized(const FSlateBrush* Brush, FVector2D Size);

	/** @brief The directory the SVG files are written to and read from, as an absolute path:
	 *  <ProjectSavedDir>/TurboTwinIcons, or <UserTempDir>/TurboTwinIcons once a write there failed. */
	TURBOTWINCOMMON_API FString IconDir();

	// One accessor per concept: TurboTwinIcons::Group::Concept(), e.g. TurboTwinIcons::Action::Delete().
#define TT_ICON(Group, Concept, Name) \
	namespace Group { TURBOTWINCOMMON_API const FSlateBrush* Concept(); }
#include "Styles/TurboTwinIconList.g.h"
#undef TT_ICON
}
