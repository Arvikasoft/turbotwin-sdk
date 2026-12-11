// Copyright 2026 Arvikasoft.
// Converted from: /TurboTwin/Blueprints/UI/Widgets/Editor/Log/WBP_Log

#include "UI/Widgets/LogProgrammaticWidget.h"
#include "UI/StyleLibrary.h"
#include "Styles/CustomSlateStyles.h"
#include "Styles/TurboTwinIcons.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/SizeBoxSlot.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/Image.h"
#include "Widgets/ListToolsPanelWidget.h"
#include "Widgets/LogListWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Blueprint/WidgetBlueprintLibrary.h"

ULogProgrammaticWidget::ULogProgrammaticWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

TSharedRef<SWidget> ULogProgrammaticWidget::RebuildWidget()
{
	if (!bWidgetTreeBuilt)
	{
		BuildWidgetTree();
		bWidgetTreeBuilt = true;
	}
	return Super::RebuildWidget();
}

void ULogProgrammaticWidget::NativePreConstruct()
{
	Super::NativePreConstruct();

	// From Event Pre Construct: Call ClearLog to initialize the widget in a clean state
	ClearLog_Implementation();
}

void ULogProgrammaticWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// Bind button click events
	if (AllFilterButton)
	{
		AllFilterButton->OnClicked.AddDynamic(this, &ULogProgrammaticWidget::HandleAllFilterButtonClicked);
	}
	if (RegularFilterButton)
	{
		RegularFilterButton->OnClicked.AddDynamic(this, &ULogProgrammaticWidget::HandleRegularFilterButtonClicked);
	}
	if (SuccessFilterButton)
	{
		SuccessFilterButton->OnClicked.AddDynamic(this, &ULogProgrammaticWidget::HandleSuccessFilterButtonClicked);
	}
	if (ErrorFilterButton)
	{
		ErrorFilterButton->OnClicked.AddDynamic(this, &ULogProgrammaticWidget::HandleErrorFilterButtonClicked);
	}
	if (WarningFilterButton)
	{
		WarningFilterButton->OnClicked.AddDynamic(this, &ULogProgrammaticWidget::HandleWarningFilterButtonClicked);
	}
	if (ClearLogButton)
	{
		ClearLogButton->OnClicked.AddDynamic(this, &ULogProgrammaticWidget::HandleClearLogButtonClicked);
	}

	// Bind search text changed from ListToolsPanelLog
	if (ListToolsPanelLog)
	{
		ListToolsPanelLog->OnSearchTextChanged.AddDynamic(this, &ULogProgrammaticWidget::HandleSearchTextChanged);
	}

	// Initial button styles
	UpdateFilterButtonStyles();
}

void ULogProgrammaticWidget::NativeDestruct()
{
	if (AllFilterButton)
	{
		AllFilterButton->OnClicked.RemoveDynamic(this, &ULogProgrammaticWidget::HandleAllFilterButtonClicked);
	}
	if (RegularFilterButton)
	{
		RegularFilterButton->OnClicked.RemoveDynamic(this, &ULogProgrammaticWidget::HandleRegularFilterButtonClicked);
	}
	if (SuccessFilterButton)
	{
		SuccessFilterButton->OnClicked.RemoveDynamic(this, &ULogProgrammaticWidget::HandleSuccessFilterButtonClicked);
	}
	if (ErrorFilterButton)
	{
		ErrorFilterButton->OnClicked.RemoveDynamic(this, &ULogProgrammaticWidget::HandleErrorFilterButtonClicked);
	}
	if (WarningFilterButton)
	{
		WarningFilterButton->OnClicked.RemoveDynamic(this, &ULogProgrammaticWidget::HandleWarningFilterButtonClicked);
	}
	if (ClearLogButton)
	{
		ClearLogButton->OnClicked.RemoveDynamic(this, &ULogProgrammaticWidget::HandleClearLogButtonClicked);
	}
	if (ListToolsPanelLog)
	{
		ListToolsPanelLog->OnSearchTextChanged.RemoveDynamic(this, &ULogProgrammaticWidget::HandleSearchTextChanged);
	}

	Super::NativeDestruct();
}

