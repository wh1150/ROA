#include "UI/Viewmodel/TerItemEntryViewModel.h"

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
#include "Player/TerPlayerState.h"
#include "TerLogChannels.h"

void UTerItemEntryViewModel::Initialize(APlayerController* PlayerController, UTerItemInstance* Item,
    const UTerItemActionDisplayData* DisplayData, bool bShop)
{
    OwnerController = PlayerController;
    SourcePlayerState = PlayerController ? Cast<ATerPlayerState>(PlayerController->PlayerState) : nullptr;
    ActionDisplayData = DisplayData;
    bIsShop = bShop;
    UE_MVVM_SET_PROPERTY_VALUE(ItemInstance, Item);
    Refresh();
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
    const UTerItemDefinition* Definition = PlayerState ? ItemInstance->GetDefinition() : nullptr;
    const UTerItemFragment_UI* UI = Definition ? Definition->FindFragment<UTerItemFragment_UI>() : nullptr;
    UE_MVVM_SET_PROPERTY_VALUE(DisplayName, Definition ? Definition->GetDisplayName() : FText::GetEmpty());
    UE_MVVM_SET_PROPERTY_VALUE(Description, Definition ? Definition->GetDescription() : FText::GetEmpty());
    UE_MVVM_SET_PROPERTY_VALUE(Icon, UI ? UI->Icon : TSoftObjectPtr<UTexture2D>());
    UE_MVVM_SET_PROPERTY_VALUE(Quantity, Definition ? ItemInstance->GetStackCount() : 0);
    UE_MVVM_SET_PROPERTY_VALUE(Category, Definition ? Definition->ItemCategory : FGameplayTag());
    UE_MVVM_SET_PROPERTY_VALUE(bEquipped, Definition && ItemInstance->IsEquipped());
    const UTerItemFragment_EquipmentEffects* Effects = Definition
        ? Definition->FindFragment<UTerItemFragment_EquipmentEffects>() : nullptr;
    UE_MVVM_SET_PROPERTY_VALUE(bHasSetBonus, Effects && Effects->SetDefinition != nullptr);

    const UTerEquipmentManagerComponent* Equipment = PlayerState ? PlayerState->GetEquipmentManagerComponent() : nullptr;
    // Context is a snapshot: always ask the manager again when refreshing presentation.
    InfoRows = Definition ? ItemInstance->GetInfoRowsWithContext(Equipment ? Equipment->GetItemInfoContext() : FTerItemInfoContext())
        : TArray<FTerItemInfoRow>();
    UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(InfoRows);
    TArray<FText> Lines;
    for (const FTerItemInfoRow& Row : InfoRows)
    {
        Lines.Add(!Row.bUseDescription
            ? FText::Format(NSLOCTEXT("TerItemViewModel", "InfoLine", "{0}: {1}"), Row.Label, Row.Value)
            : Row.Description);
    }
    UE_MVVM_SET_PROPERTY_VALUE(InfoText, FText::Join(FText::FromString(TEXT("\n")), Lines));
    UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(GetActions);
}

TArray<FTerItemActionViewData> UTerItemEntryViewModel::GetActions() const
{
    TArray<FTerItemActionViewData> Result;
    ATerPlayerState* PlayerState = GetSourcePlayerState();
    if (!PlayerState) return Result;

    FTerItemActionContext Context;
    Context.bIsShop = bIsShop;
    for (const FTerItemAction& Action : ItemInstance->GetActions(PlayerState->GetAbilitySystemComponent(), Context))
    {
        FTerItemActionViewData& View = Result.AddDefaulted_GetRef();
        View.ActionTag = Action.ActionTag;
        View.bEnabled = Action.bEnabled;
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
