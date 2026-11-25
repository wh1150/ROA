#include "UI/Viewmodel/TerItemEntryViewModel.h"

#include "Algo/Compare.h"
#include "GameFramework/PlayerController.h"
#include "Items/Fragment/TerItemFragment_UI.h"
#include "Items/Fragment/TerItemFragment_EquipmentEffects.h"
#include "Items/QuickBar/TerQuickBarComponent.h"
#include "Items/TerItemActionDisplayData.h"
#include "Items/TerItemDefinition.h"
#include "Items/TerItemInstance.h"
#include "Items/TerItemTags.h"
#include "Player/Component/TerEquipmentManagerComponent.h"
#include "Player/Component/TerInventoryManagerComponent.h"
#include "Player/Feature/TerFeatureAccessComponent.h"
#include "Player/Feature/TerMenuAccessTags.h"
#include "Player/TerPlayerState.h"
#include "TerLogChannels.h"

void UTerItemEntryViewModel::Initialize(APlayerController* PlayerController, UTerItemInstance* Item,
    const UTerItemActionDisplayData* DisplayData, bool bShop)
{
    const uint64 Revision = ++PresentationRevision;
    OwnerController = PlayerController;
    SourcePlayerState = PlayerController ? Cast<ATerPlayerState>(PlayerController->PlayerState) : nullptr;
    ActionDisplayData = DisplayData;
    bIsShop = bShop;
    UE_MVVM_SET_PROPERTY_VALUE(ItemInstance, Item);
    if (Revision != PresentationRevision)
    {
        return;
    }
    Refresh();
}

void UTerItemEntryViewModel::InitializeForRefresh(APlayerController* PlayerController, UTerItemInstance* Item,
    const UTerItemActionDisplayData* DisplayData, bool bShop,
    const TSet<UTerItemInstance*>& OwnedItems, const FTerItemInfoContext& InfoContext)
{
    const uint64 Revision = ++PresentationRevision;
    OwnerController = PlayerController;
    SourcePlayerState = PlayerController ? Cast<ATerPlayerState>(PlayerController->PlayerState) : nullptr;
    ActionDisplayData = DisplayData;
    bIsShop = bShop;
    UE_MVVM_SET_PROPERTY_VALUE(ItemInstance, Item);
    if (Revision != PresentationRevision)
    {
        return;
    }
    RefreshPresentation(IsValid(Item) && OwnedItems.Contains(Item) ? SourcePlayerState.Get() : nullptr, InfoContext);
}

ATerPlayerState* UTerItemEntryViewModel::GetSourcePlayerState() const
{
    const APlayerController* Controller = OwnerController.Get();
    ATerPlayerState* PlayerState = SourcePlayerState.Get();
    const UTerInventoryManagerComponent* Inventory = PlayerState ? PlayerState->GetInventoryManagerComponent() : nullptr;
    return Controller && Controller->PlayerState == PlayerState && Inventory &&
        IsValid(ItemInstance) && Inventory->ContainsItem(ItemInstance) ? PlayerState : nullptr;
}

void UTerItemEntryViewModel::Refresh()
{
    ATerPlayerState* PlayerState = GetSourcePlayerState();
    const UTerEquipmentManagerComponent* Equipment = PlayerState ? PlayerState->GetEquipmentManagerComponent() : nullptr;
    RefreshPresentation(PlayerState, Equipment ? Equipment->GetItemInfoContext() : FTerItemInfoContext());
}

