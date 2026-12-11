// Copyright 2026 Arvikasoft.

#include "UI/SavedViews/TurboTwinSavedViewsPanelWidget.h"
#include "UI/Styles/TurboTwinThemeLibrary.h"

#include "System/ThumbnailSubsystem.h"
#include "System/TurboTwinSavedViewsSubsystem.h"
#include "Slate/STurboTwinDraggablePanel.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Styling/AppStyle.h"
#include "Styling/CoreStyle.h"
#include "Styles/TurboTwinIcons.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "SavedViewsPanel"

namespace
{
	/** Row thumbnail size: 16:9, the capture's shape. */
	const FVector2D SavedViewsThumbSize(128.0f, 72.0f);

	/** "Unreal, 3 weeks ago" from thumbnail_client and thumbnail_at. Prefixed: unity builds. */
	FText SavedViewsCaptureLine(const FTTcSavedViewType& View)
	{
		if (!View.ThumbnailAt.IsSet())
		{
			return LOCTEXT("NoShot", "No screenshot yet");
		}
		const FString Client = View.ThumbnailClient.IsSet() && View.ThumbnailClient.Value == TEXT("unreal")
			? TEXT("Unreal") : TEXT("Bevy"); // the webclient's words (savedViewCapture.ts captureLabel)
		const FTimespan Age = FDateTime::UtcNow() - View.ThumbnailAt.Value.ToFDateTime();
		FString Ago;
		if (Age.GetTotalMinutes() < 1.0) { Ago = TEXT("just now"); }
		else if (Age.GetTotalHours() < 1.0) { Ago = FString::Printf(TEXT("%d min ago"), FMath::FloorToInt(Age.GetTotalMinutes())); }
		else if (Age.GetTotalDays() < 1.0) { Ago = FString::Printf(TEXT("%d h ago"), FMath::FloorToInt(Age.GetTotalHours())); }
		else if (Age.GetTotalDays() < 14.0) { Ago = FString::Printf(TEXT("%d days ago"), FMath::FloorToInt(Age.GetTotalDays())); }
		else { Ago = FString::Printf(TEXT("%d weeks ago"), FMath::FloorToInt(Age.GetTotalDays() / 7.0)); }
		return FText::FromString(FString::Printf(TEXT("%s, %s"), *Client, *Ago));
	}

	FString SavedViewsFirstLine(const FString& Notes)
	{
		FString First, Rest;
		return Notes.Split(TEXT("\n"), &First, &Rest) ? First : Notes;
	}
}

UTurboTwinSavedViewsPanelWidget::UTurboTwinSavedViewsPanelWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

void UTurboTwinSavedViewsPanelWidget::SetTheme(const FTurboTwinTheme& InTheme)
{
	Theme = InTheme;
	bHasOwnTheme = true;
	SynchronizeProperties();
}

void UTurboTwinSavedViewsPanelWidget::SynchronizeProperties()
{
	Super::SynchronizeProperties();
	UpdateStyles();
	RebuildRows();
}

UTurboTwinSavedViewsSubsystem* UTurboTwinSavedViewsPanelWidget::ResolveSubsystem() const
{
	UWorld* World = GetWorld();
	UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	return GI ? GI->GetSubsystem<UTurboTwinSavedViewsSubsystem>() : nullptr;
}

