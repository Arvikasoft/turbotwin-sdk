// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class SButton;
class STextBlock;
class SImage;
class SCheckBox;

// Delegate for toggle state changes
DECLARE_DELEGATE_OneParam(FOnRelationshipsToggled, bool /*bVisible*/);

/**
 * Slate context menu widget - displays context menu for twin/model items
 * Equivalent to UTwinActorContextMenuWidget but in pure Slate
 *
 * Features:
 * - Title header
 * - Twin section: Delete button
 * - Relationships section: Add, Delete All, Toggle Lines
 * - Properties section: Properties button
 */
class TURBOTWIN_API SSlateContextMenuWidget : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SSlateContextMenuWidget)
		: _TitleText(TEXT("Context Menu"))
		, _ShowTwinSection(true)
		, _ShowRelationshipSection(true)
		, _ShowPropertiesSection(true)
		, _InitialRelationshipLinesVisible(false)
	{}
		/** Title text displayed at the top */
		SLATE_ARGUMENT(FString, TitleText)

		/** Hover text for the title (e.g. the raw twin id under a display-name title). Empty = no tooltip. */
		SLATE_ARGUMENT(FString, TitleToolTipText)

		/** Show/hide the Twin section (Delete) */
		SLATE_ARGUMENT(bool, ShowTwinSection)

		/** Show/hide the Relationships section */
		SLATE_ARGUMENT(bool, ShowRelationshipSection)

		/** Show/hide the Properties section */
		SLATE_ARGUMENT(bool, ShowPropertiesSection)

		/** Initial state of relationship lines toggle */
		SLATE_ARGUMENT(bool, InitialRelationshipLinesVisible)

		/** Called when Delete is clicked */
		SLATE_EVENT(FSimpleDelegate, OnDeleteClicked)

		/** Called when Properties is clicked */
		SLATE_EVENT(FSimpleDelegate, OnPropertiesClicked)

		/** Called when Add Relationship is clicked */
		SLATE_EVENT(FSimpleDelegate, OnAddRelationshipClicked)

		/** Called when Delete All Relationships is clicked */
		SLATE_EVENT(FSimpleDelegate, OnDeleteAllRelationshipsClicked)

		/** Called when relationship lines toggle changes */
		SLATE_EVENT(FOnRelationshipsToggled, OnRelationshipLinesToggled)

		/** Called when Create Twin is clicked (for model context menus) */
		SLATE_EVENT(FSimpleDelegate, OnCreateTwinClicked)

	SLATE_END_ARGS()

	/** Constructs this widget with InArgs */
	void Construct(const FArguments& InArgs);

	/** Set the title text */
	void SetTitleText(const FString& InText);

	/** Toggle the relationship lines checkbox state */
	void SetRelationshipLinesChecked(bool bChecked);

	/** Dismiss the menu */
	void DismissMenu();

private:
	/** Create a section header with text and separator line */
	TSharedRef<SWidget> CreateSectionHeader(const FString& HeaderText);

	/** Create a menu button with text */
	TSharedRef<SWidget> CreateMenuButton(const FString& ButtonText, const FString& TooltipText, FSimpleDelegate OnClicked);

	/** Create a toggle row with checkbox */
	TSharedRef<SWidget> CreateToggleRow(const FString& LabelText, bool bInitialState, FOnRelationshipsToggled OnToggled);

	// Button click handlers (void return for delegate compatibility)
	void HandleDeleteClicked();
	void HandlePropertiesClicked();
	void HandleAddRelationshipClicked();
	void HandleDeleteAllRelationshipsClicked();
	void HandleToggleRelationshipLinesClicked();
	void HandleCreateTwinClicked();

	// Delegates
	FSimpleDelegate _OnDeleteClicked;
	FSimpleDelegate _OnPropertiesClicked;
	FSimpleDelegate _OnAddRelationshipClicked;
	FSimpleDelegate _OnDeleteAllRelationshipsClicked;
	FOnRelationshipsToggled _OnRelationshipLinesToggled;
	FSimpleDelegate _OnCreateTwinClicked;

	// Widget references
	TSharedPtr<STextBlock> _TitleText;
	TSharedPtr<SCheckBox> _RelationshipLinesCheckbox;

	// State
	bool _bRelationshipLinesVisible = false;
};
