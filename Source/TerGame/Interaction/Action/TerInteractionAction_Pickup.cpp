#include "Interaction/Action/TerInteractionAction_Pickup.h"

#include "Character/TerCharacter.h"
#include "Currency/TerCurrencyComponent.h"
#include "Currency/TerNuxGainSource.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "Items/TerItemDefinition.h"
#include "Items/TerItemMessages.h"
#include "Items/TerItemRowData.h"
#include "Items/TerItemTags.h"
#include "Items/World/TerItemPickupActor.h"
#include "Player/Component/TerInventoryManagerComponent.h"
#include "Player/TerPlayerState.h"
#include "TerLogChannels.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerInteractionAction_Pickup)

#define LOCTEXT_NAMESPACE "TerInteractionAction_Pickup"

UTerInteractionAction_Pickup::UTerInteractionAction_Pickup()
{
	Verb = LOCTEXT("PickupVerb", "획득");
}

bool UTerInteractionAction_Pickup::CanExecute_Implementation(const ATerCharacter* Interactor, const AActor* Target) const
{
	const ATerItemPickupActor* PickupActor = Cast<ATerItemPickupActor>(Target);
	return IsValid(Interactor) && IsValid(PickupActor) && PickupActor->IsPickupAvailable()
		&& (!PickupActor->Items.IsEmpty() || PickupActor->Nux > 0);
}

bool UTerInteractionAction_Pickup::ShouldBroadcastCompleted() const
{
	return false;
}

bool UTerInteractionAction_Pickup::Execute_Implementation(ATerCharacter* Interactor, AActor* Target)
{
	ATerItemPickupActor* PickupActor = Cast<ATerItemPickupActor>(Target);
	if (!IsValid(Interactor) || !IsValid(PickupActor) || PickupActor->IsActorBeingDestroyed()
		|| !PickupActor->IsPickupAvailable()
		|| (PickupActor->Items.IsEmpty() && PickupActor->Nux <= 0)
		|| !CanExecute(Interactor, Target))
	{
		return false;
	}

	if (!IsValid(Interactor) || !IsValid(PickupActor) || PickupActor->IsActorBeingDestroyed()
		|| !PickupActor->IsPickupAvailable())
	{
		return false;
	}

	TGuardValue<bool> CollectionGuard(PickupActor->bCollecting, true);
	if (!ensureMsgf(Interactor->HasAuthority() && PickupActor->HasAuthority(),
		TEXT("Pickup interaction must execute on authority.")))
	{
		return false;
	}

	ATerPlayerState* PlayerState = Interactor->GetPlayerState<ATerPlayerState>();
	const int32 Nux = PickupActor->Nux;
	UTerCurrencyComponent* Currency = nullptr;
	if (Nux > 0)
	{
		Currency = PlayerState ? PlayerState->GetCurrencyComponent() : nullptr;
		if (!IsValid(Currency))
		{
			UE_LOG(LogTer, Warning, TEXT("Pickup '%s' failed: player currency is unavailable."), *GetNameSafe(PickupActor));
			return false;
		}
	}

	UTerInventoryManagerComponent* Inventory = PlayerState ? PlayerState->GetInventoryManagerComponent() : nullptr;
	if (!PickupActor->Items.IsEmpty() && !Inventory)
	{
		UE_LOG(LogTer, Warning, TEXT("Pickup '%s' failed: player inventory is unavailable."), *GetNameSafe(PickupActor));
		return false;
	}

	FTerItemAcquiredMessage Message;
	Message.PlayerState = PlayerState;
	Message.Items = PickupActor->Items;

	for (int32 ItemIndex = 0; ItemIndex < Message.Items.Num(); ++ItemIndex)
	{
		const FTerItemGrant& Item = Message.Items[ItemIndex];
		const FTerItemCommonRow* CommonData = IsValid(Item.Definition) ? Item.Definition->GetCommonData() : nullptr;
		if (Item.Quantity <= 0 || !CommonData || CommonData->MaxStackCount <= 0)
		{
			UE_LOG(LogTer, Warning, TEXT("Pickup '%s' has invalid item %d (Definition='%s', Quantity=%d)."),
				*GetNameSafe(PickupActor), ItemIndex, *GetNameSafe(Item.Definition), Item.Quantity);
			return false;
		}
	}

	for (int32 ItemIndex = 0; ItemIndex < Message.Items.Num(); ++ItemIndex)
	{
		const FTerItemGrant& Item = Message.Items[ItemIndex];
		const int32 AddedQuantity = Inventory->AddItemDefinition(Item.Definition, Item.Quantity);
		if (AddedQuantity == Item.Quantity && IsValid(PickupActor) && !PickupActor->IsActorBeingDestroyed())
		{
			continue;
		}

		UE_LOG(LogTer, Warning, TEXT("Pickup '%s' failed to grant '%s' x%d (added %d). Rolling back its contents."),
			*GetNameSafe(PickupActor), *GetNameSafe(Item.Definition), Item.Quantity, AddedQuantity);

		// Rollback restores quantities. Inventory instance identity is not guaranteed.
		for (int32 GrantedIndex = ItemIndex; GrantedIndex >= 0; --GrantedIndex)
		{
			const FTerItemGrant& GrantedItem = Message.Items[GrantedIndex];
			const int32 Quantity = GrantedIndex == ItemIndex ? AddedQuantity : GrantedItem.Quantity;
			if (Quantity <= 0)
			{
				continue;
			}

			const int32 RemovedQuantity = Inventory->RemoveGrantedItemForRollback(GrantedItem.Definition, Quantity);
			if (RemovedQuantity != Quantity)
			{
				UE_LOG(LogTer, Warning, TEXT("Pickup '%s' rollback for '%s' removed %d of %d."),
					*GetNameSafe(PickupActor), *GetNameSafe(GrantedItem.Definition), RemovedQuantity, Quantity);
			}
		}
		return false;
	}

	TGuardValue<bool> GrantGuard(PickupActor->bGrantCommitted, true);
	if (Currency)
	{
		FTerNuxGainSource Source;
		Source.SourceLocation = PickupActor->GetActorLocation();
		Source.Presentation = ETerNuxGainPresentation::Absorb;
		Currency->GrantNux(Nux, Source);
	}

	if (!Message.Items.IsEmpty())
	{
		UGameplayMessageSubsystem::Get(PlayerState).BroadcastMessage(TerItemTags::Message_Acquired, Message);
	}

	if (IsValid(PickupActor) && !PickupActor->IsActorBeingDestroyed())
	{
		PickupActor->NotifyCollected(Interactor);
	}

	return true;
}

#undef LOCTEXT_NAMESPACE
