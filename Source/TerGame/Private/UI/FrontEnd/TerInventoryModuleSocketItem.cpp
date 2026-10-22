#include "UI/FrontEnd/TerInventoryModuleSocketItem.h"

void UTerInventoryModuleSocketEntryWidget::NativeOnListItemObjectSet(UObject* ListItemObject)
{
    IUserObjectListEntry::NativeOnListItemObjectSet(ListItemObject);
    PresentSocketItem(Cast<UTerInventoryModuleSocketItem>(ListItemObject));
}

void UTerInventoryModuleSocketEntryWidget::NativeOnItemSelectionChanged(bool bIsSelected)
{
    IUserListEntry::NativeOnItemSelectionChanged(bIsSelected);
    PresentSocketSelection(bIsSelected);
}
