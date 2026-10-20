// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/Component/TerEquipmentManagerComponent.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemInterface.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "HAL/IConsoleManager.h"
#include "Items/Equipment/TerEquipmentDefinition.h"
#include "Items/Equipment/TerEquipmentInstance.h"
#include "Items/Fragment/TerItemFragment_AnimationData.h"
#include "Items/Fragment/TerItemFragment_Equippable.h"
#include "Items/Fragment/TerItemFragment_WeaponPresentation.h"
#include "Items/TerItemDefinition.h"
#include "Items/TerItemInstance.h"
#include "Items/TerItemTags.h"
#include "Player/Combat/Data/TerAttackMotionPreset.h"
#include "Player/Combat/Data/TerGuardMotionData.h"
#include "Player/Component/TerWeaponPresentationComponent.h"
#include "Player/Component/TerInventoryManagerComponent.h"
#include "Player/TerPlayerState.h"
#include "Save/TerSaveGameSubsystem.h"
#include "Save/TerSaveSectionSerialization.h"
#include "TransformMotion/TerPresentationActor.h"
#include "System/TerAssetManager.h"
#include "TerLogChannels.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerEquipmentManagerComponent)

namespace TerEquipmentManagerComponentPrivate
{
	bool TryGetEquipmentSlot(const FString& SlotName, ETerEquipmentSlot& OutSlot)
	{
		if (SlotName == TEXT("Katana"))
		{
			OutSlot = ETerEquipmentSlot::Katana;
			return true;
		}

		if (SlotName == TEXT("GreatSword"))
		{
			OutSlot = ETerEquipmentSlot::GreatSword;
			return true;
		}

		return false;
	}

	FString GetEquipmentSlotName(const ETerEquipmentSlot EquipmentSlot)
	{
		switch (EquipmentSlot)
		{
		case ETerEquipmentSlot::Katana:
			return TEXT("Katana");
		case ETerEquipmentSlot::GreatSword:
			return TEXT("GreatSword");
		case ETerEquipmentSlot::None:
		default:
			return FString();
		}
	}
}

#if !UE_BUILD_SHIPPING
namespace TerEquipmentManagerComponentPrivate
{
	ATerPlayerState* GetFirstTerPlayerState(UWorld* World)
	{
		APlayerController* PlayerController = World ? World->GetFirstPlayerController() : nullptr;
		return PlayerController ? PlayerController->GetPlayerState<ATerPlayerState>() : nullptr;
	}

	UTerItemInstance* GetDebugInventoryItem(const TArray<FString>& Args, UWorld* World)
	{
		ATerPlayerState* PlayerState = GetFirstTerPlayerState(World);
		UTerInventoryManagerComponent* Inventory = PlayerState ? PlayerState->GetInventoryManagerComponent() : nullptr;
		if (!Inventory || Args.IsEmpty() || !Args[0].IsNumeric())
		{
			UE_LOG(LogTer, Warning, TEXT("EQUIPMENT DEBUG: expected an InventoryIndex from TerInventoryDump."));
			return nullptr;
		}
		return Inventory->FindItemByIndex(FCString::Atoi(*Args[0]));
	}

	FAutoConsoleCommandWithWorldAndArgs CCmdTerEquipInventoryItem(
		TEXT("Ter.Debug.EquipInventoryItem"),
		TEXT("Temporarily equips an inventory item by index. Usage: Ter.Debug.EquipInventoryItem <InventoryIndex>"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ATerPlayerState* PlayerState = GetFirstTerPlayerState(World);
			UTerItemInstance* ItemInstance = GetDebugInventoryItem(Args, World);
			UTerEquipmentManagerComponent* Equipment = PlayerState ? PlayerState->GetEquipmentManagerComponent() : nullptr;
			const bool bAccepted = Equipment && ItemInstance && Equipment->EquipItem(ItemInstance);
			UE_LOG(LogTer, Log, TEXT("EQUIPMENT DEBUG: equip index %s %s."),
				Args.IsEmpty() ? TEXT("<missing>") : *Args[0], bAccepted ? TEXT("accepted") : TEXT("failed"));
		}));

	FAutoConsoleCommandWithWorldAndArgs CCmdTerUnequipInventoryItem(
		TEXT("Ter.Debug.UnequipInventoryItem"),
		TEXT("Temporarily unequips an inventory item by index. Usage: Ter.Debug.UnequipInventoryItem <InventoryIndex>"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ATerPlayerState* PlayerState = GetFirstTerPlayerState(World);
			UTerItemInstance* ItemInstance = GetDebugInventoryItem(Args, World);
			UTerEquipmentManagerComponent* Equipment = PlayerState ? PlayerState->GetEquipmentManagerComponent() : nullptr;
			const bool bSucceeded = Equipment && ItemInstance && Equipment->UnequipItem(ItemInstance);
			UE_LOG(LogTer, Log, TEXT("EQUIPMENT DEBUG: unequip index %s %s."),
				Args.IsEmpty() ? TEXT("<missing>") : *Args[0], bSucceeded ? TEXT("succeeded") : TEXT("failed"));
		}));
}
#endif

