#include "Items/QuickBar/TerQuickBarComponent.h"

#include "Engine/GameInstance.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "Items/Fragment/TerItemFragment_Usable.h"
#include "Items/TerItemChargeTypes.h"
#include "Items/TerItemActionDispatcher.h"
#include "Items/TerItemDefinition.h"
#include "Items/TerItemInstance.h"
#include "Items/TerItemTags.h"
#include "Player/TerPlayerState.h"
#include "Save/TerSaveGameSubsystem.h"
#include "Save/TerSaveSectionSerialization.h"
#include "System/TerAssetManager.h"
#include "TerLogChannels.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerQuickBarComponent)

namespace TerQuickBarComponentPrivate
{
	const UTerItemDefinition* FindLoadedItemDefinition(const FPrimaryAssetId& ItemId)
	{
		if (!ItemId.IsValid())
		{
			return nullptr;
		}

		const FSoftObjectPath AssetPath = UTerAssetManager::Get().GetPrimaryAssetPath(ItemId);
		const UTerItemDefinition* Definition = AssetPath.IsValid() ? Cast<UTerItemDefinition>(AssetPath.ResolveObject()) : nullptr;
		return Definition && Definition->GetPrimaryAssetId() == ItemId ? Definition : nullptr;
	}
}

bool UTerQuickBarComponent::AssignItemToSlot(const int32 SlotIndex, UTerItemInstance* ItemInstance)
{
	UTerInventoryManagerComponent* Inventory = GetInventoryManager();
	const UTerItemDefinition* Definition = IsValid(ItemInstance) ? ItemInstance->GetDefinition() : nullptr;
	if (!CanMutateQuickBar() || !IsValidSlotIndex(SlotIndex) || !Inventory || !Inventory->ContainsItem(ItemInstance)
		|| !Definition || !Definition->FindFragment<UTerItemFragment_Usable>())
	{
		UE_LOG(LogTer, Warning, TEXT("Cannot assign item '%s' to QuickBar slot %d: authority, slot, Inventory ownership, or use Fragment is invalid."),
			*GetNameSafe(ItemInstance), SlotIndex);
		return false;
	}

	for (int32 ExistingSlotIndex = 0; ExistingSlotIndex < Slots.Num(); ++ExistingSlotIndex)
	{
		if (ExistingSlotIndex != SlotIndex && Slots[ExistingSlotIndex].Definition == Definition)
		{
			Slots[ExistingSlotIndex] = FTerQuickBarRuntimeSlot();
			BroadcastSlotChanged(ExistingSlotIndex);
		}
	}

	FTerQuickBarRuntimeSlot& Slot = Slots[SlotIndex];
	if (Slot.Definition == Definition && Slot.ItemInstance.Get() == ItemInstance)
	{
		return true;
	}

	Slot.Definition = Definition;
	Slot.ItemInstance = ItemInstance;
	BroadcastSlotChanged(SlotIndex);
	return true;
}

bool UTerQuickBarComponent::ClearSlot(const int32 SlotIndex)
{
	if (!CanMutateQuickBar() || !IsValidSlotIndex(SlotIndex))
	{
		return false;
	}
	if (!Slots[SlotIndex].Definition && !Slots[SlotIndex].ItemInstance.IsValid())
	{
		return true;
	}

	Slots[SlotIndex] = FTerQuickBarRuntimeSlot();
	BroadcastSlotChanged(SlotIndex);
	return true;
}

bool UTerQuickBarComponent::UseSlot(const int32 SlotIndex, APlayerController* Instigator)
{
	if (!IsValidSlotIndex(SlotIndex))
	{
		UE_LOG(LogTer, Verbose, TEXT("QuickBar ignored invalid slot index %d."), SlotIndex);
		return false;
	}

	const FTerQuickBarChangedMessage State = GetSlotState(SlotIndex);
	if (!State.bIsActive || !State.ItemInstance)
	{
		UE_LOG(LogTer, Verbose, TEXT("QuickBar ignored inactive or empty slot %d."), SlotIndex);
		return false;
	}

	ATerPlayerState* PlayerState = Cast<ATerPlayerState>(GetOwner());
	return TerItemActionDispatcher::SendActionEvent(PlayerState ? PlayerState->GetAbilitySystemComponent() : nullptr, TerItemTags::Action_Use, State.ItemInstance, Instigator) > 0;
}

