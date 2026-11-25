#include "UI/Viewmodel/TerEquipmentViewModel.h"

#include "AbilitySystemComponent.h"
#include "Algo/Compare.h"
#include "AbilitySystem/TerPlayerAttributeSet.h"
#include "GameFramework/PlayerController.h"
#include "Items/Equipment/TerEquipmentSetDefinition.h"
#include "Items/Equipment/TerEquipmentInstance.h"
#include "Items/Fragment/TerItemFragment_Equippable.h"
#include "Items/Fragment/TerItemFragment_EquipmentEffects.h"
#include "Items/Fragment/TerItemFragment_UI.h"
#include "Misc/DefaultValueHelper.h"
#include "Items/TerItemActionDisplayData.h"
#include "Items/TerItemChargeTypes.h"
#include "Items/TerItemDefinition.h"
#include "Items/TerItemInstance.h"
#include "Items/TerItemMessages.h"
#include "Items/TerItemTags.h"
#include "Player/Component/TerEquipmentManagerComponent.h"
#include "Player/Feature/TerFeatureAccessComponent.h"
#include "Player/Feature/TerMenuAccessTags.h"
#include "Player/TerPlayerState.h"
#include "UI/FrontEnd/TerInventoryBlueprintLibrary.h"
#include "UI/Viewmodel/TerEquipmentSlotViewModel.h"
#include "UI/Viewmodel/TerItemEntryViewModel.h"

namespace TerEquipmentViewModelPrivate
{
    // --- 공용 아이템 정보의 번호 포맷을 풀어 카드에 원래 효과 문구를 사용한다.
    FText GetUnnumberedEffectText(const FText& Text)
    {
        TArray<FHistoricTextFormatData> History;
        FTextInspector::GetHistoricFormatData(Text, History);
        if (!History.IsEmpty())
        {
            const FHistoricTextFormatData& Format = History.Last();
            const FText& Source = Format.SourceFmt.GetSourceText();
            if (FTextInspector::GetNamespace(Source).Get(FString()) == TEXT("TerItemInfo")
                && FTextInspector::GetKey(Source).Get(FString()) == TEXT("NumberedEffect"))
            {
                const FFormatArgumentValue* Effect = Format.Arguments.Find(TEXT("1"));
                if (Effect && Effect->GetType() == EFormatArgumentType::Text)
                {
                    return Effect->GetTextValue();
                }
            }
        }
        return Text;
    }

    FText FormatGeneralEffect(const FTerItemInfoRow& Row)
    {
        if (Row.bUseDescription && !Row.bIsAttributeEffect)
        {
            return GetUnnumberedEffectText(Row.Description);
        }
        const FText Label = GetUnnumberedEffectText(Row.Label);
        if (Row.Value.IsEmpty())
        {
            // a text-only line (e.g. an equipment passive's GetEquipmentInfoRows sentence): no dangling ": "
            return Label;
        }
        FHistoricTextNumericData Number;
        if (FTextInspector::GetHistoricNumericData(Row.Value, Number))
        {
            const FFormatArgumentValue& Value = Number.SourceValue;
            const bool bPositive = (Value.GetType() == EFormatArgumentType::Double && Value.GetDoubleValue() > 0.0)
                || (Value.GetType() == EFormatArgumentType::Float && Value.GetFloatValue() > 0.0f)
                || (Value.GetType() == EFormatArgumentType::Int && Value.GetIntValue() > 0)
                || (Value.GetType() == EFormatArgumentType::UInt && Value.GetUIntValue() > 0);
            return FText::Format(bPositive
                ? NSLOCTEXT("TerInventory", "ModuleEffectIncreaseCompact", "{0} +{1}")
                : NSLOCTEXT("TerInventory", "ModuleEffectValue", "{0} {1}"), Label, Row.Value);
        }
        double NumericValue = 0.0;
        if (FDefaultValueHelper::ParseDouble(Row.Value.ToString(), NumericValue))
        {
            return FText::Format(NumericValue > 0.0
                ? NSLOCTEXT("TerInventory", "ModuleEffectIncreaseCompact", "{0} +{1}")
                : NSLOCTEXT("TerInventory", "ModuleEffectValue", "{0} {1}"), Label, Row.Value);
        }
        return FText::Format(NSLOCTEXT("TerItemViewModel", "InfoLine", "{0}: {1}"), Label, Row.Value);
    }

