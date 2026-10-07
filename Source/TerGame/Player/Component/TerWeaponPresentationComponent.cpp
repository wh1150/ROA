// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/Component/TerWeaponPresentationComponent.h"

#include "Components/MeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Character.h"
#include "Player/Combat/AttackTrace/TerAttackTraceComponent.h"
#include "TransformMotion/TerFloatingMotionComponent.h"
#include "TransformMotion/TerTransformFollowComponent.h"
#include "TerLogChannels.h"
#include "TransformMotion/Strategy/TerTransformTransitionStrategy.h"
#include "TransformMotion/TerTransformTransitionComponent.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerWeaponPresentationComponent)

UTerWeaponPresentationComponent::UTerWeaponPresentationComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

bool UTerWeaponPresentationComponent::SetEquipmentVisual(
	const ETerEquipmentSlot EquipmentSlot,
	UStaticMesh* PresentationMesh,
	const FName StowedTargetSocketName,
	const FTransform& StowedTargetTransform,
	const FTerTransformFollowSettings& FollowSettings,
	const FTerFloatingMotionSettings& FloatingMotionSettings,
	const FName ActionSocketName,
	const FTransform& ActionRelativeTransform)
{
	if (EquipmentSlot == ETerEquipmentSlot::None || !PresentationMesh || !GetOwner())
	{
		return false;
	}

	UStaticMeshComponent* MeshComponent = NewObject<UStaticMeshComponent>(GetOwner());
	MeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	MeshComponent->SetGenerateOverlapEvents(false);
	MeshComponent->SetStaticMesh(PresentationMesh);
	return InitializePresentedMesh(
		EquipmentSlot,
		MeshComponent,
		StowedTargetSocketName,
		StowedTargetTransform,
		FollowSettings,
		FloatingMotionSettings,
		ActionSocketName,
		ActionRelativeTransform);
}