FTerQuickBarChangedMessage UTerQuickBarComponent::GetSlotState(const int32 SlotIndex) const
{
	FTerQuickBarChangedMessage Message;
	Message.PlayerState = Cast<ATerPlayerState>(GetOwner());
	Message.SlotIndex = SlotIndex;
	if (!IsValidSlotIndex(SlotIndex))
	{
		return Message;
	}

	const FTerQuickBarRuntimeSlot& Slot = Slots[SlotIndex];
	UTerInventoryManagerComponent* Inventory = GetInventoryManager();
	UTerItemInstance* ItemInstance = Slot.ItemInstance.Get();
	const bool bSlotActive = Inventory && Inventory->ContainsItem(ItemInstance) && ItemInstance->GetStackCount() > 0;
	Message.Definition = const_cast<UTerItemDefinition*>(Slot.Definition.Get());
	Message.ItemInstance = bSlotActive ? ItemInstance : nullptr;
	Message.Quantity = Slot.Definition && Inventory ? Inventory->GetQuantityByDefinition(Slot.Definition) : 0;
	Message.bIsActive = bSlotActive;
	if (bSlotActive)
	{
		const FTerItemChargeState* Charges = ItemInstance->FindRuntimeState<FTerItemChargeState>();
		Message.RemainingUses = FMath::Max(0, Charges ? Charges->CurrentCharges : Message.Quantity);
		const UTerItemFragment_Usable* Usable = Slot.Definition ? Slot.Definition->FindFragment<UTerItemFragment_Usable>() : nullptr;
		FString Error;
		Message.bIsActive = Usable && Usable->CanUse(*ItemInstance, Error);
	}
	return Message;
}

void UTerQuickBarComponent::BeginPlay()
{
	Super::BeginPlay();
	Slots.SetNum(NumSlots);
	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		ChargeChangedListener = UGameplayMessageSubsystem::Get(this).RegisterListener<FTerItemChargeChangedMessage>(
			TerItemTags::Message_ItemChargeChanged, this, &ThisClass::HandleItemChargeChanged);
		StateRequestListener = UGameplayMessageSubsystem::Get(this).RegisterListener<FTerQuickBarStateRequest>(
			TerItemTags::Message_QuickBarStateRequest, this, &ThisClass::HandleStateRequest);
	}

	if (UTerInventoryManagerComponent* Inventory = GetInventoryManager())
	{
		Inventory->OnInventoryChanged.AddUniqueDynamic(this, &ThisClass::HandleInventoryChanged);
	}

	UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	if (CanMutateQuickBar() && GameInstance)
	{
		GameInstance->GetSubsystem<UTerSaveGameSubsystem>()->RegisterSaveSectionParticipant(this);
	}
}

void UTerQuickBarComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ChargeChangedListener.Unregister();
	StateRequestListener.Unregister();
	if (UTerInventoryManagerComponent* Inventory = GetInventoryManager())
	{
		Inventory->OnInventoryChanged.RemoveDynamic(this, &ThisClass::HandleInventoryChanged);
	}
	if (UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr)
	{
		GameInstance->GetSubsystem<UTerSaveGameSubsystem>()->UnregisterSaveSectionParticipant(this);
	}
	DiscardPreparedSaveData();
	Super::EndPlay(EndPlayReason);
}

FName UTerQuickBarComponent::GetSaveCategory() const
{
	return FName(TEXT("Items"));
}

FName UTerQuickBarComponent::GetSaveSectionName() const
{
	return FName(TEXT("QuickBar"));
}

