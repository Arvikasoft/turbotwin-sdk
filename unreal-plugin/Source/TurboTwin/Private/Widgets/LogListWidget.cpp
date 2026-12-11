// Copyright 2026 Arvikasoft.


#include "Widgets/LogListWidget.h"
#include "Engine/Font.h"

ULogListWidget::ULogListWidget(const FObjectInitializer& ObjectInitializer)
{
    _ConsolasFont = LoadObject<UFont>(nullptr, TEXT("/Engine/EngineFonts/DroidSansMono.DroidSansMono"));
    _FontInfo = FSlateFontInfo(_ConsolasFont, _FontSize, FName("Default"), FFontOutlineSettings());
    if (!_ConsolasFont)
    {
        _FontInfo = FSlateFontInfo();
    }
    _WhiteBrush.TintColor = FLinearColor(1.0f, 1.0f, 1.0f, 0.02f);
    _WhiteBrush.SetResourceObject(nullptr);
}

FColor ULogListWidget::GetMessageColorFromType(TEnumAsByte<ELogMessageType> MessageType)
{
    switch (MessageType)
    {
        case (ELogMessageType::Default): { return _DefaultColor; }
        case (ELogMessageType::Success): { return _SuccessColor; }
        case (ELogMessageType::Warning): { return _WarningColor; }
        case (ELogMessageType::Error): { return _ErrorColor; }
        default: { return _DefaultColor; }
    }
}

TSharedRef<SWidget> ULogListWidget::RebuildWidget()
{
    _Widget = SNew(SBox)
        .HAlign(HAlign_Fill)
        .VAlign(VAlign_Fill)
        [
            SAssignNew(_ListView, SListView<TSharedPtr<FLogEntry>>)
                .ListItemsSource(&_Entries)
                .SelectionMode(ESelectionMode::None)
                .OnGenerateRow_Lambda([this](TSharedPtr<FLogEntry> Item, const TSharedRef<STableViewBase>& OwnerTable) -> TSharedRef<ITableRow>
                    {
                        return SNew(STableRow<TSharedPtr<FLogEntry>>, OwnerTable)
                            .Padding(0.f)
                            [
                                SNew(SVerticalBox)
                                    + SVerticalBox::Slot()
                                    .Padding(FMargin(3.f))
                                    [
                                        SNew(STextBlock)
                                            .ColorAndOpacity(GetMessageColorFromType(Item->MessageType))
                                            .Font(_FontInfo)
                                            .Text(FText::FromString(Item->MessageText))
                                            .AutoWrapText(true)
                                    ]
                                    + SVerticalBox::Slot()
                                    .HAlign(HAlign_Fill)
                                    .VAlign(VAlign_Bottom)
                                    .Padding(FMargin(0.f))
                                    .AutoHeight()
                                    [
                                        SNew(SBox)
                                            .HeightOverride(1.0f)
                                            [
                                                SNew(SBorder)
                                                    .BorderImage(&_WhiteBrush)
                                            ]
                                    ]
                            ];
                    })
        ];
    return _Widget.ToSharedRef();
}

void ULogListWidget::AddEntryToLogList(FLogEntry LogEntry)
{
    _Entries.Add(MakeShareable(new FLogEntry(LogEntry)));
    if (_ListView)
    {
        _ListView->RequestListRefresh();
        _ListView->ScrollToBottom();
    }
}

void ULogListWidget::ClearListItems()
{
    _Entries.Empty();
    if (_ListView)
    {
        _ListView->RequestListRefresh();
    }
}

void ULogListWidget::ReleaseSlateResources(bool bReleaseChildren)
{
    Super::ReleaseSlateResources(bReleaseChildren);
    _Widget.Reset();
}
