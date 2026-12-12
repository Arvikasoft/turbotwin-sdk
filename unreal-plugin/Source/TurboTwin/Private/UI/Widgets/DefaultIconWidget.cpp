// Copyright 2026 Arvikasoft.

#include "UI/Widgets/DefaultIconWidget.h"
#include "UI/Helpers/ModelColor.h"
#include "UI/Helpers/HexagonMaskTexture.h"
#include "System/ModelThumbnailResolver.h"
#include "System/ThumbnailSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "UI/Widgets/TooltipWidget.h"
#include "TurboTwinToolsFrameworkSubsystem.h"
#include "TwinActor.h"
#include "Components/TwinVisualModelComponent.h"
#include "Helpers/STDBHelperUtilities.h"
#include "STDBFunctionLibrary.h"
#include "Components/Button.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/Border.h"
#include "Components/BorderSlot.h"
#include "Components/ButtonSlot.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Components/SizeBox.h"
#include "Blueprint/WidgetTree.h"
#include "Engine/DataTable.h"
#include "Engine/Texture2D.h"
#include "Kismet/KismetStringLibrary.h"
#include "ProjectSettings/TurboTwinSettings.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Styling/SlateBrush.h"

// Process-global "hide labels" flag. Re-seeded from persisted state on each
// cluster-manager Initialize (statics survive PIE teardown).
bool UDefaultIconWidget::bGlobalLabelsSuppressed = false;

void UDefaultIconWidget::RefreshLabelVisibility()
{
	Invalidate(EInvalidateWidgetReason::Paint);
}

UDefaultIconWidget::UDefaultIconWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	static ConstructorHelpers::FObjectFinder<UTexture2D> LinearSharpFinder(TEXT("/TurboTwin/Textures/T_GradientLinearSharp.T_GradientLinearSharp"));
	GradientLinearSharpTexture = LinearSharpFinder.Object;

	static ConstructorHelpers::FObjectFinder<UTexture2D> DiagonalWhiteFinder(TEXT("/TurboTwin/Textures/T_GradientDiagonalWhite.T_GradientDiagonalWhite"));
	GradientDiagonalWhiteTexture = DiagonalWhiteFinder.Object;

	static ConstructorHelpers::FObjectFinder<UDataTable> FileTreeChangeFinder(TEXT("/TurboTwin/DataTables/DT_FileTreeChange.DT_FileTreeChange"));
	FileTreeChangeDataTable = FileTreeChangeFinder.Object;

	InitializeBrushDefaults();
}

void UDefaultIconWidget::InitializeBrushDefaults()
{
	// Brushes use the textures stored in UPROPERTY members (pre-loaded in constructor)
	// FSlateBrush only holds weak references, so we must keep strong refs to prevent GC

	// Not Selected Brush (from JSON defaultValue)
	NotSelectedBrush.DrawAs = ESlateBrushDrawType::RoundedBox;
	NotSelectedBrush.TintColor = FSlateColor(FLinearColor::White);
	NotSelectedBrush.ImageSize = FVector2D(24.0f, 24.0f);
	if (GradientLinearSharpTexture)
	{
		NotSelectedBrush.SetResourceObject(GradientLinearSharpTexture);
	}
	NotSelectedBrush.OutlineSettings.CornerRadii = FVector4(0.0f, 0.0f, 0.0f, 0.0f);
	NotSelectedBrush.OutlineSettings.RoundingType = ESlateBrushRoundingType::HalfHeightRadius;
	NotSelectedBrush.OutlineSettings.Color = FSlateColor(FLinearColor(0.0f, 0.0f, 0.0f, 1.0f));
	NotSelectedBrush.OutlineSettings.Width = 1.0f;

	// Selected Brush (from JSON defaultValue)
	SelectedBrush.DrawAs = ESlateBrushDrawType::RoundedBox;
	SelectedBrush.TintColor = FSlateColor(FLinearColor::White);
	SelectedBrush.ImageSize = FVector2D(24.0f, 24.0f);
	if (GradientDiagonalWhiteTexture)
	{
		SelectedBrush.SetResourceObject(GradientDiagonalWhiteTexture);
	}
	SelectedBrush.OutlineSettings.CornerRadii = FVector4(0.0f, 0.0f, 0.0f, 0.0f);
	SelectedBrush.OutlineSettings.RoundingType = ESlateBrushRoundingType::HalfHeightRadius;
	SelectedBrush.OutlineSettings.Color = FSlateColor(FLinearColor(0.0f, 0.0f, 0.0f, 1.0f));
	SelectedBrush.OutlineSettings.Width = 1.0f;

	// Default row visual (IconColor magenta placeholder from JSON)
	RowVisual.IconColor = FSlateColor(FLinearColor(1.0f, 0.0f, 1.0f, 1.0f));
}

TSharedRef<SWidget> UDefaultIconWidget::RebuildWidget()
{
	if (!bWidgetTreeBuilt)
	{
		BuildWidgetTree();
		bWidgetTreeBuilt = true;
	}

	return Super::RebuildWidget();
}

