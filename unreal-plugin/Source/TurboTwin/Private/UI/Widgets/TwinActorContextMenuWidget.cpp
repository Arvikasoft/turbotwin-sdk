// Copyright 2026 Arvikasoft.

#include "UI/Widgets/TwinActorContextMenuWidget.h"
#include "UI/Widgets/RelationshipSubMenuWidget.h"
#include "STDBFunctionLibrary.h"
#include "GenericUtilityFunctions.h"
#include "TwinActor.h"
#include "Helpers/DtdlHelperFunctionLibrary.h"
#include "Components/Border.h"
#include "Components/BorderSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ScrollBox.h"
#include "Components/ScrollBoxSlot.h"
#include "Components/TextBlock.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/CheckBox.h"
#include "Components/Image.h"
#include "Components/SizeBox.h"
#include "Components/SizeBoxSlot.h"
#include "Components/ScaleBox.h"
#include "Components/ScaleBoxSlot.h"
#include "Blueprint/WidgetTree.h"
#include "Styling/SlateTypes.h"
#include "Fonts/SlateFontInfo.h"

UTwinActorContextMenuWidget::UTwinActorContextMenuWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	TitleText = FText::FromString(TEXT("Twin Actor"));
}

TSharedRef<SWidget> UTwinActorContextMenuWidget::RebuildWidget()
{
	if (!bWidgetTreeBuilt)
	{
		BuildWidgetTree();
		bWidgetTreeBuilt = true;
	}

	return Super::RebuildWidget();
}

void UTwinActorContextMenuWidget::BuildWidgetTree()
{
	// Colors from blueprint
	const FLinearColor BorderColor(0.014f, 0.014f, 0.014f, 1.0f);  // Dark gray
	const FLinearColor TransparentColor(1.0f, 1.0f, 1.0f, 0.0f);
	const FLinearColor TextColor(1.0f, 1.0f, 1.0f, 1.0f);
	const FLinearColor DimTextColor(1.0f, 1.0f, 1.0f, 0.5f);  // 50% alpha for section headers
	const FLinearColor SeparatorColor(1.0f, 1.0f, 1.0f, 0.1f);  // 10% alpha for lines

	// Create root border
	RootBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("RootBorder"));
	RootBorder->SetBrushColor(BorderColor);
	RootBorder->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
	RootBorder->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
	WidgetTree->RootWidget = RootBorder;

	// Create inner border (transparent)
	InnerBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("InnerBorder"));
	InnerBorder->SetBrushColor(TransparentColor);
	InnerBorder->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
	InnerBorder->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
	RootBorder->AddChild(InnerBorder);
	if (UBorderSlot* InnerSlot = Cast<UBorderSlot>(InnerBorder->Slot))
	{
		InnerSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		InnerSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
	}

	// Create main vertical box
	MainVerticalBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("MainVerticalBox"));
	MainVerticalBox->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	InnerBorder->AddChild(MainVerticalBox);
	if (UBorderSlot* VBoxSlot = Cast<UBorderSlot>(MainVerticalBox->Slot))
	{
		VBoxSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		VBoxSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
	}

	// Create title text - Bold, Size 7.5, centered
	NameText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("NameText"));
	NameText->SetText(TitleText);
	NameText->SetColorAndOpacity(FSlateColor(TextColor));

	FSlateFontInfo TitleFont = NameText->GetFont();
	TitleFont.Size = 8;  // 7.5 rounded
	TitleFont.TypefaceFontName = FName(TEXT("Bold"));
	NameText->SetFont(TitleFont);

	MainVerticalBox->AddChild(NameText);
	if (UVerticalBoxSlot* TitleSlot = Cast<UVerticalBoxSlot>(NameText->Slot))
	{
		TitleSlot->SetPadding(FMargin(7.0f, 3.0f, 7.0f, 3.0f));  // Reduced vertical padding
		TitleSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Center);
		TitleSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
		TitleSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));  // Auto size, not fill
	}

	// Create scroll box for menu items
	MenuScrollBox = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("MenuScrollBox"));
	MenuScrollBox->SetScrollBarVisibility(ESlateVisibility::Visible);
	MainVerticalBox->AddChild(MenuScrollBox);
	if (UVerticalBoxSlot* ScrollSlot = Cast<UVerticalBoxSlot>(MenuScrollBox->Slot))
	{
		ScrollSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		ScrollSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
		ScrollSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}

	// === TWIN SECTION ===
	// Section header: "Twin" with separator line
	UHorizontalBox* TwinHeader = CreateSectionHeader(TEXT("TwinHeader"), TEXT("Twin"));
	MenuScrollBox->AddChild(TwinHeader);

	// Delete Button
	DeleteButton = CreateMenuButton(TEXT("DeleteButton"), TEXT("Delete"));
	MenuScrollBox->AddChild(DeleteButton);

	// === RELATIONSHIPS SECTION ===
	// Section header: "Relationships" with separator line
	UHorizontalBox* RelationshipsHeader = CreateSectionHeader(TEXT("RelationshipsHeader"), TEXT("Relationships"));
	MenuScrollBox->AddChild(RelationshipsHeader);

	// Add Relationship Button
	AddRelationshipButton = CreateMenuButton(TEXT("AddRelationshipButton"), TEXT("Add Relationship"));
	MenuScrollBox->AddChild(AddRelationshipButton);

	// Delete All Relationships Button
	DeleteAllRelationshipsButton = CreateMenuButton(TEXT("DeleteAllRelationshipsButton"), TEXT("Delete All Relationships"));
	MenuScrollBox->AddChild(DeleteAllRelationshipsButton);

	// Toggle Relationship Lines - This is a Button containing a checkbox
	ToggleRelationshipLinesButton = CreateToggleCheckboxButton(TEXT("ToggleRelationshipLines"), TEXT("Toggle Relationship Lines"), ToggleRelationshipsCheckbox);
	MenuScrollBox->AddChild(ToggleRelationshipLinesButton);

	// === PROPERTIES SECTION ===
	// Section header: "Properties" with separator line
	UHorizontalBox* PropertiesHeader = CreateSectionHeader(TEXT("PropertiesHeader"), TEXT("Properties"));
	MenuScrollBox->AddChild(PropertiesHeader);

	// Properties Button
	PropertiesButton = CreateMenuButton(TEXT("PropertiesButton"), TEXT("Properties"));
	MenuScrollBox->AddChild(PropertiesButton);
}

