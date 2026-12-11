// Copyright 2026 Arvikasoft.

#include "UI/Widgets/ClusterExpandedGridWidget.h"
#include "UI/Widgets/ClusterGridItemWidget.h"
#include "UI/Helpers/ModelColor.h"
#include "Clustering/TwinIconClusterManager.h"
#include "Clustering/TwinIconClusterTypes.h"
#include "Helpers/STDBHelperUtilities.h"
#include "STDBFunctionLibrary.h"
#include "TurboTwinSubsystem.h"
#include "ModuleBindings/TTcSpacetimeDBClient.g.h"
#include "ModuleBindings/Tables/TTcDigitalTwinTable.g.h"
#include "Engine/Engine.h"
#include "Styles/CustomSlateStyles.h"
#include "TwinActor.h"
#include "Widgets/TwinIconWidget.h"
#include "Components/WidgetComponent.h"
#include "Components/Border.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/TextBlock.h"
#include "Components/EditableTextBox.h"
#include "Components/ScrollBox.h"
#include "Components/ScrollBoxSlot.h"
#include "Components/SizeBox.h"
#include "Blueprint/WidgetTree.h"

UClusterExpandedGridWidget::UClusterExpandedGridWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

void UClusterExpandedGridWidget::PopulateFromCluster(const FTwinCluster& Cluster, UTwinIconClusterManager* Manager)
{
	ClusterManager = Manager;

	TArray<FEntry> NewEntries;
	NewEntries.Reserve(Cluster.Members.Num());
	for (const TObjectPtr<AMarkerActor>& Member : Cluster.Members)
	{
		if (ATwinActor* Twin = Cast<ATwinActor>(Member.Get()))
		{
			NewEntries.Add({ Twin->GetTwinId(), Twin->GetModelId(), Twin, FString() });
		}
		else if (Member)
		{
			// A non-twin marker (globe project pin) lists by its own label and picks itself
			// (NotifyMarkerListPicked); the right-click path stays twin-only.
			NewEntries.Add({ Member->GetMarkerId(), FString(), nullptr, FString(), Member->GetMarkerLabel(), Member.Get() });
		}
	}
	SetEntries(MoveTemp(NewEntries));
}

void UClusterExpandedGridWidget::PopulateFromAllTwins()
{
	ClusterManager = nullptr;

	// Every twin row in the core cache, not the actor registry: twins without a
	// location are never spawned but still carry properties and telemetry.
	TArray<FEntry> NewEntries;
	UTTcDbConnection* Conn = FSTDBHelperUtilities::GetCoreConnection();
	UTurboTwinSubsystem* TwinSub = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr;
	if (Conn && Conn->Db && Conn->Db->DigitalTwin)
	{
		// One registry snapshot, not GetTwinActorInSceneById per row: that scans
		// every actor in the world, O(n^2) and a multi-second stall at 10k twins.
		TMap<FString, ATwinActor*> ActorsById;
		if (TwinSub)
		{
			TArray<ATwinActor*> Actors;
			TwinSub->GetRegisteredTwinActors(GetWorld(), Actors);
			ActorsById.Reserve(Actors.Num());
			for (ATwinActor* Actor : Actors)
			{
				ActorsById.Add(Actor->GetTwinId(), Actor);
			}
		}

		const TArray<FTTcDigitalTwinType> Rows = Conn->Db->DigitalTwin->Iter();
		NewEntries.Reserve(Rows.Num());
		for (const FTTcDigitalTwinType& Row : Rows)
		{
			ATwinActor* const* Twin = ActorsById.Find(Row.TwinId);
			NewEntries.Add({ Row.TwinId, Row.Dtmi, Twin ? *Twin : nullptr, FString() });
		}
	}
	SetEntries(MoveTemp(NewEntries));
}

void UClusterExpandedGridWidget::SetEntries(TArray<FEntry>&& InEntries)
{
	// Force-build the widget tree if it hasn't been built yet
	// (populate is called before AddToViewport triggers RebuildWidget)
	if (!bWidgetTreeBuilt)
	{
		BuildWidgetTree();
		bWidgetTreeBuilt = true;
	}

	// Search index: name + id resolved once, so a keystroke is a plain substring scan.
	Entries = MoveTemp(InEntries);
	for (FEntry& Entry : Entries)
	{
		const FString Label = (Entry.Label.IsEmpty()
			? UClusterGridItemWidget::ResolveLabel(Entry.TwinId, Entry.Twin.Get())
			: Entry.Label).ToString();
		Entry.SearchKey = (Label + TEXT("\n") + Entry.TwinId).ToLower();
	}
	Entries.Sort([](const FEntry& A, const FEntry& B) { return A.SearchKey < B.SearchKey; });

	if (HeaderText)
	{
		HeaderText->SetText(FText::Format(
			NSLOCTEXT("ClusterGrid", "Header", "{0} Twins"),
			FText::AsNumber(Entries.Num())));
	}

	CurrentFilter.Reset();
	if (FilterTextBox)
	{
		FilterTextBox->SetText(FText::GetEmpty());
	}
	RefreshRows();

	// Focus the filter field after populating
	if (FilterTextBox)
	{
		FilterTextBox->SetKeyboardFocus();
	}
}