void UDefaultIconWidget::BuildWidgetTree()
{
	// Use the textures stored as UPROPERTY members (loaded in InitializeBrushDefaults)
	// This prevents GC from collecting them while the widget is alive

	// Create root Icon_Button
	Icon_Button = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("Icon_Button"));
	Icon_Button->SetVisibility(ESlateVisibility::Visible);
	WidgetTree->RootWidget = Icon_Button;

	// Configure button style
	ConfigureButtonStyle();

	// Store reference in parent class
	IconButton = Icon_Button;

	// Create Overlay_0
	Overlay_0 = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("Overlay_0"));
	Overlay_0->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	Icon_Button->AddChild(Overlay_0);
	if (UButtonSlot* OverlaySlot = Cast<UButtonSlot>(Overlay_0->Slot))
	{
		OverlaySlot->SetPadding(FMargin(0.0f));
		OverlaySlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		OverlaySlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
	}

	// Create Ring (Border)
	Ring = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Ring"));
	Ring->SetVisibility(ESlateVisibility::Collapsed);

	// Configure Ring brush
	FSlateBrush RingBrush;
	RingBrush.DrawAs = ESlateBrushDrawType::RoundedBox;
	RingBrush.ImageSize = FVector2D(32.0f, 32.0f);
	RingBrush.TintColor = FSlateColor(FLinearColor::White);
	if (GradientLinearSharpTexture)
	{
		RingBrush.SetResourceObject(GradientLinearSharpTexture);
	}
	RingBrush.OutlineSettings.RoundingType = ESlateBrushRoundingType::HalfHeightRadius;
	RingBrush.OutlineSettings.CornerRadii = FVector4(0.0f, 0.0f, 0.0f, 0.0f);
	Ring->SetBrush(RingBrush);
	Ring->SetBrushColor(FLinearColor::White);
	Ring->SetRenderTransform(FWidgetTransform(FVector2D(0.0f), FVector2D(0.5f, 0.5f), FVector2D(0.0f), 0.0f));

	Overlay_0->AddChild(Ring);
	if (UOverlaySlot* RingSlot = Cast<UOverlaySlot>(Ring->Slot))
	{
		RingSlot->SetPadding(FMargin(0.0f));
		RingSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		RingSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
	}

	// Create Image_129 inside Ring
	// This is a transparent placeholder that determines the Ring's content size
	Image_129 = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("Image_129"));
	Image_129->SetVisibility(ESlateVisibility::Visible);
	Image_129->SetColorAndOpacity(FLinearColor(1.0f, 1.0f, 1.0f, 0.0f)); // Transparent

	FSlateBrush Image129Brush;
	Image129Brush.DrawAs = ESlateBrushDrawType::Image;
	Image129Brush.ImageSize = FVector2D(32.0f, 32.0f);
	Image_129->SetBrush(Image129Brush);
	Image_129->SetDesiredSizeOverride(FVector2D(32.0f, 32.0f)); // Match Ring brush size for proper sizing

	Ring->AddChild(Image_129);
	if (UBorderSlot* Image129Slot = Cast<UBorderSlot>(Image_129->Slot))
	{
		Image129Slot->SetPadding(FMargin(0.0f));
		Image129Slot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		Image129Slot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
	}

	// Create CenterDisk_Highlighted (Image)
	CenterDisk_Highlighted = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("CenterDisk_Highlighted"));
	CenterDisk_Highlighted->SetVisibility(ESlateVisibility::Visible);
	CenterDisk_Highlighted->SetColorAndOpacity(FLinearColor(1.0f, 1.0f, 1.0f, 0.0f)); // Initially transparent
	CenterDisk_Highlighted->SetRenderOpacity(0.0f); // Initially hidden

	FSlateBrush HighlightedBrush;
	HighlightedBrush.DrawAs = ESlateBrushDrawType::RoundedBox;
	HighlightedBrush.ImageSize = FVector2D(24.0f, 24.0f);
	HighlightedBrush.TintColor = FSlateColor(FLinearColor::White);
	if (GradientDiagonalWhiteTexture)
	{
		HighlightedBrush.SetResourceObject(GradientDiagonalWhiteTexture);
	}
	HighlightedBrush.OutlineSettings.RoundingType = ESlateBrushRoundingType::HalfHeightRadius;
	HighlightedBrush.OutlineSettings.CornerRadii = FVector4(0.0f, 0.0f, 0.0f, 0.0f);
	CenterDisk_Highlighted->SetBrush(HighlightedBrush);
	CenterDisk_Highlighted->SetDesiredSizeOverride(FVector2D(24.0f, 24.0f)); // 32 - 4 padding each side

	Overlay_0->AddChild(CenterDisk_Highlighted);
	if (UOverlaySlot* HighlightedSlot = Cast<UOverlaySlot>(CenterDisk_Highlighted->Slot))
	{
		HighlightedSlot->SetPadding(FMargin(4.0f));
		HighlightedSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		HighlightedSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
	}

	// Create CenterDisk (Image)
	CenterDisk = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("CenterDisk"));
	CenterDisk->SetVisibility(ESlateVisibility::Visible);
	CenterDisk->SetColorAndOpacity(FLinearColor(0.250006f, 1.0f, 0.0f, 1.0f)); // Green color

	FSlateBrush CenterBrush;
	CenterBrush.DrawAs = ESlateBrushDrawType::RoundedBox;
	CenterBrush.ImageSize = FVector2D(24.0f, 24.0f);
	CenterBrush.TintColor = FSlateColor(FLinearColor::White);
	if (GradientLinearSharpTexture)
	{
		CenterBrush.SetResourceObject(GradientLinearSharpTexture);
	}
	CenterBrush.OutlineSettings.RoundingType = ESlateBrushRoundingType::HalfHeightRadius;
	CenterBrush.OutlineSettings.Color = FSlateColor(FLinearColor(0.0f, 0.0f, 0.0f, 1.0f)); // Black outline
	CenterBrush.OutlineSettings.Width = 1.0f; // Outline width from JSON
	CenterDisk->SetBrush(CenterBrush);
	CenterDisk->SetDesiredSizeOverride(FVector2D(24.0f, 24.0f)); // 32 - 4 padding each side

	Overlay_0->AddChild(CenterDisk);
	if (UOverlaySlot* CenterSlot = Cast<UOverlaySlot>(CenterDisk->Slot))
	{
		CenterSlot->SetPadding(FMargin(4.0f));
		CenterSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		CenterSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
	}

	// Cluster count badge — white bold text centered on the icon, initially collapsed
	ClusterCountText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("ClusterCountText"));
	ClusterCountText->SetText(FText::GetEmpty());
	ClusterCountText->SetColorAndOpacity(FSlateColor(FLinearColor::White));
	ClusterCountText->SetJustification(ETextJustify::Center);
	ClusterCountText->SetVisibility(ESlateVisibility::Collapsed);
	Overlay_0->AddChild(ClusterCountText);
	if (UOverlaySlot* BadgeSlot = Cast<UOverlaySlot>(ClusterCountText->Slot))
	{
		BadgeSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Center);
		BadgeSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
	}
	{
		FSlateFontInfo BadgeFont = ClusterCountText->GetFont();
		BadgeFont.Size = 8;
		BadgeFont.TypefaceFontName = FName(TEXT("Bold"));
		ClusterCountText->SetFont(BadgeFont);
	}
	ClusterCountText->SetShadowOffset(FVector2D(1.0f, 1.0f));
	ClusterCountText->SetShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.8f));

	// TwinId label — positioned above the icon using negative top padding
	// Pill background is painted in NativePaint to avoid DrawSize layout constraints
	// Shown at Mid/Close distance, hidden at Far and when cluster badge is visible
	TwinIdLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("TwinIdLabel"));
	TwinIdLabel->SetText(FText::GetEmpty());
	TwinIdLabel->SetVisibility(ESlateVisibility::Collapsed); // Always collapsed — rendered in NativePaint
	Overlay_0->AddChild(TwinIdLabel); // Parented for lifecycle management only
	{
		FSlateFontInfo LabelFont = TwinIdLabel->GetFont();
		LabelFont.Size = 8;
		LabelFont.TypefaceFontName = FName(TEXT("Regular"));
		TwinIdLabel->SetFont(LabelFont);
	}
    //if (UOverlaySlot* LabelSlot = Cast<UOverlaySlot>(TwinIdLabel->Slot))
    //{
    //    LabelSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Center);
    //    LabelSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Top);
    //    LabelSlot->SetPadding(FMargin(0.0f, -18.0f, 0.0f, 0.0f)); // Position above the icon
    //}

	// Load colors from project settings so icons look correct from spawn
	if (const UTurboTwinSettings* Settings = UTurboTwinSettings::Get())
	{
		FarColor = Settings->FarIconColor;
		MidColor = Settings->MidIconColor;
		CloseColor = Settings->CloseIconColor;
	}

	// Initialize with Far detail level colors so icons don't flash a wrong color on spawn
	ComputeStateColors(FarColor);

	// Apply Far-level appearance: only CenterDisk visible, no ring/label/highlight
	if (Ring) Ring->SetVisibility(ESlateVisibility::Collapsed);
	if (CenterDisk_Highlighted) CenterDisk_Highlighted->SetVisibility(ESlateVisibility::Collapsed);
	bLabelVisible = false;
	if (CenterDisk)
	{
		CenterDisk->SetColorAndOpacity(ColorizeWithDtmi(FarColor));
	}
	if (Ring)
	{
		Ring->SetBrushColor(FarColor);
	}

	// Skip when CurrentLocationMode is still the default Static: BuildWidgetTree
	// already constructed CenterDisk with a round brush, so re-applying would
	// just invalidate the widget for nothing. Non-Static means SetLocationMode
	// landed before Slate construction and needs to be honored now.
	if (CurrentLocationMode != ETTcLocationModeType::Static)
	{
		ApplyLocationModeVisuals();
	}

	// A fixed marker icon or the hollow pin set before Slate construction had no
	// CenterDisk to land on.
	if (bFixedMarkerIcon || bNoVisualAsset)
	{
		RefreshCenterDiskAppearance();
	}
}

void UDefaultIconWidget::ConfigureButtonStyle()
{
	if (!Icon_Button)
	{
		return;
	}

	// Use the texture stored as UPROPERTY member (loaded in InitializeBrushDefaults)

	// All states are transparent (alpha=0) with RoundedBox style
	const FLinearColor TransparentWhite(1.0f, 1.0f, 1.0f, 0.0f);
	const FLinearColor OutlineColor(0.0f, 0.0f, 0.0f, 1.0f);

	FButtonStyle Style;

	// Configure all button states
	auto ConfigureState = [&](FSlateBrush& Brush)
	{
		Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
		Brush.TintColor = FSlateColor(TransparentWhite);
		Brush.ImageSize = FVector2D(32.0f, 32.0f);
		if (GradientDiagonalWhiteTexture)
		{
			Brush.SetResourceObject(GradientDiagonalWhiteTexture);
		}
		Brush.OutlineSettings.CornerRadii = FVector4(0.0f, 0.0f, 0.0f, 0.0f);
		Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::HalfHeightRadius;
		Brush.OutlineSettings.Color = FSlateColor(FLinearColor::Transparent);
		Brush.OutlineSettings.bUseBrushTransparency = true;
	};

	ConfigureState(Style.Normal);
	ConfigureState(Style.Hovered);
	ConfigureState(Style.Pressed);
	ConfigureState(Style.Disabled);

	// Foreground colors
	Style.NormalForeground = FSlateColor(FLinearColor::Transparent);
	Style.HoveredForeground = FSlateColor(FLinearColor::Transparent);
	Style.PressedForeground = FSlateColor(FLinearColor::Transparent);
	Style.DisabledForeground = FSlateColor(FLinearColor::Transparent);

	Icon_Button->SetStyle(Style);
	Icon_Button->SetBackgroundColor(FLinearColor::Transparent);
	PRAGMA_DISABLE_DEPRECATION_WARNINGS
	Icon_Button->IsFocusable = false;
	PRAGMA_ENABLE_DEPRECATION_WARNINGS
}

