// Copyright 2026 Arvikasoft.

#include "Slate/SSlateContextMenuWidget.h"
#include "Styles/CustomSlateStyles.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Text/STextBlock.h"
#include "Framework/Application/SlateApplication.h"
#include "SlateOptMacros.h"

BEGIN_SLATE_FUNCTION_BUILD_OPTIMIZATION
void SSlateContextMenuWidget::Construct(const FArguments& InArgs)
{
	// Store delegates
	_OnDeleteClicked = InArgs._OnDeleteClicked;
	_OnPropertiesClicked = InArgs._OnPropertiesClicked;
	_OnAddRelationshipClicked = InArgs._OnAddRelationshipClicked;
	_OnDeleteAllRelationshipsClicked = InArgs._OnDeleteAllRelationshipsClicked;
	_OnRelationshipLinesToggled = InArgs._OnRelationshipLinesToggled;
	_OnCreateTwinClicked = InArgs._OnCreateTwinClicked;
	_bRelationshipLinesVisible = InArgs._InitialRelationshipLinesVisible;

	// Colors from UTwinActorContextMenuWidget
	const FLinearColor BorderColor(0.014f, 0.014f, 0.014f, 1.0f);
	const FLinearColor TextColor(1.0f, 1.0f, 1.0f, 1.0f);

	// Build the scroll box content
	TSharedRef<SScrollBox> MenuScrollBox = SNew(SScrollBox)
		.ScrollBarVisibility(EVisibility::Visible);

	// === TWIN SECTION ===
	if (InArgs._ShowTwinSection)
	{
		MenuScrollBox->AddSlot()
		[
			CreateSectionHeader(TEXT("Twin"))
		];

		MenuScrollBox->AddSlot()
		[
			CreateMenuButton(TEXT("Delete"), TEXT("Delete this twin"), FSimpleDelegate::CreateSP(this, &SSlateContextMenuWidget::HandleDeleteClicked))
		];
	}

	// === RELATIONSHIPS SECTION ===
	if (InArgs._ShowRelationshipSection)
	{
		MenuScrollBox->AddSlot()
		[
			CreateSectionHeader(TEXT("Relationships"))
		];

		MenuScrollBox->AddSlot()
		[
			CreateMenuButton(TEXT("Add Relationship"), TEXT("Add a new relationship"), FSimpleDelegate::CreateSP(this, &SSlateContextMenuWidget::HandleAddRelationshipClicked))
		];

		MenuScrollBox->AddSlot()
		[
			CreateMenuButton(TEXT("Delete All Relationships"), TEXT("Delete all relationships"), FSimpleDelegate::CreateSP(this, &SSlateContextMenuWidget::HandleDeleteAllRelationshipsClicked))
		];

		MenuScrollBox->AddSlot()
		[
			CreateToggleRow(TEXT("Toggle Relationship Lines"), InArgs._InitialRelationshipLinesVisible, InArgs._OnRelationshipLinesToggled)
		];
	}

	// === PROPERTIES SECTION ===
	if (InArgs._ShowPropertiesSection)
	{
		MenuScrollBox->AddSlot()
		[
			CreateSectionHeader(TEXT("Properties"))
		];

		// Show "Create Twin" for model context menus, "Properties" for twin context menus
		if (_OnCreateTwinClicked.IsBound())
		{
			MenuScrollBox->AddSlot()
			[
				CreateMenuButton(TEXT("Create Twin"), TEXT("Create a new twin from this model"), FSimpleDelegate::CreateSP(this, &SSlateContextMenuWidget::HandleCreateTwinClicked))
			];
		}
		else
		{
			MenuScrollBox->AddSlot()
			[
				CreateMenuButton(TEXT("Properties"), TEXT("View/edit properties"), FSimpleDelegate::CreateSP(this, &SSlateContextMenuWidget::HandlePropertiesClicked))
			];
		}
	}

	ChildSlot
	[
		// Root border (dark gray background)
		SNew(SBorder)
		.BorderImage(&CustomSlateStyles::_WhiteBrush())
		.BorderBackgroundColor(BorderColor)
		.Padding(FMargin(0.0f))
		[
			// Inner transparent border
			SNew(SBorder)
			.BorderImage(&CustomSlateStyles::_WhiteBrush())
			.BorderBackgroundColor(FLinearColor::Transparent)
			[
				// Main vertical box
				SNew(SVerticalBox)
				.Visibility(EVisibility::SelfHitTestInvisible)

				// Title text (centered, bold)
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(FMargin(7.0f, 5.0f))
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Center)
				[
					SAssignNew(_TitleText, STextBlock)
					.Text(FText::FromString(InArgs._TitleText))
					// Hover reveals the raw twin id under a display-name title
					.ToolTipText(FText::FromString(InArgs._TitleToolTipText))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 8))
					.ColorAndOpacity(FSlateColor(TextColor))
				]

				// Menu items scroll box
				+ SVerticalBox::Slot()
				.FillHeight(1.0f)
				[
					MenuScrollBox
				]
			]
		]
	];
}
END_SLATE_FUNCTION_BUILD_OPTIMIZATION

