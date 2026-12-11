// Copyright 2026 Arvikasoft.
// Converted from: /TurboTwin/FunctionLibraries/BPFL_StyleLibrary
// Values extracted from: Saved/BlueprintAnalysis/exports/BPFL_StyleLibrary.json

#include "UI/StyleLibrary.h"
#include "Engine/Texture2D.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateStyleRegistry.h"

//-----------------------------------------------------------------------------
// Helper Functions
//-----------------------------------------------------------------------------

UTexture2D* UStyleLibrary::GetDiagonalGradientTexture()
{
	// The raw static pointer is invisible to GC, so the texture must be rooted
	// or GC could free it and leave this cache dangling.
	static UTexture2D* Texture = nullptr;
	if (!Texture)
	{
		Texture = LoadObject<UTexture2D>(nullptr, TEXT("/TurboTwin/Textures/T_GradientDiagonalWhite.T_GradientDiagonalWhite"));
		if (Texture)
		{
			Texture->AddToRoot();
		}
	}
	return Texture;
}

UTexture2D* UStyleLibrary::GetLinearTitleTexture()
{
	// See GetDiagonalGradientTexture: rooted because the static pointer is invisible to GC.
	static UTexture2D* Texture = nullptr;
	if (!Texture)
	{
		Texture = LoadObject<UTexture2D>(nullptr, TEXT("/TurboTwin/Textures/T_GradientLinearTitle.T_GradientLinearTitle"));
		if (Texture)
		{
			Texture->AddToRoot();
		}
	}
	return Texture;
}

FSlateBrush UStyleLibrary::CreateTexturedBrush(
	const FLinearColor& TintColor,
	const FVector4& CornerRadii,
	const FLinearColor& OutlineColor,
	float OutlineWidth,
	bool bUseBrushTransparency,
	UTexture2D* Texture,
	const FVector2D& ImageSize)
{
	FSlateBrush Brush;
	Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
	Brush.TintColor = FSlateColor(TintColor);
	Brush.Tiling = ESlateBrushTileType::NoTile;
	Brush.Mirroring = ESlateBrushMirrorType::NoMirror;
	Brush.ImageType = ESlateBrushImageType::FullColor;
	Brush.ImageSize = ImageSize;

	if (Texture)
	{
		Brush.SetResourceObject(Texture);
	}

	Brush.OutlineSettings.CornerRadii = CornerRadii;
	Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
	Brush.OutlineSettings.Color = FSlateColor(OutlineColor);
	Brush.OutlineSettings.Width = OutlineWidth;
	Brush.OutlineSettings.bUseBrushTransparency = bUseBrushTransparency;

	return Brush;
}

FSlateBrush UStyleLibrary::CreateSolidBrush(
	const FLinearColor& TintColor,
	const FVector4& CornerRadii,
	const FLinearColor& OutlineColor,
	float OutlineWidth,
	const FVector2D& ImageSize)
{
	FSlateBrush Brush;
	Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
	Brush.TintColor = FSlateColor(TintColor);
	Brush.Tiling = ESlateBrushTileType::NoTile;
	Brush.Mirroring = ESlateBrushMirrorType::NoMirror;
	Brush.ImageType = ESlateBrushImageType::NoImage;
	Brush.ImageSize = ImageSize;

	Brush.OutlineSettings.CornerRadii = CornerRadii;
	Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
	Brush.OutlineSettings.Color = FSlateColor(OutlineColor);
	Brush.OutlineSettings.Width = OutlineWidth;
	Brush.OutlineSettings.bUseBrushTransparency = false;

	return Brush;
}

FButtonStyle UStyleLibrary::CreateButtonStyle(
	const FSlateBrush& Normal,
	const FSlateBrush& Hovered,
	const FSlateBrush& Pressed,
	const FSlateBrush& Disabled)
{
	FButtonStyle Style;
	Style.Normal = Normal;
	Style.Hovered = Hovered;
	Style.Pressed = Pressed;
	Style.Disabled = Disabled.DrawAs != ESlateBrushDrawType::NoDrawType ? Disabled : Normal;
	Style.NormalPadding = FMargin(12.0f, 1.5f, 12.0f, 1.5f);
	Style.PressedPadding = FMargin(12.0f, 2.5f, 12.0f, 0.5f);
	return Style;
}

//-----------------------------------------------------------------------------
// Main Menu Button Styles
//-----------------------------------------------------------------------------

FButtonStyle UStyleLibrary::GetMainMenuBeginButtonStyle(bool bIsSelected)
{
	const FVector4 CornerRadii(16.0f, 0.0f, 0.0f, 16.0f);
	UTexture2D* Texture = GetDiagonalGradientTexture();

	if (bIsSelected)
	{
		// Highlighted Main Menu Begin Button Style
		FSlateBrush Normal = CreateTexturedBrush(
			FLinearColor(0.052516f, 0.178878f, 0.401042f, 1.0f),
			CornerRadii,
			FLinearColor(0.130950f, 0.446033f, 1.0f, 1.0f),
			1.0f, true, Texture);

		FSlateBrush Hovered = CreateTexturedBrush(
			FLinearColor(0.019836f, 0.196757f, 0.507812f, 1.0f),
			CornerRadii,
			FLinearColor(0.130950f, 0.446033f, 1.0f, 1.0f),
			1.0f, false, Texture);

		FSlateBrush Pressed = CreateSolidBrush(
			FLinearColor(0.004774f, 0.016262f, 0.036458f, 1.0f),
			CornerRadii,
			FLinearColor(0.001364f, 0.004646f, 0.010417f, 1.0f),
			1.0f);

		FSlateBrush Disabled = CreateSolidBrush(
			FLinearColor(0.039546f, 0.039546f, 0.039546f, 1.0f),
			CornerRadii,
			FLinearColor::Transparent,
			1.0f, FVector2D(0.0f, 0.0f));

		return CreateButtonStyle(Normal, Hovered, Pressed, Disabled);
	}
	else
	{
		// Main Menu Begin Button Style (unselected)
		FSlateBrush Normal = CreateTexturedBrush(
			FLinearColor(0.075521f, 0.075521f, 0.075521f, 0.0f),
			CornerRadii,
			FLinearColor(0.0f, 0.0f, 0.0f, 0.008f),
			0.0f, true, Texture);

		FSlateBrush Hovered = CreateTexturedBrush(
			FLinearColor(0.177083f, 0.177083f, 0.177083f, 1.0f),
			CornerRadii,
			FLinearColor(0.330729f, 0.330729f, 0.330729f, 1.0f),
			1.0f, false, Texture);

		FSlateBrush Pressed = CreateSolidBrush(
			FLinearColor(0.018229f, 0.018229f, 0.018229f, 1.0f),
			CornerRadii,
			FLinearColor::Transparent,
			1.0f);

		FSlateBrush Disabled = CreateSolidBrush(
			FLinearColor(0.039546f, 0.039546f, 0.039546f, 1.0f),
			CornerRadii,
			FLinearColor::Transparent,
			1.0f, FVector2D(0.0f, 0.0f));

		return CreateButtonStyle(Normal, Hovered, Pressed, Disabled);
	}
}

