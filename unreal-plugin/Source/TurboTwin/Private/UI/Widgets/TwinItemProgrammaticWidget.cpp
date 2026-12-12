// Copyright 2026 Arvikasoft.

#include "UI/Widgets/TwinItemProgrammaticWidget.h"
#include "UI/Widgets/DeleteConfirmationWidget.h"
#include "UI/Widgets/EditTwinCoreProgrammaticWidget.h"
#include "UI/Widgets/DesignTwinEditingProgrammaticWidget.h"
#include "Styles/CustomSlateStyles.h"
#include "Styles/TurboTwinIcons.h"
#include "Brushes/SlateImageBrush.h"
#include "GenericUtilityFunctions.h"
#include "Blueprint/WidgetTree.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/BorderSlot.h"
#include "Components/ButtonSlot.h"
#include "Engine/Texture2D.h"
#include "Engine/DataTable.h"
#include "TwinActor.h"
#include "Kismet/GameplayStatics.h"
#include "STDBFunctionLibrary.h"
#include "Framework/Application/SlateApplication.h"

UTwinItemProgrammaticWidget::UTwinItemProgrammaticWidget(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    // Default values from JSON
    RowVisual.IconColor = FSlateColor(FLinearColor(1.0f, 0.0f, 1.0f, 1.0f));

    // Use ConstructorHelpers to ensure assets are cooked and loaded correctly in packaged builds
    static ConstructorHelpers::FObjectFinder<UDataTable> TextStyleObj(TEXT("/TurboTwin/DataTables/DT_SearchTextStyle.DT_SearchTextStyle"));
    if (TextStyleObj.Succeeded())
    {
        TextStyleSet = TextStyleObj.Object;
    }
}

TSharedRef<SWidget> UTwinItemProgrammaticWidget::RebuildWidget()
{
    if (!bWidgetTreeBuilt)
    {
        BuildWidgetTree();
        bWidgetTreeBuilt = true;
    }
    return Super::RebuildWidget();
}

void UTwinItemProgrammaticWidget::NativePreConstruct()
{
    Super::NativePreConstruct();
}

void UTwinItemProgrammaticWidget::NativeConstruct()
{
    Super::NativeConstruct();

    // Bind checkbox state change event
    if (MainButtonCheckBox)
    {
        MainButtonCheckBox->OnCheckStateChanged.RemoveDynamic(this, &UTwinItemProgrammaticWidget::HandleCheckBoxStateChanged);
        MainButtonCheckBox->OnCheckStateChanged.AddDynamic(this, &UTwinItemProgrammaticWidget::HandleCheckBoxStateChanged);
    }

    // Bind action button click events only (hover is handled by NativeOnMouseEnter/Leave)
    if (EditButton)
    {
        EditButton->OnClicked.RemoveDynamic(this, &UTwinItemProgrammaticWidget::HandleEditButtonClicked);
        EditButton->OnClicked.AddDynamic(this, &UTwinItemProgrammaticWidget::HandleEditButtonClicked);
    }

    if (DeleteButton)
    {
        DeleteButton->OnClicked.RemoveDynamic(this, &UTwinItemProgrammaticWidget::HandleDeleteButtonClicked);
        DeleteButton->OnClicked.AddDynamic(this, &UTwinItemProgrammaticWidget::HandleDeleteButtonClicked);
    }
}

void UTwinItemProgrammaticWidget::NativeDestruct()
{
    // Unbind checkbox events
    if (MainButtonCheckBox)
    {
        MainButtonCheckBox->OnCheckStateChanged.RemoveDynamic(this, &UTwinItemProgrammaticWidget::HandleCheckBoxStateChanged);
    }

    // Unbind action button events
    if (EditButton)
    {
        EditButton->OnClicked.RemoveDynamic(this, &UTwinItemProgrammaticWidget::HandleEditButtonClicked);
    }

    if (DeleteButton)
    {
        DeleteButton->OnClicked.RemoveDynamic(this, &UTwinItemProgrammaticWidget::HandleDeleteButtonClicked);
    }

    Super::NativeDestruct();
}

void UTwinItemProgrammaticWidget::NativeOnMouseEnter(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
    Super::NativeOnMouseEnter(InGeometry, InMouseEvent);
    
    // Show action buttons on hover
    if (DeleteButton)
    {
        DeleteButton->SetVisibility(ESlateVisibility::Visible);
    }
    if (EditButton)
    {
        EditButton->SetVisibility(ESlateVisibility::Visible);
    }
    OnHoverTwinEvent(ActorRef);
}

