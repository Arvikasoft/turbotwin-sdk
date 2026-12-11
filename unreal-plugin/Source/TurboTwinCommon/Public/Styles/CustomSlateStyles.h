// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Math/Color.h"
#include "Styling/SlateTypes.h"
#include "Styling/CoreStyle.h"
#include "Styling/AppStyle.h"
#include "Styles/TurboTwinIcons.h"

/**
 * Custom Slate styles with lazy initialization to avoid static init crashes in packaged builds
 * Icons for twin content, views, common actions and status come from TurboTwinIcons (Styles/TurboTwinIcons.h), not from here.
 */
class TURBOTWINCOMMON_API CustomSlateStyles
{
public:
	CustomSlateStyles() = delete;
	~CustomSlateStyles() = delete;

public:
	// Simple types - safe for static init (no dependencies)
	static constexpr FLinearColor _Green{ 0.35f, 1.f, 0.f, 1.f };
	static constexpr FLinearColor _Red{ 1.f, 0.09f, 0.09f, 1.f };
	static constexpr FLinearColor _Orange{ 1.f, 0.5f, 0.05f, 1.f };
	static constexpr FLinearColor _ConnectedColor{ 0.35f, 1.f, 0.f, 1.f };
	static constexpr FLinearColor _DisconnectedColor{ 1.f, 0.09f, 0.09f, 1.f };
	static constexpr FLinearColor _Black5PercentAlpha{ 0.f, 0.f, 0.f, 0.05f };
	static constexpr FLinearColor _White5PercentAlpha{ 1.f, 1.f, 1.f, 0.05f };
	static constexpr FLinearColor _Transparent{ 1.f, 1.f, 1.f, 0 };
	static constexpr FLinearColor _White10PercentAlpha{ 1.f, 1.f, 1.f, 0.1f };
	static constexpr FLinearColor _Black10PercentAlpha{ 0.f, 0.f, 0.f, 0.1f };
	static const inline FMargin _PaddingButtonNormal{ 4.f, 2.f, 4.f, 2.f };
	static const inline FMargin _PaddingToggleButton{ 6.f, 2.f };
	static const inline FMargin _PaddingButtonPressed{ 4.f, 3.f, 4.f, 1.f };
	static const inline FMargin _Padding1{ 1.f };
	static const inline FMargin _Padding1_0{ 1.f, 0.f };
	static const inline FMargin _Padding2{ 2.f };
	static const inline FMargin _Padding2_0{ 2.f, 0.f };
	static const inline FMargin _Padding3{ 3.f };
	static const inline FMargin _Padding3_0{ 3.f, 0.f };
	static const inline FMargin _Padding4{ 4.f };
	static const inline FMargin _Padding4_0{ 4.f, 0.f };
	static const inline FMargin _Padding5{ 5.f };
	static const inline FMargin _Padding5_0{ 5.f, 0.f };
	static const inline FMargin _PaddingButton{ 4.f, 2.f, 4.f, 2.f };
	static const inline FMargin _PaddingPressed{ 4.f, 3.f, 4.f, 1.f };

	static const FSlateRoundedBoxBrush& Rounded8Brush()
	{
		static FSlateRoundedBoxBrush Brush(FLinearColor(1.f, 1.f, 1.f, 1.f), 8.f);
		return Brush;
	}

	static const FSlateRoundedBoxBrush& Rounded6Brush()
	{
		static FSlateRoundedBoxBrush Brush(FLinearColor(1.f, 1.f, 1.f, 1.f), 6.f);
		return Brush;
	}

	static const FSlateRoundedBoxBrush& Rounded4Brush()
	{
		static FSlateRoundedBoxBrush Brush(FLinearColor(1.f, 1.f, 1.f, 1.f), 4.f);
		return Brush;
	}

    static const FSlateRoundedBoxBrush& Rounded2Brush()
    {
        static FSlateRoundedBoxBrush Brush(FLinearColor(1.f, 1.f, 1.f, 1.f), 2.f);
        return Brush;
    }

	static const FSlateRoundedBoxBrush& Circle10Brush()
	{
		static FSlateRoundedBoxBrush Brush(FLinearColor(1.f, 1.f, 1.f, 1.f), 5.f);
		return Brush;
	}

	static const FSlateRoundedBoxBrush& Circle8Brush()
	{
		static FSlateRoundedBoxBrush Brush(FLinearColor(1.f, 1.f, 1.f, 1.f), 4.f);
		return Brush;
	}

	static const FSlateRoundedBoxBrush& Circle6Brush()
	{
		static FSlateRoundedBoxBrush Brush(FLinearColor(1.f, 1.f, 1.f, 1.f), 3.f);
		return Brush;
	}

	static const FSlateBrush& _Black5PercentAlphaBrush()
	{
		static FSlateBrush Brush = []() {
			FSlateBrush B;
			B.TintColor = _Black5PercentAlpha;
			return B;
		}();
		return Brush;
	}

	static const FSlateBrush& _Black10PercentAlphaBrush()
	{
		static FSlateBrush Brush = []() {
			FSlateBrush B;
			B.TintColor = _Black10PercentAlpha;
			return B;
		}();
		return Brush;
	}

	static const FEditableTextBoxStyle& _TextBoxStyle()
	{
		static FEditableTextBoxStyle Style = []() {
			FEditableTextBoxStyle S = FCoreStyle::Get().GetWidgetStyle<FEditableTextBoxStyle>("NormalEditableTextBox");
			S.Padding = FMargin(5.f, 5.f, 5.f, 4.f);
			S.ForegroundColor = FSlateColor(FLinearColor(1.0f, 1.0f, 1.0f, 0.75f));
			S.TextStyle.SetOverflowPolicy(ETextOverflowPolicy::Ellipsis);
			S.TextStyle.SetFont(_LabelFont9());
			return S;
		}();
		return Style;
	}