int32 UTerQuickBarComponent::GetSaveSectionVersion() const
{
	return 1;
}

int32 UTerQuickBarComponent::GetSaveLoadPriority() const
{
	return 300;
}

bool UTerQuickBarComponent::CaptureSaveData(FString& OutDataJson, FString& OutError) const
{
	FTerQuickBarSaveData SaveData;
	SaveData.Slots.SetNum(NumSlots);
	UTerInventoryManagerComponent* Inventory = GetInventoryManager();
	for (int32 SlotIndex = 0; SlotIndex < Slots.Num(); ++SlotIndex)
	{
		const FTerQuickBarRuntimeSlot& Slot = Slots[SlotIndex];
		if (!Slot.Definition)
		{
			continue;
		}
		if (!Slot.Definition->GetPrimaryAssetId().IsValid())
		{
			OutError = FString::Printf(TEXT("QuickBar slot %d has an invalid ItemDefinition."), SlotIndex);
			return false;
		}

		FTerQuickBarSaveSlot& SaveSlot = SaveData.Slots[SlotIndex];
		SaveSlot.PrimaryAssetId = Slot.Definition->GetPrimaryAssetId().ToString();
		const UTerItemInstance* ItemInstance = Slot.ItemInstance.Get();
		if (Inventory && Inventory->ContainsItem(ItemInstance) && ItemInstance->GetInstanceId().IsValid())
		{
			SaveSlot.InstanceId = ItemInstance->GetInstanceId().ToString(EGuidFormats::DigitsWithHyphens);
		}
	}
	return FTerSaveSectionSerialization::StructToJson(FTerQuickBarSaveData::StaticStruct(), &SaveData, OutDataJson, OutError);
}

bool UTerQuickBarComponent::CollectSaveAssets(const FString& DataJson, const bool bResetToDefault,
	const FTerSaveAssetCollectionContext& Context, FTerSaveAssetRequests& OutRequests, FString& OutError) const
{
	if (bResetToDefault) return true;
	FTerQuickBarSaveData SaveData;
	FString ParseError;
	// Prepare retains the existing warning-and-clear policy for malformed or unresolved slots.
	if (!FTerSaveSectionSerialization::JsonToStruct(DataJson, FTerQuickBarSaveData::StaticStruct(), &SaveData, ParseError)) return true;
	for (int32 Index = 0; Index < FMath::Min(SaveData.Slots.Num(), NumSlots); ++Index)
	{
		const FPrimaryAssetId DefinitionId = FPrimaryAssetId::FromString(SaveData.Slots[Index].PrimaryAssetId);
		if (!DefinitionId.IsValid()) continue;
		const FSoftObjectPath Path = UTerAssetManager::Get().GetPrimaryAssetPath(DefinitionId);
		if (Path.IsValid()) OutRequests.OptionalPaths.AddUnique(Path);
	}
	return true;
}

