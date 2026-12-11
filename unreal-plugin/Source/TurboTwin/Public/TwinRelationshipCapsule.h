// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Components/Widget.h"

class TURBOTWIN_API URelationshipCapsule
{
public:
	FTTcTwinRelationshipInstanceType RelationshipInstanceType;
	bool bExpanded;
	bool bEditMode;
	bool bIncoming;
	TSharedPtr<SWidget> ExpandedSection;
	TSharedPtr<STextBlock> ComboBoxTitleTargetTwin;
	TSharedPtr<SNumericEntryBox<uint64>> RelationshipIdBox;
	TSharedPtr<STextBlock> RelationshipLabel;
	TSharedPtr<SBorder> ParentBorder;
	TSharedPtr<SBox> ParentBox;
	TSharedPtr<SButton> DeleteButton;
	TSharedPtr<SButton> HighlightButton;
	TSharedPtr<SButton> SaveButton;

	URelationshipCapsule
		(
			FTTcTwinRelationshipInstanceType RelationshipInstanceTypeP
		) : 
		RelationshipInstanceType(RelationshipInstanceTypeP), 
		bExpanded(false), 
		bEditMode(false), 
		bIncoming(false), 
		ExpandedSection(nullptr) {}

	URelationshipCapsule
		(
			FTTcTwinRelationshipInstanceType RelationshipInstanceTypeP, 
			bool bIncomingP
		) : 
		RelationshipInstanceType(RelationshipInstanceTypeP), 
		bExpanded(false), 
		bEditMode(false), 
		bIncoming(bIncomingP), 
		ExpandedSection(nullptr) {}

	URelationshipCapsule
		(
			FTTcTwinRelationshipInstanceType RelationshipInstanceTypeP,
			bool bExpandedP,
			bool bEditModeP,
			bool bIncomingP
		) : 
		RelationshipInstanceType(RelationshipInstanceTypeP), 
		bExpanded(bExpandedP),
		bEditMode(bEditModeP), 
		bIncoming(bIncomingP), 
		ExpandedSection(nullptr) {}

	URelationshipCapsule
	(
		bool bExpandedP,
		bool bEditModeP,
		bool bIncomingP
	) :
		bExpanded(bExpandedP),
		bEditMode(bEditModeP),
		bIncoming(bIncomingP),
		ExpandedSection(nullptr) {}
	void SetExpanded(bool Expanded);

	// Pointer to the relationship name combobox widget created for edit mode
	TSharedPtr<SComboBox<TSharedPtr<FString>>> ComboBoxRelationshipNameWidget;
	TSharedPtr<STextBlock> ComboBoxTitleRelationshipName;

	// Pointer to the target-twin combobox widget created for edit mode
	TSharedPtr<SComboBox<TSharedPtr<FString>>> ComboBoxTargetTwinWidget;
};