	static const FSlateBrush& _ConnectedColorBrush()
	{
		static FSlateBrush Brush = []() {
			FSlateBrush B;
			B.TintColor = _ConnectedColor;
			return B;
		}();
		return Brush;
	}

	static const FSlateBrush& _DisconnectedColorBrush()
	{
		static FSlateBrush Brush = []() {
			FSlateBrush B;
			B.TintColor = _DisconnectedColor;
			return B;
		}();
		return Brush;
	}

	static const FButtonStyle& _ButtonStyle()
	{
		static FButtonStyle Style = []() {
			FButtonStyle S = FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("Button");
			S.SetNormalPadding(0.f);
			S.SetPressedPadding(0.f);
			return S;
		}();
		return Style;
	}

	static const FCheckBoxStyle& _ToggleButtonGreyStyle()
	{
		static FCheckBoxStyle Style = []() {
			FCheckBoxStyle S = FAppStyle::Get().GetWidgetStyle<FCheckBoxStyle>("ToggleButtonCheckBox");
			const FLinearColor GreyChecked(0.05f, 0.05f, 0.05f, 1.0f);
			const FLinearColor GreyCheckedHovered(0.1f, 0.1f, 0.1f, 1.0f);
			S.SetPadding(FMargin(0.f));
			S.CheckedImage.TintColor = FSlateColor(GreyChecked);
			S.CheckedHoveredImage.TintColor = FSlateColor(GreyCheckedHovered);
			return S;
		}();
		return Style;
	}

	// For button within a simple button
	static const FButtonStyle& _SimpleButtonLightHoverStyle()
	{
		static FButtonStyle Style = []() {
			FButtonStyle S = FAppStyle::Get().GetWidgetStyle<FButtonStyle>("SimpleButton");
			S.SetNormalPadding(_PaddingButtonNormal);
			S.SetPressedPadding(_PaddingButtonPressed);
			S.Hovered.TintColor = FSlateColor(FLinearColor(0.4f, 0.4f, 0.4f, 0.6f));
			return S;
		}();
		return Style;
	}

	// =================================================================
	// Main Menu Button Styles (from BPFL_StyleLibrary)
	// =================================================================

	// Main menu padding values from Blueprint
	static const inline FMargin _MainMenuNormalPadding{ 12.0f, 1.5f, 12.0f, 1.5f };
	static const inline FMargin _MainMenuPressedPadding{ 12.0f, 2.5f, 12.0f, 0.5f };

	// Main menu background color (from WBP_MainMenu)
	static const inline FLinearColor _MainMenuBackgroundColor{ 0.007812f, 0.007812f, 0.007812f, 0.997f };

	// Connection indicator colors
	static const inline FLinearColor _IndicatorDisabledColor{ 0.3f, 0.3f, 0.3f, 1.0f };
	static const inline FLinearColor _IndicatorConnectedColor{ 0.0f, 1.0f, 0.0f, 1.0f };

	// Separator color
	static const inline FLinearColor _SeparatorColor{ 1.0f, 1.0f, 1.0f, 0.7f };

	// Main Menu Begin Button Style (left button with rounded left corners)
	static const FButtonStyle& _MainMenuBeginButtonStyle(bool bSelected = false)
	{
		// Not selected state
		static FButtonStyle NormalStyle = []() {
			FButtonStyle S;
			// Normal - nearly transparent dark
			S.Normal.TintColor = FLinearColor(0.075521f, 0.075521f, 0.075521f, 0.0f);
			S.Normal.DrawAs = ESlateBrushDrawType::RoundedBox;
			S.Normal.OutlineSettings.CornerRadii = FVector4(16.0f, 0.0f, 0.0f, 16.0f);
			S.Normal.OutlineSettings.Color = FLinearColor(0.0f, 0.0f, 0.0f, 0.008f);
			S.Normal.OutlineSettings.Width = 0.0f;
			S.Normal.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
			// Hovered - slightly lighter
			S.Hovered.TintColor = FLinearColor(0.177083f, 0.177083f, 0.177083f, 1.0f);
			S.Hovered.DrawAs = ESlateBrushDrawType::RoundedBox;
			S.Hovered.OutlineSettings.CornerRadii = FVector4(16.0f, 0.0f, 0.0f, 16.0f);
			S.Hovered.OutlineSettings.Color = FLinearColor(0.330729f, 0.330729f, 0.330729f, 1.0f);
			S.Hovered.OutlineSettings.Width = 1.0f;
			S.Hovered.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
			// Pressed - very dark
			S.Pressed.TintColor = FLinearColor(0.018229f, 0.018229f, 0.018229f, 1.0f);
			S.Pressed.DrawAs = ESlateBrushDrawType::RoundedBox;
			S.Pressed.OutlineSettings.CornerRadii = FVector4(16.0f, 0.0f, 0.0f, 16.0f);
			S.Pressed.OutlineSettings.Width = 1.0f;
			S.Pressed.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
			// Disabled
			S.Disabled.TintColor = FLinearColor(0.039546f, 0.039546f, 0.039546f, 1.0f);
			S.Disabled.DrawAs = ESlateBrushDrawType::RoundedBox;
			S.Disabled.OutlineSettings.CornerRadii = FVector4(16.0f, 0.0f, 0.0f, 16.0f);
			S.Disabled.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
			S.SetNormalPadding(_MainMenuNormalPadding);
			S.SetPressedPadding(_MainMenuPressedPadding);
			return S;
		}();

		// Selected/Highlighted state - blue
		static FButtonStyle SelectedStyle = []() {
			FButtonStyle S;
			// Normal - blue
			S.Normal.TintColor = FLinearColor(0.052516f, 0.178878f, 0.401042f, 1.0f);
			S.Normal.DrawAs = ESlateBrushDrawType::RoundedBox;
			S.Normal.OutlineSettings.CornerRadii = FVector4(16.0f, 0.0f, 0.0f, 16.0f);
			S.Normal.OutlineSettings.Color = FLinearColor(0.130950f, 0.446033f, 1.0f, 1.0f);
			S.Normal.OutlineSettings.Width = 1.0f;
			S.Normal.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
			// Hovered - lighter blue
			S.Hovered.TintColor = FLinearColor(0.019836f, 0.196757f, 0.507812f, 1.0f);
			S.Hovered.DrawAs = ESlateBrushDrawType::RoundedBox;
			S.Hovered.OutlineSettings.CornerRadii = FVector4(16.0f, 0.0f, 0.0f, 16.0f);
			S.Hovered.OutlineSettings.Color = FLinearColor(0.130950f, 0.446033f, 1.0f, 1.0f);
			S.Hovered.OutlineSettings.Width = 1.0f;
			S.Hovered.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
			// Pressed - darker blue
			S.Pressed.TintColor = FLinearColor(0.004774f, 0.016262f, 0.036458f, 1.0f);
			S.Pressed.DrawAs = ESlateBrushDrawType::RoundedBox;
			S.Pressed.OutlineSettings.CornerRadii = FVector4(16.0f, 0.0f, 0.0f, 16.0f);
			S.Pressed.OutlineSettings.Color = FLinearColor(0.001364f, 0.004646f, 0.010417f, 1.0f);
			S.Pressed.OutlineSettings.Width = 1.0f;
			S.Pressed.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
			// Disabled
			S.Disabled.TintColor = FLinearColor(0.039546f, 0.039546f, 0.039546f, 1.0f);
			S.Disabled.DrawAs = ESlateBrushDrawType::RoundedBox;
			S.Disabled.OutlineSettings.CornerRadii = FVector4(16.0f, 0.0f, 0.0f, 16.0f);
			S.Disabled.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
			S.SetNormalPadding(_MainMenuNormalPadding);
			S.SetPressedPadding(_MainMenuPressedPadding);
			return S;
		}();

		return bSelected ? SelectedStyle : NormalStyle;
	}

