// Copyright 2026 Arvikasoft.
// Converted from: /TurboTwin/Blueprints/UI/Widgets/Shared/JSON/WBP_JsonViewer

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "JsonViewerWidget.generated.h"

class UBorder;
class UOverlay;
class UScaleBox;
class UTextBlock;
class UScrollBox;
class URichTextBlock;
class UMultiLineEditableTextBox;

/**
 * Widget for viewing JSON data with syntax highlighting.
 * Features:
 * - Rich text display with JSON syntax highlighting (uses DT_JsonSyntax data table)
 * - Multi-line editable text overlay for copy/select functionality
 * - 2D scrolling (horizontal + vertical)
 * - Placeholder text when empty
 *
 * Converted from: /TurboTwin/Blueprints/UI/Widgets/Shared/JSON/WBP_JsonViewer
 */
UCLASS(BlueprintType, Blueprintable)
class TURBOTWIN_API UJsonViewerWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UJsonViewerWidget(const FObjectInitializer& ObjectInitializer);

	/**
	 * Sets the JSON text to display.
	 * Formats the text with syntax highlighting and updates visibility of placeholder.
	 * @param Text The raw JSON string to display
	 */
	UFUNCTION(BlueprintCallable, Category = "JsonViewer")
	void SetText(const FString& Text);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;

private:
	//~ Pre-loaded assets
	UPROPERTY()
	TObjectPtr<UDataTable> JsonSyntaxTable;

	UPROPERTY()
	TObjectPtr<UObject> ConsolasFontObject;

	void BuildWidgetTree();
	void ConfigureScrollBoxStyle(UScrollBox* ScrollBox, bool bHorizontal);

	// Widget references (names match blueprint widget tree)
	UPROPERTY()
	TObjectPtr<UBorder> Border_5;

	UPROPERTY()
	TObjectPtr<UOverlay> Overlay_0;

	UPROPERTY()
	TObjectPtr<UScaleBox> ScaleBox_0;

	UPROPERTY()
	TObjectPtr<UTextBlock> Placeholder_Json_Area;

	UPROPERTY()
	TObjectPtr<UScrollBox> ScrollBox_0;

	UPROPERTY()
	TObjectPtr<UScrollBox> ScrollBox_99;

	UPROPERTY()
	TObjectPtr<UOverlay> Overlay_2;

	UPROPERTY()
	TObjectPtr<URichTextBlock> JsonRichText;

	UPROPERTY()
	TObjectPtr<UMultiLineEditableTextBox> JSONText;

	bool bWidgetTreeBuilt = false;
};
