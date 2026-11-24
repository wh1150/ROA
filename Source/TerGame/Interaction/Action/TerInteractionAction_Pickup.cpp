#include "Interaction/Action/TerInteractionAction_Pickup.h"

#include "Character/TerCharacter.h"
#include "Items/TerItemDefinition.h"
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
		&& IsValid(PickupActor->GetItemDefinition()) && PickupActor->GetQuantity() > 0;
}

bool UTerInteractionAction_Pickup::ShouldBroadcastCompleted() const
{
	return false;
}

bool UTerInteractionAction_Pickup::Execute_Implementation(ATerCharacter* Interactor, AActor* Target)
{
	ATerItemPickupActor* PickupActor = Cast<ATerItemPickupActor>(Target);
	if (!IsValid(PickupActor) || !CanExecute(Interactor, Target))
	{
		return false;
	}

	// Inventory mutation is authority-only. Interaction execution must reach this action on authority.
	if (!ensureMsgf(Interactor->HasAuthority() && PickupActor->HasAuthority(), TEXT("Pickup interaction must execute on authority.")))
	{
		return false;
	}

	ATerPlayerState* PlayerState = Interactor->GetPlayerState<ATerPlayerState>();
	UTerInventoryManagerComponent* Inventory = PlayerState ? PlayerState->GetInventoryManagerComponent() : nullptr;
	const int32 Quantity = PickupActor->GetQuantity();
	if (!Inventory)
	{
		UE_LOG(LogTer, Warning, TEXT("Pickup '%s' failed: player inventory is unavailable."), *GetNameSafe(PickupActor));
		return false;
	}

	const int32 AddedQuantity = Inventory->AddItemDefinition(PickupActor->GetItemDefinition(), Quantity);
	if (AddedQuantity != Quantity)
	{
		UE_LOG(LogTer, Warning, TEXT("Pickup '%s' failed to grant '%s' x%d (added %d)."),
			*GetNameSafe(PickupActor), *GetNameSafe(PickupActor->GetItemDefinition()), Quantity, AddedQuantity);
		return false;
	}

	PickupActor->NotifyCollected(Interactor);
	return true;
}

#undef LOCTEXT_NAMESPACE