	// Main Menu Mid Button Style (middle buttons with no rounded corners)
	static const FButtonStyle& _MainMenuMidButtonStyle(bool bSelected = false)
	{
		// Not selected state
		static FButtonStyle NormalStyle = []() {
			FButtonStyle S;
			S.Normal.TintColor = FLinearColor(0.075521f, 0.075521f, 0.075521f, 0.0f);
			S.Normal.DrawAs = ESlateBrushDrawType::RoundedBox;
			S.Normal.OutlineSettings.CornerRadii = FVector4(0.0f, 0.0f, 0.0f, 0.0f);
			S.Normal.OutlineSettings.Color = FLinearColor(0.0f, 0.0f, 0.0f, 0.008f);
			S.Normal.OutlineSettings.Width = 0.0f;
			S.Normal.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
			S.Hovered.TintColor = FLinearColor(0.177083f, 0.177083f, 0.177083f, 1.0f);
			S.Hovered.DrawAs = ESlateBrushDrawType::RoundedBox;
			S.Hovered.OutlineSettings.CornerRadii = FVector4(0.0f, 0.0f, 0.0f, 0.0f);
			S.Hovered.OutlineSettings.Color = FLinearColor(0.330729f, 0.330729f, 0.330729f, 1.0f);
			S.Hovered.OutlineSettings.Width = 1.0f;
			S.Hovered.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
			S.Pressed.TintColor = FLinearColor(0.018229f, 0.018229f, 0.018229f, 1.0f);
			S.Pressed.DrawAs = ESlateBrushDrawType::RoundedBox;
			S.Pressed.OutlineSettings.CornerRadii = FVector4(0.0f, 0.0f, 0.0f, 0.0f);
			S.Pressed.OutlineSettings.Width = 1.0f;
			S.Pressed.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
			S.Disabled.TintColor = FLinearColor(0.039546f, 0.039546f, 0.039546f, 1.0f);
			S.Disabled.DrawAs = ESlateBrushDrawType::RoundedBox;
			S.Disabled.OutlineSettings.CornerRadii = FVector4(0.0f, 0.0f, 0.0f, 0.0f);
			S.Disabled.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
			S.SetNormalPadding(_MainMenuNormalPadding);
			S.SetPressedPadding(_MainMenuPressedPadding);
			return S;
		}();

		static FButtonStyle SelectedStyle = []() {
			FButtonStyle S;
			S.Normal.TintColor = FLinearColor(0.052516f, 0.178878f, 0.401042f, 1.0f);
			S.Normal.DrawAs = ESlateBrushDrawType::RoundedBox;
			S.Normal.OutlineSettings.CornerRadii = FVector4(0.0f, 0.0f, 0.0f, 0.0f);
			S.Normal.OutlineSettings.Color = FLinearColor(0.130950f, 0.446033f, 1.0f, 1.0f);
			S.Normal.OutlineSettings.Width = 1.0f;
			S.Normal.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
			S.Hovered.TintColor = FLinearColor(0.019836f, 0.196757f, 0.507812f, 1.0f);
			S.Hovered.DrawAs = ESlateBrushDrawType::RoundedBox;
			S.Hovered.OutlineSettings.CornerRadii = FVector4(0.0f, 0.0f, 0.0f, 0.0f);
			S.Hovered.OutlineSettings.Color = FLinearColor(0.130950f, 0.446033f, 1.0f, 1.0f);
			S.Hovered.OutlineSettings.Width = 1.0f;
			S.Hovered.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
			S.Pressed.TintColor = FLinearColor(0.004774f, 0.016262f, 0.036458f, 1.0f);
			S.Pressed.DrawAs = ESlateBrushDrawType::RoundedBox;
			S.Pressed.OutlineSettings.CornerRadii = FVector4(0.0f, 0.0f, 0.0f, 0.0f);
			S.Pressed.OutlineSettings.Color = FLinearColor(0.001364f, 0.004646f, 0.010417f, 1.0f);
			S.Pressed.OutlineSettings.Width = 1.0f;
			S.Pressed.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
			S.Disabled.TintColor = FLinearColor(0.039546f, 0.039546f, 0.039546f, 1.0f);
			S.Disabled.DrawAs = ESlateBrushDrawType::RoundedBox;
			S.Disabled.OutlineSettings.CornerRadii = FVector4(0.0f, 0.0f, 0.0f, 0.0f);
			S.Disabled.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
			S.SetNormalPadding(_MainMenuNormalPadding);
			S.SetPressedPadding(_MainMenuPressedPadding);
			return S;
		}();

		return bSelected ? SelectedStyle : NormalStyle;
	}