TSharedRef<SWidget> SSlateContextMenuWidget::CreateSectionHeader(const FString& HeaderText)
{
	const FLinearColor DimTextColor(1.0f, 1.0f, 1.0f, 0.5f);
	const FLinearColor SeparatorColor(1.0f, 1.0f, 1.0f, 0.1f);

	return SNew(SHorizontalBox)
		.Visibility(EVisibility::SelfHitTestInvisible)

		// Section label text
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		.Padding(FMargin(5.0f, 2.0f))
		[
			SNew(STextBlock)
			.Text(FText::FromString(HeaderText))
			.Font(CustomSlateStyles::_LabelFont6())
			.ColorAndOpacity(FSlateColor(DimTextColor))
		]

		// Separator line
		+ SHorizontalBox::Slot()
		.FillWidth(1.0f)
		.VAlign(VAlign_Center)
		.Padding(FMargin(0.0f, 0.0f, 5.0f, 0.0f))
		[
			SNew(SImage)
			.Image(&CustomSlateStyles::_WhiteBrush())
			.ColorAndOpacity(SeparatorColor)
			.DesiredSizeOverride(FVector2D(0.0f, 1.0f))
		];
}

TSharedRef<SWidget> SSlateContextMenuWidget::CreateMenuButton(const FString& ButtonText, const FString& TooltipText, FSimpleDelegate OnClicked)
{
	const FLinearColor TextColor(1.0f, 1.0f, 1.0f, 1.0f);
	const FLinearColor HoveredColor(0.724268f, 0.724268f, 0.724268f, 0.1f);
	const FLinearColor PressedColor(0.384266f, 0.384266f, 0.384266f, 0.2f);

	// Create a custom button style for menu items
	static FButtonStyle MenuButtonStyle = []() {
		FButtonStyle S;
		// Normal - completely transparent
		S.Normal.DrawAs = ESlateBrushDrawType::NoDrawType;
		// Hovered - slight background with rounded box
		S.Hovered.DrawAs = ESlateBrushDrawType::RoundedBox;
		S.Hovered.TintColor = FSlateColor(FLinearColor(0.724268f, 0.724268f, 0.724268f, 0.1f));
		S.Hovered.OutlineSettings.CornerRadii = FVector4(4.0f, 4.0f, 4.0f, 4.0f);
		S.Hovered.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
		S.Hovered.OutlineSettings.Color = FSlateColor(FLinearColor(0.724268f, 0.724268f, 0.724268f, 1.0f));
		S.Hovered.OutlineSettings.Width = 1.0f;
		// Pressed - darker background
		S.Pressed.DrawAs = ESlateBrushDrawType::RoundedBox;
		S.Pressed.TintColor = FSlateColor(FLinearColor(0.384266f, 0.384266f, 0.384266f, 0.2f));
		S.Pressed.OutlineSettings.CornerRadii = FVector4(4.0f, 4.0f, 4.0f, 4.0f);
		S.Pressed.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
		S.Pressed.OutlineSettings.Color = FSlateColor(FLinearColor(0.724268f, 0.724268f, 0.724268f, 1.0f));
		S.Pressed.OutlineSettings.Width = 1.0f;
		S.SetNormalPadding(FMargin(0.0f));
		S.SetPressedPadding(FMargin(0.0f));
		return S;
	}();

	return SNew(SButton)
		.ButtonStyle(&MenuButtonStyle)
		.ToolTipText(FText::FromString(TooltipText))
		.OnClicked_Lambda([OnClicked]() -> FReply
		{
			OnClicked.ExecuteIfBound();
			return FReply::Handled();
		})
		[
			SNew(SHorizontalBox)
			.Visibility(EVisibility::SelfHitTestInvisible)

			// Icon placeholder (10x10 size box)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(FMargin(10.0f, 0.0f, 0.0f, 0.0f))
			[
				SNew(SBox)
				.WidthOverride(10.0f)
				.HeightOverride(10.0f)
			]

			// Button text
			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			.VAlign(VAlign_Center)
			.Padding(FMargin(5.0f, 2.0f, 10.0f, 2.0f))
			[
				SNew(STextBlock)
				.Text(FText::FromString(ButtonText))
				.Font(CustomSlateStyles::_LabelFont8())
				.ColorAndOpacity(FSlateColor(TextColor))
			]
		];
}