void UTwinItemProgrammaticWidget::NativeOnMouseLeave(const FPointerEvent& InMouseEvent)
{
    Super::NativeOnMouseLeave(InMouseEvent);
    
    // Hide action buttons when mouse leaves if not active

    if (!IsActive())
    {
        if (DeleteButton)
        {
            DeleteButton->SetVisibility(ESlateVisibility::Hidden);
        }
        if (EditButton)
        {
            EditButton->SetVisibility(ESlateVisibility::Hidden);
        }
    }
    else
    {
        if (DeleteButton)
        {
            DeleteButton->SetVisibility(ESlateVisibility::Visible);
        }
        if (EditButton)
        {
            EditButton->SetVisibility(ESlateVisibility::Visible);
        }
    }
    
    OnUnhoverTwinEvent(ActorRef);
}

void UTwinItemProgrammaticWidget::BuildWidgetTree()
{
    // ====== Root: RootVerticalBox ======
    RootVerticalBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("RootVerticalBox"));
    RootVerticalBox->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    WidgetTree->RootWidget = RootVerticalBox;

    // ====== MainButtonCheckBox (main toggle button) ======
    MainButtonCheckBox = WidgetTree->ConstructWidget<UCheckBox>(UCheckBox::StaticClass(), TEXT("MainButtonCheckBox"));
    MainButtonCheckBox->SetWidgetStyle(CustomSlateStyles::_ToggleButtonGreyStyle());
    RootVerticalBox->AddChild(MainButtonCheckBox);
    if (UVerticalBoxSlot* CheckBoxSlot = Cast<UVerticalBoxSlot>(MainButtonCheckBox->Slot))
    {
        CheckBoxSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
        CheckBoxSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
        CheckBoxSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
    }

    // ====== ContentHorizontalBox (inside checkbox) ======
    ContentHorizontalBox = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("ContentHorizontalBox"));
    ContentHorizontalBox->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    ContentHorizontalBox->SetClipping(EWidgetClipping::ClipToBounds);
    MainButtonCheckBox->AddChild(ContentHorizontalBox);

    // ====== FileIcon ======
    FileIcon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("FileIcon"));
    {
        FileIcon->SetBrush(TurboTwinIcons::Sized(TurboTwinIcons::Content::Twin(), FVector2D(12.0f, 12.0f)));
        FileIcon->SetDesiredSizeOverride(FVector2D(12.0f, 12.0f));
    }
    FileIcon->SetRenderOpacity(0.8f);
    ContentHorizontalBox->AddChild(FileIcon);
    if (UHorizontalBoxSlot* FileIconSlot = Cast<UHorizontalBoxSlot>(FileIcon->Slot))
    {
        FileIconSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
        FileIconSlot->SetPadding(FMargin(4.f));
        FileIconSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Center);
        FileIconSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
    }

    // ====== TwinIdRichText (rich text for search highlighting) ======
    TwinIdRichText = WidgetTree->ConstructWidget<URichTextBlock>(URichTextBlock::StaticClass(), TEXT("TwinIdRichText"));
    TwinIdRichText->SetClipping(EWidgetClipping::ClipToBounds);
    
    // Use pre-loaded text style data table
    if (TextStyleSet)
    {
        TwinIdRichText->SetTextStyleSet(TextStyleSet);
    }
    
    ContentHorizontalBox->AddChild(TwinIdRichText);
    if (UHorizontalBoxSlot* RichTextSlot = Cast<UHorizontalBoxSlot>(TwinIdRichText->Slot))
    {
        RichTextSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        RichTextSlot->SetPadding(FMargin(2.f, 8.f));
        RichTextSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
        RichTextSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
    }

    // ====== ChangeIndicatorText (colored indicator for +/* change status) ======
    ChangeIndicatorText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("ChangeIndicatorText"));
    ChangeIndicatorText->SetText(FText::GetEmpty());
    ChangeIndicatorText->SetFont(FCoreStyle::GetDefaultFontStyle("Bold", 10));
    ChangeIndicatorText->SetVisibility(ESlateVisibility::Collapsed);
    ContentHorizontalBox->AddChild(ChangeIndicatorText);
    if (UHorizontalBoxSlot* IndicatorSlot = Cast<UHorizontalBoxSlot>(ChangeIndicatorText->Slot))
    {
        IndicatorSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
        IndicatorSlot->SetPadding(FMargin(4.f, 0.f, 4.f, 0.f));
        IndicatorSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Right);
        IndicatorSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
    }

    // Helper lambda for action buttons - returns UButton* for assignment to TObjectPtr
    auto CreateActionButton = [this](
        const FName& Name,
        ESlateVisibility InitialVisibility,
        const FString& ToolTip) -> UButton*
    {
        UButton* NewButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), Name);
        NewButton->SetVisibility(InitialVisibility);
        NewButton->SetToolTipText(FText::FromString(ToolTip));
        NewButton->SetStyle(CustomSlateStyles::_SimpleButtonLightHoverStyle());
        return NewButton;
    };

    // Helper for button icons - adds icon directly to button
    auto CreateButtonIcon = [this](
        UButton* ParentButton,
        TObjectPtr<UImage>& OutImage,
        const FName& ImageName,
        const FSlateBrush* IconBrush)
    {
        OutImage = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), ImageName);
        OutImage->SetBrush(TurboTwinIcons::Sized(IconBrush, FVector2D(12, 12)));
        OutImage->SetDesiredSizeOverride(FVector2D(12, 12));
        ParentButton->AddChild(OutImage);
        
        if (UButtonSlot* ButtonSlot = Cast<UButtonSlot>(OutImage->Slot))
        {
            ButtonSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Center);
            ButtonSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
        }
    };

    // ====== EditButton (Hidden) ======
    EditButton = CreateActionButton(TEXT("EditButton"), ESlateVisibility::Hidden, TEXT("Edit"));
    ContentHorizontalBox->AddChild(EditButton);
    if (UHorizontalBoxSlot* EditButtonSlot = Cast<UHorizontalBoxSlot>(EditButton->Slot))
    {
        EditButtonSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
        EditButtonSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Right);
        EditButtonSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
    }
    CreateButtonIcon(EditButton, EditIcon, TEXT("EditIcon"), TurboTwinIcons::Action::Edit());

    // ====== DeleteButton (Hidden) ======
    DeleteButton = CreateActionButton(TEXT("DeleteButton"), ESlateVisibility::Hidden, TEXT("Delete"));
    ContentHorizontalBox->AddChild(DeleteButton);
    if (UHorizontalBoxSlot* DeleteButtonSlot = Cast<UHorizontalBoxSlot>(DeleteButton->Slot))
    {
        DeleteButtonSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
        DeleteButtonSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
        DeleteButtonSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
    }
    CreateButtonIcon(DeleteButton, DeleteIcon, TEXT("DeleteIcon"), TurboTwinIcons::Action::Delete());
    DeleteIcon->SetColorAndOpacity(CustomSlateStyles::_Red);
}