void UTerItemEntryViewModel::RefreshPresentation(ATerPlayerState* PlayerState, const FTerItemInfoContext& InfoContext)
{
    const uint64 Revision = ++PresentationRevision;
    const UTerItemDefinition* Definition = PlayerState && IsValid(ItemInstance) ? ItemInstance->GetDefinition() : nullptr;
    const UTerItemFragment_UI* UI = Definition ? Definition->FindFragment<UTerItemFragment_UI>() : nullptr;
    UE_MVVM_SET_PROPERTY_VALUE(DisplayName, Definition ? Definition->GetDisplayName() : FText::GetEmpty());
    if (Revision != PresentationRevision)
    {
        return;
    }
    UE_MVVM_SET_PROPERTY_VALUE(Description, Definition ? Definition->GetDescription() : FText::GetEmpty());
    if (Revision != PresentationRevision)
    {
        return;
    }
    UE_MVVM_SET_PROPERTY_VALUE(Icon, UI ? UI->Icon : TSoftObjectPtr<UTexture2D>());
    if (Revision != PresentationRevision)
    {
        return;
    }
    UE_MVVM_SET_PROPERTY_VALUE(Quantity, Definition ? ItemInstance->GetStackCount() : 0);
    if (Revision != PresentationRevision)
    {
        return;
    }
    UE_MVVM_SET_PROPERTY_VALUE(Category, Definition ? Definition->ItemCategory : FGameplayTag());
    if (Revision != PresentationRevision)
    {
        return;
    }
    UE_MVVM_SET_PROPERTY_VALUE(bEquipped, Definition && ItemInstance->IsEquipped());
    if (Revision != PresentationRevision)
    {
        return;
    }
    const UTerItemFragment_EquipmentEffects* Effects = Definition
        ? Definition->FindFragment<UTerItemFragment_EquipmentEffects>() : nullptr;
    UE_MVVM_SET_PROPERTY_VALUE(bHasSetBonus, Effects && Effects->SetDefinition != nullptr);
    if (Revision != PresentationRevision)
    {
        return;
    }

    TArray<FTerItemInfoRow> NewInfoRows = Definition
        ? ItemInstance->GetInfoRowsWithContext(InfoContext) : TArray<FTerItemInfoRow>();
    const bool bSameInfoRows = InfoRows.Num() == NewInfoRows.Num() &&
        Algo::Compare(InfoRows, NewInfoRows, [](const FTerItemInfoRow& A, const FTerItemInfoRow& B)
        {
            return A.KeyTag == B.KeyTag && A.Label.EqualTo(B.Label) && A.Value.EqualTo(B.Value) &&
                A.Description.EqualTo(B.Description) && A.bUseDescription == B.bUseDescription
                && A.bIsAttributeEffect == B.bIsAttributeEffect;
        });
    if (!bSameInfoRows)
    {
        InfoRows = MoveTemp(NewInfoRows);
        UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(InfoRows);
        if (Revision != PresentationRevision)
        {
            return;
        }
    }
    TArray<FText> Lines;
    for (const FTerItemInfoRow& Row : InfoRows)
    {
        // a text-only row (empty Value, e.g. an equipment passive's sentence) is its label alone, no dangling ": "
        Lines.Add(Row.bUseDescription ? Row.Description : Row.Value.IsEmpty() ? Row.Label
            : FText::Format(NSLOCTEXT("TerItemViewModel", "InfoLine", "{0}: {1}"), Row.Label, Row.Value));
    }
    const FText NewInfoText = FText::Join(FText::FromString(TEXT("\n")), Lines);
    if (!InfoText.EqualTo(NewInfoText))
    {
        UE_MVVM_SET_PROPERTY_VALUE(InfoText, NewInfoText);
    }
    if (Revision != PresentationRevision)
    {
        return;
    }
    TArray<FTerItemActionViewData> NewActions = BuildActions(PlayerState);
    const bool bSameActions = Algo::Compare(LastNotifiedActions, NewActions,
        [](const FTerItemActionViewData& A, const FTerItemActionViewData& B)
        {
            return A.ActionTag == B.ActionTag && A.DisplayName.EqualTo(B.DisplayName) &&
                A.SortOrder == B.SortOrder && A.bEnabled == B.bEnabled;
        });
    if (!bSameActions)
    {
        // Comparison only: GetActions must keep querying live GAS/ownership state.
        LastNotifiedActions = MoveTemp(NewActions);
        UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(GetActions);
    }
}

TArray<FTerItemActionViewData> UTerItemEntryViewModel::GetActions() const
{
    return BuildActions(GetSourcePlayerState());
}

