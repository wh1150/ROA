// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/Component/TerEquipmentManagerComponent.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemInterface.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerState.h"
#include "Items/Equipment/TerEquipmentDefinition.h"
#include "Items/Equipment/TerEquipmentInstance.h"
#include "Items/Fragment/TerItemFragment_AnimationData.h"
#include "Items/Fragment/TerItemFragment_Equippable.h"
#include "Items/Fragment/TerItemFragment_WeaponPresentation.h"
#include "Items/TerItemDefinition.h"
#include "Items/TerItemTags.h"
#include "Player/Combat/Data/TerAttackMotionPreset.h"
#include "Player/Component/TerWeaponPresentationComponent.h"
#include "Player/TerPlayerState.h"
#include "System/TerAssetManager.h"
#include "TerLogChannels.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerEquipmentManagerComponent)

bool UTerEquipmentManagerComponent::ApplyItemDefinition(const UTerItemDefinition* ItemDefinition)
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
	CancelEquipmentLoad(EquipmentSlot);
	PendingItemDefinitions.Add(EquipmentSlot, ItemDefinition);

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
	CancelEquipmentLoad(EquipmentSlot);
	const bool bHadEquipment = EquipmentInstances.Remove(EquipmentSlot) > 0;
	SetEquipmentSlotTag(EquipmentSlot, false);
	if (ATerPlayerState* PlayerState = Cast<ATerPlayerState>(GetOwner()))
	{
		PlayerState->ClearAttackPresetForSlot(EquipmentSlot);
	}
	if (UTerWeaponPresentationComponent* Presentation = GetCurrentWeaponPresentationComponent())
	{
		Presentation->ClearEquipmentVisual(EquipmentSlot);
	}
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
	if (!CommitLoadedItemDefinition(EquipmentSlot, *PendingItem))
	{
		PendingItemDefinitions.Remove(EquipmentSlot);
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
	EquipmentLoadHandles.Remove(EquipmentSlot);
}

bool UTerEquipmentManagerComponent::CommitLoadedItemDefinition(const ETerEquipmentSlot EquipmentSlot, const UTerItemDefinition* ItemDefinition)
{
	const UTerItemFragment_Equippable* Equippable = ItemDefinition
		? ItemDefinition->FindFragment<UTerItemFragment_Equippable>()
		: nullptr;
	const UTerItemFragment_WeaponPresentation* WeaponPresentation = ItemDefinition
		? ItemDefinition->FindFragment<UTerItemFragment_WeaponPresentation>()
		: nullptr;
	const UTerEquipmentDefinition* EquipmentDefinition = Equippable ? Equippable->EquipmentDefinition.Get() : nullptr;
	UStaticMesh* PresentationMesh = WeaponPresentation ? WeaponPresentation->PresentationMesh.Get() : nullptr;
	const UTerItemFragment_AnimationData* AnimationData = ItemDefinition
		? ItemDefinition->FindFragment<UTerItemFragment_AnimationData>()
		: nullptr;
	const UTerAttackMotionPreset* AttackMotionPreset = AnimationData ? AnimationData->AttackMotionPreset.Get() : nullptr;
	const bool bAnimationLoadFailed = AnimationData && !AnimationData->AttackMotionPreset.IsNull() && !AttackMotionPreset;
	if (!Equippable || Equippable->EquipmentSlot != EquipmentSlot || !EquipmentDefinition ||
		!WeaponPresentation || !PresentationMesh || bAnimationLoadFailed)
	{
		UE_LOG(LogTer, Warning, TEXT("Cannot apply item '%s': Equipped bundle did not resolve equipment and weapon presentation data."), *GetNameSafe(ItemDefinition));
		return false;
	}
	UTerEquipmentInstance* Instance = UTerEquipmentInstance::Create(
		this,
		EquipmentDefinition,
		EquipmentSlot,
		ItemDefinition,
		PresentationMesh);
	if (!Instance)
	{
		return false;
	}
	EquipmentInstances.Add(EquipmentSlot, Instance);
	PendingItemDefinitions.Remove(EquipmentSlot);
	SetEquipmentSlotTag(EquipmentSlot, true);
	if (ATerPlayerState* PlayerState = Cast<ATerPlayerState>(GetOwner()))
	{
		PlayerState->SetAttackPresetForSlot(EquipmentSlot, AttackMotionPreset);
	}
	ApplyEquipmentPresentation(EquipmentSlot, Instance);
	return true;
}

bool UTerEquipmentManagerComponent::ApplyEquipmentPresentation(const ETerEquipmentSlot EquipmentSlot, const UTerEquipmentInstance* Instance)
{
	UTerWeaponPresentationComponent* Presentation = GetCurrentWeaponPresentationComponent();
	const UTerItemDefinition* ItemDefinition = Instance ? Instance->GetSourceItemDefinition() : nullptr;
	const UTerItemFragment_WeaponPresentation* WeaponPresentation = ItemDefinition
		? ItemDefinition->FindFragment<UTerItemFragment_WeaponPresentation>()
		: nullptr;
	UStaticMesh* PresentationMesh = Instance ? Instance->GetResolvedPresentationMesh() : nullptr;
	if (!Presentation || !WeaponPresentation || !PresentationMesh)
	{
		return false;
	}
	return Presentation->SetEquipmentVisual(
		EquipmentSlot,
		PresentationMesh,
		WeaponPresentation->StowedTargetSocketName,
		WeaponPresentation->StowedTargetTransform,
		WeaponPresentation->FollowSettings,
		WeaponPresentation->FloatingMotionSettings,
		WeaponPresentation->ActionSocketName, WeaponPresentation->ActionRelativeTransform);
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