// ====== Event Handlers ======

void UTwinItemProgrammaticWidget::HandleCheckBoxStateChanged(bool bIsChecked)
{
    // Skip if this is a programmatic change (from SetActive)
    if (bIsSettingActiveProgrammatically)
    {
        return;
    }

    // Always force checked state when clicked - clicking a twin item should select it, not toggle
    // This prevents the checkbox toggle behavior from deselecting on second click
    if (MainButtonCheckBox && !bIsChecked)
    {
        bIsSettingActiveProgrammatically = true;
        MainButtonCheckBox->SetIsChecked(true);
        bIsSettingActiveProgrammatically = false;
    }

    // Broadcast click event with TwinId
    OnClickTwinEventById(TwinId);

    // Broadcast twin item clicked delegate for camera focus (C++ binding)
    OnTwinItemClicked.Broadcast(TwinId);
}

void UTwinItemProgrammaticWidget::HandleEditButtonClicked()
{
    UE_LOG(LogTemp, Warning, TEXT("[TwinItem] HandleEditButtonClicked - Requesting edit in place for TwinId: %s"), *TwinId);

    // Broadcast delegate for parent to show edit dialog in-place
    OnRequestEditTwinInPlace.Broadcast(TwinId, Dtmi);

    // Also broadcast legacy edit events for any other listeners
    OnEditModelClicked.Broadcast();
    OnEditTwinEventById(TwinId);
}