int32 UDefaultIconWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
	const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
	int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	// The hollow pin goes under the label: the label pill may overlap the marker.
	if (ShowsHollowPin() && CenterDisk)
	{
		LayerId = PaintHollowPin(OutDrawElements, LayerId);
	}

	// Draw pill background + text for the TwinId label entirely in paint space,
	// bypassing the button's widget style tint chain that dims UMG text widgets.
	if (!bGlobalLabelsSuppressed && bLabelVisible && TwinIdLabel && !TwinIdLabel->GetText().IsEmpty())
	{
		const FSlateFontInfo Font = TwinIdLabel->GetFont();
		const TSharedRef<FSlateFontMeasure> FontMeasure =
			FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
		const FString LabelString = TwinIdLabel->GetText().ToString();
		const FVector2D TextSize = FontMeasure->Measure(LabelString, Font);

		const FVector2D PillPad(17.0, 7.0);
		const FVector2D PillSize = TextSize + PillPad * 2.0;
		const FVector2D LocalSize = AllottedGeometry.GetLocalSize();

		// Outline and position settings based on whether the selection ring is shown
		const bool bRingShown = Ring && Ring->GetVisibility() == ESlateVisibility::Visible;
		const float VerticalOffset = bRingShown ? -25.0f : -20.0f; // 5px extra when selected

		// Center horizontally, position above the icon
		const FVector2D PillPos(
			(LocalSize.X - PillSize.X) * 0.5,
			VerticalOffset - PillPad.Y
		);
		const FVector2D TextPos = PillPos + PillPad;

		// Get current base color to match the outline to the circle
		FLinearColor BaseColor;
		switch (CurrentDetailLevel)
		{
		case ETwinIconDetailLevel::Far:  BaseColor = FarColor; break;
		case ETwinIconDetailLevel::Mid:  BaseColor = MidColor; break;
		case ETwinIconDetailLevel::Close: BaseColor = CloseColor; break;
		default: BaseColor = CloseColor; break;
		}

		// Outline matches circle color and 2px when selected (ring shown),
		// otherwise white with 0.2 opacity and 1px (ring hidden).
		const FLinearColor OutlineColor = bRingShown 
			? ColorizeWithDtmi(BaseColor).CopyWithNewOpacity(1.0f)
			: FLinearColor(1.0f, 1.0f, 1.0f, 0.2f);
		const float OutlineWidth = bRingShown ? 2.0f : 1.0f;

		// Rounded pill brush (local to avoid state leakage between instances)
		FSlateBrush PillBrush;
		PillBrush.DrawAs = ESlateBrushDrawType::RoundedBox;
		PillBrush.TintColor = FSlateColor(FLinearColor::White);
		PillBrush.OutlineSettings.RoundingType = ESlateBrushRoundingType::HalfHeightRadius;
		PillBrush.OutlineSettings.Color = FSlateColor(OutlineColor.CopyWithNewOpacity(OutlineColor.A * LabelOpacity));
		PillBrush.OutlineSettings.Width = OutlineWidth;

		// Draw pill background
		FSlateDrawElement::MakeBox(
			OutDrawElements,
			LayerId,
			AllottedGeometry.ToPaintGeometry(PillSize, FSlateLayoutTransform(PillPos)),
			&PillBrush,
			ESlateDrawEffect::None,
			FLinearColor(0.0f, 0.0f, 0.0f, 0.7f * LabelOpacity)
		);

		// Draw text — matches circle color when selected (ring shown), otherwise white
		const FLinearColor DisplayTextColor = bRingShown ? OutlineColor : FLinearColor::White;

		FSlateDrawElement::MakeText(
			OutDrawElements,
			LayerId + 1,
			AllottedGeometry.ToPaintGeometry(TextSize, FSlateLayoutTransform(TextPos)),
			LabelString,
			Font,
			ESlateDrawEffect::None,
			DisplayTextColor.CopyWithNewOpacity(DisplayTextColor.A * LabelOpacity)
		);
	}

	return LayerId + 2;
}

int32 UDefaultIconWidget::PaintHollowPin(FSlateWindowElementList& OutDrawElements, int32 LayerId) const
{
	// Bevy's tt-noasset: a 2.5 px ring in the marker colour, a dark centre at 55 %
	// (scaled by the marker's own alpha, so a faint Far marker stays faint) and a
	// 2 px-radius dot. Drawn over CenterDisk's geometry in CenterDisk's colour, which
	// every hover/press/detail-level/DTMI path already keeps current.
	const FGeometry& Disk = CenterDisk->GetPaintSpaceGeometry();
	const FVector2D Size = Disk.GetLocalSize();
	const FLinearColor Colour = CenterDisk->GetColorAndOpacity();
	const FLinearColor Dark = FLinearColor(FColor(10, 14, 20)).CopyWithNewOpacity(0.55f * Colour.A);
	constexpr float Band = 2.5f;
	constexpr float DotSize = 4.0f;

	if (CurrentLocationMode == ETTcLocationModeType::Dynamic)
	{
		// Hexagon: the shared mask tinted dark, then its outline as a closed line.
		FSlateBrush Hex;
		Hex.DrawAs = ESlateBrushDrawType::Image;
		Hex.SetResourceObject(FHexagonMaskTexture::Get());
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId, Disk.ToPaintGeometry(), &Hex, ESlateDrawEffect::None, Dark);

		// Vertices inset straight down/in by half the band, not along the
		// edge normals: the difference is invisible at marker size.
		const float H = Band * 0.5f;
		const TArray<FVector2f> Outline = {
			FVector2f(0.25f * Size.X, H), FVector2f(0.75f * Size.X, H), FVector2f(Size.X - H, 0.5f * Size.Y),
			FVector2f(0.75f * Size.X, Size.Y - H), FVector2f(0.25f * Size.X, Size.Y - H), FVector2f(H, 0.5f * Size.Y),
			FVector2f(0.25f * Size.X, H)};
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 1, Disk.ToPaintGeometry(), Outline,
			ESlateDrawEffect::None, Colour, true, Band);
	}
	else
	{
		// Circle (and the None-mode shape, also a half-height rounded box): the dark
		// fill with the ring as its outline, one element.
		FSlateBrush RingBrush;
		RingBrush.DrawAs = ESlateBrushDrawType::RoundedBox;
		RingBrush.OutlineSettings.RoundingType = ESlateBrushRoundingType::HalfHeightRadius;
		RingBrush.OutlineSettings.Color = FSlateColor(Colour);
		RingBrush.OutlineSettings.Width = Band;
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId, Disk.ToPaintGeometry(), &RingBrush, ESlateDrawEffect::None, Dark);
	}

	FSlateBrush Dot;
	Dot.DrawAs = ESlateBrushDrawType::RoundedBox;
	Dot.OutlineSettings.RoundingType = ESlateBrushRoundingType::HalfHeightRadius;
	FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 1,
		Disk.ToPaintGeometry(FVector2D(DotSize), FSlateLayoutTransform((Size - FVector2D(DotSize)) * 0.5)),
		&Dot, ESlateDrawEffect::None, Colour);

	return LayerId + 2;
}

void UDefaultIconWidget::SetNoVisualAsset(bool bInNoVisualAsset)
{
	if (bNoVisualAsset == bInNoVisualAsset)
	{
		return;
	}
	bNoVisualAsset = bInNoVisualAsset;
	RefreshCenterDiskAppearance();
	Invalidate(EInvalidateWidgetReason::Paint);
}

void UDefaultIconWidget::NativePreConstruct()
{
	Super::NativePreConstruct();
}

void UDefaultIconWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// Bind all button events
	if (Icon_Button)
	{
		Icon_Button->OnClicked.AddDynamic(this, &UDefaultIconWidget::HandleIconButtonClicked);
		Icon_Button->OnHovered.AddDynamic(this, &UDefaultIconWidget::HandleIconButtonHovered);
		Icon_Button->OnUnhovered.AddDynamic(this, &UDefaultIconWidget::HandleIconButtonUnhovered);
		Icon_Button->OnPressed.AddDynamic(this, &UDefaultIconWidget::HandleIconButtonPressed);
		Icon_Button->OnReleased.AddDynamic(this, &UDefaultIconWidget::HandleIconButtonReleased);
	}

	// Bind to OnTwinNameFetched to set tooltip and label when twin name is available.
	// The tooltip handler composes "<name>\n<twin id>" — binding SetIconTooltipText
	// directly here is what used to clobber the two-line tooltip callers had set.
	OnTwinNameFetched.AddDynamic(this, &UDefaultIconWidget::HandleTwinNameForTooltip);
	OnTwinNameFetched.AddDynamic(this, &UDefaultIconWidget::HandleTwinNameFetched);

	// Immediately call with current TwinName to set initial tooltip
	// This replicates the BP's "Set Custom Tooltip(TwinName)" call right after binding
	HandleTwinNameForTooltip(TwinName);

	// Set the TwinId label text (shown at Mid/Close distance)
	if (TwinIdLabel)
	{
		TwinIdLabel->SetText(TwinName);
	}

	// Bind to OnSelectRequested to handle external selection requests
	// This replicates the BP's "Bind Event to On Select Requested" in Event Construct
	OnSelectRequested.AddDynamic(this, &UDefaultIconWidget::HandleOnSelectRequested);

	// Subscribe to global selection changes to keep IsSelected in sync
	if (ParentTwinActor)
	{
		if (UTurboTwinToolsFrameworkSubsystem* TwinToolsSubsystem = Cast<UTurboTwinToolsFrameworkSubsystem>(
			UToolsFrameworkSubsystem::GetForWorld(ParentTwinActor->GetWorld())))
		{
			SceneSelectionChangedHandle = TwinToolsSubsystem->OnSelectionModified.AddUObject(
				this, &UDefaultIconWidget::HandleSceneSelectionChanged);
		}
	}
}

