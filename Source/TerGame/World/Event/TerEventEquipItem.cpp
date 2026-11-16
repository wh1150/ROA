#include "World/Event/TerEventEquipItem.h"

#include "GameFramework/Pawn.h"
#include "Engine/AssetManager.h"
#include "Engine/GameInstance.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "Items/TerItemDefinition.h"
#include "Items/TerItemInstance.h"
#include "Player/Component/TerEquipmentManagerComponent.h"
#include "Player/Component/TerInventoryManagerComponent.h"
#include "Player/TerPlayerState.h"
#include "TerLogChannels.h"
#include "UObject/StrongObjectPtr.h"
#include "World/Reset/TerWorldResetTags.h"
#include "World/Reset/TerWorldResetTypes.h"

bool TerEventEquipItem::Execute(APawn* Player, const FTerEventEquipItemPayload& Payload, FText& Error,
	TFunction<bool()> IsCurrent)
{
	Error = FText();
	ATerPlayerState* State = IsValid(Player) ? Player->GetPlayerState<ATerPlayerState>() : nullptr;
	UTerInventoryManagerComponent* Inventory = State ? State->GetInventoryManagerComponent() : nullptr;
	UTerEquipmentManagerComponent* Equipment = State ? State->GetEquipmentManagerComponent() : nullptr;
	const UTerItemDefinition* Definition = Payload.ItemDefinition.Get();
	bool bAccepted = false;
	if (!IsValid(State) || !State->HasAuthority() || !IsValid(Inventory) || !Definition
		|| (Payload.bEquipImmediately && !IsValid(Equipment)))
	{
		Error = FText::FromString(TEXT("EquipItem requires an authoritative player, inventory and a loaded item definition (and equipment for immediate equip)."));
	}
	else if (Payload.bEquipImmediately && !Payload.Slot.IsValid())
	{
		// An authoring error must not leave a saved grant behind.
		Error = FText::FromString(TEXT("EquipItem: immediate equip requires a destination slot."));
	}
	else
	{
		TArray<UTerItemInstance*> Items = Inventory->GetItemsByDefinition(Definition);
		if (Items.IsEmpty())
		{
			const int32 AddedQuantity = Inventory->AddItemDefinition(Definition, 1);
			// Inventory notifications may synchronously cancel/reset this invocation.
			if (IsCurrent && !IsCurrent())
			{
				return false;
			}
			if (AddedQuantity != 1)
			{
				Error = FText::FromString(TEXT("EquipItem: inventory rejected the item grant."));
			}
			else
			{
				Items = Inventory->GetItemsByDefinition(Definition);
			}
		}

		if (Items.IsEmpty())
		{
			if (Error.IsEmpty())
			{
				Error = FText::FromString(TEXT("EquipItem: no owned instance found after granting."));
			}
		}
		else if (!Payload.bEquipImmediately)
		{
			bAccepted = true;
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

bool UTerEventEquipItemOperation::Start(AActor* ExecutionOwner, APawn* Player,
	const FTerEventEquipItemPayload& Payload, TFunction<void(bool, FText)> Completion)
{
	const TStrongObjectPtr<UTerEventEquipItemOperation> KeepAlive(this);
	Cancel();
	RequestOwner = ExecutionOwner;
	PlayerPawn = Player;
	PlayerState = IsValid(Player) ? Player->GetPlayerState<ATerPlayerState>() : nullptr;
	RequestWorld = IsValid(Player) ? Player->GetWorld() : nullptr;
	ItemPayload = Payload;
	OnCompleted = MoveTemp(Completion);
	bPending = true;

	if (!IsPlayerCurrent() || ItemPayload.ItemDefinition.IsNull())
	{
		Finish(false, FText::FromString(TEXT("EquipItem requires a current authoritative player and an item definition.")));
		return false;
	}

	RequestOwner->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandleActorEndPlay);
	PlayerPawn->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandleActorEndPlay);
	PlayerState->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandleActorEndPlay);
	UGameplayMessageSubsystem* Messages = UGameInstance::GetSubsystem<UGameplayMessageSubsystem>(RequestWorld->GetGameInstance());
	if (!Messages)
	{
		Finish(false, FText::FromString(TEXT("EquipItem requires world reset notifications.")));
		return false;
	}
	ResetListener = Messages->RegisterListener<FTerWorldResetMessage>(
		TerWorldResetTags::Message_Reset, this, &ThisClass::HandleWorldReset);

	if (ItemPayload.ItemDefinition.Get())
	{
		const FTerEventEquipItemPayload Copy = ItemPayload;
		FText Error;
		const bool bSuccess = TerEventEquipItem::Execute(Player, Copy, Error, [this]()
		{
			return bPending && IsPlayerCurrent();
		});
		Finish(bSuccess, Error);
		return bSuccess;
	}

	DefinitionLoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(
		ItemPayload.ItemDefinition.ToSoftObjectPath(), FStreamableDelegate::CreateUObject(this, &ThisClass::DefinitionLoaded));
	if (!DefinitionLoad)
	{
		Finish(false, FText::FromString(TEXT("EquipItem could not request asynchronous definition loading.")));
		return false;
	}
	return true;
}