UHorizontalBox* UTwinActorContextMenuWidget::CreateSectionHeader(const FString& HeaderName, const FString& HeaderText)
{
	const FLinearColor DimTextColor(1.0f, 1.0f, 1.0f, 0.5f);
	const FLinearColor SeparatorColor(1.0f, 1.0f, 1.0f, 0.1f);

	UHorizontalBox* HeaderRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), *HeaderName);
	HeaderRow->SetVisibility(ESlateVisibility::SelfHitTestInvisible);

	// Section label text - Size 6, 50% alpha
	UTextBlock* HeaderLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), *(HeaderName + TEXT("_Text")));
	HeaderLabel->SetText(FText::FromString(HeaderText));
	HeaderLabel->SetColorAndOpacity(FSlateColor(DimTextColor));

	FSlateFontInfo FontInfo = HeaderLabel->GetFont();
	FontInfo.Size = 6;
	FontInfo.TypefaceFontName = FName(TEXT("Regular"));
	HeaderLabel->SetFont(FontInfo);

	HeaderRow->AddChild(HeaderLabel);
	if (UHorizontalBoxSlot* TextSlot = Cast<UHorizontalBoxSlot>(HeaderLabel->Slot))
	{
		TextSlot->SetPadding(FMargin(5.0f, 2.0f, 5.0f, 2.0f));
		TextSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Left);
		TextSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
	}

	// Separator line - 10% alpha, fills remaining space
	UImage* SeparatorLine = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), *(HeaderName + TEXT("_Line")));
	SeparatorLine->SetColorAndOpacity(SeparatorColor);

	FSlateBrush LineBrush;
	LineBrush.ImageSize = FVector2D(1.0f, 1.0f);
	SeparatorLine->SetBrush(LineBrush);

	HeaderRow->AddChild(SeparatorLine);
	if (UHorizontalBoxSlot* LineSlot = Cast<UHorizontalBoxSlot>(SeparatorLine->Slot))
	{
		LineSlot->SetPadding(FMargin(0.0f, 0.0f, 5.0f, 0.0f));
		LineSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		LineSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
		LineSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}

	return HeaderRow;
}

