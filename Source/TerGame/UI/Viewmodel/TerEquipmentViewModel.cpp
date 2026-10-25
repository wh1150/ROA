#include "UI/Viewmodel/TerEquipmentViewModel.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystem/TerPlayerAttributeSet.h"
#include "GameFramework/PlayerController.h"
#include "Items/Fragment/TerItemFragment_Equippable.h"
#include "Items/TerItemActionDisplayData.h"
#include "Items/TerItemChargeTypes.h"
#include "Items/TerItemDefinition.h"
#include "Items/TerItemInstance.h"
#include "Items/TerItemMessages.h"
#include "Items/TerItemTags.h"
#include "Player/Component/TerEquipmentManagerComponent.h"
#include "Player/TerPlayerState.h"
#include "UI/FrontEnd/TerInventoryBlueprintLibrary.h"
#include "UI/Viewmodel/TerEquipmentSlotViewModel.h"
#include "UI/Viewmodel/TerItemEntryViewModel.h"

ATerPlayerState* UTerEquipmentViewModel::GetSourcePlayerState() const
{
    const APlayerController* Controller = OwnerController.Get();
    ATerPlayerState* PlayerState = SourcePlayerState.Get();
    return Controller && PlayerState && Controller->PlayerState == PlayerState ? PlayerState : nullptr;
}

bool UTerEquipmentViewModel::StartListening(APlayerController* PlayerController)
{
    ATerPlayerState* PlayerState = IsValid(PlayerController) ? Cast<ATerPlayerState>(PlayerController->PlayerState) : nullptr;
    if (!PlayerState || !PlayerState->GetEquipmentManagerComponent() || !PlayerState->GetInventoryManagerComponent() ||
        !UGameplayMessageSubsystem::HasInstance(PlayerController))
    {
        StopListening();
        return false;
    }
    if (OwnerController == PlayerController && SourcePlayerState == PlayerState && EquipmentListener.IsValid())
    {
        Refresh();
        return true;
    }
    StopListening();
    OwnerController = PlayerController;
    SourcePlayerState = PlayerState;
    UGameplayMessageSubsystem& Router = UGameplayMessageSubsystem::Get(PlayerController);
    EquipmentListener = Router.RegisterListener(TerItemTags::Message_EquipmentChanged, this, &ThisClass::HandleEquipmentChanged);
    InventoryListener = Router.RegisterListener(TerItemTags::Message_InventoryChanged, this, &ThisClass::HandleInventoryChanged);
    ChargeListener = Router.RegisterListener(TerItemTags::Message_ItemChargeChanged, this, &ThisClass::HandleChargeChanged);
    BoundAbilitySystem = PlayerState->GetAbilitySystemComponent();
    if (UAbilitySystemComponent* ASC = BoundAbilitySystem.Get())
    {
        MaxPowerChangedHandle = ASC->GetGameplayAttributeValueChangeDelegate(UTerPlayerAttributeSet::GetMaxPowerAttribute())
            .AddUObject(this, &ThisClass::HandleMaxPowerChanged);
    }
    Refresh();
    return true;
}

void UTerEquipmentViewModel::StopListening()
{
    EquipmentListener.Unregister();
    InventoryListener.Unregister();
    ChargeListener.Unregister();
    if (UAbilitySystemComponent* ASC = BoundAbilitySystem.Get())
    {
        ASC->GetGameplayAttributeValueChangeDelegate(UTerPlayerAttributeSet::GetMaxPowerAttribute()).Remove(MaxPowerChangedHandle);
    }
    MaxPowerChangedHandle.Reset();
    BoundAbilitySystem.Reset();
    OwnerController.Reset();
    SourcePlayerState.Reset();
    for (const auto& Pair : EntryCache) Pair.Value->Initialize(nullptr, nullptr, nullptr, false);
    for (UTerEquipmentSlotViewModel* Slot : Slots) Slot->Update(Slot->Slot, Slot->DisplayName, nullptr);
    EntryCache.Reset();
    EquipmentEntries.Reset();
    Slots.Reset();
    EquipmentSets.Reset();
    UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(EquipmentSets);
    UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(Slots);
    UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(GetSlotListItems);
    ClearSelection();
    RefreshPower();
}