FButtonStyle UStyleLibrary::GetMainMenuMidButtonStyle(bool bIsSelected)
{
	const FVector4 CornerRadii(0.0f, 0.0f, 0.0f, 0.0f);
	UTexture2D* Texture = GetDiagonalGradientTexture();

	if (bIsSelected)
	{
		FSlateBrush Normal = CreateTexturedBrush(
			FLinearColor(0.052516f, 0.178878f, 0.401042f, 1.0f),
			CornerRadii,
			FLinearColor(0.130950f, 0.446033f, 1.0f, 1.0f),
			1.0f, true, Texture);

		FSlateBrush Hovered = CreateTexturedBrush(
			FLinearColor(0.019836f, 0.196757f, 0.507812f, 1.0f),
			CornerRadii,
			FLinearColor(0.130950f, 0.446033f, 1.0f, 1.0f),
			1.0f, false, Texture);

		FSlateBrush Pressed = CreateSolidBrush(
			FLinearColor(0.004774f, 0.016262f, 0.036458f, 1.0f),
			CornerRadii,
			FLinearColor(0.001364f, 0.004646f, 0.010417f, 1.0f),
			1.0f);

		FSlateBrush Disabled = CreateSolidBrush(
			FLinearColor(0.039546f, 0.039546f, 0.039546f, 1.0f),
			CornerRadii,
			FLinearColor::Transparent,
			1.0f, FVector2D(0.0f, 0.0f));

		return CreateButtonStyle(Normal, Hovered, Pressed, Disabled);
	}
	else
	{
		FSlateBrush Normal = CreateTexturedBrush(
			FLinearColor(0.075521f, 0.075521f, 0.075521f, 0.0f),
			CornerRadii,
			FLinearColor(0.0f, 0.0f, 0.0f, 0.008f),
			0.0f, true, Texture);

		FSlateBrush Hovered = CreateTexturedBrush(
			FLinearColor(0.177083f, 0.177083f, 0.177083f, 1.0f),
			CornerRadii,
			FLinearColor(0.330729f, 0.330729f, 0.330729f, 1.0f),
			1.0f, false, Texture);

		FSlateBrush Pressed = CreateSolidBrush(
			FLinearColor(0.018229f, 0.018229f, 0.018229f, 1.0f),
			CornerRadii,
			FLinearColor::Transparent,
			1.0f);

		FSlateBrush Disabled = CreateSolidBrush(
			FLinearColor(0.039546f, 0.039546f, 0.039546f, 1.0f),
			CornerRadii,
			FLinearColor::Transparent,
			1.0f, FVector2D(0.0f, 0.0f));

		return CreateButtonStyle(Normal, Hovered, Pressed, Disabled);
	}
}

FButtonStyle UStyleLibrary::GetMainMenuEndButtonStyle(bool bIsSelected)
{
	const FVector4 CornerRadii(0.0f, 16.0f, 16.0f, 0.0f);
	UTexture2D* Texture = GetDiagonalGradientTexture();

	if (bIsSelected)
	{
		FSlateBrush Normal = CreateTexturedBrush(
			FLinearColor(0.052516f, 0.178878f, 0.401042f, 1.0f),
			CornerRadii,
			FLinearColor(0.130950f, 0.446033f, 1.0f, 1.0f),
			1.0f, true, Texture);

		FSlateBrush Hovered = CreateTexturedBrush(
			FLinearColor(0.019836f, 0.196757f, 0.507812f, 1.0f),
			CornerRadii,
			FLinearColor(0.130950f, 0.446033f, 1.0f, 1.0f),
			1.0f, false, Texture);

		FSlateBrush Pressed = CreateSolidBrush(
			FLinearColor(0.004774f, 0.016262f, 0.036458f, 1.0f),
			CornerRadii,
			FLinearColor(0.001364f, 0.004646f, 0.010417f, 1.0f),
			1.0f);

		FSlateBrush Disabled = CreateSolidBrush(
			FLinearColor(0.039546f, 0.039546f, 0.039546f, 1.0f),
			CornerRadii,
			FLinearColor::Transparent,
			1.0f, FVector2D(0.0f, 0.0f));

		return CreateButtonStyle(Normal, Hovered, Pressed, Disabled);
	}
	else
	{
		FSlateBrush Normal = CreateTexturedBrush(
			FLinearColor(0.075521f, 0.075521f, 0.075521f, 0.0f),
			CornerRadii,
			FLinearColor(0.0f, 0.0f, 0.0f, 0.008f),
			0.0f, true, Texture);

		FSlateBrush Hovered = CreateTexturedBrush(
			FLinearColor(0.177083f, 0.177083f, 0.177083f, 1.0f),
			CornerRadii,
			FLinearColor(0.330729f, 0.330729f, 0.330729f, 1.0f),
			1.0f, false, Texture);

		FSlateBrush Pressed = CreateSolidBrush(
			FLinearColor(0.018229f, 0.018229f, 0.018229f, 1.0f),
			CornerRadii,
			FLinearColor::Transparent,
			1.0f);

		FSlateBrush Disabled = CreateSolidBrush(
			FLinearColor(0.039546f, 0.039546f, 0.039546f, 1.0f),
			CornerRadii,
			FLinearColor::Transparent,
			1.0f, FVector2D(0.0f, 0.0f));

		return CreateButtonStyle(Normal, Hovered, Pressed, Disabled);
	}
}

//-----------------------------------------------------------------------------
// Log Panel Styles
//-----------------------------------------------------------------------------

FButtonStyle UStyleLibrary::GetLogButtonStyle(bool bIsExpanded)
{
	// CornerRadii: top corners rounded (8, 8, 0, 0)
	const FVector4 CornerRadii(8.0f, 8.0f, 0.0f, 0.0f);
	UTexture2D* Texture = GetDiagonalGradientTexture();

	// Both expanded and collapsed use same style, just different tint alpha
	FSlateBrush Normal = CreateTexturedBrush(
		FLinearColor(0.075521f, 0.075521f, 0.075521f, 1.0f),
		CornerRadii,
		FLinearColor::Transparent,
		1.0f, true, Texture);

	FSlateBrush Hovered = CreateSolidBrush(
		FLinearColor(0.127604f, 0.127604f, 0.127604f, 1.0f),
		CornerRadii,
		FLinearColor::Transparent,
		1.0f);
	Hovered.OutlineSettings.bUseBrushTransparency = true;

	FSlateBrush Pressed = CreateSolidBrush(
		FLinearColor(0.018229f, 0.018229f, 0.018229f, 1.0f),
		CornerRadii,
		FLinearColor::Transparent,
		1.0f);
	Pressed.OutlineSettings.bUseBrushTransparency = true;

	FSlateBrush Disabled = CreateSolidBrush(
		FLinearColor(0.039546f, 0.039546f, 0.039546f, 1.0f),
		CornerRadii,
		FLinearColor::Transparent,
		1.0f, FVector2D(0.0f, 0.0f));
	Disabled.OutlineSettings.bUseBrushTransparency = true;

	return CreateButtonStyle(Normal, Hovered, Pressed, Disabled);
}

