#include "World/Event/TerEventEquipItem.h"

#include "GameFramework/Pawn.h"
#include "Engine/AssetManager.h"
#include "Engine/GameInstance.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "Items/Fragment/TerItemFragment_Usable.h"
#include "Items/QuickBar/TerQuickBarComponent.h"
#include "Items/TerItemDefinition.h"
#include "Items/TerItemInstance.h"
#include "Player/Component/TerEquipmentManagerComponent.h"
#include "Player/Component/TerInventoryManagerComponent.h"
#include "Player/TerPlayerState.h"
#include "TerLogChannels.h"
#include "UObject/StrongObjectPtr.h"
#include "World/Reset/TerWorldResetTags.h"
#include "World/Reset/TerWorldResetTypes.h"

namespace TerEventEquipItemPrivate
{
	TArray<UTerItemInstance*> FindOrGrantOwnedItems(UTerInventoryManagerComponent& Inventory,
		const UTerItemDefinition* Definition, FText& Error, const TFunction<bool()>& IsCurrent)
	{
		TArray<UTerItemInstance*> Items = Inventory.GetItemsByDefinition(Definition);
		if (!Items.IsEmpty())
		{
			return Items;
		}

		const int32 AddedQuantity = Inventory.AddItemDefinition(Definition, 1);
		// Inventory notifications may synchronously cancel or reset the request.
		if (IsCurrent && !IsCurrent())
		{
			return {};
		}
		if (AddedQuantity != 1)
		{
			Error = FText::FromString(TEXT("Inventory rejected the item grant."));
			return {};
		}

		Items = Inventory.GetItemsByDefinition(Definition);
		if (Items.IsEmpty())
		{
			Error = FText::FromString(TEXT("No owned instance found after granting."));
		}
		return Items;
	}

	bool AssignQuickBarItem(APawn* Player, const FTerEventAssignQuickBarItemPayload& Payload, FText& Error,
		const TFunction<bool()>& IsCurrent)
	{
		ATerPlayerState* State = IsValid(Player) ? Player->GetPlayerState<ATerPlayerState>() : nullptr;
		UTerInventoryManagerComponent* Inventory = State ? State->GetInventoryManagerComponent() : nullptr;
		UTerQuickBarComponent* QuickBar = State ? State->GetQuickBarComponent() : nullptr;
		const UTerItemDefinition* Definition = Payload.ItemDefinition.Get();
		if (!IsValid(State) || !State->HasAuthority() || !IsValid(Inventory) || !IsValid(QuickBar) ||
			!QuickBar->HasBegunPlay() || !IsValid(Definition))
		{
			Error = FText::FromString(TEXT("AssignQuickBarItem requires an authoritative player, inventory, initialized QuickBar and loaded item definition."));
			return false;
		}
		if (Payload.SlotIndex < 0 || Payload.SlotIndex >= UTerQuickBarComponent::NumSlots ||
			!Definition->FindFragment<UTerItemFragment_Usable>())
		{
			Error = FText::FromString(TEXT("AssignQuickBarItem requires a valid zero-based slot and an item with a Usable fragment."));
			return false;
		}

		const TArray<UTerItemInstance*> Items = FindOrGrantOwnedItems(*Inventory, Definition, Error, IsCurrent);
		if (Items.IsEmpty())
		{
			return false;
		}

		UTerItemInstance* ItemToAssign = QuickBar->GetSlotState(Payload.SlotIndex).ItemInstance.Get();
		if (!Items.Contains(ItemToAssign))
		{
			ItemToAssign = Items[0];
			for (int32 SlotIndex = 0; SlotIndex < UTerQuickBarComponent::NumSlots; ++SlotIndex)
			{
				UTerItemInstance* AssignedItem = QuickBar->GetSlotState(SlotIndex).ItemInstance.Get();
				if (Items.Contains(AssignedItem))
				{
					ItemToAssign = AssignedItem;
					break;
				}
			}
		}

		if (!QuickBar->AssignItemToSlot(Payload.SlotIndex, ItemToAssign))
		{
			Error = FText::FromString(TEXT("QuickBar rejected the item assignment."));
			return false;
		}
		return true;
	}
}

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
		const TArray<UTerItemInstance*> Items = TerEventEquipItemPrivate::FindOrGrantOwnedItems(*Inventory, Definition, Error, IsCurrent);
		if (Items.IsEmpty())
		{
			return false;
		}
		if (!Payload.bEquipImmediately)
		{
			bAccepted = true;
		}
		else
		{
			const UTerItemInstance* EquippedItem = Equipment->GetEquippedItem(Payload.Slot);
			UTerItemInstance* ItemToEquip = Items[0];
			for (UTerItemInstance* OwnedItem : Items)
			{
				if (OwnedItem == EquippedItem)
				{
					ItemToEquip = OwnedItem;
					break;
				}
				if (OwnedItem->IsEquipped() && !ItemToEquip->IsEquipped())
				{
					ItemToEquip = OwnedItem;
				}
			}

			bAccepted = Equipment->EquipItem(ItemToEquip, Payload.Slot);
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
	return StartItem(ExecutionOwner, Player, Payload.ItemDefinition,
		[Payload](APawn* CurrentPlayer, FText& Error, TFunction<bool()> IsCurrent)
		{
			return TerEventEquipItem::Execute(CurrentPlayer, Payload, Error, MoveTemp(IsCurrent));
		}, MoveTemp(Completion));
}

