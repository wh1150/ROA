#include "UI/FrontEnd/TerInventoryItemEntryWidget.h"

#include "Components/TextBlock.h"
#include "MVVMSubsystem.h"
#include "View/MVVMView.h"
#include "UI/Foundation/TerUIEffectLibrary.h"
#include "UI/Viewmodel/TerItemEntryViewModel.h"

void UTerInventoryItemEntryWidget::NativeOnListItemObjectSet(UObject* ListItemObject)
{
    IUserObjectListEntry::NativeOnListItemObjectSet(ListItemObject);
    bHasName = false;
    bEntrySelected = false;
    bEntryEquipped = false;
    RefreshItemStyle();
    if (UMVVMView* View = UMVVMSubsystem::GetViewFromUserWidget(this))
    {
        TScriptInterface<INotifyFieldValueChanged> Source;
        Source.SetObject(Cast<UTerItemEntryViewModel>(ListItemObject));
        Source.SetInterface(Cast<INotifyFieldValueChanged>(Source.GetObject()));
        View->SetViewModel(TEXT("TerItemEntryViewModel"), Source);
    }
}

void UTerInventoryItemEntryWidget::NativeOnEntryReleased()
{
    if (UMVVMView* View = UMVVMSubsystem::GetViewFromUserWidget(this))
    {
        View->SetViewModel(TEXT("TerItemEntryViewModel"), TScriptInterface<INotifyFieldValueChanged>());
    }
    bHasName = false;
    bEntrySelected = false;
    bEntryEquipped = false;
    RefreshItemStyle();
    IUserListEntry::NativeOnEntryReleased();
}

void UTerInventoryItemEntryWidget::ApplyItemName(const FText& Name)
{
    if (!CommonTextBlock_32 || (bHasName && DisplayedName.EqualTo(Name)))
    {
        return;
    }
    bHasName = true;
    DisplayedName = Name;
    CommonTextBlock_32->SetText(Name);
    UTerUIEffectLibrary::RevealWidgetText(this, CommonTextBlock_32, TextReveal, 0.05f);
}

void UTerInventoryItemEntryWidget::NativeConstruct()
{
    Super::NativeConstruct();
    RefreshItemStyle();
}

void UTerInventoryItemEntryWidget::NativeOnItemSelectionChanged(bool bIsSelected)
{
    IUserListEntry::NativeOnItemSelectionChanged(bIsSelected);
    if (bEntrySelected != bIsSelected)
    {
        bEntrySelected = bIsSelected;
        RefreshItemStyle();
    }
}

void UTerInventoryItemEntryWidget::ApplyEquippedState(bool bEquipped)
{
    if (bEntryEquipped != bEquipped)
    {
        bEntryEquipped = bEquipped;
        RefreshItemStyle();
    }
}
