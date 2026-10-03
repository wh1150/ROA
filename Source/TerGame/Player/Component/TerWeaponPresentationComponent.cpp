// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/Component/TerWeaponPresentationComponent.h"

#include "Components/MeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Character.h"
#include "TerLogChannels.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerWeaponPresentationComponent)

UTerWeaponPresentationComponent::UTerWeaponPresentationComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

bool UTerWeaponPresentationComponent::SetEquipmentVisual(
	const ETerEquipmentSlot EquipmentSlot,
	UStaticMesh* PresentationMesh,
	const FName StowedSocketName,
	const FTransform& StowedRelativeTransform,
	const FName ActionSocketName,
	const FTransform& ActionRelativeTransform)
{
	if (EquipmentSlot == ETerEquipmentSlot::None || !PresentationMesh || !GetOwner())
	{
		return false;
	}

	RemovePresentedMesh(EquipmentSlot);
	UStaticMeshComponent* MeshComponent = NewObject<UStaticMeshComponent>(GetOwner());
	GetOwner()->AddInstanceComponent(MeshComponent);
	MeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	MeshComponent->SetGenerateOverlapEvents(false);
	MeshComponent->SetStaticMesh(PresentationMesh);
	MeshComponent->RegisterComponent();

	FTerPresentedMeshEntry& Entry = PresentedMeshes.Add(EquipmentSlot);
	Entry.MeshComponent = MeshComponent;
	Entry.StowedSocketName = StowedSocketName;
	Entry.StowedRelativeTransform = StowedRelativeTransform;
	Entry.ActionSocketName = ActionSocketName;
	Entry.ActionRelativeTransform = ActionRelativeTransform;
	if (!AttachPresentedMesh(Entry, ETerWeaponPresentationState::Stowed))
	{
		RemovePresentedMesh(EquipmentSlot);
		return false;
	}
	return true;
}

bool UTerWeaponPresentationComponent::SetEquipmentSkeletalVisual(
	const ETerEquipmentSlot EquipmentSlot,
	USkeletalMesh* PresentationMesh,
	const FName StowedSocketName,
	const FTransform& StowedRelativeTransform,
	const FName ActionSocketName,
	const FTransform& ActionRelativeTransform)
{
	if (EquipmentSlot == ETerEquipmentSlot::None || !PresentationMesh || !GetOwner())
	{
		return false;
	}

	RemovePresentedMesh(EquipmentSlot);
	USkeletalMeshComponent* MeshComponent = NewObject<USkeletalMeshComponent>(GetOwner());
	GetOwner()->AddInstanceComponent(MeshComponent);
	MeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	MeshComponent->SetGenerateOverlapEvents(false);
	MeshComponent->SetSkeletalMesh(PresentationMesh);
	MeshComponent->RegisterComponent();

	FTerPresentedMeshEntry& Entry = PresentedMeshes.Add(EquipmentSlot);
	Entry.MeshComponent = MeshComponent;
	Entry.StowedSocketName = StowedSocketName;
	Entry.StowedRelativeTransform = StowedRelativeTransform;
	Entry.ActionSocketName = ActionSocketName;
	Entry.ActionRelativeTransform = ActionRelativeTransform;
	if (!AttachPresentedMesh(Entry, ETerWeaponPresentationState::Stowed))
	{
		RemovePresentedMesh(EquipmentSlot);
		return false;
	}
	return true;
}

bool UTerWeaponPresentationComponent::ClearEquipmentVisual(const ETerEquipmentSlot EquipmentSlot)
{
	if (!PresentedMeshes.Contains(EquipmentSlot))
	{
		return false;
	}
	RemovePresentedMesh(EquipmentSlot);
	return true;
}

bool UTerWeaponPresentationComponent::SetWeaponPresentationState(
	const ETerEquipmentSlot EquipmentSlot,
	const ETerWeaponPresentationState PresentationState)
{
	FTerPresentedMeshEntry* Entry = PresentedMeshes.Find(EquipmentSlot);
	if (!Entry || !Entry->MeshComponent)
	{
		return false;
	}

	if (PresentationState == ETerWeaponPresentationState::Action &&
		ActionEquipmentSlot != ETerEquipmentSlot::None && ActionEquipmentSlot != EquipmentSlot)
	{
		if (!SetWeaponPresentationState(ActionEquipmentSlot, ETerWeaponPresentationState::Stowed))
		{
			return false;
		}
	}

	if (Entry->PresentationState == PresentationState)
	{
		ActionEquipmentSlot = PresentationState == ETerWeaponPresentationState::Action ? EquipmentSlot : ActionEquipmentSlot;
		return true;
	}

	if (!AttachPresentedMesh(*Entry, PresentationState))
	{
		return false;
	}

	ActionEquipmentSlot = PresentationState == ETerWeaponPresentationState::Action ? EquipmentSlot :
		(ActionEquipmentSlot == EquipmentSlot ? ETerEquipmentSlot::None : ActionEquipmentSlot);
	OnWeaponPresentationStateChanged.Broadcast(EquipmentSlot, PresentationState);
	ReceiveWeaponPresentationStateChanged(EquipmentSlot, PresentationState);
	return true;
}