void UTwinItemProgrammaticWidget::HandleDeleteButtonClicked()
{
    UE_LOG(LogTemp, Warning, TEXT("[TwinItem] HandleDeleteButtonClicked called! TwinId=%s"), *TwinId);

    // Get cursor position in screen coordinates for context menu positioning
    const FVector2D CursorPosition = FSlateApplication::Get().GetCursorPos();

    // Create delete confirmation dialog
    DeleteConfirmationDialog = CreateWidget<UDeleteConfirmationWidget>(GetWorld(), UDeleteConfirmationWidget::StaticClass());
    if (DeleteConfirmationDialog)
    {
        // Set calling widget reference
        DeleteConfirmationDialog->SetCallingWidget(this);

        // Spawn as context menu at cursor position
        UGenericUtilityFunctions::SpawnWidgetContextMenu(DeleteConfirmationDialog, this, CursorPosition);

        // Bind to Ok/Cancel delegates
        DeleteConfirmationDialog->OnOkClick.AddDynamic(this, &UTwinItemProgrammaticWidget::HandleDeleteOkClicked);
        DeleteConfirmationDialog->OnCancelClick.AddDynamic(this, &UTwinItemProgrammaticWidget::HandleDeleteCancelClicked);
    }
}

void UTwinItemProgrammaticWidget::HandleDeleteOkClicked(UWidget* CallingWidget, UObject* CallingObject)
{
    UE_LOG(LogTemp, Warning, TEXT("[TwinItem] HandleDeleteOkClicked called! TwinId=%s"), *TwinId);

    // Close the context menu
    UGenericUtilityFunctions::CloseWidgetContextMenu();

    // Delete twin from Spacetime - this will trigger OnTwinDeleted callback which destroys the actor
    if (!TwinId.IsEmpty())
    {
        // Use empty connection name to auto-resolve
        if (USTDBFunctionLibrary::DeleteTwinFromSTDB(TwinId))
        {
            UE_LOG(LogTemp, Log, TEXT("TwinItemProgrammaticWidget: Delete request sent for TwinId=%s"), *TwinId);
        }
        else
        {
            UE_LOG(LogTemp, Error, TEXT("TwinItemProgrammaticWidget: Failed to delete TwinId=%s from Spacetime"), *TwinId);
        }
    }

    // JSON UpdateRemovedTwinStatus logic: Set status to Removed if actor is valid
    if (ActorRef)
    {
        ActorRef->SetStatus(EFileTreeChange::Removed);
    }

    // Broadcast the delete event (for UI refresh)
    OnDeleteTwinClicked.Broadcast(TwinId);
    OnDeleteTwinEventById(TwinId);

    // Clean up dialog reference
    DeleteConfirmationDialog = nullptr;
}

void UTwinItemProgrammaticWidget::HandleDeleteCancelClicked()
{
    // Close the context menu
    UGenericUtilityFunctions::CloseWidgetContextMenu();

    // Remove the confirmation dialog
    if (DeleteConfirmationDialog)
    {
        DeleteConfirmationDialog->RemoveFromParent();
        DeleteConfirmationDialog = nullptr;
    }
}

void UTwinItemProgrammaticWidget::HandleEditOkClicked(UWidget* CallingWidget, UObject* CallingObject)
{
    // Close the context menu
    UGenericUtilityFunctions::CloseWidgetContextMenu();

    // Clean up dialog reference
    EditTwinCoreDialog = nullptr;
}

void UTwinItemProgrammaticWidget::HandleEditCancelClicked()
{
    // Close the context menu
    UGenericUtilityFunctions::CloseWidgetContextMenu();

    // Remove the edit dialog
    if (EditTwinCoreDialog)
    {
        EditTwinCoreDialog->RemoveFromParent();
        EditTwinCoreDialog = nullptr;
    }
}

// ====== Functions ======

bool UTwinItemProgrammaticWidget::IsActive() const
{
    return MainButtonCheckBox ? MainButtonCheckBox->IsChecked() : false;
}

