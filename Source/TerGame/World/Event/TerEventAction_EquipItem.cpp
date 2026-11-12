#include "World/Event/TerEventAction_EquipItem.h"

#include "GameFramework/Pawn.h"
#include "TerLogChannels.h"

bool UTerEventAction_EquipItem::Execute_Implementation(const FTerEventExecutionContext& Context)
{
	if (!IsValid(Context.PlayerPawn) || Context.PlayerPawn->GetWorld() != Context.World)
	{
		UE_LOG(LogTer, Warning, TEXT("Equip Item Action %s: invalid or foreign-world player."), *GetPathName());
		return false;
	}
	FText Error;
	return TerEventEquipItem::Execute(Context.PlayerPawn, Equipment, Error);
}
