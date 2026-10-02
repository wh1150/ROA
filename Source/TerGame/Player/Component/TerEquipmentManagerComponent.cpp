// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/Component/TerEquipmentManagerComponent.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemInterface.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerState.h"
#include "Items/Equipment/TerEquipmentDefinition.h"
#include "Items/Equipment/TerEquipmentInstance.h"
#include "Items/TerItemTags.h"
#include "Player/Component/TerPresentationComponent.h"
#include "System/TerAssetManager.h"
#include "TerLogChannels.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerEquipmentManagerComponent)

bool UTerEquipmentManagerComponent::ApplyEquipmentDefinition(
	const ETerEquipmentSlot EquipmentSlot,
	const UTerEquipmentDefinition* EquipmentDefinition)
{
	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		UE_LOG(LogTer, Warning, TEXT("Cannot apply equipment: EquipmentManagerComponent must run on authority."));
		return false;
	}

	if (EquipmentSlot == ETerEquipmentSlot::None || !EquipmentDefinition)
	{
		UE_LOG(LogTer, Warning, TEXT("Cannot apply equipment: slot or definition is invalid."));
		return false;
	}

	const FPrimaryAssetId EquipmentDefinitionId = EquipmentDefinition->GetPrimaryAssetId();
	if (!EquipmentDefinitionId.IsValid())
	{
		UE_LOG(LogTer, Warning, TEXT("Cannot apply equipment '%s': the definition has no valid PrimaryAssetId."), *GetNameSafe(EquipmentDefinition));
		return false;
	}

	if (!UTerAssetManager::Get().GetPrimaryAssetPath(EquipmentDefinitionId).IsValid())
	{
		UE_LOG(LogTer, Warning, TEXT("Cannot apply equipment '%s': the PrimaryAssetId is not registered."), *GetNameSafe(EquipmentDefinition));
		return false;
	}

	uint32& LoadRevision = EquipmentLoadRevisions.FindOrAdd(EquipmentSlot);
	++LoadRevision;
	PendingEquipmentDefinitions.Remove(EquipmentSlot);
	CancelEquipmentLoad(EquipmentSlot);
	PendingEquipmentDefinitions.Add(EquipmentSlot, EquipmentDefinition);

	TArray<FName> BundlesToLoad;
	BundlesToLoad.Add(FTerBundles::Equipped);
	TSharedPtr<FStreamableHandle> LoadHandle = UTerAssetManager::Get().LoadPrimaryAsset(
		EquipmentDefinitionId,
		BundlesToLoad,
		FStreamableDelegate::CreateUObject(this, &ThisClass::HandleEquipmentDefinitionLoaded, EquipmentSlot, LoadRevision));
	if (!PendingEquipmentDefinitions.Contains(EquipmentSlot))
	{
		return GetEquipmentDefinition(EquipmentSlot) == EquipmentDefinition;
	}

	if (LoadHandle.IsValid())
	{
		EquipmentLoadHandles.Add(EquipmentSlot, MoveTemp(LoadHandle));
		return true;
	}

	HandleEquipmentDefinitionLoaded(EquipmentSlot, LoadRevision);
	return GetEquipmentDefinition(EquipmentSlot) == EquipmentDefinition;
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
	const bool bHadPendingEquipment = PendingEquipmentDefinitions.Remove(EquipmentSlot) > 0;
	CancelEquipmentLoad(EquipmentSlot);
	const bool bHadEquipment = EquipmentInstances.Remove(EquipmentSlot) > 0;
	SetEquipmentSlotTag(EquipmentSlot, false);

	UTerPresentationComponent* PresentationComponent = GetCurrentPresentationComponent();
	if (PresentationComponent)
	{
		PresentationComponent->ClearEquipmentVisual(EquipmentSlot);
	}

	return bHadEquipment || bHadPendingEquipment;
}

const UTerEquipmentDefinition* UTerEquipmentManagerComponent::GetEquipmentDefinition(const ETerEquipmentSlot EquipmentSlot) const
{
	const UTerEquipmentInstance* EquipmentInstance = GetEquipmentInstance(EquipmentSlot);
	return EquipmentInstance ? EquipmentInstance->GetEquipmentDefinition() : nullptr;
}

const UTerEquipmentInstance* UTerEquipmentManagerComponent::GetEquipmentInstance(const ETerEquipmentSlot EquipmentSlot) const
{
	const TObjectPtr<UTerEquipmentInstance>* EquipmentInstance = EquipmentInstances.Find(EquipmentSlot);
	return EquipmentInstance ? *EquipmentInstance : nullptr;
}

void UTerEquipmentManagerComponent::RefreshEquipmentPresentation()
{
	for (const TPair<ETerEquipmentSlot, TObjectPtr<UTerEquipmentInstance>>& Pair : EquipmentInstances)
	{
		if (Pair.Value)
		{
			ApplyEquipmentPresentation(Pair.Key, Pair.Value->GetEquipmentDefinition());
		}
	}
}