void UDefaultIconWidget::NativeDestruct()
{
	// Unsubscribe from global selection changes
	if (ParentTwinActor && SceneSelectionChangedHandle.IsValid())
	{
		if (UTurboTwinToolsFrameworkSubsystem* TwinToolsSubsystem = Cast<UTurboTwinToolsFrameworkSubsystem>(
			UToolsFrameworkSubsystem::GetForWorld(ParentTwinActor->GetWorld())))
		{
			TwinToolsSubsystem->OnSelectionModified.Remove(SceneSelectionChangedHandle);
			SceneSelectionChangedHandle.Reset();
		}
	}

	// Unbind all button events
	if (Icon_Button)
	{
		Icon_Button->OnClicked.RemoveDynamic(this, &UDefaultIconWidget::HandleIconButtonClicked);
		Icon_Button->OnHovered.RemoveDynamic(this, &UDefaultIconWidget::HandleIconButtonHovered);
		Icon_Button->OnUnhovered.RemoveDynamic(this, &UDefaultIconWidget::HandleIconButtonUnhovered);
		Icon_Button->OnPressed.RemoveDynamic(this, &UDefaultIconWidget::HandleIconButtonPressed);
		Icon_Button->OnReleased.RemoveDynamic(this, &UDefaultIconWidget::HandleIconButtonReleased);
	}

	// Unbind OnTwinNameFetched
	OnTwinNameFetched.RemoveDynamic(this, &UDefaultIconWidget::HandleTwinNameForTooltip);
	OnTwinNameFetched.RemoveDynamic(this, &UDefaultIconWidget::HandleTwinNameFetched);

	// Unbind OnSelectRequested
	OnSelectRequested.RemoveDynamic(this, &UDefaultIconWidget::HandleOnSelectRequested);

	Super::NativeDestruct();
}

void UDefaultIconWidget::HandleIconButtonClicked()
{
	// If cluster representative, fire click delegate instead of normal selection
	if (bIsClusterRepresentative)
	{
		OnClusterRepresentativeClicked.ExecuteIfBound(RepresentativeClusterIndex);
		return;
	}

	// A marker that owns its selection (a globe project pin) takes the click itself.
	if (OnMarkerClicked)
	{
		OnMarkerClicked();
		return;
	}

	// Toggle IsSelected and apply visual change (from JSON event graph)
	IsSelected = !IsSelected;
	SetSelected(IsSelected);

	// Propagate click to the TwinInteractionTool via ButtonClicked
	// This notifies the tool so it can handle selection in the tools framework
	ButtonClicked(IsSelected);
}

void UDefaultIconWidget::HandleIconButtonHovered()
{
	// Compute highlight color from the current detail-level base color
	// (distance scaling changes FarColor/MidColor/CloseColor, so we derive from those)
	FLinearColor BaseColor;
	switch (CurrentDetailLevel)
	{
	case ETwinIconDetailLevel::Far:  BaseColor = FarColor; break;
	case ETwinIconDetailLevel::Mid:  BaseColor = MidColor; break;
	case ETwinIconDetailLevel::Close: BaseColor = CloseColor; break;
	default: BaseColor = CloseColor; break;
	}

	// Brighten the base color for hover (increase V in HSV).
	// When a DTMI tint is active, brighten the DTMI hue instead of the
	// detail-level base so the hover stays in the model's color family.
	const FLinearColor DiskHoverBase = bHasDtmiColor ? DtmiBgColor : BaseColor;
	FLinearColor DiskHSV = DiskHoverBase.LinearRGBToHSV();
	FLinearColor DiskHoverColor = FLinearColor::MakeFromHSV8(
		static_cast<uint8>(DiskHSV.R * 255.0f / 360.0f),
		static_cast<uint8>(FMath::Max(DiskHSV.G * 0.5f, 0.0f) * 255.0f),  // desaturate slightly
		255  // full brightness
	);
	DiskHoverColor.A = 1.0f;

	// Ring's hover effect keeps tracking the detail-level base color (unchanged).
	FLinearColor RingHSV = BaseColor.LinearRGBToHSV();
	FLinearColor RingHoverColor = FLinearColor::MakeFromHSV8(
		static_cast<uint8>(RingHSV.R * 255.0f / 360.0f),
		static_cast<uint8>(FMath::Max(RingHSV.G * 0.5f, 0.0f) * 255.0f),
		255
	);
	RingHoverColor.A = 1.0f;

	if (CenterDisk)
	{
		CenterDisk->SetColorAndOpacity(DiskHoverColor);
	}
	if (Ring)
	{
		Ring->SetBrushColor(RingHoverColor);
	}

	// Show tooltip on cluster representative hover
	if (bIsClusterRepresentative)
	{
		FText ClusterTooltip = FText::Format(
			NSLOCTEXT("DefaultIcon", "ClusterTooltip", "{0} twins \u2014 click to expand"),
			FText::AsNumber(ClusterMemberCount));
		SetIconTooltipText(ClusterTooltip);
		OnClusterRepresentativeHovered.ExecuteIfBound(RepresentativeClusterIndex);
	}
	else
	{
		// Show hero properties in the tooltip when hovering a regular twin icon
		TArray<TPair<FString, FString>> HeroProps = BuildHeroProperties();
		if (HeroProps.Num() > 0)
		{
			if (!Tooltip)
			{
				Tooltip = CreateWidget<UTooltipWidget>(this, UTooltipWidget::StaticClass());
			}
			if (Tooltip)
			{
				Tooltip->SetTableContent(HeroProps);
				SetToolTip(Tooltip);
			}
		}
	}

	// Fire spiderfy member hover callback
	if (OnSpiderfyMemberHovered) { OnSpiderfyMemberHovered(); }

	// Keep a shown thumbnail untinted through the hover color change (no-op otherwise).
	RefreshCenterDiskAppearance();
	// Note: hover ENLARGE is no longer pushed from here. The cluster manager polls
	// cursor-over-marker every frame (FindTwinUnderCursor) so the size self-corrects
	// even when this Slate hover event is missed on a fast mouse move.
}

void UDefaultIconWidget::HandleIconButtonUnhovered()
{
	// Revert to the current detail-level base color
	FLinearColor BaseColor;
	switch (CurrentDetailLevel)
	{
	case ETwinIconDetailLevel::Far:  BaseColor = FarColor; break;
	case ETwinIconDetailLevel::Mid:  BaseColor = MidColor; break;
	case ETwinIconDetailLevel::Close: BaseColor = CloseColor; break;
	default: BaseColor = CloseColor; break;
	}

	if (IsSelected)
	{
		// Selected: ring reverts to base, CenterDisk stays bright (selection indicator)
		if (Ring)
		{
			Ring->SetBrushColor(BaseColor);
		}
	}
	else
	{
		// Not selected: revert both to base color (CenterDisk picks up DTMI tint)
		if (CenterDisk)
		{
			CenterDisk->SetColorAndOpacity(ColorizeWithDtmi(BaseColor));
		}
		if (Ring)
		{
			Ring->SetBrushColor(BaseColor);
		}
	}

	// Forward unhover to cluster manager when acting as representative
	if (bIsClusterRepresentative)
	{
		// Restore tooltip to twin name + id
		HandleTwinNameForTooltip(TwinName);
		OnClusterRepresentativeUnhovered.ExecuteIfBound();
	}
	else
	{
		// Restore tooltip to twin name + id after hero-properties hover
		HandleTwinNameForTooltip(TwinName);
	}

	// Fire spiderfy member unhover callback
	if (OnSpiderfyMemberUnhovered) { OnSpiderfyMemberUnhovered(); }

	// Unhover reverts CenterDisk to the DTMI-tinted color; re-assert the thumbnail
	// (white, untinted) if one should be showing (no-op otherwise).
	RefreshCenterDiskAppearance();
	// Note: hover RESTORE is no longer pushed from here — the manager's per-frame
	// cursor poll shrinks the marker back the moment the cursor leaves its bounds.
}

void UDefaultIconWidget::HandleIconButtonPressed()
{
	// Set CenterDisk_Highlighted and CenterDisk color to pressed (from JSON event graph)
	if (CenterDisk_Highlighted)
	{
		CenterDisk_Highlighted->SetColorAndOpacity(ColorizeWithDtmi(TwinStateColorPressed));
	}
	if (CenterDisk)
	{
		CenterDisk->SetColorAndOpacity(ColorizeWithDtmi(TwinStateColorPressed));
	}

	// Keep a thumbnail untinted through the press color change (no-op for dots).
	RefreshCenterDiskAppearance();
}