void UTurboTwinSavedViewsPanelWidget::UpdateStyles()
{
	UTurboTwinThemeLibrary::Resolve(Theme, bHasOwnTheme);
	auto ConfigureRoundedBrush = [](FSlateBrush& Brush, const FLinearColor& Color, float Radius)
	{
		Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
		Brush.TintColor = FSlateColor(Color);
		Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
		Brush.OutlineSettings.CornerRadii = FVector4(Radius, Radius, Radius, Radius);
	};

	CloseButtonStyle = FAppStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder");
	CloseButtonStyle.Normal = FSlateNoResource();
	ConfigureRoundedBrush(CloseButtonStyle.Hovered, Theme.BgHover, 6.0f);
	ConfigureRoundedBrush(CloseButtonStyle.Pressed, Theme.BgActive, 6.0f);
	CloseButtonStyle.NormalForeground = Theme.TextSecondary;
	CloseButtonStyle.HoveredForeground = FLinearColor::White;
	CloseButtonStyle.PressedForeground = FLinearColor::White;

	// Row actions: the close button's look, with a visible resting state.
	RowButtonStyle = CloseButtonStyle;
	ConfigureRoundedBrush(RowButtonStyle.Normal, Theme.BgElevated, 6.0f);

	ConfigureRoundedBrush(PanelBrush, Theme.BgDefault, 6.0f);
	ConfigureRoundedBrush(PlaceholderBrush, Theme.BgElevated, 4.0f);
	TitleBrush = TurboTwinIcons::Sized(TurboTwinIcons::Content::SavedView(), FVector2D(15, 15));
}

TSharedRef<SWidget> UTurboTwinSavedViewsPanelWidget::RebuildWidget()
{
	UpdateStyles();

	TSharedRef<SWidget> Built =
		SNew(STurboTwinDraggablePanel)
		[
			SNew(SOverlay)
			+ SOverlay::Slot()
			[
				SNew(SBorder)
				.BorderImage(&PanelBrush)
				.Padding(FMargin(12, 10))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot()
					.AutoHeight()
					.Padding(0, 0, 24, 8) // right pad clears the absolute close button
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot()
						.AutoWidth()
						.VAlign(VAlign_Center)
						.Padding(FMargin(0, 0, 7, 0))
						[
							SNew(SImage)
							.Image(&TitleBrush)
							.ColorAndOpacity(Theme.TextPrimary)
						]
						+ SHorizontalBox::Slot()
						.FillWidth(1.0f)
						.VAlign(VAlign_Center)
						[
							SNew(STextBlock)
							.Text(LOCTEXT("Title", "Saved views"))
							.Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
							.ColorAndOpacity(Theme.TextPrimary)
						]
					]
					+ SVerticalBox::Slot()
					.AutoHeight()
					[
						SNew(SBox)
						.MinDesiredWidth(340.0f)
						.MaxDesiredHeight(520.0f)
						[
							SNew(SScrollBox)
							+ SScrollBox::Slot()
							[
								SAssignNew(RowsColumn, SVerticalBox)
							]
						]
					]
				]
			]
			+ SOverlay::Slot()
			.HAlign(HAlign_Right)
			.VAlign(VAlign_Top)
			[
				SNew(SButton)
				.OnClicked_UObject(this, &UTurboTwinSavedViewsPanelWidget::HandleClose)
				.ButtonStyle(&CloseButtonStyle)
				.ContentPadding(FMargin(0))
				[
					SNew(SBox)
					.WidthOverride(30.0f)
					.HeightOverride(30.0f)
					.HAlign(HAlign_Center)
					.VAlign(VAlign_Center)
					[
						SNew(SImage)
						.Image(TurboTwinIcons::Action::Remove())
						.ColorAndOpacity(FSlateColor::UseForeground())
					]
				]
			]
		];

	// The text boxes live outside the rebuilt rows, so typing survives a rebuild.
	SAssignNew(NameBox, SEditableTextBox).HintText(LOCTEXT("NameHint", "Name"));
	SAssignNew(NotesBox, SEditableTextBox).HintText(LOCTEXT("NotesHint", "Notes"));

	Built->RegisterActiveTimer(1.0f, FWidgetActiveTimerDelegate::CreateUObject(this, &UTurboTwinSavedViewsPanelWidget::PollChanges));
	RebuildRows();
	return Built;
}

