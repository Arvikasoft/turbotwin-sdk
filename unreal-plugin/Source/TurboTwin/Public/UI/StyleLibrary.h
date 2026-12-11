// Copyright 2026 Arvikasoft.
// Converted from: /TurboTwin/FunctionLibraries/BPFL_StyleLibrary

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Styling/SlateTypes.h"
#include "Fonts/SlateFontInfo.h"
#include "StyleLibrary.generated.h"

/**
 * Function library for retrieving TurboTwin UI styles.
 * All styles are hardcoded to match the original Blueprint function library.
 * Converted from: /TurboTwin/FunctionLibraries/BPFL_StyleLibrary
 */
UCLASS()
class TURBOTWIN_API UStyleLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	//~ Main Menu Button Styles

	/** Get Main Menu Begin Button Style - left-side rounded button */
	UFUNCTION(BlueprintPure, Category = "TurboTwin|Style|MainMenu")
	static FButtonStyle GetMainMenuBeginButtonStyle(bool bIsSelected);

	/** Get Main Menu Mid Button Style - no rounded corners */
	UFUNCTION(BlueprintPure, Category = "TurboTwin|Style|MainMenu")
	static FButtonStyle GetMainMenuMidButtonStyle(bool bIsSelected);

	/** Get Main Menu End Button Style - right-side rounded button */
	UFUNCTION(BlueprintPure, Category = "TurboTwin|Style|MainMenu")
	static FButtonStyle GetMainMenuEndButtonStyle(bool bIsSelected);

	//~ Log Panel Styles

	/** Get Log Button Style for expand/collapse */
	UFUNCTION(BlueprintPure, Category = "TurboTwin|Style|Log")
	static FButtonStyle GetLogButtonStyle(bool bIsExpanded);

	/** Get Log Filter Button Style */
	UFUNCTION(BlueprintPure, Category = "TurboTwin|Style|Log")
	static FButtonStyle GetLogFilterButtonStyle(bool bIsActive);

	/**
	 * Get Log Message Color based on log type.
	 * TODO: Change input type to ELogMessageType when converted from Blueprint.
	 * Values: 0=Default (white), 1=Success (green), 2=Warning (yellow), 3=Error (red)
	 */
	UFUNCTION(BlueprintPure, Category = "TurboTwin|Style|Log")
	static FLinearColor GetLogMessageColor(int32 InLogType);

	//~ Connection/Status Indicator Colors

	/** Get Connection Status Indicator Color (red/green) */
	UFUNCTION(BlueprintPure, Category = "TurboTwin|Style|Status")
	static FLinearColor GetConnectionStatusIndicatorColor(bool bIsConnected);

	/** Get Sync Status Indicator Color */
	UFUNCTION(BlueprintPure, Category = "TurboTwin|Style|Status")
	static FLinearColor GetSyncStatusIndicatorColor(bool bIsSynced);

	/** Get Fetch Status Indicator Color */
	UFUNCTION(BlueprintPure, Category = "TurboTwin|Style|Status")
	static FLinearColor GetFetchStatusIndicatorColor(bool bIsConnected);

	//~ Input Styles

	/** Get Editable Textbox Style */
	UFUNCTION(BlueprintPure, Category = "TurboTwin|Style|Input")
	static FEditableTextBoxStyle GetEditableTextboxStyle(bool bIsEditorMode);

	/** Get Combobox Style with all related styles */
	UFUNCTION(BlueprintPure, Category = "TurboTwin|Style|Input")
	static void GetComboboxStyle(
		FComboBoxStyle& OutStyle,
		FTableRowStyle& OutItemStyle,
		FScrollBarStyle& OutScrollBarStyle,
		FSlateFontInfo& OutFont,
		FSlateColor& OutForegroundColor);

	//~ General Button Styles

	/** Get generic Button Style */
	UFUNCTION(BlueprintPure, Category = "TurboTwin|Style|Buttons")
	static FButtonStyle GetButtonStyle();

	/** Get Tab Button Style */
	UFUNCTION(BlueprintPure, Category = "TurboTwin|Style|Buttons")
	static FButtonStyle GetTabButtonStyle(bool bIsSelected);

	/** Get Toggle Button Style */
	UFUNCTION(BlueprintPure, Category = "TurboTwin|Style|Buttons")
	static FButtonStyle GetToggleButtonStyle(bool bIsToggled);

	//~ Twin Item Button Styles

	/** Get Twin Item Button Main Style */
	UFUNCTION(BlueprintPure, Category = "TurboTwin|Style|TwinItem")
	static FButtonStyle GetTwinItemButtonMainStyle(bool bIsActive);

	/** Get Twin Item Button Edit Style */
	UFUNCTION(BlueprintPure, Category = "TurboTwin|Style|TwinItem")
	static FButtonStyle GetTwinItemButtonEditStyle();

	/** Get Twin Item Button Delete Style */
	UFUNCTION(BlueprintPure, Category = "TurboTwin|Style|TwinItem")
	static FButtonStyle GetTwinItemButtonDeleteStyle();

	/** Get Twin Group Item Style */
	UFUNCTION(BlueprintPure, Category = "TurboTwin|Style|TwinItem")
	static FButtonStyle GetTwinGroupItemStyle(bool bIsActive);

	//~ Dialog/Tab Colors

	/** Get Tab Area Background Color */
	UFUNCTION(BlueprintPure, Category = "TurboTwin|Style|Colors")
	static FLinearColor GetTabAreaBackgroundColor();

	/** Get Tab Widget Border Color */
	UFUNCTION(BlueprintPure, Category = "TurboTwin|Style|Colors")
	static FLinearColor GetTabWidgetBorderColor();

	/** Get Inner Dialog Border Color */
	UFUNCTION(BlueprintPure, Category = "TurboTwin|Style|Colors")
	static FLinearColor GetInnerDialogBorderColor();

	/** Get Inner Dialog Background Color */
	UFUNCTION(BlueprintPure, Category = "TurboTwin|Style|Colors")
	static FLinearColor GetInnerDialogBackgroundColor();

	//~ Font Styles

	/** Get Editor Mode Label Font */
	UFUNCTION(BlueprintPure, Category = "TurboTwin|Style|Fonts")
	static FSlateFontInfo GetEditorModeLabelFont(bool bIsLight);

private:
	/** Get the diagonal gradient texture used for most button backgrounds */
	static UTexture2D* GetDiagonalGradientTexture();

	/** Get the linear title gradient texture used for tab and filter buttons */
	static UTexture2D* GetLinearTitleTexture();

	/** Helper to create a brush with texture (for Normal/Hovered states) */
	static FSlateBrush CreateTexturedBrush(
		const FLinearColor& TintColor,
		const FVector4& CornerRadii,
		const FLinearColor& OutlineColor,
		float OutlineWidth,
		bool bUseBrushTransparency,
		UTexture2D* Texture = nullptr,
		const FVector2D& ImageSize = FVector2D(64.0f, 64.0f));

	/** Helper to create a brush without texture (for Pressed/Disabled states) */
	static FSlateBrush CreateSolidBrush(
		const FLinearColor& TintColor,
		const FVector4& CornerRadii,
		const FLinearColor& OutlineColor = FLinearColor::Transparent,
		float OutlineWidth = 0.0f,
		const FVector2D& ImageSize = FVector2D(32.0f, 32.0f));

	/** Helper to create a button style with standard configuration */
	static FButtonStyle CreateButtonStyle(
		const FSlateBrush& Normal,
		const FSlateBrush& Hovered,
		const FSlateBrush& Pressed,
		const FSlateBrush& Disabled = FSlateBrush());
};
