// Copyright 2026 Arvikasoft.

#include "Widgets/SAssetListWidget.h"

#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "ContentBrowserModule.h"
#include "Editor.h"
#include "Export/PakExportLauncher.h"
#include "Export/PakPublishLauncher.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Notifications/NotificationManager.h"
#include "ModuleBindings/TTcSpacetimeDBClient.g.h"
#include "ModuleBindings/Tables/TTcModelAssetBindingTable.g.h"
#include "ModuleBindings/Tables/TTcTwinAssetBindingTable.g.h"
#include "ModuleBindings/Types/TTcModelAssetBindingType.g.h"
#include "ModuleBindings/Types/TTcTwinAssetBindingType.g.h"
#include "ModuleBindings/Types/TTcVisualAssetSourceType.g.h"
#include "Import/TurboTwinAssetImportSubsystem.h"
#include "Import/TurboTwinImportSettings.h"
#include "Misc/MessageDialog.h"
#include "Misc/PackageName.h"
#include "IContentBrowserSingleton.h"
#include "Misc/Paths.h"
#include "ProjectSettings/TurboTwinSettings.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "Styling/AppStyle.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Images/SThrobber.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SEditableText.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Views/STableRow.h"
#include "Widgets/SWindow.h"
#include "SlateOptMacros.h"

#define LOCTEXT_NAMESPACE "SAssetListWidget"

namespace
{
	/** TurboTwin brand accent (webclient industrial orange), same constant
	 *  SEditorAuthPanel uses. Tints each row's primary-action button. */
	const FLinearColor AssetList_TurboTwinAccent = FLinearColor(FColor::FromHex(TEXT("e07012FF")));

	/** Status-cell warning colour: needs the user's attention but nothing is wrong yet. */
	const FLinearColor AssetList_Warning = FLinearColor(1.0f, 0.6f, 0.0f);

	/** A UTC time in the user's local zone for tooltips; a dash when unknown (MinValue). */
	FText AssetList_FormatUtc(const FDateTime& Utc)
	{
		return Utc == FDateTime::MinValue() ? LOCTEXT("UnknownTimeDash", "-") : FText::AsDateTime(Utc);
	}

	/** The org-wide asset scope (shared by every project in the org). */
	const TCHAR* const AssetList_OrgScope = TEXT("turbotwin");

	/** True when a locally exported pak already exists for this asset (either pak root, see
	 *  UTurboTwinAssetImportSubsystem::FindLocalPakPath, which the freshness check shares).
	 *  Drives the row's "Export pak"/"Re-export pak" label and Export All's skip filter. */
	bool AssetList_LocalPakExists(const FString& Slug, uint64 AssetId)
	{
		return !UTurboTwinAssetImportSubsystem::FindLocalPakPath(Slug, AssetId).IsEmpty();
	}