void ULogProgrammaticWidget::BuildWidgetTree()
{
	// Create root VerticalBox_0
	VerticalBox_0 = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("VerticalBox_0"));
	VerticalBox_0->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	WidgetTree->RootWidget = VerticalBox_0;

	// Create LogPane (HorizontalBox)
	LogPane = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("LogPane"));
	LogPane->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	VerticalBox_0->AddChild(LogPane);

	// Configure LogPane slot - Size: Automatic, Padding: (1, 1, 0, 0)
	if (UVerticalBoxSlot* LogPaneSlot = Cast<UVerticalBoxSlot>(LogPane->Slot))
	{
		LogPaneSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		LogPaneSlot->SetPadding(FMargin(1.0f, 1.0f, 0.0f, 0.0f));
		LogPaneSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		LogPaneSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
	}

	// Create ListToolsPanelLog
	ListToolsPanelLog = WidgetTree->ConstructWidget<UListToolsPanelWidget>(UListToolsPanelWidget::StaticClass(), TEXT("ListToolsPanelLog"));
	ListToolsPanelLog->SetVisibility(ESlateVisibility::Visible);
	ListToolsPanelLog->bSearchBarVisible = true;
	ListToolsPanelLog->bAddButtonVisible = false;
	ListToolsPanelLog->bRefreshButtonVisible = false;
	ListToolsPanelLog->bSaveButtonVisible = false;
	LogPane->AddChild(ListToolsPanelLog);

	// Configure ListToolsPanelLog slot - Size: Fill
	if (UHorizontalBoxSlot* ListToolsPanelSlot = Cast<UHorizontalBoxSlot>(ListToolsPanelLog->Slot))
	{
		ListToolsPanelSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		ListToolsPanelSlot->SetPadding(FMargin(0.0f));
		ListToolsPanelSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		ListToolsPanelSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
	}

	// Create SizeBox_5 (width: 180)
	SizeBox_5 = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("SizeBox_5"));
	SizeBox_5->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	SizeBox_5->SetWidthOverride(180.0f);
	LogPane->AddChild(SizeBox_5);

	// Configure SizeBox_5 slot - Size: Automatic, Padding: (0, 0, 2, 0), HAlign: Right
	if (UHorizontalBoxSlot* SizeBox5Slot = Cast<UHorizontalBoxSlot>(SizeBox_5->Slot))
	{
		SizeBox5Slot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		SizeBox5Slot->SetPadding(FMargin(0.0f, 0.0f, 2.0f, 0.0f));
		SizeBox5Slot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Right);
		SizeBox5Slot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
	}

	// Create HorizontalBox_2 (filter buttons container)
	HorizontalBox_2 = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("HorizontalBox_2"));
	HorizontalBox_2->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	SizeBox_5->AddChild(HorizontalBox_2);

	// Configure HorizontalBox_2 slot (SizeBoxSlot)
	if (USizeBoxSlot* HBox2Slot = Cast<USizeBoxSlot>(HorizontalBox_2->Slot))
	{
		HBox2Slot->SetPadding(FMargin(0.0f));
		HBox2Slot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		HBox2Slot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
	}

	// Icon colors from JSON
	const FLinearColor CyanColor(0.329199f, 0.621042f, 0.745404f, 1.0f);   // Image_1 - All
	const FLinearColor WhiteColor(1.0f, 1.0f, 1.0f, 1.0f);                  // Image_5 - Regular
	const FLinearColor GreenColor(0.373f, 1.0f, 0.242188f, 1.0f);          // Image_4 - Success
	const FLinearColor RedColor(1.0f, 0.191202f, 0.194618f, 1.0f);         // Image_3 - Error
	const FLinearColor YellowColor(1.0f, 1.0f, 0.300544f, 1.0f);           // Image_2 - Warning

	// Create AllFilterButton
	AllFilterButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("AllFilterButton"));
	AllFilterButton->SetVisibility(ESlateVisibility::Visible);
	HorizontalBox_2->AddChild(AllFilterButton);
	Image_1 = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("Image_1"));
	ConfigureFilterButton(AllFilterButton, Image_1, *TurboTwinIcons::Action::ClearFilter(), CyanColor,
		NSLOCTEXT("", "461D89DB43AD055954DD29B8E247C8E8", "Reset Filter (Show All Messages)"));

	// Create RegularFilterButton
	RegularFilterButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("RegularFilterButton"));
	RegularFilterButton->SetVisibility(ESlateVisibility::Visible);
	HorizontalBox_2->AddChild(RegularFilterButton);
	Image_5 = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("Image_5"));
	ConfigureFilterButton(RegularFilterButton, Image_5, *TurboTwinIcons::Status::Info(), WhiteColor,
		NSLOCTEXT("", "0FF8849C47C703D4FC3801B2D9396D54", "Show Regular Messages"));

	// Create SuccessFilterButton
	SuccessFilterButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("SuccessFilterButton"));
	SuccessFilterButton->SetVisibility(ESlateVisibility::Visible);
	HorizontalBox_2->AddChild(SuccessFilterButton);
	Image_4 = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("Image_4"));
	ConfigureFilterButton(SuccessFilterButton, Image_4, *TurboTwinIcons::Status::Success(), GreenColor,
		NSLOCTEXT("", "984DE994402091E3D6BD1B9A0B920B1B", "Show Success Messages"));

	// Create ErrorFilterButton
	ErrorFilterButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("ErrorFilterButton"));
	ErrorFilterButton->SetVisibility(ESlateVisibility::Visible);
	HorizontalBox_2->AddChild(ErrorFilterButton);
	Image_3 = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("Image_3"));
	ConfigureFilterButton(ErrorFilterButton, Image_3, *TurboTwinIcons::Status::Error(), RedColor,
		NSLOCTEXT("", "7CBD905248130EA52E98FFB41FD59C7B", "Show Errors"));

	// Create WarningFilterButton
	WarningFilterButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("WarningFilterButton"));
	WarningFilterButton->SetVisibility(ESlateVisibility::Visible);
	HorizontalBox_2->AddChild(WarningFilterButton);
	Image_2 = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("Image_2"));
	ConfigureFilterButton(WarningFilterButton, Image_2, *TurboTwinIcons::Status::Warning(), YellowColor,
		NSLOCTEXT("", "0CCE4ABE4ACBD758877400B59DBE6C7B", "Show Warnings"));

	// Create ClearLogButton (no padding on slot)
	ClearLogButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("ClearLogButton"));
	ClearLogButton->SetVisibility(ESlateVisibility::Visible);
	HorizontalBox_2->AddChild(ClearLogButton);
	Image_6 = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("Image_6"));
	ConfigureFilterButton(ClearLogButton, Image_6, *TurboTwinIcons::Action::Delete(), CustomSlateStyles::_Red,
		NSLOCTEXT("", "3A9DA34C404667E94D57CF9D709AEA62", "Clear Log"));

	// Adjust ClearLogButton slot padding (no right padding)
	if (UHorizontalBoxSlot* ClearButtonSlot = Cast<UHorizontalBoxSlot>(ClearLogButton->Slot))
	{
		ClearButtonSlot->SetPadding(FMargin(0.0f));
	}

	// Create HorizontalBox_71 (empty spacer)
	HorizontalBox_71 = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("HorizontalBox_71"));
	HorizontalBox_71->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	LogPane->AddChild(HorizontalBox_71);

	// Configure HorizontalBox_71 slot - Size: Automatic
	if (UHorizontalBoxSlot* HBox71Slot = Cast<UHorizontalBoxSlot>(HorizontalBox_71->Slot))
	{
		HBox71Slot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		HBox71Slot->SetPadding(FMargin(0.0f));
		HBox71Slot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		HBox71Slot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
	}

	// Create LogListWidget
	LogListWidget = WidgetTree->ConstructWidget<ULogListWidget>(ULogListWidget::StaticClass(), TEXT("LogListWidget"));
	LogListWidget->SetVisibility(ESlateVisibility::Visible);
	VerticalBox_0->AddChild(LogListWidget);

	// Configure LogListWidget slot - Size: Fill, Padding: (1, 1, 1, 1)
	if (UVerticalBoxSlot* LogListSlot = Cast<UVerticalBoxSlot>(LogListWidget->Slot))
	{
		LogListSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		LogListSlot->SetPadding(FMargin(1.0f, 1.0f, 1.0f, 1.0f));
		LogListSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		LogListSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
	}
}