void UTerEquipmentViewModel::Refresh()
{
    ATerPlayerState* PlayerState = GetSourcePlayerState();
    UTerEquipmentManagerComponent* Equipment = PlayerState ? PlayerState->GetEquipmentManagerComponent() : nullptr;
    UTerInventoryManagerComponent* Inventory = PlayerState ? PlayerState->GetInventoryManagerComponent() : nullptr;
    EquipmentSets = Equipment ? Equipment->GetEquipmentSets() : TArray<FTerEquipmentSetSummary>();
    UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(EquipmentSets);
    TArray<FTerInventoryEntry> InventoryEntries = Inventory ? Inventory->GetInventoryEntries() : TArray<FTerInventoryEntry>();
    InventoryEntries.Sort([](const FTerInventoryEntry& A, const FTerInventoryEntry& B)
    {
        return A.GetInventoryIndex() < B.GetInventoryIndex();
    });
    TSet<UTerItemInstance*> Present;
    EquipmentEntries.Reset();
    for (const FTerInventoryEntry& Entry : InventoryEntries)
    {
        UTerItemInstance* Item = Entry.GetItemInstance();
        const UTerItemDefinition* Definition = IsValid(Item) ? Item->GetDefinition() : nullptr;
        if (!Definition || !Definition->FindFragment<UTerItemFragment_Equippable>()) continue;
        Present.Add(Item);
        TObjectPtr<UTerItemEntryViewModel>& View = EntryCache.FindOrAdd(Item);
        if (!View) View = NewObject<UTerItemEntryViewModel>(this);
        View->Initialize(OwnerController.Get(), Item, ActionDisplayData, false);
        EquipmentEntries.Add(View);
    }
    for (auto It = EntryCache.CreateIterator(); It; ++It)
    {
        if (!Present.Contains(It.Key().Get()))
        {
            It.Value()->Initialize(nullptr, nullptr, nullptr, false);
            It.RemoveCurrent();
        }
    }

    TArray<TObjectPtr<UTerEquipmentSlotViewModel>> NewSlots;
    if (Equipment)
    {
        for (const FTerEquipmentSlotLayout& Layout : Equipment->SlotLayout)
        {
            for (int32 Index = 0; Index < Layout.SlotCount; ++Index)
            {
                const FTerEquipmentSlot Key(Layout.SlotType, Index);
                if (!Equipment->IsValidSlot(Key)) continue;
                UTerEquipmentSlotViewModel* View = FindSlot(Key);
                if (!View) View = NewObject<UTerEquipmentSlotViewModel>(this);
                const UTerItemInstance* Item = Equipment->GetEquippedItem(Key);
                const TObjectPtr<UTerItemEntryViewModel>* Entry = EntryCache.Find(const_cast<UTerItemInstance*>(Item));
                View->Update(Key, Equipment->GetSlotDisplayName(Layout.SlotType), Entry ? Entry->Get() : nullptr);
                NewSlots.Add(View);
            }
        }
    }
    for (UTerEquipmentSlotViewModel* Old : Slots)
    {
        if (!NewSlots.Contains(Old)) Old->Update(Old->Slot, Old->DisplayName, nullptr);
    }
    Slots = MoveTemp(NewSlots);
    UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(Slots);
    UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(GetSlotListItems);
    if (bHasSelectedSlot && !FindSlot(SelectedSlot)) ClearSelection();
    else RefreshSelection();
    RefreshPower();
}

UTerEquipmentSlotViewModel* UTerEquipmentViewModel::FindSlot(FTerEquipmentSlot Key) const
{
    for (UTerEquipmentSlotViewModel* View : Slots)
    {
        if (View->Slot == Key) return View;
    }
    return nullptr;
}

bool UTerEquipmentViewModel::SelectSlot(FTerEquipmentSlot Key)
{
    if (!GetSourcePlayerState() || !FindSlot(Key)) return false;
    UE_MVVM_SET_PROPERTY_VALUE(SelectedSlot, Key);
    UE_MVVM_SET_PROPERTY_VALUE(bHasSelectedSlot, true);
    Refresh();
    return true;
}

void UTerEquipmentViewModel::ClearSelection()
{
    UE_MVVM_SET_PROPERTY_VALUE(bHasSelectedSlot, false);
    UE_MVVM_SET_PROPERTY_VALUE(SelectedSlot, FTerEquipmentSlot());
    RefreshSelection();
}

void UTerEquipmentViewModel::RefreshSelection()
{
    UTerEquipmentSlotViewModel* View = bHasSelectedSlot ? FindSlot(SelectedSlot) : nullptr;
    UE_MVVM_SET_PROPERTY_VALUE(SelectedEquippedItem, View ? View->EquippedItem.Get() : nullptr);
    Candidates.Reset();
    if (View)
    {
        for (UTerItemEntryViewModel* Entry : EquipmentEntries)
        {
            const UTerItemDefinition* Definition = Entry->ItemInstance ? Entry->ItemInstance->GetDefinition() : nullptr;
            const UTerItemFragment_Equippable* Fragment = Definition ? Definition->FindFragment<UTerItemFragment_Equippable>() : nullptr;
            if (Fragment && TerEquipmentSlotCompatibility::CanEquip(Fragment->SlotType, SelectedSlot.SlotType)) Candidates.Add(Entry);
        }
    }
    UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(Candidates);
    UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(GetCandidateListItems);
    RefreshInventoryListItems();
}

