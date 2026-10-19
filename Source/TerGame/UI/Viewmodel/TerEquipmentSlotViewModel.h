#pragma once

#include "MVVMViewModelBase.h"
#include "Items/Equipment/TerEquipmentTypes.h"
#include "TerEquipmentSlotViewModel.generated.h"

class UTerItemEntryViewModel;

/** Runtime slot identity only; UI socket/camera configuration is owned by the UI layer. */
UCLASS(BlueprintType)
class TERGAME_API UTerEquipmentSlotViewModel : public UMVVMViewModelBase
{
    GENERATED_BODY()

public:
    void Update(FTerEquipmentSlot Key, const FText& Name, UTerItemEntryViewModel* Item);

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Equipment")
    FTerEquipmentSlot Slot;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Equipment")
    FText DisplayName;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Equipment")
    TObjectPtr<UTerItemEntryViewModel> EquippedItem;
};
