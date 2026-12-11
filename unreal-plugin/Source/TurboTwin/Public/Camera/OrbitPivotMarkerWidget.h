// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "OrbitPivotMarkerWidget.generated.h"

class UImage;

/**
 * @brief Minimal screen-space marker shown at the FreeOrbit pivot.
 *
 * A single small filled circle with a black outline, drawn via a RoundedBox
 * brush (no texture needed). Rendered by a UWidgetComponent set to
 * EWidgetSpace::Screen — the same mechanism twin icons use — so the dot keeps
 * a true constant pixel size at any orbit zoom (UMaterialBillboardComponent's
 * bSizeIsInScreenSpace mode still depends on world-distance projection math
 * and visibly grows when the camera is kilometres out, so we don't use it).
 *
 * No interaction; HitTestInvisible. Built programmatically — no .uasset needed.
 */
UCLASS()
class TURBOTWIN_API UOrbitPivotMarkerWidget : public UUserWidget
{
	GENERATED_BODY()

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;

private:
	UPROPERTY()
	TObjectPtr<UImage> DotImage;
};
