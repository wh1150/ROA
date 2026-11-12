#include "World/Event/TerEventEquipItem.h"

#include "GameFramework/Pawn.h"
#include "Items/TerItemDefinition.h"
#include "Items/TerItemInstance.h"
#include "Player/Component/TerEquipmentManagerComponent.h"
#include "Player/Component/TerInventoryManagerComponent.h"
#include "Player/TerPlayerState.h"
#include "TerLogChannels.h"

bool TerEventEquipItem::Execute(APawn* Player, const FTerEventEquipItemPayload& Payload, FText& Error)
{
	ATerPlayerState* State = IsValid(Player) ? Player->GetPlayerState<ATerPlayerState>() : nullptr;
	UTerInventoryManagerComponent* Inventory = State ? State->GetInventoryManagerComponent() : nullptr;
	UTerEquipmentManagerComponent* Equipment = State ? State->GetEquipmentManagerComponent() : nullptr;
	const UTerItemDefinition* Definition = Payload.ItemDefinition.Get();
	bool bAccepted = false;
	if (!IsValid(State) || !State->HasAuthority() || !Inventory || !Equipment || !Definition || !Payload.Slot.IsValid())
	{
		Error = FText::FromString(TEXT("EquipItem requires an authoritative player, an owned resident item definition and a valid destination slot."));
	}
	else
	{
		const TArray<UTerItemInstance*> Items = Inventory->GetItemsByDefinition(Definition);
		if (Items.IsEmpty())
		{
			Error = FText::FromString(TEXT("EquipItem: the player does not own the requested item definition."));
		}
		else if (Items.Num() > 1)
		{
			Error = FText::FromString(TEXT("EquipItem: multiple owned instances match; the definition must identify one owned item."));
		}
		else
		{
			bAccepted = Equipment->EquipItem(Items[0], Payload.Slot);
			if (!bAccepted)
			{
				Error = FText::FromString(TEXT("EquipmentManager rejected EquipItem."));
			}
		}
	}
	if (!bAccepted)
	{
		UE_LOG(LogTer, Warning, TEXT("Event EquipItem '%s' -> %s: %s"),
			*Payload.ItemDefinition.ToString(), *Payload.Slot.ToString(), *Error.ToString());
	}
	return bAccepted;
}