UButton* UTwinActorContextMenuWidget::CreateMenuButton(const FString& ButtonName, const FString& ButtonText)
{
	const FLinearColor TextColor(1.0f, 1.0f, 1.0f, 1.0f);

	UButton* Button = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), *ButtonName);
	ConfigureMenuButtonStyle(Button);

	// Create horizontal box for button content with left padding
	UHorizontalBox* ContentBox = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), *(ButtonName + TEXT("_Content")));
	ContentBox->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	Button->AddChild(ContentBox);
	if (UButtonSlot* ContentSlot = Cast<UButtonSlot>(ContentBox->Slot))
	{
		ContentSlot->SetPadding(FMargin(10.0f, 0.0f, 0.0f, 0.0f));  // Left padding for indent
		ContentSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		ContentSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
	}

	// Create 10x10 SizeBox for icon placeholder
	USizeBox* IconSizeBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), *(ButtonName + TEXT("_IconBox")));
	IconSizeBox->SetWidthOverride(10.0f);
	IconSizeBox->SetHeightOverride(10.0f);
	IconSizeBox->SetVisibility(ESlateVisibility::SelfHitTestInvisible);

	// ScaleBox inside SizeBox (for icon scaling)
	UScaleBox* IconScaleBox = WidgetTree->ConstructWidget<UScaleBox>(UScaleBox::StaticClass(), *(ButtonName + TEXT("_IconScale")));
	IconScaleBox->SetStretch(EStretch::ScaleToFit);
	IconScaleBox->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	IconSizeBox->AddChild(IconScaleBox);

	ContentBox->AddChild(IconSizeBox);
	if (UHorizontalBoxSlot* IconSlot = Cast<UHorizontalBoxSlot>(IconSizeBox->Slot))
	{
		IconSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		IconSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
	}

	// Create text - Size 7.5
	UTextBlock* Text = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), *(ButtonName + TEXT("_Text")));
	Text->SetText(FText::FromString(ButtonText));
	Text->SetColorAndOpacity(FSlateColor(TextColor));

	FSlateFontInfo FontInfo = Text->GetFont();
	FontInfo.Size = 8;  // 7.5 rounded
	FontInfo.TypefaceFontName = FName(TEXT("Regular"));
	Text->SetFont(FontInfo);

	ContentBox->AddChild(Text);
	if (UHorizontalBoxSlot* TextSlot = Cast<UHorizontalBoxSlot>(Text->Slot))
	{
		TextSlot->SetPadding(FMargin(5.0f, 2.0f, 10.0f, 2.0f));
		TextSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Left);
		TextSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
	}

	return Button;
}