FButtonStyle UStyleLibrary::GetLogFilterButtonStyle(bool bIsActive)
{
	// Uses T_GradientLinearTitle texture and has ZERO padding
	const FVector4 CornerRadii(4.0f, 4.0f, 4.0f, 4.0f);
	UTexture2D* Texture = GetLinearTitleTexture();

	FButtonStyle Style;

	if (bIsActive)
	{
		// Active style - white tint with alpha
		FSlateBrush Normal = CreateTexturedBrush(
			FLinearColor(1.0f, 1.0f, 1.0f, 0.2f),
			CornerRadii,
			FLinearColor(0.007812f, 0.007812f, 0.007812f, 1.0f),
			1.0f, false, Texture);

		FSlateBrush Hovered = CreateTexturedBrush(
			FLinearColor(1.0f, 1.0f, 1.0f, 0.4f),
			CornerRadii,
			FLinearColor(0.007812f, 0.007812f, 0.007812f, 1.0f),
			1.0f, false, Texture);

		FSlateBrush Pressed = CreateSolidBrush(
			FLinearColor(0.0f, 0.0f, 0.0f, 0.2f),
			CornerRadii,
			FLinearColor(0.007812f, 0.007812f, 0.007812f, 1.0f),
			1.0f);

		FSlateBrush Disabled = CreateSolidBrush(
			FLinearColor(0.06f, 0.06f, 0.06f, 0.01f),
			CornerRadii,
			FLinearColor(0.007812f, 0.007812f, 0.007812f, 1.0f),
			1.0f, FVector2D(0.0f, 0.0f));

		Style = CreateButtonStyle(Normal, Hovered, Pressed, Disabled);
	}
	else
	{
		// Inactive style - darker with alpha 0 normal
		FSlateBrush Normal = CreateTexturedBrush(
			FLinearColor(0.049479f, 0.049479f, 0.049479f, 0.0f),
			CornerRadii,
			FLinearColor(0.007812f, 0.007812f, 0.007812f, 1.0f),
			1.0f, false, Texture);

		FSlateBrush Hovered = CreateTexturedBrush(
			FLinearColor(0.091146f, 0.091146f, 0.091146f, 1.0f),
			CornerRadii,
			FLinearColor(0.007812f, 0.007812f, 0.007812f, 1.0f),
			1.0f, false, Texture);

		FSlateBrush Pressed = CreateSolidBrush(
			FLinearColor(0.0f, 0.0f, 0.0f, 0.2f),
			CornerRadii,
			FLinearColor(0.007812f, 0.007812f, 0.007812f, 1.0f),
			1.0f);

		FSlateBrush Disabled = CreateSolidBrush(
			FLinearColor(0.06f, 0.06f, 0.06f, 0.01f),
			CornerRadii,
			FLinearColor(0.007812f, 0.007812f, 0.007812f, 1.0f),
			1.0f, FVector2D(0.0f, 0.0f));

		Style = CreateButtonStyle(Normal, Hovered, Pressed, Disabled);
	}

	// LogFilterButton has zero padding
	Style.NormalPadding = FMargin(0.0f);
	Style.PressedPadding = FMargin(0.0f);

	return Style;
}

FLinearColor UStyleLibrary::GetLogMessageColor(int32 InLogType)
{
	// TODO: Change input type to ELogMessageType when it's converted from Blueprint
	// ELogMessageType is from /Script/TurboTwinCommon.ELogMessageType
	switch (InLogType)
	{
	case 0: // Default
		return FLinearColor(1.0f, 1.0f, 1.0f, 1.0f); // White
	case 1: // Success
		return FLinearColor(0.5f, 1.0f, 0.5f, 1.0f); // Greenish
	case 2: // Warning
		return FLinearColor(1.0f, 1.0f, 0.5f, 1.0f); // Yellowish
	case 3: // Error
		return FLinearColor(1.0f, 0.3f, 0.3f, 1.0f); // Reddish
	default:
		return FLinearColor::White;
	}
}

//-----------------------------------------------------------------------------
// Connection/Status Indicator Colors
//-----------------------------------------------------------------------------

FLinearColor UStyleLibrary::GetConnectionStatusIndicatorColor(bool bIsConnected)
{
	if (bIsConnected)
	{
		return FLinearColor(0.349342f, 1.0f, 0.0f, 1.0f); // Green
	}
	else
	{
		return FLinearColor(1.0f, 0.098958f, 0.098958f, 1.0f); // Red
	}
}

FLinearColor UStyleLibrary::GetSyncStatusIndicatorColor(bool bIsSynced)
{
	if (bIsSynced)
	{
		return FLinearColor(0.349342f, 1.0f, 0.0f, 1.0f); // Green
	}
	else
	{
		return FLinearColor(1.0f, 0.098958f, 0.098958f, 1.0f); // Red
	}
}

FLinearColor UStyleLibrary::GetFetchStatusIndicatorColor(bool bIsConnected)
{
	if (bIsConnected)
	{
		return FLinearColor(0.349342f, 1.0f, 0.0f, 1.0f); // Green
	}
	else
	{
		return FLinearColor(1.0f, 0.098958f, 0.098958f, 1.0f); // Red
	}
}

//-----------------------------------------------------------------------------
// Input Styles
//-----------------------------------------------------------------------------