	/** @brief Payload export confirmation.
	 *
	 * Scans each slug's import folder for Blueprints deriving from
	 * ATwinPayloadActor. When none exist the export proceeds silently, the
	 * dialog only appears when the pak would carry EXECUTABLE content. Every
	 * detected payload is listed with a checkbox (checked by default);
	 * unchecked classes go into OutExcludedClassPaths and the commandlet drops
	 * them from the manifest. Returns false when the author cancelled.
	 */
	bool ConfirmPayloadSelection(const TArray<FString>& Slugs, TArray<FString>& OutExcludedClassPaths)
	{
		// Auto-accept: ship everything detected, no prompt. The commandlet's
		// own detection log remains the audit trail.
		if (const UTurboTwinImportSettings* AutoSettings = UTurboTwinImportSettings::Get();
			AutoSettings && AutoSettings->bAutoAcceptPayloadActors)
		{
			return true;
		}

		struct FPayloadRow
		{
			FString ClassPath;
			FText Label;
			bool bInclude = true;
		};

		const UTurboTwinImportSettings* ImportSettings = UTurboTwinImportSettings::Get();
		const FString Root = (ImportSettings && !ImportSettings->DestinationRoot.IsEmpty())
			? ImportSettings->DestinationRoot
			: TEXT("/Game/TurboTwinImports");

		TArray<TSharedRef<FPayloadRow>> Rows;
		for (const FString& Slug : Slugs)
		{
			for (const FString& ClassPath : UTurboTwinAssetImportSubsystem::FindPayloadClassPaths(Root / Slug))
			{
				FString DisplayName = FPackageName::ObjectPathToObjectName(ClassPath);
				DisplayName.RemoveFromEnd(TEXT("_C"));
				TSharedRef<FPayloadRow> Row = MakeShared<FPayloadRow>();
				Row->ClassPath = ClassPath;
				Row->Label = FText::FromString(FString::Printf(TEXT("%s: %s"), *Slug, *DisplayName));
				Rows.Add(Row);
			}
		}
		if (Rows.Num() == 0)
		{
			return true;
		}

		TSharedRef<SVerticalBox> RowsBox = SNew(SVerticalBox);
		for (const TSharedRef<FPayloadRow>& Row : Rows)
		{
			RowsBox->AddSlot()
				.AutoHeight()
				.Padding(16.0f, 2.0f)
				[
					SNew(SCheckBox)
						.IsChecked_Lambda([Row]() { return Row->bInclude ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
						.OnCheckStateChanged_Lambda([Row](ECheckBoxState State) { Row->bInclude = (State == ECheckBoxState::Checked); })
						[
							SNew(STextBlock).Text(Row->Label)
						]
				];
		}

		bool bProceed = false;
		TSharedRef<SWindow> Window = SNew(SWindow)
			.Title(LOCTEXT("PayloadDialogTitle", "Export payload actors"))
			.SizingRule(ESizingRule::Autosized)
			.SupportsMaximize(false)
			.SupportsMinimize(false);

		Window->SetContent(
			SNew(SVerticalBox)
			+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(16.0f, 12.0f, 16.0f, 6.0f)
				[
					SNew(STextBlock)
						.Text(LOCTEXT("PayloadDialogBody",
							"This export contains payload actors: executable Blueprint content that runs on every client rendering these assets.\nUncheck any that should not ship in the pak."))
						.AutoWrapText(true)
				]
			+ SVerticalBox::Slot()
				.AutoHeight()
				[
					RowsBox
				]
			+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(16.0f, 10.0f, 16.0f, 12.0f)
				.HAlign(HAlign_Right)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
						.AutoWidth()
						.Padding(0.0f, 0.0f, 8.0f, 0.0f)
						[
							SNew(SButton)
								.Text(LOCTEXT("PayloadDialogExport", "Export"))
								.OnClicked_Lambda([&bProceed, &Window]() { bProceed = true; Window->RequestDestroyWindow(); return FReply::Handled(); })
						]
					+ SHorizontalBox::Slot()
						.AutoWidth()
						[
							SNew(SButton)
								.Text(LOCTEXT("PayloadDialogCancel", "Cancel"))
								.OnClicked_Lambda([&Window]() { Window->RequestDestroyWindow(); return FReply::Handled(); })
						]
				]);

		FSlateApplication::Get().AddModalWindow(Window, nullptr);

		if (!bProceed)
		{
			return false;
		}
		for (const TSharedRef<FPayloadRow>& Row : Rows)
		{
			if (!Row->bInclude)
			{
				OutExcludedClassPaths.Add(Row->ClassPath);
			}
		}
		return true;
	}
}

BEGIN_SLATE_FUNCTION_BUILD_OPTIMIZATION
void SAssetListWidget::Construct(const FArguments& InArgs)
{
	RefreshFormats();

	if (UTurboTwinAssetImportSubsystem* Subsystem = GetImportSubsystem())
	{
		_OnDataChangedHandle = Subsystem->OnDataChangedNative.AddSP(this, &SAssetListWidget::HandleDataChanged);
	}
	if (UTurboTwinEditorAuthSubsystem* AuthSubsystem = GetAuthSubsystem())
	{
		_OnAuthStateChangedHandle = AuthSubsystem->OnStateChangedNative.AddSP(this, &SAssetListWidget::HandleAuthStateChanged);
		_OnLinkDataChangedHandle = AuthSubsystem->OnLinkDataChangedNative.AddSP(this, &SAssetListWidget::RefreshRows);
	}

	RefreshRows();

	// House style (matches SEditorAuthPanel): the editor's PrimaryButton shape
	// retinted to the TurboTwin accent orange, used for each row's single
	// primary action.
	AccentButtonStyle = FAppStyle::Get().GetWidgetStyle<FButtonStyle>("PrimaryButton");
	AccentButtonStyle.Normal.TintColor = AssetList_TurboTwinAccent;
	AccentButtonStyle.Hovered.TintColor = AssetList_TurboTwinAccent * 1.25f;
	AccentButtonStyle.Pressed.TintColor = AssetList_TurboTwinAccent * 0.8f;

	ChildSlot
	[
		SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush("Brushes.Panel"))
		.Padding(FMargin(8.0f))
		[
		SNew(SVerticalBox)

		// Toolbar row 1: format dropdown + the global Actions menu (Sync All /
		// Import All / Export All / Publish All + the Re-export existing and
		// Re-publish existing toggles).
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(FMargin(4.0f, 4.0f, 4.0f, 2.0f))
		[
			SNew(SHorizontalBox)

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(0.0f, 0.0f, 4.0f, 0.0f)
			[
				SNew(STextBlock)
				.Text(LOCTEXT("FormatLabel", "Rendition:"))
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(0.0f, 0.0f, 12.0f, 0.0f)
			[
				SNew(SComboButton)
				.OnGetMenuContent(this, &SAssetListWidget::BuildFormatMenu)
				.ToolTipText(LOCTEXT("FormatFilterTip",
					"Rendition formats to list. One format: every row and the bulk actions act on it. "
					"Several (or all): each row resolves to its own best format among them, and the "
					"bulk Sync / Import / Export need a single format."))
				.ButtonContent()
				[
					SNew(STextBlock)
					.Text(this, &SAssetListWidget::GetSelectedFormatText)
				]
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(0.0f, 0.0f, 4.0f, 0.0f)
			[
				SNew(STextBlock)
				.Text(LOCTEXT("ScopeFilterLabel", "Scope:"))
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(0.0f, 0.0f, 12.0f, 0.0f)
			[
				SNew(SComboButton)
				.OnGetMenuContent(this, &SAssetListWidget::BuildScopeMenu)
				.ToolTipText(LOCTEXT("ScopeFilterTip", "Narrow the list to project and/or organization assets."))
				.ButtonContent()
				[
					SNew(STextBlock)
					.Text(this, &SAssetListWidget::GetSelectedScopeText)
				]
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(0.0f, 0.0f, 4.0f, 0.0f)
			[
				SNew(STextBlock)
				.Text(LOCTEXT("StatusFilterLabel", "Status:"))
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(0.0f, 0.0f, 12.0f, 0.0f)
			[
				SNew(SComboButton)
				.OnGetMenuContent(this, &SAssetListWidget::BuildStatusFilterMenu)
				.ToolTipText(LOCTEXT("StatusFilterTip",
					"Narrow the list by download/import state, pak state, and whether a twin or model "
					"in the connected project links the asset. Checks in one group widen it (OR), "
					"groups narrow each other (AND), e.g. Linked + Live is newer. Composes with the "
					"search box, and the header select-all checkbox acts on the filtered rows, so filter, "
					"then select-all, then run an action on exactly those rows."))
				.ButtonContent()
				[
					SNew(STextBlock)
					.Text(this, &SAssetListWidget::GetSelectedStatusFilterText)
				]
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				SNew(SComboButton)
				.OnGetMenuContent(this, &SAssetListWidget::BuildGlobalActionsMenu)
				.ButtonContent()
				[
					SNew(STextBlock)
					.Text(LOCTEXT("GlobalActions", "Actions"))
				]
			]

			// Persistent activity indicator (publish, export, import): the completion toasts
			// are transient and easy to miss; this stays put for the whole run. Bindings poll
			// GetActivityLabel every frame; an empty label collapses both widgets.
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(16.0f, 0.0f, 0.0f, 0.0f)
			[
				SNew(SCircularThrobber)
				.Radius(8.0f)
				.Visibility_Lambda([this]()
				{
					return GetActivityLabel().IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible;
				})
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(6.0f, 0.0f, 0.0f, 0.0f)
			[
				SNew(STextBlock)
				.ColorAndOpacity(AssetList_TurboTwinAccent)
				.Text(this, &SAssetListWidget::GetActivityLabel)
				.Visibility_Lambda([this]()
				{
					return GetActivityLabel().IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible;
				})
			]

			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			[
				SNew(SSpacer)
			]
		]

		// Toolbar row 2: search + refresh.
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(FMargin(4.0f, 2.0f, 4.0f, 2.0f))
		[
			SNew(SHorizontalBox)

			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			.VAlign(VAlign_Center)
			.Padding(0.0f, 0.0f, 8.0f, 0.0f)
			[
				SAssignNew(_SearchBox, SEditableText)
				.HintText(LOCTEXT("SearchHint", "Search assets..."))
				.OnTextChanged(this, &SAssetListWidget::HandleSearchTextChanged)
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				SNew(SButton)
				.Text(LOCTEXT("Refresh", "Refresh"))
				.OnClicked(this, &SAssetListWidget::HandleRefreshClicked)
			]
		]

		// Column headers. Widths MUST mirror HandleGenerateRow's slots.
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(FMargin(4.0f, 4.0f, 4.0f, 0.0f))
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush("Brushes.Header"))
			.Padding(FMargin(4.0f, 4.0f))
			.Visibility(this, &SAssetListWidget::GetListVisibility)
			[
			SNew(SHorizontalBox)

			// Select all/none over the FILTERED rows (tri-state while mixed).
			// An empty selection is not a no-op state: the Actions entries
			// then run over ALL rows, exactly like the old *All buttons.
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(4.0f, 0.0f)
			[
				SNew(SCheckBox)
				.IsChecked(this, &SAssetListWidget::GetHeaderCheckState)
				.OnCheckStateChanged(this, &SAssetListWidget::HandleHeaderCheckChanged)
				.ToolTipText(LOCTEXT("SelectAllTip",
					"Select all / none of the listed rows (respects the search and status filters). "
					"The Actions menu runs on the selection; with nothing selected it runs on everything."))
			]

			+ SHorizontalBox::Slot()
			.FillWidth(2.0f)
			.Padding(4.0f, 0.0f)
			[
				SNew(STextBlock)
				.Text(LOCTEXT("ColName", "Name"))
				.Font(FAppStyle::GetFontStyle("BoldFont"))
			]

			+ SHorizontalBox::Slot()
			.FillWidth(1.5f)
			.Padding(4.0f, 0.0f)
			[
				SNew(STextBlock)
				.Text(LOCTEXT("ColFormat", "Rendition"))
				.Font(FAppStyle::GetFontStyle("BoldFont"))
			]

			+ SHorizontalBox::Slot()
			.FillWidth(0.5f)
			.Padding(4.0f, 0.0f)
			[
				SNew(STextBlock)
				.Text(LOCTEXT("ColVersion", "Ver"))
				.Font(FAppStyle::GetFontStyle("BoldFont"))
				.ToolTipText(LOCTEXT("ColVersionTip",
					"Current pak version. Yellow v<latest>(<current>) means the current version is pinned behind a newer publish."))
			]

			+ SHorizontalBox::Slot()
			.FillWidth(0.5f)
			.Padding(4.0f, 0.0f)
			[
				SNew(STextBlock)
				.Text(LOCTEXT("ColScope", "Scope"))
				.Font(FAppStyle::GetFontStyle("BoldFont"))
			]

			+ SHorizontalBox::Slot()
			.FillWidth(1.5f)
			.Padding(4.0f, 0.0f)
			[
				SNew(STextBlock)
				.Text(LOCTEXT("ColStatus", "Status"))
				.Font(FAppStyle::GetFontStyle("BoldFont"))
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.Padding(4.0f, 0.0f)
			[
				SNew(SBox)
				.WidthOverride(90.0f)
				[
					SNew(STextBlock)
					.Text(LOCTEXT("ColActions", "Actions"))
					.Font(FAppStyle::GetFontStyle("BoldFont"))
				]
			]
			]
		]

		// Content: list view, or an empty-state message.
		+ SVerticalBox::Slot()
		.FillHeight(1.0f)
		.Padding(FMargin(4.0f))
		[
			SNew(SOverlay)

			+ SOverlay::Slot()
			[
				// No horizontal scroll needed: the per-row actions collapsed into
				// one fixed-width menu button, so rows fit any sane panel width.
				SAssignNew(_ListView, SListView<TSharedPtr<FEditorAssetEntry>>)
				.ListItemsSource(&_FilteredRows)
				.OnGenerateRow(this, &SAssetListWidget::HandleGenerateRow)
				// Single, not None: STableRow only paints its hover brush when selection
				// is allowed (STableRow.h, bAllowSelection), so None left rows unreadable
				// across the width. Nothing consumes the selection, it is just the highlight.
				.SelectionMode(ESelectionMode::Single)
				.Visibility(this, &SAssetListWidget::GetListVisibility)
			]

			+ SOverlay::Slot()
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.AutoWrapText(true)
				.Justification(ETextJustify::Center)
				.Text(this, &SAssetListWidget::GetEmptyStateText)
				.Visibility(this, &SAssetListWidget::GetEmptyStateVisibility)
			]
		]
		]
	];
}
END_SLATE_FUNCTION_BUILD_OPTIMIZATION

SAssetListWidget::~SAssetListWidget()
{
	// GEditor may already be null during shutdown.
	if (!GEditor)
	{
		return;
	}

	if (_OnDataChangedHandle.IsValid())
	{
		if (UTurboTwinAssetImportSubsystem* Subsystem = GEditor->GetEditorSubsystem<UTurboTwinAssetImportSubsystem>())
		{
			Subsystem->OnDataChangedNative.Remove(_OnDataChangedHandle);
		}
		_OnDataChangedHandle.Reset();
	}

	if (_OnAuthStateChangedHandle.IsValid())
	{
		if (UTurboTwinEditorAuthSubsystem* AuthSubsystem = GEditor->GetEditorSubsystem<UTurboTwinEditorAuthSubsystem>())
		{
			AuthSubsystem->OnStateChangedNative.Remove(_OnAuthStateChangedHandle);
		}
		_OnAuthStateChangedHandle.Reset();
	}

	if (_OnLinkDataChangedHandle.IsValid())
	{
		if (UTurboTwinEditorAuthSubsystem* AuthSubsystem = GEditor->GetEditorSubsystem<UTurboTwinEditorAuthSubsystem>())
		{
			AuthSubsystem->OnLinkDataChangedNative.Remove(_OnLinkDataChangedHandle);
		}
		_OnLinkDataChangedHandle.Reset();
	}
}

UTurboTwinAssetImportSubsystem* SAssetListWidget::GetImportSubsystem() const
{
	return GEditor ? GEditor->GetEditorSubsystem<UTurboTwinAssetImportSubsystem>() : nullptr;
}

UTurboTwinEditorAuthSubsystem* SAssetListWidget::GetAuthSubsystem() const
{
	return GEditor ? GEditor->GetEditorSubsystem<UTurboTwinEditorAuthSubsystem>() : nullptr;
}

TSharedRef<SWidget> SAssetListWidget::BuildFormatMenu()
{
	// Stays open on toggle so several formats can be checked in one visit.
	FMenuBuilder Menu(/*bInShouldCloseWindowAfterMenuSelection=*/false, nullptr);

	Menu.AddMenuEntry(
		LOCTEXT("FormatAll", "all"),
		LOCTEXT("FormatAllTip", "No format narrowing: every row resolves to its own best importable format."),
		FSlateIcon(),
		FUIAction(
			FExecuteAction::CreateSPLambda(this, [this]() { _SelectedFormats.Reset(); RefreshRows(); }),
			FCanExecuteAction(),
			FGetActionCheckState::CreateSPLambda(this, [this]()
			{
				return _SelectedFormats.Num() == 0 ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;
			})),
		NAME_None,
		EUserInterfaceActionType::ToggleButton);
	Menu.AddSeparator();

	for (int32 Index = 0; Index < _Formats.Num(); ++Index)
	{
		const FString Format = _Formats[Index];
		const bool bImportable = _FormatImportable.IsValidIndex(Index) && _FormatImportable[Index];
		Menu.AddMenuEntry(
			FText::FromString(Format),
			bImportable ? FText::GetEmpty() : LOCTEXT("NotImportable", "Not importable in the editor"),
			FSlateIcon(),
			FUIAction(
				FExecuteAction::CreateSPLambda(this, [this, Format]()
				{
					if (_SelectedFormats.Remove(Format) == 0)
					{
						_SelectedFormats.Add(Format);
					}
					RefreshRows();
				}),
				FCanExecuteAction::CreateLambda([bImportable]() { return bImportable; }),
				FGetActionCheckState::CreateSPLambda(this, [this, Format]()
				{
					return _SelectedFormats.Contains(Format) ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;
				})),
			NAME_None,
			EUserInterfaceActionType::ToggleButton);
	}

	return Menu.MakeWidget();
}

FText SAssetListWidget::GetSelectedFormatText() const
{
	if (_Formats.Num() == 0)
	{
		return LOCTEXT("NoFormats", "(no formats)");
	}
	if (_SelectedFormats.Num() == 0)
	{
		return LOCTEXT("FormatAll", "all");
	}
	// Dropdown order, not click order.
	TArray<FString> Checked;
	for (const FString& Format : _Formats)
	{
		if (_SelectedFormats.Contains(Format))
		{
			Checked.Add(Format);
		}
	}
	return FText::FromString(FString::Join(Checked, TEXT(", ")));
}

FString SAssetListWidget::GetSingleFormat() const
{
	return _SelectedFormats.Num() == 1 ? *_SelectedFormats.CreateConstIterator() : FString();
}

FText SAssetListWidget::ScopeDisplayName(const FString& Scope)
{
	return Scope == AssetList_OrgScope ? LOCTEXT("ScopeOrganization", "Organization") : FText::FromString(Scope);
}

TSharedRef<SWidget> SAssetListWidget::BuildScopeMenu()
{
	FMenuBuilder Menu(/*bInShouldCloseWindowAfterMenuSelection=*/false, nullptr);

	Menu.AddMenuEntry(
		LOCTEXT("ScopeFilterAll", "All"),
		FText::GetEmpty(),
		FSlateIcon(),
		FUIAction(
			FExecuteAction::CreateSPLambda(this, [this]() { _SelectedScopes.Reset(); ApplyFilter(); }),
			FCanExecuteAction(),
			FGetActionCheckState::CreateSPLambda(this, [this]()
			{
				return _SelectedScopes.Num() == 0 ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;
			})),
		NAME_None,
		EUserInterfaceActionType::ToggleButton);
	Menu.AddSeparator();

	// Scopes the rows carry, plus any still checked so a vanished one can be unchecked.
	// Project scopes first (sorted), the org-wide scope last.
	TArray<FString> Scopes = _SelectedScopes.Array();
	for (const TSharedPtr<FEditorAssetEntry>& Row : _AllRows)
	{
		if (Row.IsValid())
		{
			Scopes.AddUnique(Row->Scope);
		}
	}
	Scopes.Sort([](const FString& A, const FString& B)
	{
		const bool bAOrg = A == AssetList_OrgScope;
		const bool bBOrg = B == AssetList_OrgScope;
		return bAOrg != bBOrg ? bBOrg : A < B;
	});

	for (const FString& Scope : Scopes)
	{
		Menu.AddMenuEntry(
			ScopeDisplayName(Scope),
			FText::GetEmpty(),
			FSlateIcon(),
			FUIAction(
				FExecuteAction::CreateSPLambda(this, [this, Scope]()
				{
					if (_SelectedScopes.Remove(Scope) == 0)
					{
						_SelectedScopes.Add(Scope);
					}
					ApplyFilter();
				}),
				FCanExecuteAction(),
				FGetActionCheckState::CreateSPLambda(this, [this, Scope]()
				{
					return _SelectedScopes.Contains(Scope) ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;
				})),
			NAME_None,
			EUserInterfaceActionType::ToggleButton);
	}

	return Menu.MakeWidget();
}

FText SAssetListWidget::GetSelectedScopeText() const
{
	if (_SelectedScopes.Num() == 0)
	{
		return LOCTEXT("ScopeFilterAll", "All");
	}
	TArray<FText> Labels;
	for (const FString& Scope : _SelectedScopes)
	{
		Labels.Add(ScopeDisplayName(Scope));
	}
	return FText::Join(LOCTEXT("ScopeFilterSeparator", ", "), Labels);
}

FReply SAssetListWidget::HandleSyncAllClicked()
{
	if (UTurboTwinAssetImportSubsystem* Subsystem = GetImportSubsystem())
	{
		// Same format inputs as RefreshRows, so the pass acts on each row's shown format.
		Subsystem->SyncAll(GetSingleFormat(), _SelectedFormats.Array(), _CheckedAssetIds);
	}
	return FReply::Handled();
}

FReply SAssetListWidget::HandleImportAllClicked()
{
	if (UTurboTwinAssetImportSubsystem* Subsystem = GetImportSubsystem())
	{
		Subsystem->ImportAllCached(GetSingleFormat(), _SelectedFormats.Array(), _CheckedAssetIds);
	}
	return FReply::Handled();
}

FReply SAssetListWidget::HandleExportAllClicked()
{
	// Unfiltered _AllRows on purpose (the checkbox column is the narrowing
	// mechanism, not the search box): with rows checked this is "Export
	// Selected", otherwise every imported asset.
	TArray<FString> Slugs;
	// "Slug@format" per row, so the commandlet cooks the record each row shows even when
	// the rows resolve to different formats.
	TArray<FString> SlugTokens;
	int32 SkippedExisting = 0;
	for (const TSharedPtr<FEditorAssetEntry>& Row : _AllRows)
	{
		if (!Row.IsValid() || Row->State != EEditorAssetDownloadState::Imported || Row->Slug.IsEmpty())
		{
			continue;
		}
		if (HasCheckedRows() && !_CheckedAssetIds.Contains(Row->AssetId))
		{
			continue;
		}
		// A pak older than its content needs the export whatever the toggle says.
		if (!_bExportAllIncludeExisting && AssetList_LocalPakExists(Row->Slug, Row->AssetId)
			&& ClassifyPakFreshness(*Row) != EPakFreshness::PakStale)
		{
			++SkippedExisting;
			continue;
		}
		Slugs.Add(Row->Slug);
		SlugTokens.Add(Row->ResolvedFormat.IsEmpty() ? Row->Slug : Row->Slug + TEXT("@") + Row->ResolvedFormat);
	}

	if (Slugs.Num() == 0)
	{
		UE_LOG(LogTemp, Display,
			TEXT("SAssetListWidget: Export All — nothing to export (%d already-exported asset(s) skipped; check \"Re-export existing\" to re-cook them)."),
			SkippedExisting);
		return FReply::Handled();
	}

	UE_LOG(LogTemp, Display,
		TEXT("SAssetListWidget: Export All — exporting %d asset(s)%s."),
		Slugs.Num(),
		SkippedExisting > 0 ? *FString::Printf(TEXT(" (%d already-exported skipped)"), SkippedExisting) : TEXT(""));
	TArray<FString> ExcludedPayloads;
	if (!ConfirmPayloadSelection(Slugs, ExcludedPayloads))
	{
		UE_LOG(LogTemp, Display, TEXT("SAssetListWidget: Export All cancelled at the payload confirmation."));
		return FReply::Handled();
	}
	// The per-row formats in the tokens make the commandlet cook the record the user is
	// looking at, never the alphabetical winner of a multi-format import folder.
	FTurboTwinPakExportLauncher::LaunchForSlugs(SlugTokens, ExcludedPayloads);
	return FReply::Handled();
}

FReply SAssetListWidget::HandlePublishAllClicked()
{
	// Unfiltered _AllRows, same rule as Export All: "Publish All" means every
	// asset with an exported pak on disk, not just the rows matching the
	// search box. The stem derivation matches HandlePublishPakClicked.
	TArray<FString> Stems;
	int32 SkippedPublished = 0;
	int32 SkippedStale = 0;
	int32 SkippedSourceUpdated = 0;
	int32 SkippedPending = 0;
	for (const TSharedPtr<FEditorAssetEntry>& Row : _AllRows)
	{
		if (!Row.IsValid() || Row->Slug.IsEmpty() || !AssetList_LocalPakExists(Row->Slug, Row->AssetId))
		{
			continue;
		}
		if (HasCheckedRows() && !_CheckedAssetIds.Contains(Row->AssetId))
		{
			continue;
		}
		// Before the Re-publish check on purpose: that toggle never overrides these skips.
		const EPakFreshness Freshness = ClassifyPakFreshness(*Row);
		if (Freshness == EPakFreshness::PakStale)
		{
			++SkippedStale;
			continue;
		}
		if (Freshness == EPakFreshness::SourceUpdated)
		{
			++SkippedSourceUpdated;
			continue;
		}
		// A published row whose hash is not in yet (or could not be read) might be UpToDate.
		// A never-published row cannot be, so it still goes through.
		if (Freshness == EPakFreshness::HashPending && Row->PakVersion >= 0)
		{
			++SkippedPending;
			continue;
		}
		// A live pak cooked from an outdated source is exactly what Publish All is for; every
		// other published row needs the toggle.
		const bool bReplacesOutdatedLive = Freshness == EPakFreshness::Ready && Row->bLivePakSourceOutdated;
		if (!_bPublishAllIncludeExisting && Row->PakVersion >= 0 && !bReplacesOutdatedLive)
		{
			++SkippedPublished;
			continue;
		}
		FString PakStem = Row->Slug;
		const FString IdSuffix = FString::Printf(TEXT("_%llu"), Row->AssetId);
		if (PakStem.EndsWith(IdSuffix))
		{
			PakStem.LeftChopInline(IdSuffix.Len());
		}
		if (!PakStem.IsEmpty())
		{
			Stems.Add(PakStem);
		}
	}

	TArray<FString> SkipParts;
	if (SkippedPublished > 0)
	{
		SkipParts.Add(FString::Printf(TEXT("%d already published"), SkippedPublished));
	}
	if (SkippedStale > 0)
	{
		SkipParts.Add(FString::Printf(TEXT("%d with a pak older than its content"), SkippedStale));
	}
	if (SkippedSourceUpdated > 0)
	{
		SkipParts.Add(FString::Printf(TEXT("%d imported from an outdated source"), SkippedSourceUpdated));
	}
	if (SkippedPending > 0)
	{
		SkipParts.Add(FString::Printf(TEXT("%d still being checked"), SkippedPending));
	}
	const FString SkipNote = SkipParts.IsEmpty()
		? FString()
		: FString::Printf(TEXT(" (skipped: %s)"), *FString::Join(SkipParts, TEXT(", ")));

	// The launcher's own toasts cover what it publishes; these two skips happen before it
	// runs, so they get their own, or a fully skipped Publish All would look like a no-op.
	if (SkippedStale + SkippedSourceUpdated > 0)
	{
		FNotificationInfo Info(FText::Format(
			LOCTEXT("PublishAllFreshnessSkipped",
				"Publish All skipped {0} pak(s) older than their content (re-export first) and {1} imported from an outdated source "
				"(re-download + reimport, then re-export). The row's Publish pak can override."),
			FText::AsNumber(SkippedStale), FText::AsNumber(SkippedSourceUpdated)));
		Info.ExpireDuration = 15.0f;
		FSlateNotificationManager::Get().AddNotification(Info);
	}

	if (Stems.Num() == 0)
	{
		UE_LOG(LogTemp, Display,
			TEXT("SAssetListWidget: Publish All: nothing to publish%s. Check \"Re-publish existing\" to upload new versions of already-published assets."),
			*SkipNote);
		return FReply::Handled();
	}

	UE_LOG(LogTemp, Display,
		TEXT("SAssetListWidget: Publish All: publishing %d pak(s)%s."),
		Stems.Num(), *SkipNote);
	FTurboTwinPakPublishLauncher::LaunchForStems(Stems);
	return FReply::Handled();
}

void SAssetListWidget::HandleExportAllIncludeExistingChanged(ECheckBoxState NewState)
{
	_bExportAllIncludeExisting = (NewState == ECheckBoxState::Checked);
}

ECheckBoxState SAssetListWidget::GetExportAllIncludeExistingState() const
{
	return _bExportAllIncludeExisting ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;
}

ECheckBoxState SAssetListWidget::GetHeaderCheckState() const
{
	int32 Checked = 0;
	int32 Total = 0;
	for (const TSharedPtr<FEditorAssetEntry>& Row : _FilteredRows)
	{
		if (!Row.IsValid())
		{
			continue;
		}
		++Total;
		if (_CheckedAssetIds.Contains(Row->AssetId))
		{
			++Checked;
		}
	}
	if (Total == 0 || Checked == 0)
	{
		return ECheckBoxState::Unchecked;
	}
	return Checked == Total ? ECheckBoxState::Checked : ECheckBoxState::Undetermined;
}

void SAssetListWidget::HandleHeaderCheckChanged(ECheckBoxState NewState)
{
	// Acts on the FILTERED rows so search + select-all composes into batch
	// selection; already-checked rows outside the filter are left alone when
	// checking, and only the filtered ones are removed when unchecking.
	for (const TSharedPtr<FEditorAssetEntry>& Row : _FilteredRows)
	{
		if (!Row.IsValid())
		{
			continue;
		}
		if (NewState == ECheckBoxState::Checked)
		{
			_CheckedAssetIds.Add(Row->AssetId);
		}
		else
		{
			_CheckedAssetIds.Remove(Row->AssetId);
		}
	}
}

FReply SAssetListWidget::HandleRefreshClicked()
{
	RefreshFormats();
	RefreshRows();
	return FReply::Handled();
}

void SAssetListWidget::HandleSearchTextChanged(const FText& /*NewText*/)
{
	ApplyFilter();
}

void SAssetListWidget::RefreshFormats()
{
	UTurboTwinAssetImportSubsystem* Subsystem = GetImportSubsystem();

	TArray<bool> Importable;
	_Formats = Subsystem ? Subsystem->GetDropdownFormats(Importable) : TArray<FString>();
	_FormatImportable = MoveTemp(Importable);

	// Drop checked formats that are no longer offered (or no longer importable).
	const bool bHadSelection = _SelectedFormats.Num() > 0;
	for (auto It = _SelectedFormats.CreateIterator(); It; ++It)
	{
		const int32 Index = _Formats.IndexOfByKey(*It);
		if (Index == INDEX_NONE || !_FormatImportable[Index])
		{
			It.RemoveCurrent();
		}
	}

	// First load, or the drop above emptied a real selection: check the first importable
	// format rather than falling to "all", so Sync / Import / Export All are usable straight
	// away. An empty dropdown stays uninitialised and retries on the next data event.
	if ((!_bFormatsInitialised || (bHadSelection && _SelectedFormats.Num() == 0)) && _Formats.Num() > 0)
	{
		_bFormatsInitialised = true;
		const int32 FirstImportable = _FormatImportable.IndexOfByKey(true);
		if (FirstImportable != INDEX_NONE)
		{
			_SelectedFormats.Add(_Formats[FirstImportable]);
		}
	}
}

/**
 * Which assets some twin or model actually uses, read straight out of the core
 * module's client cache (twin_asset_binding / model_asset_binding).
 *
 * Same caveat as the webclient's Usage filter: there is one core connection at
 * a time, so this only ever covers the CONNECTED project. An org-global asset
 * bound from another project reads as unlinked here.
 *
 * The Assets tab itself needs only the asset module, so core is often not
 * connected at all. That leaves _bLinkedKnown false and the two link filters
 * dimmed, rather than reporting every asset as unlinked.
 */
void SAssetListWidget::RefreshLinkedAssetIds()
{
	_LinkedAssetIds.Reset();
	_bLinkedKnown = false;

	// The editor auth subsystem's own link-only core connection, which it opens
	// alongside the asset module. It hands the connection out only once the
	// binding subscription applied, so a non-null here means the rows are real.
	UTurboTwinEditorAuthSubsystem* AuthSubsystem = GetAuthSubsystem();
	UTTcDbConnection* CoreConn = AuthSubsystem ? AuthSubsystem->GetLinkCoreConnection() : nullptr;

	if (!CoreConn || !CoreConn->Db || !CoreConn->Db->TwinAssetBinding || !CoreConn->Db->ModelAssetBinding)
	{
		// Links went away while a link filter was active: drop it rather than
		// let the list claim every asset is unlinked.
		_StatusFilters.Remove(EAssetStatusFilter::Linked);
		_StatusFilters.Remove(EAssetStatusFilter::Unlinked);
		return;
	}
	_bLinkedKnown = true;

	for (const FTTcTwinAssetBindingType& Row : CoreConn->Db->TwinAssetBinding->Iter())
	{
		if (Row.AssetSource == ETTcVisualAssetSourceType::AssetModule && Row.AssetModuleAssetId.IsSet())
		{
			_LinkedAssetIds.Add(Row.AssetModuleAssetId.Value);
		}
	}
	for (const FTTcModelAssetBindingType& Row : CoreConn->Db->ModelAssetBinding->Iter())
	{
		if (Row.AssetSource == ETTcVisualAssetSourceType::AssetModule && Row.AssetModuleAssetId.IsSet())
		{
			_LinkedAssetIds.Add(Row.AssetModuleAssetId.Value);
		}
	}
}

void SAssetListWidget::RefreshRows()
{
	_AllRows.Reset();
	RefreshLinkedAssetIds();

	if (UTurboTwinAssetImportSubsystem* Subsystem = GetImportSubsystem())
	{
		// One checked format: rows resolve against it. None or several: each row resolves
		// against its own best format, limited to the checked ones.
		const FString SingleFormat = GetSingleFormat();
		TArray<FEditorAssetEntry> Rows = Subsystem->ListAssets(SingleFormat,
			SingleFormat.IsEmpty() ? _SelectedFormats.Array() : TArray<FString>());
		_AllRows.Reserve(Rows.Num());
		for (FEditorAssetEntry& Row : Rows)
		{
			// New-version flash: start the fade window when a pak version we
			// have SEEN before changes. First sight is not a flash — otherwise
			// every row would light up on tab open.
			if (Row.PakVersion >= 0)
			{
				if (const int32* LastSeen = _LastPakVersions.Find(Row.AssetId);
					LastSeen && *LastSeen != Row.PakVersion)
				{
					_VersionFlashUntil.Add(Row.AssetId, FPlatformTime::Seconds() + VersionFlashSeconds);
				}
				_LastPakVersions.Add(Row.AssetId, Row.PakVersion);
			}
			_AllRows.Add(MakeShared<FEditorAssetEntry>(MoveTemp(Row)));
		}
	}

	int32 ImportingCount = 0;
	FString FirstImporting;
	for (const TSharedPtr<FEditorAssetEntry>& Row : _AllRows)
	{
		if (Row->State == EEditorAssetDownloadState::Importing && ImportingCount++ == 0)
		{
			FirstImporting = Row->Name;
		}
	}
	_ImportingLabel =
		ImportingCount == 0 ? FText::GetEmpty() :
		ImportingCount == 1 ? FText::Format(LOCTEXT("ImportingOne", "Importing {0}…"), FText::FromString(FirstImporting)) :
		FText::Format(LOCTEXT("ImportingMany", "Importing {0} assets…"), FText::AsNumber(ImportingCount));

	ApplyFilter();
}

FText SAssetListWidget::GetActivityLabel() const
{
	TArray<FText> Parts;
	const FText Publishing = FTurboTwinPakPublishLauncher::GetActivePublishLabel();
	if (!Publishing.IsEmpty())
	{
		Parts.Add(FText::Format(LOCTEXT("PublishingIndicator", "Publishing {0}…"), Publishing));
	}
	const FText Exporting = FTurboTwinPakExportLauncher::GetActiveExportLabel();
	if (!Exporting.IsEmpty())
	{
		Parts.Add(FText::Format(LOCTEXT("ExportingIndicator", "Exporting {0}…"), Exporting));
	}
	if (!_ImportingLabel.IsEmpty())
	{
		Parts.Add(_ImportingLabel);
	}
	return Parts.IsEmpty() ? FText::GetEmpty() : FText::Join(LOCTEXT("ActivitySeparator", "   "), Parts);
}

void SAssetListWidget::ApplyFilter()
{
	const FString SearchText = _SearchBox.IsValid() ? _SearchBox->GetText().ToString() : FString();

	_FilteredRows.Reset();
	for (const TSharedPtr<FEditorAssetEntry>& Row : _AllRows)
	{
		if (Row.IsValid()
			&& (SearchText.IsEmpty() || Row->Name.Contains(SearchText, ESearchCase::IgnoreCase))
			// Checked formats are a FILTER: an asset with none of them drops out
			// rather than sitting there as a dash. "all" narrows nothing.
			&& (_SelectedFormats.Num() == 0 || !Row->ResolvedFormat.IsEmpty())
			&& (_SelectedScopes.Num() == 0 || _SelectedScopes.Contains(Row->Scope))
			&& RowPassesStatusFilters(*Row))
		{
			_FilteredRows.Add(Row);
		}
	}

	if (_ListView.IsValid())
	{
		_ListView->RequestListRefresh();
	}
}

FText SAssetListWidget::StatusFilterLabel(EAssetStatusFilter Filter)
{
	switch (Filter)
	{
	case EAssetStatusFilter::NotDownloaded:         return LOCTEXT("StatusFilterNotDownloaded", "Not downloaded");
	case EAssetStatusFilter::DownloadedNotImported: return LOCTEXT("StatusFilterDownloaded", "Downloaded (not imported)");
	case EAssetStatusFilter::Imported:              return LOCTEXT("StatusFilterImported", "Imported");
	case EAssetStatusFilter::NoPakVersion:          return LOCTEXT("StatusFilterNoPak", "No pak published");
	case EAssetStatusFilter::HasPakVersion:         return LOCTEXT("StatusFilterHasPak", "Pak published");
	case EAssetStatusFilter::PakOutOfDate:          return LOCTEXT("StatusFilterPakOutOfDate", "Pak out of date (re-export + publish)");
	case EAssetStatusFilter::SourceUnknown:         return LOCTEXT("StatusFilterSourceUnknown", "Live pak source unknown");
	case EAssetStatusFilter::NeedsPublish:          return LOCTEXT("StatusFilterNeedsPublish", "Needs publish");
	case EAssetStatusFilter::Failed:                return LOCTEXT("StatusFilterFailed", "Failed");
	case EAssetStatusFilter::Linked:                return LOCTEXT("StatusFilterLinked", "Linked to twin/model");
	case EAssetStatusFilter::Unlinked:              return LOCTEXT("StatusFilterUnlinked", "Not linked");
	default:                                        return FText::GetEmpty();
	}
}

const TArray<TArray<SAssetListWidget::EAssetStatusFilter>>& SAssetListWidget::StatusFilterGroups()
{
	// Order matches the section titles in BuildStatusFilterMenu.
	static const TArray<TArray<EAssetStatusFilter>> Groups = {
		{ EAssetStatusFilter::NotDownloaded, EAssetStatusFilter::DownloadedNotImported,
		  EAssetStatusFilter::Imported, EAssetStatusFilter::Failed },
		{ EAssetStatusFilter::NoPakVersion, EAssetStatusFilter::HasPakVersion,
		  EAssetStatusFilter::PakOutOfDate, EAssetStatusFilter::NeedsPublish, EAssetStatusFilter::SourceUnknown },
		{ EAssetStatusFilter::Linked, EAssetStatusFilter::Unlinked },
	};
	return Groups;
}

bool SAssetListWidget::RowPassesStatusFilters(const FEditorAssetEntry& Row) const
{
	for (const TArray<EAssetStatusFilter>& Group : StatusFilterGroups())
	{
		bool bGroupActive = false;
		bool bGroupPassed = false;
		for (const EAssetStatusFilter Filter : Group)
		{
			if (_StatusFilters.Contains(Filter))
			{
				bGroupActive = true;
				bGroupPassed |= RowPassesStatusFilter(Filter, Row);
			}
		}
		if (bGroupActive && !bGroupPassed)
		{
			return false;
		}
	}
	return true;
}

bool SAssetListWidget::RowPassesStatusFilter(EAssetStatusFilter Filter, const FEditorAssetEntry& Row) const
{
	switch (Filter)
	{
	case EAssetStatusFilter::NotDownloaded:         return Row.State == EEditorAssetDownloadState::Available;
	case EAssetStatusFilter::DownloadedNotImported: return Row.State == EEditorAssetDownloadState::Downloaded;
	case EAssetStatusFilter::Imported:              return Row.State == EEditorAssetDownloadState::Imported;
	case EAssetStatusFilter::NoPakVersion:          return Row.PakVersion < 0;
	case EAssetStatusFilter::HasPakVersion:         return Row.PakVersion >= 0;
	// One bucket for every reason the pak has to be redone: a newer source upload (here or
	// behind the live pak) or content edited after the local export.
	case EAssetStatusFilter::PakOutOfDate:
		return Row.bSourceUpdateAvailable || Row.bLivePakSourceOutdated
			|| ClassifyPakFreshness(Row) == EPakFreshness::PakStale;
	case EAssetStatusFilter::SourceUnknown:         return Row.PakVersion >= 0 && Row.LivePakSourceHash.IsEmpty();
	case EAssetStatusFilter::NeedsPublish:          return ClassifyPakFreshness(Row) == EPakFreshness::Ready;
	case EAssetStatusFilter::Linked:                return _LinkedAssetIds.Contains(Row.AssetId);
	case EAssetStatusFilter::Unlinked:              return !_LinkedAssetIds.Contains(Row.AssetId);
	case EAssetStatusFilter::Failed:
		return Row.State == EEditorAssetDownloadState::Error
			|| Row.State == EEditorAssetDownloadState::ImportFailed;
	default:
		return true;
	}
}

TSharedRef<SWidget> SAssetListWidget::BuildStatusFilterMenu()
{
	// Stays open on toggle so several buckets can be checked in one visit.
	FMenuBuilder Menu(/*bInShouldCloseWindowAfterMenuSelection=*/false, nullptr);

	Menu.AddMenuEntry(
		LOCTEXT("StatusFilterClear", "Clear (show all)"),
		FText::GetEmpty(),
		FSlateIcon(),
		FUIAction(
			FExecuteAction::CreateSPLambda(this, [this]() { _StatusFilters.Reset(); ApplyFilter(); }),
			FCanExecuteAction::CreateSPLambda(this, [this]() { return _StatusFilters.Num() > 0; })));

	const FText SectionTitles[] = {
		LOCTEXT("StatusSectionState", "Download / import"),
		LOCTEXT("StatusSectionPak", "Pak"),
		LOCTEXT("StatusSectionLink", "Link"),
	};
	const TArray<TArray<EAssetStatusFilter>>& Groups = StatusFilterGroups();
	for (int32 GroupIndex = 0; GroupIndex < Groups.Num(); ++GroupIndex)
	{
		Menu.BeginSection(NAME_None, SectionTitles[GroupIndex]);
		for (const EAssetStatusFilter Filter : Groups[GroupIndex])
		{
			// The link filters need core's binding tables. Without a session they are
			// disabled rather than silently listing every asset as unlinked.
			const bool bNeedsSession = FilterNeedsBindings(Filter) && !_bLinkedKnown;
			// How many rows this bucket holds on its own, over every listed row: the search
			// box and the other buckets do not narrow it. The menu rebuilds on each open.
			int32 Count = 0;
			for (const TSharedPtr<FEditorAssetEntry>& Row : _AllRows)
			{
				Count += Row.IsValid() && RowPassesStatusFilter(Filter, *Row) ? 1 : 0;
			}
			Menu.AddMenuEntry(
				bNeedsSession
					? StatusFilterLabel(Filter)
					: FText::Format(LOCTEXT("StatusFilterCountFmt", "{0} ({1})"), StatusFilterLabel(Filter), FText::AsNumber(Count)),
				bNeedsSession
					? LOCTEXT("LinkFilterNeedsSession",
						"Needs a connected session: twin/model links live in the project's core module, "
						"which the Assets tab does not connect on its own.")
					: FText::GetEmpty(),
				FSlateIcon(),
				FUIAction(
					FExecuteAction::CreateSPLambda(this, [this, Filter]()
					{
						if (_StatusFilters.Remove(Filter) == 0)
						{
							_StatusFilters.Add(Filter);
						}
						ApplyFilter();
					}),
					FCanExecuteAction::CreateSPLambda(this, [this, Filter]()
					{
						return !FilterNeedsBindings(Filter) || _bLinkedKnown;
					}),
					FGetActionCheckState::CreateSPLambda(this, [this, Filter]()
					{
						return _StatusFilters.Contains(Filter) ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;
					})),
				NAME_None,
				EUserInterfaceActionType::ToggleButton);
		}
		Menu.EndSection();
	}

	return Menu.MakeWidget();
}

FText SAssetListWidget::GetSelectedStatusFilterText() const
{
	if (_StatusFilters.Num() == 0)
	{
		return LOCTEXT("StatusFilterAll", "All");
	}
	// Group order, not click order, so the label reads the same however it was built.
	TArray<FText> Labels;
	for (const TArray<EAssetStatusFilter>& Group : StatusFilterGroups())
	{
		for (const EAssetStatusFilter Filter : Group)
		{
			if (_StatusFilters.Contains(Filter))
			{
				Labels.Add(StatusFilterLabel(Filter));
			}
		}
	}
	return FText::Join(LOCTEXT("StatusFilterSeparator", ", "), Labels);
}

void SAssetListWidget::HandleDataChanged()
{
	RefreshFormats();
	RefreshRows();
}

void SAssetListWidget::HandleAuthStateChanged(ETurboTwinEditorAuthState /*NewState*/, ETurboTwinEditorAuthState /*OldState*/)
{
	// A connect/disconnect flips IsDataReady() and the "sign in" vs "loading" empty-state text
	// (and a reconnect gets a fresh subscription snapshot) — re-pull both queries.
	RefreshFormats();
	RefreshRows();
}

TSharedRef<ITableRow> SAssetListWidget::HandleGenerateRow(TSharedPtr<FEditorAssetEntry> Item, const TSharedRef<STableViewBase>& OwnerTable)
{
	const FString FormatChips = Item.IsValid() ? FString::Join(Item->Formats, TEXT(", ")) : FString();

	return SNew(STableRow<TSharedPtr<FEditorAssetEntry>>, OwnerTable)
		.Padding(FMargin(4.0f, 2.0f))
		[
			SNew(SHorizontalBox)

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(4.0f, 0.0f)
			[
				SNew(SCheckBox)
				.IsChecked_Lambda([this, Item]()
				{
					return Item.IsValid() && _CheckedAssetIds.Contains(Item->AssetId)
						? ECheckBoxState::Checked : ECheckBoxState::Unchecked;
				})
				.OnCheckStateChanged_Lambda([this, Item](ECheckBoxState NewState)
				{
					if (!Item.IsValid())
					{
						return;
					}
					if (NewState == ECheckBoxState::Checked)
					{
						_CheckedAssetIds.Add(Item->AssetId);
					}
					else
					{
						_CheckedAssetIds.Remove(Item->AssetId);
					}
				})
			]

			+ SHorizontalBox::Slot()
			.FillWidth(2.0f)
			.VAlign(VAlign_Center)
			.Padding(4.0f, 0.0f)
			[
				SNew(STextBlock)
				.Text(FText::FromString(Item.IsValid() ? Item->Name : FString()))
				// Category rides as a tooltip: its column duplicated Format for
				// most assets and got dropped for width.
				.ToolTipText(FText::FromString(Item.IsValid() ? Item->Category : FString()))
			]

			+ SHorizontalBox::Slot()
			.FillWidth(1.5f)
			.VAlign(VAlign_Center)
			.Padding(4.0f, 0.0f)
			[
				SNew(STextBlock)
				.Text(FText::FromString(FormatChips))
				.ColorAndOpacity(FSlateColor::UseSubduedForeground())
			]

			+ SHorizontalBox::Slot()
			.FillWidth(0.5f)
			.VAlign(VAlign_Center)
			.Padding(4.0f, 0.0f)
			[
				BuildVersionCell(Item)
			]

			+ SHorizontalBox::Slot()
			.FillWidth(0.5f)
			.VAlign(VAlign_Center)
			.Padding(4.0f, 0.0f)
			[
				BuildScopeCell(Item)
			]

			+ SHorizontalBox::Slot()
			.FillWidth(1.5f)
			.VAlign(VAlign_Center)
			.Padding(4.0f, 0.0f)
			[
				BuildStateCell(Item)
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(4.0f, 0.0f)
			[
				SNew(SBox)
				.WidthOverride(90.0f)
				[
					BuildActionsCell(Item)
				]
			]
		];
}

TSharedRef<SWidget> SAssetListWidget::BuildVersionCell(const TSharedPtr<FEditorAssetEntry>& Item) const
{
	if (!Item.IsValid() || Item->PakVersion < 0)
	{
		return SNew(STextBlock)
			.Text(LOCTEXT("NoVersionDash", "-"))
			.ColorAndOpacity(FSlateColor::UseSubduedForeground());
	}

	const uint64 AssetId = Item->AssetId;
	// Current version pinned behind a newer publish: "v<latest>(<current>)" in yellow.
	const bool bPinnedBehind = Item->LatestPakVersion > Item->PakVersion;
	const bool bSourceOutdated = Item->bLivePakSourceOutdated;
	const FText Current = FText::AsNumber(Item->PakVersion);
	const FText Latest = FText::AsNumber(Item->LatestPakVersion);
	const FText SourceTip = bSourceOutdated
		? LOCTEXT("VersionSourceOutdatedTip",
			"\n\nThis pak was cooked from a source file (glb, usd, ...) that has since been replaced by a newer upload. "
			"Re-download + reimport the source, re-export the pak and publish it.")
		: Item->LivePakSourceHash.IsEmpty()
		? LOCTEXT("VersionSourceUnknownTip", "\n\nThis pak does not record which source file it was cooked from (published before source tracking). "
			"Actions > Record live pak source records it without publishing.")
		: FText::GetEmpty();
	return SNew(STextBlock)
		.Text(bPinnedBehind
			? FText::Format(LOCTEXT("VersionPinnedFmt", "v{0}({1})"), Latest, Current)
			: bSourceOutdated
			? FText::Format(LOCTEXT("VersionOutdatedFmt", "v{0} !"), Current)
			: FText::Format(LOCTEXT("VersionFmt", "v{0}"), Current))
		.ToolTipText(FText::Format(LOCTEXT("VersionTipFmt", "{0}{1}"), bPinnedBehind
			? FText::Format(LOCTEXT("VersionPinnedTip",
				"Latest published pak is v{0}, but the current version is pinned to v{1}.\n"
				"Clients download v{1}. Switch the current version in the webclient's asset page to pick up v{0}."),
				Latest, Current)
			: LOCTEXT("VersionTip", "Published pak version in the asset module (live)."), SourceTip))
		// Fade-flash on a fresh publish: RefreshRows sets _VersionFlashUntil
		// when the number changes; the color lerps accent -> normal over the
		// window. The attribute re-evaluates every frame, so the fade is free.
		.ColorAndOpacity_Lambda([this, AssetId, bPinnedBehind, bSourceOutdated]() -> FSlateColor
		{
			if (const double* FlashUntil = _VersionFlashUntil.Find(AssetId))
			{
				const float Remaining = static_cast<float>(*FlashUntil - FPlatformTime::Seconds());
				if (Remaining > 0.0f)
				{
					const float Alpha = FMath::Clamp(Remaining / VersionFlashSeconds, 0.0f, 1.0f);
					// Editor body text is near-white, so accent -> white reads as
					// "flash then settle" without needing the style's foreground.
					return FSlateColor(FMath::Lerp(FLinearColor::White, AssetList_TurboTwinAccent, Alpha));
				}
			}
			return bSourceOutdated ? FSlateColor(AssetList_Warning)
				: bPinnedBehind ? FSlateColor(FLinearColor::Yellow) : FSlateColor::UseForeground();
		});
}

TSharedRef<SWidget> SAssetListWidget::BuildScopeCell(const TSharedPtr<FEditorAssetEntry>& Item) const
{
	// Org-wide assets live in the reserved scope; everything else is the project's own.
	const bool bOrg = Item.IsValid() && Item->Scope == AssetList_OrgScope;
	return SNew(STextBlock)
		.Text(bOrg ? LOCTEXT("ScopeOrg", "org") : LOCTEXT("ScopeProject", "project"))
		.ColorAndOpacity(FSlateColor::UseSubduedForeground())
		.ToolTipText(bOrg
			? LOCTEXT("ScopeOrgTip", "Organization asset: shared by every project in the org.")
			: FText::Format(LOCTEXT("ScopeProjectTip", "Project asset (scope \"{0}\")."),
				FText::FromString(Item.IsValid() ? Item->Scope : FString())));
}

TSharedRef<SWidget> SAssetListWidget::BuildStateCell(const TSharedPtr<FEditorAssetEntry>& Item) const
{
	// Status is TEXT ONLY: every action moved into BuildActionsCell's menu.
	if (!Item.IsValid())
	{
		return SNew(STextBlock).Text(FText::GetEmpty());
	}

	const uint64 AssetId = Item->AssetId;

	switch (Item->State)
	{
	case EEditorAssetDownloadState::Available:
		return SNew(STextBlock)
			.Text(LOCTEXT("Available", "Not downloaded"))
			.ColorAndOpacity(FSlateColor(FLinearColor::Gray));

	case EEditorAssetDownloadState::Downloading:
		// Live text: progress updates on every HTTP tick without a matching
		// OnDataChangedNative broadcast, so this reads GetDownloadProgress() directly each
		// time Slate re-evaluates the attribute rather than trusting Item->Progress's snapshot.
		return SNew(STextBlock)
			.Text_Lambda([this, AssetId]() -> FText
			{
				const UTurboTwinAssetImportSubsystem* Subsystem = GetImportSubsystem();
				const float Progress = Subsystem ? Subsystem->GetDownloadProgress(AssetId) : 0.0f;
				if (Progress < 0.0f)
				{
					return LOCTEXT("DownloadingIndeterminate", "Downloading...");
				}
				return FText::Format(LOCTEXT("DownloadingFmt", "{0}%"), FText::AsNumber(FMath::RoundToInt(Progress * 100.0f)));
			});

	case EEditorAssetDownloadState::Downloaded:
		return SNew(STextBlock)
			.Text(LOCTEXT("Downloaded", "Downloaded (not imported)"))
			.ColorAndOpacity(FSlateColor(FLinearColor::Yellow))
			.ToolTipText(FText::FromString(Item->CachePath));

	case EEditorAssetDownloadState::Importing:
		// No percentage tracked for import (unlike Downloading's live byte count) — a small
		// throbber plus static text.
		return SNew(SHorizontalBox)

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(0.0f, 0.0f, 4.0f, 0.0f)
			[
				SNew(SThrobber)
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(LOCTEXT("Importing", "Importing..."))
			];

	case EEditorAssetDownloadState::Imported:
		{
			if (Item->bForeignRecord)
			{
				// Record stamped with another org's asset module: the ids inside it mean
				// nothing here, and export/publish refuse it.
				// Delete-and-reimport is the exit.
				return SNew(STextBlock)
					.Text(LOCTEXT("ImportedForeign", "Imported from another org"))
					.ColorAndOpacity(FSlateColor(AssetList_Warning))
					.ToolTipText(FText::Format(
						LOCTEXT("ImportedForeignTip", "The import record was written while connected to asset module '{0}'. Export and publish refuse it from this org; delete the import folder and re-import to use it here.\n{1}"),
						FText::FromString(Item->SourceModule), FText::FromString(Item->CachePath)));
			}
			// Checked before pak freshness: a pak cooked from an outdated import is stale
			// whatever its publish state says.
			if (Item->bSourceUpdateAvailable)
			{
				return SNew(STextBlock)
					.Text(LOCTEXT("ImportedSourceNewer", "Source updated: re-download"))
					.ColorAndOpacity(FSlateColor(AssetList_Warning))
					.ToolTipText(FText::Format(
						LOCTEXT("ImportedSourceNewerTip", "A newer {0} was uploaded after this import. Actions > Re-download + reimport, then re-export and publish the pak.\n{1}"),
						FText::FromString(Item->ResolvedFormat), FText::FromString(Item->CachePath)));
			}
			// ListAssets fills the freshness fields only when a pak is on disk, so NoPak is the
			// old "no pak exported" case.
			const EPakFreshness Freshness = ClassifyPakFreshness(*Item);
			if (Freshness == EPakFreshness::NoPak && Item->bLivePakSourceOutdated)
			{
				// The import is current (not bSourceUpdateAvailable) but the live pak is not.
				return SNew(STextBlock)
					.Text(LOCTEXT("ImportedLiveOutdated", "Imported: export + publish"))
					.ColorAndOpacity(FSlateColor(AssetList_Warning))
					.ToolTipText(FText::Format(
						LOCTEXT("ImportedLiveOutdatedTip", "Live v{0} was cooked from an older source file than this import. Export the pak and publish it.\n{1}"),
						FText::AsNumber(Item->PakVersion), FText::FromString(Item->CachePath)));
			}
			if (Freshness == EPakFreshness::NoPak)
			{
				return SNew(STextBlock)
					.Text(LOCTEXT("Imported", "Imported ✓"))
					.ColorAndOpacity(FSlateColor(FLinearColor::Green))
					.ToolTipText(FText::FromString(Item->CachePath));
			}

			const FText LiveVersion = FText::AsNumber(Item->PakVersion);
			FText Label = LOCTEXT("ImportedExported", "Imported + exported ✓");
			FLinearColor Color = FLinearColor::Green;
			FText Verdict;
			switch (Freshness)
			{
			case EPakFreshness::PakStale:
				Label = LOCTEXT("ImportedPakStale", "Content changed: re-export + publish");
				Color = AssetList_Warning;
				Verdict = LOCTEXT("VerdictPakStale", "The content changed after the pak was exported: re-export, then publish.");
				break;
			case EPakFreshness::HashPending:
				Label = LOCTEXT("ImportedExportedChecking", "Imported + exported, checking");
				Verdict = LOCTEXT("VerdictHashPending", "Hashing the local pak to compare it with the live version...");
				break;
			case EPakFreshness::LiveSameSource:
				Label = LOCTEXT("ImportedLiveSameSource", "Exported + published ✓");
				Verdict = FText::Format(LOCTEXT("VerdictLiveSameSource",
					"Live v{0} is a different pak file cooked from the same source as this export: nothing to publish, "
					"unless you changed the content in Unreal and want that live."),
					LiveVersion);
				break;
			case EPakFreshness::LiveSourceUnknown:
				Label = FText::Format(LOCTEXT("ImportedLiveSourceUnknown", "Exported (live v{0} source unknown)"), LiveVersion);
				Color = FLinearColor::Gray;
				Verdict = FText::Format(LOCTEXT("VerdictLiveSourceUnknown",
					"Live v{0} was published after this export and does not record which source file it was cooked from "
					"(published before source tracking), so the two cannot be compared. Publish only if this export holds "
					"changes v{0} lacks; otherwise Actions > Record live pak source records it without publishing."),
					LiveVersion);
				break;
			case EPakFreshness::UpToDate:
				Label = LOCTEXT("ImportedUpToDate", "Exported + published ✓");
				Verdict = FText::Format(LOCTEXT("VerdictUpToDate", "The local pak is live v{0}: nothing to publish."), LiveVersion);
				break;
			case EPakFreshness::Ready:
			default:
				// Exported but not live: one step left, so not a green check.
				Label = LOCTEXT("ImportedReady", "Exported: publish");
				Color = AssetList_Warning;
				Verdict = Item->PakVersion < 0
					? LOCTEXT("VerdictReadyFirst", "Nothing published yet: ready to publish.")
					: Item->bLivePakSourceOutdated
					? FText::Format(LOCTEXT("VerdictReadyOutdatedLive", "Live v{0} was cooked from an older source file: publish this export to replace it."), LiveVersion)
					: Item->LivePakSourceHash.IsEmpty()
					? FText::Format(LOCTEXT("VerdictReadyUnknownSource",
						"Live v{0} does not record which source file it was cooked from, and this export is newer than it: "
						"publishing replaces v{0} and records the source."), LiveVersion)
					: FText::Format(LOCTEXT("VerdictReady", "The local pak does not match live v{0}: ready to publish."), LiveVersion);
				break;
			}
			const FText Published = Item->PakVersion < 0
				? LOCTEXT("FreshnessNeverPublished", "Published: never")
				: FText::Format(LOCTEXT("FreshnessPublished", "Published v{0}: {1}"), LiveVersion, AssetList_FormatUtc(Item->PublishedAtUtc));
			return SNew(STextBlock)
				.Text(Label)
				.ColorAndOpacity(FSlateColor(Color))
				.ToolTipText(FText::Format(
					LOCTEXT("FreshnessTip", "{0}\n\nContent changed: {1}\nPak exported: {2}\n{3}\n\n{4}"),
					Verdict, AssetList_FormatUtc(Item->ContentChangedAtUtc), AssetList_FormatUtc(Item->PakExportedAtUtc),
					Published, FText::FromString(Item->CachePath)));
		}

	case EEditorAssetDownloadState::ImportFailed:
		return SNew(STextBlock)
			.Text(LOCTEXT("ImportFailed", "Import failed"))
			.ColorAndOpacity(FSlateColor(FLinearColor::Red))
			.ToolTipText(FText::FromString(Item->Error));

	case EEditorAssetDownloadState::Error:
		return SNew(STextBlock)
			.Text(LOCTEXT("Error", "Error"))
			.ColorAndOpacity(FSlateColor(FLinearColor::Red))
			.ToolTipText(FText::FromString(Item->Error));

	case EEditorAssetDownloadState::NotAvailable:
	default:
		return SNew(STextBlock)
			.Text(LOCTEXT("NotAvailableDash", "—"))
			.ColorAndOpacity(FSlateColor(FLinearColor::Gray));
	}
}

TSharedRef<SWidget> SAssetListWidget::BuildActionsCell(const TSharedPtr<FEditorAssetEntry>& Item) const
{
	// States with nothing to do show a dash so the column reads as "no
	// actions" rather than "widget missing".
	const bool bHasActions = Item.IsValid() &&
		(Item->State == EEditorAssetDownloadState::Available ||
		 Item->State == EEditorAssetDownloadState::Downloaded ||
		 Item->State == EEditorAssetDownloadState::Imported ||
		 Item->State == EEditorAssetDownloadState::ImportFailed ||
		 Item->State == EEditorAssetDownloadState::Error);
	if (!bHasActions)
	{
		return SNew(STextBlock)
			.Text(LOCTEXT("NoActionsDash", "-"))
			.ColorAndOpacity(FSlateColor(FLinearColor::Gray));
	}

	// Copied (not referenced) into the delegates: the row's FEditorAssetEntry
	// is rebuilt fresh on every RefreshRows(), so a delegate must not hold a
	// reference into a snapshot replaced under it.
	const uint64 AssetId = Item->AssetId;
	const FString Slug = Item->Slug;
	// The row's own format, not the dropdown's: in "all" mode they differ.
	const FString RowFormat = Item->ResolvedFormat;
	TArray<FString> ObjectPaths = Item->ImportedObjectPaths;
	const EEditorAssetDownloadState State = Item->State;
	const EPakFreshness Freshness = ClassifyPakFreshness(*Item);
	const int32 PakVersion = Item->PakVersion;
	const bool bSourceUpdateAvailable = Item->bSourceUpdateAvailable;
	const bool bCanRecordSource = CanRecordLivePakSource(*Item);

	// Single-action states render the action DIRECTLY (one click beats two),
	// accent-tinted as the row's primary action. All three happen to route
	// through HandleDownloadClicked (its cache-hit path is the import/retry).
	if (State != EEditorAssetDownloadState::Imported)
	{
		const FText Label =
			State == EEditorAssetDownloadState::Available ? LOCTEXT("Download", "Download") :
			State == EEditorAssetDownloadState::Downloaded ? LOCTEXT("ImportCached", "Import") :
			LOCTEXT("RetryImportShort", "Retry");
		const FText Tip =
			State == EEditorAssetDownloadState::Available
				? LOCTEXT("DownloadTip", "Download the selected format's rendition into the local cache (auto-imports when enabled).")
			: State == EEditorAssetDownloadState::Error
				? LOCTEXT("RetryDownloadTip", "The download failed (see the Status tooltip). Resolve the rendition and download it again.")
				: LOCTEXT("ImportCachedTip", "Import the already-downloaded file (no re-download; cache is verified by hash).");
		return SNew(SButton)
			.ButtonStyle(&AccentButtonStyle)
			.HAlign(HAlign_Center)
			.Text(Label)
			.ToolTipText(Tip)
			.OnClicked(this, &SAssetListWidget::HandleDownloadClicked, AssetId, RowFormat);
	}

	return SNew(SComboButton)
		.OnGetMenuContent_Lambda([this, AssetId, Slug, RowFormat, ObjectPaths, Freshness, PakVersion, bSourceUpdateAvailable, bCanRecordSource]() -> TSharedRef<SWidget>
		{
			FMenuBuilder Menu(/*bInShouldCloseWindowAfterMenuSelection=*/true, nullptr);

			{
				const bool bHasObjects = ObjectPaths.Num() > 0;
				const bool bHasSlug = !Slug.IsEmpty();
				const bool bAlreadyExported = bHasSlug && AssetList_LocalPakExists(Slug, AssetId);

				Menu.AddMenuEntry(
					LOCTEXT("ShowInContentBrowser", "Show in Content Browser"),
					LOCTEXT("ShowInContentBrowserTooltip", "Sync the Content Browser to the imported asset(s)."),
					FSlateIcon(),
					FUIAction(
						FExecuteAction::CreateSPLambda(this, [this, ObjectPaths]() { HandleShowInContentBrowserClicked(ObjectPaths); }),
						FCanExecuteAction::CreateLambda([bHasObjects]() { return bHasObjects; })));

				Menu.AddMenuEntry(
					LOCTEXT("Redownload", "Re-download + reimport"),
					bSourceUpdateAvailable
						? LOCTEXT("RedownloadTip", "Download the newest uploaded version of the source and import it over this asset. Re-export and publish the pak afterwards.")
						: LOCTEXT("RedownloadUpToDateTip", "The imported content already matches the newest uploaded source."),
					FSlateIcon(),
					FUIAction(
						// A plain download: FinishDownload imports because the new file's hash
						// differs from the import record's.
						FExecuteAction::CreateSPLambda(this, [this, AssetId, RowFormat]() { HandleDownloadClicked(AssetId, RowFormat); }),
						FCanExecuteAction::CreateLambda([bSourceUpdateAvailable]() { return bSourceUpdateAvailable; })));

				Menu.AddMenuEntry(
					LOCTEXT("Reimport", "Reimport"),
					LOCTEXT("ReimportTip",
						"Re-run the import from the already-downloaded file (no re-download), replacing this asset's imported content. "
						"Useful after changing import settings such as the USD setting that combines an import into fewer meshes."),
					FSlateIcon(),
					FUIAction(FExecuteAction::CreateSPLambda(this, [this, AssetId, RowFormat]()
					{
						// Not HandleDownloadClicked: a plain download of already-imported
						// content stops at Imported (FinishDownload's record-hash gate).
						if (UTurboTwinAssetImportSubsystem* Subsystem = GetImportSubsystem())
						{
							Subsystem->DownloadRendition(AssetId, RowFormat, /*bForceImport*/ true);
						}
					})));

				Menu.AddMenuEntry(
					bAlreadyExported
						? LOCTEXT("ReExportPak", "Re-export pak")
						: LOCTEXT("ExportPak", "Export pak"),
					bAlreadyExported
						? LOCTEXT("ReExportPakTooltip", "A pak for this asset already exists on disk. Cook again from the CURRENT content of its imported folder, overwriting the previous pak + sidecars.")
						: LOCTEXT("ExportPakTooltip", "Cook the current content of this asset's imported folder into a pak + sidecars under {ProjectDir}/TurboTwin/Paks/."),
					FSlateIcon(),
					FUIAction(
						FExecuteAction::CreateSPLambda(this, [this, Slug, RowFormat]() { HandleExportPakClicked(Slug, RowFormat); }),
						FCanExecuteAction::CreateLambda([bHasSlug]() { return bHasSlug; })));

				Menu.AddMenuEntry(
					LOCTEXT("PublishPak", "Publish pak"),
					LOCTEXT("PublishPakTooltip", "Upload the exported pak to the per-org asset module via the installed TurboTwin launcher (package-on-demand). Clients pick up the new version on next resolve."),
					FSlateIcon(),
					FUIAction(
						FExecuteAction::CreateSPLambda(this, [this, Slug, AssetId, Freshness, PakVersion]() { HandlePublishPakClicked(Slug, AssetId, Freshness, PakVersion); }),
						FCanExecuteAction::CreateLambda([bAlreadyExported]() { return bAlreadyExported; })));

				Menu.AddMenuEntry(
					LOCTEXT("RecordSource", "Record live pak source"),
					bCanRecordSource
						? LOCTEXT("RecordSourceTip", "Record this import's source file on the live pak without publishing a new version, so a later source upload flags it as out of date.")
						: LOCTEXT("RecordSourceNotNeededTip", "Only for a live pak that does not record its source yet, with an import that matches the newest source upload."),
					FSlateIcon(),
					FUIAction(
						FExecuteAction::CreateSPLambda(this, [this, AssetId]() { HandleRecordSourceClicked({ AssetId }); }),
						FCanExecuteAction::CreateLambda([bCanRecordSource]() { return bCanRecordSource; })));
			}

			return Menu.MakeWidget();
		})
		.ButtonContent()
		[
			SNew(STextBlock)
			.Text(LOCTEXT("RowActions", "Actions"))
		];
}

TSharedRef<SWidget> SAssetListWidget::BuildGlobalActionsMenu()
{
	FMenuBuilder Menu(/*bInShouldCloseWindowAfterMenuSelection=*/true, nullptr);

	// The menu content rebuilds on every open (SComboButton OnGetMenuContent),
	// so the labels can reflect the live selection: with rows checked every
	// action narrows to them ("<Action> Selected (N)"); with none checked it
	// is the classic all-rows pass.
	const int32 CheckedCount = _CheckedAssetIds.Num();
	const auto ActionLabel = [CheckedCount](const FText& AllLabel, const FText& SelectedLabel) -> FText
	{
		return CheckedCount > 0
			? FText::Format(LOCTEXT("ActionSelectedFmt", "{0} ({1})"), SelectedLabel, FText::AsNumber(CheckedCount))
			: AllLabel;
	};
	const FText ScopeNote = CheckedCount > 0
		? LOCTEXT("ScopeSelected", " Runs only on the checked rows.")
		: LOCTEXT("ScopeAll", " Check rows to narrow this to a selection.");

	// Sync / Import / Export act on each row's own format: the selected one, or with "all"
	// or several checked, the format the row's Status cell is showing.
	const FText FormatNote = GetSingleFormat().IsEmpty()
		? LOCTEXT("PerRowFormat", " Each asset uses the format its row shows.")
		: FText::GetEmpty();

	Menu.AddMenuEntry(
		ActionLabel(LOCTEXT("SyncAll", "Sync All"), LOCTEXT("SyncSelected", "Sync Selected")),
		FText::Format(LOCTEXT("SyncAllTooltip",
			"Download the selected format for every listed asset that has it and isn't cached yet.{0}{1}"), ScopeNote, FormatNote),
		FSlateIcon(),
		FUIAction(FExecuteAction::CreateSPLambda(this, [this]() { HandleSyncAllClicked(); })));

	Menu.AddMenuEntry(
		ActionLabel(LOCTEXT("ImportAll", "Import All"), LOCTEXT("ImportSelected", "Import Selected")),
		FText::Format(LOCTEXT("ImportAllTooltip",
			"Import every already-downloaded asset of the selected format that has not been imported yet "
			"(plus any whose import failed). One at a time; no re-download. Already-imported assets are left alone.{0}{1}"), ScopeNote, FormatNote),
		FSlateIcon(),
		FUIAction(FExecuteAction::CreateSPLambda(this, [this]() { HandleImportAllClicked(); })));

	Menu.AddMenuEntry(
		ActionLabel(LOCTEXT("ReimportAll", "Reimport All"), LOCTEXT("ReimportSelected", "Reimport Selected")),
		FText::Format(LOCTEXT("ReimportAllTooltip",
			"Import every already-downloaded asset of the selected format again, including ones already imported, "
			"replacing their content. One at a time; no re-download. Use after an import pipeline or settings change.{0}{1}"), ScopeNote, FormatNote),
		FSlateIcon(),
		FUIAction(FExecuteAction::CreateSPLambda(this, [this]()
		{
			if (UTurboTwinAssetImportSubsystem* Subsystem = GetImportSubsystem())
			{
				Subsystem->ImportAllCached(GetSingleFormat(), _SelectedFormats.Array(), _CheckedAssetIds, /*bReimport*/ true);
			}
		})));

	Menu.AddMenuEntry(
		ActionLabel(LOCTEXT("ExportAll", "Export All"), LOCTEXT("ExportSelected", "Export Selected")),
		FText::Format(LOCTEXT("ExportAllTooltip",
			"Cook every Imported asset into a per-asset pak + sidecars. Assets whose pak already exists on disk are skipped unless "
			"\"Re-export existing\" is checked; a pak older than its content is always re-exported.{0}{1}"), ScopeNote, FormatNote),
		FSlateIcon(),
		FUIAction(FExecuteAction::CreateSPLambda(this, [this]() { HandleExportAllClicked(); })));

	Menu.AddMenuEntry(
		ActionLabel(LOCTEXT("PublishAll", "Publish All"), LOCTEXT("PublishSelected", "Publish Selected")),
		FText::Format(LOCTEXT("PublishAllTooltip",
			"Upload every exported pak to the per-org asset module in ONE launcher package-on-demand run. "
			"Assets that already have a published version are skipped unless \"Re-publish existing\" is checked "
			"(re-publishing mints a new version; clients pick it up on next resolve), except where the live pak is "
			"cooked from an outdated source. Paks older than their content or imported from an outdated source are "
			"always skipped.{0}"), ScopeNote),
		FSlateIcon(),
		FUIAction(FExecuteAction::CreateSPLambda(this, [this]() { HandlePublishAllClicked(); })));

	// Same scope rule as the other actions: the checked rows, else every row.
	TArray<uint64> RecordIds;
	for (const TSharedPtr<FEditorAssetEntry>& Row : _AllRows)
	{
		if (Row.IsValid() && CanRecordLivePakSource(*Row) && (CheckedCount == 0 || _CheckedAssetIds.Contains(Row->AssetId)))
		{
			RecordIds.Add(Row->AssetId);
		}
	}
	const bool bAnyToRecord = RecordIds.Num() > 0;
	Menu.AddMenuEntry(
		FText::Format(LOCTEXT("RecordSourceAll", "Record live pak source ({0})"), FText::AsNumber(RecordIds.Num())),
		FText::Format(LOCTEXT("RecordSourceAllTooltip",
			"Record the imported source file on every live pak that does not record one yet, without publishing new "
			"versions. Asks first when a live pak is not your exported pak.{0}"), ScopeNote),
		FSlateIcon(),
		FUIAction(
			FExecuteAction::CreateSPLambda(this, [this, RecordIds]() { HandleRecordSourceClicked(RecordIds); }),
			FCanExecuteAction::CreateLambda([bAnyToRecord]() { return bAnyToRecord; })));

	Menu.AddSeparator();

	Menu.AddMenuEntry(
		LOCTEXT("ExportAllIncludeExisting", "Re-export existing"),
		LOCTEXT("ExportAllIncludeExistingTooltip",
			"When checked, Export All also re-cooks assets whose pak already exists on disk (overwriting it). "
			"When unchecked, only assets without a pak are exported."),
		FSlateIcon(),
		FUIAction(
			FExecuteAction::CreateSPLambda(this, [this]()
			{
				HandleExportAllIncludeExistingChanged(
					GetExportAllIncludeExistingState() == ECheckBoxState::Checked
						? ECheckBoxState::Unchecked : ECheckBoxState::Checked);
			}),
			FCanExecuteAction(),
			FGetActionCheckState::CreateSPLambda(this, [this]() { return GetExportAllIncludeExistingState(); })),
		NAME_None,
		EUserInterfaceActionType::ToggleButton);

	Menu.AddMenuEntry(
		LOCTEXT("PublishAllIncludeExisting", "Re-publish existing"),
		LOCTEXT("PublishAllIncludeExistingTooltip",
			"When checked, Publish All also re-uploads paks that already have a published version in the asset "
			"module (each upload mints a NEW version). When unchecked, only never-published paks are uploaded."),
		FSlateIcon(),
		FUIAction(
			FExecuteAction::CreateSPLambda(this, [this]()
			{
				_bPublishAllIncludeExisting = !_bPublishAllIncludeExisting;
			}),
			FCanExecuteAction(),
			FGetActionCheckState::CreateSPLambda(this, [this]()
			{
				return _bPublishAllIncludeExisting ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;
			})),
		NAME_None,
		EUserInterfaceActionType::ToggleButton);

	return Menu.MakeWidget();
}

FReply SAssetListWidget::HandleDownloadClicked(uint64 AssetId, FString Format) const
{
	if (UTurboTwinAssetImportSubsystem* Subsystem = GetImportSubsystem())
	{
		Subsystem->DownloadRendition(AssetId, Format);
	}
	return FReply::Handled();
}

FReply SAssetListWidget::HandleShowInContentBrowserClicked(TArray<FString> ObjectPaths) const
{
	if (ObjectPaths.Num() == 0)
	{
		return FReply::Handled();
	}

	// FAssetData via the registry, not LoadObject — syncing the Content Browser doesn't need
	// the asset loaded into memory, just its registry entry.
	const IAssetRegistry& AssetRegistry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();

	TArray<FAssetData> AssetDataList;
	AssetDataList.Reserve(ObjectPaths.Num());
	for (const FString& ObjectPath : ObjectPaths)
	{
		const FAssetData Data = AssetRegistry.GetAssetByObjectPath(FSoftObjectPath(ObjectPath));
		if (Data.IsValid())
		{
			AssetDataList.Add(Data);
		}
	}

	if (AssetDataList.Num() > 0)
	{
		FContentBrowserModule& ContentBrowserModule = FModuleManager::LoadModuleChecked<FContentBrowserModule>(TEXT("ContentBrowser"));
		ContentBrowserModule.Get().SyncBrowserToAssets(AssetDataList);
	}

	return FReply::Handled();
}

FReply SAssetListWidget::HandleExportPakClicked(FString Slug, FString Format) const
{
	if (!Slug.IsEmpty())
	{
		TArray<FString> ExcludedPayloads;
		if (!ConfirmPayloadSelection({ Slug }, ExcludedPayloads))
		{
			return FReply::Handled();
		}
		FTurboTwinPakExportLauncher::LaunchForSlugs({ Slug }, ExcludedPayloads, Format);
	}
	return FReply::Handled();
}

FReply SAssetListWidget::HandlePublishPakClicked(FString Slug, uint64 AssetId, EPakFreshness Freshness, int32 PakVersion) const
{
	// The cases Publish All skips, plus a publish that changes nothing source-wise: ask
	// instead, since the user picked this row.
	if (Freshness == EPakFreshness::SourceUpdated || Freshness == EPakFreshness::PakStale
		|| Freshness == EPakFreshness::LiveSameSource || Freshness == EPakFreshness::LiveSourceUnknown)
	{
		const FText Reason = Freshness == EPakFreshness::SourceUpdated
			? LOCTEXT("ConfirmPublishSourceUpdated",
				"A newer source file was uploaded after this asset was imported, so the pak is cooked from the old source. "
				"Re-download + reimport, then re-export to publish the new source.")
			: Freshness == EPakFreshness::PakStale
			? LOCTEXT("ConfirmPublishStale",
				"This asset's content changed after its pak was exported, so the pak does not contain those changes. Re-export first to publish them.")
			: Freshness == EPakFreshness::LiveSameSource
			? FText::Format(LOCTEXT("ConfirmPublishLiveSameSource",
				"Live v{0} is already cooked from the same source file. Publishing mints a new version, which only matters if you changed the content in Unreal."),
				FText::AsNumber(PakVersion))
			: FText::Format(LOCTEXT("ConfirmPublishLiveSourceUnknown",
				"Live v{0} was published after this pak was exported and does not record its source file. Publishing replaces it with this "
				"export, including any Unreal changes v{0} has that this export lacks."),
				FText::AsNumber(PakVersion));
		const EAppReturnType::Type Answer = FMessageDialog::Open(EAppMsgCategory::Warning, EAppMsgType::YesNo,
			FText::Format(LOCTEXT("ConfirmPublishFmt", "{0}\n\nPublish anyway?"), Reason),
			LOCTEXT("ConfirmPublishTitle", "Publish pak"));
		if (Answer != EAppReturnType::Yes)
		{
			return FReply::Handled();
		}
	}

	// The pak stem is the slug minus its trailing _{AssetId} uniquifier, the
	// same derivation AssetList_LocalPakExists uses for the button's enabled
	// state, so an enabled button always resolves to a real pak.
	FString PakStem = Slug;
	const FString IdSuffix = FString::Printf(TEXT("_%llu"), AssetId);
	if (PakStem.EndsWith(IdSuffix))
	{
		PakStem.LeftChopInline(IdSuffix.Len());
	}
	if (!PakStem.IsEmpty())
	{
		FTurboTwinPakPublishLauncher::LaunchForStem(PakStem);
	}
	return FReply::Handled();
}

void SAssetListWidget::HandleRecordSourceClicked(TArray<uint64> AssetIds) const
{
	const UTurboTwinAssetImportSubsystem* Subsystem = GetImportSubsystem();
	if (!Subsystem)
	{
		return;
	}
	// Re-read the rows: the ids came from a menu built on an earlier snapshot.
	TArray<TSharedPtr<FEditorAssetEntry>> Rows;
	int32 Assumed = 0;
	for (const TSharedPtr<FEditorAssetEntry>& Row : _AllRows)
	{
		if (Row.IsValid() && AssetIds.Contains(Row->AssetId) && CanRecordLivePakSource(*Row))
		{
			Rows.Add(Row);
			// Exact only when the live pak IS the local export, which is cooked from the import.
			Assumed += ClassifyPakFreshness(*Row) == EPakFreshness::UpToDate ? 0 : 1;
		}
	}
	if (Rows.Num() == 0)
	{
		return;
	}
	if (Assumed > 0)
	{
		const EAppReturnType::Type Answer = FMessageDialog::Open(EAppMsgCategory::Warning, EAppMsgType::YesNo,
			FText::Format(LOCTEXT("ConfirmRecordSource",
				"{0} of {1} live pak(s) are not your exported pak, so nothing proves which source file they were cooked from. "
				"Recording marks them as cooked from the source you have imported now. If one was cooked from an older "
				"source, it will not be flagged as out of date.\n\nRecord the source anyway?"),
				FText::AsNumber(Assumed), FText::AsNumber(Rows.Num())),
			LOCTEXT("ConfirmRecordSourceTitle", "Record live pak source"));
		if (Answer != EAppReturnType::Yes)
		{
			return;
		}
	}

	int32 Recorded = 0;
	for (const TSharedPtr<FEditorAssetEntry>& Row : Rows)
	{
		FString Error;
		if (Subsystem->RecordLivePakSource(Row->LivePakVersionId, Row->LivePakFileId, Row->ImportedSourceHash, Error))
		{
			++Recorded;
		}
		else
		{
			UE_LOG(LogTemp, Warning, TEXT("SAssetListWidget: Record source for %s (asset %llu) skipped: %s"), *Row->Name, Row->AssetId, *Error);
		}
	}
	FNotificationInfo Info(FText::Format(
		LOCTEXT("RecordSourceDone", "Recording the source on {0} of {1} live pak(s). Rows update when the asset module confirms; a refusal is in the log."),
		FText::AsNumber(Recorded), FText::AsNumber(Rows.Num())));
	Info.ExpireDuration = 8.0f;
	FSlateNotificationManager::Get().AddNotification(Info);
}

bool SAssetListWidget::ShouldShowEmptyState() const
{
	const UTurboTwinAssetImportSubsystem* Subsystem = GetImportSubsystem();
	if (!Subsystem || !Subsystem->IsDataReady())
	{
		return true;
	}
	return _AllRows.Num() == 0;
}

EVisibility SAssetListWidget::GetEmptyStateVisibility() const
{
	return ShouldShowEmptyState() ? EVisibility::Visible : EVisibility::Collapsed;
}

EVisibility SAssetListWidget::GetListVisibility() const
{
	return ShouldShowEmptyState() ? EVisibility::Collapsed : EVisibility::Visible;
}

FText SAssetListWidget::GetEmptyStateText() const
{
	const UTurboTwinAssetImportSubsystem* Subsystem = GetImportSubsystem();
	if (!Subsystem || !Subsystem->IsDataReady())
	{
		const UTurboTwinEditorAuthSubsystem* AuthSubsystem = GetAuthSubsystem();
		const bool bConnected = AuthSubsystem && AuthSubsystem->GetState() == ETurboTwinEditorAuthState::Connected;
		return bConnected
			? LOCTEXT("Loading", "Loading asset tables...")
			: LOCTEXT("SignIn", "Sign in on the Auth tab to browse assets.");
	}
	return LOCTEXT("NoAssets", "No assets visible for this project (check scope grants).");
}

#undef LOCTEXT_NAMESPACE
