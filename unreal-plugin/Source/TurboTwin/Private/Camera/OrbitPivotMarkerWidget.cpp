// Copyright 2026 Arvikasoft.

#include "Camera/OrbitPivotMarkerWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Image.h"
#include "Styling/SlateBrush.h"

TSharedRef<SWidget> UOrbitPivotMarkerWidget::RebuildWidget()
{
	if (!DotImage)
	{
		DotImage = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("DotImage"));

		// RoundedBox + HalfHeightRadius gives a filled circle without needing a texture;
		// the black outline mirrors the twin-icon CenterDisk style (DefaultIconWidget.cpp)
		// so the marker reads as a deliberate UI element on terrain instead of a blob.
		FSlateBrush DotBrush;
		DotBrush.DrawAs = ESlateBrushDrawType::RoundedBox;
		DotBrush.ImageSize = FVector2D(8.0f, 8.0f);
		DotBrush.TintColor = FSlateColor(FLinearColor(0.3f, 0.3f, 0.3f, 1.0f));
		DotBrush.OutlineSettings.RoundingType = ESlateBrushRoundingType::HalfHeightRadius;
		DotBrush.OutlineSettings.Color = FSlateColor(FLinearColor(0.0f, 0.0f, 0.0f, 1.0f));
		DotBrush.OutlineSettings.Width = 1.0f;

		DotImage->SetBrush(DotBrush);
		DotImage->SetVisibility(ESlateVisibility::HitTestInvisible);

		WidgetTree->RootWidget = DotImage;
	}
	return Super::RebuildWidget();
}