void UTerEquipmentViewModel::RefreshPower()
{
    ATerPlayerState* PlayerState = GetSourcePlayerState();
    const UTerEquipmentManagerComponent* Equipment = PlayerState ? PlayerState->GetEquipmentManagerComponent() : nullptr;
    const UAbilitySystemComponent* ASC = PlayerState ? PlayerState->GetAbilitySystemComponent() : nullptr;
    UE_MVVM_SET_PROPERTY_VALUE(UsedPower, Equipment ? Equipment->GetUsedPower() : 0.0f);
    const float NewMaxPower = ASC && ASC->HasAttributeSetForAttribute(UTerPlayerAttributeSet::GetMaxPowerAttribute())
        ? ASC->GetNumericAttribute(UTerPlayerAttributeSet::GetMaxPowerAttribute()) : 0.0f;
    UE_MVVM_SET_PROPERTY_VALUE(MaxPower, NewMaxPower);
}

bool UTerEquipmentViewModel::Equip(FTerEquipmentSlot Key, UTerItemInstance* ItemInstance)
{
    ATerPlayerState* PlayerState = GetSourcePlayerState();
    UTerEquipmentManagerComponent* Equipment = PlayerState ? PlayerState->GetEquipmentManagerComponent() : nullptr;
    return PlayerState && PlayerState->HasAuthority() && Equipment && Equipment->EquipItem(ItemInstance, Key);
}

bool UTerEquipmentViewModel::Unequip(FTerEquipmentSlot Key)
{
    ATerPlayerState* PlayerState = GetSourcePlayerState();
    UTerEquipmentManagerComponent* Equipment = PlayerState ? PlayerState->GetEquipmentManagerComponent() : nullptr;
    return PlayerState && PlayerState->HasAuthority() && Equipment && Equipment->ClearEquipment(Key);
}

void UTerEquipmentViewModel::SetActionDisplayData(const UTerItemActionDisplayData* DisplayData)
{
    ActionDisplayData = DisplayData;
    Refresh();
}

TArray<UObject*> UTerEquipmentViewModel::GetSlotListItems() const
{
    TArray<UObject*> Result;
    for (UTerEquipmentSlotViewModel* View : Slots) Result.Add(View);
    return Result;
}

TArray<UObject*> UTerEquipmentViewModel::GetCandidateListItems() const
{
    TArray<UObject*> Result;
    for (UTerItemEntryViewModel* Entry : Candidates) Result.Add(Entry);
    return Result;
}

TArray<UObject*> UTerEquipmentViewModel::GetInventoryListItems() const
{
    return InventoryListItems;
}

void UTerEquipmentViewModel::RefreshInventoryListItems()
{
    TArray<UObject*> Result;
    if (!bHasSelectedSlot)
    {
        Result = UTerInventoryBlueprintLibrary::GetInventoryListItems(OwnerController.Get());
    }
    else
    {
        Result.Reserve(Candidates.Num());
        for (const UTerItemEntryViewModel* Candidate : Candidates)
        {
            if (Candidate && Candidate->ItemInstance)
            {
                Result.Add(Candidate->ItemInstance);
            }
        }
    }
    if (InventoryListItems != Result)
    {
        InventoryListItems = MoveTemp(Result);
        UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(GetInventoryListItems);
    }
}

void UTerEquipmentViewModel::HandleEquipmentChanged(FGameplayTag Channel, const FTerEquipmentChangedMessage& Message)
{
    if (GetSourcePlayerState() && Message.PlayerState == GetSourcePlayerState()) Refresh();
}

void UTerEquipmentViewModel::HandleInventoryChanged(FGameplayTag Channel, const FTerInventoryChangedMessage& Message)
{
    if (GetSourcePlayerState() && Message.PlayerState == GetSourcePlayerState()) Refresh();
}

void UTerEquipmentViewModel::HandleChargeChanged(FGameplayTag Channel, const FTerItemChargeChangedMessage& Message)
{
    ATerPlayerState* PlayerState = GetSourcePlayerState();
    if (PlayerState && Message.Inventory == PlayerState->GetInventoryManagerComponent()) Refresh();
}

void UTerEquipmentViewModel::HandleMaxPowerChanged(const FOnAttributeChangeData& Data)
{
    RefreshPower();
}

void UTerEquipmentViewModel::BeginDestroy()
{
    EquipmentListener.Unregister();
    InventoryListener.Unregister();
    ChargeListener.Unregister();
    if (UAbilitySystemComponent* ASC = BoundAbilitySystem.Get())
    {
        ASC->GetGameplayAttributeValueChangeDelegate(UTerPlayerAttributeSet::GetMaxPowerAttribute()).Remove(MaxPowerChangedHandle);
    }
    Super::BeginDestroy();
}
