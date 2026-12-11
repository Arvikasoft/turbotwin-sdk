// Copyright 2026 Arvikasoft.


#include "Widgets/ArrayItemWidget.h"

void UArrayItemWidget::NativeConstruct()
{
	Super::NativeConstruct();

	DeleteItemButton = (UButton*)GetWidgetFromName(TEXT("DeleteButton"));

	if (DeleteItemButton != nullptr) {
		DeleteItemButton->OnClicked.AddDynamic(this, &UArrayItemWidget::OnButtonClick);
	}
}

void UArrayItemWidget::OnButtonClick()
{
	RemoveFromParent();
}

void UArrayItemWidget::HideDeleteButton()
{
	if (DeleteItemButton) {
		DeleteItemButton->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UArrayItemWidget::UpdateValues_Implementation(const FString& Value, const FString& Key)
{
	// Base implementation is empty - override in child classes or Blueprint
}