bool UTerEquipmentManagerComponent::EquipItem(UTerItemInstance* ItemInstance)
{
	ATerPlayerState* PlayerState = Cast<ATerPlayerState>(GetOwner());
	UTerInventoryManagerComponent* Inventory = PlayerState ? PlayerState->GetInventoryManagerComponent() : nullptr;
	if (!Inventory || !Inventory->ContainsItem(ItemInstance))
	{
		UE_LOG(LogTer, Warning, TEXT("Cannot equip item '%s': it is not owned by this player's inventory."), *GetNameSafe(ItemInstance));
		return false;
	}
	return BeginApplyItem(ItemInstance->GetDefinition(), ItemInstance);
}

bool UTerEquipmentManagerComponent::UnequipItem(UTerItemInstance* ItemInstance)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !IsValid(ItemInstance))
	{
		return false;
	}

	const UTerItemDefinition* ItemDefinition = ItemInstance->GetDefinition();
	const UTerItemFragment_Equippable* Equippable = ItemDefinition
		? ItemDefinition->FindFragment<UTerItemFragment_Equippable>()
		: nullptr;
	if (!Equippable || Equippable->EquipmentSlot == ETerEquipmentSlot::None)
	{
		return !ItemInstance->IsEquipped();
	}

	const ETerEquipmentSlot EquipmentSlot = Equippable->EquipmentSlot;
	if (const TObjectPtr<UTerItemInstance>* PendingItem = PendingItemInstances.Find(EquipmentSlot);
		PendingItem && *PendingItem == ItemInstance)
	{
		++EquipmentLoadRevisions.FindOrAdd(EquipmentSlot);
		PendingItemDefinitions.Remove(EquipmentSlot);
		PendingItemInstances.Remove(EquipmentSlot);
		CancelEquipmentLoad(EquipmentSlot);
	}

	const UTerEquipmentInstance* EquipmentInstance = GetEquipmentInstance(EquipmentSlot);
	if (EquipmentInstance && EquipmentInstance->GetSourceItemInstance() == ItemInstance)
	{
		RemoveCommittedEquipment(EquipmentSlot);
	}
	return !ItemInstance->IsEquipped();
}

bool UTerEquipmentManagerComponent::ApplyItemDefinition(const UTerItemDefinition* ItemDefinition)
{
	return BeginApplyItem(ItemDefinition, nullptr);
}

bool UTerEquipmentManagerComponent::BeginApplyItem(const UTerItemDefinition* ItemDefinition, UTerItemInstance* ItemInstance)
{
	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		UE_LOG(LogTer, Warning, TEXT("Cannot apply equipment: EquipmentManagerComponent must run on authority."));
		return false;
	}
	const UTerItemFragment_Equippable* Equippable = ItemDefinition
		? ItemDefinition->FindFragment<UTerItemFragment_Equippable>()
		: nullptr;
	if (!Equippable || Equippable->EquipmentSlot == ETerEquipmentSlot::None)
	{
		UE_LOG(LogTer, Warning, TEXT("Cannot apply item '%s': an Equippable Fragment with a valid slot is required."), *GetNameSafe(ItemDefinition));
		return false;
	}
	const FPrimaryAssetId ItemId = ItemDefinition->GetPrimaryAssetId();
	if (!ItemId.IsValid() || !UTerAssetManager::Get().GetPrimaryAssetPath(ItemId).IsValid())
	{
		UE_LOG(LogTer, Warning, TEXT("Cannot apply item '%s': the PrimaryAssetId is not registered."), *GetNameSafe(ItemDefinition));
		return false;
	}

	const ETerEquipmentSlot EquipmentSlot = Equippable->EquipmentSlot;
	uint32& LoadRevision = EquipmentLoadRevisions.FindOrAdd(EquipmentSlot);
	++LoadRevision;
	PendingItemDefinitions.Remove(EquipmentSlot);
	PendingItemInstances.Remove(EquipmentSlot);
	CancelEquipmentLoad(EquipmentSlot);
	PendingItemDefinitions.Add(EquipmentSlot, ItemDefinition);
	if (ItemInstance)
	{
		PendingItemInstances.Add(EquipmentSlot, ItemInstance);
	}

	const TArray<FName> BundlesToLoad = { FTerBundles::Equipped };
	FAssetManagerLoadParams LoadParams;
	LoadParams.OnComplete = FStreamableDelegateWithHandle::CreateUObject(
		this,
		&ThisClass::HandleItemDefinitionLoaded,
		EquipmentSlot,
		LoadRevision);
	LoadParams.OnCancel = FStreamableDelegateWithHandle::CreateUObject(
		this,
		&ThisClass::HandleItemDefinitionLoadCanceled,
		EquipmentSlot,
		LoadRevision);
	TSharedPtr<FStreamableHandle> LoadHandle = UTerAssetManager::Get().LoadPrimaryAsset(
		ItemId,
		BundlesToLoad,
		MoveTemp(LoadParams));
	if (!PendingItemDefinitions.Contains(EquipmentSlot))
	{
		return GetItemDefinition(EquipmentSlot) == ItemDefinition;
	}
	if (LoadHandle.IsValid())
	{
		EquipmentLoadHandles.Add(EquipmentSlot, MoveTemp(LoadHandle));
		return true;
	}
	HandleItemDefinitionLoaded(nullptr, EquipmentSlot, LoadRevision);
	return GetItemDefinition(EquipmentSlot) == ItemDefinition;
}