UButton* UTwinActorContextMenuWidget::CreateToggleCheckboxButton(const FString& ButtonName, const FString& LabelText, TObjectPtr<UCheckBox>& OutCheckBox)
{
	const FLinearColor TextColor(1.0f, 1.0f, 1.0f, 1.0f);

	UButton* Button = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), *ButtonName);
	ConfigureMenuButtonStyle(Button);

	// Create horizontal box for button content
	UHorizontalBox* ContentBox = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), *(ButtonName + TEXT("_Content")));
	ContentBox->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	Button->AddChild(ContentBox);
	if (UButtonSlot* ContentSlot = Cast<UButtonSlot>(ContentBox->Slot))
	{
		ContentSlot->SetPadding(FMargin(10.0f, 0.0f, 0.0f, 0.0f));
		ContentSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		ContentSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
	}

	// Create 10x10 SizeBox for checkbox
	USizeBox* CheckboxSizeBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), *(ButtonName + TEXT("_CheckboxBox")));
	CheckboxSizeBox->SetWidthOverride(10.0f);
	CheckboxSizeBox->SetHeightOverride(10.0f);
	CheckboxSizeBox->SetVisibility(ESlateVisibility::SelfHitTestInvisible);

	// ScaleBox inside SizeBox
	UScaleBox* CheckboxScaleBox = WidgetTree->ConstructWidget<UScaleBox>(UScaleBox::StaticClass(), *(ButtonName + TEXT("_CheckboxScale")));
	CheckboxScaleBox->SetStretch(EStretch::ScaleToFit);
	CheckboxScaleBox->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	CheckboxSizeBox->AddChild(CheckboxScaleBox);

	// Create checkbox - HitTestInvisible so button handles clicks
	OutCheckBox = WidgetTree->ConstructWidget<UCheckBox>(UCheckBox::StaticClass(), TEXT("ToggleRelationshipsCheckbox"));
	OutCheckBox->SetVisibility(ESlateVisibility::HitTestInvisible);
	CheckboxScaleBox->AddChild(OutCheckBox);
	if (UScaleBoxSlot* CheckboxSlot = Cast<UScaleBoxSlot>(OutCheckBox->Slot))
	{
		CheckboxSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Center);
		CheckboxSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
	}

	ContentBox->AddChild(CheckboxSizeBox);
	if (UHorizontalBoxSlot* SizeBoxSlot = Cast<UHorizontalBoxSlot>(CheckboxSizeBox->Slot))
	{
		SizeBoxSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		SizeBoxSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
	}

	// Create label text
	UTextBlock* Label = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), *(ButtonName + TEXT("_Label")));
	Label->SetText(FText::FromString(LabelText));
	Label->SetColorAndOpacity(FSlateColor(TextColor));

	FSlateFontInfo FontInfo = Label->GetFont();
	FontInfo.Size = 8;  // 7.5 rounded
	FontInfo.TypefaceFontName = FName(TEXT("Regular"));
	Label->SetFont(FontInfo);

	ContentBox->AddChild(Label);
	if (UHorizontalBoxSlot* LabelSlot = Cast<UHorizontalBoxSlot>(Label->Slot))
	{
		LabelSlot->SetPadding(FMargin(5.0f, 2.0f, 10.0f, 2.0f));
		LabelSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Left);
		LabelSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
	}

	return Button;
}

UHorizontalBox* UTwinActorContextMenuWidget::CreateCheckboxRow(const FString& RowName, const FString& LabelText, UCheckBox*& OutCheckBox)
{
	const FLinearColor TextColor(1.0f, 1.0f, 1.0f, 1.0f);

	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), *RowName);
	Row->SetVisibility(ESlateVisibility::SelfHitTestInvisible);

	// Create checkbox
	OutCheckBox = WidgetTree->ConstructWidget<UCheckBox>(UCheckBox::StaticClass(), *(RowName + TEXT("_Checkbox")));
	Row->AddChild(OutCheckBox);
	if (UHorizontalBoxSlot* CheckboxSlot = Cast<UHorizontalBoxSlot>(OutCheckBox->Slot))
	{
		CheckboxSlot->SetPadding(FMargin(5.0f, 2.0f, 2.0f, 2.0f));
		CheckboxSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Left);
		CheckboxSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
	}

	// Create label
	UTextBlock* Label = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), *(RowName + TEXT("_Label")));
	Label->SetText(FText::FromString(LabelText));
	Label->SetColorAndOpacity(FSlateColor(TextColor));

	FSlateFontInfo FontInfo = Label->GetFont();
	FontInfo.Size = 6;
	FontInfo.TypefaceFontName = FName(TEXT("Regular"));
	Label->SetFont(FontInfo);

	Row->AddChild(Label);
	if (UHorizontalBoxSlot* LabelSlot = Cast<UHorizontalBoxSlot>(Label->Slot))
	{
		LabelSlot->SetPadding(FMargin(2.0f, 2.0f, 5.0f, 2.0f));
		LabelSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Left);
		LabelSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
	}

	return Row;
}

