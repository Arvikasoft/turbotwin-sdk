// Copyright 2026 Arvikasoft.

#include "Widgets/SLevelListWidget.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "ContentBrowserModule.h"
#include "Dom/JsonObject.h"
#include "IContentBrowserSingleton.h"
#include "Modules/ModuleManager.h"
#include "Editor.h"
#include "Engine/World.h"
#include "Export/PakExportLauncher.h"
#include "Export/PakPublishLauncher.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "Framework/Notifications/NotificationManager.h"
#include "HAL/FileManager.h"
#include "Helpers/STDBHelperUtilities.h"
#include "Import/TurboTwinAssetImportSubsystem.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "ModuleBindings/TTaSpacetimeDBClient.g.h"
#include "ModuleBindings/Tables/TTaAssetMetadataTable.g.h"
#include "ModuleBindings/Tables/TTaMyAssetFileTable.g.h"
#include "ModuleBindings/Tables/TTaMyAssetRenditionTable.g.h"
#include "ModuleBindings/Tables/TTaMyAssetTable.g.h"
#include "ModuleBindings/Tables/TTaMyAssetVersionTable.g.h"
#include "ModuleBindings/TTcSpacetimeDBClient.g.h"
#include "ProjectSettings/TurboTwinSettings.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Styles/TurboTwinIcons.h"
#include "Styling/AppStyle.h"
#include "Styling/StyleColors.h"
#include "TurboTwinConfigOverrides.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Views/STableRow.h"

#define LOCTEXT_NAMESPACE "SLevelListWidget"

namespace
{
	/** Tags column is comma separated; a level pak carries "level" (package-on-demand sets it). */
	bool LevelList_HasLevelTag(const FString& Tags)
	{
		TArray<FString> Parts;
		Tags.ParseIntoArray(Parts, TEXT(","), /*InCullEmpty=*/true);
		return Parts.ContainsByPredicate([](const FString& Tag) { return Tag.TrimStartAndEnd().Equals(TEXT("level"), ESearchCase::IgnoreCase); });
	}

	/** Syncs the Content Browser to the map package (registry entry only, the map is not loaded). */
	void LevelList_FindInContentBrowser(const FString& Map)
	{
		const IAssetRegistry& AssetRegistry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
		TArray<FAssetData> AssetDataList;
		AssetRegistry.GetAssetsByPackageName(FName(*Map), AssetDataList);
		if (AssetDataList.Num() > 0)
		{
			FContentBrowserModule& ContentBrowserModule = FModuleManager::LoadModuleChecked<FContentBrowserModule>(TEXT("ContentBrowser"));
			ContentBrowserModule.Get().SyncBrowserToAssets(AssetDataList);
		}
	}

	/** Reads "map" from a level JSON (asset_metadata "level" value or the .asset.json sidecar). */
	void LevelList_ReadLevelJson(const FString& Json, FString& OutMap)
	{
		TSharedPtr<FJsonObject> Obj;
		if (!Json.IsEmpty() && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Obj) && Obj.IsValid())
		{
			Obj->TryGetStringField(TEXT("map"), OutMap);
		}
	}

	void LevelList_FailToast(const FText& Text)
	{
		FNotificationInfo Info(Text);
		Info.ExpireDuration = 8.0f;
		if (TSharedPtr<SNotificationItem> Item = FSlateNotificationManager::Get().AddNotification(Info))
		{
			Item->SetCompletionState(SNotificationItem::CS_Fail);
		}
	}

	/** A map path a writer may store: long package path, no dot (no object path, no extension). */
	bool LevelList_IsValidMapPath(const FString& Map)
	{
		return !Map.Contains(TEXT(".")) && FPackageName::IsValidLongPackageName(Map);
	}
}