FEditableTextBoxStyle UStyleLibrary::GetEditableTextboxStyle(bool bIsEditorMode)
{
	FEditableTextBoxStyle Style;

	// Load texture for background
	UTexture2D* GradientTexture = LoadObject<UTexture2D>(nullptr, TEXT("/TurboTwin/Textures/T_GradientLinearTitle.T_GradientLinearTitle"));

	// Colors from BP JSON - same for both modes
	const FLinearColor NormalTint(0.044271f, 0.044271f, 0.044271f, 1.0f);
	const FLinearColor HoveredTint(0.085938f, 0.085938f, 0.085938f, 1.0f);
	const FLinearColor FocusedTint(0.100000f, 0.100000f, 0.100000f, 1.0f);
	const FLinearColor ReadOnlyTint(0.035f, 0.035f, 0.035f, 0.1f);

	const FLinearColor NormalOutline(0.005182f, 0.005182f, 0.005182f, 1.0f);
	const FLinearColor HoveredOutline(0.138021f, 0.138021f, 0.138021f, 1.0f);
	const FLinearColor FocusedOutline(0.309896f, 0.309896f, 0.309896f, 1.0f);

	const FVector4 CornerRadii(4.0f, 4.0f, 4.0f, 4.0f);

	// Helper to configure background brush
	auto ConfigureBrush = [&CornerRadii, GradientTexture](FSlateBrush& Brush, const FLinearColor& TintColor, const FLinearColor& OutlineColor)
	{
		Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
		Brush.TintColor = FSlateColor(TintColor);
		Brush.ImageSize = FVector2D(64.0f, 64.0f);
		if (GradientTexture)
		{
			Brush.SetResourceObject(GradientTexture);
		}
		Brush.OutlineSettings.CornerRadii = CornerRadii;
		Brush.OutlineSettings.Color = FSlateColor(OutlineColor);
		Brush.OutlineSettings.Width = 1.0f;
		Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
	};

	// Configure all background brushes
	ConfigureBrush(Style.BackgroundImageNormal, NormalTint, NormalOutline);
	ConfigureBrush(Style.BackgroundImageHovered, HoveredTint, HoveredOutline);
	ConfigureBrush(Style.BackgroundImageFocused, FocusedTint, FocusedOutline);
	ConfigureBrush(Style.BackgroundImageReadOnly, ReadOnlyTint, NormalOutline);

	// Foreground color - slightly gray text
	Style.ForegroundColor = FSlateColor(FLinearColor(0.656250f, 0.656250f, 0.656250f, 1.0f));
	Style.FocusedForegroundColor = FSlateColor(FLinearColor::White);

	// Padding and font differ by mode
	if (bIsEditorMode)
	{
		Style.Padding = FMargin(2.0f, 4.0f, 2.0f, 4.0f);
		Style.TextStyle.Font.Size = 7.5f;
	}
	else
	{
		Style.Padding = FMargin(7.0f);
		Style.TextStyle.Font.Size = 10.5f;
	}

	return Style;
}