	// Main Menu End Button Style (right button with rounded right corners)
	static const FButtonStyle& _MainMenuEndButtonStyle(bool bSelected = false)
	{
		// Not selected state
		static FButtonStyle NormalStyle = []() {
			FButtonStyle S;
			S.Normal.TintColor = FLinearColor(0.075521f, 0.075521f, 0.075521f, 0.0f);
			S.Normal.DrawAs = ESlateBrushDrawType::RoundedBox;
			S.Normal.OutlineSettings.CornerRadii = FVector4(0.0f, 16.0f, 16.0f, 0.0f);
			S.Normal.OutlineSettings.Color = FLinearColor(0.0f, 0.0f, 0.0f, 0.029f);
			S.Normal.OutlineSettings.Width = 0.0f;
			S.Normal.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
			S.Hovered.TintColor = FLinearColor(0.177083f, 0.177083f, 0.177083f, 1.0f);
			S.Hovered.DrawAs = ESlateBrushDrawType::RoundedBox;
			S.Hovered.OutlineSettings.CornerRadii = FVector4(0.0f, 16.0f, 16.0f, 0.0f);
			S.Hovered.OutlineSettings.Color = FLinearColor(0.330729f, 0.330729f, 0.330729f, 1.0f);
			S.Hovered.OutlineSettings.Width = 1.0f;
			S.Hovered.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
			S.Pressed.TintColor = FLinearColor(0.018229f, 0.018229f, 0.018229f, 1.0f);
			S.Pressed.DrawAs = ESlateBrushDrawType::RoundedBox;
			S.Pressed.OutlineSettings.CornerRadii = FVector4(0.0f, 16.0f, 16.0f, 0.0f);
			S.Pressed.OutlineSettings.Width = 1.0f;
			S.Pressed.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
			S.Disabled.TintColor = FLinearColor(0.039546f, 0.039546f, 0.039546f, 1.0f);
			S.Disabled.DrawAs = ESlateBrushDrawType::RoundedBox;
			S.Disabled.OutlineSettings.CornerRadii = FVector4(0.0f, 16.0f, 16.0f, 0.0f);
			S.Disabled.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
			S.SetNormalPadding(_MainMenuNormalPadding);
			S.SetPressedPadding(_MainMenuPressedPadding);
			return S;
		}();

		static FButtonStyle SelectedStyle = []() {
			FButtonStyle S;
			S.Normal.TintColor = FLinearColor(0.052516f, 0.178878f, 0.401042f, 1.0f);
			S.Normal.DrawAs = ESlateBrushDrawType::RoundedBox;
			S.Normal.OutlineSettings.CornerRadii = FVector4(0.0f, 16.0f, 16.0f, 0.0f);
			S.Normal.OutlineSettings.Color = FLinearColor(0.130950f, 0.446033f, 1.0f, 1.0f);
			S.Normal.OutlineSettings.Width = 1.0f;
			S.Normal.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
			S.Hovered.TintColor = FLinearColor(0.019836f, 0.196757f, 0.507812f, 1.0f);
			S.Hovered.DrawAs = ESlateBrushDrawType::RoundedBox;
			S.Hovered.OutlineSettings.CornerRadii = FVector4(0.0f, 16.0f, 16.0f, 0.0f);
			S.Hovered.OutlineSettings.Color = FLinearColor(0.130950f, 0.446033f, 1.0f, 1.0f);
			S.Hovered.OutlineSettings.Width = 1.0f;
			S.Hovered.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
			S.Pressed.TintColor = FLinearColor(0.004774f, 0.016262f, 0.036458f, 1.0f);
			S.Pressed.DrawAs = ESlateBrushDrawType::RoundedBox;
			S.Pressed.OutlineSettings.CornerRadii = FVector4(0.0f, 16.0f, 16.0f, 0.0f);
			S.Pressed.OutlineSettings.Color = FLinearColor(0.001364f, 0.004646f, 0.010417f, 1.0f);
			S.Pressed.OutlineSettings.Width = 1.0f;
			S.Pressed.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
			S.Disabled.TintColor = FLinearColor(0.039546f, 0.039546f, 0.039546f, 1.0f);
			S.Disabled.DrawAs = ESlateBrushDrawType::RoundedBox;
			S.Disabled.OutlineSettings.CornerRadii = FVector4(0.0f, 16.0f, 16.0f, 0.0f);
			S.Disabled.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
			S.SetNormalPadding(_MainMenuNormalPadding);
			S.SetPressedPadding(_MainMenuPressedPadding);
			return S;
		}();

		return bSelected ? SelectedStyle : NormalStyle;
	}

	// Main menu background brush
	static const FSlateBrush& _MainMenuBackgroundBrush()
	{
		static FSlateBrush Brush = []() {
			FSlateBrush B;
			B.TintColor = _MainMenuBackgroundColor;
			return B;
		}();
		return Brush;
	}

	// Separator brush for main menu
	static const FSlateBrush& _MainMenuSeparatorBrush()
	{
		static FSlateBrush Brush = []() {
			FSlateBrush B;
			B.ImageSize = FVector2D(1.0f, 8.0f);
			B.TintColor = _SeparatorColor;
			return B;
		}();
		return Brush;
	}

