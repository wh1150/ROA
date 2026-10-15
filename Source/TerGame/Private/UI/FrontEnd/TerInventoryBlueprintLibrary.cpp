#include "UI/FrontEnd/TerInventoryBlueprintLibrary.h"
#include "UI/FrontEnd/TerInventorySocketData.h"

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

TArray<UObject*> UTerInventoryBlueprintLibrary::CreateSocketCollectionItems(UObject* Owner,
    const UTerInventorySocketConfiguration* Configuration,
    const TArray<UObject*>& InventoryItems, bool bConnectTESTItems)
{
    TArray<UObject*> Collections;
    if (!IsValid(Owner) || !IsValid(Configuration))
    {
        return Collections;
    }
    TSet<FName> CollectionIds;
    for (const FTerInventorySocketCollectionDefinition& Source : Configuration->Collections)
    {
        if (Source.CollectionId.IsNone() || CollectionIds.Contains(Source.CollectionId))
        {
            UE_LOG(LogTer, Warning, TEXT("Inventory collection has a None or duplicate ID"));
            continue;
        }
        CollectionIds.Add(Source.CollectionId);
        UTerInventorySocketCollectionItem* Collection =
            NewObject<UTerInventorySocketCollectionItem>(Owner);
        Collection->CollectionId = Source.CollectionId;
        Collection->DisplayName = Source.DisplayName;
        Collection->CollectionIndex = Collections.Num();
        Collection->LeaderMeshComponentName = Source.LeaderMeshComponentName;
        Collection->LeaderSocketName = Source.LeaderSocketName;
        TSet<FName> SocketIds;
        for (const FTerInventorySocketDefinition& Definition : Source.Sockets)
        {
            if (Definition.SocketId.IsNone() || SocketIds.Contains(Definition.SocketId))
            {
                UE_LOG(LogTer, Warning, TEXT("Inventory socket has a None or duplicate ID"));
                continue;
            }
            SocketIds.Add(Definition.SocketId);
            UTerInventorySocketItem* Socket = NewObject<UTerInventorySocketItem>(Collection);
            Socket->CollectionId = Collection->CollectionId;
            Socket->CollectionIndex = Collection->CollectionIndex;
            Socket->SocketIndex = Collection->Sockets.Num();
            Socket->Definition = Definition;
#if !UE_BUILD_SHIPPING
            // TEST 장착 표시는 실제 인벤토리 인스턴스를 빌려 쓰며 장비 데이터를 변경하지 않는다.
            if (bConnectTESTItems && Definition.TESTItemDefinition)
            {
                for (UObject* Object : InventoryItems)
                {
                    UTerItemInstance* Item = Cast<UTerItemInstance>(Object);
                    if (IsValid(Item) && Item->GetDefinition() == Definition.TESTItemDefinition)
                    {
                        Socket->EquippedItem = Item;
                        break;
                    }
                }
            }
#endif
            Collection->Sockets.Add(Socket);
        }
        Collections.Add(Collection);
    }
    return Collections;
}

FText UTerInventorySocketItem::GetDisplayText() const
{
    const UTerItemDefinition* ItemDefinition = IsValid(EquippedItem)
        ? EquippedItem->GetDefinition() : nullptr;
    const FText ItemName = ItemDefinition ? ItemDefinition->GetDisplayName()
        : NSLOCTEXT("TerInventory", "EmptySocket", "EMPTY");
    return FText::Format(NSLOCTEXT("TerInventory", "SocketItem", "{0} | {1}"),
        Definition.DisplayName, ItemName);
}