bool UTerEquipmentManagerComponent::ClearEquipment(const ETerEquipmentSlot EquipmentSlot)
{
	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		UE_LOG(LogTer, Warning, TEXT("Cannot clear equipment: EquipmentManagerComponent must run on authority."));
		return false;
	}
	if (EquipmentSlot == ETerEquipmentSlot::None)
	{
		return false;
	}
	++EquipmentLoadRevisions.FindOrAdd(EquipmentSlot);
	const bool bHadPendingEquipment = PendingItemDefinitions.Remove(EquipmentSlot) > 0;
	PendingItemInstances.Remove(EquipmentSlot);
	CancelEquipmentLoad(EquipmentSlot);
	const bool bHadEquipment = RemoveCommittedEquipment(EquipmentSlot);
	return bHadEquipment || bHadPendingEquipment;
}

const UTerEquipmentDefinition* UTerEquipmentManagerComponent::GetEquipmentDefinition(const ETerEquipmentSlot EquipmentSlot) const
{
	const UTerEquipmentInstance* Instance = GetEquipmentInstance(EquipmentSlot);
	return Instance ? Instance->GetEquipmentDefinition() : nullptr;
}

const UTerItemDefinition* UTerEquipmentManagerComponent::GetItemDefinition(const ETerEquipmentSlot EquipmentSlot) const
{
	const UTerEquipmentInstance* Instance = GetEquipmentInstance(EquipmentSlot);
	return Instance ? Instance->GetSourceItemDefinition() : nullptr;
}

const UTerEquipmentInstance* UTerEquipmentManagerComponent::GetEquipmentInstance(const ETerEquipmentSlot EquipmentSlot) const
{
	const TObjectPtr<UTerEquipmentInstance>* Instance = EquipmentInstances.Find(EquipmentSlot);
	return Instance ? *Instance : nullptr;
}

const UTerItemInstance* UTerEquipmentManagerComponent::GetEquippedItem(const ETerEquipmentSlot EquipmentSlot) const
{
	const UTerEquipmentInstance* Instance = GetEquipmentInstance(EquipmentSlot);
	return Instance ? Instance->GetSourceItemInstance() : nullptr;
}

void UTerEquipmentManagerComponent::RefreshEquipmentPresentation()
{
	for (const TPair<ETerEquipmentSlot, TObjectPtr<UTerEquipmentInstance>>& Pair : EquipmentInstances)
	{
		if (Pair.Value)
		{
			ApplyEquipmentPresentation(Pair.Key, Pair.Value);
		}
	}
}