void ULogProgrammaticWidget::ConfigureFilterButton(UButton* Button, UImage* Icon, const FSlateBrush& IconBrush, const FLinearColor& IconColor, const FText& TooltipText)
{
	if (!Button || !Icon)
	{
		return;
	}

	// Configure button slot - Size: Fill, Padding: (0, 0, 3, 0) (except ClearLogButton)
	if (UHorizontalBoxSlot* ButtonSlot = Cast<UHorizontalBoxSlot>(Button->Slot))
	{
		ButtonSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		ButtonSlot->SetPadding(FMargin(0.0f, 0.0f, 3.0f, 0.0f));
		ButtonSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		ButtonSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
	}

	// Set button tooltip
	Button->SetToolTipText(TooltipText);

	// Set button style using StyleLibrary
	Button->SetStyle(UStyleLibrary::GetLogFilterButtonStyle(false));

	// Add icon image to button
	Button->AddChild(Icon);
	Icon->SetVisibility(ESlateVisibility::Visible);

	// Configure icon slot
	if (UButtonSlot* IconSlot = Cast<UButtonSlot>(Icon->Slot))
	{
		IconSlot->SetPadding(FMargin(4.0f, 4.0f, 4.0f, 4.0f));
		IconSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Center);
		IconSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
	}

	Icon->SetBrush(TurboTwinIcons::Sized(&IconBrush, FVector2D(12.0f, 12.0f)));
	Icon->SetDesiredSizeOverride(FVector2D(12.0f, 12.0f));
	Icon->SetColorAndOpacity(IconColor);
}

