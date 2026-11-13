#include "UI/FrontEnd/TerInventoryBlueprintLibrary.h"

#include "GameFramework/PlayerController.h"
#include "Items/TerItemDefinition.h"
#include "Items/TerItemInstance.h"
#include "Player/Component/TerInventoryManagerComponent.h"
#include "Player/TerPlayerState.h"
#include "TerLogChannels.h"

int32 UTerInventoryBlueprintLibrary::GrantInventoryTestItems(APlayerController* Player,
    const TArray<UTerItemDefinition*>& Definitions, int32 QuantityPerDefinition)
{
#if !UE_BUILD_SHIPPING
    const ATerPlayerState* State = Player ? Player->GetPlayerState<ATerPlayerState>() : nullptr;
    UTerInventoryManagerComponent* Inventory = State
        ? State->GetInventoryManagerComponent() : nullptr;
    if (!Inventory || !Player->HasAuthority() || QuantityPerDefinition <= 0)
    {
        UE_LOG(LogTer, Warning, TEXT("Test item grant requires an authoritative TerPlayerState"));
        return 0;
    }
    int32 Added = 0;
    for (const UTerItemDefinition* Definition : Definitions)
    {
        if (!IsValid(Definition))
        {
            continue;
        }
        // 화면을 다시 열거나 같은 정의를 중복 입력해도 목표 수량까지만 보충한다.
        const int32 Missing = QuantityPerDefinition
            - Inventory->GetQuantityByDefinition(Definition);
        if (Missing > 0)
        {
            Added += Inventory->AddItemDefinition(Definition, Missing);
        }
    }
    return Added;
#else
    return 0;
#endif
}

TArray<UObject*> UTerInventoryBlueprintLibrary::GetInventoryListItems(APlayerController* Player)
{
    const ATerPlayerState* State = Player ? Player->GetPlayerState<ATerPlayerState>() : nullptr;
    const UTerInventoryManagerComponent* Inventory = State
        ? State->GetInventoryManagerComponent() : nullptr;
    TArray<UObject*> Items;
    if (!Inventory)
    {
        return Items;
    }
    const TArray<FTerInventoryEntry> Entries = Inventory->GetInventoryEntries();
    Items.Reserve(Entries.Num());
    for (const FTerInventoryEntry& Entry : Entries)
    {
        if (UTerItemInstance* Item = Entry.GetItemInstance())
        {
            Items.Add(Item);
        }
    }
    return Items;
}
