// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SLeafWidget.h"
#include "System/TurboTwinVisualLoadQueueSubsystem.h"

/**
 * @brief Top-of-screen load bar: one segment per asset being loaded.
 *
 * Segments fill independently (several loads run at once), in the queue's
 * order, coloured like each twin's download box. Hover shows a one-line
 * tooltip (name + stage). Painted directly, polling
 * UTurboTwinVisualLoadQueueSubsystem::GetLoadEntries at 10 Hz. The subsystem
 * adds it to the game viewport while anything is loading and removes it once
 * everything has settled and the fade has run.
 */
class STurboTwinLoadBar : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(STurboTwinLoadBar) {}
		SLATE_ARGUMENT(TWeakObjectPtr<UTurboTwinVisualLoadQueueSubsystem>, Queue)
	SLATE_END_ARGS()

	/** Default hold after the last asset settled (longer when a load failed), then how long it fades. */
	static constexpr double HoldSeconds = 3.0;
	static constexpr double FadeSeconds = 0.8;

	void Construct(const FArguments& InArgs) { Queue = InArgs._Queue; }

	/** FPlatformTime::Seconds() when everything settled; 0 while loading. Fades after @p InHold. */
	void SetSettledSince(double InSeconds, double InHold = HoldSeconds) { SettledSince = InSeconds; Hold = InHold; }

	virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseLeave(const FPointerEvent& MouseEvent) override;
	virtual bool ComputeVolatility() const override { return true; } // progress + pulse change every frame

private:
	// Layout, in slate units. Class-scoped on purpose: unity builds merge .cpp
	// files, so file-scope names like Width would shadow neighbours' locals.
	// Panel = bar row + status row; the tooltip hangs below it.
	static constexpr float MaxWidth = 780.f;    // narrower when the viewport leaves less room
	static constexpr float RestOpacity = 0.3f;  // 70% transparent at rest; full strength on hover
	static constexpr float PadX = 10.f;
	static constexpr float PadTop = 8.f;
	static constexpr float BarH = 20.f;
	static constexpr float Gap = 2.f;
	static constexpr float MinSegW = 5.f;
	static constexpr float TwinBarTop = PadTop + BarH + 3.f; // thin twins-ready bar right under the segments
	static constexpr float TwinBarH = 3.f;
	static constexpr float MetaTop = TwinBarTop + TwinBarH + 5.f;
	static constexpr float PanelH = MetaTop + 15.f + 6.f;
	static constexpr float TipGap = 6.f;
	static constexpr float TipH = 22.f;
	static constexpr double RefreshSeconds = 0.1;
	// Status-row stages on the left: icon, label, next item. The 14 px icon
	// fits the 15 px status row, so PanelH is unchanged.
	static constexpr float StageIcon = 14.f;
	static constexpr float StageLabelGap = 8.f;
	static constexpr float StageItemGap = 22.f;

	/** Where a status-row stage (Level, Surfaces, Twins) stands. */
	enum class EStageState : uint8 { Done, Running, Pending };

	/** sRGB bytes -> linear, evaluated at call time (FColor's table isn't safe in static init). */
	static FLinearColor Srgb(uint8 R, uint8 G, uint8 B);
	static FString ShortStage(const FTurboTwinLoadEntry& E);

	void Refresh() const;

	TWeakObjectPtr<UTurboTwinVisualLoadQueueSubsystem> Queue;
	mutable TArray<FTurboTwinLoadEntry> Entries;
	mutable TArray<FSlateRect> SegmentRects; // local space, parallel to Entries
	mutable bool bGateOpen = true;
	mutable int32 TwinsReady = 0;
	mutable int32 TwinsTotal = 0;
	mutable bool bLevelOpened = false;     // UTurboTwinSubsystem::DidOpenStartupMap
	mutable bool bHasSurfaceStage = false; // the world has a surface subsystem
	mutable int32 SurfacesSettled = 0;
	mutable int32 SurfacesTotal = 0;
	mutable double LastRefresh = 0.0;
	TOptional<FVector2f> HoverLocal;
	double SettledSince = 0.0;
	double Hold = HoldSeconds;
	mutable float Opacity = RestOpacity;
	mutable double LastPaintTime = 0.0;
};