void ULogProgrammaticWidget::UpdateFilterButtonStyles()
{
	// Update all filter buttons based on their active state
	if (AllFilterButton)
	{
		AllFilterButton->SetStyle(UStyleLibrary::GetLogFilterButtonStyle(!bIsLogFilterActivated));
	}
	if (RegularFilterButton)
	{
		RegularFilterButton->SetStyle(UStyleLibrary::GetLogFilterButtonStyle(bIsRegularButtonActive));
	}
	if (SuccessFilterButton)
	{
		SuccessFilterButton->SetStyle(UStyleLibrary::GetLogFilterButtonStyle(bIsSuccessButtonActive));
	}
	if (ErrorFilterButton)
	{
		ErrorFilterButton->SetStyle(UStyleLibrary::GetLogFilterButtonStyle(bIsErrorButtonActive));
	}
	if (WarningFilterButton)
	{
		WarningFilterButton->SetStyle(UStyleLibrary::GetLogFilterButtonStyle(bIsWarningButtonActive));
	}
	if (ClearLogButton)
	{
		ClearLogButton->SetStyle(UStyleLibrary::GetLogFilterButtonStyle(false));
	}
}

void ULogProgrammaticWidget::HandleAllFilterButtonClicked()
{
	// Reset all filters - show all messages
	bIsLogFilterActivated = false;
	bIsWarningButtonActive = false;
	bIsErrorButtonActive = false;
	bIsSuccessButtonActive = false;
	bIsRegularButtonActive = false;

	// Update LogFilter
	LogFilter.IsDefaultVisible = true;
	LogFilter.IsErrorVisible = true;
	LogFilter.IsWarningVisible = true;
	LogFilter.IsSuccessVisible = true;

	UpdateFilterButtonStyles();

	// Propagate filter to all LogInterface widgets
	MakeLogFilterInterfaceCall();
}