void UTerEquipmentManagerComponent::HandleItemDefinitionLoaded(
	TSharedPtr<FStreamableHandle> LoadHandle,
	const ETerEquipmentSlot EquipmentSlot,
	const uint32 LoadRevision)
{
	(void)LoadHandle;
	const uint32* CurrentRevision = EquipmentLoadRevisions.Find(EquipmentSlot);
	if (!CurrentRevision || *CurrentRevision != LoadRevision)
	{
		return;
	}
	const TObjectPtr<const UTerItemDefinition>* PendingItem = PendingItemDefinitions.Find(EquipmentSlot);
	if (!PendingItem || !*PendingItem)
	{
		ReleaseCompletedEquipmentLoad(EquipmentSlot);
		return;
	}
	UTerItemInstance* PendingItemInstance = nullptr;
	if (const TObjectPtr<UTerItemInstance>* FoundInstance = PendingItemInstances.Find(EquipmentSlot))
	{
		PendingItemInstance = *FoundInstance;
	}
	if (!CommitLoadedItemDefinition(EquipmentSlot, *PendingItem, PendingItemInstance))
	{
		PendingItemDefinitions.Remove(EquipmentSlot);
		PendingItemInstances.Remove(EquipmentSlot);
	}
	ReleaseCompletedEquipmentLoad(EquipmentSlot);
}

void UTerEquipmentManagerComponent::HandleItemDefinitionLoadCanceled(
	TSharedPtr<FStreamableHandle> LoadHandle,
	const ETerEquipmentSlot EquipmentSlot,
	const uint32 LoadRevision)
{
	(void)LoadHandle;
	const uint32* CurrentRevision = EquipmentLoadRevisions.Find(EquipmentSlot);
	if (!CurrentRevision || *CurrentRevision != LoadRevision)
	{
		return;
	}

	PendingItemDefinitions.Remove(EquipmentSlot);
	PendingItemInstances.Remove(EquipmentSlot);
	EquipmentLoadHandles.Remove(EquipmentSlot);
}

bool UTerEquipmentManagerComponent::CommitLoadedItemDefinition(
	const ETerEquipmentSlot EquipmentSlot,
	const UTerItemDefinition* ItemDefinition,
	UTerItemInstance* ItemInstance)
{
	if (ItemInstance)
	{
		const ATerPlayerState* PlayerState = Cast<ATerPlayerState>(GetOwner());
		const UTerInventoryManagerComponent* Inventory = PlayerState ? PlayerState->GetInventoryManagerComponent() : nullptr;
		if (!Inventory || !Inventory->ContainsItem(ItemInstance) || ItemInstance->GetDefinition() != ItemDefinition)
		{
			UE_LOG(LogTer, Warning, TEXT("Cannot apply item '%s': its source ItemInstance is no longer in the inventory."), *GetNameSafe(ItemDefinition));
			return false;
		}
	}

	const UTerItemFragment_Equippable* Equippable = ItemDefinition
		? ItemDefinition->FindFragment<UTerItemFragment_Equippable>()
		: nullptr;
	const UTerItemFragment_WeaponPresentation* WeaponPresentation = ItemDefinition
		? ItemDefinition->FindFragment<UTerItemFragment_WeaponPresentation>()
		: nullptr;
	const UTerEquipmentDefinition* EquipmentDefinition = Equippable ? Equippable->EquipmentDefinition.Get() : nullptr;
	TSubclassOf<ATerPresentationActor> PresentationActorClass = WeaponPresentation ? WeaponPresentation->PresentationActorClass.Get() : nullptr;
	const UTerItemFragment_AnimationData* AnimationData = ItemDefinition
		? ItemDefinition->FindFragment<UTerItemFragment_AnimationData>()
		: nullptr;
	const UTerAttackMotionPreset* AttackMotionPreset = AnimationData ? AnimationData->AttackMotionPreset.Get() : nullptr;
	const bool bAnimationLoadFailed = AnimationData && ((!AnimationData->AttackMotionPreset.IsNull() && !AttackMotionPreset) ||
		(!AnimationData->GuardMotionData.IsNull() && !AnimationData->GuardMotionData.Get()));
	if (!Equippable || Equippable->EquipmentSlot != EquipmentSlot || !EquipmentDefinition ||
		!WeaponPresentation || !PresentationActorClass || bAnimationLoadFailed)
	{
		UE_LOG(LogTer, Warning, TEXT("Cannot apply item '%s': Equipped bundle did not resolve equipment and weapon presentation data."), *GetNameSafe(ItemDefinition));
		return false;
	}
	UTerEquipmentInstance* Instance = UTerEquipmentInstance::Create(
		this,
		EquipmentDefinition,
		EquipmentSlot,
		ItemDefinition,
		PresentationActorClass,
		ItemInstance);
	if (!Instance)
	{
		return false;
	}
	RemoveCommittedEquipment(EquipmentSlot);
	EquipmentInstances.Add(EquipmentSlot, Instance);
	PendingItemDefinitions.Remove(EquipmentSlot);
	PendingItemInstances.Remove(EquipmentSlot);
	if (ItemInstance)
	{
		ItemInstance->SetEquipped(true);
	}
	SetEquipmentSlotTag(EquipmentSlot, true);
	if (ATerPlayerState* PlayerState = Cast<ATerPlayerState>(GetOwner()))
	{
		PlayerState->SetAttackPresetForSlot(EquipmentSlot, AttackMotionPreset);
	}
	ApplyEquipmentPresentation(EquipmentSlot, Instance);
	return true;
}