UMeshComponent* UTerWeaponPresentationComponent::GetPresentedMesh(const ETerEquipmentSlot EquipmentSlot) const
{
	const FTerPresentedMeshEntry* Entry = PresentedMeshes.Find(EquipmentSlot);
	return Entry ? Entry->MeshComponent : nullptr;
}

void UTerWeaponPresentationComponent::ReceiveWeaponPresentationStateChanged_Implementation(
	const ETerEquipmentSlot EquipmentSlot,
	const ETerWeaponPresentationState PresentationState)
{
	(void)PresentationState;
	if (UMeshComponent* MeshComponent = GetPresentedMesh(EquipmentSlot))
	{
		MeshComponent->SetVisibility(true, true);
		MeshComponent->SetHiddenInGame(false, true);
	}
}

bool UTerWeaponPresentationComponent::AttachPresentedMesh(
	FTerPresentedMeshEntry& Entry,
	const ETerWeaponPresentationState PresentationState)
{
	UMeshComponent* MeshComponent = Entry.MeshComponent;
	AActor* Owner = GetOwner();
	if (!MeshComponent || !Owner)
	{
		return false;
	}

	const FName SocketName = PresentationState == ETerWeaponPresentationState::Stowed ? Entry.StowedSocketName : Entry.ActionSocketName;
	const FTransform& RelativeTransform = PresentationState == ETerWeaponPresentationState::Stowed ? Entry.StowedRelativeTransform : Entry.ActionRelativeTransform;
	USceneComponent* AttachParent = Owner->GetRootComponent();
	FName AttachSocketName = NAME_None;
	if (!SocketName.IsNone())
	{
		ACharacter* CharacterOwner = Cast<ACharacter>(Owner);
		if (USkeletalMeshComponent* CharacterMesh = CharacterOwner ? CharacterOwner->GetMesh() : nullptr;
			CharacterMesh && CharacterMesh->DoesSocketExist(SocketName))
		{
			AttachParent = CharacterMesh;
			AttachSocketName = SocketName;
		}
		else
		{
			UE_LOG(LogTer, Warning, TEXT("Equipment presentation on '%s' could not find socket '%s'; attaching to the character root."), *GetNameSafe(Owner), *SocketName.ToString());
		}
	}

	if (!AttachParent)
	{
		UE_LOG(LogTer, Warning, TEXT("Equipment presentation on '%s' has no root component to attach to."), *GetNameSafe(Owner));
		return false;
	}

	MeshComponent->AttachToComponent(AttachParent, FAttachmentTransformRules::KeepRelativeTransform, AttachSocketName);
	MeshComponent->SetRelativeTransform(RelativeTransform);
	Entry.PresentationState = PresentationState;
	return true;
}

void UTerWeaponPresentationComponent::RemovePresentedMesh(const ETerEquipmentSlot EquipmentSlot)
{
	if (FTerPresentedMeshEntry* Entry = PresentedMeshes.Find(EquipmentSlot))
	{
		UMeshComponent* MeshComponent = Entry->MeshComponent;
		if (Entry->PresentationState == ETerWeaponPresentationState::Action)
		{
			Entry->PresentationState = ETerWeaponPresentationState::Stowed;
			if (ActionEquipmentSlot == EquipmentSlot)
			{
				ActionEquipmentSlot = ETerEquipmentSlot::None;
			}
			OnWeaponPresentationStateChanged.Broadcast(EquipmentSlot, ETerWeaponPresentationState::Stowed);
			ReceiveWeaponPresentationStateChanged(EquipmentSlot, ETerWeaponPresentationState::Stowed);
		}
		const FTerPresentedMeshEntry* CurrentEntry = PresentedMeshes.Find(EquipmentSlot);
		if (CurrentEntry && CurrentEntry->MeshComponent == MeshComponent)
		{
			if (IsValid(MeshComponent))
			{
				MeshComponent->DestroyComponent();
			}
			PresentedMeshes.Remove(EquipmentSlot);
		}
		else if (IsValid(MeshComponent))
		{
			MeshComponent->DestroyComponent();
		}
	}
	if (!PresentedMeshes.Contains(EquipmentSlot) && ActionEquipmentSlot == EquipmentSlot)
	{
		ActionEquipmentSlot = ETerEquipmentSlot::None;
	}
}
