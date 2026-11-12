#include "World/Event/TerEventAction_EquipItem.h"

#include "GameFramework/Pawn.h"
#include "TerLogChannels.h"
#include "World/Event/TerEventTrigger.h"

bool UTerEventAction_EquipItem::Execute_Implementation(const FTerEventExecutionContext& Context)
{
	if (!IsValid(Context.PlayerPawn) || Context.PlayerPawn->GetWorld() != Context.World)
	{
		UE_LOG(LogTer, Warning, TEXT("Equip Item Action %s: invalid or foreign-world player."), *GetPathName());
		return false;
	}
	PendingOperations.RemoveAll([](const UTerEventEquipItemOperation* Operation)
	{
		return !IsValid(Operation) || !Operation->IsPending();
	});
	UTerEventEquipItemOperation* Operation = NewObject<UTerEventEquipItemOperation>(this);
	PendingOperations.Add(Operation);
	AActor* ExecutionOwner = Context.Trigger ? static_cast<AActor*>(Context.Trigger.Get()) : Context.PlayerPawn.Get();
	return Operation->Start(ExecutionOwner, Context.PlayerPawn, Equipment,
		[WeakThis = TWeakObjectPtr<UTerEventAction_EquipItem>(this)](bool bSuccess, FText Error)
		{
			UE_LOG(LogTer, Log, TEXT("Trigger EquipItem finished: %s (%s)"),
				bSuccess ? TEXT("accepted") : TEXT("failed"), *Error.ToString());
			if (UTerEventAction_EquipItem* Action = WeakThis.Get())
			{
				Action->PendingOperations.RemoveAll([](const UTerEventEquipItemOperation* Pending)
				{
					return !IsValid(Pending) || !Pending->IsPending();
				});
			}
		});
}