	// Connection indicator brush (gray when disconnected)
	static const FSlateBrush& _IndicatorBrush(bool bConnected = false)
	{
		static FSlateBrush DisconnectedBrush = []() {
			FSlateBrush B;
			B.ImageSize = FVector2D(7.0f, 7.0f);
			B.TintColor = _IndicatorDisabledColor;
			return B;
		}();

		static FSlateBrush ConnectedBrush = []() {
			FSlateBrush B;
			B.ImageSize = FVector2D(7.0f, 7.0f);
			B.TintColor = _IndicatorConnectedColor;
			return B;
		}();

		return bConnected ? ConnectedBrush : DisconnectedBrush;
	}

	// Legacy metallic button style - kept for backward compatibility
	static const FButtonStyle& _MetallicButtonStyle()
	{
		return _MainMenuMidButtonStyle(false);
	}

	// Metallic background brush - now uses main menu background
	static const FSlateBrush& _MetallicBackgroundBrush()
	{
		return _MainMenuBackgroundBrush();
	}

	// Darker metallic border brush - now uses main menu background
	static const FSlateBrush& _MetallicBorderBrush()
	{
		static FSlateBrush Brush = []() {
			FSlateBrush B;
			// Slightly darker than background for border effect
			B.TintColor = FLinearColor(0.005f, 0.005f, 0.005f, 1.0f);
			return B;
		}();
		return Brush;
	}

	// =================================================================
	// Workspace Item Button Styles (from WBP_WorkspaceItem)
	// =================================================================

	// Workspace transparent button - used for edit, expand/collapse buttons
	static const FButtonStyle& _WorkspaceTransparentButtonStyle()
	{
		static FButtonStyle Style = []() {
			FButtonStyle S;
			// Normal - nearly transparent blue
			S.Normal.TintColor = FLinearColor(0.014444f, 0.036889f, 0.064803f, 0.0f);
			// Hovered - bright blue
			S.Hovered.TintColor = FLinearColor(0.101064f, 0.246846f, 0.460938f, 1.0f);
			// Pressed - dark blue
			S.Pressed.TintColor = FLinearColor(0.004576f, 0.011649f, 0.020833f, 1.0f);
			// Disabled
			S.Disabled.TintColor = FLinearColor(0.039546f, 0.039546f, 0.039546f, 0.5f);
			S.SetNormalPadding(FMargin(0.0f));
			S.SetPressedPadding(FMargin(0.0f));
			return S;
		}();
		return Style;
	}

	// Workspace directory background color
	static const FLinearColor _WorkspaceDirectoryBackgroundColor;

	// Workspace file background color (slightly darker)
	static const FLinearColor _WorkspaceFileBackgroundColor;

	// Workspace file inner background color
	static const FLinearColor _WorkspaceFileInnerBackgroundColor;

	// Workspace item selected background color (blue highlight - matches hover color)
	static const FLinearColor _WorkspaceItemSelectedBackgroundColor;

	// Workspace vertical line color (for hierarchy indicator)
	static const FLinearColor _WorkspaceLineColor;

	// Icon background color
	static const inline FLinearColor _IconBackgroundColor{ 0.0f, 0.0f, 0.0f, 0.1f };

	// Folder icon size
	static const inline FVector2D _FolderIconSize{ 20.0f, 20.0f };

	// File icon size
	static const inline FVector2D _FileIconSize{ 14.0f, 14.0f };

	// Expand/collapse icon size
	static const inline FVector2D _ExpandCollapseIconSize{ 8.0f, 8.0f };

	// Action icon size (edit, delete, etc.)
	static const inline FVector2D _ActionIconSize{ 14.0f, 14.0f };

	// Warning icon size
	static const inline FVector2D _WarningIconSize{ 16.0f, 16.0f };

	// Icon alpha when not hovered
	static const inline float _IconAlpha{ 0.8f };

	// =================================================================
	// Dialog Styles (from WBP_FileTreeBase / WBP_DialogEmpty)
	// =================================================================

	// Dialog background color (from WBP_FileTreeBase)
	static const inline FLinearColor _DialogBackgroundColor{ 0.018229f, 0.018229f, 0.018229f, 1.0f };

	// Dialog border color (from WBP_FileTreeBase)
	static const inline FLinearColor _DialogBorderColor{ 0.007812f, 0.007812f, 0.007812f, 1.0f };

	// Dialog background brush
	static const FSlateBrush& _DialogBackgroundBrush()
	{
		static FSlateBrush Brush = []() {
			FSlateBrush B;
			B.TintColor = _DialogBackgroundColor;
			return B;
		}();
		return Brush;
	}

	// Dialog border brush
	static const FSlateBrush& _DialogBorderBrush()
	{
		static FSlateBrush Brush = []() {
			FSlateBrush B;
			B.TintColor = _DialogBorderColor;
			return B;
		}();
		return Brush;
	}

	// Dialog body outer border color (from WBP_DialogBody)
	static const inline FLinearColor _DialogBodyOuterBorderColor{ 0.005208f, 0.005208f, 0.005208f, 1.0f };

	// Dialog body inner background color (from WBP_DialogBody)
	static const inline FLinearColor _DialogBodyInnerBackgroundColor{ 0.020833f, 0.020833f, 0.020833f, 1.0f };

	// Dialog body outer border brush
	static const FSlateBrush& _DialogBodyOuterBorderBrush()
	{
		static FSlateBrush Brush = []() {
			FSlateBrush B;
			B.TintColor = _DialogBodyOuterBorderColor;
			return B;
		}();
		return Brush;
	}

	// Dialog body inner background brush
	static const FSlateBrush& _DialogBodyInnerBackgroundBrush()
	{
		static FSlateBrush Brush = []() {
			FSlateBrush B;
			B.TintColor = _DialogBodyInnerBackgroundColor;
			return B;
		}();
		return Brush;
	}

	// Dialog background overlay color (from WBP_DialogBackground - semi-transparent)
	static const inline FLinearColor _DialogOverlayColor{ 0.0f, 0.0f, 0.0f, 0.6f };

