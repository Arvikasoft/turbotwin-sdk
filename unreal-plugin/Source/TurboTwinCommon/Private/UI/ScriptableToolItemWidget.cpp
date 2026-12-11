// Copyright 2026 Arvikasoft.


#include "UI/ScriptableToolItemWidget.h"
#include "StructsEnums/UIStructsEnums.h"
#include "UI/UiUtilities.h"
#include "Styles/CustomSlateStyles.h"
#include "Styles/TurboTwinIcons.h"
#include "ToolsFrameworkSubsystem.h"
#include "InteractiveToolBuilder.h"
#include "BaseTools/ScriptableModularBehaviorTool.h"


TSharedRef<SWidget> UScriptableToolItemWidget::RebuildWidget()
{
	_Widget = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot()
		[
			SAssignNew(_CheckBox, SCheckBox)
                .Style(&FAppStyle::Get().GetWidgetStyle<FCheckBoxStyle>("ToggleButtonCheckBox"))
                .ToolTipText(FText::FromString(TEXT("Launch ") + ToolItem.ToolDisplayName))
                .OnCheckStateChanged_Lambda([this](ECheckBoxState NewState)
                    {
                        if (UWorld* World = GetWorld())
                        {
                            if (UToolsFrameworkSubsystem* ToolsSubsystem = World->GetSubsystem<UToolsFrameworkSubsystem>())
                            {
                                if (NewState == ECheckBoxState::Checked)
                                {
                                    auto ToolRef = ToolsSubsystem->BeginToolByName(ToolItem.ToolName);
                                    if (ToolRef)
                                    {
                                        for (TObjectIterator<UScriptableToolItemWidget> It; It; ++It)
                                        {
                                            if (!(*It->ToolItem.ToolName == ToolItem.ToolName))
                                            {
                                                (*It)->SetHighlighted(false);
                                            }
                                        }
                                        bool bAcceptCancelType = ToolsSubsystem->IsActiveToolAcceptCancelType();
                                        _OnToolItemClicked.Broadcast(this, ToolRef, ToolItem, bAcceptCancelType);
                                    }
                                }
                                else if (NewState == ECheckBoxState::Unchecked)
                                {
                                    ToolsSubsystem->ShutdownActiveTool();
                                }  
                            }
                        }
                    })
                [
                    SNew(SBox)
                        [
                            SNew(SBox)
                                .HAlign(HAlign_Fill)
                                .VAlign(VAlign_Center)
                                [
                                    SNew(SHorizontalBox)
                                    + SHorizontalBox::Slot()
                                        .AutoWidth()
                                        .Padding(2.f,2.f,6.f,2.f)
                                        [
                                            SNew(SBox)
                                                .HeightOverride(12.f)
                                                .WidthOverride(12.f)
                                                [
                                                    SNew(SImage)
                                                        .Image(TurboTwinIcons::Action::Tool())
                                                        .DesiredSizeOverride(FVector2D(12.f, 12.f))
                                                ]
                                        ]
                                    + SHorizontalBox::Slot()
                                        .VAlign(VAlign_Center)
                                        .FillWidth(1.f)
                                        [
                                            MAKE_TEXTBLOCK_FROM_FSTRING(ToolItem.ToolDisplayName, CustomSlateStyles::_LabelFont8())
                                        ]
                                ]
                        ]
                ]
		];
    if (UWorld* World = GetWorld())
    {
        if (UToolsFrameworkSubsystem* ToolsSubsystem = World->GetSubsystem<UToolsFrameworkSubsystem>())
        {
			// TODO: This is messing up the tools registration elsewhere
            if (ToolItem.bScriptableTool)
            {
                //ToolsSubsystem->RegisterScriptableTool(ToolItem.ToolName, ToolItem.ToolBlueprint);
            }
            else
            {
                //ToolsSubsystem->RegisterTool(ToolItem.ToolName, ToolItem.ToolBuilderClass);
            }
        }
    }
   
	return _Widget.ToSharedRef();
}

void UScriptableToolItemWidget::ReleaseSlateResources(bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);
	_Widget.Reset();
}

void UScriptableToolItemWidget::SetActive(bool Active)
{
    if (UWorld* World = GetWorld())
    {
        if (UToolsFrameworkSubsystem* ToolsSubsystem = World->GetSubsystem<UToolsFrameworkSubsystem>())
        {
            if (Active)
            {
                auto ToolRef = ToolsSubsystem->BeginToolByName(ToolItem.ToolName);
            }
            else
            {
                ToolsSubsystem->ShutdownActiveTool();
            }
        }
    }
}

void UScriptableToolItemWidget::SetHighlighted(bool Highlighted)
{
    if (_CheckBox)
    {
        _CheckBox->SetIsChecked(Highlighted ? ECheckBoxState::Checked : ECheckBoxState::Unchecked);
    }
}
