#include "UI/Viewmodel/TerInventoryViewModel.h"

#include "GameFramework/PlayerController.h"
#include "Items/Fragment/TerItemFragment_Equippable.h"
#include "Items/TerItemActionDisplayData.h"
#include "Items/TerItemChargeTypes.h"
#include "Items/TerItemDefinition.h"
#include "Items/TerItemInstance.h"
#include "Items/TerItemMessages.h"
#include "Items/TerItemTags.h"
#include "Player/TerPlayerState.h"
#include "Player/Component/TerEquipmentManagerComponent.h"
#include "UI/Viewmodel/TerItemEntryViewModel.h"

UTerInventoryViewModel::UTerInventoryViewModel()
{
    DisplayCategories.AddTag(TerItemTags::Category_Consumable);
}

ATerPlayerState* UTerInventoryViewModel::GetSourcePlayerState() const
{
    const APlayerController* Controller = OwnerController.Get();
    ATerPlayerState* PlayerState = SourcePlayerState.Get();
    return Controller && PlayerState && Controller->PlayerState == PlayerState ? PlayerState : nullptr;
}

bool UTerInventoryViewModel::StartListening(APlayerController* PlayerController)
{
    ATerPlayerState* PlayerState = IsValid(PlayerController) ? Cast<ATerPlayerState>(PlayerController->PlayerState) : nullptr;
    if (!PlayerState || !PlayerState->GetInventoryManagerComponent() || !UGameplayMessageSubsystem::HasInstance(PlayerController))
    {
        StopListening();
        return false;
    }
    if (OwnerController == PlayerController && SourcePlayerState == PlayerState
        && InventoryListener.IsValid() && EquipmentListener.IsValid() && ChargeListener.IsValid())
    {
        Refresh();
        return true;
    }
    StopListening();
    OwnerController = PlayerController;
    SourcePlayerState = PlayerState;
    UGameplayMessageSubsystem& Router = UGameplayMessageSubsystem::Get(PlayerController);
    InventoryListener = Router.RegisterListener(TerItemTags::Message_InventoryChanged, this, &ThisClass::HandleInventoryChanged);
    EquipmentListener = Router.RegisterListener(TerItemTags::Message_EquipmentChanged, this, &ThisClass::HandleEquipmentChanged);
    ChargeListener = Router.RegisterListener(TerItemTags::Message_ItemChargeChanged, this, &ThisClass::HandleChargeChanged);
    Refresh();
    return true;
}

void UTerInventoryViewModel::StopListening()
{
    if (bRefreshing)
    {
        bRefreshPending = true;
    }
    InventoryListener.Unregister();
    EquipmentListener.Unregister();
    ChargeListener.Unregister();
    OwnerController.Reset();
    SourcePlayerState.Reset();
    TArray<TObjectPtr<UTerItemEntryViewModel>> OldEntries;
    EntryCache.GenerateValueArray(OldEntries);
    EntryCache.Reset();
    for (UTerItemEntryViewModel* Entry : OldEntries)
    {
        Entry->Initialize(nullptr, nullptr, nullptr, false);
    }
    if (!Entries.IsEmpty())
    {
        Entries.Reset();
        UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(Entries);
        UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(GetListItems);
    }
}

void UTerInventoryViewModel::Refresh()
{
    bRefreshPending = true;
    if (bRefreshing)
    {
        return;
    }

    TGuardValue<bool> RefreshGuard(bRefreshing, true);
    do
    {
        bRefreshPending = false;
        RefreshOnce();
    }
    while (bRefreshPending);
}