	// Dialog overlay brush (for modal backgrounds)
	static const FSlateBrush& _DialogOverlayBrush()
	{
		static FSlateBrush Brush = []() {
			FSlateBrush B;
			B.TintColor = _DialogOverlayColor;
			return B;
		}();
		return Brush;
	}

	// Title bar padding (from WBP_DialogEmpty)
	static const inline FMargin _TitleBarPadding{ 7.0f, 7.0f, 7.0f, 7.0f };

	// Title bar background color (from WBP_TitleBar - dark blue)
	static const inline FLinearColor _TitleBarBackgroundColor{ 0.039216f, 0.098039f, 0.180392f, 1.0f };

	// Title bar background brush
	static const FSlateBrush& _TitleBarBackgroundBrush()
	{
		static FSlateBrush Brush = []() {
			FSlateBrush B;
			B.TintColor = _TitleBarBackgroundColor;
			return B;
		}();
		return Brush;
	}

	// Title bar close button style (from WBP_TitleBar)
	static const FButtonStyle& _TitleBarCloseButtonStyle()
	{
		static FButtonStyle Style = []() {
			FButtonStyle S;
			// Normal - dark blue
			S.Normal.TintColor = FLinearColor(0.061096f, 0.149223f, 0.278646f, 1.0f);
			// Hovered - brighter blue
			S.Hovered.TintColor = FLinearColor(0.101064f, 0.246846f, 0.460938f, 1.0f);
			// Pressed - very dark blue
			S.Pressed.TintColor = FLinearColor(0.011420f, 0.027892f, 0.052083f, 1.0f);
			// Disabled
			S.Disabled.TintColor = FLinearColor(0.039546f, 0.039546f, 0.039546f, 0.5f);
			S.SetNormalPadding(FMargin(12.0f, 1.5f, 12.0f, 1.5f));
			S.SetPressedPadding(FMargin(12.0f, 2.5f, 12.0f, 0.5f));
			return S;
		}();
		return Style;
	}

	// Close button border background color (from WBP_TitleBar)
	static const inline FLinearColor _CloseButtonBorderColor{ 0.013704f, 0.033471f, 0.062500f, 1.0f };

	// =================================================================
	// Twin Item Styles (from WBP_TwinItem)
	// =================================================================

	// Twin item outer border color (transparent gray)
	static const FLinearColor _TwinItemOuterBorderColor;

	// Twin item selected border color
	static const FLinearColor _TwinItemSelectedBorderColor;

	// Twin item text color (white 80% alpha)
	static const FLinearColor _TwinItemTextColor;

	// Twin item action button style (for edit, delete, apply, revert buttons)
	static const FButtonStyle& _TwinItemActionButtonStyle()
	{
		static FButtonStyle Style = []() {
			FButtonStyle S;
			// Normal - transparent
			S.Normal.TintColor = FLinearColor(0.075521f, 0.075521f, 0.075521f, 0.0f);
			// Hovered - light gray
			S.Hovered.TintColor = FLinearColor(0.190104f, 0.190104f, 0.190104f, 1.0f);
			// Pressed - dark gray
			S.Pressed.TintColor = FLinearColor(0.031250f, 0.031250f, 0.031250f, 1.0f);
			// Disabled
			S.Disabled.TintColor = FLinearColor(0.039546f, 0.039546f, 0.039546f, 0.5f);
			S.SetNormalPadding(FMargin(4.0f));
			S.SetPressedPadding(FMargin(4.0f));
			return S;
		}();
		return Style;
	}

	// Twin item main button style
	static const FButtonStyle& _TwinItemMainButtonStyle()
	{
		static FButtonStyle Style = []() {
			FButtonStyle S;
			// Normal - transparent
			S.Normal.TintColor = FLinearColor(0.049479f, 0.049479f, 0.049479f, 0.0f);
			// Hovered - light gray
			S.Hovered.TintColor = FLinearColor(0.15f, 0.15f, 0.15f, 1.0f);
			// Pressed - dark gray
			S.Pressed.TintColor = FLinearColor(0.031250f, 0.031250f, 0.031250f, 1.0f);
			// Disabled
			S.Disabled.TintColor = FLinearColor(0.039546f, 0.039546f, 0.039546f, 0.5f);
			S.SetNormalPadding(FMargin(0.0f));
			S.SetPressedPadding(FMargin(0.0f));
			return S;
		}();
		return Style;
	}

	// =================================================================
	// Twin Group Styles (from WBP_TwinGroup)
	// =================================================================

	// Twin group outer border color (almost transparent)
	static const FLinearColor _TwinGroupOuterBorderColor;

	// Twin group icon background (10% black)
	static const FLinearColor _TwinGroupIconBackgroundColor;

	// Twin group shadow color
	static const FLinearColor _TwinGroupShadowColor;

	// Twin group button style (with blue hover)
	static const FButtonStyle& _TwinGroupButtonStyle()
	{
		static FButtonStyle Style = []() {
			FButtonStyle S;
			// Normal - transparent
			S.Normal.TintColor = FLinearColor(0.075521f, 0.075521f, 0.075521f, 0.0f);
			// Hovered - blue
			S.Hovered.TintColor = FLinearColor(0.101064f, 0.246846f, 0.460938f, 1.0f);
			// Pressed - very dark
			S.Pressed.TintColor = FLinearColor(0.010417f, 0.010417f, 0.010417f, 1.0f);
			// Disabled
			S.Disabled.TintColor = FLinearColor(0.039546f, 0.039546f, 0.039546f, 0.5f);
			S.SetNormalPadding(FMargin(0.0f));
			S.SetPressedPadding(FMargin(0.0f));
			return S;
		}();
		return Style;
	}