bool UTerWeaponPresentationComponent::SetEquipmentSkeletalVisual(
	const ETerEquipmentSlot EquipmentSlot,
	USkeletalMesh* PresentationMesh,
	const FName StowedTargetSocketName,
	const FTransform& StowedTargetTransform,
	const FTerTransformFollowSettings& FollowSettings,
	const FTerFloatingMotionSettings& FloatingMotionSettings,
	const FName ActionSocketName,
	const FTransform& ActionRelativeTransform)
{
	if (EquipmentSlot == ETerEquipmentSlot::None || !PresentationMesh || !GetOwner())
	{
		return false;
	}

	USkeletalMeshComponent* MeshComponent = NewObject<USkeletalMeshComponent>(GetOwner());
	MeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	MeshComponent->SetGenerateOverlapEvents(false);
	MeshComponent->SetSkeletalMesh(PresentationMesh);
	return InitializePresentedMesh(
		EquipmentSlot,
		MeshComponent,
		StowedTargetSocketName,
		StowedTargetTransform,
		FollowSettings,
		FloatingMotionSettings,
		ActionSocketName,
		ActionRelativeTransform);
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
	if (PresentationState == ETerWeaponPresentationState::Action &&
		ActionEquipmentSlot != ETerEquipmentSlot::None && ActionEquipmentSlot != EquipmentSlot)
	{
		if (!SetWeaponPresentationState(ActionEquipmentSlot, ETerWeaponPresentationState::Stowed))
		{
			return false;
		}
	}

	FTerPresentedMeshEntry* Entry = PresentedMeshes.Find(EquipmentSlot);
	if (!Entry || !Entry->MeshComponent)
	{
		return false;
	}

	if (Entry->PresentationState == PresentationState)
	{
		ActionEquipmentSlot = PresentationState == ETerWeaponPresentationState::Action ? EquipmentSlot :
			(ActionEquipmentSlot == EquipmentSlot ? ETerEquipmentSlot::None : ActionEquipmentSlot);
		SyncAttackTraceWeaponMesh();
		return true;
	}

	if (!AttachPresentedMesh(*Entry, PresentationState))
	{
		return false;
	}

	ActionEquipmentSlot = PresentationState == ETerWeaponPresentationState::Action ? EquipmentSlot :
		(ActionEquipmentSlot == EquipmentSlot ? ETerEquipmentSlot::None : ActionEquipmentSlot);
	SyncAttackTraceWeaponMesh();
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

bool UTerWeaponPresentationComponent::InitializePresentedMesh(
	const ETerEquipmentSlot EquipmentSlot,
	UMeshComponent* MeshComponent,
	const FName StowedTargetSocketName,
	const FTransform& StowedTargetTransform,
	const FTerTransformFollowSettings& FollowSettings,
	const FTerFloatingMotionSettings& FloatingMotionSettings,
	const FName ActionSocketName,
	const FTransform& ActionRelativeTransform)
{
	AActor* Owner = GetOwner();
	USceneComponent* RootComponent = Owner ? Owner->GetRootComponent() : nullptr;
	if (!MeshComponent || !Owner || !RootComponent)
	{
		UE_LOG(LogTer, Warning, TEXT("Equipment presentation on '%s' requires an owner root component."), *GetNameSafe(Owner));
		return false;
	}

	RemovePresentedMesh(EquipmentSlot);
	UTerTransformFollowComponent* FollowComponent = NewObject<UTerTransformFollowComponent>(Owner);
	UTerFloatingMotionComponent* FloatingMotionComponent = NewObject<UTerFloatingMotionComponent>(Owner);
	UTerTransformTransitionComponent* TransitionComponent = NewObject<UTerTransformTransitionComponent>(Owner);
	if (!FollowComponent || !FloatingMotionComponent || !TransitionComponent)
	{
		UE_LOG(LogTer, Warning, TEXT("Equipment presentation on '%s' could not create stowed presentation components."), *GetNameSafe(Owner));
		return false;
	}

	Owner->AddInstanceComponent(FollowComponent);
	FollowComponent->SetupAttachment(RootComponent);
	FollowComponent->RegisterComponent();
	Owner->AddInstanceComponent(FloatingMotionComponent);
	FloatingMotionComponent->SetupAttachment(FollowComponent);
	FloatingMotionComponent->RegisterComponent();
	FloatingMotionComponent->AddTickPrerequisiteComponent(FollowComponent);
	Owner->AddInstanceComponent(TransitionComponent);
	TransitionComponent->SetupAttachment(FloatingMotionComponent);
	TransitionComponent->RegisterComponent();
	Owner->AddInstanceComponent(MeshComponent);
	MeshComponent->SetupAttachment(TransitionComponent);
	MeshComponent->RegisterComponent();

	FTerPresentedMeshEntry& Entry = PresentedMeshes.Add(EquipmentSlot);
	Entry.MeshComponent = MeshComponent;
	Entry.FollowComponent = FollowComponent;
	Entry.FloatingMotionComponent = FloatingMotionComponent;
	Entry.TransitionComponent = TransitionComponent;
	Entry.StowedTargetSocketName = StowedTargetSocketName;
	Entry.StowedTargetTransform = StowedTargetTransform;
	Entry.FollowSettings = FollowSettings;
	Entry.FloatingMotionSettings = FloatingMotionSettings;
	Entry.ActionSocketName = ActionSocketName;
	Entry.ActionRelativeTransform = ActionRelativeTransform;
	if (!AttachPresentedMesh(Entry, ETerWeaponPresentationState::Stowed, true))
	{
		RemovePresentedMesh(EquipmentSlot);
		return false;
	}
	return true;
}

bool UTerWeaponPresentationComponent::AttachPresentedMesh(
	FTerPresentedMeshEntry& Entry,
	const ETerWeaponPresentationState PresentationState,
	const bool bSnapToTarget)
{
	UMeshComponent* MeshComponent = Entry.MeshComponent;
	UTerTransformTransitionComponent* TransitionComponent = Entry.TransitionComponent;
	AActor* Owner = GetOwner();
	if (!MeshComponent || !TransitionComponent || !Owner)
	{
		return false;
	}
	if (!Entry.FollowComponent || !Entry.FloatingMotionComponent)
	{
		UE_LOG(LogTer, Warning, TEXT("Equipment presentation on '%s' is missing stowed presentation components."), *GetNameSafe(Owner));
		return false;
	}

	TransitionComponent->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
	USceneComponent* TransitionTargetComponent = nullptr;
	FName TransitionTargetSocketName = NAME_None;
	FTransform TransitionTargetRelativeTransform = FTransform::Identity;

	if (PresentationState == ETerWeaponPresentationState::Stowed)
	{
		ACharacter* CharacterOwner = Cast<ACharacter>(Owner);
		USceneComponent* StowedTargetComponent = CharacterOwner && CharacterOwner->GetMesh()
			? CharacterOwner->GetMesh()
			: Owner->GetRootComponent();
		if (!Entry.FollowComponent->ConfigureFollow(
			StowedTargetComponent,
			Entry.StowedTargetSocketName,
			Entry.StowedTargetTransform,
			Entry.FollowSettings) ||
			!Entry.FollowComponent->SnapToTarget())
		{
			return false;
		}

		Entry.FloatingMotionComponent->AttachToComponent(Entry.FollowComponent, FAttachmentTransformRules::KeepRelativeTransform);
		Entry.FloatingMotionComponent->SetRelativeTransform(FTransform::Identity);
		Entry.FloatingMotionComponent->ConfigureFloatingMotion(Entry.FloatingMotionSettings);
		Entry.FollowComponent->SetFollowEnabled(true);
		Entry.FloatingMotionComponent->SetFloatingMotionEnabled(true);
		TransitionTargetComponent = Entry.FloatingMotionComponent;
	}
	else
	{
		Entry.FollowComponent->SetFollowEnabled(false);
		Entry.FloatingMotionComponent->SetFloatingMotionEnabled(false);

		USceneComponent* AttachParent = Owner->GetRootComponent();
		FName AttachSocketName = NAME_None;
		if (!Entry.ActionSocketName.IsNone())
		{
			ACharacter* CharacterOwner = Cast<ACharacter>(Owner);
			if (USkeletalMeshComponent* CharacterMesh = CharacterOwner ? CharacterOwner->GetMesh() : nullptr;
				CharacterMesh && CharacterMesh->DoesSocketExist(Entry.ActionSocketName))
			{
				AttachParent = CharacterMesh;
				AttachSocketName = Entry.ActionSocketName;
			}
			else
			{
				UE_LOG(LogTer, Warning, TEXT("Equipment presentation on '%s' could not find action socket '%s'; attaching to the character root."), *GetNameSafe(Owner), *Entry.ActionSocketName.ToString());
			}
		}

		if (!AttachParent)
		{
			UE_LOG(LogTer, Warning, TEXT("Equipment presentation on '%s' has no root component to attach to."), *GetNameSafe(Owner));
			return false;
		}

		TransitionTargetComponent = AttachParent;
		TransitionTargetSocketName = AttachSocketName;
		TransitionTargetRelativeTransform = Entry.ActionRelativeTransform;
	}

	if (!TransitionComponent->AttachToComponent(
		TransitionTargetComponent,
		FAttachmentTransformRules::KeepWorldTransform,
		TransitionTargetSocketName))
	{
		UE_LOG(LogTer, Warning, TEXT("Equipment presentation on '%s' could not attach its transition component to the target."), *GetNameSafe(Owner));
		return false;
	}

	if (bSnapToTarget)
	{
		TransitionComponent->CancelTransition();
		TransitionComponent->SetRelativeTransform(TransitionTargetRelativeTransform);
	}
	else
	{
		int32 TransitionRevision = INDEX_NONE;
		if (!TransitionComponent->BeginTransitionToComponent(
			TransitionTargetComponent,
			TransitionTargetSocketName,
			TransitionTargetRelativeTransform,
			TransitionSettings,
			TransitionRevision,
			TransitionStrategy))
		{
			UE_LOG(LogTer, Warning, TEXT("Equipment presentation on '%s' could not begin its transform transition."), *GetNameSafe(Owner));
			return false;
		}
	}

	Entry.PresentationState = PresentationState;
	return true;
}

void UTerWeaponPresentationComponent::SyncAttackTraceWeaponMesh() const
{
	AActor* Owner = GetOwner();
	if (!Owner)
	{
		return;
	}

	if (UTerAttackTraceComponent* AttackTraceComponent = Owner->FindComponentByClass<UTerAttackTraceComponent>())
	{
		UMeshComponent* ActionMesh = ActionEquipmentSlot != ETerEquipmentSlot::None
			? GetPresentedMesh(ActionEquipmentSlot)
			: nullptr;
		AttackTraceComponent->SetWeaponMesh(ActionMesh);
	}
}

void UTerWeaponPresentationComponent::RemovePresentedMesh(const ETerEquipmentSlot EquipmentSlot)
{
	if (FTerPresentedMeshEntry* Entry = PresentedMeshes.Find(EquipmentSlot))
	{
		UMeshComponent* MeshComponent = Entry->MeshComponent;
		UTerTransformFollowComponent* FollowComponent = Entry->FollowComponent;
		UTerFloatingMotionComponent* FloatingMotionComponent = Entry->FloatingMotionComponent;
		UTerTransformTransitionComponent* TransitionComponent = Entry->TransitionComponent;
		if (Entry->PresentationState == ETerWeaponPresentationState::Action)
		{
			Entry->PresentationState = ETerWeaponPresentationState::Stowed;
			if (ActionEquipmentSlot == EquipmentSlot)
			{
				ActionEquipmentSlot = ETerEquipmentSlot::None;
			}
			SyncAttackTraceWeaponMesh();
			OnWeaponPresentationStateChanged.Broadcast(EquipmentSlot, ETerWeaponPresentationState::Stowed);
			ReceiveWeaponPresentationStateChanged(EquipmentSlot, ETerWeaponPresentationState::Stowed);
		}
		const FTerPresentedMeshEntry* CurrentEntry = PresentedMeshes.Find(EquipmentSlot);
		if (CurrentEntry && CurrentEntry->MeshComponent == MeshComponent)
		{
			PresentedMeshes.Remove(EquipmentSlot);
		}

		if (IsValid(MeshComponent))
		{
			MeshComponent->DestroyComponent();
		}
		if (IsValid(TransitionComponent))
		{
			TransitionComponent->DestroyComponent();
		}
		if (IsValid(FloatingMotionComponent))
		{
			FloatingMotionComponent->DestroyComponent();
		}
		if (IsValid(FollowComponent))
		{
			FollowComponent->DestroyComponent();
		}
	}
	if (!PresentedMeshes.Contains(EquipmentSlot) && ActionEquipmentSlot == EquipmentSlot)
	{
		ActionEquipmentSlot = ETerEquipmentSlot::None;
	}
	SyncAttackTraceWeaponMesh();
}