bool UTerEquipmentManagerComponent::RemoveCommittedEquipment(const ETerEquipmentSlot EquipmentSlot)
{
	TObjectPtr<UTerEquipmentInstance> RemovedInstance;
	if (!EquipmentInstances.RemoveAndCopyValue(EquipmentSlot, RemovedInstance))
	{
		return false;
	}
	if (RemovedInstance && RemovedInstance->GetSourceItemInstance())
	{
		RemovedInstance->GetSourceItemInstance()->SetEquipped(false);
	}
	SetEquipmentSlotTag(EquipmentSlot, false);
	if (ATerPlayerState* PlayerState = Cast<ATerPlayerState>(GetOwner()))
	{
		PlayerState->ClearAttackPresetForSlot(EquipmentSlot);
	}
	if (UTerWeaponPresentationComponent* Presentation = GetCurrentWeaponPresentationComponent())
	{
		Presentation->ClearEquipmentVisual(EquipmentSlot);
	}
	return true;
}

bool UTerEquipmentManagerComponent::ApplyEquipmentPresentation(const ETerEquipmentSlot EquipmentSlot, const UTerEquipmentInstance* Instance)
{
	UTerWeaponPresentationComponent* Presentation = GetCurrentWeaponPresentationComponent();
	const UTerItemDefinition* ItemDefinition = Instance ? Instance->GetSourceItemDefinition() : nullptr;
	const UTerItemFragment_WeaponPresentation* WeaponPresentation = ItemDefinition
		? ItemDefinition->FindFragment<UTerItemFragment_WeaponPresentation>()
		: nullptr;
	TSubclassOf<ATerPresentationActor> PresentationActorClass = Instance ? Instance->GetResolvedPresentationActorClass() : nullptr;
	if (!Presentation || !WeaponPresentation || !PresentationActorClass)
	{
		return false;
	}
	const TArray<UTerPresentationTransitionEffect*> TransitionEffects(WeaponPresentation->TransitionEffects);
	return Presentation->SetEquipmentVisual(
		EquipmentSlot,
		PresentationActorClass,
		WeaponPresentation->StowedTargetSocketName,
		WeaponPresentation->StowedTargetTransform,
		WeaponPresentation->FollowSettings,
		WeaponPresentation->FloatingMotionSettings,
		WeaponPresentation->ActionRelativeTransform,
		TransitionEffects);
}

void UTerEquipmentManagerComponent::SetEquipmentSlotTag(const ETerEquipmentSlot EquipmentSlot, const bool bEquipped)
{
	const FGameplayTag EquippedTag = GetEquippedTagForSlot(EquipmentSlot);
	if (!EquippedTag.IsValid())
	{
		return;
	}
	IAbilitySystemInterface* AbilityInterface = Cast<IAbilitySystemInterface>(GetOwner());
	UAbilitySystemComponent* ASC = AbilityInterface ? AbilityInterface->GetAbilitySystemComponent() : nullptr;
	if (ASC)
	{
		ASC->SetLooseGameplayTagCount(EquippedTag, bEquipped ? 1 : 0);
	}
}

FGameplayTag UTerEquipmentManagerComponent::GetEquippedTagForSlot(const ETerEquipmentSlot EquipmentSlot)
{
	switch (EquipmentSlot)
	{
	case ETerEquipmentSlot::Katana:
		return TerItemTags::Equipment_Equipped_Katana;
	case ETerEquipmentSlot::GreatSword:
		return TerItemTags::Equipment_Equipped_GreatSword;
	default:
		return FGameplayTag();
	}
}

void UTerEquipmentManagerComponent::CancelEquipmentLoad(const ETerEquipmentSlot EquipmentSlot)
{
	TSharedPtr<FStreamableHandle> Handle;
	if (EquipmentLoadHandles.RemoveAndCopyValue(EquipmentSlot, Handle))
	{
		if (Handle.IsValid())
		{
			Handle->CancelHandle();
			Handle->ReleaseHandle();
		}
	}
}