	// Twin group add button style (with gray hover)
	static const FButtonStyle& _TwinGroupAddButtonStyle()
	{
		static FButtonStyle Style = []() {
			FButtonStyle S;
			// Normal - transparent
			S.Normal.TintColor = FLinearColor(0.075521f, 0.075521f, 0.075521f, 0.0f);
			// Hovered - gray with 60% alpha
			S.Hovered.TintColor = FLinearColor(0.281250f, 0.281250f, 0.281250f, 0.6f);
			// Pressed - dark blue
			S.Pressed.TintColor = FLinearColor(0.011420f, 0.027892f, 0.052083f, 1.0f);
			// Disabled
			S.Disabled.TintColor = FLinearColor(0.039546f, 0.039546f, 0.039546f, 0.5f);
			S.SetNormalPadding(FMargin(4.0f));
			S.SetPressedPadding(FMargin(4.0f));
			return S;
		}();
		return Style;
	}

	// =================================================================
	// Panel Button Styles (from WBP_ButtonsPanel)
	// =================================================================

	// Standard panel button style (gray, opaque)
	static const FButtonStyle& _PanelButtonStyle()
	{
		static FButtonStyle Style = []() {
			FButtonStyle S;
			// Normal - gray (opaque)
			S.Normal.TintColor = FLinearColor(0.075521f, 0.075521f, 0.075521f, 1.0f);
			// Hovered - lighter gray
			S.Hovered.TintColor = FLinearColor(0.177083f, 0.177083f, 0.177083f, 1.0f);
			// Pressed - very dark
			S.Pressed.TintColor = FLinearColor(0.018229f, 0.018229f, 0.018229f, 1.0f);
			// Disabled
			S.Disabled.TintColor = FLinearColor(0.039546f, 0.039546f, 0.039546f, 0.5f);
			S.SetNormalPadding(FMargin(12.0f, 1.5f, 12.0f, 1.5f));
			S.SetPressedPadding(FMargin(12.0f, 2.5f, 12.0f, 0.5f));
			return S;
		}();
		return Style;
	}

	static const FCheckBoxStyle& _ToggleButtonStyle()
	{
		static FCheckBoxStyle Style = []() {
			FCheckBoxStyle S = FAppStyle::Get().GetWidgetStyle<FCheckBoxStyle>("ToggleButtonCheckBox");
			S.SetPadding(_PaddingToggleButton);
			return S;
		}();
		return Style;
	}

	static const FSlateBrush& _WhiteBrush()
	{
		static FSlateBrush Brush = []() {
			FSlateBrush B;
			B.TintColor = FLinearColor(1.0f, 1.0f, 1.0f, 1.0f);
			B.SetResourceObject(nullptr);
			return B;
		}();
		return Brush;
	}

	static const FSlateRoundedBoxBrush& _RoundedBrush4()
	{
		static FSlateRoundedBoxBrush Brush{ FLinearColor(1.0f, 1.0f, 1.0f, 1.f), 4.0f, FVector2D(16.0f, 16.0f) };
		return Brush;
	}

	static const FSlateFontInfo& _LabelFont6()
	{
		static FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Regular", 6);
		return Font;
	}

	static const FSlateFontInfo& _LabelFont7()
	{
		static FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Regular", 7);
		return Font;
	}

	static const FSlateFontInfo& _LabelFont8()
	{
		static FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Regular", 8);
		return Font;
	}

	static const FSlateFontInfo& _LabelFont9()
	{
		static FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Regular", 9);
		return Font;
	}

	static const FSlateFontInfo& _LabelFont10()
	{
		static FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Regular", 10);
		return Font;
	}

	static const FSlateFontInfo& _LabelFont11()
	{
		static FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Regular", 11);
		return Font;
	}

	static const FSlateFontInfo& _LabelFont12()
	{
		static FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Regular", 12);
		return Font;
	}

	static const FButtonStyle& _TransparentButtonStyle()
	{
		static FButtonStyle Style = []() {
			FButtonStyle S;
			S.Normal.TintColor = FLinearColor::Transparent;
			S.Hovered.TintColor = FLinearColor(1.0f, 1.0f, 1.0f, 0.1f);
			S.Pressed.TintColor = FLinearColor(1.0f, 1.0f, 1.0f, 0.2f);
			S.SetNormalPadding(FMargin(0.0f));
			S.SetPressedPadding(FMargin(0.0f));
			return S;
		}();
		return Style;
	}

	static const FButtonStyle& _ClusterItemButtonStyle()
	{
		static FButtonStyle Style = []() {
			FButtonStyle S;
			
			// Base rounded box settings
			auto ConfigureBrush = [](FSlateBrush& B) {
				B.DrawAs = ESlateBrushDrawType::RoundedBox;
				B.OutlineSettings.CornerRadii = FVector4(16.0f, 16.0f, 16.0f, 16.0f);
				B.OutlineSettings.RoundingType = ESlateBrushRoundingType::HalfHeightRadius;
				B.OutlineSettings.Width = 1.0f;
				B.OutlineSettings.Color = FLinearColor(1.0f, 1.0f, 1.0f, 0.2f);
			};

			ConfigureBrush(S.Normal);
			S.Normal.TintColor = FLinearColor(0.0f, 0.0f, 0.0f, 0.2f);

			ConfigureBrush(S.Hovered);
			S.Hovered.TintColor = FLinearColor(1.0f, 1.0f, 1.0f, 0.15f);
			S.Hovered.OutlineSettings.Color = FLinearColor(1.0f, 1.0f, 1.0f, 0.4f);

			ConfigureBrush(S.Pressed);
			S.Pressed.TintColor = FLinearColor(1.0f, 1.0f, 1.0f, 0.25f);
			S.Pressed.OutlineSettings.Color = FLinearColor(1.0f, 1.0f, 1.0f, 0.6f);

			ConfigureBrush(S.Disabled);
			S.Disabled.TintColor = FLinearColor(0.0f, 0.0f, 0.0f, 0.1f);
			S.Disabled.OutlineSettings.Color = FLinearColor(1.0f, 1.0f, 1.0f, 0.05f);

			S.SetNormalPadding(FMargin(4.0f, 2.0f));
			S.SetPressedPadding(FMargin(4.0f, 2.0f));
			return S;
		}();
		return Style;
	}