void UStyleLibrary::GetComboboxStyle(
	FComboBoxStyle& OutStyle,
	FTableRowStyle& OutItemStyle,
	FScrollBarStyle& OutScrollBarStyle,
	FSlateFontInfo& OutFont,
	FSlateColor& OutForegroundColor)
{
	// Load textures
	UTexture2D* GradientDiagonalWhite = GetDiagonalGradientTexture();

	// Colors from blueprint JSON
	const FLinearColor NormalColor(0.075521f, 0.075521f, 0.075521f, 1.0f);
	const FLinearColor HoveredColor(0.177083f, 0.177083f, 0.177083f, 1.0f);
	const FLinearColor PressedColor(0.018229f, 0.018229f, 0.018229f, 1.0f);
	const FLinearColor DisabledColor(0.039546f, 0.039546f, 0.039546f, 1.0f);
	const FLinearColor NormalOutlineColor(0.010960f, 0.010960f, 0.010960f, 1.0f);
	const FLinearColor TransparentOutline(0.0f, 0.0f, 0.0f, 0.0f);
	const FVector4 CornerRadii(4.0f, 4.0f, 4.0f, 4.0f);

	// Configure ComboBoxStyle button
	OutStyle = FComboBoxStyle();

	// Normal brush
	OutStyle.ComboButtonStyle.ButtonStyle.Normal.DrawAs = ESlateBrushDrawType::RoundedBox;
	OutStyle.ComboButtonStyle.ButtonStyle.Normal.TintColor = FSlateColor(NormalColor);
	OutStyle.ComboButtonStyle.ButtonStyle.Normal.ImageSize = FVector2D(64.0f, 64.0f);
	OutStyle.ComboButtonStyle.ButtonStyle.Normal.ImageType = ESlateBrushImageType::FullColor;
	if (GradientDiagonalWhite)
	{
		OutStyle.ComboButtonStyle.ButtonStyle.Normal.SetResourceObject(GradientDiagonalWhite);
	}
	OutStyle.ComboButtonStyle.ButtonStyle.Normal.OutlineSettings.CornerRadii = CornerRadii;
	OutStyle.ComboButtonStyle.ButtonStyle.Normal.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
	OutStyle.ComboButtonStyle.ButtonStyle.Normal.OutlineSettings.Color = FSlateColor(NormalOutlineColor);
	OutStyle.ComboButtonStyle.ButtonStyle.Normal.OutlineSettings.Width = 1.0f;
	OutStyle.ComboButtonStyle.ButtonStyle.Normal.OutlineSettings.bUseBrushTransparency = true;

	// Hovered brush
	OutStyle.ComboButtonStyle.ButtonStyle.Hovered.DrawAs = ESlateBrushDrawType::RoundedBox;
	OutStyle.ComboButtonStyle.ButtonStyle.Hovered.TintColor = FSlateColor(HoveredColor);
	OutStyle.ComboButtonStyle.ButtonStyle.Hovered.ImageSize = FVector2D(64.0f, 64.0f);
	OutStyle.ComboButtonStyle.ButtonStyle.Hovered.ImageType = ESlateBrushImageType::FullColor;
	if (GradientDiagonalWhite)
	{
		OutStyle.ComboButtonStyle.ButtonStyle.Hovered.SetResourceObject(GradientDiagonalWhite);
	}
	OutStyle.ComboButtonStyle.ButtonStyle.Hovered.OutlineSettings.CornerRadii = CornerRadii;
	OutStyle.ComboButtonStyle.ButtonStyle.Hovered.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
	OutStyle.ComboButtonStyle.ButtonStyle.Hovered.OutlineSettings.Color = FSlateColor(TransparentOutline);
	OutStyle.ComboButtonStyle.ButtonStyle.Hovered.OutlineSettings.Width = 1.0f;

	// Pressed brush
	OutStyle.ComboButtonStyle.ButtonStyle.Pressed.DrawAs = ESlateBrushDrawType::RoundedBox;
	OutStyle.ComboButtonStyle.ButtonStyle.Pressed.TintColor = FSlateColor(PressedColor);
	OutStyle.ComboButtonStyle.ButtonStyle.Pressed.ImageSize = FVector2D(32.0f, 32.0f);
	OutStyle.ComboButtonStyle.ButtonStyle.Pressed.OutlineSettings.CornerRadii = CornerRadii;
	OutStyle.ComboButtonStyle.ButtonStyle.Pressed.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
	OutStyle.ComboButtonStyle.ButtonStyle.Pressed.OutlineSettings.Color = FSlateColor(TransparentOutline);
	OutStyle.ComboButtonStyle.ButtonStyle.Pressed.OutlineSettings.Width = 1.0f;

	// Disabled brush
	OutStyle.ComboButtonStyle.ButtonStyle.Disabled.DrawAs = ESlateBrushDrawType::RoundedBox;
	OutStyle.ComboButtonStyle.ButtonStyle.Disabled.TintColor = FSlateColor(DisabledColor);
	OutStyle.ComboButtonStyle.ButtonStyle.Disabled.ImageSize = FVector2D(0.0f, 0.0f);
	OutStyle.ComboButtonStyle.ButtonStyle.Disabled.OutlineSettings.CornerRadii = CornerRadii;
	OutStyle.ComboButtonStyle.ButtonStyle.Disabled.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
	OutStyle.ComboButtonStyle.ButtonStyle.Disabled.OutlineSettings.Color = FSlateColor(TransparentOutline);
	OutStyle.ComboButtonStyle.ButtonStyle.Disabled.OutlineSettings.Width = 1.0f;

	// Button padding
	OutStyle.ComboButtonStyle.ButtonStyle.NormalPadding = FMargin(12.0f, 1.5f, 12.0f, 1.5f);
	OutStyle.ComboButtonStyle.ButtonStyle.PressedPadding = FMargin(12.0f, 2.5f, 12.0f, 0.5f);

	// ComboButtonStyle content padding
	OutStyle.ComboButtonStyle.ContentPadding = FMargin(5.0f);

	// Configure DownArrowImage (the dropdown arrow icon)
	// From JSON: DrawAs=Image, TintColor=White, ImageType=FullColor, ImageSize=(8,8), ResourceName=ComboArrow.png
	// Copy from FCoreStyle's default ComboBox style which has the arrow already configured
	const FComboBoxStyle& DefaultComboStyle = FCoreStyle::Get().GetWidgetStyle<FComboBoxStyle>("ComboBox");
	OutStyle.ComboButtonStyle.DownArrowImage = DefaultComboStyle.ComboButtonStyle.DownArrowImage;
	OutStyle.ComboButtonStyle.DownArrowImage.TintColor = FSlateColor(FLinearColor::White);
	OutStyle.ComboButtonStyle.DownArrowPadding = FMargin(2.0f);
	OutStyle.ComboButtonStyle.DownArrowAlign = EVerticalAlignment::VAlign_Center;

	// Configure dropdown menu background (MenuBorderBrush)
	// Use solid dark color for reliable dropdown background (engine textures not loading reliably)
	const FLinearColor MenuBackgroundColor(0.02f, 0.02f, 0.02f, 1.0f); // Very dark gray, matches original
	OutStyle.ComboButtonStyle.MenuBorderBrush.DrawAs = ESlateBrushDrawType::RoundedBox;
	OutStyle.ComboButtonStyle.MenuBorderBrush.TintColor = FSlateColor(MenuBackgroundColor);
	OutStyle.ComboButtonStyle.MenuBorderBrush.ImageType = ESlateBrushImageType::NoImage;
	OutStyle.ComboButtonStyle.MenuBorderBrush.ImageSize = FVector2D(32.0f, 32.0f);
	OutStyle.ComboButtonStyle.MenuBorderBrush.OutlineSettings.CornerRadii = FVector4(4.0f, 4.0f, 4.0f, 4.0f);
	OutStyle.ComboButtonStyle.MenuBorderBrush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
	OutStyle.ComboButtonStyle.MenuBorderPadding = FMargin(1.0f);

	// FComboBoxStyle content padding and menu row padding
	OutStyle.ContentPadding = FMargin(5.0f);
	OutStyle.MenuRowPadding = FMargin(5.0f);

	// Configure ItemStyle (FTableRowStyle) for dropdown list items
	OutItemStyle = FTableRowStyle();

	// Selection brushes - blue highlight when selected
	const FLinearColor SelectionBlue(0.009134f, 0.351533f, 0.964686f, 1.0f);
	const FLinearColor InactiveGray(0.250000f, 0.250000f, 0.250000f, 1.0f);
	const FLinearColor HoverWhiteAlpha(1.0f, 1.0f, 1.0f, 0.1f);

	// Active/selected brushes
	OutItemStyle.ActiveBrush.DrawAs = ESlateBrushDrawType::Image;
	OutItemStyle.ActiveBrush.TintColor = FSlateColor(SelectionBlue);
	OutItemStyle.ActiveBrush.ImageSize = FVector2D(8.0f, 8.0f);

	OutItemStyle.ActiveHoveredBrush.DrawAs = ESlateBrushDrawType::Image;
	OutItemStyle.ActiveHoveredBrush.TintColor = FSlateColor(SelectionBlue);
	OutItemStyle.ActiveHoveredBrush.ImageSize = FVector2D(8.0f, 8.0f);

	// Inactive brushes
	OutItemStyle.InactiveBrush.DrawAs = ESlateBrushDrawType::Image;
	OutItemStyle.InactiveBrush.TintColor = FSlateColor(InactiveGray);
	OutItemStyle.InactiveBrush.ImageSize = FVector2D(8.0f, 8.0f);

	OutItemStyle.InactiveHoveredBrush.DrawAs = ESlateBrushDrawType::Image;
	OutItemStyle.InactiveHoveredBrush.TintColor = FSlateColor(InactiveGray);
	OutItemStyle.InactiveHoveredBrush.ImageSize = FVector2D(8.0f, 8.0f);

	// Row background brushes - subtle alternating stripes for dark theme
	// Even rows: darker, Odd rows: slightly lighter
	// Use Box (not RoundedBox) for rectangular stripes
	const FLinearColor EvenRowColor(0.01f, 0.01f, 0.01f, 1.0f);   // Darker stripe
	const FLinearColor OddRowColor(0.02f, 0.02f, 0.02f, 1.0f);    // Slightly lighter stripe

	OutItemStyle.EvenRowBackgroundBrush.DrawAs = ESlateBrushDrawType::Box;
	OutItemStyle.EvenRowBackgroundBrush.TintColor = FSlateColor(EvenRowColor);
	OutItemStyle.EvenRowBackgroundBrush.ImageType = ESlateBrushImageType::NoImage;
	OutItemStyle.EvenRowBackgroundBrush.ImageSize = FVector2D(32.0f, 32.0f);

	OutItemStyle.OddRowBackgroundBrush.DrawAs = ESlateBrushDrawType::Box;
	OutItemStyle.OddRowBackgroundBrush.TintColor = FSlateColor(OddRowColor);
	OutItemStyle.OddRowBackgroundBrush.ImageType = ESlateBrushImageType::NoImage;
	OutItemStyle.OddRowBackgroundBrush.ImageSize = FVector2D(32.0f, 32.0f);

	// Hover row backgrounds - white highlight with 10% alpha (from JSON: R=1,G=1,B=1,A=0.1)
	// Use solid color instead of Selection.png texture for reliability
	OutItemStyle.EvenRowBackgroundHoveredBrush.DrawAs = ESlateBrushDrawType::RoundedBox;
	OutItemStyle.EvenRowBackgroundHoveredBrush.TintColor = FSlateColor(HoverWhiteAlpha);
	OutItemStyle.EvenRowBackgroundHoveredBrush.ImageType = ESlateBrushImageType::NoImage;
	OutItemStyle.EvenRowBackgroundHoveredBrush.ImageSize = FVector2D(32.0f, 32.0f);

	OutItemStyle.OddRowBackgroundHoveredBrush.DrawAs = ESlateBrushDrawType::RoundedBox;
	OutItemStyle.OddRowBackgroundHoveredBrush.TintColor = FSlateColor(HoverWhiteAlpha);
	OutItemStyle.OddRowBackgroundHoveredBrush.ImageType = ESlateBrushImageType::NoImage;
	OutItemStyle.OddRowBackgroundHoveredBrush.ImageSize = FVector2D(32.0f, 32.0f);

	// Text colors - white text for dark theme dropdown
	OutItemStyle.TextColor = FSlateColor(FLinearColor::White);
	OutItemStyle.SelectedTextColor = FSlateColor(FLinearColor::White);

	// Highlighted brushes
	const FLinearColor ActiveHighlight(0.0f, 0.187821f, 0.679542f, 1.0f);
	const FLinearColor InactiveHighlight(0.1f, 0.1f, 0.1f, 1.0f);

	OutItemStyle.ActiveHighlightedBrush.DrawAs = ESlateBrushDrawType::Image;
	OutItemStyle.ActiveHighlightedBrush.TintColor = FSlateColor(ActiveHighlight);
	OutItemStyle.ActiveHighlightedBrush.ImageSize = FVector2D(8.0f, 8.0f);

	OutItemStyle.InactiveHighlightedBrush.DrawAs = ESlateBrushDrawType::Image;
	OutItemStyle.InactiveHighlightedBrush.TintColor = FSlateColor(InactiveHighlight);
	OutItemStyle.InactiveHighlightedBrush.ImageSize = FVector2D(8.0f, 8.0f);

	// ScrollBar style - use defaults for now
	OutScrollBarStyle = FScrollBarStyle();
	OutScrollBarStyle.Thickness = 16.0f;

	// Font - Roboto Regular, Size 9
	OutFont = FSlateFontInfo();
	OutFont.FontObject = LoadObject<UObject>(nullptr, TEXT("/Engine/EngineFonts/Roboto.Roboto"));
	OutFont.TypefaceFontName = TEXT("Regular");
	OutFont.Size = 9;

	// ForegroundColor - white text
	OutForegroundColor = FSlateColor(FLinearColor::White);
}