TArray<FTerItemActionViewData> UTerItemEntryViewModel::BuildActions(ATerPlayerState* PlayerState) const
{
    TArray<FTerItemActionViewData> Result;
    if (!PlayerState || !IsValid(ItemInstance))
    {
        return Result;
    }

    FTerItemActionContext Context;
    Context.bIsShop = bIsShop;
    const UTerFeatureAccessComponent* Access = PlayerState->FindComponentByClass<UTerFeatureAccessComponent>();
    const UTerItemDefinition* Definition = ItemInstance->GetDefinition();
    const FName TargetId = Definition ? Definition->GetRowName() : NAME_None;
    for (const FTerItemAction& Action : ItemInstance->GetActions(PlayerState->GetAbilitySystemComponent(), Context))
    {
        FTerItemActionViewData& View = Result.AddDefaulted_GetRef();
        View.ActionTag = Action.ActionTag;
        View.bEnabled = Action.bEnabled;
        if (View.bEnabled && Access && Access->IsGuideActive())
        {
            FGameplayTag GuideAction;
            if (Action.ActionTag == TerItemTags::Action_UI_Equip)
            {
                GuideAction = TerMenuAccessTags::Action_InventoryEquip;
            }
            else if (Action.ActionTag == TerItemTags::Action_UI_Unequip)
            {
                GuideAction = TerMenuAccessTags::Action_InventoryUnequip;
            }
            View.bEnabled = Access->IsUIActionAllowed(GuideAction, TargetId);
        }
        if (ActionDisplayData)
        {
            const FTerItemActionDisplayEntry Display = ActionDisplayData->GetActionDisplay(Action.ActionTag);
            View.DisplayName = Display.DisplayName;
            View.SortOrder = Display.SortOrder;
        }
        else
        {
            View.DisplayName = FText::FromString(Action.ActionTag.ToString());
        }
    }
    Result.Sort([](const FTerItemActionViewData& A, const FTerItemActionViewData& B)
    {
        return A.SortOrder != B.SortOrder ? A.SortOrder < B.SortOrder : A.ActionTag.ToString() < B.ActionTag.ToString();
    });
    return Result;
}

bool UTerItemEntryViewModel::RequestAction(FGameplayTag ActionTag)
{
    ATerPlayerState* PlayerState = GetSourcePlayerState();
    const UTerFeatureAccessComponent* Access = PlayerState ? PlayerState->FindComponentByClass<UTerFeatureAccessComponent>() : nullptr;
    if (Access && Access->IsGuideActive())
    {
        return false;
    }
    return PlayerState && PlayerState->HasAuthority() && !ActionTag.MatchesTag(TerItemTags::Action_UI) &&
        ItemInstance->RequestAction(PlayerState->GetAbilitySystemComponent(), ActionTag);
}

bool UTerItemEntryViewModel::CanRequestUIAction(FGameplayTag ActionTag) const
{
    ATerPlayerState* PlayerState = GetSourcePlayerState();
    if (!PlayerState || !PlayerState->HasAuthority()) return false;
    return GetActions().ContainsByPredicate([ActionTag](const FTerItemActionViewData& Action)
    {
        return Action.ActionTag == ActionTag && Action.bEnabled;
    });
}

bool UTerItemEntryViewModel::Drop(int32 InQuantity)
{
    ATerPlayerState* PlayerState = GetSourcePlayerState();
    return PlayerState && CanRequestUIAction(TerItemTags::Action_UI_Drop) &&
        PlayerState->GetInventoryManagerComponent()->DropItem(ItemInstance, InQuantity);
}

bool UTerItemEntryViewModel::AssignQuickSlot(int32 SlotIndex)
{
    ATerPlayerState* PlayerState = GetSourcePlayerState();
    UTerQuickBarComponent* QuickBar = PlayerState ? PlayerState->GetQuickBarComponent() : nullptr;
    return QuickBar && CanRequestUIAction(TerItemTags::Action_UI_AssignQuickSlot) && QuickBar->AssignItemToSlot(SlotIndex, ItemInstance);
}

bool UTerItemEntryViewModel::Sell()
{
    UE_LOG(LogTer, Warning, TEXT("Item ViewModel Sell is not implemented."));
    return false;
}
