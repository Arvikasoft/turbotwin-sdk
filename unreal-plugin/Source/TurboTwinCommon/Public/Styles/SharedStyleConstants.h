// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Styling/SlateColor.h"
#include "Math/Color.h"

/**
 * Shared color and style constants for consistent visual appearance across UMG and Slate widgets.
 *
 * Usage in UMG (C++ programmatic widgets):
 *   Border->SetBrushColor(FSharedStyleConstants::WorkspaceItem::DirectoryBackground);
 *
 * Usage in Slate:
 *   .BorderBackgroundColor(FSharedStyleConstants::WorkspaceItem::DirectoryBackground)
 *
 * These values were extracted from the UMG WorkspaceItemWidget to ensure visual consistency.
 *
 * Icons are not here: use TurboTwinIcons (Styles/TurboTwinIcons.h), one brush per icon vocabulary concept.
 */
struct TURBOTWINCOMMON_API FSharedStyleConstants
{
	// ============================================
	// Workspace Item Widget Colors
	// ============================================
	struct WorkspaceItem
	{
		// Directory mode backgrounds
		static constexpr FLinearColor DirectoryBackground = FLinearColor(0.179688f, 0.179688f, 0.179688f, 0.0f);
		static constexpr FLinearColor DirectoryColorBorder = FLinearColor(1.0f, 1.0f, 1.0f, 0.003f);
		static constexpr FLinearColor DirectoryColorBorderSelected = FLinearColor(1.0f, 1.0f, 1.0f, 0.1f);

		// File mode backgrounds
		static constexpr FLinearColor FileBackground = FLinearColor(0.049479f, 0.049479f, 0.049479f, 0.0f);
		static constexpr FLinearColor FileBorderBackground = FLinearColor(1.0f, 1.0f, 1.0f, 0.0f);
		static constexpr FLinearColor FileBorderSelected = FLinearColor(1.0f, 1.0f, 1.0f, 0.1f);

		// Child panel shadow (separator line)
		static constexpr FLinearColor ChildPanelShadow = FLinearColor(0.0f, 0.0f, 0.0f, 0.3f);

		// Status indicator
		static constexpr FLinearColor StatusIndicator = FLinearColor(0.0f, 0.5f, 1.0f, 1.0f);

		// Icon opacity
		static constexpr float IconOpacity = 0.8f;
	};

	// ============================================
	// Button Styles (workspace items, file tree)
	// ============================================
	struct Button
	{
		// Directory/folder button states
		static constexpr FLinearColor DirectoryNormal = FLinearColor(0.075521f, 0.075521f, 0.075521f, 0.05f);
		static constexpr FLinearColor DirectoryHovered = FLinearColor(0.145833f, 0.145833f, 0.145833f, 0.3f);
		static constexpr FLinearColor DirectoryPressed = FLinearColor(0.0f, 0.0f, 0.0f, 0.1f);
		static constexpr FLinearColor DirectoryDisabled = FLinearColor(1.0f, 1.0f, 1.0f, 0.3f);
		static constexpr FLinearColor DirectoryOutline = FLinearColor(0.010417f, 0.010417f, 0.010417f, 1.0f);

		// File select button states
		static constexpr FLinearColor FileNormal = FLinearColor(0.258333f, 0.258333f, 0.258333f, 0.0f);
		static constexpr FLinearColor FileNormalOutline = FLinearColor(0.0f, 0.0f, 0.0f, 0.005f);
		static constexpr FLinearColor FileHovered = FLinearColor(1.0f, 1.0f, 1.0f, 0.2f);
		static constexpr FLinearColor FilePressed = FLinearColor(0.0f, 0.0f, 0.0f, 0.5f);
		static constexpr FLinearColor FileDisabled = FLinearColor(0.075521f, 0.075521f, 0.075521f, 0.3f);
		static constexpr FLinearColor FilePressedOutline = FLinearColor(0.0f, 0.0f, 0.0f, 1.0f);

		// Corner radius for rounded buttons
		static constexpr float CornerRadius = 4.0f;
	};

	// ============================================
	// Dialog/Panel Colors
	// ============================================
	struct Dialog
	{
		static constexpr FLinearColor BackgroundColor = FLinearColor(0.020833f, 0.020833f, 0.020833f, 1.0f);
		static constexpr FLinearColor BorderColor = FLinearColor(0.007812f, 0.007812f, 0.007812f, 1.0f);
	};

	// ============================================
	// Change Status Colors
	// ============================================
	struct ChangeStatus
	{
		static constexpr FLinearColor Added = FLinearColor(0.2f, 0.8f, 0.2f, 1.0f);      // Green
		static constexpr FLinearColor Modified = FLinearColor(1.0f, 0.8f, 0.2f, 1.0f);   // Yellow/orange
		static constexpr FLinearColor Deleted = FLinearColor(0.8f, 0.2f, 0.2f, 1.0f);    // Red
	};

	// ============================================
	// Icon Colors
	// ============================================
	struct Icon
	{
		static constexpr FLinearColor Default = FLinearColor(1.0f, 1.0f, 1.0f, 0.8f);
		static constexpr FLinearColor Dimmed = FLinearColor(0.6f, 0.6f, 0.6f, 1.0f);
		static constexpr FLinearColor Highlighted = FLinearColor(0.250006f, 1.0f, 0.0f, 1.0f); // Green highlight
	};

	// ============================================
	// Text Colors
	// ============================================
	struct Text
	{
		static constexpr FLinearColor Primary = FLinearColor(1.0f, 1.0f, 1.0f, 1.0f);
		static constexpr FLinearColor Secondary = FLinearColor(0.5f, 0.5f, 0.5f, 1.0f);
		static constexpr FLinearColor Dimmed = FLinearColor(0.5f, 0.5f, 0.5f, 1.0f);
	};

	// ============================================
	// Twin Item Widget Colors
	// ============================================
	struct TwinItem
	{
		static constexpr FLinearColor NotSelectedOutline = FLinearColor(0.0f, 0.0f, 0.0f, 1.0f);
		static constexpr FLinearColor SelectedOutline = FLinearColor(0.0f, 0.0f, 0.0f, 0.2f);
	};

	// ============================================
	// Texture Paths (gradient buttons)
	// ============================================
	struct Textures
	{
		static constexpr const TCHAR* GradientLinearTitle = TEXT("/TurboTwin/Textures/T_GradientLinearTitle.T_GradientLinearTitle");
		static constexpr const TCHAR* GradientDiagonalWhite = TEXT("/TurboTwin/Textures/T_GradientDiagonalWhite.T_GradientDiagonalWhite");
	};
};