void UTerEquipmentManagerComponent::ReleaseCompletedEquipmentLoad(const ETerEquipmentSlot EquipmentSlot)
{
	if (TSharedPtr<FStreamableHandle>* Handle = EquipmentLoadHandles.Find(EquipmentSlot))
	{
		if (Handle->IsValid())
		{
			(*Handle)->ReleaseHandle();
		}
		EquipmentLoadHandles.Remove(EquipmentSlot);
	}
}

UTerWeaponPresentationComponent* UTerEquipmentManagerComponent::GetCurrentWeaponPresentationComponent() const
{
	const APlayerState* PlayerState = Cast<APlayerState>(GetOwner());
	APawn* Pawn = PlayerState ? PlayerState->GetPawn() : nullptr;
	return Pawn ? Pawn->FindComponentByClass<UTerWeaponPresentationComponent>() : nullptr;
}

void UTerEquipmentManagerComponent::BeginPlay()
{
	Super::BeginPlay();

	UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	if (GetOwner() && GetOwner()->HasAuthority() && GameInstance)
	{
		GameInstance->GetSubsystem<UTerSaveGameSubsystem>()->RegisterSaveSectionParticipant(this);
	}
}

void UTerEquipmentManagerComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr)
	{
		GameInstance->GetSubsystem<UTerSaveGameSubsystem>()->UnregisterSaveSectionParticipant(this);
	}
	DiscardPreparedSaveData();
	Super::EndPlay(EndPlayReason);
}

FName UTerEquipmentManagerComponent::GetSaveCategory() const
{
	return FName(TEXT("Items"));
}

FName UTerEquipmentManagerComponent::GetSaveSectionName() const
{
	return FName(TEXT("Equipment"));
}

int32 UTerEquipmentManagerComponent::GetSaveSectionVersion() const
{
	return 1;
}

int32 UTerEquipmentManagerComponent::GetSaveLoadPriority() const
{
	return 200;
}

bool UTerEquipmentManagerComponent::CaptureSaveData(FString& OutDataJson, FString& OutError) const
{
	FTerEquipmentSaveData SaveData;
	SaveData.Entries.Reserve(EquipmentInstances.Num());
	for (const TPair<ETerEquipmentSlot, TObjectPtr<UTerEquipmentInstance>>& Pair : EquipmentInstances)
	{
		const UTerItemInstance* ItemInstance = Pair.Value ? Pair.Value->GetSourceItemInstance() : nullptr;
		const FString SlotName = TerEquipmentManagerComponentPrivate::GetEquipmentSlotName(Pair.Key);
		if (!ItemInstance || !ItemInstance->GetInstanceId().IsValid() || SlotName.IsEmpty())
		{
			OutError = FString::Printf(TEXT("Committed equipment in slot %d is invalid."), static_cast<int32>(Pair.Key));
			return false;
		}

		FTerEquipmentSaveEntry& SaveEntry = SaveData.Entries.AddDefaulted_GetRef();
		SaveEntry.Slot = SlotName;
		SaveEntry.InstanceId = ItemInstance->GetInstanceId().ToString(EGuidFormats::DigitsWithHyphens);
	}
	SaveData.Entries.Sort([](const FTerEquipmentSaveEntry& Left, const FTerEquipmentSaveEntry& Right)
	{
		return Left.Slot < Right.Slot;
	});
	return FTerSaveSectionSerialization::StructToJson(FTerEquipmentSaveData::StaticStruct(), &SaveData, OutDataJson, OutError);
}