void ULogProgrammaticWidget::HandleRegularFilterButtonClicked()
{
	// Toggle button state first
	bIsRegularButtonActive = !bIsRegularButtonActive;

	// Set bIsLogFilterActivated based on whether button became active or inactive
	if (bIsRegularButtonActive)
	{
		// Button toggled ON - filter is now activated
		bIsLogFilterActivated = true;
	}
	else
	{
		// Button toggled OFF - check if ANY other filter is still active (selection node OR logic)
		bIsLogFilterActivated = bIsWarningButtonActive || bIsRegularButtonActive || bIsErrorButtonActive || bIsSuccessButtonActive;
	}

	// Update only this button's LogFilter value
	LogFilter.IsDefaultVisible = bIsRegularButtonActive;

	UpdateFilterButtonStyles();

	// Propagate filter to all LogInterface widgets
	MakeLogFilterInterfaceCall();
}

void ULogProgrammaticWidget::HandleSuccessFilterButtonClicked()
{
	// Toggle button state first
	bIsSuccessButtonActive = !bIsSuccessButtonActive;

	// Set bIsLogFilterActivated based on whether button became active or inactive
	if (bIsSuccessButtonActive)
	{
		// Button toggled ON - filter is now activated
		bIsLogFilterActivated = true;
	}
	else
	{
		// Button toggled OFF - check if ANY other filter is still active (selection node OR logic)
		bIsLogFilterActivated = bIsWarningButtonActive || bIsRegularButtonActive || bIsErrorButtonActive || bIsSuccessButtonActive;
	}

	// Update only this button's LogFilter value
	LogFilter.IsSuccessVisible = bIsSuccessButtonActive;

	UpdateFilterButtonStyles();

	// Propagate filter to all LogInterface widgets
	MakeLogFilterInterfaceCall();
}

void ULogProgrammaticWidget::HandleErrorFilterButtonClicked()
{
	// Toggle button state first
	bIsErrorButtonActive = !bIsErrorButtonActive;

	// Set bIsLogFilterActivated based on whether button became active or inactive
	if (bIsErrorButtonActive)
	{
		// Button toggled ON - filter is now activated
		bIsLogFilterActivated = true;
	}
	else
	{
		// Button toggled OFF - check if ANY other filter is still active (selection node OR logic)
		bIsLogFilterActivated = bIsWarningButtonActive || bIsRegularButtonActive || bIsErrorButtonActive || bIsSuccessButtonActive;
	}

	// Update only this button's LogFilter value
	LogFilter.IsErrorVisible = bIsErrorButtonActive;

	UpdateFilterButtonStyles();

	// Propagate filter to all LogInterface widgets
	MakeLogFilterInterfaceCall();
}

void ULogProgrammaticWidget::HandleWarningFilterButtonClicked()
{
	// Toggle button state first
	bIsWarningButtonActive = !bIsWarningButtonActive;

	// Set bIsLogFilterActivated based on whether button became active or inactive
	if (bIsWarningButtonActive)
	{
		// Button toggled ON - filter is now activated
		bIsLogFilterActivated = true;
	}
	else
	{
		// Button toggled OFF - check if ANY other filter is still active (selection node OR logic)
		bIsLogFilterActivated = bIsWarningButtonActive || bIsRegularButtonActive || bIsErrorButtonActive || bIsSuccessButtonActive;
	}

	// Update only this button's LogFilter value
	LogFilter.IsWarningVisible = bIsWarningButtonActive;

	UpdateFilterButtonStyles();

	// Propagate filter to all LogInterface widgets
	MakeLogFilterInterfaceCall();
}

void ULogProgrammaticWidget::HandleClearLogButtonClicked()
{
	// Button click simply calls the local ClearLog function (same as BP: On Clicked → Clear Log)
	// Both "Event Clear Log" (custom event) and "Event ClearLog" (interface) share the same implementation
	ClearLog_Implementation();
}

void ULogProgrammaticWidget::HandleSearchTextChanged(const FText& InText)
{
	// Select which LogFilter to use based on bIsLogFilterActivated (mirrors MakeLogFilterInterfaceCall logic)
	FLogFilter FilterToUse;
	if (bIsLogFilterActivated)
	{
		// Use the member variable LogFilter (with current filter states)
		FilterToUse = LogFilter;
	}
	else
	{
		// Make a fresh LogFilter with all visibility = true (show all)
		FilterToUse.IsDefaultVisible = true;
		FilterToUse.IsErrorVisible = true;
		FilterToUse.IsWarningVisible = true;
		FilterToUse.IsSuccessVisible = true;
	}

	// Forward search to all LogInterface implementations
	TArray<UUserWidget*> FoundWidgets;
	UWidgetBlueprintLibrary::GetAllWidgetsWithInterface(this, FoundWidgets, ULogInterface::StaticClass(), false);
	for (UUserWidget* Widget : FoundWidgets)
	{
		ILogInterface::Execute_SearchRequested(Widget, InText, FilterToUse);
	}
}