bool UTerQuickBarComponent::PrepareSaveData(const FString& DataJson, const bool bResetToDefault, FString& OutError)
{
	DiscardPreparedSaveData();
	bHasPreparedSaveData = true;
	PreparedSlots.SetNum(NumSlots);
	if (bResetToDefault)
	{
		return true;
	}

	FTerQuickBarSaveData SaveData;
	if (!FTerSaveSectionSerialization::JsonToStruct(DataJson, FTerQuickBarSaveData::StaticStruct(), &SaveData, OutError))
	{
		UE_LOG(LogTer, Warning, TEXT("QuickBar save data is invalid and all slots will be cleared: %s"), *OutError);
		OutError.Reset();
		return true;
	}
	if (SaveData.Slots.Num() != NumSlots)
	{
		UE_LOG(LogTer, Warning, TEXT("QuickBar save data has %d slots; expected %d. Extra slots will be ignored and missing slots cleared."),
			SaveData.Slots.Num(), NumSlots);
	}

	TSet<const UTerItemDefinition*> Definitions;
	const int32 SlotsToPrepare = FMath::Min(SaveData.Slots.Num(), NumSlots);
	for (int32 SlotIndex = 0; SlotIndex < SlotsToPrepare; ++SlotIndex)
	{
		const FTerQuickBarSaveSlot& SaveSlot = SaveData.Slots[SlotIndex];
		FPreparedQuickBarSlot& PreparedSlot = PreparedSlots[SlotIndex];
		if (SaveSlot.PrimaryAssetId.IsEmpty())
		{
			if (!SaveSlot.InstanceId.IsEmpty())
			{
				UE_LOG(LogTer, Warning, TEXT("QuickBar slot %d has an InstanceId without a PrimaryAssetId and will be cleared."), SlotIndex);
			}
			continue;
		}

		PreparedSlot.Definition = TerQuickBarComponentPrivate::FindLoadedItemDefinition(
			FPrimaryAssetId::FromString(SaveSlot.PrimaryAssetId));
		if (!PreparedSlot.Definition)
		{
			UE_LOG(LogTer, Warning, TEXT("QuickBar slot %d Definition '%s' could not be resolved and will be cleared."),
				SlotIndex, *SaveSlot.PrimaryAssetId);
			continue;
		}
		if (!PreparedSlot.Definition->FindFragment<UTerItemFragment_Usable>())
		{
			UE_LOG(LogTer, Warning, TEXT("QuickBar slot %d Definition '%s' is not consumable and will be cleared."),
				SlotIndex, *SaveSlot.PrimaryAssetId);
			PreparedSlot = FPreparedQuickBarSlot();
			continue;
		}
		if (Definitions.Contains(PreparedSlot.Definition))
		{
			UE_LOG(LogTer, Warning, TEXT("QuickBar slot %d duplicates Definition '%s' from an earlier slot and will be cleared."),
				SlotIndex, *SaveSlot.PrimaryAssetId);
			PreparedSlot = FPreparedQuickBarSlot();
			continue;
		}
		Definitions.Add(PreparedSlot.Definition);

		if (!SaveSlot.InstanceId.IsEmpty()
			&& (!FGuid::Parse(SaveSlot.InstanceId, PreparedSlot.InstanceId) || !PreparedSlot.InstanceId.IsValid()))
		{
			UE_LOG(LogTer, Warning, TEXT("QuickBar slot %d InstanceId '%s' is invalid; another stack of the same Definition will be used."),
				SlotIndex, *SaveSlot.InstanceId);
			PreparedSlot.InstanceId.Invalidate();
		}
	}
	return true;
}

bool UTerQuickBarComponent::ValidatePreparedSaveData(FString& OutError) const
{
	if (!bHasPreparedSaveData || PreparedSlots.Num() != NumSlots)
	{
		OutError = TEXT("QuickBar data was not prepared.");
		return false;
	}
	return true;
}

void UTerQuickBarComponent::ApplyPreparedSaveData()
{
	check(bHasPreparedSaveData && PreparedSlots.Num() == NumSlots);
	UTerInventoryManagerComponent* Inventory = GetInventoryManager();
	Slots.SetNum(NumSlots);
	for (int32 SlotIndex = 0; SlotIndex < NumSlots; ++SlotIndex)
	{
		const FPreparedQuickBarSlot& PreparedSlot = PreparedSlots[SlotIndex];
		FTerQuickBarRuntimeSlot& Slot = Slots[SlotIndex];
		Slot = FTerQuickBarRuntimeSlot();
		Slot.Definition = PreparedSlot.Definition;
		if (Inventory && PreparedSlot.InstanceId.IsValid())
		{
			UTerItemInstance* SavedInstance = Inventory->FindItemByInstanceId(PreparedSlot.InstanceId);
			if (SavedInstance && SavedInstance->GetDefinition() == PreparedSlot.Definition)
			{
				Slot.ItemInstance = SavedInstance;
			}
		}
		if (!Slot.ItemInstance.IsValid())
		{
			Slot.ItemInstance = FindFallbackInstance(Slot.Definition);
		}
		BroadcastSlotChanged(SlotIndex);
	}
}