//-----------------------------------------------------------------------------
// General Button Styles
//-----------------------------------------------------------------------------

FButtonStyle UStyleLibrary::GetButtonStyle()
{
	const FVector4 CornerRadii(4.0f, 4.0f, 4.0f, 4.0f);
	UTexture2D* Texture = GetDiagonalGradientTexture();

	FSlateBrush Normal = CreateTexturedBrush(
		FLinearColor(0.075521f, 0.075521f, 0.075521f, 1.0f),
		CornerRadii,
		FLinearColor::Transparent,
		1.0f, false, Texture);

	FSlateBrush Hovered = CreateTexturedBrush(
		FLinearColor(0.177083f, 0.177083f, 0.177083f, 1.0f),
		CornerRadii,
		FLinearColor::Transparent,
		1.0f, false, Texture);

	FSlateBrush Pressed = CreateSolidBrush(
		FLinearColor(0.018229f, 0.018229f, 0.018229f, 1.0f),
		CornerRadii,
		FLinearColor::Transparent,
		0.0f);
	Pressed.OutlineSettings.bUseBrushTransparency = true;

	FSlateBrush Disabled = CreateSolidBrush(
		FLinearColor(0.039546f, 0.039546f, 0.039546f, 1.0f),
		CornerRadii,
		FLinearColor::Transparent,
		1.0f, FVector2D(0.0f, 0.0f));

	return CreateButtonStyle(Normal, Hovered, Pressed, Disabled);
}

FButtonStyle UStyleLibrary::GetTabButtonStyle(bool bIsSelected)
{
	// Uses T_GradientLinearTitle texture
	UTexture2D* Texture = GetLinearTitleTexture();

	if (bIsSelected)
	{
		// Highlighted Tab Button Style
		// Normal: CornerRadii (4, 4, 1, 1), OutlineColor dark
		FSlateBrush Normal = CreateTexturedBrush(
			FLinearColor(0.109375f, 0.109375f, 0.109375f, 1.0f),
			FVector4(4.0f, 4.0f, 1.0f, 1.0f),
			FLinearColor(0.013021f, 0.013021f, 0.013021f, 1.0f),
			0.0f, true, Texture);

		// Hovered: CornerRadii (4, 4, 0, 0), lighter color
		FSlateBrush Hovered = CreateTexturedBrush(
			FLinearColor(0.299479f, 0.299479f, 0.299479f, 1.0f),
			FVector4(4.0f, 4.0f, 0.0f, 0.0f),
			FLinearColor(0.330729f, 0.330729f, 0.330729f, 1.0f),
			0.5f, false, Texture);

		FSlateBrush Pressed = CreateSolidBrush(
			FLinearColor(0.018229f, 0.018229f, 0.018229f, 1.0f),
			FVector4(4.0f, 4.0f, 0.0f, 0.0f),
			FLinearColor::Transparent,
			0.5f);

		// Disabled has FullColor ImageType but no texture
		FSlateBrush Disabled;
		Disabled.DrawAs = ESlateBrushDrawType::RoundedBox;
		Disabled.TintColor = FSlateColor(FLinearColor(0.070312f, 0.070312f, 0.070312f, 0.0f));
		Disabled.ImageType = ESlateBrushImageType::FullColor;
		Disabled.ImageSize = FVector2D(64.0f, 64.0f);
		Disabled.OutlineSettings.CornerRadii = FVector4(4.0f, 4.0f, 1.0f, 1.0f);
		Disabled.OutlineSettings.Color = FSlateColor(FLinearColor(0.013021f, 0.013021f, 0.013021f, 1.0f));
		Disabled.OutlineSettings.Width = 1.0f;
		Disabled.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
		Disabled.OutlineSettings.bUseBrushTransparency = true;

		return CreateButtonStyle(Normal, Hovered, Pressed, Disabled);
	}
	else
	{
		// Unhighlighted Tab Button Style
		FSlateBrush Normal = CreateTexturedBrush(
			FLinearColor(0.070312f, 0.070312f, 0.070312f, 0.0f),
			FVector4(4.0f, 4.0f, 1.0f, 1.0f),
			FLinearColor(0.013021f, 0.013021f, 0.013021f, 1.0f),
			1.0f, true, Texture);

		FSlateBrush Hovered = CreateTexturedBrush(
			FLinearColor(0.091146f, 0.091146f, 0.091146f, 1.0f),
			FVector4(4.0f, 4.0f, 0.0f, 0.0f),
			FLinearColor(0.330729f, 0.330729f, 0.330729f, 0.0f),
			1.0f, false, Texture);

		FSlateBrush Pressed = CreateSolidBrush(
			FLinearColor(0.018229f, 0.018229f, 0.018229f, 1.0f),
			FVector4(4.0f, 4.0f, 0.0f, 0.0f),
			FLinearColor::Transparent,
			0.5f);

		FSlateBrush Disabled;
		Disabled.DrawAs = ESlateBrushDrawType::RoundedBox;
		Disabled.TintColor = FSlateColor(FLinearColor(0.070312f, 0.070312f, 0.070312f, 0.0f));
		Disabled.ImageType = ESlateBrushImageType::FullColor;
		Disabled.ImageSize = FVector2D(64.0f, 64.0f);
		Disabled.OutlineSettings.CornerRadii = FVector4(4.0f, 4.0f, 1.0f, 1.0f);
		Disabled.OutlineSettings.Color = FSlateColor(FLinearColor(0.013021f, 0.013021f, 0.013021f, 1.0f));
		Disabled.OutlineSettings.Width = 1.0f;
		Disabled.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
		Disabled.OutlineSettings.bUseBrushTransparency = true;

		return CreateButtonStyle(Normal, Hovered, Pressed, Disabled);
	}
}