bool UTerEquipmentManagerComponent::CollectSaveAssets(const FString& DataJson, const bool bResetToDefault,
	const FTerSaveAssetCollectionContext& Context, FTerSaveAssetRequests& OutRequests, FString& OutError) const
{
	if (bResetToDefault) return true;
	FTerEquipmentSaveData SaveData;
	if (!FTerSaveSectionSerialization::JsonToStruct(DataJson, FTerEquipmentSaveData::StaticStruct(), &SaveData, OutError)) return false;
	if (SaveData.Entries.IsEmpty()) return true;

	const FTerSaveSectionDataView* Inventory = Context.FindSection(TEXT("Items"), TEXT("Inventory"));
	if (!Inventory || Inventory->bResetToDefault || !Inventory->DataJson)
	{
		OutError = TEXT("Equipped items require the saved Inventory section.");
		return false;
	}
	FTerInventorySaveData InventoryData;
	if (!FTerSaveSectionSerialization::JsonToStruct(*Inventory->DataJson, FTerInventorySaveData::StaticStruct(), &InventoryData, OutError)) return false;
	TMap<FGuid, FPrimaryAssetId> DefinitionsByInstance;
	for (const FTerInventorySaveEntry& Entry : InventoryData.Entries)
	{
		FGuid InstanceId;
		if (!FGuid::Parse(Entry.InstanceId, InstanceId) || !InstanceId.IsValid() || DefinitionsByInstance.Contains(InstanceId))
		{
			OutError = TEXT("Saved Inventory contains an invalid or duplicate InstanceId.");
			return false;
		}
		DefinitionsByInstance.Add(InstanceId, FPrimaryAssetId::FromString(Entry.PrimaryAssetId));
	}
	for (const FTerEquipmentSaveEntry& Entry : SaveData.Entries)
	{
		FGuid InstanceId;
		const FPrimaryAssetId* DefinitionId = FGuid::Parse(Entry.InstanceId, InstanceId) ? DefinitionsByInstance.Find(InstanceId) : nullptr;
		if (!DefinitionId || !DefinitionId->IsValid()
			|| !UTerAssetManager::Get().GetPrimaryAssetLoadList(OutRequests.RequiredPaths, *DefinitionId, { FTerBundles::Equipped }, false))
		{
			OutError = FString::Printf(TEXT("Equipped InstanceId '%s' has no registered saved Inventory definition."), *Entry.InstanceId);
			return false;
		}
	}
	return true;
}

bool UTerEquipmentManagerComponent::PrepareSaveData(const FString& DataJson, const bool bResetToDefault, FString& OutError)
{
	DiscardPreparedSaveData();
	bHasPreparedSaveData = true;
	if (bResetToDefault)
	{
		return true;
	}

	FTerEquipmentSaveData SaveData;
	if (!FTerSaveSectionSerialization::JsonToStruct(DataJson, FTerEquipmentSaveData::StaticStruct(), &SaveData, OutError))
	{
		return false;
	}

	TSet<ETerEquipmentSlot> Slots;
	TSet<FGuid> ItemInstanceIds;
	for (int32 EntryArrayIndex = 0; EntryArrayIndex < SaveData.Entries.Num(); ++EntryArrayIndex)
	{
		const FTerEquipmentSaveEntry& SaveEntry = SaveData.Entries[EntryArrayIndex];
		FPreparedEquipmentEntry& PreparedEntry = PreparedEquipmentEntries.AddDefaulted_GetRef();
		if (!TerEquipmentManagerComponentPrivate::TryGetEquipmentSlot(SaveEntry.Slot, PreparedEntry.EquipmentSlot))
		{
			OutError = FString::Printf(TEXT("Entries[%d].Slot '%s' is invalid."), EntryArrayIndex, *SaveEntry.Slot);
			return false;
		}
		if (!FGuid::Parse(SaveEntry.InstanceId, PreparedEntry.ItemInstanceId) || !PreparedEntry.ItemInstanceId.IsValid())
		{
			OutError = FString::Printf(TEXT("Entries[%d].InstanceId must be a valid GUID."), EntryArrayIndex);
			return false;
		}
		if (Slots.Contains(PreparedEntry.EquipmentSlot))
		{
			OutError = FString::Printf(TEXT("Entries[%d].Slot is duplicated."), EntryArrayIndex);
			return false;
		}
		if (ItemInstanceIds.Contains(PreparedEntry.ItemInstanceId))
		{
			OutError = FString::Printf(TEXT("Entries[%d].InstanceId is duplicated."), EntryArrayIndex);
			return false;
		}

		Slots.Add(PreparedEntry.EquipmentSlot);
		ItemInstanceIds.Add(PreparedEntry.ItemInstanceId);
	}

	return true;
}

bool UTerEquipmentManagerComponent::ValidatePreparedSaveData(FString& OutError) const
{
	if (!bHasPreparedSaveData)
	{
		OutError = TEXT("Equipment data was not prepared.");
		return false;
	}

	const ATerPlayerState* PlayerState = Cast<ATerPlayerState>(GetOwner());
	const UTerInventoryManagerComponent* Inventory = PlayerState ? PlayerState->GetInventoryManagerComponent() : nullptr;
	if (!Inventory)
	{
		OutError = TEXT("The owning InventoryManagerComponent is unavailable.");
		return false;
	}

	for (FPreparedEquipmentEntry& PreparedEntry : PreparedEquipmentEntries)
	{
		PreparedEntry.ItemDefinition = Inventory->FindPreparedItemDefinitionByInstanceId(PreparedEntry.ItemInstanceId);
		if (!PreparedEntry.ItemDefinition)
		{
			OutError = FString::Printf(TEXT("ItemInstanceId '%s' is not present in the prepared inventory."), *PreparedEntry.ItemInstanceId.ToString());
			return false;
		}

		if (!ResolveEquippedItemForSaveLoad(PreparedEntry.EquipmentSlot, PreparedEntry.ItemDefinition, OutError))
		{
			return false;
		}
	}

	return true;
}

