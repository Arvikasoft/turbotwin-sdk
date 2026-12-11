// Copyright 2026 Arvikasoft.


#include "UI/ScriptableToolCloseButtons.h"
#include "UI/UiUtilities.h"
#include "Styles/CustomSlateStyles.h"
#include "ToolsFramework/Public/ToolsFrameworkSubsystem.h"
#include "UI/ScriptableToolItemWidget.h"

TSharedRef<SWidget> UScriptableToolCloseButtons::RebuildWidget()
{
    _Widget = SNew(SHorizontalBox)
        + SHorizontalBox::Slot()
        [
            SNew(SHorizontalBox)
                .Visibility(AcceptCancelType ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed)
                + SHorizontalBox::Slot()
                [
                    SNew(SButton)
                        .ButtonStyle(&FAppStyle::Get().GetWidgetStyle< FButtonStyle >("PrimaryButton"))
                        .OnClicked_Lambda([this]()->FReply
                            {
                                if (UWorld* World = GetWorld())
                                {
                                    if (UToolsFrameworkSubsystem* ToolsSubsystem = World->GetSubsystem<UToolsFrameworkSubsystem>())
                                    {
                                        ToolsSubsystem->AcceptActiveTool();
                                    }
                                }
                                for (TObjectIterator<UScriptableToolItemWidget> It; It; ++It)
                                {
                                    (*It)->SetHighlighted(false);
                                }
                                OnCloseRequested.Broadcast(AcceptCancelType);
                                return FReply::Handled();
                            }
                        )
                        [
                            MAKE_TEXTBLOCK_FROM_FSTRING(TEXT("Accept"), CustomSlateStyles::_LabelFont8())
                        ]
                ]
                + SHorizontalBox::Slot()
                .Padding(5.f,0,0,0)
                [
                    SNew(SButton)
                        .OnClicked_UObject(this, &UScriptableToolCloseButtons::HandleCancelCompleteClicked)
                        [
                            MAKE_TEXTBLOCK_FROM_FSTRING(TEXT("Cancel"), CustomSlateStyles::_LabelFont8())
                        ]
                ]
        ]
        + SHorizontalBox::Slot()
        [
            SNew(SHorizontalBox) 
                .Visibility(!AcceptCancelType ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed)
                + SHorizontalBox::Slot()
                [
                    SNew(SButton)
                        .ButtonStyle(&FAppStyle::Get().GetWidgetStyle< FButtonStyle >("PrimaryButton"))
                        .OnClicked_UObject(this, &UScriptableToolCloseButtons::HandleCancelCompleteClicked)
                        [
                            MAKE_TEXTBLOCK_FROM_FSTRING(TEXT("Complete"), CustomSlateStyles::_LabelFont8())
                        ]
                ]
        ];
    return _Widget.ToSharedRef();
}

void UScriptableToolCloseButtons::ReleaseSlateResources(bool bReleaseChildren)
{
    Super::ReleaseSlateResources(bReleaseChildren);
    _Widget.Reset();
}

FReply UScriptableToolCloseButtons::HandleCancelCompleteClicked()
{
    if (UWorld* World = GetWorld())
    {
        if (UToolsFrameworkSubsystem* ToolsSubsystem = World->GetSubsystem<UToolsFrameworkSubsystem>())
        {
            ToolsSubsystem->ShutdownActiveTool(EToolShutdownType::Cancel);
        }
    }
    for (TObjectIterator<UScriptableToolItemWidget> It; It; ++It)
    {
		(*It)->SetHighlighted(false);
    }
    OnCloseRequested.Broadcast(AcceptCancelType);
    return FReply::Handled();
}
