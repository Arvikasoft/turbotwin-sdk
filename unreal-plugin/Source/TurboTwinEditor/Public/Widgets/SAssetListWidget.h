// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Views/SListView.h"
#include "Widgets/Input/SComboBox.h"
#include "Styling/SlateTypes.h"
#include "Import/PakFreshness.h"
#include "Import/TurboTwinAssetImportSubsystem.h"
#include "Auth/TurboTwinEditorAuthSubsystem.h"

class SEditableText;

/**
 * @brief Assets tab content for the TurboTwin Editor tab (Task 4): browse + per-row download
 * UI over UTurboTwinAssetImportSubsystem. Pure Slate — all state (dropdown formats, asset
 * list, per-row download state/progress) lives in the subsystem; this widget only renders it
 * and forwards button clicks back down. Mirrors SEditorAuthPanel's subsystem-getter shape;
 * the search box filters on every keystroke, and the destructor unbinds behind a shutdown guard.
 *
 * Layout: toolbar (rendition-format dropdown — non-importable entries dimmed with a tooltip;
 * Sync All; Refresh; search-by-name box) above an SListView<FEditorAssetEntry> row per visible
 * asset (Name | Category | format chips | state cell). The content area swaps between the list
 * and an empty-state message (signed-out / loading / no-grants) depending on subsystem state.
 */
class TURBOTWINEDITOR_API SAssetListWidget : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SAssetListWidget) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	~SAssetListWidget();