	static const FSlateBrush& _ArrowDownBrush()
	{
		static FSlateBrush Brush = []() {
			FSlateBrush B;
			B.ImageSize = FVector2D(8.0f, 8.0f);
			B.TintColor = FLinearColor::Black;
			return B;
		}();
		return Brush;
	}

	static const FSlateBrush& _ArrowRightBrush()
	{
		static FSlateBrush Brush = []() {
			FSlateBrush B;
			B.ImageSize = FVector2D(8.0f, 8.0f);
			B.TintColor = FLinearColor::Black;
			return B;
		}();
		return Brush;
	}

	static const FSlateBrush& _BinBrush()
	{
		return *TurboTwinIcons::Action::Delete();
	}

	static const FSlateBrush* _PlusBrushPtr()
	{
		return TurboTwinIcons::Action::Create();
	}

	static const FSlateBrush& _PlusBrush()
	{
		return *_PlusBrushPtr();
	}

	static const FSlateBrush& _CopyBrush()
	{
		return *TurboTwinIcons::Action::Copy();
	}

	static const FSlateBrush* _AsteriskBrushPtr()
	{
		return TurboTwinIcons::Action::Search();
	}

	static const FSlateBrush& _AsteriskBrush()
	{
		return *_AsteriskBrushPtr();
	}

	static const FSlateBrush& _CheckBrush()
	{
		return *TurboTwinIcons::Action::Apply();
	}

	static const FSlateBrush& _CollapseBrush()
	{
		return *TurboTwinIcons::Action::Collapse();
	}

	static const FSlateBrush& _ExpandBrush()
	{
		return *TurboTwinIcons::Action::Expand();
	}

	static const FSlateBrush* _TimerBrushPtr()
	{
		return TurboTwinIcons::Action::Refresh();
	}

	static const FSlateBrush& _TimerBrush()
	{
		return *_TimerBrushPtr();
	}

	static const FSlateBrush& _FolderBrush()
	{
		static const FSlateBrush Brush = TurboTwinIcons::Sized(TurboTwinIcons::Content::TwinGroup(), FVector2D(24.0f, 24.0f));
		return Brush;
	}

	static const FSlateBrush& _FileBrush()
	{
		static const FSlateBrush Brush = TurboTwinIcons::Sized(TurboTwinIcons::Content::Model(), FVector2D(20.0f, 20.0f));
		return Brush;
	}

	static const FSlateBrush& _DropperBrush()
	{
		static FSlateBrush Brush = []() {
			FSlateBrush B;
			B.ImageSize = FVector2D(16.0f, 16.0f);
			B.TintColor = FLinearColor::White;
			return B;
		}();
		return Brush;
	}

	static const FSlateBrush& _WarningBrush()
	{
		static const FSlateBrush Brush = TurboTwinIcons::Sized(TurboTwinIcons::Status::Warning(), FVector2D(32.0f, 32.0f));
		return Brush;
	}

	static const FSlateBrush& _LockBrush()
	{
		static const FSlateBrush Brush = TurboTwinIcons::Sized(TurboTwinIcons::Status::ReadOnly(), FVector2D(32.0f, 32.0f));
		return Brush;
	}

	static const FSlateBrush& _UploadBrush()
	{
		return *TurboTwinIcons::Action::Upload();
	}

	static const FSlateBrush& _UndoBrush()
	{
		static const FSlateBrush Brush = TurboTwinIcons::Sized(TurboTwinIcons::Action::Undo(), FVector2D(32.0f, 32.0f));
		return Brush;
	}

	static const FSlateBrush& _PencilBrush()
	{
		return *TurboTwinIcons::Action::Edit();
	}

	static const FSlateBrush* _SaveBrushPtr()
	{
		return TurboTwinIcons::Action::Save();
	}

	static const FSlateBrush& _SaveBrush()
	{
		return *_SaveBrushPtr();
	}

	static const FSlateBrush& _ErrorBrush()
	{
		return *TurboTwinIcons::Status::Error();
	}

	static const FSlateBrush& _DashboardBrush()
	{
		static const FSlateBrush Brush = TurboTwinIcons::Sized(TurboTwinIcons::View::Dashboard(), FVector2D(32.0f, 32.0f));
		return Brush;
	}

	/** Drag handle brush - grip icon for drag operations */
	static const FSlateBrush& _DragHandleBrush()
	{
		static const FSlateBrush Brush = TurboTwinIcons::Sized(TurboTwinIcons::Action::DragHandle(), FVector2D(12.0f, 12.0f));
		return Brush;
	}

	static const FComboBoxStyle& _ComboBoxStyle()
	{
		static FComboBoxStyle Style = []() {
            FComboBoxStyle S = FAppStyle::Get().GetWidgetStyle<FComboBoxStyle>("ComboBox");
            FButtonStyle ButtonStyle = FAppStyle::Get().GetWidgetStyle<FButtonStyle>("Button");
            ButtonStyle.SetNormalPadding(FMargin(4.f, 0.f));
			ButtonStyle.SetPressedPadding(FMargin(4.f, 0.f));
            S.ComboButtonStyle.SetButtonStyle(ButtonStyle);
			S.ComboButtonStyle.SetContentPadding(FMargin(0.f));
			return S;
			}();
		return Style;
	}

	static const FTableRowStyle& _ComboBoxItemStyle()
	{
		static FTableRowStyle Style = []() {
			FTableRowStyle S = FAppStyle::Get().GetWidgetStyle<FTableRowStyle>("TableView.Row");

			// Set text colors for the rows
			S.SetTextColor(FLinearColor::White);
			S.SetSelectedTextColor(FLinearColor::White);

			return S;
			}();
		return Style;
	}
};