uint32 UTurboTwinSavedViewsPanelWidget::ComputeSignature() const
{
	uint32 Hash = GetTypeHash(UTurboTwinSavedViewsSubsystem::GetStartViewId().Get(0));
	for (const FTTcSavedViewType& View : UTurboTwinSavedViewsSubsystem::GetViews())
	{
		Hash = HashCombine(Hash, GetTypeHash(View.ViewId));
		Hash = HashCombine(Hash, GetTypeHash(View.UpdatedAt.MicrosecondsSinceEpoch));
		Hash = HashCombine(Hash, GetTypeHash(View.ThumbnailPath.IsSet() ? View.ThumbnailPath.Value : FString()));
	}
	if (const UTurboTwinSavedViewsSubsystem* Sub = ResolveSubsystem())
	{
		Hash = HashCombine(Hash, GetTypeHash(Sub->IsBusy()));
		Hash = HashCombine(Hash, GetTypeHash(Sub->GetStatus().ToString()));
	}
	return Hash;
}

EActiveTimerReturnType UTurboTwinSavedViewsPanelWidget::PollChanges(double /*InCurrentTime*/, float /*InDeltaTime*/)
{
	if (ComputeSignature() != LastSignature)
	{
		RebuildRows();
	}
	return EActiveTimerReturnType::Continue;
}

const FSlateBrush* UTurboTwinSavedViewsPanelWidget::ResolveThumbnail(const FString& Path)
{
	if (const TSharedPtr<FSlateBrush>* Found = ThumbnailBrushes.Find(Path))
	{
		return Found->Get();
	}
	UWorld* World = GetWorld();
	UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	UTurboTwinThumbnailSubsystem* Thumbs = GI ? GI->GetSubsystem<UTurboTwinThumbnailSubsystem>() : nullptr;
	if (!Thumbs)
	{
		return nullptr;
	}
	if (UTexture2D* Texture = Thumbs->GetCachedThumbnail(Path, EThumbnailShape::Rect))
	{
		TSharedPtr<FSlateBrush> Brush = MakeShared<FSlateBrush>();
		Brush->SetResourceObject(Texture);
		Brush->ImageSize = SavedViewsThumbSize;
		Brush->DrawAs = ESlateBrushDrawType::Image;
		ThumbnailBrushes.Add(Path, Brush);
		return Brush.Get();
	}
	if (Thumbs->GetState(Path, EThumbnailShape::Rect) == EThumbnailState::NotRequested)
	{
		// The blob path goes in as it is: the download layer presigns scheme-less paths.
		TWeakObjectPtr<UTurboTwinSavedViewsPanelWidget> WeakSelf(this);
		Thumbs->RequestThumbnail(Path, EThumbnailShape::Rect, FLinearColor::Transparent,
			FOnThumbnailReady::CreateWeakLambda(this, [WeakSelf](bool bSuccess, UTexture2D* /*Texture*/)
			{
				// Not RebuildRows here: a cache hit lower down answers synchronously, from
				// inside the rebuild that asked. The next poll picks the texture up.
				if (bSuccess && WeakSelf.IsValid())
				{
					WeakSelf->LastSignature = 0;
				}
			}));
	}
	return nullptr;
}

