#include "UI/Viewmodel/TerEquipmentSlotViewModel.h"

#include "UI/Viewmodel/TerItemEntryViewModel.h"

void UTerEquipmentSlotViewModel::Update(FTerEquipmentSlot Key, const FText& Name, UTerItemEntryViewModel* Item)
{
    UE_MVVM_SET_PROPERTY_VALUE(Slot, Key);
    UE_MVVM_SET_PROPERTY_VALUE(DisplayName, Name);
    UE_MVVM_SET_PROPERTY_VALUE(EquippedItem, Item);
}