void UTwinActorContextMenuWidget::ConfigureMenuButtonStyle(UButton* Button)
{
	if (!Button)
	{
		return;
	}

	// Button colors from blueprint
	// Normal: Fully transparent (no visible background or outline)
	// Hovered/Pressed: Slight background with outline
	const FLinearColor HoveredColor(0.724268f, 0.724268f, 0.724268f, 0.1f);  // Slight hover
	const FLinearColor PressedColor(0.384266f, 0.384266f, 0.384266f, 0.2f);
	const FLinearColor HoverOutlineColor(0.724268f, 0.724268f, 0.724268f, 1.0f);  // Visible outline on hover

	FButtonStyle ButtonStyle;

	// Normal state - completely transparent, no drawing
	ButtonStyle.Normal.DrawAs = ESlateBrushDrawType::NoDrawType;

	// Hovered state - slight background with rounded box outline
	ButtonStyle.Hovered.DrawAs = ESlateBrushDrawType::RoundedBox;
	ButtonStyle.Hovered.TintColor = FSlateColor(HoveredColor);
	ButtonStyle.Hovered.OutlineSettings.CornerRadii = FVector4(4.0f, 4.0f, 4.0f, 4.0f);
	ButtonStyle.Hovered.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
	ButtonStyle.Hovered.OutlineSettings.Color = FSlateColor(HoverOutlineColor);
	ButtonStyle.Hovered.OutlineSettings.Width = 1.0f;

	// Pressed state - darker background with outline
	ButtonStyle.Pressed.DrawAs = ESlateBrushDrawType::RoundedBox;
	ButtonStyle.Pressed.TintColor = FSlateColor(PressedColor);
	ButtonStyle.Pressed.OutlineSettings.CornerRadii = FVector4(4.0f, 4.0f, 4.0f, 4.0f);
	ButtonStyle.Pressed.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
	ButtonStyle.Pressed.OutlineSettings.Color = FSlateColor(HoverOutlineColor);
	ButtonStyle.Pressed.OutlineSettings.Width = 1.0f;

	// Disabled state - transparent (same as normal), text will appear greyed via ColorAndOpacity
	ButtonStyle.Disabled.DrawAs = ESlateBrushDrawType::NoDrawType;

	Button->SetStyle(ButtonStyle);
}

void UTwinActorContextMenuWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// Header = the twin's resolved display name (configured property ->
	// displayName -> name), falling back to the actor label (which carries the
	// raw twin id); the raw id stays reachable via the header tooltip.
	if (TwinActorRef && NameText)
	{
		FString HeaderText = TwinActorRef->GetActorNameOrLabel();
		if (const ATwinActor* HeaderTwin = Cast<ATwinActor>(TwinActorRef))
		{
			const FString DisplayName = USTDBFunctionLibrary::GetTwinDisplayName(HeaderTwin->GetTwinId());
			if (!DisplayName.IsEmpty())
			{
				HeaderText = DisplayName;
			}
			NameText->SetToolTipText(FText::FromString(HeaderTwin->GetTwinId()));
		}
		NameText->SetText(FText::FromString(HeaderText));
	}

	// Initialize checkbox state and disable relationship buttons if model has no relationships
	if (ATwinActor* TwinActor = Cast<ATwinActor>(TwinActorRef))
	{
		ToggleRelationshipsHighlightedCheckBox(TwinActor->IsRelationshipsHighlighted());

		// Check if the twin's model defines any relationships
		FString Dtmi = TwinActor->GetModelId();
		bool bModelHasRelationships = false;
		if (!Dtmi.IsEmpty())
		{
			TArray<FTTcDtdlRelationshipType> ModelRelationships = UDtdlHelperFunctionLibrary::GetAllRelationshipsForModel(Dtmi, true);
			bModelHasRelationships = ModelRelationships.Num() > 0;
		}

		// Check if the twin has any existing relationship instances (incoming or outgoing)
		bool bHasAnyRelationshipInstances = TwinActor->GetRelationships(ERelationshipTargetingType::All).Num() > 0;

		// Disable "Add Relationship" if model defines no relationships
		if (AddRelationshipButton)
		{
			AddRelationshipButton->SetIsEnabled(bModelHasRelationships);
			if (!bModelHasRelationships)
			{
				AddRelationshipButton->SetColorAndOpacity(FLinearColor(1.0f, 1.0f, 1.0f, 0.3f));
			}
		}

		// Disable "Delete All Relationships" if twin has no actual relationship instances
		if (DeleteAllRelationshipsButton)
		{
			DeleteAllRelationshipsButton->SetIsEnabled(bHasAnyRelationshipInstances);
			if (!bHasAnyRelationshipInstances)
			{
				DeleteAllRelationshipsButton->SetColorAndOpacity(FLinearColor(1.0f, 1.0f, 1.0f, 0.3f));
			}
		}

		// Toggle Relationship Lines: enabled if twin has any relationships (incoming or outgoing)
		if (ToggleRelationshipLinesButton)
		{
			ToggleRelationshipLinesButton->SetIsEnabled(bHasAnyRelationshipInstances);
			if (!bHasAnyRelationshipInstances)
			{
				ToggleRelationshipLinesButton->SetColorAndOpacity(FLinearColor(1.0f, 1.0f, 1.0f, 0.3f));
			}
		}
	}

	// Bind button click events
	if (DeleteButton)
	{
		DeleteButton->OnClicked.AddDynamic(this, &UTwinActorContextMenuWidget::HandleDeleteButtonClicked);
	}

	if (PropertiesButton)
	{
		PropertiesButton->OnClicked.AddDynamic(this, &UTwinActorContextMenuWidget::HandlePropertiesButtonClicked);
	}

	if (AddRelationshipButton)
	{
		AddRelationshipButton->OnClicked.AddDynamic(this, &UTwinActorContextMenuWidget::HandleAddRelationshipButtonClicked);
	}

	if (DeleteAllRelationshipsButton)
	{
		DeleteAllRelationshipsButton->OnClicked.AddDynamic(this, &UTwinActorContextMenuWidget::HandleDeleteAllRelationshipsButtonClicked);
	}

	// The toggle button toggles the checkbox when clicked
	if (ToggleRelationshipLinesButton)
	{
		ToggleRelationshipLinesButton->OnClicked.AddDynamic(this, &UTwinActorContextMenuWidget::HandleToggleRelationshipLinesButtonClicked);
	}
}

