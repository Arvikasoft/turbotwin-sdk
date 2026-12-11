// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Views/SListView.h"
#include "StructsEnums/STDBTypeHolder.h"

class SAbstractPropertyWidget;

/**
 * Twin property list widget - displays a list of editable primitive property widgets
 * Converted from UTwinPropertyListWidget
 */
class TURBOTWIN_API STwinPropertyListWidget : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(STwinPropertyListWidget)
		: _ReadOnly(false)
	{}
		SLATE_ARGUMENT(bool, ReadOnly)
		SLATE_ARGUMENT(FSTDBTypeHolder, Properties)
	SLATE_END_ARGS()

	/** Constructs this widget with InArgs */
	void Construct(const FArguments& InArgs);

	/**
	 * Populates the UI with the provided properties.
	 * Clears existing widgets and builds new ones from the property holder.
	 * @param InProperties Data to display.
	 * @param InReadOnly Whether the generated widgets should be read-only.
	 */
	void PopulatePropertiesInUi(const FSTDBTypeHolder& InProperties, bool InReadOnly = false);

	/**
	 * Collects current UI values into a property holder.
	 * @return Properties snapshot built from the UI state.
	 */
	FSTDBTypeHolder GetPropertiesFromUi() const;

	/** Clear all property widgets */
	void ClearProperties();

private:
	TSharedRef<ITableRow> HandleGenerateRow(TSharedPtr<SAbstractPropertyWidget> Item, const TSharedRef<STableViewBase>& OwnerTable);
	void BuildPropertyWidgets(const FSTDBTypeHolder& InProperties, bool InReadOnly);

	TSharedPtr<SListView<TSharedPtr<SAbstractPropertyWidget>>> _ListView;
	TArray<TSharedPtr<SAbstractPropertyWidget>> _ChildWidgets;
	FSTDBTypeHolder _Properties;
	bool _bReadOnly;
};