bool UTerEventEquipItemOperation::Start(AActor* ExecutionOwner, APawn* Player,
	const FTerEventAssignQuickBarItemPayload& Payload, TFunction<void(bool, FText)> Completion)
{
	return StartItem(ExecutionOwner, Player, Payload.ItemDefinition,
		[Payload](APawn* CurrentPlayer, FText& Error, TFunction<bool()> IsCurrent)
		{
			return TerEventEquipItemPrivate::AssignQuickBarItem(CurrentPlayer, Payload, Error, IsCurrent);
		}, MoveTemp(Completion));
}

bool UTerEventEquipItemOperation::StartItem(AActor* ExecutionOwner, APawn* Player,
	const TSoftObjectPtr<UTerItemDefinition>& Definition, FApplyItem Apply, TFunction<void(bool, FText)> Completion)
{
	const TStrongObjectPtr<UTerEventEquipItemOperation> KeepAlive(this);
	Cancel();
	RequestOwner = ExecutionOwner;
	PlayerPawn = Player;
	PlayerState = IsValid(Player) ? Player->GetPlayerState<ATerPlayerState>() : nullptr;
	RequestWorld = IsValid(Player) ? Player->GetWorld() : nullptr;
	ItemDefinition = Definition;
	ApplyItem = MoveTemp(Apply);
	OnCompleted = MoveTemp(Completion);
	bPending = true;

	if (!IsPlayerCurrent() || ItemDefinition.IsNull())
	{
		Finish(false, FText::FromString(TEXT("The item action requires a current authoritative player and an item definition.")));
		return false;
	}

	RequestOwner->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandleActorEndPlay);
	PlayerPawn->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandleActorEndPlay);
	PlayerState->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandleActorEndPlay);
	UGameplayMessageSubsystem* Messages = UGameInstance::GetSubsystem<UGameplayMessageSubsystem>(RequestWorld->GetGameInstance());
	if (!Messages)
	{
		Finish(false, FText::FromString(TEXT("The item action requires world reset notifications.")));
		return false;
	}
	ResetListener = Messages->RegisterListener<FTerWorldResetMessage>(
		TerWorldResetTags::Message_Reset, this, &ThisClass::HandleWorldReset);

	if (ItemDefinition.Get())
	{
		return ApplyLoadedItem();
	}

	DefinitionLoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(
		ItemDefinition.ToSoftObjectPath(), FStreamableDelegate::CreateUObject(this, &ThisClass::DefinitionLoaded));
	if (!DefinitionLoad)
	{
		Finish(false, FText::FromString(TEXT("The item action could not request asynchronous definition loading.")));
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
	ApplyLoadedItem();
}

bool UTerEventEquipItemOperation::ApplyLoadedItem()
{
	// A synchronous inventory notification can cancel the operation during this call.
	FApplyItem Apply = MoveTemp(ApplyItem);
	FText Error;
	const bool bSuccess = Apply(PlayerPawn.Get(), Error, [this]()
	{
		return bPending && IsPlayerCurrent();
	});
	Finish(bSuccess, Error);
	return bSuccess;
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
		UE_LOG(LogTer, Warning, TEXT("Event item action '%s': %s"), *ItemDefinition.ToString(), *Error.ToString());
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
	ItemDefinition.Reset();
	ApplyItem = nullptr;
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
