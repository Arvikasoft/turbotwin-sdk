// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Views/SListView.h"
#include "Auth/TurboTwinEditorAuthSubsystem.h"

/** @brief One row of the Levels view: a published level asset, a local level export, or both. */
struct FLevelListRow
{
	/** Map long package path (asset description, or the local sidecar's "map"). */
	FString Map;
	/** Map stem = asset name = pak file stem. */
	FString Name;
	/** Current pak rendition version, -1 when unknown or not published. */
	int32 Version = -1;
	/** SizeBytes of the current version's primary file (local pak size for a local-only row), -1 unknown. */
	int64 SizeBytes = -1;
	/** True when the org's asset module lists this level. */
	bool bPublished = false;
	/** True when Levels/<Name>.pak exists in the pak directory. */
	bool bLocalPak = false;
	/** True when a non-level asset in the org has the same name (package-on-demand converges by name). */
	bool bNameClash = false;
	/** True when Map (or Name, for a startup map configured as a bare stem) is this project's startup map. */
	bool bIsStartup = false;
	/** True when the map package exists in this project (export and Content Browser sync possible). */
	bool bMapInProject = false;
	/** Map package file mtime (UTC); MinValue when the map is not in this project. */
	FDateTime MapSavedAtUtc = FDateTime::MinValue();
	/** Local Levels/<Name>.pak mtime (UTC); MinValue when no local pak. */
	FDateTime PakExportedAtUtc = FDateTime::MinValue();
	/** Current pak version's published_at, else created_at (server clock); MinValue when unknown. */
	FDateTime PublishedAtUtc = FDateTime::MinValue();
	/** Local pak path, empty when no local pak. */
	FString PakPath;
	/** Published asset id, 0 for a local-only row. */
	uint64 AssetId = 0;
	/** Published asset scope: a project name, or "turbotwin" for org-global. */
	FString Scope;
};

/**
 * @brief Levels section of the TurboTwin Editor tab: published level
 * assets (Pak, tag "level") unioned with local level exports not yet published, with
 * per-row Export, Publish and Set as startup map. Same structure and styling as
 * SAssetListWidget; rows are re-read on the asset import subsystem's data-changed
 * signal, the auth state change and the project startup map change.
 */
class TURBOTWINEDITOR_API SLevelListWidget : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SLevelListWidget) {}
	SLATE_END_ARGS()

	/** @brief Builds the toolbar, header, list and empty state, and binds the refresh signals. */
	void Construct(const FArguments& InArgs);
	~SLevelListWidget();

private:
	UTurboTwinEditorAuthSubsystem* GetAuthSubsystem() const;
	/** Rebuild _Rows from my_asset and the local Levels pak folder. */
	void RefreshRows();
	void HandleAuthStateChanged(ETurboTwinEditorAuthState NewState, ETurboTwinEditorAuthState OldState);
	TSharedRef<ITableRow> HandleGenerateRow(TSharedPtr<FLevelListRow> Item, const TSharedRef<STableViewBase>& OwnerTable);
	TSharedRef<SWidget> BuildActionsCell(const TSharedPtr<FLevelListRow>& Item) const;
	/** Calls set_startup_map on the link core connection. Empty @p MapPath clears; anything
	 *  else must be a long package path without a dot, or it is refused with a toast. */
	void SetStartupMap(const FString& MapPath) const;
	/** Moves a published level asset into the editor's project scope (update_asset, a
	 *  cross-scope move: needs writer rights on both scopes). */
	void MoveToProject(uint64 AssetId) const;
	EVisibility GetListVisibility() const;
	EVisibility GetEmptyStateVisibility() const;
	FText GetEmptyStateText() const;

	TSharedPtr<SListView<TSharedPtr<FLevelListRow>>> _ListView;
	TArray<TSharedPtr<FLevelListRow>> _Rows;
	/** Startup map known (project_config snapshot landed) at the last RefreshRows. */
	bool _bStartupMapKnown = false;

	FDelegateHandle _OnDataChangedHandle;
	FDelegateHandle _OnAuthStateChangedHandle;
	FDelegateHandle _OnStartupMapChangedHandle;
};