    FText FormatSetEffect(const FText& Text)
    {
        TArray<FHistoricTextFormatData> History;
        FTextInspector::GetHistoricFormatData(Text, History);
        if (!History.IsEmpty())
        {
            const FHistoricTextFormatData& Format = History.Last();
            const FText& Source = Format.SourceFmt.GetSourceText();
            if (FTextInspector::GetNamespace(Source).Get(FString()) == TEXT("TerEquipmentSet")
                && FTextInspector::GetKey(Source).Get(FString()) == TEXT("Effect"))
            {
                const FFormatArgumentValue* Label = Format.Arguments.Find(TEXT("0"));
                const FFormatArgumentValue* Value = Format.Arguments.Find(TEXT("1"));
                if (Label && Value && Label->GetType() == EFormatArgumentType::Text
                    && Value->GetType() == EFormatArgumentType::Text)
                {
                    FTerItemInfoRow Row;
                    Row.Label = Label->GetTextValue();
                    Row.Value = Value->GetTextValue();
                    return FormatGeneralEffect(Row);
                }
            }
        }
        return Text;
    }

    bool AreEffectDescriptionsEqual(const TArray<FText>& A, const TArray<FText>& B)
    {
        if (A.Num() != B.Num())
        {
            return false;
        }
        for (int32 Index = 0; Index < A.Num(); ++Index)
        {
            if (!A[Index].EqualTo(B[Index]))
            {
                return false;
            }
        }
        return true;
    }

    bool AreEquipmentStagesEqual(const FTerEquipmentSetStageSummary& A, const FTerEquipmentSetStageSummary& B)
    {
        return A.RequiredCount == B.RequiredCount && A.bEligible == B.bEligible
            && A.bActive == B.bActive && AreEffectDescriptionsEqual(A.EffectDescriptions, B.EffectDescriptions);
    }

    bool AreEquipmentSetSummariesEqual(const FTerEquipmentSetSummary& A, const FTerEquipmentSetSummary& B)
    {
        return A.SetTag == B.SetTag && A.DisplayName.EqualTo(B.DisplayName)
            && A.EquippedCount == B.EquippedCount && Algo::Compare(A.Stages, B.Stages, AreEquipmentStagesEqual);
    }

    bool AreEquipmentSetsEqual(const TArray<FTerEquipmentSetSummary>& A, const TArray<FTerEquipmentSetSummary>& B)
    {
        return Algo::Compare(A, B, AreEquipmentSetSummariesEqual);
    }
}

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
    if (bRefreshing)
    {
        bRefreshPending = true;
    }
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
    TArray<TObjectPtr<UTerItemEntryViewModel>> OldEntries;
    EntryCache.GenerateValueArray(OldEntries);
    EntryCache.Reset();
    for (UTerItemEntryViewModel* Entry : OldEntries)
    {
        Entry->Initialize(nullptr, nullptr, nullptr, false);
    }
    const TArray<TObjectPtr<UTerEquipmentSlotViewModel>> OldSlots = Slots;
    for (UTerEquipmentSlotViewModel* Slot : OldSlots)
    {
        Slot->Update(Slot->Slot, Slot->DisplayName, nullptr);
    }
    EquipmentEntries.Reset();
    if (!Slots.IsEmpty())
    {
        Slots.Reset();
        UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(Slots);
        UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(GetSlotListItems);
    }
    if (!EquipmentSets.IsEmpty())
    {
        EquipmentSets.Reset();
        UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(EquipmentSets);
    }
    ClearSelection();
    RefreshPower();
}

void UTerEquipmentViewModel::Refresh()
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