void UTwinActorContextMenuWidget::NativeDestruct()
{
	if (DeleteButton)
	{
		DeleteButton->OnClicked.RemoveDynamic(this, &UTwinActorContextMenuWidget::HandleDeleteButtonClicked);
	}

	if (PropertiesButton)
	{
		PropertiesButton->OnClicked.RemoveDynamic(this, &UTwinActorContextMenuWidget::HandlePropertiesButtonClicked);
	}

	if (AddRelationshipButton)
	{
		AddRelationshipButton->OnClicked.RemoveDynamic(this, &UTwinActorContextMenuWidget::HandleAddRelationshipButtonClicked);
	}

	if (DeleteAllRelationshipsButton)
	{
		DeleteAllRelationshipsButton->OnClicked.RemoveDynamic(this, &UTwinActorContextMenuWidget::HandleDeleteAllRelationshipsButtonClicked);
	}

	if (ToggleRelationshipLinesButton)
	{
		ToggleRelationshipLinesButton->OnClicked.RemoveDynamic(this, &UTwinActorContextMenuWidget::HandleToggleRelationshipLinesButtonClicked);
	}

	Super::NativeDestruct();
}

void UTwinActorContextMenuWidget::ToggleRelationshipsHighlightedCheckBox(bool bChecked)
{
	if (ToggleRelationshipsCheckbox)
	{
		ToggleRelationshipsCheckbox->SetCheckedState(bChecked ? ECheckBoxState::Checked : ECheckBoxState::Unchecked);
	}
}

void UTwinActorContextMenuWidget::SetTitleText(const FText& InText)
{
	TitleText = InText;
	if (NameText)
	{
		NameText->SetText(TitleText);
	}
}

void UTwinActorContextMenuWidget::HandleDeleteButtonClicked()
{
	UE_LOG(LogTemp, Log, TEXT("TwinActorContextMenu: Delete button clicked"));
	OnDeleteButtonClicked.Broadcast(TwinActorRef);
	RemoveFromParent();
}

void UTwinActorContextMenuWidget::HandlePropertiesButtonClicked()
{
	UE_LOG(LogTemp, Log, TEXT("TwinActorContextMenu: Properties button clicked"));
	OnPropertiesButtonClicked.Broadcast(TwinActorRef);
	RemoveFromParent();
}