void UTurboTwinSavedViewsPanelWidget::RebuildRows()
{
	if (!RowsColumn.IsValid())
	{
		return;
	}
	LastSignature = ComputeSignature();
	RowsColumn->ClearChildren();

	UTurboTwinSavedViewsSubsystem* Sub = ResolveSubsystem();
	const bool bCanEdit = UTurboTwinSavedViewsSubsystem::CanEdit();
	const bool bBusy = Sub && Sub->IsBusy();
	TWeakObjectPtr<UTurboTwinSavedViewsPanelWidget> WeakSelf(this);

	// --- New view / edit text ---------------------------------------------------------
	if (bCanEdit && NameBox.IsValid() && NotesBox.IsValid())
	{
		RowsColumn->AddSlot().AutoHeight().Padding(0, 0, 0, 4)[NameBox.ToSharedRef()];
		RowsColumn->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[NotesBox.ToSharedRef()];

		TSharedRef<SHorizontalBox> Buttons = SNew(SHorizontalBox);
		if (EditingViewId == 0)
		{
			Buttons->AddSlot().AutoWidth()
			[
				MakeTextButton(LOCTEXT("SaveCurrent", "Save current view"),
					LOCTEXT("SaveCurrentTip", "Save where the camera is now, with a screenshot"), !bBusy,
					[WeakSelf]()
					{
						UTurboTwinSavedViewsPanelWidget* Self = WeakSelf.Get();
						UTurboTwinSavedViewsSubsystem* S = Self ? Self->ResolveSubsystem() : nullptr;
						if (!S || Self->NameBox->GetText().IsEmptyOrWhitespace())
						{
							return; // the reducer refuses an empty name
						}
						S->CreateFromCurrentView(Self->NameBox->GetText().ToString(), Self->NotesBox->GetText().ToString());
						Self->NameBox->SetText(FText::GetEmpty());
						Self->NotesBox->SetText(FText::GetEmpty());
						Self->RebuildRows();
					})
			];
		}
		else
		{
			Buttons->AddSlot().AutoWidth().Padding(0, 0, 6, 0)
			[
				MakeTextButton(LOCTEXT("SaveText", "Save text"), FText::GetEmpty(), true,
					[WeakSelf]()
					{
						UTurboTwinSavedViewsPanelWidget* Self = WeakSelf.Get();
						UTurboTwinSavedViewsSubsystem* S = Self ? Self->ResolveSubsystem() : nullptr;
						if (!S || Self->NameBox->GetText().IsEmptyOrWhitespace())
						{
							return;
						}
						S->EditText(Self->EditingViewId, Self->NameBox->GetText().ToString(), Self->NotesBox->GetText().ToString());
						Self->EditingViewId = 0;
						Self->NameBox->SetText(FText::GetEmpty());
						Self->NotesBox->SetText(FText::GetEmpty());
						Self->RebuildRows();
					})
			];
			Buttons->AddSlot().AutoWidth()
			[
				MakeTextButton(LOCTEXT("CancelEdit", "Cancel"), FText::GetEmpty(), true,
					[WeakSelf]()
					{
						if (UTurboTwinSavedViewsPanelWidget* Self = WeakSelf.Get())
						{
							Self->EditingViewId = 0;
							Self->NameBox->SetText(FText::GetEmpty());
							Self->NotesBox->SetText(FText::GetEmpty());
							Self->RebuildRows();
						}
					})
			];
		}
		RowsColumn->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[Buttons];
	}

	if (Sub && !Sub->GetStatus().IsEmpty())
	{
		RowsColumn->AddSlot().AutoHeight().Padding(0, 0, 0, 8)
		[
			SNew(STextBlock)
			.Text(Sub->GetStatus())
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
			.ColorAndOpacity(Theme.TextSecondary)
			.AutoWrapText(true)
		];
	}

	// --- The views ---------------------------------------------------------------
	const TArray<FTTcSavedViewType> Views = UTurboTwinSavedViewsSubsystem::GetViews();
	if (Views.Num() == 0)
	{
		RowsColumn->AddSlot().AutoHeight()
		[
			SNew(STextBlock)
			.Text(LOCTEXT("NoViews", "No saved views in this project."))
			.ColorAndOpacity(Theme.TextSecondary)
			.AutoWrapText(true)
		];
		return;
	}

	const TOptional<uint64> StartId = UTurboTwinSavedViewsSubsystem::GetStartViewId();
	for (const FTTcSavedViewType& View : Views)
	{
		const bool bIsStart = StartId.IsSet() && StartId.GetValue() == View.ViewId;
		RowsColumn->AddSlot().AutoHeight().Padding(0, 4)[MakeRow(View, bIsStart, bCanEdit, bBusy)];
	}
}