FLinearColor UClusterExpandedGridWidget::ComputeItemColor(const FEntry& Entry, const FVector& CamLoc) const
{
	// Color by DTMI (matching the webclient graph + in-world marker tint), with
	// the cluster manager's distance alpha so far twins still appear faded.
	FLinearColor DistanceColor = FLinearColor::White;
	ATwinActor* Twin = Entry.Twin.Get();
	const UTwinIconClusterManager* Manager = ClusterManager.Get();
	if (Manager && Twin)
	{
		const float Dist = Twin->ActorUI
			? FVector::Distance(CamLoc, Twin->ActorUI->GetComponentLocation())
			: FVector::Distance(CamLoc, Twin->GetActorLocation());
		if (Dist > Manager->FarDistanceThreshold)
			DistanceColor = Manager->FarIconColor;
		else if (Dist < Manager->CloseDistanceThreshold)
			DistanceColor = Manager->CloseIconColor;
		else
			DistanceColor = Manager->MidIconColor;
	}

	FString Dtmi = Entry.Dtmi;
	if (Dtmi.IsEmpty())
	{
		Dtmi = USTDBFunctionLibrary::GetTwinDtmi(Entry.TwinId);
	}
	if (!Dtmi.IsEmpty() && Dtmi != TEXT("Model not found!"))
	{
		const FModelColor ModelColor = FModelColor::Generate(Dtmi, FModelColor::ResolveParentDtmi(Dtmi), /*bDark*/ true);
		return FLinearColor(ModelColor.Bg.R, ModelColor.Bg.G, ModelColor.Bg.B, DistanceColor.A);
	}
	return DistanceColor;
}

void UClusterExpandedGridWidget::RefreshRows()
{
	APlayerController* PC = GetOwningPlayer();
	if (!PC || !ItemListBox) return;

	FVector CamLoc;
	FRotator CamRot;
	PC->GetPlayerViewPoint(CamLoc, CamRot);

	int32 Matches = 0;
	for (const FEntry& Entry : Entries)
	{
		if (!CurrentFilter.IsEmpty() && !Entry.SearchKey.Contains(CurrentFilter))
		{
			continue;
		}

		const int32 RowIndex = Matches++;
		if (RowIndex >= MaxRows)
		{
			continue; // keep counting for the footer
		}

		// Grow the pool on demand, never past MaxRows.
		if (RowIndex == GridItems.Num())
		{
			UClusterGridItemWidget* NewItem = CreateWidget<UClusterGridItemWidget>(PC, UClusterGridItemWidget::StaticClass());
			NewItem->OnItemClicked.BindUObject(this, &UClusterExpandedGridWidget::HandleItemClicked);
			ItemListBox->AddChild(NewItem);
			if (UVerticalBoxSlot* RowSlot = Cast<UVerticalBoxSlot>(NewItem->Slot))
			{
				RowSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
				RowSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 1.0f));
			}
			GridItems.Add(NewItem);
		}

		ATwinActor* Twin = Entry.Twin.Get();
		UClusterGridItemWidget* Item = GridItems[RowIndex];
		if (AMarkerActor* Marker = Entry.Marker.Get())
		{
			Item->SetMarker(Marker);
		}
		else
		{
			Item->SetTwin(Entry.TwinId, Twin, Entry.Label);
		}
		Item->SetItemColor(ComputeItemColor(Entry, CamLoc));
		// The disabled check (AddRelationshipTool) is actor-based: an actor-less
		// twin cannot be its target at all.
		Item->SetDisabledVisual(IsItemDisabledCheck.IsBound() && (!Twin || IsItemDisabledCheck.Execute(Twin)));
		Item->SetVisibility(ESlateVisibility::Visible);
	}

	for (int32 i = FMath::Min(Matches, MaxRows); i < GridItems.Num(); ++i)
	{
		GridItems[i]->SetVisibility(ESlateVisibility::Collapsed);
	}

	if (FooterText)
	{
		FooterText->SetText(FText::Format(
			NSLOCTEXT("ClusterGrid", "Truncated", "Showing {0} of {1} matches, type to narrow"),
			FText::AsNumber(MaxRows), FText::AsNumber(Matches)));
		FooterText->SetVisibility(Matches > MaxRows ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}

	if (ScrollBox)
	{
		ScrollBox->ScrollToStart();
	}
}

void UClusterExpandedGridWidget::HandleItemClicked()
{
	// One click picks and dismisses, in both the cluster popup and the search.
	if (UTwinIconClusterManager* Manager = ClusterManager.Get())
	{
		Manager->CollapseExpandedCluster();
	}
	OnTwinPicked.ExecuteIfBound();
}

TSharedRef<SWidget> UClusterExpandedGridWidget::RebuildWidget()
{
	if (!bWidgetTreeBuilt)
	{
		BuildWidgetTree();
		bWidgetTreeBuilt = true;
	}
	return Super::RebuildWidget();
}