void UTerEquipmentViewModel::RefreshOnce()
{
    ATerPlayerState* PlayerState = GetSourcePlayerState();
    UTerEquipmentManagerComponent* Equipment = PlayerState ? PlayerState->GetEquipmentManagerComponent() : nullptr;
    UTerInventoryManagerComponent* Inventory = PlayerState ? PlayerState->GetInventoryManagerComponent() : nullptr;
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
    if (!TerEquipmentViewModelPrivate::AreEquipmentSetsEqual(EquipmentSets, InfoContext.EquipmentSets))
    {
        EquipmentSets = InfoContext.EquipmentSets;
        UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(EquipmentSets);
        if (bRefreshPending)
        {
            return;
        }
    }

    TSet<UTerItemInstance*> Present;
    EquipmentEntries.Reset();
    for (const FTerInventoryEntry& Entry : InventoryEntries)
    {
        UTerItemInstance* Item = Entry.GetItemInstance();
        const UTerItemDefinition* Definition = IsValid(Item) ? Item->GetDefinition() : nullptr;
        if (!Definition)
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
        View->InitializeForRefresh(OwnerController.Get(), Item, ActionDisplayData, false, OwnedItems, InfoContext);
        if (bRefreshPending)
        {
            return;
        }
        if (Definition->FindFragment<UTerItemFragment_Equippable>())
        {
            EquipmentEntries.Add(View);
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

    TArray<TObjectPtr<UTerEquipmentSlotViewModel>> NewSlots;
    if (Equipment)
    {
        const TArray<FTerEquipmentSlotLayout> LayoutSnapshot = Equipment->SlotLayout;
        for (const FTerEquipmentSlotLayout& Layout : LayoutSnapshot)
        {
            for (int32 Index = 0; Index < Layout.SlotCount; ++Index)
            {
                const FTerEquipmentSlot Key(Layout.SlotType, Index);
                if (!Equipment->IsValidSlot(Key))
                {
                    continue;
                }
                UTerEquipmentSlotViewModel* View = FindSlot(Key);
                if (!View)
                {
                    View = NewObject<UTerEquipmentSlotViewModel>(this);
                }
                const UTerItemInstance* Item = Equipment->GetEquippedItem(Key);
                const TObjectPtr<UTerItemEntryViewModel>* Entry = EntryCache.Find(const_cast<UTerItemInstance*>(Item));
                View->Update(Key, Equipment->GetSlotDisplayName(Layout.SlotType), Entry ? Entry->Get() : nullptr);
                if (bRefreshPending)
                {
                    return;
                }
                NewSlots.Add(View);
            }
        }
    }
    const TArray<TObjectPtr<UTerEquipmentSlotViewModel>> OldSlots = Slots;
    for (UTerEquipmentSlotViewModel* Old : OldSlots)
    {
        if (!NewSlots.Contains(Old))
        {
            Old->Update(Old->Slot, Old->DisplayName, nullptr);
            if (bRefreshPending)
            {
                return;
            }
        }
    }
    if (Slots != NewSlots)
    {
        Slots = MoveTemp(NewSlots);
        UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(Slots);
        UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(GetSlotListItems);
    }
    if (bRefreshPending)
    {
        return;
    }
    if (bHasSelectedSlot && !FindSlot(SelectedSlot))
    {
        ClearSlotSelection();
    }
    else
    {
        RefreshSelection();
    }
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
    if (!GetSourcePlayerState() || !FindSlot(Key))
    {
        return false;
    }
    UE_MVVM_SET_PROPERTY_VALUE(SelectedSlot, Key);
    UE_MVVM_SET_PROPERTY_VALUE(bHasSelectedSlot, true);
    RefreshSelection();
    return true;
}

void UTerEquipmentViewModel::ClearSelection()
{
    UE_MVVM_SET_PROPERTY_VALUE(SelectedInventoryItem, nullptr);
    ClearSlotSelection();
}

void UTerEquipmentViewModel::ClearSlotSelection()
{
    UE_MVVM_SET_PROPERTY_VALUE(bHasSelectedSlot, false);
    UE_MVVM_SET_PROPERTY_VALUE(SelectedSlot, FTerEquipmentSlot());
    RefreshSelection();
}

bool UTerEquipmentViewModel::SelectInventoryItem(UTerItemInstance* ItemInstance)
{
    if (!ItemInstance)
    {
        UE_MVVM_SET_PROPERTY_VALUE(SelectedInventoryItem, nullptr);
        NotifyModulePresentation();
        return false;
    }
    for (UTerItemEntryViewModel* Candidate : EquipmentEntries)
    {
        if (Candidate && Candidate->ItemInstance == ItemInstance)
        {
            UE_MVVM_SET_PROPERTY_VALUE(SelectedInventoryItem, Candidate);
            NotifyModulePresentation();
            return true;
        }
    }
    return false;
}

void UTerEquipmentViewModel::RefreshSelection()
{
    UTerEquipmentSlotViewModel* View = bHasSelectedSlot ? FindSlot(SelectedSlot) : nullptr;
    UE_MVVM_SET_PROPERTY_VALUE(SelectedEquippedItem, View ? View->EquippedItem.Get() : nullptr);
    for (const auto& Pair : EntryCache)
    {
        if (UTerItemEntryViewModel* Entry = Pair.Value.Get())
        {
            Entry->SetSelectedSocketEquipped(Entry == SelectedEquippedItem);
        }
    }
    TArray<TObjectPtr<UTerItemEntryViewModel>> NewCandidates;
    if (View)
    {
        for (UTerItemEntryViewModel* Entry : EquipmentEntries)
        {
            const UTerItemDefinition* Definition = Entry->ItemInstance ? Entry->ItemInstance->GetDefinition() : nullptr;
            const UTerItemFragment_Equippable* Fragment = Definition ? Definition->FindFragment<UTerItemFragment_Equippable>() : nullptr;
            if (Fragment && TerEquipmentSlotCompatibility::CanEquip(Fragment->GetSlotType(*Definition), SelectedSlot.SlotType))
            {
                NewCandidates.Add(Entry);
            }
        }
    }
    const bool bCandidatesChanged = Candidates != NewCandidates;
    Candidates = MoveTemp(NewCandidates);
    if (SelectedInventoryItem && !EquipmentEntries.Contains(SelectedInventoryItem))
    {
        UE_MVVM_SET_PROPERTY_VALUE(SelectedInventoryItem, nullptr);
    }
    if (bCandidatesChanged)
    {
        UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(Candidates);
        UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(GetCandidateListItems);
    }
    RefreshInventoryListItems();
    NotifyModulePresentation();
}

void UTerEquipmentViewModel::RefreshPower()
{
    ATerPlayerState* PlayerState = GetSourcePlayerState();
    const UTerEquipmentManagerComponent* Equipment = PlayerState ? PlayerState->GetEquipmentManagerComponent() : nullptr;
    const UAbilitySystemComponent* ASC = PlayerState ? PlayerState->GetAbilitySystemComponent() : nullptr;
    UE_MVVM_SET_PROPERTY_VALUE(UsedPower, Equipment ? Equipment->GetUsedPower() : 0.0f);
    const float NewMaxPower = ASC && ASC->HasAttributeSetForAttribute(UTerPlayerAttributeSet::GetMaxPowerAttribute())
        ? ASC->GetNumericAttribute(UTerPlayerAttributeSet::GetMaxPowerAttribute()) : 0.0f;
    if (UE_MVVM_SET_PROPERTY_VALUE(MaxPower, NewMaxPower))
    {
        UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(GetMaxPowerText);
    }
    RefreshPowerPreview();
}

// --- 장착 검증과 동일하게 대상 칸과 이동 전 칸을 각각 한 번만 제외한다. -----------------------------
void UTerEquipmentViewModel::RefreshPowerPreview()
{
    ATerPlayerState* PlayerState = GetSourcePlayerState();
    const UTerEquipmentManagerComponent* Equipment = PlayerState ? PlayerState->GetEquipmentManagerComponent() : nullptr;
    const UTerItemInstance* Item = SelectedInventoryItem ? SelectedInventoryItem->ItemInstance.Get() : nullptr;
    const UTerItemDefinition* Definition = Item ? Item->GetDefinition() : nullptr;
    const UTerItemFragment_Equippable* Fragment = Definition ? Definition->FindFragment<UTerItemFragment_Equippable>() : nullptr;
    float Cost = 0.0f;
    FString Error;
    const bool bPreview = Equipment && bHasSelectedSlot && FindSlot(SelectedSlot) && Fragment
        && TerEquipmentSlotCompatibility::CanEquip(Fragment->GetSlotType(*Definition), SelectedSlot.SlotType)
        && Fragment->GetPowerCost(*Definition, Cost, Error);
    float Expected = UsedPower;
    if (bPreview && Equipment->GetEquippedItem(SelectedSlot) != Item)
    {
        Expected += Cost;
        for (const UTerEquipmentSlotViewModel* View : Slots)
        {
            const UTerEquipmentInstance* Instance = Equipment->GetEquipmentInstance(View->Slot);
            if (Instance && (View->Slot == SelectedSlot || Instance->GetSourceItemInstance() == Item))
            {
                Expected -= Instance->GetAppliedPowerCost();
            }
        }
    }
    UE_MVVM_SET_PROPERTY_VALUE(bHasPowerPreview, bPreview);
    UE_MVVM_SET_PROPERTY_VALUE(PreviewPower, FMath::Max(Expected, 0.0f));
    UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(GetPowerTextColor);
    UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(GetPowerBudgetColor);
}

void UTerEquipmentViewModel::SetDisplayedPower(float Value)
{
    if (!FMath::IsNearlyEqual(DisplayedPower, Value))
    {
        DisplayedPower = Value;
        UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(GetDisplayedPowerText);
    }
}

FText UTerEquipmentViewModel::GetDisplayedPowerText() const
{
    return FText::AsNumber(FMath::RoundToInt(DisplayedPower));
}

FText UTerEquipmentViewModel::GetMaxPowerText() const
{
    return FText::AsNumber(FMath::RoundToInt(MaxPower));
}

FLinearColor UTerEquipmentViewModel::GetPowerColor(float Value) const
{
    if (Value > MaxPower)
    {
        return PowerOverBudgetColor;
    }
    return MaxPower > 0.0f && Value >= MaxPower * PowerWarningRatio ? PowerWarningColor : PowerNormalColor;
}

FLinearColor UTerEquipmentViewModel::GetPowerFillColor() const
{
    return bHasPowerPreview && PreviewPower > MaxPower ? PowerOverBudgetColor : GetPowerColor(UsedPower);
}

FSlateColor UTerEquipmentViewModel::GetPowerBudgetColor() const
{
    return FSlateColor(GetPowerColor(bHasPowerPreview ? PreviewPower : UsedPower));
}

FSlateColor UTerEquipmentViewModel::GetPowerTextColor() const
{
    if (bHasPowerPreview && PreviewPower <= MaxPower && !FMath::IsNearlyEqual(PreviewPower, UsedPower))
    {
        return FSlateColor(PreviewPower > UsedPower ? PowerIncreaseColor : PowerDecreaseColor);
    }
    return GetPowerBudgetColor();
}

bool UTerEquipmentViewModel::Equip(FTerEquipmentSlot Key, UTerItemInstance* ItemInstance)
{
    ATerPlayerState* PlayerState = GetSourcePlayerState();
    UTerEquipmentManagerComponent* Equipment = PlayerState ? PlayerState->GetEquipmentManagerComponent() : nullptr;
    if (!Equipment || !PlayerState->HasAuthority())
    {
        return false;
    }

    UTerFeatureAccessComponent* Access = PlayerState->FindComponentByClass<UTerFeatureAccessComponent>();
    const FTerUIGuideStep* GuideStep = Access ? Access->GetCurrentGuideStep() : nullptr;
    const UTerItemDefinition* Definition = IsValid(ItemInstance) ? ItemInstance->GetDefinition() : nullptr;
    const FName TargetId = Definition ? Definition->GetRowName() : NAME_None;
    if (GuideStep && (!Definition || !Access->IsUIActionAllowed(TerMenuAccessTags::Action_InventoryEquip, TargetId)))
    {
        return false;
    }

    const bool bAccepted = Equipment->EquipItem(ItemInstance, Key);
    if (GuideStep && IsValid(Access) && GuideStep == Access->GetCurrentGuideStep())
    {
        Access->NotifyUIActionPerformed(TerMenuAccessTags::Action_InventoryEquip, TargetId);
    }
    return bAccepted;
}

bool UTerEquipmentViewModel::Unequip(FTerEquipmentSlot Key)
{
    ATerPlayerState* PlayerState = GetSourcePlayerState();
    UTerEquipmentManagerComponent* Equipment = PlayerState ? PlayerState->GetEquipmentManagerComponent() : nullptr;
    if (!Equipment || !PlayerState->HasAuthority())
    {
        return false;
    }

    UTerFeatureAccessComponent* Access = PlayerState->FindComponentByClass<UTerFeatureAccessComponent>();
    const FTerUIGuideStep* GuideStep = Access ? Access->GetCurrentGuideStep() : nullptr;
    const UTerItemDefinition* Definition = GuideStep ? Equipment->GetItemDefinition(Key) : nullptr;
    const FName TargetId = Definition ? Definition->GetRowName() : NAME_None;
    if (GuideStep && !Access->IsUIActionAllowed(TerMenuAccessTags::Action_InventoryUnequip, TargetId))
    {
        return false;
    }

    const bool bRemoved = Equipment->ClearEquipment(Key);
    if (bRemoved && GuideStep && IsValid(Access) && GuideStep == Access->GetCurrentGuideStep())
    {
        Access->NotifyUIActionPerformed(TerMenuAccessTags::Action_InventoryUnequip, TargetId);
    }
    return bRemoved;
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
        for (UObject* Object : UTerInventoryBlueprintLibrary::GetInventoryListItems(OwnerController.Get()))
        {
            const TObjectPtr<UTerItemEntryViewModel>* Entry = EntryCache.Find(Cast<UTerItemInstance>(Object));
            if (Entry && *Entry) Result.Add(Entry->Get());
        }
    }
    else
    {
        Result.Reserve(Candidates.Num());
        for (const UTerItemEntryViewModel* Candidate : Candidates)
        {
            if (Candidate && Candidate->ItemInstance)
            {
                Result.Add(const_cast<UTerItemEntryViewModel*>(Candidate));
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

void UTerEquipmentViewModel::RefreshItem(UTerItemInstance* Item)
{
    if (bRefreshing)
    {
        bRefreshPending = true;
        return;
    }

    const TObjectPtr<UTerItemEntryViewModel> View = EntryCache.FindRef(Item);
    if (!View)
    {
        return;
    }
    {
        TGuardValue<bool> RefreshGuard(bRefreshing, true);
        View->Refresh();
        if (View == SelectedInventoryItem || View == SelectedEquippedItem)
        {
            NotifyModulePresentation();
        }
    }
    if (bRefreshPending)
    {
        Refresh();
    }
}

void UTerEquipmentViewModel::HandleInventoryChanged(FGameplayTag Channel, const FTerInventoryChangedMessage& Message)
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

void UTerEquipmentViewModel::HandleChargeChanged(FGameplayTag Channel, const FTerItemChargeChangedMessage& Message)
{
    ATerPlayerState* PlayerState = GetSourcePlayerState();
    if (PlayerState && Message.Inventory == PlayerState->GetInventoryManagerComponent())
    {
        RefreshItem(Message.ItemInstance);
    }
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

FTerInventoryModulePresentation UTerEquipmentViewModel::MakeModulePresentation(
    const UTerItemEntryViewModel* Item, bool bVisible) const
{
    FTerInventoryModulePresentation Result;
    Result.Icon = Item ? Item->Icon : TSoftObjectPtr<UTexture2D>();
    Result.Name = Item ? Item->DisplayName : EmptyModuleName;
    Result.Description = Item ? Item->Description : EmptyModuleDescription;
    const UTerItemDefinition* Definition = Item && Item->ItemInstance ? Item->ItemInstance->GetDefinition() : nullptr;
    Result.bEquippable = Definition && Definition->FindFragment<UTerItemFragment_Equippable>();
    if (Item)
    {
        Result.bEquipped = Item->bEquipped;
        Result.EquipmentStatus = Result.bEquipped
            ? NSLOCTEXT("TerInventory", "ModuleInfoEquipped", "장착중")
            : NSLOCTEXT("TerInventory", "ModuleInfoUnequipped", "미장착");
        Result.ModuleKind = Item->bHasSetBonus
            ? NSLOCTEXT("TerInventory", "ModuleInfoSetKind", "세트")
            : NSLOCTEXT("TerInventory", "ModuleInfoNormalKind", "일반");
    }
    Result.SetBonusStatus = Item && Item->bHasSetBonus
        ? NSLOCTEXT("TerInventory", "HasSetBonus", "Set Bonus Available")
        : NSLOCTEXT("TerInventory", "NoSetBonus", "No Set Bonus");
    Result.bVisible = bVisible;
    if (!Item)
    {
        return Result;
    }
    // 목록 이름과 원본 정보는 유지하고 정보 패널에서만 중복 설명과 슬롯/전력 행을 정리한다.
    if (Item->Description.EqualTo(Item->DisplayName))
    {
        Result.Description = FText::GetEmpty();
    }
    const UTerItemFragment_EquipmentEffects* Effects = Definition
        ? Definition->FindFragment<UTerItemFragment_EquipmentEffects>() : nullptr;
    const UTerEquipmentSetDefinition* Set = Effects ? Effects->SetDefinition.Get() : nullptr;
    const FGameplayTag SetTag = Set ? Set->SetTag : FGameplayTag();
    const FText LineBreak = FText::AsCultureInvariant(TEXT("\n"));
    TArray<FText> Lines;
    Lines.Reserve(Item->InfoRows.Num());
    for (const FTerItemInfoRow& Row : Item->InfoRows)
    {
        if (Row.KeyTag == TerItemTags::Info_Section || (SetTag.IsValid() && Row.KeyTag == SetTag))
        {
            continue;
        }
        if (Row.KeyTag == TerItemTags::Info_PowerCost)
        {
            Result.PowerText = FText::Format(NSLOCTEXT("TerInventory", "ModulePower", "{0}W"), Row.Value);
            continue;
        }
        if (Row.KeyTag == TerItemTags::Info_SlotType)
        {
            continue;
        }
        const FText Effect = TerEquipmentViewModelPrivate::FormatGeneralEffect(Row);
        if (Row.bUseDescription && !Row.bIsAttributeEffect)
        {
            if (!Effect.IsEmpty())
            {
                Result.SpecialEffects.Add(Effect);
            }
        }
        else
        {
            Lines.Add(Effect);
        }
    }
    Result.Stats = FText::Join(LineBreak, Lines);
    if (!Result.SpecialEffects.IsEmpty())
    {
        const UTerItemFragment_UI* UI = Definition ? Definition->FindFragment<UTerItemFragment_UI>() : nullptr;
        const FText Title = UI && !UI->SpecialEffectName.IsEmpty() ? UI->SpecialEffectName : Item->DisplayName;
        Result.SpecialEffectHeading = FText::Format(
            NSLOCTEXT("TerInventory", "ModuleSpecialTitle", "특수효과: {0}"), Title);
    }

    if (Set && !Set->Stages.IsEmpty())
    {
        // --- 장비 요약을 재사용하고 미장착 세트만 정의에서 미리보기 효과를 가져온다.
        const FTerEquipmentSetSummary* Summary = nullptr;
        for (const FTerEquipmentSetSummary& Entry : EquipmentSets)
        {
            if (Entry.SetTag == SetTag)
            {
                Summary = &Entry;
                break;
            }
        }
        const FTerEquipmentSetSummary Preview = Summary ? FTerEquipmentSetSummary() : Set->MakeSummary(0);
        const FTerEquipmentSetSummary& SetInfo = Summary ? *Summary : Preview;
        Result.SetEffectHeading = FText::Format(
            NSLOCTEXT("TerInventory", "ModuleSetTitlePlain", "세트효과: {0}"), SetInfo.DisplayName);
        Lines.Reset();
        for (int32 Index = 0; Index < SetInfo.Stages.Num(); ++Index)
        {
            const FTerEquipmentSetStageSummary& Stage = SetInfo.Stages[Index];
            const FText Status = Stage.bActive ? NSLOCTEXT("TerInventory", "ModuleStageActive", "활성")
                : Stage.bEligible ? NSLOCTEXT("TerInventory", "ModuleStageInactive", "비활성")
                : NSLOCTEXT("TerInventory", "ModuleStageUnmet", "미충족");
            const FText StageTitle = FText::Format(
                NSLOCTEXT("TerInventory", "ModuleSetStageProgressPlain", "{0}개 효과 ({1}/{0}) - {2}"),
                Stage.RequiredCount, SetInfo.EquippedCount, Status);
            Result.SetEffectLines.Add({StageTitle, false, Stage.bActive, Stage.bEligible});
            Lines.Add(StageTitle);
            for (const FText& Effect : Stage.EffectDescriptions)
            {
                if (!Effect.IsEmpty())
                {
                    const FText FormattedEffect = TerEquipmentViewModelPrivate::FormatSetEffect(Effect);
                    Result.SetEffectLines.Add({FormattedEffect, true, Stage.bActive, Stage.bEligible});
                    Lines.Add(FormattedEffect);
                }
            }
        }
        Result.SetEffects = FText::Join(LineBreak, Lines);
    }
    return Result;
}

FTerInventoryModulePresentation UTerEquipmentViewModel::GetEquippedModulePresentation() const
{
    return MakeModulePresentation(SelectedEquippedItem, bHasSelectedSlot);
}

FTerInventoryModulePresentation UTerEquipmentViewModel::GetSelectedModulePresentation() const
{
    return MakeModulePresentation(SelectedInventoryItem, SelectedInventoryItem != nullptr);
}

void UTerEquipmentViewModel::NotifyModulePresentation()
{
    RefreshPowerPreview();
    UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(GetEquippedModulePresentation);
    UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(GetSelectedModulePresentation);
}