void UTerEquipmentManagerComponent::ApplyPreparedSaveData()
{
	check(bHasPreparedSaveData);
	ResetEquipmentForSaveLoad();

	ATerPlayerState* PlayerState = Cast<ATerPlayerState>(GetOwner());
	UTerInventoryManagerComponent* Inventory = PlayerState ? PlayerState->GetInventoryManagerComponent() : nullptr;
	check(Inventory);
	for (const FPreparedEquipmentEntry& PreparedEntry : PreparedEquipmentEntries)
	{
		UTerItemInstance* ItemInstance = Inventory->FindItemByInstanceId(PreparedEntry.ItemInstanceId);
		check(ItemInstance && ItemInstance->GetDefinition() == PreparedEntry.ItemDefinition);
		const bool bCommitted = CommitLoadedItemDefinition(PreparedEntry.EquipmentSlot, PreparedEntry.ItemDefinition, ItemInstance);
		checkf(bCommitted, TEXT("Validated equipment failed to apply for slot %d."), static_cast<int32>(PreparedEntry.EquipmentSlot));
	}
}

void UTerEquipmentManagerComponent::DiscardPreparedSaveData()
{
	PreparedEquipmentEntries.Reset();
	bHasPreparedSaveData = false;
}

bool UTerEquipmentManagerComponent::ResolveEquippedItemForSaveLoad(
	const ETerEquipmentSlot EquipmentSlot,
	const UTerItemDefinition* ItemDefinition,
	FString& OutError) const
{
	if (!ItemDefinition || ItemDefinition->GetPrimaryAssetId().IsValid() == false)
	{
		OutError = TEXT("The prepared inventory item has no valid ItemDefinition.");
		return false;
	}
	if (!UTerEquipmentInstance::TryResolveLoadedEquippedAssets(ItemDefinition, OutError))
	{
		return false;
	}

	const UTerItemFragment_Equippable* Equippable = ItemDefinition->FindFragment<UTerItemFragment_Equippable>();
	const UTerItemFragment_WeaponPresentation* WeaponPresentation = ItemDefinition->FindFragment<UTerItemFragment_WeaponPresentation>();
	const UTerEquipmentDefinition* EquipmentDefinition = Equippable ? Equippable->EquipmentDefinition.Get() : nullptr;
	TSubclassOf<ATerPresentationActor> PresentationActorClass = WeaponPresentation ? WeaponPresentation->PresentationActorClass.Get() : nullptr;
	const UTerItemFragment_AnimationData* AnimationData = ItemDefinition->FindFragment<UTerItemFragment_AnimationData>();
	const bool bAnimationLoadFailed = AnimationData &&
		((!AnimationData->AttackMotionPreset.IsNull() && !AnimationData->AttackMotionPreset.Get()) ||
		(!AnimationData->GuardMotionData.IsNull() && !AnimationData->GuardMotionData.Get()));
	if (!Equippable || Equippable->EquipmentSlot != EquipmentSlot || !EquipmentDefinition || !WeaponPresentation || !PresentationActorClass || bAnimationLoadFailed)
	{
		OutError = FString::Printf(TEXT("Item '%s' could not resolve its Equipped bundle for slot %s."),
			*GetNameSafe(ItemDefinition), *TerEquipmentManagerComponentPrivate::GetEquipmentSlotName(EquipmentSlot));
		return false;
	}

	return true;
}

void UTerEquipmentManagerComponent::ResetEquipmentForSaveLoad()
{
	TSet<ETerEquipmentSlot> Slots;
	for (const TPair<ETerEquipmentSlot, TObjectPtr<UTerEquipmentInstance>>& Pair : EquipmentInstances)
	{
		Slots.Add(Pair.Key);
	}
	for (const TPair<ETerEquipmentSlot, TObjectPtr<const UTerItemDefinition>>& Pair : PendingItemDefinitions)
	{
		Slots.Add(Pair.Key);
	}
	for (const ETerEquipmentSlot EquipmentSlot : Slots)
	{
		ClearEquipment(EquipmentSlot);
	}
}