bool UTerEventEquipItemOperation::IsPlayerCurrent() const
{
	return RequestOwner.IsValid() && !RequestOwner->IsActorBeingDestroyed()
		&& PlayerPawn.IsValid() && !PlayerPawn->IsActorBeingDestroyed()
		&& PlayerState.IsValid() && !PlayerState->IsActorBeingDestroyed()
		&& RequestWorld.IsValid() && !RequestWorld->bIsTearingDown
		&& RequestOwner->GetWorld() == RequestWorld.Get()
		&& PlayerPawn->GetWorld() == RequestWorld.Get()
		&& PlayerState->GetWorld() == RequestWorld.Get()
		&& PlayerPawn->GetPlayerState<ATerPlayerState>() == PlayerState.Get()
		&& PlayerState->HasAuthority();
}

void UTerEventEquipItemOperation::DefinitionLoaded()
{
	const TStrongObjectPtr<UTerEventEquipItemOperation> KeepAlive(this);
	if (!bPending)
	{
		return;
	}
	if (!IsPlayerCurrent())
	{
		Cancel();
		return;
	}
	FText Error;
	const FTerEventEquipItemPayload Copy = ItemPayload;
	const bool bSuccess = TerEventEquipItem::Execute(PlayerPawn.Get(), Copy, Error, [this]()
	{
		return bPending && IsPlayerCurrent();
	});
	Finish(bSuccess, Error);
}

void UTerEventEquipItemOperation::Finish(bool bSuccess, FText Error)
{
	if (!bPending)
	{
		return;
	}
	TFunction<void(bool, FText)> Completion = MoveTemp(OnCompleted);
	if (!bSuccess)
	{
		UE_LOG(LogTer, Warning, TEXT("Event EquipItem '%s': %s"), *ItemPayload.ItemDefinition.ToString(), *Error.ToString());
	}
	Cleanup();
	if (Completion)
	{
		Completion(bSuccess, Error);
	}
}

void UTerEventEquipItemOperation::Cancel()
{
	OnCompleted = nullptr;
	Cleanup();
}

void UTerEventEquipItemOperation::Cleanup()
{
	bPending = false;
	ResetListener.Unregister();
	if (RequestOwner.IsValid())
	{
		RequestOwner->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleActorEndPlay);
	}
	if (PlayerPawn.IsValid())
	{
		PlayerPawn->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleActorEndPlay);
	}
	if (PlayerState.IsValid())
	{
		PlayerState->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleActorEndPlay);
	}
	if (DefinitionLoad)
	{
		DefinitionLoad->CancelHandle();
		DefinitionLoad.Reset();
	}
	RequestOwner.Reset();
	PlayerPawn.Reset();
	PlayerState.Reset();
	RequestWorld.Reset();
	ItemPayload = FTerEventEquipItemPayload();
}

bool UTerEventEquipItemOperation::IsPending() const
{
	return bPending;
}

void UTerEventEquipItemOperation::HandleActorEndPlay(AActor* Actor, EEndPlayReason::Type EndPlayReason)
{
	Cancel();
}

void UTerEventEquipItemOperation::HandleWorldReset(FGameplayTag Channel, const FTerWorldResetMessage& Message)
{
	if (Message.World == RequestWorld.Get())
	{
		Cancel();
	}
}

void UTerEventEquipItemOperation::BeginDestroy()
{
	Cancel();
	Super::BeginDestroy();
}