BEGIN_SLATE_FUNCTION_BUILD_OPTIMIZATION
void SLevelListWidget::Construct(const FArguments& InArgs)
{
	if (UTurboTwinAssetImportSubsystem* ImportSubsystem = GEditor ? GEditor->GetEditorSubsystem<UTurboTwinAssetImportSubsystem>() : nullptr)
	{
		_OnDataChangedHandle = ImportSubsystem->OnDataChangedNative.AddSP(this, &SLevelListWidget::RefreshRows);
	}
	if (UTurboTwinEditorAuthSubsystem* AuthSubsystem = GetAuthSubsystem())
	{
		_OnAuthStateChangedHandle = AuthSubsystem->OnStateChangedNative.AddSP(this, &SLevelListWidget::HandleAuthStateChanged);
		_OnStartupMapChangedHandle = AuthSubsystem->OnStartupMapChangedNative.AddSP(this, &SLevelListWidget::RefreshRows);
	}

	RefreshRows();

	const auto HeaderCell = [](const FText& Label) -> TSharedRef<SWidget>
	{
		return SNew(STextBlock).Text(Label).Font(FAppStyle::GetFontStyle("BoldFont"));
	};

	ChildSlot
	[
		SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush("Brushes.Panel"))
		.Padding(FMargin(8.0f))
		[
			SNew(SVerticalBox)

			// Toolbar: Export new level (map picker) and Refresh (local exports land on
			// disk without any signal).
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(FMargin(4.0f, 2.0f))
			.HAlign(HAlign_Right)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.Padding(0.0f, 0.0f, 8.0f, 0.0f)
				[
					SNew(SButton)
					.Text(LOCTEXT("ExportNewLevel", "Export new level..."))
					.ToolTipText(LOCTEXT("ExportNewLevelTip", "Pick a map and cook it into Levels/<stem>.pak with its sidecars. Package the project first; the map must not be the level open in the editor."))
					.OnClicked_Lambda([this]()
					{
						FOpenAssetDialogConfig PickerConfig;
						PickerConfig.DialogTitleOverride = LOCTEXT("ExportNewLevelPickerTitle", "Export level to pak");
						PickerConfig.AssetClassNames.Add(UWorld::StaticClass()->GetClassPathName());
						PickerConfig.bAllowMultipleSelection = false;
						const TArray<FAssetData> Picked = FModuleManager::LoadModuleChecked<FContentBrowserModule>(TEXT("ContentBrowser"))
							.Get().CreateModalOpenAssetDialog(PickerConfig);
						if (Picked.Num() == 1)
						{
							FTurboTwinPakExportLauncher::LaunchForMap(Picked[0].PackageName.ToString());
							RefreshRows();
						}
						return FReply::Handled();
					})
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				[
					SNew(SButton)
					.Text(LOCTEXT("Refresh", "Refresh"))
					.OnClicked_Lambda([this]() { RefreshRows(); return FReply::Handled(); })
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
				.Visibility(this, &SLevelListWidget::GetListVisibility)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(2.5f).Padding(4.0f, 0.0f)[ HeaderCell(LOCTEXT("ColMap", "Map")) ]
					+ SHorizontalBox::Slot().FillWidth(1.5f).Padding(4.0f, 0.0f)[ HeaderCell(LOCTEXT("ColName", "Name")) ]
					+ SHorizontalBox::Slot().FillWidth(0.8f).Padding(4.0f, 0.0f)[ HeaderCell(LOCTEXT("ColVersion", "Version")) ]
					+ SHorizontalBox::Slot().FillWidth(0.8f).Padding(4.0f, 0.0f)[ HeaderCell(LOCTEXT("ColSize", "Size")) ]
					+ SHorizontalBox::Slot().FillWidth(0.8f).Padding(4.0f, 0.0f)[ HeaderCell(LOCTEXT("ColScope", "Scope")) ]
					+ SHorizontalBox::Slot().FillWidth(1.4f).Padding(4.0f, 0.0f)[ HeaderCell(LOCTEXT("ColStatus", "Status")) ]
					+ SHorizontalBox::Slot().AutoWidth().Padding(4.0f, 0.0f)
					[
						SNew(SBox)
						.WidthOverride(50.0f)
						.ToolTipText(FText::Format(LOCTEXT("ColStartupTip", "Startup map of project {0} (project_config)."),
							FText::FromString(TurboTwinConfig::GetProjectName())))
						[
							HeaderCell(LOCTEXT("ColStartup", "Startup"))
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(4.0f, 0.0f)
					[
						SNew(SBox).WidthOverride(90.0f)[ HeaderCell(LOCTEXT("ColActions", "Actions")) ]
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
					SAssignNew(_ListView, SListView<TSharedPtr<FLevelListRow>>)
					.ListItemsSource(&_Rows)
					.OnGenerateRow(this, &SLevelListWidget::HandleGenerateRow)
					// Single for the hover highlight, same as SAssetListWidget.
					.SelectionMode(ESelectionMode::Single)
					.Visibility(this, &SLevelListWidget::GetListVisibility)
				]

				+ SOverlay::Slot()
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.AutoWrapText(true)
					.Justification(ETextJustify::Center)
					.Text(this, &SLevelListWidget::GetEmptyStateText)
					.Visibility(this, &SLevelListWidget::GetEmptyStateVisibility)
				]
			]
		]
	];
}
END_SLATE_FUNCTION_BUILD_OPTIMIZATION

SLevelListWidget::~SLevelListWidget()
{
	// GEditor may already be null during shutdown, same guard as SAssetListWidget.
	if (!GEditor)
	{
		return;
	}
	if (_OnDataChangedHandle.IsValid())
	{
		if (UTurboTwinAssetImportSubsystem* ImportSubsystem = GEditor->GetEditorSubsystem<UTurboTwinAssetImportSubsystem>())
		{
			ImportSubsystem->OnDataChangedNative.Remove(_OnDataChangedHandle);
		}
	}
	if (UTurboTwinEditorAuthSubsystem* AuthSubsystem = GEditor->GetEditorSubsystem<UTurboTwinEditorAuthSubsystem>())
	{
		AuthSubsystem->OnStateChangedNative.Remove(_OnAuthStateChangedHandle);
		AuthSubsystem->OnStartupMapChangedNative.Remove(_OnStartupMapChangedHandle);
	}
}

UTurboTwinEditorAuthSubsystem* SLevelListWidget::GetAuthSubsystem() const
{
	return GEditor ? GEditor->GetEditorSubsystem<UTurboTwinEditorAuthSubsystem>() : nullptr;
}

void SLevelListWidget::HandleAuthStateChanged(ETurboTwinEditorAuthState /*NewState*/, ETurboTwinEditorAuthState /*OldState*/)
{
	RefreshRows();
}

void SLevelListWidget::RefreshRows()
{
	_Rows.Reset();

	FString StartupMap;
	const UTurboTwinEditorAuthSubsystem* AuthSubsystem = GetAuthSubsystem();
	_bStartupMapKnown = AuthSubsystem && AuthSubsystem->GetProjectStartupMap(StartupMap);

	// Lowercased trimmed names of every non-level asset: a level stem matching one is a
	// clash (package-on-demand converges by name, see FTurboTwinPakExportLauncher::LaunchForMap).
	TSet<FString> NonLevelNames;
	TMap<FString, TSharedPtr<FLevelListRow>> RowsByName;

	UTTaDbConnection* Conn = FSTDBHelperUtilities::GetAssetConnection();
	if (Conn && Conn->Db && Conn->Db->MyAsset)
	{
		// Views are Iter()-only: one pass each into lookup maps.
		TMap<uint64, uint64> PakVersionIdByAsset;
		if (Conn->Db->MyAssetRendition)
		{
			for (const FTTaAssetRenditionType& Rendition : Conn->Db->MyAssetRendition->Iter())
			{
				if (Rendition.CurrentVersionId.bHasValue && Rendition.Format.Equals(TEXT("pak"), ESearchCase::IgnoreCase))
				{
					PakVersionIdByAsset.Add(Rendition.AssetId, Rendition.CurrentVersionId.Value);
				}
			}
		}
		TMap<uint64, int32> VersionNumberById;
		TMap<uint64, FDateTime> PublishedAtById;
		if (Conn->Db->MyAssetVersion)
		{
			for (const FTTaAssetVersionType& Version : Conn->Db->MyAssetVersion->Iter())
			{
				VersionNumberById.Add(Version.VersionId, static_cast<int32>(Version.Version));
				PublishedAtById.Add(Version.VersionId, (Version.PublishedAt.bHasValue ? Version.PublishedAt.Value : Version.CreatedAt).ToFDateTime());
			}
		}
		// version_id -> primary file (explicit is_primary wins, else the first seen).
		TMap<uint64, FTTaAssetFileType> PrimaryFileByVersion;
		if (Conn->Db->MyAssetFile)
		{
			for (const FTTaAssetFileType& File : Conn->Db->MyAssetFile->Iter())
			{
				const FTTaAssetFileType* Existing = PrimaryFileByVersion.Find(File.VersionId);
				if (!Existing || (File.IsPrimary && !Existing->IsPrimary))
				{
					PrimaryFileByVersion.Add(File.VersionId, File);
				}
			}
		}

		for (const FTTaAssetType& Asset : Conn->Db->MyAsset->Iter())
		{
			if (Asset.Category != ETTaAssetCategoryType::Pak || !LevelList_HasLevelTag(Asset.Tags))
			{
				NonLevelNames.Add(Asset.Name.TrimStartAndEnd().ToLower());
				continue;
			}

			TSharedPtr<FLevelListRow> Row = MakeShared<FLevelListRow>();
			Row->Name = Asset.Name;
			Row->Map = Asset.Description;
			Row->bPublished = true;
			Row->AssetId = Asset.AssetId;
			Row->Scope = Asset.Scope;
			if (const uint64* VersionId = PakVersionIdByAsset.Find(Asset.AssetId))
			{
				if (const int32* Number = VersionNumberById.Find(*VersionId))
				{
					Row->Version = *Number;
				}
				if (const FDateTime* PublishedAt = PublishedAtById.Find(*VersionId))
				{
					Row->PublishedAtUtc = *PublishedAt;
				}
				if (const FTTaAssetFileType* Primary = PrimaryFileByVersion.Find(*VersionId))
				{
					Row->SizeBytes = static_cast<int64>(Primary->SizeBytes);
					// Level metadata rides the primary file, like the "mount" row
					// (UTurboTwinAssetMountSubsystem::GetLevelMetadataJson).
					if (Conn->Db->AssetMetadata && Conn->Db->AssetMetadata->FileId)
					{
						for (const FTTaAssetMetadataType& Meta : Conn->Db->AssetMetadata->FileId->Filter(Primary->FileId))
						{
							if (Meta.Key.Equals(TEXT("level"), ESearchCase::IgnoreCase))
							{
								FString MetaMap;
								LevelList_ReadLevelJson(Meta.Value, MetaMap);
								if (Row->Map.IsEmpty())
								{
									Row->Map = MetaMap;
								}
								break;
							}
						}
					}
				}
			}
			RowsByName.Add(Row->Name.TrimStartAndEnd().ToLower(), Row);
		}
	}

	// Local exports: <PakDir>/Levels/<stem>.pak with its .asset.json sidecar.
	const FString LevelsDir = FPaths::Combine(GetDefault<UTurboTwinSettings>()->GetPakDirectory(), TEXT("Levels"));
	TArray<FString> PakFiles;
	IFileManager::Get().FindFiles(PakFiles, *(LevelsDir / TEXT("*.pak")), /*Files=*/true, /*Directories=*/false);
	for (const FString& PakFile : PakFiles)
	{
		const FString Stem = FPaths::GetBaseFilename(PakFile);
		const FString PakPath = FPaths::ConvertRelativePathToFull(LevelsDir / PakFile);
		const FDateTime PakMtime = IFileManager::Get().GetTimeStamp(*PakPath);
		if (const TSharedPtr<FLevelListRow>* Published = RowsByName.Find(Stem.ToLower()))
		{
			(*Published)->bLocalPak = true;
			(*Published)->PakPath = PakPath;
			(*Published)->PakExportedAtUtc = PakMtime;
			continue;
		}
		FString SidecarJson;
		if (!FFileHelper::LoadFileToString(SidecarJson, *(LevelsDir / Stem + TEXT(".asset.json"))))
		{
			continue; // not a finished level export
		}
		TSharedPtr<FLevelListRow> Row = MakeShared<FLevelListRow>();
		Row->Name = Stem;
		Row->bLocalPak = true;
		Row->PakPath = PakPath;
		Row->PakExportedAtUtc = PakMtime;
		Row->SizeBytes = IFileManager::Get().FileSize(*(LevelsDir / PakFile));
		LevelList_ReadLevelJson(SidecarJson, Row->Map);
		RowsByName.Add(Stem.ToLower(), Row);
	}

	for (const TPair<FString, TSharedPtr<FLevelListRow>>& Pair : RowsByName)
	{
		Pair.Value->bNameClash = NonLevelNames.Contains(Pair.Key);
		FString MapFile;
		Pair.Value->bMapInProject = LevelList_IsValidMapPath(Pair.Value->Map) && FPackageName::DoesPackageExist(Pair.Value->Map, &MapFile);
		if (Pair.Value->bMapInProject)
		{
			// The .umap mtime only: World Partition edits land in __ExternalActors__ and do not move it.
			// Those folders are huge, so the refresh does not scan them; the date can be older than the last edit.
			Pair.Value->MapSavedAtUtc = IFileManager::Get().GetTimeStamp(*MapFile);
		}
		// A bare stem (configured by name) matches the row Name; the runtime resolves the stem case-sensitively.
		Pair.Value->bIsStartup = _bStartupMapKnown && !StartupMap.IsEmpty()
			&& (Pair.Value->Map.Equals(StartupMap, ESearchCase::CaseSensitive) || Pair.Value->Name.Equals(StartupMap, ESearchCase::CaseSensitive));
		_Rows.Add(Pair.Value);
	}
	_Rows.Sort([](const TSharedPtr<FLevelListRow>& A, const TSharedPtr<FLevelListRow>& B) { return A->Name < B->Name; });

	if (_ListView.IsValid())
	{
		_ListView->RequestListRefresh();
	}
}

TSharedRef<ITableRow> SLevelListWidget::HandleGenerateRow(TSharedPtr<FLevelListRow> Item, const TSharedRef<STableViewBase>& OwnerTable)
{
	const FLevelListRow& Row = *Item;

	const FText VersionText = Row.Version >= 0
		? FText::Format(LOCTEXT("VersionFmt", "v{0}"), FText::AsNumber(Row.Version))
		: (Row.bPublished ? LOCTEXT("NoVersionDash", "-") : LOCTEXT("LocalOnly", "local only"));
	const FText SizeText = Row.SizeBytes >= 0 ? FText::AsMemory(static_cast<uint64>(Row.SizeBytes)) : LOCTEXT("NoSizeDash", "-");
	// Same cell as the assets list's Scope column; a local-only row has no scope yet.
	const bool bOrgScope = Row.Scope == TEXT("turbotwin");
	const FText ScopeText = Row.Scope.IsEmpty() ? LOCTEXT("NoScopeDash", "-")
		: bOrgScope ? LOCTEXT("ScopeOrg", "org") : LOCTEXT("ScopeProject", "project");
	const FText ScopeTip = Row.Scope.IsEmpty() ? LOCTEXT("ScopeLocalTip", "Not published: no scope yet.")
		: bOrgScope ? LOCTEXT("ScopeOrgTip", "Organization asset: shared by every project in the org.")
		: FText::Format(LOCTEXT("ScopeProjectTip", "Project asset (scope \"{0}\")."), FText::FromString(Row.Scope));

	// Same vocabulary as the assets list: what this machine and the org have of the level.
	FText StatusText;
	FLinearColor StatusColor = FLinearColor::Gray;
	if (!Row.bMapInProject)
	{
		StatusText = LOCTEXT("StatusMapMissing", "Map not in this project");
	}
	else if (Row.bLocalPak && Row.bPublished)
	{
		StatusText = LOCTEXT("StatusExportedPublished", "Exported + published ✓");
		StatusColor = FLinearColor::Green;
	}
	else if (Row.bPublished)
	{
		StatusText = LOCTEXT("StatusPublished", "Published ✓ (not exported here)");
		StatusColor = FLinearColor::Green;
	}
	else if (Row.bLocalPak)
	{
		StatusText = LOCTEXT("StatusExported", "Exported (not published)");
		StatusColor = FLinearColor::Yellow;
	}
	else
	{
		StatusText = LOCTEXT("StatusNotExported", "Not exported");
	}

	// Same timeline as the assets list's status tooltip.
	const auto FormatUtc = [](const FDateTime& Utc) { return Utc == FDateTime::MinValue() ? LOCTEXT("UnknownTimeDash", "-") : FText::AsDateTime(Utc); };
	const FText Published = Row.bPublished
		? FText::Format(LOCTEXT("TipPublished", "Published {0}: {1}"), VersionText, FormatUtc(Row.PublishedAtUtc))
		: LOCTEXT("TipNeverPublished", "Published: never");
	FText StatusTip = FText::Format(LOCTEXT("StatusTip", "Map saved: {0}\nPak exported: {1}\n{2}"),
		FormatUtc(Row.MapSavedAtUtc), FormatUtc(Row.PakExportedAtUtc), Published);
	if (!Row.PakPath.IsEmpty())
	{
		StatusTip = FText::Format(LOCTEXT("StatusTipPath", "{0}\n\n{1}"), StatusTip, FText::FromString(Row.PakPath));
	}

	return SNew(STableRow<TSharedPtr<FLevelListRow>>, OwnerTable)
		.Padding(FMargin(4.0f, 2.0f))
		[
			SNew(SHorizontalBox)

			+ SHorizontalBox::Slot()
			.FillWidth(2.5f)
			.VAlign(VAlign_Center)
			.Padding(4.0f, 0.0f)
			[
				SNew(STextBlock)
				.Text(FText::FromString(Row.Map))
				.ToolTipText(FText::FromString(Row.Map))
			]

			+ SHorizontalBox::Slot()
			.FillWidth(1.5f)
			.VAlign(VAlign_Center)
			.Padding(4.0f, 0.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				.Padding(0.0f, 0.0f, 4.0f, 0.0f)
				[
					SNew(SImage)
					.Image(TurboTwinIcons::Status::Warning())
					.ColorAndOpacity(FStyleColors::Warning)
					.Visibility(Row.bNameClash ? EVisibility::Visible : EVisibility::Collapsed)
					.ToolTipText(FText::Format(LOCTEXT("NameClashTip",
						"The org already holds an asset named \"{0}\" that is not a level. Publishing would attach this level pak to it. "
						"Rename the map to a stem unique in the org before publishing."), FText::FromString(Row.Name)))
				]
				+ SHorizontalBox::Slot()
				.FillWidth(1.0f)
				.VAlign(VAlign_Center)
				[
					SNew(STextBlock).Text(FText::FromString(Row.Name))
				]
			]

			+ SHorizontalBox::Slot()
			.FillWidth(0.8f)
			.VAlign(VAlign_Center)
			.Padding(4.0f, 0.0f)
			[
				SNew(STextBlock)
				.Text(VersionText)
				.ColorAndOpacity(Row.bPublished ? FSlateColor::UseForeground() : FSlateColor::UseSubduedForeground())
			]

			+ SHorizontalBox::Slot()
			.FillWidth(0.8f)
			.VAlign(VAlign_Center)
			.Padding(4.0f, 0.0f)
			[
				SNew(STextBlock).Text(SizeText)
			]

			+ SHorizontalBox::Slot()
			.FillWidth(0.8f)
			.VAlign(VAlign_Center)
			.Padding(4.0f, 0.0f)
			[
				SNew(STextBlock)
				.Text(ScopeText)
				.ToolTipText(ScopeTip)
				.ColorAndOpacity(FSlateColor::UseSubduedForeground())
			]

			+ SHorizontalBox::Slot()
			.FillWidth(1.4f)
			.VAlign(VAlign_Center)
			.Padding(4.0f, 0.0f)
			[
				SNew(STextBlock)
				.Text(StatusText)
				.ColorAndOpacity(FSlateColor(StatusColor))
				.ToolTipText(StatusTip)
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(4.0f, 0.0f)
			[
				SNew(SBox)
				.WidthOverride(50.0f)
				.HAlign(HAlign_Center)
				[
					SNew(SImage)
					.Image(TurboTwinIcons::Status::Success())
					.ColorAndOpacity(FSlateColor(FLinearColor::Green))
					.Visibility(Row.bIsStartup ? EVisibility::Visible : EVisibility::Hidden)
				]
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

TSharedRef<SWidget> SLevelListWidget::BuildActionsCell(const TSharedPtr<FLevelListRow>& Item) const
{
	// Copied into the delegates: rows are rebuilt on every RefreshRows.
	const FString Map = Item->Map;
	const FString Name = Item->Name;
	const bool bLocalPak = Item->bLocalPak;
	const bool bIsStartup = Item->bIsStartup;
	const uint64 AssetId = Item->AssetId;
	const FString Scope = Item->Scope;

	return SNew(SComboButton)
		.OnGetMenuContent_Lambda([this, Map, Name, bLocalPak, bIsStartup, AssetId, Scope]() -> TSharedRef<SWidget>
		{
			FMenuBuilder Menu(/*bInShouldCloseWindowAfterMenuSelection=*/true, nullptr);

			const bool bValidMap = LevelList_IsValidMapPath(Map);
			const bool bMapInProject = bValidMap && FPackageName::DoesPackageExist(Map);
			const UTurboTwinEditorAuthSubsystem* AuthSubsystem = GetAuthSubsystem();
			const bool bCanWriteStartup = _bStartupMapKnown && AuthSubsystem && AuthSubsystem->GetLinkCoreConnection();

			Menu.AddMenuEntry(
				LOCTEXT("ExportLevel", "Export level pak"),
				bMapInProject
					? LOCTEXT("ExportLevelTip", "Cook this map into Levels/<stem>.pak with its sidecars.")
					: LOCTEXT("ExportLevelMissingTip", "The map package does not exist in this project."),
				FSlateIcon(),
				FUIAction(
					FExecuteAction::CreateLambda([Map]() { FTurboTwinPakExportLauncher::LaunchForMap(Map); }),
					FCanExecuteAction::CreateLambda([bMapInProject]() { return bMapInProject; })));

			// A published level republishes into its own asset whatever scope is asked, so it
			// gets one entry (Move changes the scope); a new one chooses project or org.
			if (AssetId != 0)
			{
				const bool bOrg = Scope == TEXT("turbotwin");
				Menu.AddMenuEntry(
					LOCTEXT("RepublishLevel", "Publish level pak"),
					bLocalPak
						? FText::Format(LOCTEXT("RepublishLevelTip", "Upload the local level pak as a new version of the published level ({0}). Use Move to change where it is listed."),
							bOrg ? LOCTEXT("ScopeOrgWide", "organization") : FText::Format(LOCTEXT("ScopeProject", "project {0}"), FText::FromString(Scope)))
						: LOCTEXT("PublishLevelMissingTip", "No local level pak. Export first."),
					FSlateIcon(),
					FUIAction(
						FExecuteAction::CreateLambda([Name, bOrg]() { FTurboTwinPakPublishLauncher::LaunchForLevel(Name, bOrg); }),
						FCanExecuteAction::CreateLambda([bLocalPak]() { return bLocalPak; })));
			}
			else
			{
				FTurboTwinPakPublishLauncher::AddLevelPublishEntries(Menu, Name, bLocalPak);
			}

			// Pull an org-global (or other project's) level asset into this project.
			const FString Project = FTurboTwinPakPublishLauncher::GetLevelProjectScope();
			if (AssetId != 0 && !Project.IsEmpty() && Scope != Project)
			{
				Menu.AddMenuEntry(
					FText::Format(LOCTEXT("MoveToProject", "Move to project {0}"), FText::FromString(Project)),
					FText::Format(LOCTEXT("MoveToProjectTip", "The level asset is in scope '{0}', so every project of the org lists it. Move it into project {1} only."),
						FText::FromString(Scope), FText::FromString(Project)),
					FSlateIcon(),
					FUIAction(FExecuteAction::CreateSPLambda(this, [this, AssetId]() { MoveToProject(AssetId); })));
			}

			Menu.AddMenuEntry(
				LOCTEXT("FindInCB", "Find in Content Browser"),
				bMapInProject
					? LOCTEXT("FindInCBTip", "Select the map asset in the Content Browser.")
					: LOCTEXT("FindInCBMissingTip", "The map package does not exist in this project."),
				FSlateIcon(FAppStyle::GetAppStyleSetName(), "SystemWideCommands.FindInContentBrowser"),
				FUIAction(
					FExecuteAction::CreateLambda([Map]() { LevelList_FindInContentBrowser(Map); }),
					FCanExecuteAction::CreateLambda([bMapInProject]() { return bMapInProject; })));

			Menu.AddSeparator();

			const bool bCanSet = bCanWriteStartup && bValidMap && !bIsStartup;
			Menu.AddMenuEntry(
				LOCTEXT("SetStartup", "Set as startup map"),
				!bCanWriteStartup
					? LOCTEXT("SetStartupNoConnTip", "Needs the project's core module connection (sign in on the Auth tab).")
					: !bValidMap
						? LOCTEXT("SetStartupBadPathTip", "The map is not a long package path (e.g. /Game/Maps/SiteA).")
						: bIsStartup
							? LOCTEXT("SetStartupAlreadyTip", "Already this project's startup map.")
							: FText::Format(LOCTEXT("SetStartupTip", "Open {0} when project {1} starts."),
								FText::FromString(Map), FText::FromString(TurboTwinConfig::GetProjectName())),
				FSlateIcon(),
				FUIAction(
					FExecuteAction::CreateSPLambda(this, [this, Map]() { SetStartupMap(Map); }),
					FCanExecuteAction::CreateLambda([bCanSet]() { return bCanSet; })));

			if (bIsStartup)
			{
				Menu.AddMenuEntry(
					LOCTEXT("ClearStartup", "Clear startup map"),
					LOCTEXT("ClearStartupTip", "The project starts without travelling to a level."),
					FSlateIcon(),
					FUIAction(
						FExecuteAction::CreateSPLambda(this, [this]() { SetStartupMap(FString()); }),
						FCanExecuteAction::CreateLambda([bCanWriteStartup]() { return bCanWriteStartup; })));
			}

			return Menu.MakeWidget();
		})
		.ButtonContent()
		[
			SNew(STextBlock).Text(LOCTEXT("RowActions", "Actions"))
		];
}

void SLevelListWidget::SetStartupMap(const FString& MapPath) const
{
	// Refuse anything but a long package path: the runtime only warns, and a bare stem
	// typed by hand once broke a packaged spike.
	if (!MapPath.IsEmpty() && !LevelList_IsValidMapPath(MapPath))
	{
		LevelList_FailToast(FText::Format(LOCTEXT("SetStartupBadPath",
			"Set startup map: {0} is not a long package path (expected e.g. /Game/Maps/SiteA, no dot)."), FText::FromString(MapPath)));
		return;
	}
	const UTurboTwinEditorAuthSubsystem* AuthSubsystem = GetAuthSubsystem();
	UTTcDbConnection* Conn = AuthSubsystem ? AuthSubsystem->GetLinkCoreConnection() : nullptr;
	if (!Conn || !Conn->Reducers)
	{
		LevelList_FailToast(LOCTEXT("SetStartupNoConn", "Set startup map: not connected to the project's core module."));
		return;
	}
	// The check mark moves when the project_config row update arrives; a rejected call toasts from the auth subsystem.
	Conn->Reducers->SetStartupMap(MapPath.IsEmpty()
		? FStdbCoreModuleBindingsOptionalString()
		: FStdbCoreModuleBindingsOptionalString(MapPath));
}

void SLevelListWidget::MoveToProject(uint64 AssetId) const
{
	UTTaDbConnection* Conn = FSTDBHelperUtilities::GetAssetConnection();
	const FTTaAssetType* Asset = nullptr;
	TArray<FTTaAssetType> Assets;
	if (Conn && Conn->Db && Conn->Db->MyAsset && Conn->Reducers)
	{
		Assets = Conn->Db->MyAsset->Iter();
		Asset = Assets.FindByPredicate([AssetId](const FTTaAssetType& A) { return A.AssetId == AssetId; });
	}
	if (!Asset)
	{
		LevelList_FailToast(LOCTEXT("MoveNoConn", "Move level: not connected to the asset module, or the asset is gone."));
		return;
	}
	// The row moves when the my_asset update arrives; a refused call (no writer rights on
	// one of the scopes, or the name taken in the project) logs the reducer error.
	Conn->Reducers->UpdateAsset(Asset->AssetId, Asset->Name, FTurboTwinPakPublishLauncher::GetLevelProjectScope(), Asset->Category,
		Asset->Description, Asset->Tags, Asset->ThumbnailUrl);
}

EVisibility SLevelListWidget::GetListVisibility() const
{
	return _Rows.Num() > 0 ? EVisibility::Visible : EVisibility::Collapsed;
}

EVisibility SLevelListWidget::GetEmptyStateVisibility() const
{
	return _Rows.Num() > 0 ? EVisibility::Collapsed : EVisibility::Visible;
}

FText SLevelListWidget::GetEmptyStateText() const
{
	const UTurboTwinAssetImportSubsystem* ImportSubsystem = GEditor ? GEditor->GetEditorSubsystem<UTurboTwinAssetImportSubsystem>() : nullptr;
	if (!ImportSubsystem || !ImportSubsystem->IsDataReady())
	{
		return LOCTEXT("SignIn", "Sign in on the Auth tab to list the org's levels.");
	}
	return LOCTEXT("NoLevels", "No levels published. Export a level from the Content Browser (right click a map, TurboTwin section) and publish it.");
}

#undef LOCTEXT_NAMESPACE