void ULogProgrammaticWidget::UpdateIndicatorCounter(ELogMessageType MessageType)
{
	switch (MessageType)
	{
	case ELogMessageType::Warning:
		WarningCounter++;
		WarningCountUpdateRequested.Broadcast(WarningCounter);
		break;

	case ELogMessageType::Error:
		ErrorCounter++;
		ErrorCountUpdateRequested.Broadcast(ErrorCounter);
		break;

	default:
		break;
	}
}

void ULogProgrammaticWidget::AddTextToLog(const FText& Text, ELogMessageType MessageType, bool bUpdateLogEntries)
{
	// Create log entry
	FLogEntry NewEntry;
	NewEntry.MessageText = Text.ToString();
	NewEntry.MessageType = MessageType;

	// Only add to entries array if bUpdateLogEntries is true
	if (bUpdateLogEntries)
	{
		LogEntries.Add(NewEntry);
	}

	// Add to log list widget
	if (LogListWidget)
	{
		LogListWidget->AddEntryToLogList(NewEntry);
	}

	// Update indicator counter
	UpdateIndicatorCounter(MessageType);

	// Broadcast new message signal
	NewMessageAddedSignal.Broadcast();
}

// ILogInterface Implementation
void ULogProgrammaticWidget::LogMessage_Implementation(const FString& MessageText, ELogMessageType MessageType)
{
	AddTextToLog(FText::FromString(MessageText), MessageType, true);
}

void ULogProgrammaticWidget::ClearLog_Implementation()
{
	// Clear the log list widget
	if (LogListWidget)
	{
		LogListWidget->ClearListItems();
	}

	// Clear log entries
	LogEntries.Empty();

	// Clear counters
	WarningCounter = 0;
	ErrorCounter = 0;

	// Broadcast counter update delegates (from image: Call Warning Count Update Requested, Call Error Count Update Requested)
	WarningCountUpdateRequested.Broadcast(WarningCounter);
	ErrorCountUpdateRequested.Broadcast(ErrorCounter);
}

void ULogProgrammaticWidget::SetLogFilter_Implementation(FLogFilter InLogFilter)
{
	LogFilter = InLogFilter;

	// Update button states based on filter
	bIsRegularButtonActive = InLogFilter.IsDefaultVisible;
	bIsSuccessButtonActive = InLogFilter.IsSuccessVisible;
	bIsErrorButtonActive = InLogFilter.IsErrorVisible;
	bIsWarningButtonActive = InLogFilter.IsWarningVisible;

	// Check if any filter is active
	bIsLogFilterActivated = bIsRegularButtonActive || bIsSuccessButtonActive || bIsErrorButtonActive || bIsWarningButtonActive;

	UpdateFilterButtonStyles();

	// Clear the list and rebuild with filtered entries
	if (LogListWidget)
	{
		LogListWidget->ClearListItems();
	}

	// Loop through entries and set visibility, then add visible entries
	for (FLogEntry& Entry : LogEntries)
	{
		// Determine visibility based on message type and filter
		bool bVisible = false;
		switch (Entry.MessageType)
		{
		case ELogMessageType::Default:
			bVisible = InLogFilter.IsDefaultVisible;
			break;
		case ELogMessageType::Success:
			bVisible = InLogFilter.IsSuccessVisible;
			break;
		case ELogMessageType::Warning:
			bVisible = InLogFilter.IsWarningVisible;
			break;
		case ELogMessageType::Error:
			bVisible = InLogFilter.IsErrorVisible;
			break;
		default:
			bVisible = InLogFilter.IsDefaultVisible;
			break;
		}

		Entry.IsVisibleInList = bVisible;

		// Add visible entries to the list
		if (bVisible && LogListWidget)
		{
			LogListWidget->AddEntryToLogList(Entry);
		}
	}
}