TSharedRef<SWidget> UTurboTwinSavedViewsPanelWidget::MakeRow(const FTTcSavedViewType& View, bool bIsStart, bool bCanEdit, bool bBusy)
{
	TWeakObjectPtr<UTurboTwinSavedViewsPanelWidget> WeakSelf(this);
	const uint64 ViewId = View.ViewId;

	const FSlateBrush* Thumb = View.ThumbnailPath.IsSet() ? ResolveThumbnail(View.ThumbnailPath.Value) : nullptr;

	TSharedRef<SHorizontalBox> Actions = SNew(SHorizontalBox);
	auto AddAction = [&Actions](TSharedRef<SWidget> Button)
	{
		Actions->AddSlot().AutoWidth().Padding(0, 0, 4, 0)[Button];
	};

	AddAction(MakeIconButton(TurboTwinIcons::Action::Focus(), LOCTEXT("OpenTip", "Go to this view"), true,
		[WeakSelf, ViewId]()
		{
			FTTcSavedViewType Found;
			UTurboTwinSavedViewsPanelWidget* Self = WeakSelf.Get();
			if (Self && UTurboTwinSavedViewsSubsystem::FindView(ViewId, Found))
			{
				UTurboTwinSavedViewsSubsystem::TeleportToView(Self->GetWorld(), Found);
			}
		}));

	if (bCanEdit)
	{
		AddAction(MakeIconButton(TurboTwinIcons::Action::Refresh(), LOCTEXT("RetakeTip", "Retake the screenshot from this view"), !bBusy,
			[WeakSelf, ViewId]()
			{
				if (UTurboTwinSavedViewsSubsystem* S = WeakSelf.IsValid() ? WeakSelf->ResolveSubsystem() : nullptr)
				{
					S->RetakeScreenshot(ViewId);
				}
			}));
		AddAction(MakeIconButton(TurboTwinIcons::Action::Save(), LOCTEXT("UpdateTip", "Update to the current view (pose and screenshot)"), !bBusy,
			[WeakSelf, ViewId]()
			{
				if (UTurboTwinSavedViewsSubsystem* S = WeakSelf.IsValid() ? WeakSelf->ResolveSubsystem() : nullptr)
				{
					S->UpdateToCurrentView(ViewId);
				}
			}));
		const FString Name = View.Name;
		const FString Notes = View.Notes;
		AddAction(MakeIconButton(TurboTwinIcons::Action::Edit(), LOCTEXT("EditTip", "Edit the name and notes"), true,
			[WeakSelf, ViewId, Name, Notes]()
			{
				if (UTurboTwinSavedViewsPanelWidget* Self = WeakSelf.Get())
				{
					Self->EditingViewId = ViewId;
					Self->NameBox->SetText(FText::FromString(Name));
					Self->NotesBox->SetText(FText::FromString(Notes));
					Self->RebuildRows();
				}
			}));
		// The start view is a text button, not a star: the shared icon vocabulary has no
		// "start view" glyph, and a labelled button needs none.
		AddAction(MakeTextButton(bIsStart ? LOCTEXT("ClearStart", "Clear start") : LOCTEXT("SetStart", "Set as start"),
			LOCTEXT("StartTip", "The start view is where the project opens, and its screenshot is the project card image"), true,
			[WeakSelf, ViewId, bIsStart]()
			{
				if (UTurboTwinSavedViewsSubsystem* S = WeakSelf.IsValid() ? WeakSelf->ResolveSubsystem() : nullptr)
				{
					S->SetStartView(bIsStart ? TOptional<uint64>() : TOptional<uint64>(ViewId));
				}
			}));
		if (ConfirmDeleteViewId == ViewId)
		{
			AddAction(MakeTextButton(LOCTEXT("ConfirmDelete", "Delete?"), LOCTEXT("ConfirmDeleteTip", "Click again to delete this view for everyone"), true,
				[WeakSelf, ViewId]()
				{
					if (UTurboTwinSavedViewsPanelWidget* Self = WeakSelf.Get())
					{
						if (UTurboTwinSavedViewsSubsystem* S = Self->ResolveSubsystem())
						{
							S->DeleteView(ViewId);
						}
						Self->ConfirmDeleteViewId = 0;
						Self->RebuildRows();
					}
				}));
		}
		else
		{
			AddAction(MakeIconButton(TurboTwinIcons::Action::Delete(), LOCTEXT("DeleteTip", "Delete this view"), true,
				[WeakSelf, ViewId]()
				{
					if (UTurboTwinSavedViewsPanelWidget* Self = WeakSelf.Get())
					{
						Self->ConfirmDeleteViewId = ViewId;
						Self->RebuildRows();
					}
				}));
		}
	}

	const FString NotesLine = SavedViewsFirstLine(View.Notes);

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot()
		.AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Top)
			.Padding(FMargin(0, 0, 8, 0))
			[
				SNew(SBox)
				.WidthOverride(SavedViewsThumbSize.X)
				.HeightOverride(SavedViewsThumbSize.Y)
				[
					SNew(SImage).Image(Thumb ? Thumb : &PlaceholderBrush)
				]
			]
			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(STextBlock)
					.Text(FText::FromString(View.Name))
					.ToolTipText(FText::FromString(View.Name))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
					.ColorAndOpacity(Theme.TextPrimary)
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(STextBlock)
					.Visibility(bIsStart ? EVisibility::Visible : EVisibility::Collapsed)
					.Text(LOCTEXT("StartBadge", "Start view"))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 8))
					.ColorAndOpacity(Theme.PrimaryLight)
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(STextBlock)
					.Visibility(NotesLine.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible)
					.Text(FText::FromString(NotesLine))
					.ToolTipText(FText::FromString(View.Notes))
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
					.ColorAndOpacity(Theme.TextSecondary)
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(STextBlock)
					.Text(SavedViewsCaptureLine(View))
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
					.ColorAndOpacity(Theme.TextSecondary)
				]
			]
		]
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0, 4, 0, 0)
		[
			Actions
		];
}