private:
	UTurboTwinAssetImportSubsystem* GetImportSubsystem() const;
	UTurboTwinEditorAuthSubsystem* GetAuthSubsystem() const;

	//~ Begin toolbar: multi-select Format and Scope menus
	/** Format toggles (non-importable formats disabled) plus "all" (clears the set). */
	TSharedRef<SWidget> BuildFormatMenu();
	FText GetSelectedFormatText() const;
	/** Scope toggles over the scopes the rows carry (plus any still checked), plus All. */
	TSharedRef<SWidget> BuildScopeMenu();
	FText GetSelectedScopeText() const;
	/** "Organization" for the org-wide scope, the raw scope (project name) otherwise. */
	static FText ScopeDisplayName(const FString& Scope);
	//~ End toolbar

	FReply HandleSyncAllClicked();
	FReply HandleImportAllClicked();
	/** Export every Imported row's slug via the pak-export commandlet. Skips assets whose pak already
	 *  exists on disk unless the "Re-export existing" toggle is checked; a pak older than
	 *  its content (EPakFreshness::PakStale) is always re-exported. */
	FReply HandleExportAllClicked();
	void HandleExportAllIncludeExistingChanged(ECheckBoxState NewState);
	ECheckBoxState GetExportAllIncludeExistingState() const;
	/** Publish every exported pak in ONE package-on-demand run; skips assets
	 *  that already have a published version unless "Re-publish existing" is
	 *  checked (FEditorAssetEntry::PakVersion >= 0 = published). A published row whose live
	 *  pak was cooked from an outdated source goes through without the toggle. SourceUpdated
	 *  and PakStale rows are always skipped, whatever that toggle says. */
	FReply HandlePublishAllClicked();

	//~ Row selection (the checkbox column). An EMPTY selection means "all":
	//~ the Actions entries then behave exactly like the old *All buttons, and
	//~ checking rows narrows every action to them ("<Action> Selected (N)").
	/** Header tri-state over the FILTERED rows (search-narrowed selection). */
	ECheckBoxState GetHeaderCheckState() const;
	void HandleHeaderCheckChanged(ECheckBoxState NewState);
	/** True when the actions should be narrowed: at least one row checked. */
	bool HasCheckedRows() const { return _CheckedAssetIds.Num() > 0; }
	FReply HandleRefreshClicked();
	void HandleSearchTextChanged(const FText& NewText);

	//~ Begin data refresh — re-pull from the subsystem and re-apply the client-side search filter.
	/** Rebuild _Formats/_FormatImportable from GetDropdownFormats(); drops checked formats
	 *  no longer offered, and checks the first importable one on first load or when that
	 *  drop emptied the set. */
	void RefreshFormats();
	/** Rebuild _AllRows from ListAssets over the checked formats, then ApplyFilter(). */
	void RefreshRows();
	/** Re-derive _FilteredRows from _AllRows + the search box text and refresh the list view. */
	void ApplyFilter();
	/** Bound to OnDataChangedNative (no params — the UI just re-pulls). */
	void HandleDataChanged();
	/** Bound to OnStateChangedNative; params unused (this widget only cares that a table
	 *  subscription or connection state changed and re-pulls both formats and rows). */
	void HandleAuthStateChanged(ETurboTwinEditorAuthState NewState, ETurboTwinEditorAuthState OldState);
	//~ End data refresh

	//~ Begin list
	TSharedRef<ITableRow> HandleGenerateRow(TSharedPtr<FEditorAssetEntry> Item, const TSharedRef<STableViewBase>& OwnerTable);
	/** Per-row Status cell, TEXT ONLY (actions live in BuildActionsCell):
	 *  Available -> "Not downloaded"; Downloading -> live "%.0f%%" text;
	 *  Importing -> throbber + "Importing..."; Downloaded -> yellow
	 *  "Downloaded (not imported)" + cache-path tooltip; Imported -> green
	 *  "Imported" / "Imported + exported", or the pak freshness warning
	 *  (ClassifyPakFreshness), with a tooltip of the content / export / publish
	 *  times and the hash verdict; ImportFailed / Error -> red text + error tooltip;
	 *  NotAvailable -> dimmed dash. */
	TSharedRef<SWidget> BuildStateCell(const TSharedPtr<FEditorAssetEntry>& Item) const;

	/** Ver column cell: "v{N}" from FEditorAssetEntry::PakVersion (dash when no
	 *  published pak), in the warning colour when the live pak was cooked from an outdated
	 *  source (bLivePakSourceOutdated), with an accent fade-flash for VersionFlashSeconds
	 *  after RefreshRows sees the number change (see _VersionFlashUntil). */
	TSharedRef<SWidget> BuildVersionCell(const TSharedPtr<FEditorAssetEntry>& Item) const;

	/** Scope column cell: "org" for the org-wide reserved scope, "project" otherwise. */
	TSharedRef<SWidget> BuildScopeCell(const TSharedPtr<FEditorAssetEntry>& Item) const;

	/** The row's Actions cell: a combo button whose menu carries every action
	 *  available for the row's state (Download / Import / Show in Content
	 *  Browser / Reimport / Export pak / Publish pak / Retry import), or a
	 *  dimmed dash when the state has none. Status itself lives in
	 *  BuildStateCell, which is text-only. */
	TSharedRef<SWidget> BuildActionsCell(const TSharedPtr<FEditorAssetEntry>& Item) const;

	/** The toolbar's global Actions menu: Sync All / Import All / Export All
	 *  plus the "Re-export existing" toggle (backed by the same
	 *  _bExportAllIncludeExisting the old checkbox drove). */
	TSharedRef<SWidget> BuildGlobalActionsMenu();

	FReply HandleDownloadClicked(uint64 AssetId, FString Format) const;
	/** Imported row's "Show in Content Browser" button: resolves each of @p ObjectPaths to an
	 *  FAssetData via the asset registry (no LoadObject — a sync doesn't need the asset
	 *  loaded) and syncs the content browser to whatever resolved. No-op (not just disabled)
	 *  if none resolve, e.g. the objects were deleted out from under a stale record. */
	FReply HandleShowInContentBrowserClicked(TArray<FString> ObjectPaths) const;
	/** Imported row's "Export pak" button (per-row trigger):
	 *  launches FTurboTwinPakExportLauncher::LaunchForSlugs({Slug}) for @p Slug, taken directly
	 *  from the row's FEditorAssetEntry::Slug (BuildStateCell) — populated by
	 *  UTurboTwinAssetImportSubsystem::ListAssets() from ResolveDestinationPath(AssetId), the
	 *  SAME path that call already confirmed an ImportRecord exists at. Review finding: this is
	 *  NOT derived from ImportedObjectPaths[0]'s containing folder — Interchange can place a
	 *  secondary asset (materials, textures) in a subfolder under the import folder, so object 0
	 *  isn't guaranteed to sit in the record's own top-level folder the way FEditorAssetEntry::Slug
	 *  always does. */
	FReply HandleExportPakClicked(FString Slug, FString Format) const;

	/** "Publish pak" row button: derives the pak stem (slug minus `_{AssetId}`)
	 *  and hands it to FTurboTwinPakPublishLauncher, which stages the pak +
	 *  sidecars and runs the installed launcher's package-on-demand on them.
	 *  SourceUpdated, PakStale and LiveSameSource ask Yes/No first; @p PakVersion names the
	 *  live version. */
	FReply HandlePublishPakClicked(FString Slug, uint64 AssetId, EPakFreshness Freshness, int32 PakVersion) const;

	/** "Record source" (row and global Actions): writes the current import's source hash into
	 *  each eligible row's live pak metadata (CanRecordLivePakSource) without publishing.
	 *  Exact when the local pak is the live one (UpToDate); otherwise the user vouches for it,
	 *  so it asks first. */
	void HandleRecordSourceClicked(TArray<uint64> AssetIds) const;
	//~ End list

	//~ Begin empty states (signed-out / loading / no-grants)
	/** Toolbar activity line: publish, export and import in flight, joined; empty when idle. */
	FText GetActivityLabel() const;
	bool ShouldShowEmptyState() const;
	EVisibility GetEmptyStateVisibility() const;
	EVisibility GetListVisibility() const;
	FText GetEmptyStateText() const;
	//~ End empty states

	/** Status-filter buckets for the toolbar's multi-select Status menu. Buckets in the
	 *  same group (StatusFilterGroups) OR together, groups AND together, so "Linked AND
	 *  Pak out of date" is two checks. Composes with the search box (AND); the header
	 *  select-all acts on the FILTERED rows, so "check every row without a published
	 *  pak" is: Status = No pak published -> header checkbox. */
	enum class EAssetStatusFilter : uint8
	{
		NotDownloaded,          // rendition exists, no cached file yet
		DownloadedNotImported,
		Imported,
		NoPakVersion,           // no published pak rendition version (Ver column "-")
		HasPakVersion,
		Failed,                 // download or import error
		Linked,                 // some twin or model in the connected project binds the asset
		Unlinked,               // nothing in the connected project binds it
		PakOutOfDate,           // newer source upload (bSourceUpdateAvailable, bLivePakSourceOutdated) or EPakFreshness::PakStale
		SourceUnknown,          // live pak with no recorded source_hash (published before source stamping)
		NeedsPublish,           // EPakFreshness::Ready: exported, not live yet
	};

	/** True for the two filters that need the core binding tables. Those only
	 *  carry rows while a session (core module) is connected, which the Assets
	 *  tab does not require on its own. */
	static bool FilterNeedsBindings(EAssetStatusFilter Filter)
	{
		return Filter == EAssetStatusFilter::Linked || Filter == EAssetStatusFilter::Unlinked;
	}
	static FText StatusFilterLabel(EAssetStatusFilter Filter);
	bool RowPassesStatusFilter(EAssetStatusFilter Filter, const FEditorAssetEntry& Row) const;
	/** Rebuild _LinkedAssetIds / _bLinkedKnown from the core module's
	 *  twin_asset_binding + model_asset_binding tables. Called from RefreshRows.
	 *  Leaves _bLinkedKnown false when core is not connected (Assets works
	 *  asset-module-only), which dims the two link filters. */
	void RefreshLinkedAssetIds();
	/** Buckets grouped as the Status menu shows them: download/import state, pak, link. */
	static const TArray<TArray<EAssetStatusFilter>>& StatusFilterGroups();
	/** True when @p Row passes every group that has at least one bucket checked. */
	bool RowPassesStatusFilters(const FEditorAssetEntry& Row) const;
	/** The Status menu: one section per group, a toggle per bucket, plus Clear. Stays open
	 *  on toggle so several buckets can be checked in one go. */
	TSharedRef<SWidget> BuildStatusFilterMenu();
	FText GetSelectedStatusFilterText() const;

	TSharedPtr<SListView<TSharedPtr<FEditorAssetEntry>>> _ListView;
	TSharedPtr<SEditableText> _SearchBox;

	/** Checked status buckets; empty = no narrowing beyond the search box. */
	TSet<EAssetStatusFilter> _StatusFilters;

	/** Asset ids bound by some twin or model in the connected project, refreshed
	 *  by RefreshLinkedAssetIds(). */
	TSet<uint64> _LinkedAssetIds;
	/** False = no core connection, so nothing is known about links and the Linked/
	 *  Unlinked filters are dimmed rather than reporting every asset as unlinked. */
	bool _bLinkedKnown = false;

	/** Offered formats, in GetDropdownFormats() row order. */
	TArray<FString> _Formats;
	/** Parallel to _Formats — false for entries the editor can't import. */
	TArray<bool> _FormatImportable;
	/** Checked lowercase formats. Empty = "all": no narrowing, every row resolves its
	 *  state and actions against its own best format. Several = the same, limited to
	 *  these formats, and rows carrying none of them drop out. */
	TSet<FString> _SelectedFormats;
	/** False until RefreshFormats first saw formats, so the tab opens on one concrete
	 *  format (bulk actions usable) rather than "all". */
	bool _bFormatsInitialised = false;
	/** The one checked format, or empty when none or several are checked. Bulk Sync/
	 *  Import/Export act on one rendition format, so they need this non-empty. */
	FString GetSingleFormat() const;
	/** Checked scopes (FEditorAssetEntry::Scope); empty = every scope. */
	TSet<FString> _SelectedScopes;

	/** "Re-export existing" toolbar toggle: when false (default), Export All skips assets whose
	 *  pak already exists on disk — only newly imported assets get cooked. */
	bool _bExportAllIncludeExisting = false;

	/** "Re-publish existing" toggle: when set, Publish All also re-uploads
	 *  paks that already have a published version (minting a new version). */
	bool _bPublishAllIncludeExisting = false;

	/** Checked rows (asset ids). Empty = no narrowing, every action runs over
	 *  all rows. Checked ids survive search-filter changes on purpose, so a
	 *  selection can be built up across several searches; ids of assets that
	 *  left the module entirely are harmless (every consumer intersects with
	 *  the live rows). */
	TSet<uint64> _CheckedAssetIds;

	/** House-style accent button (PrimaryButton retinted TurboTwin orange, same
	 *  pattern as SEditorAuthPanel): each row's single primary action. Member,
	 *  not local — row buttons reference it by pointer across rebuilds. */
	FButtonStyle AccentButtonStyle;

	/** Seconds the Ver column stays accent-tinted after a version change. */
	static constexpr float VersionFlashSeconds = 4.0f;

	/** AssetId -> last pak version RefreshRows saw. A CHANGE (not first sight)
	 *  sets _VersionFlashUntil so the Ver cell fade-flashes; survives row
	 *  rebuilds because rows are recreated on every data event. */
	TMap<uint64, int32> _LastPakVersions;

	/** AssetId -> FPlatformTime::Seconds() deadline for the Ver cell's accent
	 *  fade. Read by BuildVersionCell's color lambda every frame. */
	TMap<uint64, double> _VersionFlashUntil;

	/** Unfiltered snapshot from the last RefreshRows(); source for _FilteredRows and for the
	 *  "no assets visible" empty-state check. */
	TArray<TSharedPtr<FEditorAssetEntry>> _AllRows;
	/** _AllRows narrowed by the search box text — what _ListView actually renders. */
	TArray<TSharedPtr<FEditorAssetEntry>> _FilteredRows;
	/** "Importing {name}" or "Importing N assets" from the last RefreshRows(); empty when none. */
	FText _ImportingLabel;

	FDelegateHandle _OnDataChangedHandle;
	FDelegateHandle _OnAuthStateChangedHandle;
	/** Auth subsystem's OnLinkDataChangedNative: the binding subscription landing
	 *  (or dropping) is the only signal that _LinkedAssetIds can change. */
	FDelegateHandle _OnLinkDataChangedHandle;
};