void UTwinItemProgrammaticWidget::SetActive(bool InIsActive)
{
    if (MainButtonCheckBox)
    {
        // Unbind event handler before setting state to prevent callback
        MainButtonCheckBox->OnCheckStateChanged.RemoveDynamic(this, &UTwinItemProgrammaticWidget::HandleCheckBoxStateChanged);

        MainButtonCheckBox->SetIsChecked(InIsActive);

        // Rebind event handler
        MainButtonCheckBox->OnCheckStateChanged.AddDynamic(this, &UTwinItemProgrammaticWidget::HandleCheckBoxStateChanged);
    }
    if (!InIsActive)
    {
        if (DeleteButton)
        {
            DeleteButton->SetVisibility(ESlateVisibility::Hidden);
        }
        if (EditButton)
        {
            EditButton->SetVisibility(ESlateVisibility::Hidden);
        }
    }
    else
    {
        if (DeleteButton)
        {
            DeleteButton->SetVisibility(ESlateVisibility::Visible);
        }
        if (EditButton)
        {
            EditButton->SetVisibility(ESlateVisibility::Visible);
        }
    }
}

void UTwinItemProgrammaticWidget::InitStyle(EFileTreeChange FileState)
{
    CurrentState = FileState;

    if (FileIcon)
    {
        FSlateBrush Brush = FileIcon->GetBrush();
        if (RowVisual.FileIcon)
        {
            // A vector brush ignores its resource object, so an override texture needs an image brush.
            Brush = FSlateImageBrush(RowVisual.FileIcon, FVector2D(12.0f, 12.0f));
        }
        Brush.TintColor = RowVisual.IconColor;
        FileIcon->SetBrush(Brush);
    }
}

void UTwinItemProgrammaticWidget::UpdateStateIndicator(EFileTreeChange State)
{
    CurrentState = State;

    if (FileIcon)
    {
        FSlateBrush Brush = FileIcon->GetBrush();
        if (RowVisual.FileIcon)
        {
            // A vector brush ignores its resource object, so an override texture needs an image brush.
            Brush = FSlateImageBrush(RowVisual.FileIcon, FVector2D(12.0f, 12.0f));
        }
        Brush.TintColor = RowVisual.IconColor;
        FileIcon->SetBrush(Brush);
    }
}

void UTwinItemProgrammaticWidget::SetChangeStatus(EFileTreeChange InStatus)
{
    // Ensure widget tree is built before accessing widgets
    if (!bWidgetTreeBuilt)
    {
        BuildWidgetTree();
        bWidgetTreeBuilt = true;
    }

    CurrentState = InStatus;

    // Get current time for tooltip
    FDateTime Now = FDateTime::Now();
    FString TimeStr = Now.ToString(TEXT("%H:%M"));

    // Update the twin name text (no indicator suffix - indicator is separate)
    if (TwinIdRichText && !_Caption.IsEmpty())
    {
        TwinIdRichText->SetText(FText::FromString(_Caption));
        // Hover reveals the twin id when the caption is a display name
        TwinIdRichText->SetToolTipText(FText::FromString(!TwinId.IsEmpty() ? TwinId : _Caption));
    }

    // Update the colored change indicator
    if (ChangeIndicatorText)
    {
        switch (InStatus)
        {
        case EFileTreeChange::Added:
            // Green (+) for added twins
            ChangeIndicatorText->SetText(FText::FromString(TEXT("(+)")));
            ChangeIndicatorText->SetColorAndOpacity(FSlateColor(CustomSlateStyles::_Green));
            ChangeIndicatorText->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
            break;

        case EFileTreeChange::Modified:
            // Orange (*) for modified twins
            ChangeIndicatorText->SetText(FText::FromString(TEXT("(*)")));
            ChangeIndicatorText->SetColorAndOpacity(FSlateColor(CustomSlateStyles::_Orange));
            ChangeIndicatorText->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
            break;

        default:
            // Hide indicator for unchanged twins
            ChangeIndicatorText->SetVisibility(ESlateVisibility::Collapsed);
            break;
        }
    }

    // Update the main icon tint color to match change status
    if (FileIcon)
    {
        switch (InStatus)
        {
        case EFileTreeChange::Added:
            FileIcon->SetBrushTintColor(CustomSlateStyles::_Green);
            FileIcon->SetToolTipText(FText::FromString(TEXT("Newly added twin")));
            break;

        case EFileTreeChange::Modified:
            FileIcon->SetBrushTintColor(CustomSlateStyles::_Orange);
            FileIcon->SetToolTipText(FText::FromString(TEXT("Modified twin")));
            break;

        case EFileTreeChange::None:
        default:
            FileIcon->SetBrushTintColor(FLinearColor::White);
            FileIcon->SetToolTipText(FText::GetEmpty());
            break;
        }
    }

    // Set tooltip on the whole widget for hover detection
    if (InStatus != EFileTreeChange::None)
    {
        FString WidgetTooltip;
        if (InStatus == EFileTreeChange::Added)
        {
            WidgetTooltip = FString::Printf(TEXT("New twin added at %s\nClick to acknowledge"), *TimeStr);
        }
        else if (InStatus == EFileTreeChange::Modified)
        {
            WidgetTooltip = FString::Printf(TEXT("Twin modified at %s\nClick to acknowledge"), *TimeStr);
        }
        SetToolTipText(FText::FromString(WidgetTooltip));
    }
    else
    {
        SetToolTipText(FText::GetEmpty());
    }

    UE_LOG(LogTemp, Log, TEXT("[TwinItem] SetChangeStatus - TwinId: %s, Status: %d"), *TwinId, (int32)InStatus);
}

