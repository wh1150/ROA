#include "Interaction/Action/TerInteractionAction_Chest.h"

#include "Character/TerCharacter.h"
#include "Items/TerItemDefinition.h"
#include "Items/TerItemRowData.h"
#include "Player/Component/TerInventoryManagerComponent.h"
#include "Player/TerPlayerState.h"
#include "TerLogChannels.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerInteractionAction_Chest)

#define LOCTEXT_NAMESPACE "TerInteractionAction_Chest"

UTerInteractionAction_Chest::UTerInteractionAction_Chest()
{
	Verb = LOCTEXT("OpenVerb", "열기");
}

bool UTerInteractionAction_Chest::CanExecute_Implementation(const ATerCharacter* Interactor, const AActor* Target) const
{
	return !bOpened && IsValid(Interactor) && IsValid(Target) && !Items.IsEmpty();
}

bool UTerInteractionAction_Chest::Execute_Implementation(ATerCharacter* Interactor, AActor* Target)
{
	if (!CanExecute(Interactor, Target))
	{
		return false;
	}

	for (int32 ItemIndex = 0; ItemIndex < Items.Num(); ++ItemIndex)
	{
		const FTerChestItemGrant& Item = Items[ItemIndex];
		const FTerItemCommonRow* CommonData = IsValid(Item.Definition) ? Item.Definition->GetCommonData() : nullptr;
		if (!IsValid(Item.Definition) || Item.Quantity <= 0 || !CommonData || CommonData->MaxStackCount <= 0)
		{
			UE_LOG(LogTer, Warning, TEXT("Chest '%s' has invalid item data at index %d (Definition='%s', Quantity=%d, MaxStackCount=%d). Nothing was granted."),
				*GetNameSafe(Target), ItemIndex, *GetNameSafe(Item.Definition), Item.Quantity,
				CommonData ? CommonData->MaxStackCount : 0);
			return false;
		}
	}

	// Inventory mutation is authority-only. Interaction execution must reach this action on authority.
	if (!ensureMsgf(Interactor->HasAuthority() && Target->HasAuthority(), TEXT("Chest interaction must execute on authority.")))
	{
		return false;
	}

	ATerPlayerState* PlayerState = Interactor->GetPlayerState<ATerPlayerState>();
	UTerInventoryManagerComponent* Inventory = PlayerState ? PlayerState->GetInventoryManagerComponent() : nullptr;
	if (!Inventory)
	{
		UE_LOG(LogTer, Warning, TEXT("Chest '%s' failed: player inventory is unavailable."), *GetNameSafe(Target));
		return false;
	}

	int32 GrantedItemCount = 0;
	for (const FTerChestItemGrant& Item : Items)
	{
		const int32 AddedQuantity = Inventory->AddItemDefinition(Item.Definition, Item.Quantity);
		if (AddedQuantity == Item.Quantity)
		{
			++GrantedItemCount;
			continue;
		}

		UE_LOG(LogTer, Warning, TEXT("Chest '%s' failed to grant '%s' x%d (added %d). Rolling back its contents."),
			*GetNameSafe(Target), *GetNameSafe(Item.Definition), Item.Quantity, AddedQuantity);

		// Defensive fallback: this restores quantities only; inventory instance identity is not guaranteed.
		for (int32 GrantedIndex = GrantedItemCount - 1; GrantedIndex >= 0; --GrantedIndex)
		{
			const FTerChestItemGrant& GrantedItem = Items[GrantedIndex];
			const int32 RemovedQuantity = Inventory->RemoveGrantedItemForRollback(GrantedItem.Definition, GrantedItem.Quantity);
			if (RemovedQuantity != GrantedItem.Quantity)
			{
				UE_LOG(LogTer, Warning, TEXT("Chest '%s' rollback for '%s' removed %d of %d."),
					*GetNameSafe(Target), *GetNameSafe(GrantedItem.Definition), RemovedQuantity, GrantedItem.Quantity);
			}
		}
		return false;
	}

	bOpened = true;
	OnOpened.Broadcast(Target);
	return true;
}

#if WITH_EDITOR
EDataValidationResult UTerInteractionAction_Chest::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = CombineDataValidationResults(Super::IsDataValid(Context), EDataValidationResult::Valid);

	for (int32 ItemIndex = 0; ItemIndex < Items.Num(); ++ItemIndex)
	{
		const FTerChestItemGrant& Item = Items[ItemIndex];
		if (!IsValid(Item.Definition))
		{
			Context.AddError(FText::Format(
				LOCTEXT("InvalidDefinition", "Chest item {0} must have a valid Definition."),
				FText::AsNumber(ItemIndex)));
			Result = EDataValidationResult::Invalid;
			continue;
		}

		if (Item.Quantity <= 0)
		{
			Context.AddError(FText::Format(
				LOCTEXT("InvalidQuantity", "Chest item {0} Quantity must be greater than 0."),
				FText::AsNumber(ItemIndex)));
			Result = EDataValidationResult::Invalid;
		}

		const FTerItemCommonRow* CommonData = Item.Definition->GetCommonData();
		if (!CommonData || CommonData->MaxStackCount <= 0)
		{
			Context.AddError(FText::Format(
				LOCTEXT("InvalidMaxStackCount", "Chest item {0} Definition must resolve to a MaxStackCount greater than 0."),
				FText::AsNumber(ItemIndex)));
			Result = EDataValidationResult::Invalid;
		}
	}

	return Result;
}
#endif

#undef LOCTEXT_NAMESPACE