TSharedRef<SWidget> SSlateContextMenuWidget::CreateToggleRow(const FString& LabelText, bool bInitialState, FOnRelationshipsToggled OnToggled)
{
	const FLinearColor TextColor(1.0f, 1.0f, 1.0f, 1.0f);

	// Create a custom button style for the toggle row
	static FButtonStyle ToggleButtonStyle = []() {
		FButtonStyle S;
		S.Normal.DrawAs = ESlateBrushDrawType::NoDrawType;
		S.Hovered.DrawAs = ESlateBrushDrawType::RoundedBox;
		S.Hovered.TintColor = FSlateColor(FLinearColor(0.724268f, 0.724268f, 0.724268f, 0.1f));
		S.Hovered.OutlineSettings.CornerRadii = FVector4(4.0f, 4.0f, 4.0f, 4.0f);
		S.Hovered.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
		S.Hovered.OutlineSettings.Color = FSlateColor(FLinearColor(0.724268f, 0.724268f, 0.724268f, 1.0f));
		S.Hovered.OutlineSettings.Width = 1.0f;
		S.Pressed.DrawAs = ESlateBrushDrawType::RoundedBox;
		S.Pressed.TintColor = FSlateColor(FLinearColor(0.384266f, 0.384266f, 0.384266f, 0.2f));
		S.Pressed.OutlineSettings.CornerRadii = FVector4(4.0f, 4.0f, 4.0f, 4.0f);
		S.Pressed.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
		S.Pressed.OutlineSettings.Color = FSlateColor(FLinearColor(0.724268f, 0.724268f, 0.724268f, 1.0f));
		S.Pressed.OutlineSettings.Width = 1.0f;
		S.SetNormalPadding(FMargin(0.0f));
		S.SetPressedPadding(FMargin(0.0f));
		return S;
	}();

	return SNew(SButton)
		.ButtonStyle(&ToggleButtonStyle)
		.ToolTipText(FText::FromString(TEXT("Toggle relationship line visibility")))
		.OnClicked_Lambda([this]() -> FReply
		{
			HandleToggleRelationshipLinesClicked();
			return FReply::Handled();
		})
		[
			SNew(SHorizontalBox)
			.Visibility(EVisibility::SelfHitTestInvisible)

			// Checkbox (hit test invisible - button handles clicks)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(FMargin(10.0f, 0.0f, 0.0f, 0.0f))
			[
				SNew(SBox)
				.WidthOverride(10.0f)
				.HeightOverride(10.0f)
				[
					SAssignNew(_RelationshipLinesCheckbox, SCheckBox)
					.IsChecked(bInitialState ? ECheckBoxState::Checked : ECheckBoxState::Unchecked)
					.Visibility(EVisibility::HitTestInvisible)
				]
			]

			// Label text
			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			.VAlign(VAlign_Center)
			.Padding(FMargin(5.0f, 2.0f, 10.0f, 2.0f))
			[
				SNew(STextBlock)
				.Text(FText::FromString(LabelText))
				.Font(CustomSlateStyles::_LabelFont8())
				.ColorAndOpacity(FSlateColor(TextColor))
			]
		];
}

void SSlateContextMenuWidget::SetTitleText(const FString& InText)
{
	if (_TitleText.IsValid())
	{
		_TitleText->SetText(FText::FromString(InText));
	}
}

void SSlateContextMenuWidget::SetRelationshipLinesChecked(bool bChecked)
{
	_bRelationshipLinesVisible = bChecked;
	if (_RelationshipLinesCheckbox.IsValid())
	{
		_RelationshipLinesCheckbox->SetIsChecked(bChecked ? ECheckBoxState::Checked : ECheckBoxState::Unchecked);
	}
}

void SSlateContextMenuWidget::DismissMenu()
{
	FSlateApplication::Get().DismissAllMenus();
}

void SSlateContextMenuWidget::HandleDeleteClicked()
{
	_OnDeleteClicked.ExecuteIfBound();
	DismissMenu();
}

void SSlateContextMenuWidget::HandlePropertiesClicked()
{
	_OnPropertiesClicked.ExecuteIfBound();
	DismissMenu();
}

void SSlateContextMenuWidget::HandleAddRelationshipClicked()
{
	_OnAddRelationshipClicked.ExecuteIfBound();
	DismissMenu();
}

void SSlateContextMenuWidget::HandleDeleteAllRelationshipsClicked()
{
	_OnDeleteAllRelationshipsClicked.ExecuteIfBound();
	DismissMenu();
}

void SSlateContextMenuWidget::HandleToggleRelationshipLinesClicked()
{
	// Toggle checkbox state
	if (_RelationshipLinesCheckbox.IsValid())
	{
		_bRelationshipLinesVisible = !_bRelationshipLinesVisible;
		_RelationshipLinesCheckbox->SetIsChecked(_bRelationshipLinesVisible ? ECheckBoxState::Checked : ECheckBoxState::Unchecked);
		_OnRelationshipLinesToggled.ExecuteIfBound(_bRelationshipLinesVisible);
	}
	DismissMenu();
}

void SSlateContextMenuWidget::HandleCreateTwinClicked()
{
	_OnCreateTwinClicked.ExecuteIfBound();
	DismissMenu();
}