FButtonStyle UStyleLibrary::GetToggleButtonStyle(bool bIsToggled)
{
	const FVector4 CornerRadii(4.0f, 4.0f, 4.0f, 4.0f);
	UTexture2D* Texture = GetDiagonalGradientTexture();

	if (bIsToggled)
	{
		// Toggled ON style - blue tones
		FSlateBrush Normal = CreateTexturedBrush(
			FLinearColor(0.052516f, 0.178878f, 0.401042f, 1.0f),
			CornerRadii,
			FLinearColor(0.130950f, 0.446033f, 1.0f, 1.0f),
			1.0f, true, Texture);

		FSlateBrush Hovered = CreateTexturedBrush(
			FLinearColor(0.019836f, 0.196757f, 0.507812f, 1.0f),
			CornerRadii,
			FLinearColor(0.130950f, 0.446033f, 1.0f, 1.0f),
			1.0f, false, Texture);

		FSlateBrush Pressed = CreateSolidBrush(
			FLinearColor(0.004774f, 0.016262f, 0.036458f, 1.0f),
			CornerRadii,
			FLinearColor(0.001364f, 0.004646f, 0.010417f, 1.0f),
			1.0f);

		FSlateBrush Disabled = CreateSolidBrush(
			FLinearColor(0.039546f, 0.039546f, 0.039546f, 1.0f),
			CornerRadii,
			FLinearColor::Transparent,
			1.0f, FVector2D(0.0f, 0.0f));

		return CreateButtonStyle(Normal, Hovered, Pressed, Disabled);
	}
	else
	{
		// Toggled OFF style - gray tones
		FSlateBrush Normal = CreateTexturedBrush(
			FLinearColor(0.075521f, 0.075521f, 0.075521f, 0.0f),
			CornerRadii,
			FLinearColor(0.0f, 0.0f, 0.0f, 0.008f),
			0.0f, true, Texture);

		FSlateBrush Hovered = CreateTexturedBrush(
			FLinearColor(0.177083f, 0.177083f, 0.177083f, 1.0f),
			CornerRadii,
			FLinearColor(0.330729f, 0.330729f, 0.330729f, 1.0f),
			1.0f, false, Texture);

		FSlateBrush Pressed = CreateSolidBrush(
			FLinearColor(0.018229f, 0.018229f, 0.018229f, 1.0f),
			CornerRadii,
			FLinearColor::Transparent,
			1.0f);

		FSlateBrush Disabled = CreateSolidBrush(
			FLinearColor(0.039546f, 0.039546f, 0.039546f, 1.0f),
			CornerRadii,
			FLinearColor::Transparent,
			1.0f, FVector2D(0.0f, 0.0f));

		return CreateButtonStyle(Normal, Hovered, Pressed, Disabled);
	}
}

//-----------------------------------------------------------------------------
// Twin Item Button Styles
//-----------------------------------------------------------------------------

FButtonStyle UStyleLibrary::GetTwinItemButtonMainStyle(bool bIsActive)
{
	const FVector4 CornerRadii(4.0f, 4.0f, 4.0f, 4.0f);
	UTexture2D* Texture = GetDiagonalGradientTexture();

	if (bIsActive)
	{
		FSlateBrush Normal = CreateTexturedBrush(
			FLinearColor(0.075521f, 0.075521f, 0.075521f, 1.0f),
			CornerRadii,
			FLinearColor::Transparent,
			1.0f, false, Texture);

		FSlateBrush Hovered = CreateTexturedBrush(
			FLinearColor(0.177083f, 0.177083f, 0.177083f, 1.0f),
			CornerRadii,
			FLinearColor::Transparent,
			1.0f, false, Texture);

		FSlateBrush Pressed = CreateSolidBrush(
			FLinearColor(0.018229f, 0.018229f, 0.018229f, 1.0f),
			CornerRadii,
			FLinearColor::Transparent,
			0.0f);

		FSlateBrush Disabled = CreateSolidBrush(
			FLinearColor(0.039546f, 0.039546f, 0.039546f, 1.0f),
			CornerRadii,
			FLinearColor::Transparent,
			1.0f, FVector2D(0.0f, 0.0f));

		return CreateButtonStyle(Normal, Hovered, Pressed, Disabled);
	}
	else
	{
		FSlateBrush Normal = CreateTexturedBrush(
			FLinearColor(0.049479f, 0.049479f, 0.049479f, 0.0f),
			CornerRadii,
			FLinearColor::Transparent,
			1.0f, false, Texture);

		FSlateBrush Hovered = CreateTexturedBrush(
			FLinearColor(0.091146f, 0.091146f, 0.091146f, 1.0f),
			CornerRadii,
			FLinearColor::Transparent,
			1.0f, false, Texture);

		FSlateBrush Pressed = CreateSolidBrush(
			FLinearColor(0.018229f, 0.018229f, 0.018229f, 1.0f),
			CornerRadii,
			FLinearColor::Transparent,
			0.0f);

		FSlateBrush Disabled = CreateSolidBrush(
			FLinearColor(0.039546f, 0.039546f, 0.039546f, 1.0f),
			CornerRadii,
			FLinearColor::Transparent,
			1.0f, FVector2D(0.0f, 0.0f));

		return CreateButtonStyle(Normal, Hovered, Pressed, Disabled);
	}
}