void UClusterExpandedGridWidget::NativeOnMouseEnter(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	Super::NativeOnMouseEnter(InGeometry, InMouseEvent);
	OnPopupMouseEnter.ExecuteIfBound();
}

void UClusterExpandedGridWidget::NativeOnMouseLeave(const FPointerEvent& InMouseEvent)
{
	Super::NativeOnMouseLeave(InMouseEvent);
	OnPopupMouseLeave.ExecuteIfBound();
}

void UClusterExpandedGridWidget::BuildWidgetTree()
{
	// Background border — match dialog styling with rounded corners and border outline
	BackgroundBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("BackgroundBorder"));
	{
		FSlateBrush BgBrush;
		BgBrush.DrawAs = ESlateBrushDrawType::RoundedBox;
		BgBrush.TintColor = FSlateColor(CustomSlateStyles::_DialogBackgroundColor);
		BgBrush.OutlineSettings.CornerRadii = FVector4(6.0f, 6.0f, 6.0f, 6.0f);
		BgBrush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
		BgBrush.OutlineSettings.Color = CustomSlateStyles::_DialogBorderColor;
		BgBrush.OutlineSettings.Width = 1.0f;
		BackgroundBorder->Background = BgBrush;
	}
	BackgroundBorder->SetBrushColor(FLinearColor::White);
	BackgroundBorder->SetPadding(FMargin(6.0f));
	WidgetTree->RootWidget = BackgroundBorder;

	// Vertical box for header + filter + grid
	ContentBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("ContentBox"));
	BackgroundBorder->AddChild(ContentBox);

	// Header text ("6 Twins")
	HeaderText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("HeaderText"));
	HeaderText->SetText(FText::FromString(TEXT("Twins")));
	HeaderText->SetColorAndOpacity(FSlateColor(FLinearColor(0.8f, 0.8f, 0.8f, 1.0f)));
	ContentBox->AddChild(HeaderText);

	if (UVerticalBoxSlot* HeaderSlot = Cast<UVerticalBoxSlot>(HeaderText->Slot))
	{
		HeaderSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 4.0f));
	}

	{
		FSlateFontInfo HeaderFont = CustomSlateStyles::_LabelFont9();
		HeaderFont.TypefaceFontName = FName(TEXT("Bold"));
		HeaderText->SetFont(HeaderFont);
	}

	// Filter text field — use the project's standard text box style
	FilterTextBox = WidgetTree->ConstructWidget<UEditableTextBox>(UEditableTextBox::StaticClass(), TEXT("FilterTextBox"));
	FilterTextBox->SetHintText(NSLOCTEXT("ClusterGrid", "FilterHint", "Filter by name..."));
	ContentBox->AddChild(FilterTextBox);

	if (UVerticalBoxSlot* FilterSlot = Cast<UVerticalBoxSlot>(FilterTextBox->Slot))
	{
		FilterSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 4.0f));
	}

	// Apply standard text box style, then compact it for the popup context
	FilterTextBox->WidgetStyle = CustomSlateStyles::_TextBoxStyle();
	FilterTextBox->WidgetStyle.SetPadding(FMargin(4.0f, 2.0f));
	FilterTextBox->WidgetStyle.TextStyle.SetFont(CustomSlateStyles::_LabelFont8());

	FilterTextBox->OnTextChanged.AddDynamic(this, &UClusterExpandedGridWidget::HandleFilterTextChanged);

	// Height-capped scroll area: without the cap the popup's desired size grows
	// with the member count and a big cluster extends past the bottom of the
	// screen; capping it here is what makes the scrollbar actually engage.
	// MinDesiredWidth keeps the filter box and rows readable on short names.
	ScrollSizeBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("ScrollSizeBox"));
	ScrollSizeBox->SetMaxDesiredHeight(380.0f);
	ScrollSizeBox->SetMinDesiredWidth(220.0f);
	ContentBox->AddChild(ScrollSizeBox);

	if (UVerticalBoxSlot* ScrollSlot = Cast<UVerticalBoxSlot>(ScrollSizeBox->Slot))
	{
		ScrollSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}

	ScrollBox = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("ScrollBox"));
	ScrollSizeBox->AddChild(ScrollBox);

	// Vertical list of twin rows inside the scroll box
	ItemListBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("ItemListBox"));
	ScrollBox->AddChild(ItemListBox);

	// "Showing 100 of N matches": only visible when the row cap truncates.
	FooterText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("FooterText"));
	FooterText->SetColorAndOpacity(FSlateColor(FLinearColor(0.6f, 0.6f, 0.6f, 1.0f)));
	FooterText->SetFont(CustomSlateStyles::_LabelFont7());
	FooterText->SetVisibility(ESlateVisibility::Collapsed);
	ContentBox->AddChild(FooterText);

	if (UVerticalBoxSlot* FooterSlot = Cast<UVerticalBoxSlot>(FooterText->Slot))
	{
		FooterSlot->SetPadding(FMargin(0.0f, 4.0f, 0.0f, 0.0f));
	}
}

void UClusterExpandedGridWidget::HandleFilterTextChanged(const FText& Text)
{
	CurrentFilter = Text.ToString().TrimStartAndEnd().ToLower();
	RefreshRows();
}