void UTerEquipmentManagerComponent::HandleEquipmentDefinitionLoaded(
	const ETerEquipmentSlot EquipmentSlot,
	const uint32 LoadRevision)
{
	const uint32* CurrentLoadRevision = EquipmentLoadRevisions.Find(EquipmentSlot);
	if (!CurrentLoadRevision || *CurrentLoadRevision != LoadRevision)
	{
		return;
	}

	const TObjectPtr<const UTerEquipmentDefinition>* PendingEquipmentDefinition = PendingEquipmentDefinitions.Find(EquipmentSlot);
	if (!PendingEquipmentDefinition || !*PendingEquipmentDefinition)
	{
		ReleaseCompletedEquipmentLoad(EquipmentSlot);
		return;
	}

	if (!CommitLoadedEquipmentDefinition(EquipmentSlot, *PendingEquipmentDefinition))
	{
		PendingEquipmentDefinitions.Remove(EquipmentSlot);
	}

	ReleaseCompletedEquipmentLoad(EquipmentSlot);
}

bool UTerEquipmentManagerComponent::CommitLoadedEquipmentDefinition(
	const ETerEquipmentSlot EquipmentSlot,
	const UTerEquipmentDefinition* EquipmentDefinition)
{
	if (!EquipmentDefinition || !EquipmentDefinition->PresentationMesh.Get())
	{
		UE_LOG(
			LogTer,
			Warning,
			TEXT("Cannot apply equipment '%s': PresentationMesh is not loaded after the Equipped bundle request."),
			*GetNameSafe(EquipmentDefinition));
		return false;
	}

	UTerEquipmentInstance* EquipmentInstance = UTerEquipmentInstance::Create(this, EquipmentDefinition, EquipmentSlot);
	if (!EquipmentInstance)
	{
		return false;
	}

	EquipmentInstances.Add(EquipmentSlot, EquipmentInstance);
	PendingEquipmentDefinitions.Remove(EquipmentSlot);
	SetEquipmentSlotTag(EquipmentSlot, true);
	ApplyEquipmentPresentation(EquipmentSlot, EquipmentDefinition);
	return true;
}

bool UTerEquipmentManagerComponent::ApplyEquipmentPresentation(
	const ETerEquipmentSlot EquipmentSlot,
	const UTerEquipmentDefinition* EquipmentDefinition)
{
	UTerPresentationComponent* PresentationComponent = GetCurrentPresentationComponent();
	if (!PresentationComponent)
	{
		return false;
	}

	UStaticMesh* PresentationMesh = EquipmentDefinition ? EquipmentDefinition->PresentationMesh.Get() : nullptr;
	if (!PresentationMesh)
	{
		return false;
	}

	return PresentationComponent->SetEquipmentVisual(
		EquipmentSlot,
		PresentationMesh,
		EquipmentDefinition->StowedSocketName,
		EquipmentDefinition->StowedRelativeTransform,
		EquipmentDefinition->ActionSocketName,
		EquipmentDefinition->ActionRelativeTransform);
}

void UTerEquipmentManagerComponent::SetEquipmentSlotTag(const ETerEquipmentSlot EquipmentSlot, const bool bEquipped)
{
	const FGameplayTag EquippedTag = GetEquippedTagForSlot(EquipmentSlot);
	if (!EquippedTag.IsValid())
	{
		return;
	}

	IAbilitySystemInterface* AbilitySystemInterface = Cast<IAbilitySystemInterface>(GetOwner());
	UAbilitySystemComponent* AbilitySystemComponent = AbilitySystemInterface
		? AbilitySystemInterface->GetAbilitySystemComponent()
		: nullptr;
	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->SetLooseGameplayTagCount(EquippedTag, bEquipped ? 1 : 0);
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
	if (TSharedPtr<FStreamableHandle>* LoadHandle = EquipmentLoadHandles.Find(EquipmentSlot))
	{
		if (LoadHandle->IsValid())
		{
			(*LoadHandle)->CancelHandle();
			(*LoadHandle)->ReleaseHandle();
		}
		EquipmentLoadHandles.Remove(EquipmentSlot);
	}
}

void UTerEquipmentManagerComponent::ReleaseCompletedEquipmentLoad(const ETerEquipmentSlot EquipmentSlot)
{
	if (TSharedPtr<FStreamableHandle>* LoadHandle = EquipmentLoadHandles.Find(EquipmentSlot))
	{
		if (LoadHandle->IsValid())
		{
			(*LoadHandle)->ReleaseHandle();
		}
		EquipmentLoadHandles.Remove(EquipmentSlot);
	}
}

UTerPresentationComponent* UTerEquipmentManagerComponent::GetCurrentPresentationComponent() const
{
	const APlayerState* PlayerState = Cast<APlayerState>(GetOwner());
	APawn* CurrentPawn = PlayerState ? PlayerState->GetPawn() : nullptr;
	return CurrentPawn ? CurrentPawn->FindComponentByClass<UTerPresentationComponent>() : nullptr;
}