FButtonStyle UStyleLibrary::GetTwinItemButtonEditStyle()
{
	// Uses small corner radii (1,1,1,1) for Normal, (0,0,0,0) for others
	UTexture2D* Texture = GetDiagonalGradientTexture();

	FSlateBrush Normal = CreateTexturedBrush(
		FLinearColor(0.049479f, 0.049479f, 0.049479f, 0.0f),
		FVector4(1.0f, 1.0f, 1.0f, 1.0f),
		FLinearColor(0.0f, 0.0f, 0.0f, 1.0f),
		0.0f, false, Texture);

	FSlateBrush Hovered = CreateTexturedBrush(
		FLinearColor(0.101064f, 0.246846f, 0.460938f, 1.0f),
		FVector4(0.0f, 0.0f, 0.0f, 0.0f),
		FLinearColor::Transparent,
		1.0f, false, Texture);

	FSlateBrush Pressed = CreateSolidBrush(
		FLinearColor(0.018229f, 0.018229f, 0.018229f, 1.0f),
		FVector4(0.0f, 0.0f, 0.0f, 0.0f),
		FLinearColor::Transparent,
		1.0f);

	FSlateBrush Disabled = CreateSolidBrush(
		FLinearColor(0.039546f, 0.039546f, 0.039546f, 1.0f),
		FVector4(0.0f, 0.0f, 0.0f, 0.0f),
		FLinearColor::Transparent,
		1.0f, FVector2D(0.0f, 0.0f));

	return CreateButtonStyle(Normal, Hovered, Pressed, Disabled);
}

FButtonStyle UStyleLibrary::GetTwinItemButtonDeleteStyle()
{
	// Red-toned delete button
	UTexture2D* Texture = GetDiagonalGradientTexture();

	FSlateBrush Normal = CreateTexturedBrush(
		FLinearColor(0.049479f, 0.049479f, 0.049479f, 0.0f),
		FVector4(1.0f, 1.0f, 1.0f, 1.0f),
		FLinearColor(0.0f, 0.0f, 0.0f, 1.0f),
		0.0f, false, Texture);

	FSlateBrush Hovered = CreateTexturedBrush(
		FLinearColor(0.460938f, 0.101064f, 0.101064f, 1.0f),
		FVector4(0.0f, 0.0f, 0.0f, 0.0f),
		FLinearColor::Transparent,
		1.0f, false, Texture);

	FSlateBrush Pressed = CreateSolidBrush(
		FLinearColor(0.018229f, 0.018229f, 0.018229f, 1.0f),
		FVector4(0.0f, 0.0f, 0.0f, 0.0f),
		FLinearColor::Transparent,
		1.0f);

	FSlateBrush Disabled = CreateSolidBrush(
		FLinearColor(0.039546f, 0.039546f, 0.039546f, 1.0f),
		FVector4(0.0f, 0.0f, 0.0f, 0.0f),
		FLinearColor::Transparent,
		1.0f, FVector2D(0.0f, 0.0f));

	return CreateButtonStyle(Normal, Hovered, Pressed, Disabled);
}

FButtonStyle UStyleLibrary::GetTwinGroupItemStyle(bool bIsActive)
{
	const FVector4 CornerRadii(4.0f, 4.0f, 4.0f, 4.0f);
	UTexture2D* Texture = GetDiagonalGradientTexture();

	if (bIsActive)
	{
		FSlateBrush Normal = CreateTexturedBrush(
			FLinearColor(0.075521f, 0.075521f, 0.075521f, 1.0f),
			CornerRadii,
			FLinearColor::Transparent,
			1.0f, false, Texture);

		FSlateBrush Hovered = CreateTexturedBrush(
			FLinearColor(0.177083f, 0.177083f, 0.177083f, 1.0f),
			CornerRadii,
			FLinearColor::Transparent,
			1.0f, false, Texture);

		FSlateBrush Pressed = CreateSolidBrush(
			FLinearColor(0.018229f, 0.018229f, 0.018229f, 1.0f),
			CornerRadii,
			FLinearColor::Transparent,
			0.0f);

		FSlateBrush Disabled = CreateSolidBrush(
			FLinearColor(0.039546f, 0.039546f, 0.039546f, 1.0f),
			CornerRadii,
			FLinearColor::Transparent,
			1.0f, FVector2D(0.0f, 0.0f));

		return CreateButtonStyle(Normal, Hovered, Pressed, Disabled);
	}
	else
	{
		FSlateBrush Normal = CreateTexturedBrush(
			FLinearColor(0.049479f, 0.049479f, 0.049479f, 0.0f),
			CornerRadii,
			FLinearColor::Transparent,
			1.0f, false, Texture);

		FSlateBrush Hovered = CreateTexturedBrush(
			FLinearColor(0.091146f, 0.091146f, 0.091146f, 1.0f),
			CornerRadii,
			FLinearColor::Transparent,
			1.0f, false, Texture);

		FSlateBrush Pressed = CreateSolidBrush(
			FLinearColor(0.018229f, 0.018229f, 0.018229f, 1.0f),
			CornerRadii,
			FLinearColor::Transparent,
			0.0f);

		FSlateBrush Disabled = CreateSolidBrush(
			FLinearColor(0.039546f, 0.039546f, 0.039546f, 1.0f),
			CornerRadii,
			FLinearColor::Transparent,
			1.0f, FVector2D(0.0f, 0.0f));

		return CreateButtonStyle(Normal, Hovered, Pressed, Disabled);
	}
}

//-----------------------------------------------------------------------------
// Dialog/Tab Colors
//-----------------------------------------------------------------------------

FLinearColor UStyleLibrary::GetTabAreaBackgroundColor()
{
	return FLinearColor(0.017642f, 0.017642f, 0.017642f, 1.0f);
}

FLinearColor UStyleLibrary::GetTabWidgetBorderColor()
{
	return FLinearColor(0.059511f, 0.059511f, 0.059511f, 1.0f);
}

FLinearColor UStyleLibrary::GetInnerDialogBorderColor()
{
	return FLinearColor(0.010417f, 0.010417f, 0.010417f, 1.0f);
}

FLinearColor UStyleLibrary::GetInnerDialogBackgroundColor()
{
	return FLinearColor(0.013021f, 0.013021f, 0.013021f, 1.0f);
}

//-----------------------------------------------------------------------------
// Font Styles
//-----------------------------------------------------------------------------

FSlateFontInfo UStyleLibrary::GetEditorModeLabelFont(bool bIsLight)
{
	FSlateFontInfo FontInfo;
	FontInfo.Size = 12;

	if (bIsLight)
	{
		FontInfo.TypefaceFontName = TEXT("Light");
	}
	else
	{
		FontInfo.TypefaceFontName = TEXT("Regular");
	}

	return FontInfo;
}
