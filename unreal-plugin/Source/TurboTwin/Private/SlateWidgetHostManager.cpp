// Copyright 2026 Arvikasoft.

#include "SlateWidgetHostManager.h"
#include "GenericUtilityFunctions.h"
#include "Handlers/LogHandler.h"
#include "TwinActor.h"
#include "UI/Widgets/TwinManagerProgrammaticWidget.h"
#include "UI/Widgets/DesignTwinEditingProgrammaticWidget.h"
#include "UI/Widgets/TwinManagerCoreProgrammaticWidget.h"
#include "Blueprint/UserWidget.h"
#include "Widgets/Layout/SBox.h"
#include "Engine/Engine.h"

USlateWidgetHostManager* USlateWidgetHostManager::Instance = nullptr;

USlateWidgetHostManager* USlateWidgetHostManager::Get()
{
	if (!Instance)
	{
		Instance = NewObject<USlateWidgetHostManager>();
		Instance->AddToRoot(); // Prevent garbage collection
	}
	return Instance;
}

bool USlateWidgetHostManager::IsEditorContext()
{
#if WITH_EDITOR
	if (GIsEditor)
	{
		if (GEngine)
		{
			for (const FWorldContext& WorldContext : GEngine->GetWorldContexts())
			{
				if (WorldContext.WorldType == EWorldType::PIE || WorldContext.WorldType == EWorldType::Game)
				{
					return false; // Playing, so runtime mode
				}
			}
		}
		return true; // Editor, not playing
	}
#endif
	return false; // Runtime
}

bool USlateWidgetHostManager::ShowTwinsPanel()
{
	if (!UMGTwinsWidget && GEngine)
	{
		// Any game, PIE or editor world will do as the CreateWidget context
		for (const FWorldContext& WorldContext : GEngine->GetWorldContexts())
		{
			if (WorldContext.World() && (WorldContext.WorldType == EWorldType::Game ||
				WorldContext.WorldType == EWorldType::PIE || WorldContext.WorldType == EWorldType::Editor))
			{
				UMGTwinsWidget = CreateWidget<UTwinManagerProgrammaticWidget>(WorldContext.World(), UTwinManagerProgrammaticWidget::StaticClass());
				break;
			}
		}
	}
	if (!UMGTwinsWidget)
	{
		return false;
	}

	// TakeWidget builds the UMG tree, so the twin manager's children exist after this
	TSharedRef<SWidget> Widget = UMGTwinsWidget->TakeWidget();

	if (IsEditorContext())
	{
		UGenericUtilityFunctions::SpawnWindow(
			SNew(SBox)
			.MinDesiredWidth(400.0f)
			.MinDesiredHeight(500.0f)
			[
				Widget
			],
			FText::FromString(TEXT("TurboTwin")));
		return true;
	}

	if (RuntimeTwinsContainer.IsValid())
	{
		UGenericUtilityFunctions::RemoveFromViewport(RuntimeTwinsContainer);
		RuntimeTwinsContainer.Reset();
	}

	// Left edge, full height; MaxDesiredHeight makes the panel scroll internally
	RuntimeTwinsContainer = UGenericUtilityFunctions::AddToViewport(
		SNew(SBox)
		.MinDesiredWidth(300.0f)
		.MaxDesiredWidth(400.0f)
		.MaxDesiredHeight(900.0f)
		[
			Widget
		],
		EHorizontalAlignment::HAlign_Left,
		EVerticalAlignment::VAlign_Top,
		FMargin(5.f));
	return true;
}

void USlateWidgetHostManager::ShowNewTwinEditor(const FString& ModelId, ATwinActor* TwinActor)
{
	ShowTwinsPanel();

	UDesignTwinEditingProgrammaticWidget* DesignTwinEditing = UMGTwinsWidget ? UMGTwinsWidget->GetDesignTwinEditing() : nullptr;
	UTwinManagerCoreProgrammaticWidget* TwinManagerCore = DesignTwinEditing ? DesignTwinEditing->GetTwinManagerCore() : nullptr;
	if (!TwinManagerCore)
	{
		Handlers::LogHandler::AddMessageToLog(
			TEXT("[HostManager] ShowNewTwinEditor: twin manager widget not available"),
			ELogMessageType::Warning);
		return;
	}

	// Show the list side, then open the same new twin dialog as the twin list's add buttons
	UMGTwinsWidget->ToggleListVisibility(true);
	DesignTwinEditing->HideEditTwinCore();
	TwinManagerCore->CreateNewTwinWithModel(ModelId, TwinActor);
}