void UTwinActorContextMenuWidget::HandleAddRelationshipButtonClicked()
{
	UE_LOG(LogTemp, Log, TEXT("TwinActorContextMenu: Add Relationship button clicked"));

	// Get the twin's model DTMI to query available relationships
	ATwinActor* TwinActor = Cast<ATwinActor>(TwinActorRef);
	if (!TwinActor)
	{
		UE_LOG(LogTemp, Warning, TEXT("TwinActorContextMenu: TwinActorRef is not a valid TwinActor"));
		return;
	}

	FString Dtmi = TwinActor->GetModelId();
	if (Dtmi.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("TwinActorContextMenu: Twin has no model DTMI"));
		return;
	}

	// Query all relationship definitions for this model (including inherited)
	TArray<FTTcDtdlRelationshipType> Relationships = UDtdlHelperFunctionLibrary::GetAllRelationshipsForModel(Dtmi, true);

	if (Relationships.Num() == 0)
	{
		UE_LOG(LogTemp, Warning, TEXT("TwinActorContextMenu: Model '%s' has no relationship definitions"), *Dtmi);
		return;
	}

	// Always show sub-menu so the user sees which relationship they're adding
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (!PC)
	{
		return;
	}

	URelationshipSubMenuWidget* SubMenu = CreateWidget<URelationshipSubMenuWidget>(
		PC, URelationshipSubMenuWidget::StaticClass());
	if (!SubMenu)
	{
		return;
	}

	// Set relationship types before adding to viewport (BuildWidgetTree reads them)
	SubMenu->SetRelationshipTypes(Relationships);

	// Bind to the sub-menu's selection delegate
	SubMenu->OnRelationshipTypeSelected.AddDynamic(this, &UTwinActorContextMenuWidget::HandleRelationshipTypeSelected);

	// Position sub-menu to the right of the Add Relationship button
	FVector2D SpawnPosition = FVector2D::ZeroVector;
	if (AddRelationshipButton)
	{
		const FGeometry& ButtonGeometry = AddRelationshipButton->GetCachedGeometry();
		FVector2D AbsolutePosition = ButtonGeometry.GetAbsolutePosition();
		FVector2D AbsoluteSize = ButtonGeometry.GetAbsoluteSize();
		// Place to the right of the button
		SpawnPosition = FVector2D(AbsolutePosition.X + AbsoluteSize.X, AbsolutePosition.Y);
	}

	// Use this context menu as parent so Slate keeps both in the same menu stack
	UGenericUtilityFunctions::SpawnWidgetContextMenu(SubMenu, this, SpawnPosition);
}

void UTwinActorContextMenuWidget::HandleDeleteAllRelationshipsButtonClicked()
{
	UE_LOG(LogTemp, Log, TEXT("TwinActorContextMenu: Delete All Relationships button clicked"));
	OnDeleteAllRelationshipsButtonClicked.Broadcast(TwinActorRef);
	RemoveFromParent();
}

// TODO: Currently unused - checkbox is HitTestInvisible in BP so users can't click it directly.
// The button click handler (HandleToggleRelationshipLinesButtonClicked) controls the checkbox.
// Keep this in case we want to allow direct checkbox interaction in the future.
void UTwinActorContextMenuWidget::HandleToggleRelationshipsCheckboxChanged(bool bIsChecked)
{
	bRelationshipLinesVisible = bIsChecked;
	OnRelationshipLinesToggled.Broadcast(bIsChecked);
}

void UTwinActorContextMenuWidget::HandleToggleRelationshipLinesButtonClicked()
{
	UE_LOG(LogTemp, Log, TEXT("TwinActorContextMenu: Toggle Relationship Lines button clicked"));
	// Toggle the checkbox state when the button is clicked
	if (ToggleRelationshipsCheckbox)
	{
		bool bNewState = ToggleRelationshipsCheckbox->GetCheckedState() != ECheckBoxState::Checked;
		ToggleRelationshipsCheckbox->SetCheckedState(bNewState ? ECheckBoxState::Checked : ECheckBoxState::Unchecked);
		bRelationshipLinesVisible = bNewState;
		OnRelationshipLinesToggled.Broadcast(bNewState);
	}
	RemoveFromParent();
}

void UTwinActorContextMenuWidget::HandleRelationshipTypeSelected(const FString& RelName, const FString& TargetDtmi)
{
	UE_LOG(LogTemp, Log, TEXT("TwinActorContextMenu: Relationship type selected: '%s' (Target: %s)"), *RelName, *TargetDtmi);
	OnRelationshipTypeSelected.Broadcast(RelName, TargetDtmi);
	UGenericUtilityFunctions::CloseWidgetContextMenu();
}