void UDefaultIconWidget::HandleIconButtonReleased()
{
	// Set CenterDisk_Highlighted and CenterDisk color to highlighted (from JSON event graph)
	if (CenterDisk_Highlighted)
	{
		CenterDisk_Highlighted->SetColorAndOpacity(ColorizeWithDtmi(TwinStateColorHighlighted));
	}
	if (CenterDisk)
	{
		CenterDisk->SetColorAndOpacity(ColorizeWithDtmi(TwinStateColorHighlighted));
	}

	// Keep a thumbnail untinted through the release color change (no-op for dots).
	RefreshCenterDiskAppearance();
}

void UDefaultIconWidget::HandleOnSelectRequested(bool bInSelected)
{
	// From JSON: "Handle On Select Requested" custom event calls SetSelected
	SetSelected(bInSelected);
}

void UDefaultIconWidget::HandleTwinNameFetched(FText NewName)
{
	if (TwinIdLabel)
	{
		TwinIdLabel->SetText(NewName);
	}
}

void UDefaultIconWidget::SetSelected(bool bInSelected)
{
	// From JSON "Set Selected" function:
	// 1. Set IsSelected
	// 2. Set CenterDisk brush to SelectedBrush or NotSelectedBrush
	// 3. Show/hide CenterDisk_Highlighted (animation replaced with opacity)
	IsSelected = bInSelected;

	if (CenterDisk)
	{
		CenterDisk->SetBrush(IsSelected ? SelectedBrush : NotSelectedBrush);
	}

	// Update Ring visibility based on selection and detail level
	if (Ring)
	{
		const bool bShowRing = IsSelected && (CurrentDetailLevel != ETwinIconDetailLevel::Far);
		Ring->SetVisibility(bShowRing ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}

	// Simulate animation with opacity (Forward = show, Reverse = hide)
	// Agent highlight takes precedence — don't override it when deselecting
	if (CenterDisk_Highlighted && !bAgentHighlightActive)
	{
		CenterDisk_Highlighted->SetColorAndOpacity(ColorizeWithDtmi(SelectedColor));
		CenterDisk_Highlighted->SetRenderOpacity(IsSelected ? 1.0f : 0.0f);
	}

	// SetSelected just re-set the CenterDisk brush to Selected/NotSelectedBrush;
	// re-assert the thumbnail if one should be showing (no-op otherwise).
	RefreshCenterDiskAppearance();
}

void UDefaultIconWidget::InitStyle(EFileTreeChange FileState)
{
	// Get data table
	UDataTable* DataTable = LoadObject<UDataTable>(nullptr, TEXT("/TurboTwin/DataTables/DT_FileTreeChange.DT_FileTreeChange"));
	if (!DataTable)
	{
		// Fallback: Use default row visual
		ApplyRowVisual(RowVisual);
		return;
	}

	// Convert enum to row name
	FName RowName = FFileTreeChangeVisualRow::GetRowNameFromChangeEnum(FileState);

	// Get row from data table
	static const FString ContextString(TEXT("UDefaultIconWidget::InitStyle"));
	FFileTreeChangeVisualRow* FoundRow = DataTable->FindRow<FFileTreeChangeVisualRow>(RowName, ContextString);

	if (FoundRow)
	{
		RowVisual = *FoundRow;
		ApplyRowVisual(RowVisual);
	}
	else
	{
		// Row not found, try to get default row
		FFileTreeChangeVisualRow* DefaultRow = DataTable->FindRow<FFileTreeChangeVisualRow>(FName(TEXT("Default")), ContextString);
		if (DefaultRow)
		{
			RowVisual = *DefaultRow;
			ApplyRowVisual(RowVisual);
		}
	}
}

void UDefaultIconWidget::ComputeStateColors(const FLinearColor& IconColor)
{
	// From JSON InitStyle logic:
	// 1. TwinStateColorHighlighted = IconColor (full brightness)
	// 2. TwinStateColorNotHighlighted = HSV with V=0.5 (darker)
	// 3. TwinStateColorPressed = HSV with V=0.3 (even darker)

	TwinStateColorHighlighted = IconColor;

	// Convert to HSV to create darker variants
	FLinearColor HSV = IconColor.LinearRGBToHSV();
	float H = HSV.R;
	float S = HSV.G;

	// NotHighlighted: same H and S, V=0.5, A=1.0
	TwinStateColorNotHighlighted = FLinearColor::MakeFromHSV8(
		static_cast<uint8>(H * 255.0f / 360.0f),
		static_cast<uint8>(S * 255.0f),
		static_cast<uint8>(0.5f * 255.0f)
	);
	TwinStateColorNotHighlighted.A = 1.0f;

	// Pressed: same H and S, V=0.3, A=1.0
	TwinStateColorPressed = FLinearColor::MakeFromHSV8(
		static_cast<uint8>(H * 255.0f / 360.0f),
		static_cast<uint8>(S * 255.0f),
		static_cast<uint8>(0.3f * 255.0f)
	);
	TwinStateColorPressed.A = 1.0f;
}

void UDefaultIconWidget::ApplyRowVisual(const FFileTreeChangeVisualRow& Visual)
{
	// From JSON InitStyle logic:
	// 1. Compute the three state colors from IconColor
	// 2. Set Ring brush color to NotHighlighted (darker)
	// 3. Set CenterDisk color to NotHighlighted (darker)
	// 4. Set TwinStateColorHighlighted for hover effects

	FLinearColor IconColor = Visual.IconColor.GetSpecifiedColor();
	ComputeStateColors(IconColor);

	// Set Ring brush color to the darker variant
	if (Ring)
	{
		Ring->SetBrushColor(TwinStateColorNotHighlighted);
	}

	// Set CenterDisk color to the darker variant (initial state)
	if (CenterDisk)
	{
		CenterDisk->SetColorAndOpacity(TwinStateColorNotHighlighted);
	}
}

void UDefaultIconWidget::HandleTwinNameForTooltip(FText NewName)
{
	// Owning twin id: TwinRef when set, else the parent twin actor.
	FString OwnTwinId = TwinRef.TwinId;
	if (OwnTwinId.IsEmpty())
	{
		if (const ATwinActor* Twin = Cast<ATwinActor>(ParentTwinActor))
		{
			OwnTwinId = Twin->GetTwinId();
		}
	}

	if (!OwnTwinId.IsEmpty() && !NewName.ToString().Equals(OwnTwinId))
	{
		SetIconTooltipText(FText::FromString(FString::Printf(TEXT("%s\n%s"), *NewName.ToString(), *OwnTwinId)));
	}
	else
	{
		SetIconTooltipText(NewName);
	}
}

void UDefaultIconWidget::SetIconTooltipText(FText CustomTooltipText)
{
	// Create tooltip widget if needed
	if (!Tooltip)
	{
		Tooltip = CreateWidget<UTooltipWidget>(this, UTooltipWidget::StaticClass());
	}

	if (Tooltip)
	{
		Tooltip->SetDisplayText(CustomTooltipText);
		SetToolTip(Tooltip);
	}
}

TArray<TPair<FString, FString>> UDefaultIconWidget::BuildHeroProperties() const
{
	TArray<TPair<FString, FString>> Result;

	// Get TwinId from ParentTwinActor — SetupIconWidget sets ParentTwinActor
	// but does NOT call SetTwinRef, so TwinRef is always empty.
	ATwinActor* TwinActor = Cast<ATwinActor>(ParentTwinActor);
	if (!TwinActor)
	{
		return Result;
	}

	FString ActorTwinId = TwinActor->GetTwinId();
	if (ActorTwinId.IsEmpty())
	{
		return Result;
	}

	// Resolve Dtmi: prefer actor's ModelDtmi, fall back to Spacetime cache lookup
	FString Dtmi = TwinActor->GetModelId();
	if (Dtmi.IsEmpty())
	{
		Dtmi = USTDBFunctionLibrary::GetTwinDtmi(ActorTwinId);
	}
	if (Dtmi.IsEmpty() || Dtmi == TEXT("Model not found!"))
	{
		return Result;
	}

	// Fetch all primitive property values for this twin.
	FSTDBTypeHolder ValuesHolder;
	USTDBFunctionLibrary::GetTwinPrimitiveProperties(ActorTwinId, Dtmi, ValuesHolder);

	// Flatten typed arrays into a name->string map.
	TMap<FString, FString> PropertyValues;
	for (const auto& P : ValuesHolder.StringTypes)  { PropertyValues.Add(P.Name, P.Data.Value); }
	for (const auto& P : ValuesHolder.BoolTypes)    { PropertyValues.Add(P.Name, P.Data.Value ? TEXT("true") : TEXT("false")); }
	for (const auto& P : ValuesHolder.DoubleTypes)  { PropertyValues.Add(P.Name, FString::Printf(TEXT("%.6g"), P.Data.Value)); }
	for (const auto& P : ValuesHolder.FloatTypes)   { PropertyValues.Add(P.Name, FString::Printf(TEXT("%.6g"), P.Data.Value)); }
	for (const auto& P : ValuesHolder.IntegerTypes) { PropertyValues.Add(P.Name, FString::FromInt(P.Data.Value)); }
	for (const auto& P : ValuesHolder.LongTypes)    { PropertyValues.Add(P.Name, FString::Printf(TEXT("%lld"), P.Data.Value)); }

	// Identify T1 hero property names from array values.
	TArray<FString> HeroNames;
	for (const auto& P : ValuesHolder.ArrayTypes)
	{
		if (P.Name == TEXT("T1_Hero_properties")
			&& P.Data.Tag == ETTcArrayValueTag::String
			&& P.Data.MessageData.IsType<TArray<FString>>())
		{
			HeroNames = P.Data.MessageData.Get<TArray<FString>>();
			break;
		}
	}

	const TArray<FString> DisplayNameCandidates = USTDBFunctionLibrary::GetDisplayNamePropertyCandidates();
	for (const FString& Name : HeroNames)
	{
		const FString* Val = PropertyValues.Find(Name);
		FString DisplayValue = Val ? *Val : TEXT("\u2014");
		if (DisplayNameCandidates.Contains(Name))
		{
			Result.Emplace(TEXT("Name"), DisplayValue);
		}
		else
		{
			Result.Emplace(Name, DisplayValue);
		}
	}

	return Result;
}

void UDefaultIconWidget::SetDisabledVisual(bool bDisabled)
{
	bIsDisabledVisual = bDisabled;

	if (bDisabled)
	{
		// Grey out: use a desaturated dark grey for Ring and CenterDisk
		const FLinearColor GreyColor(0.3f, 0.3f, 0.3f, 0.6f);
		if (Ring) Ring->SetBrushColor(GreyColor);
		if (CenterDisk) CenterDisk->SetColorAndOpacity(GreyColor);
		if (CenterDisk_Highlighted) CenterDisk_Highlighted->SetRenderOpacity(0.0f);

		// Disable the button so it can't be clicked/hovered
		if (Icon_Button) Icon_Button->SetIsEnabled(false);
	}
	else
	{
		// Restore: re-enable button, reapply the original NotHighlighted colors
		if (Icon_Button) Icon_Button->SetIsEnabled(true);
		if (Ring) Ring->SetBrushColor(TwinStateColorNotHighlighted);
		if (CenterDisk) CenterDisk->SetColorAndOpacity(TwinStateColorNotHighlighted);
	}
}

void UDefaultIconWidget::SetDetailLevel(ETwinIconDetailLevel NewLevel)
{
	if (CurrentDetailLevel == NewLevel) return;
	CurrentDetailLevel = NewLevel;

	switch (NewLevel)
	{
	case ETwinIconDetailLevel::Far:
		// Small dot: only CenterDisk visible, no label
		if (Ring) Ring->SetVisibility(ESlateVisibility::Collapsed);
		if (CenterDisk_Highlighted) CenterDisk_Highlighted->SetVisibility(ESlateVisibility::Collapsed);
		if (CenterDisk) CenterDisk->SetVisibility(ESlateVisibility::Visible);
		bLabelVisible = false;
		// Selection rings stay visible even at Far distance
		for (UImage* RingImg : SelectionRingImages) { if (RingImg) RingImg->SetVisibility(ESlateVisibility::SelfHitTestInvisible); }
		ComputeStateColors(FarColor);
		if (CenterDisk) CenterDisk->SetColorAndOpacity(ColorizeWithDtmi(SelectionRingImages.Num() > 0 ? FarColor.CopyWithNewOpacity(1.0f) : FarColor));
		if (Ring) Ring->SetBrushColor(ColorizeWithDtmi(FarColor));
		break;

	case ETwinIconDetailLevel::Mid:
		// Medium: show ring (if selected) + center disk + label pill, no highlight
		if (Ring) Ring->SetVisibility(IsSelected ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
		if (CenterDisk_Highlighted) CenterDisk_Highlighted->SetVisibility(ESlateVisibility::Collapsed);
		if (CenterDisk) CenterDisk->SetVisibility(ESlateVisibility::Visible);
		bLabelVisible = true;
		if (TwinIdLabel)
		{
			FSlateFontInfo Font = TwinIdLabel->GetFont();
			Font.Size = 8;
			TwinIdLabel->SetFont(Font);
		}
		for (UImage* RingImg : SelectionRingImages) { if (RingImg) RingImg->SetVisibility(ESlateVisibility::SelfHitTestInvisible); }
		if (Tooltip) SetToolTip(Tooltip);
		ComputeStateColors(MidColor);
		if (CenterDisk) CenterDisk->SetColorAndOpacity(ColorizeWithDtmi(SelectionRingImages.Num() > 0 ? MidColor.CopyWithNewOpacity(1.0f) : MidColor));
		if (Ring) Ring->SetBrushColor(ColorizeWithDtmi(MidColor));
		break;

	case ETwinIconDetailLevel::Close:
		// Full widget: all elements visible + larger label
		if (Ring) Ring->SetVisibility(IsSelected ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
		if (CenterDisk_Highlighted) CenterDisk_Highlighted->SetVisibility(ESlateVisibility::Visible);
		if (CenterDisk) CenterDisk->SetVisibility(ESlateVisibility::Visible);
		bLabelVisible = true;
		if (TwinIdLabel)
		{
			FSlateFontInfo Font = TwinIdLabel->GetFont();
			Font.Size = 10;
			TwinIdLabel->SetFont(Font);
		}
		for (UImage* RingImg : SelectionRingImages) { if (RingImg) RingImg->SetVisibility(ESlateVisibility::SelfHitTestInvisible); }
		if (Tooltip) SetToolTip(Tooltip);
		ComputeStateColors(CloseColor);
		if (CenterDisk) CenterDisk->SetColorAndOpacity(ColorizeWithDtmi(CloseColor));
		if (Ring) Ring->SetBrushColor(ColorizeWithDtmi(CloseColor));
		break;
	}

	// Retry resolution as the camera moves (covers model_asset_binding/asset
	// subscriptions arriving after spawn), then assert the thumbnail-vs-dot
	// CenterDisk for the new level. Both are no-ops when this marker has no thumbnail.
	EnsureThumbnailRequested();
	RefreshCenterDiskAppearance();
}

void UDefaultIconWidget::ForceDetailLevel(ETwinIconDetailLevel NewLevel)
{
	// Reset to force SetDetailLevel to re-apply even if already at this level
	CurrentDetailLevel = (NewLevel == ETwinIconDetailLevel::Far) ? ETwinIconDetailLevel::Close : ETwinIconDetailLevel::Far;
	SetDetailLevel(NewLevel);
}

void UDefaultIconWidget::SetDetailLevelColors(const FLinearColor& InFarColor, const FLinearColor& InMidColor, const FLinearColor& InCloseColor)
{
	FarColor = InFarColor;
	MidColor = InMidColor;
	CloseColor = InCloseColor;
}

void UDefaultIconWidget::SetSelectedColor(const FLinearColor& InSelectedColor)
{
	SelectedColor = InSelectedColor;
	// Update the CenterDisk_Highlighted color if currently selected
	if (CenterDisk_Highlighted && IsSelected)
	{
		CenterDisk_Highlighted->SetColorAndOpacity(SelectedColor);
	}
}

void UDefaultIconWidget::SetDtmi(const FString& Dtmi)
{
	if (Dtmi.IsEmpty())
	{
		bHasDtmiColor = false;
		ThumbnailDtmi.Reset();
		RequestedThumbnailUrl.Reset();
		ThumbnailTexture = nullptr;
	}
	else
	{
		// Match the webclient's dark-mode palette (the graph view is dark-themed
		// by default and Unreal viewports usually have dark backgrounds too).
		const FModelColor ModelColor = FModelColor::Generate(Dtmi, FModelColor::ResolveParentDtmi(Dtmi), /*bDark*/ true);
		const bool bColorChanged = bHasDtmiColor && !DtmiBgColor.Equals(ModelColor.Bg);
		DtmiBgColor = ModelColor.Bg;
		bHasDtmiColor = true;

		if (Dtmi != ThumbnailDtmi || bColorChanged)
		{
			// New model, or the model set moved its rank hue: drop the thumbnail
			// (its ring is baked in the old colour) and request it again.
			ThumbnailDtmi = Dtmi;
			RequestedThumbnailUrl.Reset();
			ThumbnailTexture = nullptr;
		}
	}

	// Re-apply the current detail level so the new tint takes effect immediately
	// (covers the case where the widget was already constructed with FarColor).
	if (bWidgetTreeBuilt)
	{
		ForceDetailLevel(CurrentDetailLevel);
	}

	// Kick off async thumbnail resolution + fetch. Prefetch only — display is
	// gated to Mid/Close inside RefreshCenterDiskAppearance.
	EnsureThumbnailRequested();
}

void UDefaultIconWidget::RefreshModelColor()
{
	if (!ThumbnailDtmi.IsEmpty())
	{
		SetDtmi(ThumbnailDtmi);
	}
}

FLinearColor UDefaultIconWidget::ColorizeWithDtmi(const FLinearColor& BaseColor) const
{
	if (!bHasDtmiColor)
	{
		return BaseColor;
	}
	// Keep the alpha so distance fade (FarColor.A = 0.15, MidColor.A = 0.5,
	// CloseColor.A = 1.0) still controls visibility.
	return FLinearColor(DtmiBgColor.R, DtmiBgColor.G, DtmiBgColor.B, BaseColor.A);
}

// ── Model thumbnail (webclient parity) ──────────────────────────────────────

namespace
{
	/** Map the twin's location mode to the marker silhouette (matches the
	    webclient: Static = circle, Dynamic = hexagon, None = diamond). */
	EThumbnailShape ShapeFromLocationMode(ETTcLocationModeType Mode)
	{
		switch (Mode)
		{
		case ETTcLocationModeType::Dynamic: return EThumbnailShape::Hexagon;
		case ETTcLocationModeType::None:    return EThumbnailShape::Diamond;
		case ETTcLocationModeType::Static:
		default:                            return EThumbnailShape::Circle;
		}
	}
}

bool UDefaultIconWidget::ShouldShowThumbnail() const
{
	// Show the shaped thumbnail at every distance for individual twins. Cluster
	// representatives keep the colored shape + count badge instead, and expand to
	// individual thumbnails when the cluster is opened.
	return ThumbnailTexture != nullptr && !bIsClusterRepresentative;
}

FSlateBrush UDefaultIconWidget::MakeThumbnailBrush() const
{
	// The texture is already clipped to the silhouette with the model ring baked
	// in, so draw it as a plain image — no rounded-box, outline, or rotation.
	FSlateBrush Brush;
	Brush.DrawAs = ESlateBrushDrawType::Image;
	Brush.ImageSize = FVector2D(24.0f, 24.0f);
	Brush.TintColor = FSlateColor(FLinearColor::White);
	Brush.SetResourceObject(ThumbnailTexture);
	return Brush;
}

void UDefaultIconWidget::RefreshCenterDiskAppearance()
{
	if (!CenterDisk)
	{
		return;
	}

	// The hollow pin is painted in NativePaint over the CenterDisk, which stays laid
	// out (its geometry and colour drive the paint) but draws nothing itself.
	CenterDisk->SetRenderOpacity(ShowsHollowPin() ? 0.0f : 1.0f);

	if (ShouldShowThumbnail())
	{
		// Upright rounded-square thumbnail, untinted, full opacity. Exact
		// per-shape (circle/hex/diamond) clipping is deferred.
		CenterDisk->SetRenderTransformAngle(0.0f);
		CenterDisk->SetBrush(MakeThumbnailBrush());
		CenterDisk->SetColorAndOpacity(FLinearColor::White);
		bThumbnailApplied = true;
	}
	else if (bThumbnailApplied)
	{
		// A thumbnail was applied but should no longer show (became a cluster
		// representative, zoomed back to Far, or the model changed): restore the
		// normal shape brush + location-mode rotation AND the detail-level color.
		// The color must be restored here, not left to the caller — SetClusterBadge
		// calls this without setting any color, and the leftover thumbnail WHITE
		// made freshly-formed cluster badges render grey until the next hover.
		bThumbnailApplied = false;
		const bool bIsDiamond = (CurrentLocationMode == ETTcLocationModeType::None);
		CenterDisk->SetRenderTransformAngle(bIsDiamond ? 45.0f : 0.0f);
		CenterDisk->SetBrush(IsSelected ? SelectedBrush : NotSelectedBrush);

		FLinearColor BaseColor;
		switch (CurrentDetailLevel)
		{
		case ETwinIconDetailLevel::Far:  BaseColor = FarColor; break;
		case ETwinIconDetailLevel::Mid:  BaseColor = MidColor; break;
		case ETwinIconDetailLevel::Close: BaseColor = CloseColor; break;
		default:                         BaseColor = CloseColor; break;
		}
		// Match SetDetailLevel: multiplayer selection rings force full opacity.
		if (SelectionRingImages.Num() > 0)
		{
			BaseColor = BaseColor.CopyWithNewOpacity(1.0f);
		}
		CenterDisk->SetColorAndOpacity(ColorizeWithDtmi(BaseColor));
	}
	// else: no thumbnail involved — leave the caller's appearance untouched (no-op).
}

UTurboTwinThumbnailSubsystem* UDefaultIconWidget::GetThumbnailSubsystem() const
{
	if (const UWorld* World = GetWorld())
	{
		if (UGameInstance* GameInstance = World->GetGameInstance())
		{
			return GameInstance->GetSubsystem<UTurboTwinThumbnailSubsystem>();
		}
	}
	return nullptr;
}

int64 UDefaultIconWidget::GetResolvedVisualAssetId() const
{
	if (const AActor* TwinActor = ParentTwinActor)
	{
		if (const UTwinVisualModelComponent* VisualModelComp = TwinActor->FindComponentByClass<UTwinVisualModelComponent>())
		{
			return VisualModelComp->GetResolvedAssetModuleAssetId();
		}
	}
	return -1;
}

void UDefaultIconWidget::SetMarkerIcon(UTexture2D* InIcon)
{
	bFixedMarkerIcon = (InIcon != nullptr);
	ThumbnailTexture = InIcon;
	RefreshCenterDiskAppearance();
}

void UDefaultIconWidget::RefreshThumbnail()
{
	EnsureThumbnailRequested();
}

void UDefaultIconWidget::EnsureThumbnailRequested()
{
	if (ThumbnailTexture != nullptr)
	{
		return; // already decoded
	}

	// ASSET-FIRST. The thumbnail is a property of the asset, and the twin's
	// visual model has already resolved which asset that is through the full
	// twin-binding -> model-binding ladder. Re-deriving it from the DTMI (below)
	// only ever sees MODEL-level bindings, so on its own it silently skips every
	// per-twin-bound twin — which is most of them on a USD-imported project.
	FString Url = FModelThumbnailResolver::ResolveThumbnailUrlForAsset(GetResolvedVisualAssetId());

	// Model-level fallback: twins with no asset-module visual (marker-only twins,
	// disk-sourced meshes) still get their model's thumbnail if one is bound.
	if (Url.IsEmpty() && !ThumbnailDtmi.IsEmpty())
	{
		Url = FModelThumbnailResolver::ResolveThumbnailUrl(ThumbnailDtmi);
	}

	if (Url.IsEmpty())
	{
		// Not resolvable yet (the visual model or the asset subscription hasn't
		// landed) or there is genuinely no thumbnail. Retried from
		// RefreshThumbnail and on the next detail-level change.
		return;
	}

	const EThumbnailShape Shape = ShapeFromLocationMode(CurrentLocationMode);
	if (Url == RequestedThumbnailUrl && Shape == RequestedThumbnailShape)
	{
		return; // this (URL, shape) is already requested/failed
	}

	UTurboTwinThumbnailSubsystem* Thumbs = GetThumbnailSubsystem();
	if (!Thumbs)
	{
		return;
	}

	RequestedThumbnailUrl = Url;
	RequestedThumbnailShape = Shape;
	const FLinearColor RingColor = bHasDtmiColor ? DtmiBgColor : FLinearColor::Gray;
	Thumbs->RequestThumbnail(Url, Shape, RingColor,
		FOnThumbnailReady::CreateUObject(this, &UDefaultIconWidget::HandleThumbnailReady, Url, Shape));
}

void UDefaultIconWidget::HandleThumbnailReady(bool bSuccess, UTexture2D* Texture, FString Url, EThumbnailShape Shape)
{
	if (Url != RequestedThumbnailUrl || Shape != RequestedThumbnailShape)
	{
		return; // stale — the model (DTMI) or shape changed since this was requested
	}
	if (!bSuccess || !Texture)
	{
		return; // keep the colored-shape fallback
	}
	ThumbnailTexture = Texture;
	RefreshCenterDiskAppearance();
}

void UDefaultIconWidget::SetLocationMode(ETTcLocationModeType InLocationMode)
{
	if (InLocationMode == CurrentLocationMode) return;
	CurrentLocationMode = InLocationMode;

	// The silhouette changed — any cached thumbnail was clipped to the old shape.
	// Drop it and re-resolve for the new shape (EnsureThumbnailRequested below).
	ThumbnailTexture = nullptr;
	RequestedThumbnailUrl.Reset();

	UTexture2D* HexMask = (InLocationMode == ETTcLocationModeType::Dynamic)
		? FHexagonMaskTexture::Get() : nullptr;

	auto BuildBrush = [HexMask](UTexture2D* RoundTexture)
	{
		FSlateBrush Brush;
		Brush.ImageSize = FVector2D(24.0f, 24.0f);
		Brush.TintColor = FSlateColor(FLinearColor::White);

		if (HexMask)
		{
			Brush.DrawAs = ESlateBrushDrawType::Image;
			Brush.SetResourceObject(HexMask);
		}
		else
		{
			Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
			Brush.SetResourceObject(RoundTexture);
			Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::HalfHeightRadius;
			Brush.OutlineSettings.Color = FSlateColor(FLinearColor(0.0f, 0.0f, 0.0f, 1.0f));
			Brush.OutlineSettings.Width = 1.0f;
		}
		return Brush;
	};

	NotSelectedBrush = BuildBrush(GradientLinearSharpTexture);
	SelectedBrush = BuildBrush(GradientDiagonalWhiteTexture);

	ApplyLocationModeVisuals();

	// Re-request the thumbnail clipped to the new silhouette.
	EnsureThumbnailRequested();
}

void UDefaultIconWidget::ApplyLocationModeVisuals()
{
	if (!CenterDisk) return;
	const bool bIsDiamond = (CurrentLocationMode == ETTcLocationModeType::None);
	CenterDisk->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
	CenterDisk->SetRenderTransformAngle(bIsDiamond ? 45.0f : 0.0f);
	CenterDisk->SetBrush(IsSelected ? SelectedBrush : NotSelectedBrush);

	// Re-assert the thumbnail brush if one should be showing (no-op otherwise).
	RefreshCenterDiskAppearance();
}

void UDefaultIconWidget::SetClusterBadge(int32 Count, int32 ClusterIndex)
{
	if (Count > 1)
	{
		bIsClusterRepresentative = true;
		ClusterMemberCount = Count;
		RepresentativeClusterIndex = ClusterIndex;
		// Hide TwinId label pill when showing cluster badge
		bLabelVisible = false;
		if (ClusterCountText)
		{
			ClusterCountText->SetText(FText::AsNumber(Count));
			ClusterCountText->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		}
	}
	else
	{
		bIsClusterRepresentative = false;
		ClusterMemberCount = 0;
		RepresentativeClusterIndex = INDEX_NONE;
		if (ClusterCountText)
		{
			ClusterCountText->SetVisibility(ESlateVisibility::Collapsed);
		}
		// Restore TwinId label pill visibility based on current detail level
		bLabelVisible = (CurrentDetailLevel != ETwinIconDetailLevel::Far);
		// Restore tooltip to twin name + id (may have been "X twins — click to expand")
		HandleTwinNameForTooltip(TwinName);
	}

	// Becoming / leaving cluster-representative toggles whether the thumbnail or
	// the colored shape + count badge is shown.
	RefreshCenterDiskAppearance();
}

void UDefaultIconWidget::SetAgentHighlight(bool bEnable, const FLinearColor& Color, float PulseAlpha)
{
	bAgentHighlightActive = bEnable;

	if (!CenterDisk_Highlighted) return;

	if (bEnable)
	{
		CenterDisk_Highlighted->SetColorAndOpacity(Color);
		CenterDisk_Highlighted->SetRenderOpacity(PulseAlpha);
	}
	else
	{
		// Restore based on selection state
		if (IsSelected)
		{
			CenterDisk_Highlighted->SetColorAndOpacity(SelectedColor);
			CenterDisk_Highlighted->SetRenderOpacity(1.0f);
		}
		else
		{
			CenterDisk_Highlighted->SetRenderOpacity(0.0f);
		}
	}
}

void UDefaultIconWidget::SetSelectionBorders(const TArray<FSelectionRingInfo>& Rings)
{
	if (!Overlay_0 || !bWidgetTreeBuilt) return;

	// Sort: local player first, then remotes
	TArray<FSelectionRingInfo> Sorted = Rings;
	Sorted.Sort([](const FSelectionRingInfo& A, const FSelectionRingInfo& B)
	{
		if (A.bIsLocalPlayer != B.bIsLocalPlayer) return A.bIsLocalPlayer;
		return false;
	});

	// Resize ring image pool
	while (SelectionRingImages.Num() > Sorted.Num())
	{
		UImage* Img = SelectionRingImages.Pop();
		Overlay_0->RemoveChild(Img);
	}
	while (SelectionRingImages.Num() < Sorted.Num())
	{
		UImage* Img = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
		SelectionRingImages.Add(Img);
		// Insert at index 0 so rings render behind all other content
		Overlay_0->InsertChildAt(0, Img);
	}

	// Configure each ring
	for (int32 i = 0; i < Sorted.Num(); ++i)
	{
		UImage* Img = SelectionRingImages[i];
		const FSelectionRingInfo& RingInfo = Sorted[i];

		// Get current base color to match the ring to the circle
		FLinearColor BaseColor;
		switch (CurrentDetailLevel)
		{
		case ETwinIconDetailLevel::Far:  BaseColor = FarColor; break;
		case ETwinIconDetailLevel::Mid:  BaseColor = MidColor; break;
		case ETwinIconDetailLevel::Close: BaseColor = CloseColor; break;
		default: BaseColor = CloseColor; break;
		}
		const FLinearColor BorderColor = ColorizeWithDtmi(BaseColor).CopyWithNewOpacity(1.0f);

		FSlateBrush RingBrush;
		RingBrush.DrawAs = ESlateBrushDrawType::RoundedBox;
		RingBrush.TintColor = FSlateColor(FLinearColor(0.0f, 0.0f, 0.0f, 0.0f)); // transparent fill
		RingBrush.ImageSize = FVector2D(32.0f, 32.0f);
		RingBrush.OutlineSettings.Color = FSlateColor(BorderColor);
		RingBrush.OutlineSettings.Width = RingInfo.bIsLocalPlayer ? 2.5f : 1.5f;
		RingBrush.OutlineSettings.RoundingType = ESlateBrushRoundingType::HalfHeightRadius;
		Img->SetBrush(RingBrush);
		Img->SetColorAndOpacity(FLinearColor::White);

		// Negative padding: local ring at -1, each subsequent -2px more
		float Pad = -1.0f - (i * 2.0f);
		if (UOverlaySlot* RingSlot = Cast<UOverlaySlot>(Img->Slot))
		{
			RingSlot->SetPadding(FMargin(Pad));
			RingSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
			RingSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
		}

		// Selection rings are always visible (including at Far distance)
		Img->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		Img->SetRenderOpacity(Overlay_0->GetRenderOpacity());
	}

	// Selection color no longer overrides label text (it stays white with a colored outline)
	LabelTextColor = FLinearColor::White;

	// When selected, make the icon fully opaque regardless of distance
	if (Sorted.Num() > 0 && CenterDisk)
	{
		FLinearColor BaseColor;
		switch (CurrentDetailLevel)
		{
		case ETwinIconDetailLevel::Far:  BaseColor = FarColor; break;
		case ETwinIconDetailLevel::Mid:  BaseColor = MidColor; break;
		case ETwinIconDetailLevel::Close: BaseColor = CloseColor; break;
		default: BaseColor = CloseColor; break;
		}
		CenterDisk->SetColorAndOpacity(ColorizeWithDtmi(BaseColor.CopyWithNewOpacity(1.0f)));
	}

	// The opacity boost above tints the CenterDisk; re-whiten it for a thumbnail
	// (no-op for colored dots, which keep the boosted color).
	RefreshCenterDiskAppearance();
}

void UDefaultIconWidget::ClearSelectionBorders()
{
	if (!Overlay_0) return;

	bool bHadRings = SelectionRingImages.Num() > 0;

	for (UImage* Img : SelectionRingImages)
	{
		if (Img)
		{
			Overlay_0->RemoveChild(Img);
		}
	}
	SelectionRingImages.Empty();

	// Restore label text color to white
	LabelTextColor = FLinearColor::White;

	// Restore original opacity if we were boosting it
	if (bHadRings && CenterDisk)
	{
		switch (CurrentDetailLevel)
		{
		case ETwinIconDetailLevel::Far:  CenterDisk->SetColorAndOpacity(ColorizeWithDtmi(FarColor)); break;
		case ETwinIconDetailLevel::Mid:  CenterDisk->SetColorAndOpacity(ColorizeWithDtmi(MidColor)); break;
		case ETwinIconDetailLevel::Close: CenterDisk->SetColorAndOpacity(ColorizeWithDtmi(CloseColor)); break;
		}
	}

	// THE STUCK-GREEN-ON-DESELECT FIX: ClearSelectionBorders runs on deselect and
	// set the CenterDisk to the detail color above, leaving a THUMBNAIL tinted green
	// until the next hover re-whitened it. Re-assert the thumbnail (no-op for dots).
	RefreshCenterDiskAppearance();
}

FReply UDefaultIconWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	// Handle right-click by calling parent implementation which triggers context menu
	if (InMouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
	{
		return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
	}

	// For left-click, let the button handle it
	return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
}

void UDefaultIconWidget::HandleSceneSelectionChanged(UTurboTwinToolsFrameworkSubsystem* Subsystem)
{
	if (!Subsystem || !ParentTwinActor) return;

	const bool bNowSelected = Subsystem->GetSelection().Contains(ParentTwinActor);
	
	// Only update if the state has changed to avoid redundant visual updates
	if (IsSelected != bNowSelected)
	{
		IsSelected = bNowSelected;
		SetSelected(IsSelected);
	}
}