void UTerInventoryViewModel::RefreshOnce()
{
    ATerPlayerState* PlayerState = GetSourcePlayerState();
    UTerInventoryManagerComponent* Inventory = PlayerState ? PlayerState->GetInventoryManagerComponent() : nullptr;
    const UTerEquipmentManagerComponent* Equipment = PlayerState ? PlayerState->GetEquipmentManagerComponent() : nullptr;
    TArray<FTerInventoryEntry> InventoryEntries = Inventory ? Inventory->GetInventoryEntries() : TArray<FTerInventoryEntry>();
    InventoryEntries.Sort([](const FTerInventoryEntry& A, const FTerInventoryEntry& B)
    {
        return A.GetInventoryIndex() < B.GetInventoryIndex();
    });

    TSet<UTerItemInstance*> OwnedItems;
    OwnedItems.Reserve(InventoryEntries.Num());
    for (const FTerInventoryEntry& Entry : InventoryEntries)
    {
        OwnedItems.Add(Entry.GetItemInstance());
    }
    // Display-only snapshot for this pass. Reentrant mutations request a fresh pass.
    const FTerItemInfoContext InfoContext = Equipment ? Equipment->GetItemInfoContext() : FTerItemInfoContext();

    TSet<UTerItemInstance*> Present;
    TArray<TObjectPtr<UTerItemEntryViewModel>> NewEntries;
    Present.Reserve(InventoryEntries.Num());
    NewEntries.Reserve(InventoryEntries.Num());
    for (const FTerInventoryEntry& Entry : InventoryEntries)
    {
        UTerItemInstance* Item = Entry.GetItemInstance();
        const UTerItemDefinition* Definition = IsValid(Item) ? Item->GetDefinition() : nullptr;
        if (!Definition || Definition->ItemCategory.MatchesTag(TerItemTags::Category_Equipment) ||
            Definition->FindFragment<UTerItemFragment_Equippable>())
        {
            continue;
        }
        Present.Add(Item);
        TObjectPtr<UTerItemEntryViewModel> View = EntryCache.FindRef(Item);
        if (!View)
        {
            View = NewObject<UTerItemEntryViewModel>(this);
            EntryCache.Add(Item, View);
        }
        View->InitializeForRefresh(OwnerController.Get(), Item, ActionDisplayData, bIsShop, OwnedItems, InfoContext);
        if (bRefreshPending)
        {
            return;
        }
        if (Definition->ItemCategory.MatchesAny(DisplayCategories))
        {
            NewEntries.Add(View);
        }
    }
    TArray<TObjectPtr<UTerItemInstance>> RemovedItems;
    for (const auto& Pair : EntryCache)
    {
        if (!Present.Contains(Pair.Key.Get()))
        {
            RemovedItems.Add(Pair.Key);
        }
    }
    for (UTerItemInstance* Item : RemovedItems)
    {
        const TObjectPtr<UTerItemEntryViewModel> View = EntryCache.FindRef(Item);
        EntryCache.Remove(Item);
        View->Initialize(nullptr, nullptr, nullptr, false);
        if (bRefreshPending)
        {
            return;
        }
    }
    // 항목 값은 각 Entry의 FieldNotify로 전달한다. 목록 구성/순서가 바뀔 때만 목록을 알린다.
    if (Entries != NewEntries)
    {
        Entries = MoveTemp(NewEntries);
        UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(Entries);
        UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(GetListItems);
    }
}

TArray<UObject*> UTerInventoryViewModel::GetListItems() const
{
    TArray<UObject*> Result;
    Result.Reserve(Entries.Num());
    for (UTerItemEntryViewModel* Entry : Entries) Result.Add(Entry);
    return Result;
}

void UTerInventoryViewModel::SetDisplayCategories(const FGameplayTagContainer& Categories)
{
    if (DisplayCategories != Categories)
    {
        DisplayCategories = Categories;
        Refresh();
    }
}

void UTerInventoryViewModel::SetActionDisplayData(const UTerItemActionDisplayData* DisplayData)
{
    if (ActionDisplayData != DisplayData)
    {
        ActionDisplayData = DisplayData;
        Refresh();
    }
}

void UTerInventoryViewModel::SetShopContext(bool bShop)
{
    if (bIsShop != bShop)
    {
        UE_MVVM_SET_PROPERTY_VALUE(bIsShop, bShop);
        Refresh();
    }
}

void UTerInventoryViewModel::RefreshItem(UTerItemInstance* Item)
{
    if (bRefreshing)
    {
        bRefreshPending = true;
        return;
    }

    const TObjectPtr<UTerItemEntryViewModel> View = EntryCache.FindRef(Item);
    const UTerItemDefinition* Definition = IsValid(Item) ? Item->GetDefinition() : nullptr;
    const bool bShouldDisplay = Definition &&
        !Definition->ItemCategory.MatchesTag(TerItemTags::Category_Equipment) &&
        !Definition->FindFragment<UTerItemFragment_Equippable>() &&
        Definition->ItemCategory.MatchesAny(DisplayCategories);
    if (bShouldDisplay != (View && Entries.Contains(View)))
    {
        Refresh();
        return;
    }
    if (!View)
    {
        return;
    }
    {
        TGuardValue<bool> RefreshGuard(bRefreshing, true);
        View->Refresh();
    }
    if (bRefreshPending)
    {
        Refresh();
    }
}

void UTerInventoryViewModel::HandleInventoryChanged(FGameplayTag Channel, const FTerInventoryChangedMessage& Message)
{
    const ATerPlayerState* PlayerState = GetSourcePlayerState();
    if (PlayerState && Message.PlayerState == PlayerState)
    {
        if (Message.ChangeType == ETerInventoryChangeType::StackChanged)
        {
            RefreshItem(Message.ItemInstance);
        }
        else
        {
            Refresh();
        }
    }
}

void UTerInventoryViewModel::HandleEquipmentChanged(FGameplayTag Channel, const FTerEquipmentChangedMessage& Message)
{
    const ATerPlayerState* PlayerState = GetSourcePlayerState();
    if (PlayerState && Message.PlayerState == PlayerState)
    {
        Refresh();
    }
}

void UTerInventoryViewModel::HandleChargeChanged(FGameplayTag Channel, const FTerItemChargeChangedMessage& Message)
{
    ATerPlayerState* PlayerState = GetSourcePlayerState();
    if (PlayerState && Message.Inventory == PlayerState->GetInventoryManagerComponent())
    {
        RefreshItem(Message.ItemInstance);
    }
}

void UTerInventoryViewModel::BeginDestroy()
{
    InventoryListener.Unregister();
    EquipmentListener.Unregister();
    ChargeListener.Unregister();
    Super::BeginDestroy();
}