void UTwinItemProgrammaticWidget::SetTwinIdText(const FString& InTwinId)
{
    // Ensure widget tree is built before accessing widgets
    // (SetTwinIdText may be called before widget is added to viewport, which triggers RebuildWidget)
    if (!bWidgetTreeBuilt)
    {
        BuildWidgetTree();
        bWidgetTreeBuilt = true;
    }

    _Caption = InTwinId;

    if (TwinIdRichText)
    {
        TwinIdRichText->SetText(FText::FromString(InTwinId));
        // Hover reveals the twin id when the caption is a display name
        TwinIdRichText->SetToolTipText(FText::FromString(!TwinId.IsEmpty() ? TwinId : InTwinId));
    }
}

void UTwinItemProgrammaticWidget::SearchRequested_Implementation(bool IsSearchActive, const FText& SearchTerm)
{
    if (IsSearchActive)
    {
        IsSearchTermFound = false;
        FString SearchString = SearchTerm.ToString();

        // Match the visible caption (display name) AND the raw twin id, so
        // "search for what you see" and id-paste searches both work.
        if (_Caption.Contains(SearchString) || TwinId.Contains(SearchString))
        {
            IsSearchTermFound = true;
            SetVisibility(ESlateVisibility::SelfHitTestInvisible);
            if (TwinIdRichText)
            {
                TwinIdRichText->SetText(UGenericUtilityFunctions::FormatSearchTermRichText(_Caption, SearchString));
            }
        }
        else
        {
            IsSearchTermFound = false;
            SetVisibility(ESlateVisibility::Collapsed);
        }
    }
    else
    {
        // Search cleared - restore visibility for all items
        SetVisibility(ESlateVisibility::SelfHitTestInvisible);
        IsSearchTermFound = false;
        if (TwinIdRichText)
        {
            TwinIdRichText->SetText(FText::FromString(_Caption));
        }
    }
}

void UTwinItemProgrammaticWidget::SetupParams(const FTTcDigitalTwinType& Twin, const FString& SelectedTwinId)
{
    TwinId = Twin.TwinId;
    Dtmi = Twin.Dtmi;

    // Caption = resolved display name (configured property -> displayName ->
    // name), id fallback; the row tooltip carries the raw id.
    const FString DisplayName = USTDBFunctionLibrary::GetTwinDisplayName(Twin.TwinId);
    SetTwinIdText(DisplayName.IsEmpty() ? Twin.TwinId : DisplayName);

    // Find actor reference if exists
    TArray<AActor*> Actors;
    UGameplayStatics::GetAllActorsOfClass(this, ATwinActor::StaticClass(), Actors);
    for (AActor* Actor : Actors)
    {
        ATwinActor* TwinActor = Cast<ATwinActor>(Actor);
        if (TwinActor && TwinActor->GetTwinId() == Twin.TwinId)
        {
            ActorRef = TwinActor;
            break;
        }
    }
}

void UTwinItemProgrammaticWidget::SpawnTwin()
{
    if (ActorRef == nullptr)
    {
        ActorRef = GetWorld()->SpawnActor<ATwinActor>();
        if (ActorRef)
        {
            ActorRef->SetActorLocation(FVector::ZeroVector);
            ActorRef->SetActorRotation(FRotator::ZeroRotator);
        }
    }
}