void UTerQuickBarComponent::DiscardPreparedSaveData()
{
	PreparedSlots.Reset();
	bHasPreparedSaveData = false;
}

void UTerQuickBarComponent::HandleInventoryChanged(
	const ETerInventoryChangeType ChangeType,
	UTerItemInstance* ItemInstance,
	const int32 InventoryIndex)
{
	const UTerItemDefinition* ChangedDefinition = ItemInstance ? ItemInstance->GetDefinition() : nullptr;
	if (!ChangedDefinition)
	{
		return;
	}

	for (int32 SlotIndex = 0; SlotIndex < Slots.Num(); ++SlotIndex)
	{
		if (Slots[SlotIndex].Definition == ChangedDefinition)
		{
			ResolveSlotInstance(SlotIndex);
			BroadcastSlotChanged(SlotIndex);
		}
	}
}

void UTerQuickBarComponent::HandleItemChargeChanged(FGameplayTag Channel, const FTerItemChargeChangedMessage& Message)
{
	if (Message.Inventory != GetInventoryManager() || !Message.ItemInstance)
	{
		return;
	}
	for (int32 SlotIndex = 0; SlotIndex < Slots.Num(); ++SlotIndex)
	{
		if (Slots[SlotIndex].ItemInstance.Get() == Message.ItemInstance.Get())
		{
			BroadcastSlotChanged(SlotIndex);
		}
	}
}

void UTerQuickBarComponent::HandleStateRequest(FGameplayTag Channel, const FTerQuickBarStateRequest& Request)
{
	if (IsValid(Request.PlayerController) && Request.PlayerController->PlayerState == GetOwner()
		&& IsValidSlotIndex(Request.SlotIndex))
	{
		BroadcastSlotChanged(Request.SlotIndex);
	}
}

bool UTerQuickBarComponent::CanMutateQuickBar() const
{
	const AActor* Owner = GetOwner();
	return Owner && Owner->HasAuthority();
}

bool UTerQuickBarComponent::IsValidSlotIndex(const int32 SlotIndex) const
{
	return Slots.IsValidIndex(SlotIndex);
}

UTerInventoryManagerComponent* UTerQuickBarComponent::GetInventoryManager() const
{
	const ATerPlayerState* PlayerState = Cast<ATerPlayerState>(GetOwner());
	return PlayerState ? PlayerState->GetInventoryManagerComponent() : nullptr;
}

UTerItemInstance* UTerQuickBarComponent::FindFallbackInstance(const UTerItemDefinition* Definition) const
{
	UTerInventoryManagerComponent* Inventory = GetInventoryManager();
	if (!Inventory || !Definition)
	{
		return nullptr;
	}
	const TArray<UTerItemInstance*> Instances = Inventory->GetItemsByDefinition(Definition);
	return Instances.IsEmpty() ? nullptr : Instances[0];
}

void UTerQuickBarComponent::ResolveSlotInstance(const int32 SlotIndex)
{
	FTerQuickBarRuntimeSlot& Slot = Slots[SlotIndex];
	UTerInventoryManagerComponent* Inventory = GetInventoryManager();
	UTerItemInstance* CurrentInstance = Slot.ItemInstance.Get();
	if (!Inventory || !Inventory->ContainsItem(CurrentInstance) || CurrentInstance->GetStackCount() <= 0)
	{
		Slot.ItemInstance = FindFallbackInstance(Slot.Definition);
	}
}

void UTerQuickBarComponent::BroadcastSlotChanged(const int32 SlotIndex) const
{
	if (GetWorld() && UGameplayMessageSubsystem::HasInstance(this))
	{
		UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerItemTags::Message_QuickBarChanged, GetSlotState(SlotIndex));
	}
}