void ULogProgrammaticWidget::SearchRequested_Implementation(const FText& SearchText, const FLogFilter& InLogFilter)
{
	LogFilter = InLogFilter;

	// Clear the list and rebuild with filtered entries
	if (LogListWidget)
	{
		LogListWidget->ClearListItems();
	}

	const FString SearchString = SearchText.ToString().ToLower();
	const bool bHasSearchText = !SearchString.IsEmpty();

	// Loop through entries and determine visibility based on filter AND search text
	for (FLogEntry& Entry : LogEntries)
	{
		// First check message type filter
		bool bTypeVisible = false;
		switch (Entry.MessageType)
		{
		case ELogMessageType::Default:
			bTypeVisible = InLogFilter.IsDefaultVisible;
			break;
		case ELogMessageType::Success:
			bTypeVisible = InLogFilter.IsSuccessVisible;
			break;
		case ELogMessageType::Warning:
			bTypeVisible = InLogFilter.IsWarningVisible;
			break;
		case ELogMessageType::Error:
			bTypeVisible = InLogFilter.IsErrorVisible;
			break;
		default:
			bTypeVisible = InLogFilter.IsDefaultVisible;
			break;
		}

		// Then check search text (case-insensitive contains)
		bool bSearchVisible = true;
		if (bHasSearchText)
		{
			bSearchVisible = Entry.MessageText.ToLower().Contains(SearchString);
		}

		// Entry is visible only if both conditions pass
		Entry.IsVisibleInList = bTypeVisible && bSearchVisible;

		// Add visible entries to the list
		if (Entry.IsVisibleInList && LogListWidget)
		{
			LogListWidget->AddEntryToLogList(Entry);
		}
	}
}

void ULogProgrammaticWidget::ToggleLogPaneVisibility()
{
	// Simply broadcast the delegate - listeners handle the visibility
	LogPaneVisibilityToggleRequested.Broadcast();
}

void ULogProgrammaticWidget::MakeLogFilterInterfaceCall()
{
	// Select which LogFilter to use based on bIsLogFilterActivated
	FLogFilter FilterToUse;
	if (bIsLogFilterActivated)
	{
		// Option 1: Use the member variable LogFilter (with current filter states)
		FilterToUse = LogFilter;
	}
	else
	{
		// Option 0: Make a fresh LogFilter with all visibility = true (show all)
		FilterToUse.IsDefaultVisible = true;
		FilterToUse.IsErrorVisible = true;
		FilterToUse.IsWarningVisible = true;
		FilterToUse.IsSuccessVisible = true;
	}

	// Find all widgets implementing LogInterface and call SetLogFilter on them
	TArray<UUserWidget*> FoundWidgets;
	UWidgetBlueprintLibrary::GetAllWidgetsWithInterface(this, FoundWidgets, ULogInterface::StaticClass(), false);
	for (UUserWidget* Widget : FoundWidgets)
	{
		ILogInterface::Execute_SetLogFilter(Widget, FilterToUse);
	}
}

TArray<FLogEntry> ULogProgrammaticWidget::GetLogEntries() const
{
	return LogEntries;
}

void ULogProgrammaticWidget::PopulateLog(const TArray<FLogEntry>& InLogEntries)
{
	// Clear existing entries
	LogEntries.Empty();
	WarningCounter = 0;
	ErrorCounter = 0;

	if (LogListWidget)
	{
		LogListWidget->ClearListItems();
	}

	// Add all provided entries
	for (const FLogEntry& Entry : InLogEntries)
	{
		LogEntries.Add(Entry);

		if (LogListWidget)
		{
			LogListWidget->AddEntryToLogList(Entry);
		}

		// Update counters
		if (Entry.MessageType == ELogMessageType::Warning)
		{
			WarningCounter++;
		}
		else if (Entry.MessageType == ELogMessageType::Error)
		{
			ErrorCounter++;
		}
	}

	// Broadcast counter updates
	WarningCountUpdateRequested.Broadcast(WarningCounter);
	ErrorCountUpdateRequested.Broadcast(ErrorCounter);
}