TSharedRef<SWidget> UTurboTwinSavedViewsPanelWidget::MakeIconButton(const FSlateBrush* Icon, const FText& ToolTip, bool bEnabled, TFunction<void()> OnClick)
{
	return SNew(SButton)
		.ButtonStyle(&RowButtonStyle)
		.ContentPadding(FMargin(4))
		.IsEnabled(bEnabled)
		.ToolTipText(ToolTip)
		.OnClicked_Lambda([OnClick]() { OnClick(); return FReply::Handled(); })
		[
			SNew(SImage)
			.Image(Icon)
			.ColorAndOpacity(FSlateColor::UseForeground())
		];
}

TSharedRef<SWidget> UTurboTwinSavedViewsPanelWidget::MakeTextButton(const FText& Label, const FText& ToolTip, bool bEnabled, TFunction<void()> OnClick)
{
	return SNew(SButton)
		.ButtonStyle(&RowButtonStyle)
		.ContentPadding(FMargin(6, 3))
		.IsEnabled(bEnabled)
		.ToolTipText(ToolTip)
		.OnClicked_Lambda([OnClick]() { OnClick(); return FReply::Handled(); })
		[
			SNew(STextBlock)
			.Text(Label)
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
			.ColorAndOpacity(FSlateColor::UseForeground())
		];
}

FReply UTurboTwinSavedViewsPanelWidget::HandleClose()
{
	OnClosed.Broadcast();
	return FReply::Handled();
}

void UTurboTwinSavedViewsPanelWidget::ReleaseSlateResources(bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);
	if (RowsColumn.IsValid())
	{
		RowsColumn->ClearChildren();
	}
	RowsColumn.Reset();
	NameBox.Reset();
	NotesBox.Reset();
	ThumbnailBrushes.Empty();

	PanelBrush = FSlateBrush();
	TitleBrush = FSlateBrush();
	PlaceholderBrush = FSlateBrush();
	CloseButtonStyle = FButtonStyle();
	RowButtonStyle = FButtonStyle();
}

#undef LOCTEXT_NAMESPACE
